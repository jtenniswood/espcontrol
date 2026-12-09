#pragma once

#include "flights_osm_geometry.h"
#include "lvgl.h"

namespace espcontrol::flights_radar::osm {
// All visible radar cards share the home zone, range, and a single bitmap.
// Only the display loop owns the LVGL descriptor. The worker has no UI pointers.
class Map {
 public:
  Map() = default;
  ~Map();
  Map(const Map&) = delete;
  Map& operator=(const Map&) = delete;
  void locate(std::string_view latitude, std::string_view longitude);
  void clear();
  bool poll();
  const lv_image_dsc_t* image() const { return frame_.data ? &frame_ : nullptr; }

 private:
  struct Job;
  static void work(void* arg);
  Center home_{};
  bool located_{false};
  uint32_t next_check_{0};
  Job* job_{nullptr};
  lv_image_dsc_t frame_{};
};
}  // namespace espcontrol::flights_radar::osm
