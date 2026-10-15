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

Clock-bar text, titles and status icons have a dark offset shadow so they stay readable over a wallpaper on the panel and in the browser preview.

The top bar has fixed positions: temperature on the left, time in the middle, and connectivity on the right.

### Clock Bar Settings

Open **Screen > Appearance > Clock Bar**:

- **Show Clock Bar** turns the whole bar on or off.
- **Show Night Mode Icon** adds a moon while [Night Schedule](/settings/sleep#night-schedule) is active. Off by default.

To change individual items, open **Layout** and select them in the preview:

- **Temperature > Edit** selects the Home Assistant sensor, **Unit Precision** (10, 10.2, or 10.21), and degree-symbol display. Precision defaults to whole numbers (10).
- **Clock** or **Connectivity > Hide / Show** changes visibility.

Hidden items stay greyed in the preview so you can show them again. Only one temperature reading is displayed, rounded to the selected precision. Set [time and timezone](/settings/system#time) and [temperature units](/settings/system#temperature) under **System > Preferences**.

### Open Device Information

Tap the connectivity icon on the physical panel to open **Settings**. It shows the IP address, Wi-Fi quality on Wi-Fi builds, firmware build, and device name. Tap **Back** to return to your previous page.

If a PIN is saved, Settings also offers **Screen Lock**, even with automatic wake protection off. Tap it to lock the current view, then touch the screen and enter the PIN to unlock. See [PIN protection](/settings/sleep#pin-protection-after-wake).

When a subpage or card popup is open, its title temporarily replaces the temperature reading.
