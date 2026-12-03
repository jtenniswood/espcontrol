#pragma once

#include "modal_page_cover.h"
#include "page_modal_router.h"

// Route each native family fixture through the application boundary too. The
// independent router test exercises switching between different family ports.
template <ControlModalKind... Kinds>
auto modal_test_router(espcontrol::pages::PageModalPort& port) {
  using namespace espcontrol::pages;
  return PageModalRouter<sizeof...(Kinds)>({{{Kinds, &port}...}}, &port,
                                           [](void* owner, PageBindingToken token) {
                                             return static_cast<PageModalPort*>(owner)->valid_origin(token);
                                           });
}

// Match the shared shell so the native open/close and memory tests exercise
// the real page-cover lifetime even when a family supplies its own panel layout.
inline lv_obj_t* modal_test_create_panel(lv_obj_t* overlay) {
  auto* panel = lv_obj_create(overlay);
  espcontrol::modal_page_cover::attach(panel);
  return panel;
}
