#pragma once

#include "esphome/components/espcontrol/button_grid.h"

#include "esp_rom_crc.h"

static bool benchmark_cover_cull_enabled = false;

extern "C" uint64_t espcontrol_benchmark_covered_pixels;
extern "C" lv_obj_t *espcontrol_benchmark_cover_panel() {
  return benchmark_cover_cull_enabled ? climate_control_modal_ui().panel : nullptr;
}
