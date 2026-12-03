---
title: Diagnostics
description: Enable EspControl Diagnostics, capture a screenshot of your display, and download recent device logs.
---

# Diagnostics

Open **System > Diagnostics** on your [device setup page](/features/setup), just above **Factory Reset**, and turn on **Enable Diagnostics**. It’s off by default and remembers your choice across restarts. The tools are available on all EspControl displays with firmware that supports Diagnostics.

## Capture the Screen

1. Wake the physical display and open the page or popup you want to capture.
2. In Diagnostics, choose **Capture current frame** to preview what the display is showing.
3. Choose **Download capture** or right-click the preview and use your browser’s **Save Image** option to save a PNG at the display’s native resolution.

If the panel goes to sleep, wake it and capture again.

## Export Device Logs

1. Enable Diagnostics before reproducing the problem you want to report.
2. Once the problem occurs, choose **Export device logs** to download `espcontrol-device-logs.txt`.

The export includes a limited history of recent entries collected while Diagnostics was enabled during the current boot. Download the file before restarting the display or turning Diagnostics off, since both clear that history.

If the device setup page is unreachable or you need to record logs from startup, [collect logs over USB](/reference/collect-usb-logs).

If the dashboard asks you to update the display firmware, open [System > Firmware](/settings/system#firmware) to check for a version that includes Diagnostics.
