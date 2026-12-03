#pragma once

constexpr int CARD_SUBLABEL_GAP = 2;
constexpr lv_opa_t CARD_SUBLABEL_OPACITY = LV_OPA_70;

inline void apply_card_sublabel_style(lv_obj_t *label, lv_obj_t *card,
                                      const lv_font_t *font) {
  lv_obj_set_style_text_font(label, font, LV_PART_MAIN);
  lv_obj_set_style_text_color(label,
    lv_obj_get_style_text_color(card, LV_PART_MAIN), LV_PART_MAIN);
  lv_obj_set_style_text_opa(label, CARD_SUBLABEL_OPACITY, LV_PART_MAIN);
}
