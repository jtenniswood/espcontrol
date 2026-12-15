#pragma once

#include "page_entity_state_runtime.h"

namespace espcontrol::pages {
// Multiple cards can share one channel. Their interests are combined once
// during preparation, before any retained or live values can be delivered.
namespace page_observers {
enum : uint16_t {
  MEDIA = 1u << 0, ARTWORK = 1u << 1, IMAGE = 1u << 2, FAN = 1u << 3,
  PERCENT = 1u << 4, NUMBER = 1u << 5, TEMPERATURE = 1u << 6, TIMER = 1u << 7,
  COVER = 1u << 8, ACCESS = 1u << 9, CALENDAR = 1u << 10, ALARM = 1u << 11,
};
}
struct PageCardDependencyPolicy {
#ifdef ESPCONTROL_LOW_HEAP_MEDIA_CONTROL
  bool low_heap_media_control{true};
#else
  bool low_heap_media_control{false};
#endif
};

// Declares state needed by stored, navigable pages without creating widgets.
// Forecast responses, local sensors, images and transient modal discovery have
// separate owners; this source covers their static HA state/attribute inputs.
class PageCardDependencies final : public PageDependencySource {
 public:
  explicit PageCardDependencies(PageCardDependencyPolicy policy = {}) : policy_(policy) {}
  bool enumerate(const PageStore &store, PageDependencySink &sink) const override;
  uint16_t observer_mask(const PageStore &store, CardId card) const override;
 private:
  PageCardDependencyPolicy policy_;
};
}  // namespace espcontrol::pages
