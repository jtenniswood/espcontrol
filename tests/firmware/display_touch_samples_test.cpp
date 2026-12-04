#include "display_touch_samples.h"

#include <cassert>

using espcontrol::display_runtime::PointerSamples;

int main() {
  PointerSamples samples;
  assert(!samples.read().pressed);
  assert(!samples.push({}));

  // A complete tap can arrive before the next LVGL timer pass.
  assert(samples.push({10, 20, true}));
  assert(samples.push({}));
  auto point = samples.read();
  assert(point.pressed && point.x == 10 && point.y == 20);
  assert(!samples.read().pressed);
  assert(!samples.pending());

  // Preserve the start of a drag and its final movement, while dropping
  // redundant positions. Repeated reads during a hold remain pressed.
  assert(samples.push({10, 20, true}));
  assert(!samples.push({10, 20, true}));
  assert(samples.push({30, 40, true}));
  assert(samples.push({50, 60, true}));
  assert(samples.read().x == 10);
  point = samples.read();
  assert(point.pressed && point.x == 50 && point.y == 60);
  assert(samples.read().pressed && !samples.pending());

  // Even if several whole taps accumulate behind a previously read press,
  // deliver the pending release first and finish at the latest state.
  for (int i = 0; i < 10; ++i) {
    assert(samples.push({}));
    assert(samples.push({i, i, true}));
  }
  assert(samples.push({}));
  assert(!samples.read().pressed);
  while (samples.pending()) point = samples.read();
  assert(!point.pressed);

  assert(samples.push({8, 8, true}));
  samples.reset();
  assert(!samples.pending() && !samples.read().pressed);
}
