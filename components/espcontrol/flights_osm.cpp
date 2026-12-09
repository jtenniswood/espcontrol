#include "esphome/core/defines.h"
#if defined(USE_ESP_IDF) && defined(USE_LVGL) && defined(USE_ARTWORK_IMAGE_PNG_SUPPORT)
#include "flights_osm.h"
#include "panel_flash_layout.h"

#include <atomic>
#include <cstdio>
#include <ctime>
#include <memory>
#include <new>
#include <strings.h>

#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_partition.h"
#include "esp_rom_crc.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "pngle.h"
#include "src/misc/cache/instance/lv_image_cache.h"

namespace espcontrol::flights_radar::osm {
namespace {
constexpr char TAG[] = "radar.osm";
constexpr size_t SECTOR = 4096;
constexpr size_t MAX_PNG = PANEL_TILE_SLOT_BYTES - SECTOR;
constexpr size_t FRAME_BYTES = SIDE * SIDE * sizeof(uint16_t);
constexpr uint32_t WEEK = 7 * 24 * 3600;
constexpr uint32_t MAGIC = 0x314d534f;
static_assert(CACHE_GRID * CACHE_GRID == PANEL_TILE_SLOTS);
static_assert(PANEL_TILE_SLOT_BYTES % SECTOR == 0 && PANEL_TILE_CACHE_OFFSET % SECTOR == 0);

struct Record {
  uint32_t magic{MAGIC}, zoom{}, x{}, y{}, size{}, crc{};
  int64_t expires{};
  char etag[96]{};
  uint32_t checksum{};
};
static_assert(sizeof(Record) < SECTOR);
uint32_t checksum(const Record& r) {
  return esp_rom_crc32_le(0, reinterpret_cast<const uint8_t*>(&r), offsetof(Record, checksum));
}
size_t offset(Tile t) { return PANEL_TILE_CACHE_OFFSET + t.slot() * PANEL_TILE_SLOT_BYTES; }

bool read_cached(const esp_partition_t* part, Tile t, Record& r, uint8_t* png) {
  return esp_partition_read(part, offset(t), &r, sizeof(r)) == ESP_OK &&
         r.magic == MAGIC && r.checksum == checksum(r) && r.zoom == unsigned(t.zoom) &&
         r.x == unsigned(t.x) && r.y == unsigned(t.y) && r.size > 0 && r.size <= MAX_PNG &&
         !r.etag[sizeof(r.etag) - 1] &&
         esp_partition_read(part, offset(t) + SECTOR, png, r.size) == ESP_OK &&
         esp_rom_crc32_le(0, png, r.size) == r.crc;
}

// Dedicated metadata sector permits a 304 to renew a tile without rewriting
// its pixels. Publish the checksummed record last, so interrupted writes miss.
bool save(const esp_partition_t* part, Tile t, Record& r, const uint8_t* png) {
  const size_t base = offset(t);
  if (esp_partition_erase_range(part, base, SECTOR) != ESP_OK) return false;
  if (png) {
    const size_t bytes = (r.size + SECTOR - 1) / SECTOR * SECTOR;
    if (esp_partition_erase_range(part, base + SECTOR, bytes) != ESP_OK ||
        esp_partition_write(part, base + SECTOR, png, r.size) != ESP_OK) return false;
    r.crc = esp_rom_crc32_le(0, png, r.size);
  }
  r.checksum = checksum(r);
  return esp_partition_write(part, base, &r, sizeof(r)) == ESP_OK;
}

struct Response {
  uint8_t* bytes;
  size_t size{};
  uint32_t max_age{WEEK}, age{};
  bool no_store{}, revalidate{};
  char etag[96]{};
};

esp_err_t receive(esp_http_client_event_t* event) {
  auto& r = *static_cast<Response*>(event->user_data);
  if (event->event_id == HTTP_EVENT_ON_HEADER) {
    const char *key = event->header_key, *value = event->header_value;
    if (!strcasecmp(key, "ETag") && std::strlen(value) < sizeof(r.etag) && !std::strpbrk(value, "\r\n"))
      std::strcpy(r.etag, value);
    else if (!strcasecmp(key, "Age")) r.age = std::strtoul(value, nullptr, 10);
    else if (!strcasecmp(key, "Cache-Control")) {
      if (const char* age = strcasestr(value, "max-age=")) r.max_age = std::strtoul(age + 8, nullptr, 10);
      r.no_store |= strcasestr(value, "no-store") != nullptr;
      r.revalidate |= strcasestr(value, "no-cache") != nullptr;
    }
  } else if (event->event_id == HTTP_EVENT_ON_DATA && event->data_len > 0) {
    if (size_t(event->data_len) > MAX_PNG - r.size) return ESP_FAIL;
    std::memcpy(r.bytes + r.size, event->data, event->data_len);
    r.size += event->data_len;
  }
  return ESP_OK;
}

struct Download {
  esp_http_client_handle_t client{};
  Response response{nullptr};
  ~Download() { if (client) esp_http_client_cleanup(client); }
  int get(Tile tile, const char* etag, uint8_t* destination) {
    response = Response{destination};
    char url[96];
    std::snprintf(url, sizeof(url), "https://tile.openstreetmap.org/%d/%d/%d.png", tile.zoom, tile.x, tile.y);
    if (!client) {
      esp_http_client_config_t config{};
      config.url = url;
      config.user_agent = "EspControl/1.0 (https://espcontrol.app/; Flight Radar)";
      config.crt_bundle_attach = esp_crt_bundle_attach;
      config.disable_auto_redirect = true;
      config.event_handler = receive;
      config.user_data = &response;
      config.timeout_ms = 10000;
      config.buffer_size = 4096;
      client = esp_http_client_init(&config);
      if (!client) return -1;
    } else if (esp_http_client_set_url(client, url) != ESP_OK) return -1;
    if (etag && *etag) esp_http_client_set_header(client, "If-None-Match", etag);
    else esp_http_client_delete_header(client, "If-None-Match");
    if (esp_http_client_perform(client) != ESP_OK) return -1;
    return esp_http_client_get_status_code(client);
  }
};

struct Decoded {
  uint16_t pixels[TILE * TILE];
  bool complete;
};

bool decode(const uint8_t* bytes, size_t length, Decoded& tile) {
  // Reject unexpected dimensions before the decoder allocates scanlines.
  static constexpr uint8_t header[] = {137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,1,0,0,0,1,0};
  if (length < 33 || std::memcmp(bytes, header, sizeof(header))) return false;
  auto* png = static_cast<pngle_t*>(heap_caps_calloc(1, PNGLE_T_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!png) return false;
  pngle_reset(png);
  tile.complete = false;
  std::memset(tile.pixels, 0, sizeof(tile.pixels));
  pngle_set_user_data(png, &tile);
  pngle_set_draw_callback(png, [](pngle_t* p, uint32_t x, uint32_t y, uint32_t, uint32_t, const uint8_t* rgba) {
    if (x < TILE && y < TILE) static_cast<Decoded*>(pngle_get_user_data(p))->pixels[y * TILE + x] = dark_pixel(rgba);
  });
  pngle_set_done_callback(png, [](pngle_t* p) { static_cast<Decoded*>(pngle_get_user_data(p))->complete = true; });
  const bool ok = pngle_feed(png, bytes, length) == static_cast<int>(length) && tile.complete;
  pngle_reset(png);
  heap_caps_free(png);
  return ok;
}

template<class T> using Buffer = std::unique_ptr<T, decltype(&heap_caps_free)>;
template<class T> Buffer<T> allocate(size_t bytes = sizeof(T)) {
  return Buffer<T>(static_cast<T*>(heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)), heap_caps_free);
}

struct Loader {
  const esp_partition_t* part{esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "card_images")};
  Buffer<uint8_t> data{allocate<uint8_t>(MAX_PNG)};
  Buffer<Decoded> decoded{allocate<Decoded>()};
  Download download;
  unsigned hits{}, requests{};
  uint32_t refresh{WEEK};

  bool load(Tile t) {
    Record old;
    const bool cached = read_cached(part, t, old, data.get());
    const auto now = std::time(nullptr);
    if (cached && old.expires > now && decode(data.get(), old.size, *decoded)) {
      ++hits;
      refresh = std::min<int64_t>(refresh, old.expires - now);
      return true;
    }
    if (requests++) vTaskDelay(pdMS_TO_TICKS(250));
    const int status = download.get(t, cached ? old.etag : nullptr, data.get());
    const auto& response = download.response;
    Record r;
    if (status == 304 && cached && read_cached(part, t, old, data.get())) {
      r = old;
    } else if (status == 200 && response.size) {
      r.zoom = t.zoom;
      r.x = t.x;
      r.y = t.y;
      r.size = response.size;
    } else {
      ESP_LOGW(TAG, "Tile request failed (%d)", status);
      return false;
    }
    if (!decode(data.get(), r.size, *decoded)) {
      ESP_LOGW(TAG, "Invalid map tile");
      return false;
    }
    const uint32_t lifetime = response.revalidate || response.age >= response.max_age ? 0 : response.max_age - response.age;
    r.expires = static_cast<int64_t>(now) + lifetime;
    refresh = std::min(refresh, lifetime);
    if (response.etag[0]) std::strcpy(r.etag, response.etag);
    if (!response.no_store && !save(part, t, r, status == 304 ? nullptr : data.get())) {
      ESP_LOGW(TAG, "Tile cache write failed");
      return false;
    }
    return true;
  }
  bool render(const Viewport& v, uint16_t* pixels, const std::atomic<bool>& cancelled) {
    if (!data || !decoded || !pixels || !part || part->size != PANEL_DATA_PARTITION_BYTES ||
        part->subtype != 0x40 || part->encrypted) return false;
    for (int y = v.first_y; y <= v.last_y; ++y) {
      for (int x = v.first_x; x <= v.last_x; ++x) {
        if (cancelled.load() || !load(v.tile(x, y))) return false;
        blit(v, x, y, decoded->pixels, pixels);
        vTaskDelay(1);
      }
    }
    return true;
  }
};
}  // namespace

struct Map::Job {
  std::atomic<unsigned> references{2};
  std::atomic<bool> cancelled{false}, done{false};
  Viewport viewport;
  Buffer<uint16_t> pixels{nullptr, heap_caps_free};
  uint32_t refresh{};
  void release() {
    if (references.fetch_sub(1) == 1) delete this;
  }
};

void Map::work(void* arg) {
  auto& job = *static_cast<Job*>(arg);
  {
    Loader loader;
    job.pixels = allocate<uint16_t>(FRAME_BYTES);
    if (loader.render(job.viewport, job.pixels.get(), job.cancelled)) {
      job.refresh = std::max<uint32_t>(3600, loader.refresh);
      ESP_LOGI(TAG, "Map ready: %u cached, %u HTTP requests", loader.hits, loader.requests);
    } else {
      if (!job.cancelled.load()) ESP_LOGW(TAG, "Map unavailable, will retry later");
      job.pixels.reset();
    }
  }
  job.done.store(true);
  job.release();
  vTaskDelete(nullptr);
}

Map::~Map() {
  clear();
  if (job_) job_->release();
}

void Map::clear() {
  located_ = false;
  if (job_) job_->cancelled.store(true);
  if (frame_.data) {
    lv_image_cache_drop(&frame_);
    heap_caps_free(const_cast<uint8_t*>(frame_.data));
    frame_ = {};
  }
}

void Map::locate(std::string_view latitude, std::string_view longitude) {
  Center next;
  if (!coordinate(latitude, 85, next.latitude) || !coordinate(longitude, 180, next.longitude)) return;
  if (located_ && next == home_) return;
  clear();
  home_ = next;
  located_ = true;
  next_check_ = esphome::millis() + 1000;
}

bool Map::poll() {
  const uint32_t now = esphome::millis();
  if (job_) {
    if (!job_->done.load()) return false;
    const bool publish = !job_->cancelled.load() && job_->pixels;
    if (publish) {
      if (frame_.data) {
        lv_image_cache_drop(&frame_);
        heap_caps_free(const_cast<uint8_t*>(frame_.data));
      }
      frame_.header.magic = LV_IMAGE_HEADER_MAGIC;
      frame_.header.cf = LV_COLOR_FORMAT_RGB565;
      frame_.header.w = frame_.header.h = SIDE;
      frame_.header.stride = SIDE * 2;
      frame_.data = reinterpret_cast<const uint8_t*>(job_->pixels.release());
      frame_.data_size = FRAME_BYTES;
      next_check_ = now + job_->refresh * 1000;
    }
    job_->release();
    job_ = nullptr;
    return publish;
  }
  if (!located_ || static_cast<int32_t>(now - next_check_) < 0 || std::time(nullptr) < 1700000000) return false;
  next_check_ = now + 300000;
  auto* job = new (std::nothrow) Job;
  if (!job) return false;
  // Flash erase/write requires an internal task stack, even when image data
  // and the TLS workspace are in external RAM.
  if (!job->viewport.init(home_) || xTaskCreate(work, "radar_map", 9216, job, 1, nullptr) != pdPASS) {
    delete job;
    ESP_LOGW(TAG, "Could not start map worker");
    return false;
  }
  job_ = job;
  return false;
}
}  // namespace espcontrol::flights_radar::osm
#endif
