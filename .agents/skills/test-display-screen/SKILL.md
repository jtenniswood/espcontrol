---
name: test-display-screen
description: Capture and inspect the real EspControl panel when asked to test firmware UI, verify a rendered page or modal, or get a physical display screenshot. Currently supports the 4-inch Guition 4848S040 (ESP32-S3) running capture-enabled development firmware.
---

# Test an EspControl display screen

Capture the rendered pixels from the physical panel and use the PNG as evidence for the requested visual check. Use the address supplied by the user. In the local test setup, the 4-inch S3 is at `192.168.6.105`. Its capture-enabled development build provides **System → Diagnostics** and returns a native 480 × 480 frame.

## Put the panel in the requested view

For a current-screen check, capture the panel as it is. For a particular page or modal, use an available and authorized panel navigation action for the verified device. The firmware's [navigation actions](../../../common/device/api_navigate.yaml) and [modal and subpage actions](../../../common/device/api_open_modal.yaml) document the accepted parameters. Prefer `open_modal` to activating a card when testing its controls. If remote navigation is unavailable, ask the user to wake the panel and open the requested view.

Keep capture read-only by default. Use the `flash-displays` skill if the user also requests firmware installation.

## Capture and inspect

From the active EspControl checkout, use the repository's Python downloader. Run a copy from a temporary directory so captures stay out of the working tree. Replace the example address for a different S3 and give each test frame a descriptive filename.

```sh
repo_root=$(git rev-parse --show-toplevel) &&
capture_dir=$(mktemp -d "${TMPDIR:-/tmp}/espcontrol-screen.XXXXXX") &&
cp "$repo_root/screen-captures/capture.py" "$capture_dir/" &&
python3 "$capture_dir/capture.py" 192.168.6.105 current-screen
```

Open the PNG at the printed path with an image-viewing tool. Check the requested visible details, such as the page title, card state, modal, orientation, or clipping. For a before-and-after check, use distinct filenames and inspect both images. Report the view observed, the checks it supports, and anything that still needs verification. Keep the PNG local unless the user asks to save or share it elsewhere.

If the panel requires web authentication, open its dashboard in a signed-in browser and expand **System → Diagnostics**. Choose **Capture current frame** and **Download capture**. If the panel returns an unavailable frame, verify that it is awake and retry once. If Diagnostics is unavailable, check the address and firmware before continuing. See the [capture guide](../../../screen-captures/README.md) for the manual workflow.
