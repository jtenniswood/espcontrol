---
title: "Display Settings"
description: Configure EspControl brightness, screen rotation, and notification duration.
---

# Display

Match the physical screen to its room and mounting position, and set how long notifications appear. Open **Screen > Display** on your [device setup page](/features/setup).

| Setting | What to do |
|---|---|
| [Backlight](/settings/display#backlight) | Set fixed brightness, sunrise/sunset levels, or timed day/night levels. |
| [Rotation](/settings/display#rotation) | Turn the interface to match the panel’s mounting orientation. |
| [Notifications](/settings/display#notifications) | Set how long notifications stay on screen and how their images fit. |

Start with **Backlight > Manual** and set a comfortable level. Set Rotation if needed, then choose **Apply Configuration** and check the physical screen. Rotation appears only on supported panels.

For dimmed or overnight brightness, use [Sleep & Schedule](/settings/sleep).

## Backlight

Open **Screen > Display > Backlight** on your [device setup page](/features/setup).

1. Choose a mode from the table below.
2. Use the slider or type a whole percentage from 1% to 100%. Press Enter or leave the field to apply a typed value.
3. For **Timed**, enter **Dawn** and **Dusk**. For **Automatic**, check the displayed sunrise and sunset times and your [timezone](/settings/system#time).

| Mode | What to set |
|---|---|
| **Manual** | One **Brightness** level. |
| **Automatic** | **Daytime Brightness** and **Nighttime Brightness**, switching at locally calculated sunrise and sunset. |
| **Timed** | The same day/night levels, switching at your **Dawn** and **Dusk** times. |

For example, Dawn `07:00` and Dusk `22:00` use the daytime level between those times. Before the clock syncs, the panel uses daytime brightness.

### Sleep Brightness

The [screensaver](/settings/sleep#screensaver) and [Night Schedule](/settings/sleep#night-schedule) have their own dimmed-screen and clock brightness settings. **Display Off / Screen Off** turns the backlight off completely. Waking normally restores the appropriate brightness; a temporary wake during Night Schedule uses its saved wake settings.

### Home Assistant Control

Find **Screen: Brightness Mode** and **Display Backlight** under **Configuration** on the panel's Home Assistant device page. The brightness mode's **Sunrise and sunset** and **Fixed times** options correspond to **Automatic** and **Timed** in web setup.

Home Assistant skips **Display Backlight** when a light action targets an area, floor, or device. Select the entity directly to control the panel. For an action that targets every light with `entity_id: all`, explicitly exclude the backlight.

Changing Display Backlight's brightness selects Manual mode. Turning it on or off keeps the selected mode, so sleep/wake automations can still use automatic brightness.

## Rotation

Rotation changes the direction the panel UI faces, so the same device can be mounted in the orientation that suits your installation.

You will find this control in **Screen > Display > Rotation** on the panel web page. Choose the rotation that matches how the panel is mounted.

The available choices depend on the panel model and firmware support. Most supported panels offer 0, 90, 180, and 270 degree options. The setup preview updates when you change the value, and the setting is saved on the device.

If the rotation card is not shown, update the firmware first and check that your panel model supports rotation.

## Notifications

Open **Screen > Display > Notifications** on the device setup page. Under **Dismiss notifications**, choose **After a delay** and enter the **Duration (seconds)**, or choose **Until dismissed** to leave notifications on screen until someone closes them. The device saves this default for new text and image notifications. A Home Assistant action with its own timeout overrides the default for that notification.

Set **Image fit** to **Fit** to show the whole image or **Fill** to crop it to the panel. Both defaults are also available on the panel’s ESPHome device page in Home Assistant. [Send a notification](/getting-started/home-assistant-actions#send-a-notification-to-the-panel)
