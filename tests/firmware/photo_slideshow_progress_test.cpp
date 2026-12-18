#include "photo_slideshow_progress.h"

#include <cassert>

int main() {
  using espcontrol::PhotoSlideshowProgress;
  constexpr std::string_view slide = "2026-12-18T09:30:00.000001+00:00";
  const auto timing = PhotoSlideshowProgress::parse("1797586230:30:2026-12-18T09:30:00.000001+00:00");
  assert(timing.progress(1797586200, slide) == 0);
  assert(timing.progress(1797586215, slide) == 60);
  assert(timing.progress(1797586230, slide) == 120);
  assert(timing.progress(1797586290, slide) == 120);
  assert(timing.progress(1797586198, slide) == -1);
  assert(timing.progress(1797586215, "previous-slide") == -1);
  assert(timing.progress(0, slide) == -1);
  for (const auto value : {"", "off", "1797586230:0:slide", "1797586230:86401:slide",
                           "1797586230:10:", "1797586230:10ms:slide", "2026-12-18T09:30:00"}) {
    assert(PhotoSlideshowProgress::parse(value).progress(1797586215, "slide") == -1);
  }
}
