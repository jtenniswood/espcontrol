#pragma once

#include "esphome/components/espcontrol/button_grid.h"

extern "C" {

lv_obj_t *espcontrol_benchmark_cover_panel() {
  return climate_control_modal_ui().panel;
}

bool espcontrol_benchmark_fast_mask_blend = true;

}
