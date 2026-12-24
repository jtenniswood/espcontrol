// SPDX-FileCopyrightText: 2019 ESPHome
// SPDX-License-Identifier: GPL-3.0-only
// Version selection and installation are based on ESPHome 2026.12.1's
// esp32_hosted update platform. See ../mipi_dsi/LICENSE for the ESPHome license.
#include "c6_update.h"

#include <algorithm>
#include <tuple>

#include <eh_host_mcu_transport_init_event.h>
#include <esp_hosted.h>
#include <esp_hosted_host_fw_ver.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "esphome/components/json/json_util.h"
#include "esphome/components/network/util.h"
#include "esphome/components/sha256/sha256.h"
#include "esphome/components/watchdog/watchdog.h"
#include "esphome/core/application.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

extern "C" {
#include <esp_hosted_ota.h>
}

namespace esphome::c6_update {
namespace {

ESPHOME_LOG_TAG(TAG, "esp32_hosted.update");
constexpr size_t CHUNK_SIZE = EH_HOST_CP_OTA_CHUNK_MAX;
constexpr size_t MAX_MANIFEST_BYTES = 16 * 1024;
constexpr uint32_t OTA_WDT_TIMEOUT_MS = 60000;
constexpr uint32_t VERSION_WDT_TIMEOUT_MS = 15000;
constexpr uint32_t CHECK_STACK_BYTES = 8192;
constexpr auto HOST_VERSION = std::tuple{ESP_HOSTED_VERSION_MAJOR_1, ESP_HOSTED_VERSION_MINOR_1,
                                        ESP_HOSTED_VERSION_PATCH_1};

esp_err_t ota_end_guarded() {
  watchdog::WatchdogManager wdt(OTA_WDT_TIMEOUT_MS);
  return esp_hosted_slave_ota_end();
}

}  // namespace

void C6Update::setup() {
  this->update_info_.title = "ESP32 Hosted Coprocessor";
  esp_hosted_coprocessor_fwver_t version;
  esp_err_t error;
  {
    watchdog::WatchdogManager wdt(VERSION_WDT_TIMEOUT_MS);
    error = esp_hosted_get_coprocessor_fwversion(&version);
  }
  App.feed_wdt();
  // Either report can rule out a downgrade when the other is stale or missing.
  const uint32_t handshake = eh_host_mcu_transport_get_fw_version();
  if (error == ESP_OK) {
    this->current_ = Version{version.major1, version.minor1, version.patch1};
  }
  if (handshake != 0) {
    this->current_ = std::max(this->current_, Version{handshake >> 16, (handshake >> 8) & 0xff, handshake & 0xff});
  }
  if (error == ESP_OK || handshake != 0) {
    const auto [major, minor, patch] = this->current_;
    char text[16];
    snprintf(text, sizeof(text), "%d.%d.%d", major, minor, patch);
    this->update_info_.current_version = text;
  } else {
    this->update_info_.current_version = "unknown";
  }
}

void C6Update::dump_config() {
  ESP_LOGCONFIG(TAG, "ESP32 Hosted Update (background HTTP check):");
  ESP_LOGCONFIG(TAG, "  Coprocessor Version: %s", this->update_info_.current_version.c_str());
  ESP_LOGCONFIG(TAG, "  Source URL: %s", this->source_url_);
}

void C6Update::check() {
  if (this->checking_ || this->restarting_) {
    return;
  }
  this->last_check_succeeded_ = false;
  if (!network::is_connected()) {
    return;
  }

  auto *job = RAMAllocator<CheckJob>{}.make_unique().release();
  if (job == nullptr) {
    this->status_set_error(LOG_STR("Could not allocate coprocessor update check"));
    return;
  }
  job->updater = this;
  this->checking_ = true;
  if (xTaskCreate(check_task_, "c6_update_check", CHECK_STACK_BYTES, job, 1, nullptr) != pdPASS) {
    const RAMUniquePtr<CheckJob> rejected(job);
    this->checking_ = false;
    this->status_set_error(LOG_STR("Could not start coprocessor update check"));
  }
}

void C6Update::check_task_(void *argument) {
  auto *job = static_cast<CheckJob *>(argument);
  auto *updater = job->updater;
  updater->fetch_manifest_(job->result);
  updater->defer([job]() {
    const RAMUniquePtr<CheckJob> completed(job);
    job->updater->checking_ = false;
    job->updater->finish_check_(job->result);
  });
  vTaskDelete(nullptr);
}

void C6Update::fetch_manifest_(CheckResult &result) {
  ESP_LOGD(TAG, "Fetching manifest in background");
  auto response = this->http_request_parent_->get(this->source_url_);
  if (response == nullptr) {
    result.error = LOG_STR("Failed to fetch coprocessor manifest");
    return;
  }
  if (response->status_code != 200 || response->content_length > MAX_MANIFEST_BYTES) {
    response->end();
    result.error = LOG_STR("Invalid coprocessor manifest response");
    return;
  }

  auto body = RAMAllocator<uint8_t>{}.make_unique_array_for_overwrite(MAX_MANIFEST_BYTES + 1);
  if (!body) {
    response->end();
    result.error = LOG_STR("Could not allocate coprocessor manifest");
    return;
  }
  const uint32_t timeout = this->http_request_parent_->get_timeout();
  const uint32_t started = millis();
  uint32_t last_data = started;
  size_t size = 0;
  bool complete = false;
  while (size <= MAX_MANIFEST_BYTES && millis() - started < timeout) {
    const int count = response->read(body.get() + size, std::min<size_t>(512, MAX_MANIFEST_BYTES + 1 - size));
    const auto progress = http_request::http_read_loop_result(count, last_data, timeout, response->is_read_complete());
    if (progress == http_request::HttpReadLoopResult::COMPLETE) {
      complete = true;
      break;
    }
    if (progress == http_request::HttpReadLoopResult::DATA) {
      size += count;
    } else if (progress != http_request::HttpReadLoopResult::RETRY) {
      break;
    }
    yield();
  }
  response->end();
  if (!complete) {
    result.error = LOG_STR("Incomplete or oversized coprocessor manifest");
    return;
  }

  const bool valid = json::parse_json(body.get(), size, [&result](JsonObject root) {
    auto versions = root["versions"].as<JsonArray>();
    const char *best_sha256 = nullptr;
    for (JsonObject entry : versions) {
      const char *version = entry["version"].as<const char *>();
      const char *url = entry["url"].as<const char *>();
      const char *sha256 = entry["sha256"].as<const char *>();
      if (version == nullptr || url == nullptr || sha256 == nullptr) {
        continue;
      }
      int major = 0;
      int minor = 0;
      int patch = 0;
      if (sscanf(version, "%d.%d.%d", &major, &minor, &patch) < 2) {
        continue;
      }
      const auto candidate = std::tuple{major, minor, patch};
      if (candidate > HOST_VERSION || candidate <= result.latest) {
        continue;
      }
      result.latest = candidate;
      result.version = version;
      result.url = url;
      best_sha256 = sha256;
    }
    return best_sha256 != nullptr && parse_hex(best_sha256, result.sha256.data(), result.sha256.size());
  });
  if (!valid) {
    result.error = LOG_STR("Invalid or incompatible coprocessor manifest");
  }
}

void C6Update::finish_check_(CheckResult &result) {
  if (result.error != nullptr) {
    ESP_LOGW(TAG, "%s", LOG_STR_ARG(result.error));
    this->status_set_error(result.error);
    return;
  }

  const bool was_available = this->state_ == update::UPDATE_STATE_AVAILABLE;
  this->update_info_.latest_version = std::move(result.version);
  this->firmware_url_ = std::move(result.url);
  this->firmware_sha256_ = result.sha256;
  this->state_ = this->current_ >= result.latest ? update::UPDATE_STATE_NO_UPDATE
                                                 : update::UPDATE_STATE_AVAILABLE;
  this->update_info_.has_progress = false;
  this->update_info_.progress = 0.0f;
  this->last_check_succeeded_ = true;
  this->status_clear_error();
  ESP_LOGD(TAG, "Finished checking coprocessor manifest: %s", this->update_info_.latest_version.c_str());
  this->publish_state();
  if (this->state_ == update::UPDATE_STATE_AVAILABLE && !was_available && this->update_available_trigger_) {
    this->update_available_trigger_->trigger(this->update_info_);
  }
}

bool C6Update::stream_firmware_to_coprocessor_() {
  ESP_LOGI(TAG, "Downloading firmware");

  auto container = this->http_request_parent_->get(this->firmware_url_);
  if (container == nullptr || container->status_code != 200) {
    ESP_LOGE(TAG, "Failed to fetch firmware");
    this->status_set_error(LOG_STR("Failed to fetch firmware"));
    return false;
  }

  size_t total_size = container->content_length;
  ESP_LOGI(TAG, "Firmware size: %zu bytes", total_size);

  // Begin OTA on coprocessor
  esp_err_t err;
  {
    watchdog::WatchdogManager wdt(OTA_WDT_TIMEOUT_MS);
    err = esp_hosted_slave_ota_begin();  // NOLINT
  }
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "Failed to begin OTA: %s", esp_err_to_name(err));
    container->end();
    this->status_set_error(LOG_STR("Failed to begin OTA"));
    return false;
  }

  // Stream firmware to coprocessor while computing SHA256
  // NOTE: HttpContainer::read() has non-BSD socket semantics - see http_request.h
  // Use http_read_loop_result() helper instead of checking return values directly
  sha256::SHA256 hasher;
  hasher.init();

  uint8_t buffer[CHUNK_SIZE];
  uint32_t last_data_time = millis();
  const uint32_t read_timeout = this->http_request_parent_->get_timeout();
  while (container->get_bytes_read() < total_size) {
    int read_or_error = container->read(buffer, sizeof(buffer));

    // Feed watchdog and give other tasks a chance to run
    App.feed_wdt();
    yield();

    auto result =
        http_request::http_read_loop_result(read_or_error, last_data_time, read_timeout, container->is_read_complete());
    if (result == http_request::HttpReadLoopResult::RETRY)
      continue;
    // Note: COMPLETE is currently unreachable since the loop condition checks bytes_read < content_length,
    // but this is defensive code in case chunked transfer encoding support is added in the future.
    if (result == http_request::HttpReadLoopResult::COMPLETE)
      break;
    if (result != http_request::HttpReadLoopResult::DATA) {
      if (result == http_request::HttpReadLoopResult::TIMEOUT) {
        ESP_LOGE(TAG, "Timeout reading firmware data");
      } else {
        ESP_LOGE(TAG, "Error reading firmware data: %d", read_or_error);
      }
      ota_end_guarded();
      container->end();
      this->status_set_error(LOG_STR("Download failed"));
      return false;
    }

    hasher.add(buffer, read_or_error);
    err = esp_hosted_slave_ota_write(buffer, read_or_error);  // NOLINT
    if (err != ESP_OK) {
      ESP_LOGE(TAG, "Failed to write OTA data: %s", esp_err_to_name(err));
      ota_end_guarded();
      container->end();
      this->status_set_error(LOG_STR("Failed to write OTA data"));
      return false;
    }
  }
  container->end();

  // Verify SHA256
  hasher.calculate();
  if (!hasher.equals_bytes(this->firmware_sha256_.data())) {
    ESP_LOGE(TAG, "SHA256 mismatch");
    ota_end_guarded();
    this->status_set_error(LOG_STR("SHA256 verification failed"));
    return false;
  }

  ESP_LOGI(TAG, "SHA256 verified successfully");
  return true;
}

void C6Update::perform(bool force) {
  if (this->checking_ || this->restarting_) {
    return;
  }
  if (this->state_ != update::UPDATE_STATE_AVAILABLE && !force) {
    ESP_LOGW(TAG, "Update not available");
    return;
  }

  if (this->firmware_url_.empty()) {
    ESP_LOGW(TAG, "No firmware URL available, run check first");
    return;
  }

  update::UpdateState prev_state = this->state_;
  this->state_ = update::UPDATE_STATE_INSTALLING;
  this->update_info_.has_progress = false;
  this->publish_state();

  if (!this->stream_firmware_to_coprocessor_()) {
    this->state_ = prev_state;
    this->publish_state();
    return;
  }

  esp_err_t end_err = ota_end_guarded();
  if (end_err != ESP_OK) {
    ESP_LOGE(TAG, "Failed to end OTA: %s", esp_err_to_name(end_err));
    this->state_ = prev_state;
    this->status_set_error(LOG_STR("Failed to end OTA"));
    this->publish_state();
    return;
  }

  this->restarting_ = true;
  ESP_LOGI(TAG, "OTA update successful");
  this->state_ = update::UPDATE_STATE_NO_UPDATE;
  this->status_clear_error();
  this->publish_state();

#ifdef USE_OTA_ROLLBACK
  // Mark the host partition as valid before rebooting, in case the safe mode
  // timer hasn't expired yet.
  esp_ota_mark_app_valid_cancel_rollback();
#endif

  // Give the state publish time to reach the API clients, then restart both sides
  ESP_LOGI(TAG, "Restarting in 1 second");
  this->set_timeout(1000, []() {
    // Shut the host down while the coprocessor still answers; activate makes it
    // reboot itself 500 ms later
    App.safe_shutdown(TEARDOWN_TIMEOUT_REBOOT_MS);
    esp_err_t err = esp_hosted_slave_ota_activate();  // NOLINT
    if (err != ESP_OK) {
      ESP_LOGE(TAG, "Failed to activate OTA: %s", esp_err_to_name(err));
    }
    // esp_wifi_remote registers esp_wifi_stop with esp_restart; that RPC to the
    // rebooting coprocessor blocks until the task watchdog fires
    esp_unregister_shutdown_handler(reinterpret_cast<shutdown_handler_t>(esp_wifi_stop));
    arch_restart();
  });
}

}  // namespace esphome::c6_update
