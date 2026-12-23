#pragma once

#include "page_confirmation_policy.h"
#include "page_entity_state_runtime.h"
#include "page_renderer_runtime.h"

namespace espcontrol::pages {
// Only literals survive dispatch. The graph may be refreshed during the call.
struct PageCardTap {
  PageBindingToken origin{};
  const char *interaction{"press"};
  const char *previous_state{nullptr};
  const char *requested_state{nullptr};

  void direction(PageEntityStateRuntime &graph, std::string_view entity, PageConfirmationAction action) {
    using A = PageConfirmationAction;
    switch (action) {
      case A::TURN_ON: interaction = "turn_on"; capture(graph, entity, "on"); break;
      case A::TURN_OFF: interaction = "turn_off"; capture(graph, entity, "off"); break;
      case A::OPEN: interaction = "open"; capture(graph, entity, "open"); break;
      case A::CLOSE: interaction = "close"; capture(graph, entity, "closed"); break;
      default: break;
    }
  }

  void capture(PageEntityStateRuntime &graph, std::string_view entity, const char *target = nullptr) {
    requested_state = target;
    const auto state = graph.read_attribute({origin.configuration, origin.card}, entity, {});
    if (state.status != PageEntityStatus::AVAILABLE) return;
    if (state.value == "on" || state.value == "off") {
      previous_state = state.value == "on" ? "on" : "off";
      if (!target) requested_state = state.value == "on" ? "off" : "on";
    } else if (state.value == "open" || state.value == "closed") {
      previous_state = state.value == "open" ? "open" : "closed";
    }
  }
};
} // namespace espcontrol::pages
