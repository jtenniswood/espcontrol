"""Run the production preload lifecycle against simulated heap and image I/O."""
from pathlib import Path
import subprocess
import sys
import tempfile

component = Path(__file__).resolve().parents[2] / "components/artwork_image"
source = r"""
#include <cassert>
#include <cstdint>
#include <string>
#include "image_pipeline_policy.h"
#define USE_ESP32
#define MALLOC_CAP_INTERNAL 1
#define MALLOC_CAP_SPIRAM 2
#define MALLOC_CAP_8BIT 4
#define ESP_LOGD(...) ((void)0)
#define ESP_LOGI(...) ((void)0)
unsigned now;
unsigned millis() { return now; }
size_t internal = 80000, psram = 2000000, largest = 65000;
size_t heap_caps_get_free_size(int caps) { return caps & 1 ? internal : psram; }
size_t heap_caps_get_largest_free_block(int caps) { return caps & 1 ? largest : psram; }
namespace esphome::artwork_image {
struct ImageService {
  bool idle_ = true;
  static ImageService& instance() { static ImageService s; return s; }
  bool idle() const { return idle_; }
};
struct ArtworkImage {
  int fixed_width_ = 320, fixed_height_ = 320, type_ = 1, resize_mode_ = 0;
  unsigned fit_background_color_ = 0, service_generation_ = 1, starts = 0;
  bool is_big_endian_ = false, busy = false, service_pending_ = false;
  uint8_t *buffer_ = nullptr, *decode_buffer_ = nullptr, *data_start_ = nullptr;
  int width_ = 0, height_ = 0, buffer_width_ = 0, buffer_height_ = 0;
  int buffer_offset_x_ = 0, buffer_offset_y_ = 0, buffer_content_width_ = 0, buffer_content_height_ = 0;
  int decode_offset_x_ = 0, decode_offset_y_ = 0, decode_content_width_ = 0, decode_content_height_ = 0;
  int decode_buffer_width_ = 0, decode_buffer_height_ = 0;
  uint8_t pixel = 0;
  bool is_busy_() const { return busy; }
  bool has_image() const { return buffer_ != nullptr; }
  int get_buffer_size_(int w, int h) const { return w * h * 2; }
  void set_target_size(int w, int h) { fixed_width_=w; fixed_height_=h; }
  void set_resize_mode(int m) { resize_mode_=m; }
  void set_fit_background_color(unsigned color) { fit_background_color_=color; }
  void release() { busy = false; buffer_ = data_start_ = nullptr; }
  std::string request_update_url(const std::string& url) { ++starts; busy = true; return url; }
  void finish() {
    busy = false; buffer_ = data_start_ = &pixel;
    buffer_width_ = fixed_width_; buffer_height_ = fixed_height_;
    buffer_content_width_ = 200; buffer_offset_x_ = 60;
  }
  bool promote_decode_buffer_() { buffer_ = decode_buffer_; decode_buffer_ = nullptr; return has_image(); }
  void stop_animation_() {}
  void discard_decode_buffer_() { decode_buffer_ = nullptr; }
  void invalidate_lvgl_cache_() {}
  void offer_next_cover(uint64_t, uint64_t, uint64_t, const std::string&);
  static bool wants_next_cover();
  static void maintain_next_cover(bool, bool);
  void prepare_next_cover(uint64_t, uint64_t);
  void match_next_cover(uint64_t, uint64_t);
  bool use_next_cover_();
  bool cover_memory_available_() const;
  bool same_cover_size_(const ArtworkImage&) const;
  bool admit_next_cover_() const;
  bool is_next_cover_loader_() const;
  void forget_next_cover_match_();
  void yield_next_cover_();
};
}
"""
# Only replace dependencies at the hardware boundary.
production = (component / "next_cover.cpp").read_text()
source += production[production.index("namespace esphome::artwork_image {"):]
source += r"""
using namespace esphome::artwork_image;
int main() {
  ArtworkImage loader, card, saver;
  card.finish(); saver.finish(); card.service_pending_ = saver.service_pending_ = true;
  auto offer = [&](unsigned current, unsigned next) {
    loader.offer_next_cover(1, current, next, "https://speaker/cover.jpg");
  };
  offer(10, 11);
  card.prepare_next_cover(2, 10);
  card.prepare_next_cover(1, 99);
  assert(loader.starts == 0);
  largest = 8000;
  card.prepare_next_cover(1, 10);
  assert(loader.starts == 0 && card.has_image());
  largest = 65000;
  offer(11, 12);
  psram = 250000;
  card.prepare_next_cover(1, 11);
  assert(loader.starts == 0);
  psram = 2000000;
  offer(12, 13);
  card.prepare_next_cover(1, 12);
  assert(loader.busy && card.buffer_ == &card.pixel);
  saver.yield_next_cover_();  // Foreground work preempts speculative transfer.
  assert(!loader.busy && !loader.has_image());
  card.prepare_next_cover(1, 12);
  loader.finish();
  card.match_next_cover(2, 13);
  assert(!card.use_next_cover_());
  saver.set_target_size(450, 450);
  saver.match_next_cover(1, 13);
  assert(!saver.use_next_cover_());
  offer(13, 14);  // HA gets ahead of the screen by one transition.
  card.match_next_cover(1, 12);  // An old-view refresh can arrive after that announcement.
  assert(!card.use_next_cover_() && loader.has_image());
  card.match_next_cover(1, 13);
  ++card.service_generation_;
  assert(!card.use_next_cover_());  // Cancelled dispatch cannot publish.
  card.forget_next_cover_match_();
  card.match_next_cover(1, 13);
  assert(card.use_next_cover_() && card.buffer_ == &loader.pixel && !loader.has_image());
  assert(card.decode_content_width_ == 200 && card.decode_offset_x_ == 60);
  saver.prepare_next_cover(1, 13);
  assert(loader.busy && loader.fixed_width_ == 450);
  loader.finish();
  offer(13, 15);  // Queue edit revokes the completed image for 14.
  saver.match_next_cover(1, 14);
  assert(!saver.use_next_cover_());
  saver.prepare_next_cover(1, 13);
  loader.finish();
  saver.match_next_cover(1, 19);  // An unexpected skip.
  assert(!saver.use_next_cover_() && !loader.has_image());
  offer(19, 20);
  saver.prepare_next_cover(1, 19);
  loader.finish();
  internal = 10000;
  ArtworkImage::maintain_next_cover(true, true);
  assert(!loader.has_image() && saver.has_image());
  internal = 80000;
  offer(20, 21);
  saver.prepare_next_cover(1, 20);
  loader.finish();
  ArtworkImage::maintain_next_cover(false, true);
  assert(!loader.has_image() && !ArtworkImage::wants_next_cover());
}
"""
with tempfile.TemporaryDirectory() as temp:
    unit = Path(temp) / "next_cover.cpp"
    binary = Path(temp) / "test"
    unit.write_text(source)
    subprocess.run([sys.argv[1], "-std=c++17", "-I", str(component), str(unit), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
