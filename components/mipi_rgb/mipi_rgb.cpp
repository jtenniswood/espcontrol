#if defined(USE_ESP32_VARIANT_ESP32S3) || defined(USE_ESP32_VARIANT_ESP32P4)
#include "mipi_rgb.h"
#include "rgb_photo_blend.h"
#include "esp_heap_caps.h"
#include "esphome/core/gpio.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include <cinttypes>
#include <driver/gpio.h>
#include <esp_lcd_panel_rgb.h>
#include <span>
#if defined(USE_MIPI_RGB_DOUBLE_BUFFER) && !defined(CONFIG_FREERTOS_UNICORE)
#include <esp_ipc.h>
#endif
#ifdef USE_ESP32_VARIANT_ESP32S3
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#endif

namespace esphome::mipi_rgb {

static const uint8_t DELAY_FLAG = 0xFF;

// Maximum bytes to log for init commands (truncated if larger)
static constexpr size_t MIPI_RGB_MAX_CMD_LOG_BYTES = 64;
static constexpr uint8_t MADCTL_MY = 0x80;     // Bit 7 Bottom to top
static constexpr uint8_t MADCTL_MX = 0x40;     // Bit 6 Right to left
static constexpr uint8_t MADCTL_MV = 0x20;     // Bit 5 Swap axes
static constexpr uint8_t MADCTL_ML = 0x10;     // Bit 4 Refresh bottom to top
static constexpr uint8_t MADCTL_BGR = 0x08;    // Bit 3 Blue-Green-Red pixel order
static constexpr uint8_t MADCTL_XFLIP = 0x02;  // Mirror the display horizontally
static constexpr uint8_t MADCTL_YFLIP = 0x01;  // Mirror the display vertically

void MipiRgb::setup_enables_() {
  if (!this->enable_pins_.empty()) {
    for (auto *pin : this->enable_pins_) {
      pin->setup();
      pin->digital_write(true);
    }
    delay(10);
  }
  if (this->reset_pin_ != nullptr) {
    this->reset_pin_->setup();
    this->reset_pin_->digital_write(true);
    delay(5);
    this->reset_pin_->digital_write(false);
    delay(5);
    this->reset_pin_->digital_write(true);
  }
}

#ifdef USE_SPI
void MipiRgbSpi::setup() {
  this->setup_enables_();
  this->spi_setup();
  this->write_init_sequence_();
  this->common_setup_();
}
void MipiRgbSpi::write_command_(uint8_t value) {
  this->enable();
  if (this->dc_pin_ == nullptr) {
    this->write(value, 9);
  } else {
    this->dc_pin_->digital_write(false);
    this->write_byte(value);
    this->dc_pin_->digital_write(true);
  }
  this->disable();
}

void MipiRgbSpi::write_data_(uint8_t value) {
  this->enable();
  if (this->dc_pin_ == nullptr) {
    this->write(value | 0x100, 9);
  } else {
    this->dc_pin_->digital_write(true);
    this->write_byte(value);
  }
  this->disable();
}

/**
 * this relies upon the init sequence being well-formed, which is guaranteed by the Python init code.
 */

void MipiRgbSpi::write_init_sequence_() {
  size_t index = 0;
  auto &vec = this->init_sequence_;
  while (index != vec.size()) {
    if (vec.size() - index < 2) {
      this->mark_failed(LOG_STR("Malformed init sequence"));
      return;
    }
    uint8_t cmd = vec[index++];
    uint8_t x = vec[index++];
    if (x == DELAY_FLAG) {
      ESP_LOGD(TAG, "Delay %dms", cmd);
      delay(cmd);
    } else {
      uint8_t num_args = x & 0x7F;
      if (vec.size() - index < num_args) {
        this->mark_failed(LOG_STR("Malformed init sequence"));
        return;
      }
      if (cmd == SLEEP_OUT) {
        delay(120);  // NOLINT
      }
      const auto *ptr = vec.data() + index;
      char hex_buf[format_hex_pretty_size(MIPI_RGB_MAX_CMD_LOG_BYTES)];
      ESP_LOGD(TAG, "Write command %02X, length %d, byte(s) %s", cmd, num_args,
               format_hex_pretty_to(hex_buf, ptr, num_args, '.'));
      index += num_args;
      this->write_command_(cmd);
      while (num_args-- != 0)
        this->write_data_(*ptr++);
      if (cmd == SLEEP_OUT)
        delay(10);
    }
  }
  // this->spi_teardown();  // SPI not needed after this
  this->init_sequence_.clear();
  delay(10);
}

void MipiRgbSpi::dump_config() {
  MipiRgb::dump_config();
  LOG_PIN("  CS Pin: ", this->cs_);
  LOG_PIN("  DC Pin: ", this->dc_pin_);
  ESP_LOGCONFIG(TAG, "  SPI Data rate: %uMHz", (unsigned) (this->data_rate_ / 1000000));
}

#endif  // USE_SPI

void MipiRgb::setup() {
  this->setup_enables_();
  this->common_setup_();
}

using RgbPanelConfigure = esp_err_t (*)(esp_lcd_panel_handle_t, void *);

static esp_err_t setup_rgb_panel(const esp_lcd_rgb_panel_config_t &config, esp_lcd_panel_handle_t &handle,
                                 RgbPanelConfigure configure, void *context) {
  esp_err_t err = esp_lcd_new_rgb_panel(&config, &handle);
  if (err != ESP_OK)
    return err;
  if (configure != nullptr)
    err = configure(handle, context);
  if (err == ESP_OK)
    err = esp_lcd_panel_reset(handle);
  if (err == ESP_OK)
    err = esp_lcd_panel_init(handle);
  if (err != ESP_OK) {
    // Free the interrupts on the same core that allocated them.
    esp_lcd_panel_del(handle);
    handle = nullptr;
  }
  return err;
}

#ifdef USE_ESP32_VARIANT_ESP32S3
struct RgbPanelSetup {
  const esp_lcd_rgb_panel_config_t &config;
  esp_lcd_panel_handle_t &handle;
  RgbPanelConfigure configure;
  void *context;
  SemaphoreHandle_t done;
  esp_err_t result;
};

static void setup_rgb_panel_task(void *arg) {
  auto &setup = *static_cast<RgbPanelSetup *>(arg);
  setup.result = setup_rgb_panel(setup.config, setup.handle, setup.configure, setup.context);
  xSemaphoreGive(setup.done);
  vTaskDelete(nullptr);
}

static esp_err_t setup_rgb_panel_on_core_0(const esp_lcd_rgb_panel_config_t &config,
                                         esp_lcd_panel_handle_t &handle,
                                         RgbPanelConfigure configure, void *context) {
  // Allocate the LCD and DMA interrupts on core 0, away from LVGL and image decoding.
  SemaphoreHandle_t done = xSemaphoreCreateBinary();
  if (done == nullptr)
    return ESP_ERR_NO_MEM;

  RgbPanelSetup setup{config, handle, configure, context, done, ESP_ERR_NO_MEM};
  if (xTaskCreatePinnedToCore(setup_rgb_panel_task, "rgb_lcd_init", 4096, &setup, 5, nullptr, 0) == pdPASS) {
    xSemaphoreTake(done, portMAX_DELAY);
  }
  vSemaphoreDelete(done);
  return setup.result;
}
#endif

void MipiRgb::common_setup_() {
  esp_lcd_rgb_panel_config_t config{};
  config.flags.fb_in_psram = 1;
  // Zero selects direct framebuffer DMA; a positive count uses CPU-filled
  // internal bounce buffers between PSRAM and the display peripheral.
  config.bounce_buffer_size_px = this->width_ * this->bounce_buffer_rows_;
  config.num_fbs = 1;
  config.timings.h_res = this->width_;
  config.timings.v_res = this->height_;
  config.timings.hsync_pulse_width = this->hsync_pulse_width_;
  config.timings.hsync_back_porch = this->hsync_back_porch_;
  config.timings.hsync_front_porch = this->hsync_front_porch_;
  config.timings.vsync_pulse_width = this->vsync_pulse_width_;
  config.timings.vsync_back_porch = this->vsync_back_porch_;
  config.timings.vsync_front_porch = this->vsync_front_porch_;
  config.timings.flags.pclk_active_neg = this->pclk_inverted_;
  config.timings.pclk_hz = this->pclk_frequency_;
  config.clk_src = LCD_CLK_SRC_PLL160M;
  size_t data_pin_count = sizeof(this->data_pins_) / sizeof(this->data_pins_[0]);
  for (size_t i = 0; i != data_pin_count; i++) {
    config.data_gpio_nums[i] = static_cast<gpio_num_t>(this->data_pins_[i]->get_pin());
  }
  config.data_width = data_pin_count;
  config.disp_gpio_num = GPIO_NUM_NC;
  if (this->hsync_pin_) {
    config.hsync_gpio_num = static_cast<gpio_num_t>(this->hsync_pin_->get_pin());
  } else {
    config.hsync_gpio_num = GPIO_NUM_NC;
  }
  if (this->vsync_pin_) {
    config.vsync_gpio_num = static_cast<gpio_num_t>(this->vsync_pin_->get_pin());
  } else {
    config.vsync_gpio_num = GPIO_NUM_NC;
  }
  if (this->de_pin_) {
    config.de_gpio_num = static_cast<gpio_num_t>(this->de_pin_->get_pin());
  } else {
    config.de_gpio_num = GPIO_NUM_NC;
  }
  config.pclk_gpio_num = static_cast<gpio_num_t>(this->pclk_pin_->get_pin());
  this->panel_rotation_valid_ = false;
#ifdef USE_ESP32_VARIANT_ESP32S3
  auto setup = setup_rgb_panel_on_core_0;
#else
  auto setup = setup_rgb_panel;
#endif
  esp_err_t err = ESP_OK;
#ifdef USE_MIPI_RGB_DOUBLE_BUFFER
  if (this->double_buffered_) {
    config.num_fbs = 2;
    err = setup(config, this->handle_, configure_frame_buffers_, this);
    if (err == ESP_OK) {
      ESP_LOGCONFIG(TAG, "RGB double buffering enabled");
    } else {
      ESP_LOGW(TAG, "Double buffering unavailable (%s); using one framebuffer", esp_err_to_name(err));
      this->double_buffered_ = false;
      config.num_fbs = 1;
    }
  }
  if (!this->double_buffered_)
#endif
    err = setup(config, this->handle_, nullptr, nullptr);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "lcd setup failed: %s", esp_err_to_name(err));
    this->mark_failed(LOG_STR("lcd setup failed"));
    return;
  }
  ESP_LOGCONFIG(TAG, "MipiRgb setup complete: pclk=%" PRIu32 "Hz bounce_rows=%u", this->pclk_frequency_,
                this->bounce_buffer_rows_);
}

#ifdef USE_MIPI_RGB_DOUBLE_BUFFER
esp_err_t MipiRgb::configure_frame_buffers_(esp_lcd_panel_handle_t panel, void *context) {
  auto *display = static_cast<MipiRgb *>(context);
  void *front = nullptr;
  void *back = nullptr;
  auto err = esp_lcd_rgb_panel_get_frame_buffer(panel, 2, &front, &back);
  if (err != ESP_OK)
    return err;

  const size_t bytes = display->width_ * display->height_ * sizeof(uint16_t);
  std::memset(front, 0, bytes);
  std::memset(back, 0, bytes);
  display->frames_.reset(static_cast<uint16_t *>(front), static_cast<uint16_t *>(back),
                         display->width_, display->height_);
  display->frame_done_ = xSemaphoreCreateBinaryStatic(&display->frame_done_storage_);
  esp_lcd_rgb_panel_event_callbacks_t callbacks{};
  display->frame_isr_core_ = xPortGetCoreID();
  callbacks.on_frame_buf_complete = frame_complete_;
  return esp_lcd_rgb_panel_register_event_callbacks(panel, &callbacks, context);
}

bool IRAM_ATTR MipiRgb::frame_complete_(esp_lcd_panel_handle_t,
                                       const esp_lcd_rgb_panel_event_data_t *, void *context) {
  auto *display = static_cast<MipiRgb *>(context);
  BaseType_t woken = pdFALSE;
  xSemaphoreGiveFromISR(display->frame_done_, &woken);
  return woken == pdTRUE;
}

bool MipiRgb::prepare_clock_frame() {
  if (!this->double_buffered_ || this->is_failed() || this->frame_active_ || this->frame_pending_ ||
      this->photo_to_ || this->pending_photo_duration_ms_ || this->frames_.dirty() || !this->frames_.available())
    return false;
  this->frames_.clear_back();
  this->clock_frame_ = true;
  return true;
}

void MipiRgb::begin_frame() {
  if (!this->double_buffered_ || this->frame_active_ || this->is_failed()) return;
  // A new drag frame or a wake can arrive before scanout completes.
  // Never write into the old front buffer until the ISR has released it.
  if (this->frame_pending_) this->finish_frame_(true);
  if (this->is_failed()) return;
  this->frame_active_ = true;
  if (this->clock_frame_) {
    this->frames_.overwrite_full_frame();
    this->frame_phase_started_ = millis();
  }
}

void MipiRgb::submit_frame_(void *context) {
  auto &submission = *static_cast<FrameSubmission *>(context);
  auto *display = submission.display;
  submission.result = esp_lcd_panel_draw_bitmap(display->handle_, 0, 0, display->width_, display->height_,
                                                submission.pixels);
  // The bounce ISR runs on this core. A callback from before the switch can
  // finish before this drain, but it cannot straddle it.
  xSemaphoreTake(display->frame_done_, 0);
}

uint32_t MipiRgb::frame_completion_timeout_ms_() const {
  const uint64_t horizontal = this->width_ + this->hsync_pulse_width_ +
                              this->hsync_back_porch_ + this->hsync_front_porch_;
  const uint64_t vertical = this->height_ + this->vsync_pulse_width_ +
                            this->vsync_back_porch_ + this->vsync_front_porch_;
  const uint64_t frame_ms = (horizontal * vertical * 1000 + this->pclk_frequency_ - 1) / this->pclk_frequency_;
  // Allow two full scan periods plus margin for clock rounding and scheduler ticks.
  return 2 * frame_ms + 20;
}

void MipiRgb::end_frame(bool defer_wait) {
  if (!this->frame_active_ || this->is_failed()) {
    this->clock_frame_ = false;
    return;
  }
  this->frame_active_ = false;
  if (this->pending_photo_duration_ms_ && (this->photo_to_ ? this->photo_target_.dirty() : this->frames_.dirty())) {
    this->photo_duration_ms_ = this->pending_photo_duration_ms_;
    this->pending_photo_duration_ms_ = 0;
    this->start_photo_fade_();
  }
  if (this->photo_to_) {
    this->photo_target_.reset(this->photo_to_, this->photo_to_, this->width_, this->height_);
    return;
  }
  if (this->frames_.dirty()) this->present_frame_(defer_wait);
  this->clock_frame_ = false;
}

void MipiRgb::present_frame_(bool defer_wait) {
  FrameSubmission submission{this, this->frames_.prepare_present()};
#ifndef CONFIG_FREERTOS_UNICORE
  if (xPortGetCoreID() != this->frame_isr_core_) {
    // Submit and discard old signals on the interrupt core. Wait for the new
    // signal on the application core, since blocking inside an IPC task is unsafe.
    auto err = esp_ipc_call_blocking(this->frame_isr_core_, submit_frame_, &submission);
    if (err != ESP_OK)
      submission.result = err;
  } else
#endif
  {
    submit_frame_(&submission);
  }
  if (submission.result != ESP_OK) {
    this->mark_failed(LOG_STR("Could not present RGB frame"));
    return;
  }
  if (this->clock_frame_)
    ESP_LOGD("display_mode", "Clock content rendered in %u ms", unsigned(millis() - this->frame_phase_started_));
  this->frame_phase_started_ = millis();
  this->frame_pending_ = true;
  if (!this->clock_frame_ && !defer_wait) this->finish_frame_(true);
}

bool MipiRgb::frame_ready() {
  if (this->frame_pending_) this->finish_frame_(false);
  return !this->frame_pending_;
}

void MipiRgb::finish_frame_(bool block) {
  const uint32_t timeout = this->frame_completion_timeout_ms_();
  const uint32_t elapsed = millis() - this->frame_phase_started_;
  const uint32_t remaining = block && elapsed < timeout ? timeout - elapsed : 0;
  if (xSemaphoreTake(this->frame_done_, pdMS_TO_TICKS(remaining)) != pdTRUE) {
    if (!block && elapsed < timeout) return;
    this->frame_pending_ = false;
    this->mark_failed(LOG_STR("RGB frame completion timed out"));
    return;
  }
  this->frame_pending_ = false;
  this->frames_.complete();
#ifdef ESPCONTROL_S3_SCREEN_CAPTURE
  this->frame_presented_ = true;
#endif
}

void MipiRgb::screensaver_photo_ready(bool cached, bool animated, bool crossfade, uint16_t duration_ms) {
  if (animated || !crossfade || duration_ms == 0) {
    this->reset_screensaver_photo();
    this->still_photo_visible_ = !animated;
    return;
  }
  if (this->still_photo_visible_ && !cached && this->double_buffered_ && !this->is_failed())
    this->pending_photo_duration_ms_ = duration_ms;
  this->still_photo_visible_ = true;
}

bool MipiRgb::allocate_photo_snapshots_() {
  constexpr size_t reserve = 96 * 1024;
  constexpr auto caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
  const size_t pixels = this->width_ * this->height_;
  const size_t chunks = this->photo_chunk_count_();
  const size_t bytes = pixels * sizeof(uint16_t);
  if (heap_caps_get_free_size(caps) < 2 * bytes + chunks * sizeof(*this->photo_from_) + reserve) {
    ESP_LOGW(TAG, "Insufficient PSRAM for photo crossfade");
    return false;
  }
  // LVGL writes into the incoming snapshot as a single surface. Allocate it
  // first, then use smaller blocks for the outgoing pixels, which are read in order.
  this->photo_to_ = static_cast<uint16_t *>(heap_caps_malloc(bytes, caps));
  if (!this->photo_to_) {
    ESP_LOGW(TAG, "Could not allocate incoming photo crossfade snapshot");
    return false;
  }
  this->photo_from_ = static_cast<uint16_t **>(heap_caps_calloc(chunks, sizeof(*this->photo_from_), caps));
  if (!this->photo_from_) {
    ESP_LOGW(TAG, "Could not allocate photo crossfade block table");
    return false;
  }
  for (size_t chunk = 0, offset = 0; offset < pixels; ++chunk, offset += PHOTO_CHUNK_PIXELS) {
    const size_t count = std::min(pixels - offset, PHOTO_CHUNK_PIXELS);
    this->photo_from_[chunk] = static_cast<uint16_t *>(heap_caps_malloc(count * sizeof(uint16_t), caps));
    if (!this->photo_from_[chunk]) {
      ESP_LOGW(TAG, "Could not allocate outgoing photo crossfade snapshot block");
      return false;
    }
  }
  return true;
}

void MipiRgb::start_photo_fade_() {
  const size_t pixels = this->width_ * this->height_;
  if (!this->photo_to_) {
    if (!this->allocate_photo_snapshots_()) {
      this->release_photo_fade_();
      return;
    }
    // Both snapshots already include the panel rotation, dimming and overlays.
    std::memcpy(this->photo_to_, this->frames_.prepare_present(), pixels * sizeof(uint16_t));
  }
  // A newer slide can interrupt a fade. Start from what the LCD is actually scanning.
  const uint16_t *front = this->frames_.front();
  for (size_t chunk = 0, offset = 0; offset < pixels; ++chunk, offset += PHOTO_CHUNK_PIXELS) {
    const size_t count = std::min(pixels - offset, PHOTO_CHUNK_PIXELS);
    std::memcpy(this->photo_from_[chunk], front + offset, count * sizeof(uint16_t));
  }
  this->photo_started_ = this->photo_last_present_ = millis();
  this->photo_max_gap_ = this->photo_frames_ = 0;
  this->photo_loop_.start();
}

void MipiRgb::draw_photo_fade_() {
  const uint32_t duration = this->photo_duration_ms_;
  const uint32_t elapsed = millis() - this->photo_started_;
  const size_t pixels = this->width_ * this->height_;
  uint16_t *out = this->frames_.overwrite_full_frame();
  if (elapsed >= duration) {
    std::memcpy(out, this->photo_to_, pixels * sizeof(*out));
  } else {
    const uint32_t weight = std::clamp<uint32_t>((elapsed * 32 + duration / 2) / duration, 1, 31);
    for (size_t chunk = 0, offset = 0; offset < pixels; ++chunk, offset += PHOTO_CHUNK_PIXELS) {
      const size_t count = std::min(pixels - offset, PHOTO_CHUNK_PIXELS);
      blend_photo_frame(this->photo_from_[chunk], this->photo_to_ + offset, out + offset, count, weight);
    }
  }
  this->present_frame_();  // Waits for scanout before recycling either LCD buffer.
  if (this->is_failed()) {
    this->release_photo_fade_();
    return;
  }
  const uint32_t now = millis();
  this->photo_max_gap_ = std::max(this->photo_max_gap_, now - this->photo_last_present_);
  this->photo_last_present_ = now;
  ++this->photo_frames_;
  if (elapsed >= duration) {
    ESP_LOGI(TAG, "Photo crossfade: %u frames in %u ms, longest gap %u ms",
             (unsigned) this->photo_frames_, (unsigned) (now - this->photo_started_), (unsigned) this->photo_max_gap_);
    this->release_photo_fade_();
  }
}

void MipiRgb::release_photo_fade_() {
  this->photo_loop_.stop();
  this->photo_target_.reset(nullptr, nullptr, 0, 0);
  if (this->photo_from_) {
    for (size_t chunk = 0; chunk < this->photo_chunk_count_(); ++chunk)
      heap_caps_free(this->photo_from_[chunk]);
    heap_caps_free(this->photo_from_);
    this->photo_from_ = nullptr;
  }
  heap_caps_free(this->photo_to_);
  this->photo_to_ = nullptr;
}

void MipiRgb::reset_screensaver_photo() {
  this->still_photo_visible_ = false;
  this->pending_photo_duration_ms_ = 0;
  if (!this->photo_to_) return;
  // Restore LVGL's logical base for subsequent partial updates.
  const size_t bytes = this->width_ * this->height_ * sizeof(uint16_t);
  std::memcpy(this->frames_.overwrite_full_frame(), this->photo_to_, bytes);
  this->release_photo_fade_();
  if (!this->frame_active_ && !this->is_failed()) this->present_frame_();
}

#ifdef ESPCONTROL_S3_SCREEN_CAPTURE
bool MipiRgb::copy_presented_frame(uint8_t *output, size_t size) const {
  const size_t frame_size = this->width_ * this->height_ * sizeof(uint16_t);
  if (this->is_failed() || !this->frame_presented_ || size != frame_size)
    return false;
  std::memcpy(output, this->frames_.front(), frame_size);
  return true;
}
#endif

#endif

void MipiRgb::loop() {
#ifdef USE_MIPI_RGB_DOUBLE_BUFFER
  // Poll without blocking touch delivery. begin_frame() still fences buffer
  // reuse if LVGL starts another refresh before the interrupt arrives.
  if (this->frame_pending_) this->finish_frame_(false);
  if (this->photo_to_ && !this->frame_active_ && !this->is_failed()) this->draw_photo_fade_();
#endif
}

void MipiRgb::update() {
  if (this->is_failed())
    return;
  if (this->auto_clear_enabled_) {
    this->clear();
  }
  if (this->show_test_card_) {
    this->test_card();
  } else if (this->page_ != nullptr) {
    this->page_->get_writer()(*this);
  } else if (this->writer_.has_value()) {
    (*this->writer_)(*this);
  } else {
    this->stop_poller();
  }
  if (this->buffer_ == nullptr || this->x_low_ > this->x_high_ || this->y_low_ > this->y_high_)
    return;
  ESP_LOGV(TAG, "x_low %d, y_low %d, x_high %d, y_high %d", this->x_low_, this->y_low_, this->x_high_, this->y_high_);
  int w = this->x_high_ - this->x_low_ + 1;
  int h = this->y_high_ - this->y_low_ + 1;
  this->write_to_display_(this->x_low_, this->y_low_, w, h, reinterpret_cast<const uint8_t *>(this->buffer_),
                          this->x_low_, this->y_low_, this->width_ - w - this->x_low_, true);
  // invalidate watermarks
  this->x_low_ = this->width_;
  this->y_low_ = this->height_;
  this->x_high_ = 0;
  this->y_high_ = 0;
}

#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 11, 0)
void MipiRgb::draw_pixels_internal(int x_start, int y_start, int w, int h, const uint8_t *ptr,
                                   display::ColorBitness bitness, bool big_endian, int x_offset, int y_offset, int x_pad) {
#else
void MipiRgb::draw_pixels_at(int x_start, int y_start, int w, int h, const uint8_t *ptr, display::ColorOrder order,
                             display::ColorBitness bitness, bool big_endian, int x_offset, int y_offset, int x_pad) {
#endif
  if (w <= 0 || h <= 0 || this->is_failed())
    return;
  // if color mapping is required, pass the buck.
  // note that endianness is not considered here - it is assumed to match!
  if (bitness != display::COLOR_BITNESS_565) {
#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 11, 0)
    Display::draw_pixels_internal(x_start, y_start, w, h, ptr, bitness, big_endian, x_offset, y_offset, x_pad);
#else
    Display::draw_pixels_at(x_start, y_start, w, h, ptr, order, bitness, big_endian, x_offset, y_offset, x_pad);
#endif
    this->write_to_display_(x_start, y_start, w, h, reinterpret_cast<const uint8_t *>(this->buffer_), x_start, y_start,
                            this->width_ - w - x_start, true);
  } else {
    this->write_to_display_(x_start, y_start, w, h, ptr, x_offset, y_offset, x_pad);
  }
}

bool MipiRgb::apply_panel_rotation_(display::DisplayRotation rotation) {
  if (this->panel_rotation_valid_ && this->panel_rotation_ == rotation)
    return true;
  const bool swap_xy = rotation == display::DISPLAY_ROTATION_90_DEGREES ||
                       rotation == display::DISPLAY_ROTATION_270_DEGREES;
  const bool mirror_x = rotation == display::DISPLAY_ROTATION_90_DEGREES ||
                        rotation == display::DISPLAY_ROTATION_180_DEGREES;
  const bool mirror_y = rotation == display::DISPLAY_ROTATION_180_DEGREES ||
                        rotation == display::DISPLAY_ROTATION_270_DEGREES;
  // IDF folds this transform into its existing copy to the RGB framebuffer.
  // LVGL therefore needs neither a rotation buffer nor a second PSRAM copy.
  auto err = esp_lcd_panel_swap_xy(this->handle_, swap_xy);
  if (err == ESP_OK)
    err = esp_lcd_panel_mirror(this->handle_, mirror_x, mirror_y);
  if (err != ESP_OK) {
    this->panel_rotation_valid_ = false;
    ESP_LOGE(TAG, "RGB framebuffer rotation failed: %s", esp_err_to_name(err));
    return false;
  }
  this->panel_rotation_ = rotation;
  this->panel_rotation_valid_ = true;
  return true;
}

void MipiRgb::write_to_display_(int x_start, int y_start, int w, int h, const uint8_t *ptr, int x_offset, int y_offset,
                                int x_pad, bool pre_rotated) {
#ifdef USE_MIPI_RGB_DOUBLE_BUFFER
  if (this->double_buffered_) {
    const bool standalone = !this->frame_active_;
    if (standalone) this->begin_frame();
    if (!this->frame_active_) return;
    const auto rotation = pre_rotated ? FrameRotation::NONE : static_cast<FrameRotation>(this->rotation_);
    auto &destination = this->photo_to_ ? this->photo_target_ : this->frames_;
    if (!destination.write(x_start, y_start, w, h, ptr, x_offset, y_offset, x_pad, rotation))
      ESP_LOGW(TAG, "Invalid buffered RGB draw area");
    if (standalone) this->end_frame();
    return;
  }
#endif
  // The pixel-at-a-time fallback already writes physical coordinates.
  if (!this->apply_panel_rotation_(pre_rotated ? display::DISPLAY_ROTATION_0_DEGREES : this->rotation_))
    return;
  esp_err_t err = ESP_OK;
  auto stride = (x_offset + w + x_pad) * 2;
  ptr += y_offset * stride + x_offset * 2;  // skip to the first pixel
  // x_ and y_offset are offsets into the source buffer, unrelated to our own offsets into the display.
  if (x_offset == 0 && x_pad == 0) {
    err = esp_lcd_panel_draw_bitmap(this->handle_, x_start, y_start, x_start + w, y_start + h, ptr);
  } else {
    // draw line by line
    for (int y = 0; y != h; y++) {
      err = esp_lcd_panel_draw_bitmap(this->handle_, x_start, y + y_start, x_start + w, y + y_start + 1, ptr);
      if (err != ESP_OK)
        break;
      ptr += stride;  // next line
    }
  }
  if (err != ESP_OK)
    ESP_LOGE(TAG, "lcd_lcd_panel_draw_bitmap failed: %s", esp_err_to_name(err));
}

bool MipiRgb::check_buffer_() {
  if (this->is_failed())
    return false;
  if (this->buffer_ != nullptr)
    return true;
  // this is dependent on the enum values.
  RAMAllocator<uint16_t> allocator;
  this->buffer_ = allocator.allocate(this->height_ * this->width_);
  if (this->buffer_ == nullptr) {
    this->mark_failed(LOG_STR("Could not allocate buffer for display!"));
    return false;
  }
  return true;
}

void MipiRgb::draw_pixel_at(int x, int y, Color color) {
  if (!this->get_clipping().inside(x, y) || this->is_failed())
    return;

  switch (this->rotation_) {
    case display::DISPLAY_ROTATION_0_DEGREES:
      break;
    case display::DISPLAY_ROTATION_90_DEGREES:
      std::swap(x, y);
      x = this->width_ - x - 1;
      break;
    case display::DISPLAY_ROTATION_180_DEGREES:
      x = this->width_ - x - 1;
      y = this->height_ - y - 1;
      break;
    case display::DISPLAY_ROTATION_270_DEGREES:
      std::swap(x, y);
      y = this->height_ - y - 1;
      break;
  }
  if (x >= this->get_width_internal() || x < 0 || y >= this->get_height_internal() || y < 0) {
    return;
  }
  if (!this->check_buffer_())
    return;
  size_t pos = (y * this->width_) + x;
  uint16_t new_color = convert_big_endian(display::ColorUtil::color_to_565(color));
  if (this->buffer_[pos] == new_color)
    return;
  this->buffer_[pos] = new_color;
  // low and high watermark may speed up drawing from buffer
  if (x < this->x_low_)
    this->x_low_ = x;
  if (y < this->y_low_)
    this->y_low_ = y;
  if (x > this->x_high_)
    this->x_high_ = x;
  if (y > this->y_high_)
    this->y_high_ = y;
}
void MipiRgb::fill(Color color) {
  if (!this->check_buffer_())
    return;

  // If clipping is active, fall back to base implementation
  if (this->get_clipping().is_set()) {
    Display::fill(color);
    return;
  }

  auto *ptr_16 = reinterpret_cast<uint16_t *>(this->buffer_);
  uint16_t new_color = convert_big_endian(display::ColorUtil::color_to_565(color));
  std::fill_n(ptr_16, this->width_ * this->height_, new_color);
  this->x_low_ = 0;
  this->y_low_ = 0;
  this->x_high_ = this->width_ - 1;
  this->y_high_ = this->height_ - 1;
}

int MipiRgb::get_width() {
  switch (this->rotation_) {
    case display::DISPLAY_ROTATION_90_DEGREES:
    case display::DISPLAY_ROTATION_270_DEGREES:
      return this->get_height_internal();
    case display::DISPLAY_ROTATION_0_DEGREES:
    case display::DISPLAY_ROTATION_180_DEGREES:
    default:
      return this->get_width_internal();
  }
}

int MipiRgb::get_height() {
  switch (this->rotation_) {
    case display::DISPLAY_ROTATION_0_DEGREES:
    case display::DISPLAY_ROTATION_180_DEGREES:
      return this->get_height_internal();
    case display::DISPLAY_ROTATION_90_DEGREES:
    case display::DISPLAY_ROTATION_270_DEGREES:
    default:
      return this->get_width_internal();
  }
}

static const char *get_pin_name(GPIOPin *pin, std::span<char, GPIO_SUMMARY_MAX_LEN> buffer) {
  if (pin == nullptr)
    return "None";
  pin->dump_summary(buffer.data(), buffer.size());
  return buffer.data();
}

void MipiRgb::dump_pins_(uint8_t start, uint8_t end, const char *name, uint8_t offset) {
  char pin_summary[GPIO_SUMMARY_MAX_LEN];
  for (uint8_t i = start; i != end; i++) {
    this->data_pins_[i]->dump_summary(pin_summary, sizeof(pin_summary));
    ESP_LOGCONFIG(TAG, "  %s pin %d: %s", name, offset++, pin_summary);
  }
}

void MipiRgb::dump_config() {
  char reset_buf[GPIO_SUMMARY_MAX_LEN];
  char de_buf[GPIO_SUMMARY_MAX_LEN];
  char pclk_buf[GPIO_SUMMARY_MAX_LEN];
  char hsync_buf[GPIO_SUMMARY_MAX_LEN];
  char vsync_buf[GPIO_SUMMARY_MAX_LEN];
  ESP_LOGCONFIG(TAG,
                "MIPI_RGB LCD"
                "\n  Model: %s"
                "\n  Width: %u"
                "\n  Height: %u"
                "\n  Rotation: %d degrees"
                "\n  PCLK Inverted: %s"
                "\n  HSync Pulse Width: %u"
                "\n  HSync Back Porch: %u"
                "\n  HSync Front Porch: %u"
                "\n  VSync Pulse Width: %u"
                "\n  VSync Back Porch: %u"
                "\n  VSync Front Porch: %u"
                "\n  Invert Colors: %s"
                "\n  Pixel Clock: %uMHz"
                "\n  Reset Pin: %s"
                "\n  DE Pin: %s"
                "\n  PCLK Pin: %s"
                "\n  HSYNC Pin: %s"
                "\n  VSYNC Pin: %s",
                this->model_, this->width_, this->height_, this->rotation_, YESNO(this->pclk_inverted_),
                this->hsync_pulse_width_, this->hsync_back_porch_, this->hsync_front_porch_, this->vsync_pulse_width_,
                this->vsync_back_porch_, this->vsync_front_porch_, YESNO(this->invert_colors_),
                (unsigned) (this->pclk_frequency_ / 1000000), get_pin_name(this->reset_pin_, reset_buf),
                get_pin_name(this->de_pin_, de_buf), get_pin_name(this->pclk_pin_, pclk_buf),
                get_pin_name(this->hsync_pin_, hsync_buf), get_pin_name(this->vsync_pin_, vsync_buf));

  this->dump_pins_(8, 13, "Blue", 0);
  this->dump_pins_(13, 16, "Green", 0);
  this->dump_pins_(0, 3, "Green", 3);
  this->dump_pins_(3, 8, "Red", 0);
}

}  // namespace esphome::mipi_rgb
#endif  // defined(USE_ESP32_VARIANT_ESP32S3) || defined(USE_ESP32_VARIANT_ESP32P4)
