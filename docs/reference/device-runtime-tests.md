---
title: Device Runtime Tests
description: Validate a flashed EspControl panel and collect crash, restart, connection, and memory evidence.
---

# Device Runtime Tests

Use this suite after flashing a test build. It checks the device identity and web
API, watches the native ESPHome connection and crash logs, detects a boot-clock
reset, and records free heap and PSRAM diagnostics. It does not flash firmware or
change saved configuration.

## Set up

Use the pinned Python environment from [Contributing](./contributing#preparing-a-branch).
ESPHome provides the `aioesphomeapi` dependency. Python 3.12 or newer is recommended.
Run commands from the repository root with that environment active.

Start with a passive two-minute check, replacing the example address:

```sh
npm run test:device-runtime -- --host 192.168.6.105 --duration 120
```

The target is always explicit; the runner does not discover or test other panels.
It needs the device's HTTP API (port 80) and native ESPHome API (port 6053).
Use `--http-port` or `--api-port` for other ports. It checks HTTP every ten seconds
and listens continuously for native disconnects and crash signatures.

## Exercise a card

To repeatedly open and close the media panel, name an entity already configured
on that device:

```sh
npm run test:device-runtime -- --host 192.168.6.105 --duration 180 \
  --modal-entity media_player.office --modal-cycles 30 --modal-dwell 1
```

This visibly wakes the display and changes the open panel. It requires the
`open_modal` and `close_modal` native actions. An actual device log confirming the
panel opened is required for each cycle. The runner attempts to close it after
each opening and on interruption; it cannot restore the previous screen or sleep
state. It sends no playback, grouping, volume, or Home Assistant service commands.
Use the physical panel for those functional checks.

Choose a duration long enough for all cycles: each takes at least twice the dwell
time, plus API and rendering time. Incomplete cycles fail the run. For a longer
observation, increase `--duration`, for example to `1800` for 30 minutes. Memory
sensors normally update once per minute, so use several minutes to compare them.
Recorded memory changes are evidence to investigate, not an automatic leak diagnosis.

Optionally require an exact ESPHome version and build timestamp, as reported by
the device's native API:

```sh
npm run test:device-runtime -- --host 192.168.6.105 \
  --expect-version 2026.9.1 --expect-build '2026-10-17 19:13:43 +0100'
```

For protected devices, set `ESPCONTROL_API_PASSWORD` or
`ESPCONTROL_API_NOISE_PSK` for the native API, and `ESPCONTROL_HTTP_USERNAME` /
`ESPCONTROL_HTTP_PASSWORD` for HTTP authentication. Credentials are read from the
environment and are not included in reports.

## Read the result

Each run creates a fresh directory under `build/device-tests/` containing:

- `report.md`: a readable result and its limitations.
- `report.json`: identity, build, failures, counts, and memory ranges.
- `events.jsonl`: timestamped health samples and relevant failure evidence.

Use `--output path/to/new-directory` to select the location. Existing directories
are refused so earlier evidence is preserved. Other device error logs are retained
for investigation without automatically classifying them as crashes. Reports contain the target address,
device identity, and relevant sanitized logs; review them before sharing.

Exit status `0` means the observed window passed. Status `1` means a failure or
incomplete coverage, including missing heap diagnostics, interrupted testing, or
an HTTP/native connection failure that later recovered. Status `2` indicates
invalid arguments or a missing dependency. A run needs at least two successful
HTTP samples and a native connection; very short durations may fail coverage.
`--min-heap-percent` changes the default 5% minimum free-heap threshold.

A restart is detected from the device's boot-relative event clock, allowing its
normal 32-bit wrap. A connection failure alone is not classified as a confirmed
crash, and a restart does not identify its cause. A pass covers only the observed
window. Panics before Wi-Fi or log delivery can require [USB logs](./collect-usb-logs).
Touch responsiveness, visual layout, speaker grouping, and playback still need
physical device testing.

The runner's own offline tests are included in the fast/CI checks. Run them alone
with `npm run check:device-runtime-tests`; they use mocked APIs and a local HTTP
fixture, without contacting hardware.

## 10-inch V3 display performance

The local `builds/guition-esp32-p4-jc8012p4a1-v3-benchmark.yaml` build adds
touch, LVGL, heap and FreeRTOS timing counters to the normal V3 factory
configuration. Use the same instrumented build settings for baseline and
candidate firmware. Capture one workload per run and avoid rebooting during a
capture. Start the runner before the workload so the first complete sample
precedes the measured actions. Add the existing `--modal-entity` option for
repeatable remote modal cycles. With `--capture-display` the runner waits for
the first benchmark sample before it opens a modal. Allow enough observation
time for the cycles and a final report after the last redraw.

For the buffer-size comparison, use
`builds/guition-esp32-p4-jc8012p4a1-v3-benchmark-quarter-buffer.yaml` as the
candidate. It sets the LVGL draw and rotation buffer size to 25% of a frame.
Compare it with the benchmark build above, which uses the normal V3 allocation
policy. Check full-screen redraws and all supported orientations as well as
the repeated modal workload. Smaller buffers make LVGL split large redraws
into more transfers, so check frame timing alongside available memory. The
summary records the allocated LVGL draw buffer size, so a baseline that fell
back to a smaller allocation remains distinguishable.

For the DSI transfer comparison, use
`builds/guition-esp32-p4-jc8012p4a1-v3-benchmark-staged-dsi.yaml` against the
quarter-buffer build. It keeps ESPHome's LVGL and rotation path and gives the
DSI driver one PSRAM buffer for transfers. This lets the next region render
while DMA reads the previous region. The refresh waits for its final transfer.
Confirm the summary reports both allocated `dsi_staging_bytes` and nonzero
`dsi_staged_submissions` for the workload before comparing CPU, frame timing,
and memory. The staging path adds a copy and uses additional PSRAM, so include
those costs in the comparison.

For a dedicated worker comparison, use
`builds/guition-esp32-p4-jc8012p4a1-v3-benchmark-native-flush.yaml` against the
quarter-buffer build. At the default 90° orientation, the worker rotates and
transfers an eligible region while LVGL can draw into a second buffer. Other
orientations, unsupported regions, and rejected hardware rotations use the
normal ESPHome flush. Use `native_flush_regions` to confirm the worker ran,
`native_flush_bytes` to account for its two extra PSRAM buffers, and
`cpu_task_ticks` to compare the ESPHome loop and display worker. Confirm
visible output after rotation, wake, and repeated full-screen redraws.

Compare `builds/guition-esp32-p4-jc8012p4a1-v3-benchmark-direct-dsi.yaml`
with the dedicated worker build to isolate the copy into the LCD framebuffer.
The direct build rotates eligible RGB565 regions into the existing scanout
buffer and allocates only the second LVGL draw buffer. Check that the summary
reports nonzero `native_flush_regions` and half the worker's `native_flush_bytes`.
Compare `lvgl_flushed_pixels` to confirm both runs submitted comparable work.
Use high-speed video to check scanout, since writes and scanout can overlap.

The `builds/guition-esp32-p4-jc8012p4a1-v3-benchmark-direct-dsi-single-buffer.yaml`
profile uses the same direct path with one LVGL draw buffer. Compare it with
the two-buffer direct build to see how much rendering benefits from overlap
with pixel transfers. Expect zero additional worker pixel-buffer bytes and
nonzero worker regions. LVGL waits before reusing its only draw buffer.

The `builds/guition-esp32-p4-jc8012p4a1-v3-benchmark-direct-dsi-sync.yaml`
profile calls the accelerator from the LVGL flush callback. Use the
single-buffer worker build as its control. Expect nonzero `native_flush_regions`
and no `display_worker` in `cpu_task_ticks` for the synchronous profile.

The `builds/guition-esp32-p4-jc8012p4a1-v3-benchmark-native-touch.yaml` profile
routes the touchscreen's press, movement and release samples to an EspControl
buffer. It keeps the existing LVGL input timer for held touches and schedules an
earlier read when a sample arrives. Compare it with the synchronous single-buffer
profile. On the panel, check a quick tap, a continuous slider drag, subpage swipe,
a three-second long press and the first tap after the screen sleeps. Repeat
after rotation. Measure physical tap-to-visible response with the same setup on
both builds.

The `builds/guition-esp32-p4-jc8012p4a1-v3-benchmark-remote-navigation.yaml`
profile routes remote navigation, modal and subpage mutations through a bounded
command queue. ESPHome still owns the UI loop during this stage. Compare against
the native-touch profile, with the same display and touch settings. Exercise
open and close pairs in order, including while the display is asleep or Home
Assistant reconnects. Verify that a stopped wake script cannot open stale
controls and that the paired Home Assistant actions retain their arguments.

The `builds/guition-esp32-p4-jc8012p4a1-v3-benchmark-light-ui.yaml` profile
delivers Home Assistant Light Control state to the current display owner. Test
a light card on the main grid and on a subpage. Open its modal and change the
brightness and colour temperature from Home Assistant while dragging and after
release. Reconfigure the card while state updates are arriving and verify the
replacement card receives only its own state. Compare the visible value and the
Home Assistant command sent on release with the remote navigation profile.

The `builds/guition-esp32-p4-jc8012p4a1-v3-benchmark-ui-task.yaml` profile
runs LVGL timer passes, queued remote navigation, and pending Light Control
updates on a FreeRTOS task on the other core. ESPHome waits for each operation
to finish and runs its completion callbacks on its own loop. Legacy widget
access still runs on that loop between handoffs. Compare with the light UI
profile on the same panel. Check `timer_runs`, `command_runs`, the worker's
remaining stack, and `lvgl_timer_task` in the CPU breakdown. Compare idle and
interaction timing and memory before relying on a dedicated task for a pilot.

The `builds/guition-esp32-p4-jc8012p4a1-v3-benchmark-ui-deadline.yaml` profile
skips the task handoff while LVGL's next timer is still in the future. It keeps
the same stack size, core and display transfers. Compare it with the serialized
UI task profile. Record `skipped_timer_runs` and check ordinary and rapid taps,
the configured long press, rotation and wake, and pending Home Assistant
updates. Use idle windows with equal redraw work when comparing CPU.

The `builds/guition-esp32-p4-jc8012p4a1-v3-benchmark-ui-touch-idle.yaml`
profile pauses the pointer's periodic timer until a new touch sample arrives.
A held touch still uses LVGL's timer for long press and repeat events.
Compare it with the deadline profile and include a tap with both edges in one
loop, a drag followed by release, and a held touch. Verify that an idle screen
still responds to Home Assistant-driven redraws.

The `builds/guition-esp32-p4-jc8012p4a1-v3-benchmark-ui-light-actions.yaml`
profile queues outgoing Light Control modal commands for ESPHome to send after
the UI operation ends. On the same panel, exercise power, brightness, colour
temperature, and colour presets against Home Assistant. Check that commands
arrive in order when switching controls quickly. A scripted LVGL release on
the UI task can verify the command path independently of physical touch timing.

The `builds/guition-esp32-p4-jc8012p4a1-v3-benchmark-modal-cover.yaml` profile
compares drawing with and without skipping the dashboard under the opaque
part of the climate modal. Make a local copy of `managed_components/lvgl__lvgl`
from a V3 build with LVGL 9.6.0, excluding the component manager's
`.component_hash` and `CHECKSUMS.json` files. Apply
`builds/support/lvgl_modal_cover_9_6_0.patch` from the root of the copy and set
`ESPCONTROL_V3_LVGL_SOURCE` to that directory before building. The profile starts
with the optimization disabled.

Open the climate modal and call `benchmark_cover_pixels` to compare full
RGB565 scanout checksums with the optimization off, on, then off. Require all
three checksums to match and use `benchmark_cover_report` to confirm the
covered-pixel count increased. Then run the same open and close workload on
the same firmware with `benchmark_cover_enable` set to false and true in turn.
Record CPU use and render timings as well as the covered-pixel count.

To measure the cost of the separate UI task, leave the cover optimization
enabled and repeat the workload with `benchmark_cover_ui_worker` set to
true and false. The panel reports `ui_worker` after each change. Record
idle and modal CPU use, render p95, and free internal RAM. Run the checksum
check after each change to verify the drawing path still produces the same
pixels.

The `builds/guition-esp32-p4-jc8012p4a1-v3-benchmark-masked-layer.yaml`
profile adds direct composition of eligible rounded-card layers. Apply
`builds/support/lvgl_masked_layer_9_6_0.patch` to the same local LVGL copy
after the modal cover patch. Enable the cover optimization and keep the UI
task disabled for both test runs. Call `benchmark_mask_pixels` on the
dashboard and require matching checksums and a positive masked-pixel count.
Then compare `benchmark_mask_enable` off and on using the same modal
workload. Include the render time when closing the modal and revealing the
dashboard.

The `builds/guition-esp32-p4-jc8012p4a1-v3-native-pilot.yaml` profile uses
the normal V3 factory configuration. ESPHome fetches the pinned LVGL source
and applies both patches in the build directory.
It enables the smaller draw buffer, direct display transfer, buffered touch
and both rendering changes on the ESPHome loop. Build it with the same
factory substitutions and generate the standard factory image, OTA image
and Web Serial manifest. Use the original V3 factory profile as the
compatibility control for provisioning, Home Assistant discovery and
actions, and OTA. The pilot exposes the regular V3 API.

Include `builds/support/v3_scanout_benchmark.yaml` as an extra package in
both the standard and native V3 test builds to time redraws against the
display's DPI vertical-sync signal. Compare `render_us` from LVGL render
start through frame transfer and `to_vsync_us` from that point to the
first subsequent vertical sync. Check the dropped sample count before
comparing timings. The electrical measurement ends at panel synchronization.
Physical touch acquisition and the LCD's visible response require separate
measurements.

The native V3 build also reports `scanout_direct` for accelerated writes into
the display framebuffer. `phase_us` records the time since the last DPI sync
interrupt at submission, and `transfer_us` measures the blocking accelerator
call. `row` and `height` give the destination rows in panel coordinates.
`crossed_vsync` records whether a new sync arrived during the measured write.
Use this to find transitions to film. The sync interrupt alone cannot show
which pixels the LCD displayed during a write.

For the visible check, include `builds/support/display_optical_workload.yaml`
in both V3 test builds. Call `benchmark_optical_begin` to show the **TAP** target.
On a press, its black and white halves trade places across the full display.
Keep the panel, orientation, backlight settings, and camera position fixed.
Use 120 fps or faster if available and keep the finger and display in view.
Capture 45 physical taps per run on the original, the pilot, and a repeat of
the original. For each tap, record the first frame with finger contact and the
first frame with visible feedback. Compare median and p95 latency using the
capture timestamps. Look for horizontal discontinuities during full-screen
transitions at each supported orientation. `benchmark_optical_step` triggers
one transition for unattended tearing recordings. Use a static clip to
identify camera artifacts, and call `benchmark_optical_end` to return to the
dashboard.

For a repeatable JPEG workload, include `builds/support/display_jpeg_workload.yaml`
in each local profile and supply `benchmark_jpeg_url` for a test image served on
the local network. The fixture draws the image in the lower-right corner during
the test. Call `benchmark_start_images` before the timed actions.
Call `benchmark_request_image` at the same points in each modal sequence and
use the numbered `benchmark_jpeg` log entries to verify that every image reached
LVGL. Finish with `benchmark_stop_images`. Keep the JPEGs and display settings
the same across the runs. The V3 native pilot enables the faster RGB565 resize
filter. To measure that filter by itself, add
`-DUSE_ESPCONTROL_FAST_RGB565_RESIZE` to `esphome.build_flags` in a copy of the
reference profile and compare the two builds using the same image workload.

For a worker comparison, add `-DUSE_ESPCONTROL_P4_BACKGROUND_JPEG` to the fast-resize
profile. The worker handles opaque RGB565 JPEGs received by the local P4 image
pipeline. Confirm the hardware decode log has the `[worker]` suffix for each
requested image and that the numbered LVGL updates still arrive. Keep the same
request cadence on both builds. For each requested image, record time to the
numbered LVGL update and the round-trip times of 10 authenticated native API
device-info requests starting just after the image request, with 50 ms between
queries. Compare both overall API latency and the slowest query in each image
window. This measures API responsiveness during image processing. Use the
physical touch check separately. Test progressive JPEG fallback, a target-size
change during transfer, and cancelled updates before enabling the worker for users.

```sh
npm run test:device-runtime -- --host 192.168.6.103 --capture-display --output build/display-baseline
python3 scripts/summarize_display_benchmark.py build/display-baseline/display-benchmark.log
```

Use equal-duration idle, slider/navigation and image-heavy workloads, and
alternate baseline and candidate runs on the same panel. Record the firmware
commit, orientation, dashboard, and action count alongside each capture. The
summary reports elapsed time, combined CPU busy time, CPU use in core order
(0, 1), minimum heap availability, touch counts, and LVGL timings. Refresh intervals
include idle gaps, so compare them within the same continuous interaction.
Compare `lvgl_flushed_pixels` over equal workloads to measure how many pixels
the firmware submits to the display driver.
The render timings break out time inside flush callbacks and buffer waits. The
remaining render time includes LVGL work and task scheduling. Hardware can
continue transferring while LVGL draws, so this measures time spent by LVGL in
those phases. Use high-speed video to measure
touch-to-visible feedback and check scanout for tearing. Repeat the normal
installer, OTA, and existing Home Assistant automation checks before rollout.
The summary drops an unfinished final report so CPU, frame timing, and touch
counts describe the same interval. Capture at least two complete reports.
For older captures without event counts, the summary uses the next report as
the boundary and discards the last report.
