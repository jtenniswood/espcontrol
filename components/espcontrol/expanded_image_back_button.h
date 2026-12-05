#pragma once

// Include after the control-modal shell helpers.
inline void image_card_style_modal_back_button(lv_obj_t *btn, const ControlModalLayout &layout) {
  if (!btn) return;
  control_modal_style_translucent_chrome_button(btn);
  lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, LV_PART_MAIN);
  lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, static_cast<lv_style_selector_t>(LV_STATE_PRESSED));

  if (!control_modal_uses_compact_portrait_tuning(layout)) return;
  const auto size = control_modal_scaled_px(58, layout.short_side);
  if (size <= layout.back_size) return;
  lv_obj_set_size(btn, size, size);
  lv_obj_align(btn, LV_ALIGN_TOP_LEFT, layout.back_inset_x, layout.back_inset_y);
}
