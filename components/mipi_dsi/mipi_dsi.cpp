#ifdef USE_ESP32_VARIANT_ESP32P4
#include <utility>
#include "mipi_dsi.h"
#include "dpi_timing.h"
#include "esp_clk_tree.h"
#include "esphome/core/helpers.h"
#ifdef USE_ESPCONTROL_SCANOUT_BENCHMARK
#include "esp_attr.h"
#include "esp_timer.h"
#endif
#ifdef USE_ESPCONTROL_STAGED_DSI
#include <cstring>
#include "esp_heap_caps.h"
#endif
#ifdef USE_WAVESHARE_P4_86_LCD_PROBE
#include "waveshare_p4_86_probe.h"
#endif

namespace esphome::mipi_dsi {

// Maximum bytes to log for init commands (truncated if larger)
static constexpr size_t MIPI_DSI_MAX_CMD_LOG_BYTES = 64;

static bool
#ifdef USE_ESPCONTROL_SCANOUT_BENCHMARK
IRAM_ATTR
#endif
notify_refresh_ready(esp_lcd_panel_handle_t panel, esp_lcd_dpi_panel_event_data_t *edata, void *user_ctx) {
  SemaphoreHandle_t sem = static_cast<SemaphoreHandle_t>(user_ctx);
  BaseType_t need_yield = pdFALSE;
  xSemaphoreGiveFromISR(sem, &need_yield);
  return (need_yield == pdTRUE);
}

#ifdef USE_ESPCONTROL_SCANOUT_BENCHMARK
void MipiDsi::arm_scanout_sample() {
  this->scanout_sample_state_.store(ScanoutSampleState::ARMED, std::memory_order_release);
}

bool MipiDsi::take_scanout_sample(uint32_t &vsync_us) {
  if (this->scanout_sample_state_.load(std::memory_order_acquire) != ScanoutSampleState::READY) return false;
  vsync_us = this->scanout_sample_us_;
  this->scanout_sample_state_.store(ScanoutSampleState::IDLE, std::memory_order_release);
  return true;
}

bool IRAM_ATTR MipiDsi::scanout_vsync_(esp_lcd_panel_handle_t, esp_lcd_dpi_panel_event_data_t *, void *context) {
  auto &panel = *static_cast<MipiDsi *>(context);
  const auto now_us = static_cast<uint32_t>(esp_timer_get_time());
  panel.last_scanout_vsync_us_.store(now_us, std::memory_order_relaxed);
  if (panel.scanout_sample_state_.load(std::memory_order_acquire) == ScanoutSampleState::ARMED) {
    panel.scanout_sample_us_ = now_us;
    panel.scanout_sample_state_.store(ScanoutSampleState::READY, std::memory_order_release);
  }
  return false;
}

bool IRAM_ATTR MipiDsi::scanout_transfer_done_(esp_lcd_panel_handle_t panel, esp_lcd_dpi_panel_event_data_t *data,
                                              void *context) {
  return notify_refresh_ready(panel, data, static_cast<MipiDsi *>(context)->io_lock_);
}
#endif

void MipiDsi::smark_failed(const LogString *message, esp_err_t err) {
  ESP_LOGE(TAG, "%s: %s", LOG_STR_ARG(message), esp_err_to_name(err));
  this->mark_failed(message);
}

bool MipiDsi::setup_dsi_() {
  esp_lcd_dsi_bus_config_t bus_config = {
      .bus_id = 0,  // index from 0, specify the DSI host to use
      .num_data_lanes =
          this->lanes_,  // Number of data lanes to use, can't set a value that exceeds the chip's capability
      // Let ESP-IDF 5.5.5 select the silicon-appropriate default: XTAL on P4 v3,
      // PLL_F20M on earlier revisions. The deprecated DEFAULT alias is always
      // PLL_F20M and aborts in the production P4 clock-source selector.
      .phy_clk_src = {},
      .lane_bit_rate_mbps = this->lane_bit_rate_,   // Bit rate of the data lanes, in Mbps
  };
  auto err = esp_lcd_new_dsi_bus(&bus_config, &this->bus_handle_);
  if (err != ESP_OK) {
    this->smark_failed(LOG_STR("lcd_new_dsi_bus failed"), err);
    return false;
  }
  esp_lcd_dbi_io_config_t dbi_config = {
      .virtual_channel = 0,
      .lcd_cmd_bits = 8,    // according to the LCD spec
      .lcd_param_bits = 8,  // according to the LCD spec
  };
  err = esp_lcd_new_panel_io_dbi(this->bus_handle_, &dbi_config, &this->io_handle_);
  if (err != ESP_OK) {
    this->smark_failed(LOG_STR("new_panel_io_dbi failed"), err);
    esp_lcd_del_dsi_bus(this->bus_handle_);
    this->bus_handle_ = nullptr;
    return false;
  }
  return true;
}

#ifdef USE_WAVESHARE_P4_86_LCD_PROBE
bool MipiDsi::detect_waveshare_p4_86_() {
  this->reset_pin_->setup();
  this->reset_pin_->digital_write(true);
  delay(5);
  this->reset_pin_->digital_write(false);
  delay(10);
  this->reset_pin_->digital_write(true);
  delay(120);

  switch (waveshare_p4_86::probe()) {
    case waveshare_p4_86::Panel::ST7703:
      ESP_LOGI(TAG, "Detected P4-86 LCD: ST7703");
      return true;
    case waveshare_p4_86::Panel::JD9365DA:
      ESP_LOGI(TAG, "Detected P4-86 LCD: JD9365DA");
      this->pclk_frequency_ = 240.0f / 7.0f;
      this->hsync_back_porch_ = 30;
      this->hsync_pulse_width_ = 24;
      this->hsync_front_porch_ = 30;
      this->vsync_back_porch_ = 16;
      this->vsync_pulse_width_ = 2;
      this->vsync_front_porch_ = 12;
      this->init_sequence_ = std::move(this->jd9365_init_sequence_);
      return true;
    case waveshare_p4_86::Panel::UNKNOWN:
      // A failed read can leave the command engine busy. Recreate it before
      // attempting the original panel profile, then reset the LCD as usual.
      ESP_LOGW(TAG, "Could not identify P4-86 LCD; trying original ST7703 profile");
      auto err = esp_lcd_panel_io_del(this->io_handle_);
      if (err == ESP_OK) {
        this->io_handle_ = nullptr;
        err = esp_lcd_del_dsi_bus(this->bus_handle_);
      }
      if (err != ESP_OK) {
        this->smark_failed(LOG_STR("Could not reset DSI bus after LCD probe"), err);
        return false;
      }
      this->bus_handle_ = nullptr;
      return this->setup_dsi_();
  }
  return false;
}
#endif

void MipiDsi::setup() {
  ESP_LOGCONFIG(TAG, "Running Setup");

  if (!this->enable_pins_.empty()) {
    for (auto *pin : this->enable_pins_) {
      pin->setup();
      pin->digital_write(true);
    }
    delay(10);
  }

  if (!this->setup_dsi_())
    return;
#ifdef USE_WAVESHARE_P4_86_LCD_PROBE
  if (!this->jd9365_init_sequence_.empty() && !this->detect_waveshare_p4_86_())
    return;
#endif

  // clang-format off
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6, 0, 0)
  auto color_format = LCD_COLOR_FMT_RGB565;
  if (this->color_depth_ == display::COLOR_BITNESS_888) {
    color_format = LCD_COLOR_FMT_RGB888;
  }
  esp_lcd_dpi_panel_config_t dpi_config = {.virtual_channel = 0,
                                           .dpi_clk_src = MIPI_DSI_DPI_CLK_SRC_DEFAULT,
                                           .dpi_clock_freq_mhz = this->pclk_frequency_,
                                           .in_color_format = color_format,
#else
  auto pixel_format = LCD_COLOR_PIXEL_FORMAT_RGB565;
  if (this->color_depth_ == display::COLOR_BITNESS_888) {
    pixel_format = LCD_COLOR_PIXEL_FORMAT_RGB888;
  }
  esp_lcd_dpi_panel_config_t dpi_config = {.virtual_channel = 0,
                                           .dpi_clk_src = MIPI_DSI_DPI_CLK_SRC_DEFAULT,
                                           .dpi_clock_freq_mhz = this->pclk_frequency_,
                                           .pixel_format = pixel_format,
#endif
                                           .num_fbs = 1,  // number of frame buffers to allocate
                                           .video_timing =
                                               {
                                                   .h_size = this->width_,
                                                   .v_size = this->height_,
                                                   .hsync_pulse_width = this->hsync_pulse_width_,
                                                   .hsync_back_porch = this->hsync_back_porch_,
                                                   .hsync_front_porch = this->hsync_front_porch_,
                                                   .vsync_pulse_width = this->vsync_pulse_width_,
                                                   .vsync_back_porch = this->vsync_back_porch_,
                                                   .vsync_front_porch = this->vsync_front_porch_,
                                               },
                                           .flags = {
#if ESP_IDF_VERSION < ESP_IDF_VERSION_VAL(6, 0, 0)
                                               .use_dma2d = true,
#endif
                                           }};
  // clang-format on
  uint32_t source_hz = 0;
  auto err = esp_clk_tree_src_get_freq_hz(static_cast<soc_module_clk_t>(dpi_config.dpi_clk_src),
                                    ESP_CLK_TREE_SRC_FREQ_PRECISION_CACHED, &source_hz);
  if (err != ESP_OK) {
    this->smark_failed(LOG_STR("Could not read DPI clock source"), err);
    return;
  }
  DpiTiming timing{};
  if (!normalize_dpi_timing(source_hz / 1.0e6f, this->pclk_frequency_, this->hsync_pulse_width_,
                            this->hsync_back_porch_, this->width_, this->hsync_front_porch_, timing)) {
    this->mark_failed(LOG_STR("DPI clock cannot preserve horizontal timing; use an exact clock divider"));
    return;
  }
  dpi_config.dpi_clock_freq_mhz = timing.clock_mhz;
  dpi_config.video_timing.hsync_front_porch = timing.front_porch;
  ESP_LOGCONFIG(TAG, "DPI clock: requested %.2f MHz, actual %.2f MHz; front porch: %lu", this->pclk_frequency_,
                timing.clock_mhz, static_cast<unsigned long>(timing.front_porch));
  err = esp_lcd_new_panel_dpi(this->bus_handle_, &dpi_config, &this->handle_);
  if (err != ESP_OK) {
    this->smark_failed(LOG_STR("esp_lcd_new_panel_dpi failed"), err);
    return;
  }
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6, 0, 0)
  err = esp_lcd_dpi_panel_enable_dma2d(this->handle_);
  if (err != ESP_OK) {
    this->smark_failed(LOG_STR("esp_lcd_dpi_panel_enable_dma2d failed"), err);
    return;
  }
#endif
  if (this->reset_pin_ != nullptr) {
    this->reset_pin_->setup();
    this->reset_pin_->digital_write(true);
    delay(5);
    this->reset_pin_->digital_write(false);
    delay(5);
    this->reset_pin_->digital_write(true);
  } else {
    esp_lcd_panel_io_tx_param(this->io_handle_, SW_RESET_CMD, nullptr, 0);
  }
  // need to know when the display is ready for SLPOUT command - will be 120ms after reset
  auto when = millis() + 120;
  err = esp_lcd_panel_init(this->handle_);
  if (err != ESP_OK) {
    this->smark_failed(LOG_STR("esp_lcd_init failed"), err);
    return;
  }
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
        // are we ready, boots?
        int duration = when - millis();
        if (duration > 0) {
          delay(duration);
        }
      }
      const auto *ptr = vec.data() + index;
#if ESPHOME_LOG_LEVEL >= ESPHOME_LOG_LEVEL_VERY_VERBOSE
      char hex_buf[format_hex_pretty_size(MIPI_DSI_MAX_CMD_LOG_BYTES)];
#endif
      ESP_LOGVV(TAG, "Command %02X, length %d, byte(s) %s", cmd, num_args,
                format_hex_pretty_to(hex_buf, ptr, num_args, '.'));
      err = esp_lcd_panel_io_tx_param(this->io_handle_, cmd, ptr, num_args);
      if (err != ESP_OK) {
        this->smark_failed(LOG_STR("lcd_panel_io_tx_param failed"), err);
        return;
      }
      index += num_args;
      if (cmd == SLEEP_OUT)
        delay(10);
    }
  }
  this->io_lock_ = xSemaphoreCreateBinary();
#ifdef USE_ESPCONTROL_SCANOUT_BENCHMARK
  esp_lcd_dpi_panel_event_callbacks_t cbs{};
  cbs.on_color_trans_done = scanout_transfer_done_;
  cbs.on_vsync = scanout_vsync_;
  void *callback_context = this;
#else
  esp_lcd_dpi_panel_event_callbacks_t cbs = {
      .on_color_trans_done = notify_refresh_ready,
  };
  void *callback_context = this->io_lock_;
#endif

  err = (esp_lcd_dpi_panel_register_event_callbacks(this->handle_, &cbs, callback_context));
  if (err != ESP_OK) {
    this->smark_failed(LOG_STR("Failed to register callbacks"), err);
    return;
  }

  ESP_LOGCONFIG(TAG, "MIPI DSI setup complete");
}

void MipiDsi::update() {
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
  this->write_to_display_(this->x_low_, this->y_low_, w, h, this->buffer_, this->x_low_, this->y_low_,
                          this->width_ - w - this->x_low_);
  // invalidate watermarks
  this->x_low_ = this->width_;
  this->y_low_ = this->height_;
  this->x_high_ = 0;
  this->y_high_ = 0;
}

#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 11, 0)
void MipiDsi::draw_pixels_internal(int x_start, int y_start, int w, int h, const uint8_t *ptr,
                                   display::ColorBitness bitness, bool big_endian, int x_offset, int y_offset, int x_pad) {
#else
void MipiDsi::draw_pixels_at(int x_start, int y_start, int w, int h, const uint8_t *ptr, display::ColorOrder order,
                             display::ColorBitness bitness, bool big_endian, int x_offset, int y_offset, int x_pad) {
#endif
  if (w <= 0 || h <= 0)
    return;
  // if color mapping is required, pass the buck.
  // note that endianness is not considered here - it is assumed to match!
  if (bitness != this->color_depth_) {
#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 11, 0)
    display::Display::draw_pixels_internal(x_start, y_start, w, h, ptr, bitness, big_endian, x_offset, y_offset,
                                     x_pad);
#else
    display::Display::draw_pixels_at(x_start, y_start, w, h, ptr, order, bitness, big_endian, x_offset, y_offset,
                                     x_pad);
#endif
    return;
  }
#ifdef USE_ESPCONTROL_STAGED_DSI
  if (this->staged_refresh_ && x_offset == 0 && y_offset == 0 && x_pad == 0 &&
      this->try_staged_draw_(x_start, y_start, w, h, ptr))
    return;
#endif
  this->write_to_display_(x_start, y_start, w, h, ptr, x_offset, y_offset, x_pad);
}

#ifdef USE_ESPCONTROL_DIRECT_DSI
void *MipiDsi::rgb565_scanout_buffer() {
  if (this->is_failed() || this->handle_ == nullptr || this->color_depth_ != display::COLOR_BITNESS_565)
    return nullptr;
  // setup() allocates one framebuffer for this panel.
  void *buffer = nullptr;
  return esp_lcd_dpi_panel_get_frame_buffer(this->handle_, 1, &buffer) == ESP_OK ? buffer : nullptr;
}
#endif

#ifdef USE_ESPCONTROL_STAGED_DSI
size_t MipiDsi::enable_staged_draw(size_t bytes) {
  if (this->is_failed() || this->io_lock_ == nullptr || bytes == 0) return 0;
  if (this->staged_pixels_ != nullptr) return this->staged_capacity_;
  this->staged_pixels_ = static_cast<uint8_t *>(heap_caps_aligned_alloc(64, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (this->staged_pixels_ == nullptr) {
    ESP_LOGW(TAG, "Staged DSI unavailable; synchronous transfers remain active");
    return 0;
  }
  this->staged_capacity_ = bytes;
  ESP_LOGI(TAG, "Staged DSI enabled with %u bytes", static_cast<unsigned>(bytes));
  return bytes;
}

void MipiDsi::set_staged_refresh(bool active) {
  this->staged_refresh_ = active;
  if (!active) this->wait_for_staged_draw_();
}

bool MipiDsi::wait_for_staged_draw_() {
  if (!this->staged_pending_) return true;
  if (xSemaphoreTake(this->io_lock_, pdMS_TO_TICKS(100)) != pdTRUE) {
    // DMA may still own the buffer. Preserve ownership until it signals so
    // neither a later async draw nor a synchronous fallback can overwrite it.
    ESP_LOGE(TAG, "Timed out waiting for staged DSI transfer");
    return false;
  }
  this->staged_pending_ = false;
  return true;
}

bool MipiDsi::try_staged_draw_(int x, int y, int width, int height, const uint8_t *pixels) {
  if (this->staged_pixels_ == nullptr || x < 0 || y < 0 || width <= 0 || height <= 0 ||
      static_cast<size_t>(x) + width > this->width_ || static_cast<size_t>(y) + height > this->height_)
    return false;

  const size_t bytes = static_cast<size_t>(width) * height * (3 - this->color_depth_);
  if (bytes > this->staged_capacity_) return false;
  if (!this->wait_for_staged_draw_()) return true;

  // LVGL and its rotation helper can reuse their buffers as soon as the
  // flush callback returns. DMA reads only from display-owned memory.
  std::memcpy(this->staged_pixels_, pixels, bytes);
  const auto err = esp_lcd_panel_draw_bitmap(this->handle_, x, y, x + width, y + height, this->staged_pixels_);
  this->staged_pending_ = err == ESP_OK;
  if (this->staged_pending_) {
    ++this->staged_submissions_;
  } else {
    ESP_LOGE(TAG, "Staged DSI submission failed: %s", esp_err_to_name(err));
  }
  return true;
}
#endif

void MipiDsi::write_to_display_(int x_start, int y_start, int w, int h, const uint8_t *ptr, int x_offset, int y_offset,
                                int x_pad) {
#ifdef USE_ESPCONTROL_STAGED_DSI
  if (!this->wait_for_staged_draw_()) return;
#endif
  esp_err_t err = ESP_OK;
  auto bytes_per_pixel = 3 - this->color_depth_;
  auto stride = (x_offset + w + x_pad) * bytes_per_pixel;
  ptr += y_offset * stride + x_offset * bytes_per_pixel;  // skip to the first pixel
  // x_ and y_offset are offsets into the source buffer, unrelated to our own offsets into the display.
  if (x_offset == 0 && x_pad == 0) {
    err = esp_lcd_panel_draw_bitmap(this->handle_, x_start, y_start, x_start + w, y_start + h, ptr);
    if (err == ESP_OK)
      xSemaphoreTake(this->io_lock_, portMAX_DELAY);

  } else {
    // draw line by line
    for (int y = 0; y != h; y++) {
      err = esp_lcd_panel_draw_bitmap(this->handle_, x_start, y + y_start, x_start + w, y + y_start + 1, ptr);
      if (err != ESP_OK)
        break;
      ptr += stride;  // next line
      xSemaphoreTake(this->io_lock_, portMAX_DELAY);
    }
  }
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "lcd_lcd_panel_draw_bitmap failed: %s", esp_err_to_name(err));
  }
}

bool MipiDsi::check_buffer_() {
  if (this->is_failed())
    return false;
  if (this->buffer_ != nullptr)
    return true;
  // this is dependent on the enum values.
  auto bytes_per_pixel = 3 - this->color_depth_;
  RAMAllocator<uint8_t> allocator;
  this->buffer_ = allocator.allocate(this->height_ * this->width_ * bytes_per_pixel);
  if (this->buffer_ == nullptr) {
    this->mark_failed(LOG_STR("Could not allocate buffer for display!"));
    return false;
  }
  return true;
}

void MipiDsi::draw_pixel_at(int x, int y, Color color) {
  if (!this->get_clipping().inside(x, y))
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
  switch (this->color_depth_) {
    case display::COLOR_BITNESS_565: {
      auto *ptr_16 = reinterpret_cast<uint16_t *>(this->buffer_);
      uint8_t hi_byte = static_cast<uint8_t>(color.r & 0xF8) | (color.g >> 5);
      uint8_t lo_byte = static_cast<uint8_t>((color.g & 0x1C) << 3) | (color.b >> 3);
      uint16_t new_color = lo_byte | (hi_byte << 8);  // little endian
      if (ptr_16[pos] == new_color)
        return;
      ptr_16[pos] = new_color;
      break;
    }
    case display::COLOR_BITNESS_888:
      if (this->color_mode_ == display::COLOR_ORDER_BGR) {
        this->buffer_[pos * 3] = color.b;
        this->buffer_[pos * 3 + 1] = color.g;
        this->buffer_[pos * 3 + 2] = color.r;
      } else {
        this->buffer_[pos * 3] = color.r;
        this->buffer_[pos * 3 + 1] = color.g;
        this->buffer_[pos * 3 + 2] = color.b;
      }
      break;
    case display::COLOR_BITNESS_332:
      break;
  }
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
void MipiDsi::fill(Color color) {
  if (!this->check_buffer_())
    return;

  // If clipping is active, fall back to base implementation
  if (this->get_clipping().is_set()) {
    Display::fill(color);
    return;
  }

  switch (this->color_depth_) {
    case display::COLOR_BITNESS_565: {
      auto *ptr_16 = reinterpret_cast<uint16_t *>(this->buffer_);
      uint8_t hi_byte = static_cast<uint8_t>(color.r & 0xF8) | (color.g >> 5);
      uint8_t lo_byte = static_cast<uint8_t>((color.g & 0x1C) << 3) | (color.b >> 3);
      uint16_t new_color = lo_byte | (hi_byte << 8);  // little endian
      std::fill_n(ptr_16, this->width_ * this->height_, new_color);
      break;
    }

    case display::COLOR_BITNESS_888:
      if (this->color_mode_ == display::COLOR_ORDER_BGR) {
        for (size_t i = 0; i != this->width_ * this->height_; i++) {
          this->buffer_[i * 3 + 0] = color.b;
          this->buffer_[i * 3 + 1] = color.g;
          this->buffer_[i * 3 + 2] = color.r;
        }
      } else {
        for (size_t i = 0; i != this->width_ * this->height_; i++) {
          this->buffer_[i * 3 + 0] = color.r;
          this->buffer_[i * 3 + 1] = color.g;
          this->buffer_[i * 3 + 2] = color.b;
        }
      }

    default:
      break;
  }
}

int MipiDsi::get_width() {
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

int MipiDsi::get_height() {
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

static const uint8_t PIXEL_MODES[] = {0, 16, 18, 24};

void MipiDsi::dump_config() {
  ESP_LOGCONFIG(TAG,
                "MIPI_DSI RGB LCD"
                "\n  Model: %s"
                "\n  Width: %u"
                "\n  Height: %u"
                "\n  Rotation: %d degrees"
                "\n  DSI Lanes: %u"
                "\n  Lane Bit Rate: %.0fMbps"
                "\n  HSync Pulse Width: %u"
                "\n  HSync Back Porch: %u"
                "\n  HSync Front Porch: %u"
                "\n  VSync Pulse Width: %u"
                "\n  VSync Back Porch: %u"
                "\n  VSync Front Porch: %u"
                "\n  Buffer Color Depth: %d bit"
                "\n  Display Pixel Mode: %d bit"
                "\n  Invert Colors: %s"
                "\n  Pixel Clock: %.1fMHz",
                this->model_, this->width_, this->height_, this->rotation_, this->lanes_, this->lane_bit_rate_,
                this->hsync_pulse_width_, this->hsync_back_porch_, this->hsync_front_porch_, this->vsync_pulse_width_,
                this->vsync_back_porch_, this->vsync_front_porch_, (3 - this->color_depth_) * 8, this->pixel_mode_,
                YESNO(this->invert_colors_), this->pclk_frequency_);
  LOG_PIN("  Reset Pin ", this->reset_pin_);
}
}  // namespace esphome::mipi_dsi
#endif  // USE_ESP32_VARIANT_ESP32P4
