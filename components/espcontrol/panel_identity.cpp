#include "panel_identity.h"

#include <cstring>
#include <type_traits>
#include <nvs.h>
#include <nvs_flash.h>
#include <esp_partition.h>
#include "panel_flash_layout.h"
#include "esphome/core/application.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "esphome/core/version.h"

// Review startup order and the lifetime of the mutable name fields each month.
static_assert(ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 9, 0) &&
                  ESPHOME_VERSION_CODE < VERSION_CODE(2027, 2, 0),
              "Review panel identity startup adapter for this ESPHome version");
static_assert(std::is_same_v<decltype(esphome::App.get_name()), const esphome::StringRef &> &&
                  std::is_same_v<decltype(esphome::App.get_friendly_name()), const esphome::StringRef &>,
              "Panel identity requires stable name references");

#if ESPHOME_VERSION_CODE >= VERSION_CODE(2027, 1, 0)
extern "C" esphome::StringRef espcontrol_app_name;
extern "C" esphome::StringRef espcontrol_app_friendly_name;
#endif

namespace espcontrol {
PanelIdentity *panel_identity = nullptr;
namespace {
constexpr char NAMESPACE[] = "espcontrol_id";
constexpr char KEY[] = "identity";
// ESP-IDF retains this descriptor. Its address and label must remain stable.
esp_partition_t identity_partition{};
const char *storage_partition = nullptr;

esp_err_t prepare_storage() {
  storage_partition = nullptr;
  const auto *data = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                              ESP_PARTITION_SUBTYPE_ANY, "card_images");
  if (data == nullptr) return ESP_OK;  // Older layouts can still use ordinary NVS.
  const size_t offset = panel_config_partition_bytes(data->size);
  if (offset == 0 || data->subtype != 0x40 || data->encrypted) return ESP_ERR_INVALID_ARG;
  identity_partition = *data;
  identity_partition.address += offset;
  identity_partition.size = PANEL_IDENTITY_STORAGE_BYTES;
  identity_partition.subtype = ESP_PARTITION_SUBTYPE_DATA_NVS;
  std::strcpy(identity_partition.label, NAMESPACE);
  // Never erase the shared settings partition to recover identity storage.
  const auto result = nvs_flash_init_partition_ptr(&identity_partition);
  if (result == ESP_OK) storage_partition = identity_partition.label;
  return result;
}

esp_err_t open_storage(nvs_handle_t *handle) {
  return storage_partition ? nvs_open_from_partition(storage_partition, NAMESPACE, NVS_READWRITE, handle)
                           : nvs_open(NAMESPACE, NVS_READWRITE, handle);
}
struct IdentityRecord {
  uint32_t version{1};
  char name[PANEL_NAME_MAX_BYTES + 1]{};
};
}

void PanelIdentity::setup() {
  panel_identity = this;
  default_hostname_ = esphome::App.get_name().c_str();
  default_friendly_ = esphome::App.get_friendly_name().c_str();
  if (default_friendly_.empty()) default_friendly_ = default_hostname_;
  char mac[esphome::MAC_ADDRESS_BUFFER_SIZE];
  esphome::get_mac_address_into_buffer(mac);
  suffix_ = std::string(mac + 8, 4);
  for (char &c : suffix_) {
    if (c >= 'A' && c <= 'F') c += 'a' - 'A';
  }
  storage_error_ = prepare_storage();
  nvs_handle_t handle;
  if (storage_error_ == ESP_OK) storage_error_ = open_storage(&handle);
  if (storage_error_ != ESP_OK) {
    ESP_LOGE("espcontrol.identity", "Name storage unavailable; using firmware defaults");
    return;
  }
  IdentityRecord record;
  size_t length = sizeof(record);
  esp_err_t result = nvs_get_blob(handle, KEY, &record, &length);
  // Import names saved by the initial implementation. Once the dedicated store
  // has a record (including an empty name), it is the only source of truth.
  if (result == ESP_ERR_NVS_NOT_FOUND && storage_partition != nullptr) {
    nvs_handle_t legacy;
    if (nvs_open(NAMESPACE, NVS_READONLY, &legacy) == ESP_OK) {
      length = sizeof(record);
      result = nvs_get_blob(legacy, KEY, &record, &length);
      nvs_close(legacy);
      std::string normalized;
      if (result == ESP_OK && length == sizeof(record) && record.version == 1 &&
          std::memchr(record.name, 0, sizeof(record.name)) != nullptr &&
          normalize_panel_name(record.name, normalized)) {
        storage_error_ = nvs_set_blob(handle, KEY, &record, sizeof(record));
        if (storage_error_ == ESP_OK) storage_error_ = nvs_commit(handle);
        if (storage_error_ != ESP_OK) { nvs_close(handle); return; }
      }
    }
  }
  nvs_close(handle);
  if (result == ESP_OK && length == sizeof(record) && record.version == 1 &&
      std::memchr(record.name, 0, sizeof(record.name)) != nullptr) {
    if (!normalize_panel_name(record.name, saved_name_)) saved_name_.clear();
  } else if (result != ESP_ERR_NVS_NOT_FOUND) {
    ESP_LOGW("espcontrol.identity", "Invalid saved name; using firmware defaults");
  }
  boot_name_ = saved_name_;
  if (!boot_name_.empty()) {
    running_hostname_ = target_hostname();
    running_friendly_ = target_name();
    // Entity registration has already copied its original names/hashes. Rebind
    // only the application references, before any network/API component starts.
    // The underlying members are mutable; do not cast/write the string buffers.
#if ESPHOME_VERSION_CODE >= VERSION_CODE(2027, 1, 0)
    auto &app_name = espcontrol_app_name;
    auto &app_friendly_name = espcontrol_app_friendly_name;
#else
    auto &app_name = const_cast<esphome::StringRef &>(esphome::App.get_name());
    auto &app_friendly_name = const_cast<esphome::StringRef &>(esphome::App.get_friendly_name());
#endif
    app_name =
        esphome::StringRef(running_hostname_.c_str(), running_hostname_.size());
    app_friendly_name =
        esphome::StringRef(running_friendly_.c_str(), running_friendly_.size());
  }
  ready_ = true;
}

bool PanelIdentity::save(const std::string &name) {
  storage_error_ = ESP_OK;
  std::string normalized;
  if (!ready_ || !normalize_panel_name(name, normalized)) return false;
  if (normalized == saved_name_) return true;
  IdentityRecord record;
  std::memcpy(record.name, normalized.data(), normalized.size());
  nvs_handle_t handle;
  esp_err_t result = open_storage(&handle);
  if (result != ESP_OK) {
    storage_error_ = result;
    ESP_LOGE("espcontrol.identity", "Name storage open failed: %d", result);
    return false;
  }
  result = nvs_set_blob(handle, KEY, &record, sizeof(record));
  if (result == ESP_OK) result = nvs_commit(handle);
  nvs_close(handle);
  if (result != ESP_OK) {
    storage_error_ = result;
    ESP_LOGE("espcontrol.identity", "Name storage write failed: %d", result);
    return false;
  }
  saved_name_ = normalized;
  return true;
}
}  // namespace espcontrol
