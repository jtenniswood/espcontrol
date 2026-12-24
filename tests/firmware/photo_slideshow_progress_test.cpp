#include "photo_slideshow_progress.h"

#include <cassert>

int main() {
  using espcontrol::PhotoSlideshowProgress;
  constexpr std::string_view slide = "2026-12-18T09:30:00.000001+00:00";
  const auto timing = PhotoSlideshowProgress::parse("1797586230:30:2026-12-18T09:30:00.000001+00:00");
  constexpr int64_t start_ms = 1797586200LL * 1000;
  assert(timing.progress(start_ms - 1001, slide) == -1);
  assert(timing.progress(start_ms - 1, slide) == 0);
  assert(timing.progress(start_ms, slide) == 0);
  assert(timing.progress(start_ms + 250, slide) == 3);
  assert(timing.progress(start_ms + 750, slide) == 9);
  assert(timing.progress(start_ms + 15000, slide) == 180);
  assert(timing.progress(start_ms + 29999, slide) == 359);
  assert(timing.progress(start_ms + 30000, slide) == 360);
  assert(timing.progress(start_ms + 90000, slide) == 360);
  assert(timing.progress(start_ms + 15000, "previous-slide") == -1);
  assert(timing.progress(0, slide) == -1);
  for (const auto value : {"", "off", "1797586230:0:slide", "1797586230:86401:slide",
                           "1797586230:10:", "1797586230:10ms:slide", "2026-12-18T09:30:00"}) {
    assert(PhotoSlideshowProgress::parse(value).progress(start_ms + 15000, "slide") == -1);
  }
}
