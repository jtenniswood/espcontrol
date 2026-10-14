#pragma once

#include "device_ui_limits.h"

// Production builds select their profile in generated device packages. Retain
// the historical fallback for standalone consumers and host-test harnesses.
#ifndef ESPCONTROL_MAX_GRID_SLOTS
#ifdef ESPCONTROL_DEVICE_UI_SLOT_COUNT
#define ESPCONTROL_MAX_GRID_SLOTS ESPCONTROL_DEVICE_UI_SLOT_COUNT
#else
#define ESPCONTROL_MAX_GRID_SLOTS 25
#endif
#endif

#ifdef ESPCONTROL_DEVICE_UI_SLOT_COUNT
static_assert(ESPCONTROL_MAX_GRID_SLOTS == ESPCONTROL_DEVICE_UI_SLOT_COUNT,
              "Grid capacity must match the generated device UI profile");
#endif

constexpr int MAX_GRID_SLOTS = ESPCONTROL_MAX_GRID_SLOTS;
static_assert(MAX_GRID_SLOTS > 0, "ESPCONTROL_MAX_GRID_SLOTS must be positive");

#ifndef ESPCONTROL_CARD_BACKGROUND_MAX_ACTIVE
#define ESPCONTROL_CARD_BACKGROUND_MAX_ACTIVE ESPCONTROL_MAX_GRID_SLOTS
#endif
#ifndef ESPCONTROL_CARD_BACKGROUND_RESIDENT_FRAMES
#define ESPCONTROL_CARD_BACKGROUND_RESIDENT_FRAMES ESPCONTROL_CARD_BACKGROUND_MAX_ACTIVE
#endif

constexpr int CARD_BACKGROUND_MAX_ACTIVE = ESPCONTROL_CARD_BACKGROUND_MAX_ACTIVE;
constexpr int CARD_BACKGROUND_RESIDENT_FRAMES = ESPCONTROL_CARD_BACKGROUND_RESIDENT_FRAMES;
static_assert(CARD_BACKGROUND_MAX_ACTIVE > 0 && CARD_BACKGROUND_MAX_ACTIVE <= MAX_GRID_SLOTS,
              "Card background active limit must fit the device grid");
static_assert(CARD_BACKGROUND_RESIDENT_FRAMES > 0 &&
                  CARD_BACKGROUND_RESIDENT_FRAMES <= CARD_BACKGROUND_MAX_ACTIVE,
              "Card background resident frame pool must fit the active limit");
// Keep the existing conservative per-page scratch capacity during migration.
// This serves legacy first-level encoding, never a retained nested tree.
constexpr int MAX_SUBPAGE_ITEMS = MAX_GRID_SLOTS * MAX_GRID_SLOTS;

inline int bounded_grid_slots(int num_slots) {
  if (num_slots < 0) return 0;
  return num_slots > MAX_GRID_SLOTS ? MAX_GRID_SLOTS : num_slots;
}
