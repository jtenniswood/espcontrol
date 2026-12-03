# Review: f5549b6 "add Guition JC8048F550 5-inch ESP32-S31 display support"

Reviewed 2026-12-03. Cross-checked the new panel model against the vendor board
definition (`Guition-JC/Guition`, `components/board/guition_boards/jc8048f550/`).

## No-go items

1. **Commit message and code disagree about the pixel clock.** The message says a
   20 MHz pixel clock avoids intermittent flashing at the vendor's 24 MHz, but
   `components/mipi_rgb/models/guition.py` keeps `pclk_frequency="24MHz"` and no
   `pclk_frequency` appears anywhere under `devices/guition-esp32-s31-jc8048f550/`.
   The tree ships the vendor value (vendor file: `pclk_hz: 24000000`).
   *Decision: only the 24 MHz clock is used. Adjust the commit message and drop the
   AGENTS.md note that advises lowering `pclk_frequency`.*

2. **No user-facing docs page, though the docs path is published.**
   `docsPath: /screens/jc8048f550` is live in `devices/manifest.json`,
   `product/v2/device_catalog.json` and `docs/public/device-profiles.json`, but
   `docs/screens/jc8048f550.md` does not exist, and `docs/screens/index.md` does not
   list the screen. Every other manifest device has such a page (see `8714f6e` for
   the 7-inch V3). *Decision: docs deferred to a separate change.*

3. **AGENTS.md notes that the tree does not support.**
   - "Keep `bounce_buffer_rows: 0` … on the ESP32-S31 and ESP32-P4": no P4 device
     uses `mipi_rgb` (all P4 devices use `mipi_dsi`, which has no such option), and
     the `mipi_rgb` schema default is `20`; only the new device sets `0`.
   - "Never hard-code station Wi-Fi credentials in `builds/*.yaml`" while
     `builds/guition-esp32-s3-4848s040.yaml` still carries `ssid: "ESPControl"`.
   - "Guition board definitions are the reference" while vendor values for data
     endianness were overridden on hardware.
   *Decision: scope the bounce-buffer note to the S31 RGB path, remove the pixel
   clock note, state the vendor definitions as a starting point that must be
   verified on hardware, and phrase the Wi-Fi note as a rule for profiles rather
   than a claim about the current tree. The legacy S3 build profile is left alone -
   other targets are out of scope for this branch.*

4. **Release tooling rejects the new chip family.** `scripts/firmware_release.py`
   `DEVICE_CHIP_PATTERNS` only maps `esp32p4` and `esp32s3`, so
   `expected_chip_family_for_slug()` raises "does not declare a known ESP32 chip
   family" for `variant: esp32s31`, and release asset verification fails as soon as
   this device is published. (CI build matrix is fine: `scripts/device_matrix.py`
   auto-discovers `builds/guition-esp32-s31-jc8048f550.{yaml,factory.yaml}`.)
   *Decision: add the `esp32s31` pattern.*

## Out of place / copied wording

5. `devices/guition-esp32-s31-jc8048f550/device/device.yaml` sdkconfig comments:
   "The S3 display stack leaves little internal RAM for HTTPS OTA checks" in an S31
   file, and "remaining compatible with ESPHome 2026.4 and newer" carried over from
   the S3 device. *Decision: remove the S3 attribution and the unverified version
   claim.* The S3-only sdkconfig options were correctly left out.

6. `components/mipi_rgb/models/guition.py` names two panels ("JC8048F550 /
   JC8048F543") while only `GUITION-JC8048F550` is registered; the vendor keeps them
   as separate board definitions. *Decision: document only the F550.*

## Over-detailed comments

7. The GDMA/bounce-buffer explanation exists in four places: AGENTS.md,
   `components/mipi_rgb/display.py`, `device.yaml`, and the commit message. The
   `device.yaml` copy also ends with a bring-up symptom
   ("the scan also keeps running while settings are written to flash"), which this
   commit's own new "Code comments" rule rules out.
   *Decision: full explanation once in AGENTS.md, one line in `display.py` and in
   `device.yaml`; trim the model comment in `guition.py`.*

## Smaller points

8. `display.py` calls `get_esp32_variant()` without the config being validated; the
   helper accepts it. Left as-is: the schema already restricts supported variants.
9. `common/device/screen_cover_art.yaml:2199` releases the cover-art image eagerly
   only for `target_mode == CAMERA` or `guition-esp32-s3-4848s040`.
   *Decision: keep the existing behaviour (the S31 keeps the cached artwork like the
   P4 line) and state the reason in the PR body, with a memory watch added to the
   testing notes. If it ever changes, add the slug with a one-line reason - the
   profile `memoryTier` field only drives dialog layout and cannot be reused.*
10. The vendor panel config has `need_reset: true`; the model has no reset handling.
    Confirm the panel boots reliably without a reset pulse.
11. The board also carries a microSD slot (SDMMC 4-bit, GPIO20-25) and an ES8389
    audio codec; both unused. Assumed deliberate for a first bring-up.
12. `scripts/device_profiles.py`: `CAMERA_SCREENSAVER_DEVICE_SLUGS` now exceeds the
    one-line style used by neighbouring sets.

## Verified good

- Pins, timings, `pclk_inverted`, BGR colour order, GT911 on I2C GPIO2/3 with
  800x480 calibration, and backlight GPIO17 at 20 kHz match the vendor board files.
- Generated artifacts are current and checks pass: `generate_device_manifest.py
  --check`, `generate_device_slots.py --check`, `check_product_model_v2.py`,
  `check_product_snapshot.py`, `check_product_schema.py`,
  `check_firmware_modal_layouts.py`, `tests/firmware/device_ui_limits_test.py`,
  `tests/firmware/card_curve_button_theme_test.py`.
- The relaxed `double_buffered` validation matches the C++ path
  (`bounce_buffer_size_px = 0` → direct PSRAM DMA is supported).
- Not verified: firmware compile, physical device behaviour.
