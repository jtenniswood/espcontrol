---
title: "Appearance Settings"
description: Configure EspControl active colour, card style, theme, idle timeout, and clock bar in one guide.
---

# Appearance

Open **Screen > Appearance** on your [device setup page](/features/setup). Use the sections below to change your cards, choose a theme, return home after inactivity, or configure the top bar.

Changes are saved on the panel and included in [backups](/settings/system#backup). Check the physical screen after making changes.

For one card's label or icon, open **Layout**, select the card, and choose **Edit** on your [device setup page](/features/setup). For brightness or orientation, open [Display](/settings/display).

## Active Colour

Open **Screen > Appearance > Active Colour** on your [device setup page](/features/setup).

Choose a preset under **Active Colour**, or use the eyedropper swatch for a custom colour. This is the highlight used when a card is active. The reset icon restores the default orange. Text and icons adjust their contrast automatically.

To change a single card, right-click it in **Layout** and open **Change Colour**, or edit its **Custom Colours**. You can also select several cards together or recolour a subpage's **Back** card. **Reset Colour** restores its default background.

In a card's **Custom Colours**, choose its **Active state colour**:

| Choice | Result |
|---|---|
| **Matching** | Uses a lighter or darker shade of the card colour; default cards use the global active colour. |
| **Global** | Uses the colour from **Screen > Appearance > Active Colour**. |
| **Custom** | Lets you pick a separate active colour. |

Sensor, Door/Window, and Presence cards also need **Active Colour** enabled in their card settings. Artwork, full QR images, and status colours keep their own appearance.

## Card Style

Open **Screen > Appearance > Card Style** on your [device setup page](/features/setup).

Choose **Card curve > Small**, **Medium**, or **Large**. Medium is the default. This changes the corners of home-screen and subpage cards, including **Back**, and the preview follows the panel.

## Theme

Open **Screen > Appearance > Theme** on your [device setup page](/features/setup).

Choose a mode:

- **Dark** or **Light** for a fixed appearance.
- **Automatic > Sunrise & Sunset** to switch using the panel's calculated solar times. Set the correct [timezone](/settings/system#time) first; no Home Assistant sun entity is needed.
- **Automatic > Manual** to set **Light from** and **Dark from** in 24-hour `HH:MM` format. The light period can cross midnight; equal times keep Dark active.

Automatic keeps the last appearance while time or solar data is unavailable, and starts in Dark after a fresh boot until that data is known. The clock screensaver keeps its black background and saved text colour.

## Idle

If you navigate to a [subpage](/features/subpages) or leave a popup open and walk away, the panel can automatically return to the home screen after a set amount of time. This keeps the display on the main card grid so it's ready to use the next time you glance at it.

### Idle Settings

Configured in **Screen > Appearance > Idle** in [Setup](/features/setup).

**Return Home After** — how long the panel waits without a touch before switching back to the home screen. Choose from:

- **Disabled** — stay on whatever screen was last shown
- 10, 20, or 30 seconds
- **1 minute** (the default), 2 minutes, or 5 minutes

### How Idle Works

The idle timer restarts every time you touch the screen. If you're already on the home screen with no popup open, nothing changes. If a subpage or popup is active, the timer closes it and returns to the home screen.

The idle timer runs independently from the [screensaver](/settings/sleep#screensaver). Each uses its own timeout; the panel only returns home first if the idle timeout is shorter.

## Clock Bar

The clock bar is the narrow status area at the top of the panel. Enable it in **Screen > Appearance > Clock Bar**, then edit its elements in the **Layout** preview.

### Add and arrange elements

Tap the dashed **+** slot at the end of the clock bar in the **Layout** preview to add an element. It stays available while a card or clock bar element is selected. The slot is an editor control and is not shown on the physical panel; it becomes disabled at the 12-element limit. With no card selected, **Manage clock bar** above the preview also lists all configured elements. Select an existing element to **Edit**, **Duplicate**, or **Delete** it. Right-clicking an element offers the same actions.

In **Manage clock bar**, choose **Left**, **Centre**, or **Right** beside an element. It moves to the end of that group. Use the up and down arrows to change its order within the group. Each move saves immediately. Tap an element’s name to edit its details. You can also drag elements directly in the preview. The highlighted edge shows where the element will land.

The middle group is centred in the space between the outer groups. All pages share one layout. On subpages and while a card control or Settings is open, the page or control title replaces the left group and can temporarily displace middle elements. Closing the control restores the normal arrangement.

Long readings are truncated. When the bar is full, middle elements are omitted first, followed by left elements nearest the middle, then right elements nearest the middle. These elements remain configured and return when space is available. **Manage clock bar** lists them even when they are hidden in the preview. The preview uses example sensor values; check the physical panel with your actual readings.

### Available elements

- **Sensors:** Temperature, Humidity, Battery level, Power, Energy, Illuminance, Pressure and CO₂. Choose **Home Assistant** and a `sensor` entity, or **Local sensor** and a numeric sensor on the panel. Local readings continue working without Home Assistant. The local picker includes internal diagnostics; you can also enter the sensor's ESPHome `object_id` manually.
- **Clock:** follows the device's [time format and timezone](/settings/system#time).
- **Connectivity / settings:** shows network status. Tap it on the panel to open Settings.
- **Night mode:** shows a moon while the [Night Schedule](/settings/sleep#night-schedule) is in its night period. Its space closes up when inactive.
- **Device battery status:** available on battery-capable hardware.

Sensor elements support an optional icon, short label, unit suffix and decimal places. Choose an icon using the same searchable picker as cards; it appears to the left of the label and reading. Choose **None** to remove it. Set the unit to match the sensor's reading; changing the suffix does not convert its value. All styling follows the panel theme. Missing or unavailable readings show `--`.

A bar supports up to 12 elements, including duplicates. Every built-in element can be deleted and added again. If you delete every connectivity/settings element, add one back through the web editor to restore that settings entry point on the panel.

Existing clock bar arrangements are preserved until you edit them. The complete editable layout is saved on the panel and included in configuration backups. Older firmware retains its fixed-layout controls; update the firmware to use the editable bar.

### Panel Settings

Tap a connectivity/settings element to open Settings, including while another control is open. Settings closes that control first; **Back** returns to the underlying page. The cards use the device's normal grid and show **Back**, **IP address**, **Wi-Fi quality** on Wi-Fi builds, **Build**, then the device name.

Once a PIN has been saved in **Pin Protection** or a [Screen Lock card](/card-types/screen-lock), Settings also shows **Screen Lock**. It uses the same PIN and remains available with **Require PIN after wake** off. Clearing the saved PIN removes the button.
