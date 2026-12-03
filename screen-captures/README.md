# Capture EspControl screens for documentation

Use an EspControl panel running firmware with **System → Diagnostics**. Capture saves the rendered pixels at the panel's native resolution, including the clock bar, subpages and open modals. Turn on **Enable Diagnostics** before capturing a screen or collecting logs. The panel remembers your choice across reboots and clears the log history when you turn Diagnostics off.

From this branch's checkout, use the repository's pinned ESPHome version and place your Wi-Fi secrets in the device folder. To build and install over USB, run the command below with your display's `dev.yaml`. This example uses the 4-inch Guition 4848S040.

```sh
python3 scripts/local_esphome.py devices/guition-esp32-s3-4848s040/dev.yaml run
```

## Capture from a browser

1. Set up the layout in the panel's editor. To reuse a layout, import its JSON under **System → Backup**. Export the current layout first if you want to restore it later.
2. Open the panel's dashboard in a browser on the same network and expand **System → Diagnostics**. If prompted, sign in with the panel's web credentials.
3. Wake the panel, open the page or modal you want, and wait for the view to settle.
4. Click **Capture current frame**, check the preview, then click **Download capture**. Rename the PNG to describe the view, such as `light-modal.png`. Save it in `screen-captures/images/` if you are collecting reference shots in this checkout.

If the panel falls asleep, wake it and capture again. If Diagnostics is unavailable, check that the panel is running firmware with this feature.

Use **Export device logs** in the same panel to download a text file with recent entries recorded while Diagnostics was enabled in the current boot.

## Save directly into the checkout

With the view open on the panel, run this from the repository root with Python 3:

```sh
python3 screen-captures/capture.py PANEL_ADDRESS light-modal
```

The command creates `screen-captures/images/light-modal.png`. Choose a fresh name for each capture. For a panel with web authentication enabled, download through the browser.

For agent-led visual checks, use the [test-display-screen skill](../.agents/skills/test-display-screen/SKILL.md).

## Recreate a shot

Export a layout backup using **System → Backup → Export** and record the panel model, firmware version or Git commit, page and modal. Home Assistant values and live artwork reflect the moment you capture them. Review images before publishing them because the PNG includes any private information visible on the panel.
