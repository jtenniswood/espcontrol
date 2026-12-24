#pragma once

#include "esphome/core/version.h"

#if defined(USE_ESP32_VARIANT_ESP32S3) || defined(USE_ESP32_VARIANT_ESP32P4)
#include "esphome/core/gpio.h"
#include "esphome/components/display/display.h"
#include "esp_lcd_panel_ops.h"
#ifdef USE_MIPI_RGB_DOUBLE_BUFFER
#include "esp_lcd_panel_rgb.h"
#include "frame_buffer_pair.h"
#include "esphome/core/helpers.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#endif
#ifdef USE_SPI
#include "esphome/components/spi/spi.h"
#endif

namespace esphome::mipi_rgb {

constexpr static const char *const TAG = "display.mipi_rgb";
const uint8_t SW_RESET_CMD = 0x01;
const uint8_t SLEEP_OUT = 0x11;
const uint8_t SDIR_CMD = 0xC7;
const uint8_t MADCTL_CMD = 0x36;
const uint8_t INVERT_OFF = 0x20;
const uint8_t INVERT_ON = 0x21;
const uint8_t DISPLAY_ON = 0x29;
const uint8_t CMD2_BKSEL = 0xFF;
const uint8_t CMD2_BK0[5] = {0x77, 0x01, 0x00, 0x00, 0x10};

class MipiRgb : public display::Display {
 public:
  MipiRgb(int width, int height) : width_(width), height_(height) {}
  void setup() override;
  void loop() override;
  void update() override;
  void fill(Color color) override;
#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 11, 0)
  void draw_pixels_internal(int x_start, int y_start, int w, int h, const uint8_t *ptr,
                            display::ColorBitness bitness, bool big_endian, int x_offset, int y_offset, int x_pad) override;
#else
  void draw_pixels_at(int x_start, int y_start, int w, int h, const uint8_t *ptr, display::ColorOrder order,
                      display::ColorBitness bitness, bool big_endian, int x_offset, int y_offset, int x_pad) override;
#endif
  void write_to_display_(int x_start, int y_start, int w, int h, const uint8_t *ptr, int x_offset, int y_offset,
                         int x_pad, bool pre_rotated = false);
  bool check_buffer_();
#ifdef USE_MIPI_RGB_DOUBLE_BUFFER
  void set_double_buffered(bool enabled) { this->double_buffered_ = enabled; }
  void screensaver_photo_ready(bool cached, bool animated, bool crossfade, uint16_t duration_ms = 1000);
  void reset_screensaver_photo();
  // One opaque black clock refresh. LVGL supplies only the foreground areas.
  bool prepare_clock_frame();
  bool clock_frame_prepared() const { return this->clock_frame_; }
  void cancel_clock_frame() { this->clock_frame_ = false; }
  bool frame_ready();
  void begin_frame();
  void end_frame(bool defer_wait = false);
#ifdef ESPCONTROL_S3_SCREEN_CAPTURE
  // Call on the application loop, where the front buffer is presented.
  bool copy_presented_frame(uint8_t *output, size_t size) const;
#endif
#endif

  display::ColorOrder get_color_mode() { return this->color_mode_; }
  void set_color_mode(display::ColorOrder color_mode) { this->color_mode_ = color_mode; }
  void set_invert_colors(bool invert_colors) { this->invert_colors_ = invert_colors; }

  void add_data_pin(InternalGPIOPin *data_pin, size_t index) { this->data_pins_[index] = data_pin; };
  void set_de_pin(InternalGPIOPin *de_pin) { this->de_pin_ = de_pin; }
  void set_pclk_pin(InternalGPIOPin *pclk_pin) { this->pclk_pin_ = pclk_pin; }
  void set_vsync_pin(InternalGPIOPin *vsync_pin) { this->vsync_pin_ = vsync_pin; }
  void set_hsync_pin(InternalGPIOPin *hsync_pin) { this->hsync_pin_ = hsync_pin; }
  void set_reset_pin(GPIOPin *reset_pin) { this->reset_pin_ = reset_pin; }
  void set_width(uint16_t width) { this->width_ = width; }
  void set_pclk_frequency(uint32_t pclk_frequency) { this->pclk_frequency_ = pclk_frequency; }
  void set_bounce_buffer_rows(uint16_t rows) { this->bounce_buffer_rows_ = rows; }
  void set_pclk_inverted(bool inverted) { this->pclk_inverted_ = inverted; }
  void set_model(const char *model) { this->model_ = model; }
  int get_width() override;
  int get_height() override;
  void set_hsync_back_porch(uint16_t hsync_back_porch) { this->hsync_back_porch_ = hsync_back_porch; }
  void set_hsync_front_porch(uint16_t hsync_front_porch) { this->hsync_front_porch_ = hsync_front_porch; }
  void set_hsync_pulse_width(uint16_t hsync_pulse_width) { this->hsync_pulse_width_ = hsync_pulse_width; }
  void set_vsync_pulse_width(uint16_t vsync_pulse_width) { this->vsync_pulse_width_ = vsync_pulse_width; }
  void set_vsync_back_porch(uint16_t vsync_back_porch) { this->vsync_back_porch_ = vsync_back_porch; }
  void set_vsync_front_porch(uint16_t vsync_front_porch) { this->vsync_front_porch_ = vsync_front_porch; }
  void set_enable_pins(std::vector<GPIOPin *> enable_pins) { this->enable_pins_ = std::move(enable_pins); }
  display::DisplayType get_display_type() override { return display::DisplayType::DISPLAY_TYPE_COLOR; }
  int get_width_internal() override { return this->width_; }
  int get_height_internal() override { return this->height_; }
  void dump_pins_(uint8_t start, uint8_t end, const char *name, uint8_t offset);
  void dump_config() override;
  void draw_pixel_at(int x, int y, Color color) override;

  // this will be horribly slow.
 protected:
  void setup_enables_();
  void common_setup_();
  bool apply_panel_rotation_(display::DisplayRotation rotation);
#ifdef USE_MIPI_RGB_DOUBLE_BUFFER
  static esp_err_t configure_frame_buffers_(esp_lcd_panel_handle_t panel, void *context);
  static bool IRAM_ATTR frame_complete_(esp_lcd_panel_handle_t panel,
                                       const esp_lcd_rgb_panel_event_data_t *event, void *context);
  struct FrameSubmission {
    MipiRgb *display;
    const uint16_t *pixels;
    esp_err_t result{ESP_FAIL};
  };
  static void submit_frame_(void *context);
  uint32_t frame_completion_timeout_ms_() const;
  uint32_t frame_isr_core_{0};
  bool double_buffered_{false};
  bool frame_active_{false};
  bool clock_frame_{false};
  bool frame_pending_{false};
  uint32_t frame_phase_started_{0};
  void finish_frame_(bool block);
#ifdef ESPCONTROL_S3_SCREEN_CAPTURE
  bool frame_presented_{false};
#endif
  FrameBufferPair frames_;
  void present_frame_(bool defer_wait = false);
  bool allocate_photo_snapshots_();
  void start_photo_fade_();
  void draw_photo_fade_();
  void release_photo_fade_();
  bool still_photo_visible_{false};
  uint16_t pending_photo_duration_ms_{0};
  uint16_t photo_duration_ms_{0};
  static constexpr size_t PHOTO_CHUNK_PIXELS = 16 * 1024;
  size_t photo_chunk_count_() const { return (this->width_ * this->height_ + PHOTO_CHUNK_PIXELS - 1) / PHOTO_CHUNK_PIXELS; }
  uint16_t **photo_from_{nullptr};
  uint16_t *photo_to_{nullptr};
  FrameBufferPair photo_target_;  // LVGL draws clock/metadata changes into the destination snapshot.
  uint32_t photo_started_{0}, photo_last_present_{0}, photo_max_gap_{0}, photo_frames_{0};
  HighFrequencyLoopRequester photo_loop_;

  StaticSemaphore_t frame_done_storage_{};
  SemaphoreHandle_t frame_done_{nullptr};
#endif
  display::DisplayRotation panel_rotation_{display::DISPLAY_ROTATION_0_DEGREES};
  bool panel_rotation_valid_{false};
  InternalGPIOPin *de_pin_{nullptr};
  InternalGPIOPin *pclk_pin_{nullptr};
  InternalGPIOPin *hsync_pin_{nullptr};
  InternalGPIOPin *vsync_pin_{nullptr};
  GPIOPin *reset_pin_{nullptr};
  InternalGPIOPin *data_pins_[16] = {};
  uint16_t hsync_pulse_width_ = 10;
  uint16_t hsync_back_porch_ = 10;
  uint16_t hsync_front_porch_ = 20;
  uint16_t vsync_pulse_width_ = 10;
  uint16_t vsync_back_porch_ = 10;
  uint16_t vsync_front_porch_ = 10;
  uint32_t pclk_frequency_ = 16 * 1000 * 1000;
  uint16_t bounce_buffer_rows_{20};
  bool pclk_inverted_{true};
  const char *model_{"Unknown"};
  bool invert_colors_{};
  display::ColorOrder color_mode_{display::COLOR_ORDER_BGR};
  size_t width_;
  size_t height_;
  uint16_t *buffer_{nullptr};
  std::vector<GPIOPin *> enable_pins_{};
  uint16_t x_low_{1};
  uint16_t y_low_{1};
  uint16_t x_high_{0};
  uint16_t y_high_{0};

  esp_lcd_panel_handle_t handle_{};
};

#ifdef USE_SPI
class MipiRgbSpi : public MipiRgb,
                   public spi::SPIDevice<spi::BIT_ORDER_MSB_FIRST, spi::CLOCK_POLARITY_LOW, spi::CLOCK_PHASE_LEADING,
                                         spi::DATA_RATE_1MHZ> {
 public:
  MipiRgbSpi(int width, int height) : MipiRgb(width, height) {}

  void set_init_sequence(const std::vector<uint8_t> &init_sequence) { this->init_sequence_ = init_sequence; }
  void set_dc_pin(GPIOPin *dc_pin) { this->dc_pin_ = dc_pin; }
  void setup() override;

 protected:
  void write_command_(uint8_t value);
  void write_data_(uint8_t value);
  void write_init_sequence_();
  void dump_config() override;

  GPIOPin *dc_pin_{nullptr};
  std::vector<uint8_t> init_sequence_;
};
#endif

}  // namespace esphome::mipi_rgb
#endif
