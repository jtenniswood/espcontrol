---
title: "Appearance Settings"
description: Configure EspControl active colour, card style, theme, idle timeout, and clock bar in one guide.
---

# Appearance

Open **Screen > Appearance** on your [device setup page](/features/setup). Use the sections below to change your cards, choose a theme, customize the wallpaper, return home after inactivity, or configure the top bar.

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

Automatic keeps the last appearance while time or solar data is unavailable, and starts in Dark after a fresh boot until that data is known. The clock screensaver keeps its saved text colour with the selected wallpaper, colour, or a black background.

## Wallpaper {#background}

Choose **Wallpaper** or **Colour** under the **Wallpaper** panel. Wallpaper is the default. Colour uses the same preset swatches and custom colour picker as the other appearance controls. Switching to Colour keeps your uploaded wallpaper, so you can switch back without uploading it again. Your mode and colour are saved on the display and survive restarts.

Use **Upload Image** in the **Wallpaper** tab to upload a JPEG, PNG or WebP background for the physical panel and browser preview. The preview matches your display’s screen ratio and card grid, including rotation. It shows standard and active card fills over the selected background and updates as you adjust transparency. Use **Upload Image** again to replace it, or the trash icon to remove it.

Updated P4 firmware preserves image resolution while starting JPEG compression at 75% quality for smaller files. It supports compressed wallpapers up to 1280 pixels on the longest side and 1,024,000 pixels in total (including 1280 × 800). The panel keeps full-colour image data before drawing to the display. S3 displays use a 480-pixel limit and smoother 16-bit colour conversion to suit their memory. Images are centred to fill the screen; very detailed images may be compressed further or resized to fit storage. Older wallpaper firmware continues to use 480-pixel uploads. Re-upload the original image after updating firmware to benefit from the higher quality. Choose an image with a similar aspect ratio to your display for less cropping.

Use **Standard Card Transparency** and **Active Card Transparency** to choose independently how much of the selected background shows through inactive and active card fills: **0%** gives solid fills and **100%** makes the fills completely clear. Labels and icons keep their normal colours and remain visible. Both controls appear when Colour is selected or a wallpaper is loaded. New setups default to **20%** standard transparency and **2%** active transparency. Existing saved values are retained. Pressed cards use the active setting. Updating from a single transparency setting carries that value over to both controls. Camera images, cover art and QR codes keep their own content. Home and subpage cards use the same saved transparency settings, including after restarting or rebuilding the layout. The selected background appears on home screens, subpages, setup pages and screensavers. Startup and loading screens keep a solid theme background, including firmware-update status screens. The Clock screensaver has its own **Show Wallpaper** toggle; switching it off keeps that screen black. Modal panels keep completely solid theme backgrounds, independent of card transparency; camera and cover-art images appear over the selected background.

Uploads and removal apply immediately. The image and both transparency settings are stored on the display and survive restarts. Both transparency values are remembered when replacing or removing the wallpaper; they apply to both background modes. In Wallpaper mode without an image, both controls are hidden and show **0%**; cards have solid backgrounds. Uploading a wallpaper restores the remembered settings. Background choices, wallpapers and their transparency settings are separate from configuration backups and are cleared by resetting customisation or factory settings. Older firmware with one adjustable transparency value keeps its single **Card transparency** control. Older firmware or partition layouts without image storage show the wallpaper control as unavailable.

**Wallpaper Dimming** appears in the Wallpaper tab after an image is uploaded. It defaults to 0%; 100% makes the wallpaper black. It darkens only the background image on regular screens, leaving cards, text and Colour backgrounds unchanged. The panel and browser preview update immediately. The value survives restarts, is excluded from configuration backups and is cleared by resetting customisation or factory settings. The Clock screensaver keeps its separate Wallpaper Dimming setting. Older firmware hides this control until updated.

Wallpaper reserves one **512 KB slot** in the existing 2 MB image-storage partition. Updating from the earlier two-slot version moves the current wallpaper into this slot and releases the former backup slot. Replacing an image overwrites it: if power is lost or a flash write fails during replacement, the saved wallpaper may be lost and need uploading again. Colour mode stores only a small setting and does not use another image slot; it also works on updated firmware without the image-storage partition. Configuration and panel identity remain in their separate reserved areas.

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

Clock-bar text, titles and status icons have a dark offset shadow so they stay readable over a wallpaper on the panel and in the browser preview.

### Add and arrange elements

Hover over blank clock-bar space in the **Layout** preview to highlight its **Left**, **Centre**, or **Right** group. Click **+** and pick an element type to add it to that group. You can also right-click blank space and choose **Add element**, or focus the clock bar and press **Shift+F10**. Select one element to **Edit** it. Set **Prominence** to **Subtle** to make it 40% transparent. The **…** menu also opens when you right-click an element.

Drag a selection box from blank clock-bar space to select multiple elements. Ctrl-click or Command-click toggles individual elements, and Shift-click selects a range. Drag one or more selected elements to move them between **Left**, **Centre**, and **Right** or reorder them within a group. A vertical line marks the insertion point. Use the **…** or right-click menu to set **Prominence**, duplicate, or delete the selection. Changes save immediately.

Use **Copy Code** in an element’s menu, or **Copy … Elements as Code** for a selection. Right-click blank clock-bar space and choose **Paste Config** to add those elements with their original groups and settings.

The middle group stays centred on the panel, even when the two sides have different widths. If a side or a page title reaches the centre group, middle elements hide until there is room again. All pages share one layout. On subpages and while a card control or Settings is open, the title replaces the left group. Closing the control restores the normal arrangement.

The editor shows each reading at its full width when it fits. When the bar is full, middle elements are omitted first, followed by left elements nearest the middle, then right elements nearest the middle. These elements remain configured and return when space is available. The physical panel may shorten long readings, so check it with your actual sensor values.

### Available elements

- **Sensors:** Temperature, Humidity, Battery level, Power, Energy, Illuminance, Pressure and CO₂. Choose a numeric Home Assistant `sensor` entity. New elements start on the left.
- **Current Weather:** shows a condition icon from a Home Assistant `weather` entity.
- **Clock:** follows the device's [time format and timezone](/settings/system#time).
- **Settings:** shows network status. Tap it on the panel to open Settings.
- **Night mode:** shows a moon while the [Night Schedule](/settings/sleep#night-schedule) is in its night period. Its space closes up when inactive.
- **Device battery status:** available on battery-capable hardware.

Under **Unit Precision**, choose **10** for whole numbers or **10.2** for one decimal place. Use the sensor’s own unit because the suffix does not convert its value. All styling follows the panel theme. Missing or unavailable readings show `--`.

A bar supports up to 12 elements, including duplicates. Every built-in element can be deleted and added again. If you delete every **Settings** element, add one back through the web editor to restore that settings entry point on the panel.

Existing clock bar arrangements are preserved until you edit them. The complete editable layout is saved on the panel and included in configuration backups. Older firmware retains its fixed-layout controls; update the firmware to use the editable bar.

### Panel Settings

Tap a **Settings** element to open Settings, including while another control is open. Settings closes that control first; **Back** returns to the underlying page. The cards use the device's normal grid and show **Back**, **IP address**, **Wi-Fi quality** on Wi-Fi builds, **Build**, then the device name.

Once a PIN has been saved in **Pin Protection** or a [Screen Lock card](/card-types/screen-lock), Settings also shows **Screen Lock**. It uses the same PIN and remains available with **Require PIN after wake** off. Clearing the saved PIN removes the button.
