---
title: "Allow EspControl to Control Home Assistant Devices"
titleTemplate: :title
description:
  How to allow your EspControl touchscreen to perform Home Assistant actions so it can control lights, switches, and other devices.
---

# Allow EspControl to Control Home Assistant Devices

EspControl needs permission to call Home Assistant actions (like toggling lights, running scripts, changing media volume, or adjusting climate targets) on your behalf. Without this, the touchscreen can display read-only information but **cards won't be able to control your devices or request forecast data**.

Your display will prompt you to do this during first-time setup. Follow the steps below.

## Enable Actions

1. **Open Home Assistant** and go to **Settings > Devices & Services** and add the discovered device (if the device wasn't discovered, find its IP address and add it as an ESPHome device).

![Home Assistant discovering the EspControl device](/images/ha-actions-step-1.png)

2. **Find the ESPHome integration** and click on the top half (ESPHome > ), if you click on the number of devices, you'll end up on a different view.

![ESPHome integration showing connected devices](/images/ha-actions-step-2.png)

3. **Find your EspControl device** in the list. Click the **Configure** button (gear icon) next to it.

![EspControl device entry with configure button](/images/ha-actions-step-3.png)

4. **Check "Allow the device to perform Home Assistant actions"** and click **Submit**.

![Options dialog with the actions checkbox enabled](/images/ha-actions-step-4.png)

5. **Go back to your display** and tap **Done** on the setup screen. Your cards will now be able to control Home Assistant devices.

::: tip One-time setup
You only need to do this once per device. The setting persists across firmware updates and device restarts.
:::

## What If I Skip This?

You won't be able to control any devices, it will be in a read-only state, and entities such as lights, switches, fans, scenes, scripts, helpers, covers, locks, media players, and climate devices won't do anything when tapped. Weather cards set to **Today's Forecast**, **Tomorrow's Forecast**, or **Daily Forecast** also won't be able to fetch the daily forecast.

## Send a notification to the panel

Set the defaults in **Screen > Display > Notifications** on the panel’s device setup page, or on the panel’s ESPHome device page in Home Assistant. On the Home Assistant device page, set **Notification timeout** to `0` to keep notifications visible until someone dismisses them, or enter a duration in seconds, such as `5`. The setting applies to new notifications sent with any action that does not take a timeout.

Set **Notification image fit** on the same device page. **Fit** (the default) shows the whole image. **Fill** crops the image to cover the panel. The choice is saved across reboots and applies to new image notifications sent with the entity actions or `send_image_url_notification`.

In **Developer Tools > Actions**, choose the ESPHome action for your panel. To show an image from Home Assistant, choose `send_image_entity_notification` and enter an `image.*` or `camera.*` entity ID, such as `image.front_door`. Choose `send_image_entity_notification_with_title` for an image and title, or `send_image_entity_notification_with_caption` to add a message.

JPEGs from an image or camera entity appear as a smaller preview first. When the panel has enough memory and room for more detail, it uses the same download to replace the preview with a sharper image. The notification timeout starts when the preview appears.

For a direct image URL, choose `send_image_url_notification` and fill in **image_url**, **title**, and **message**. The panel prepares URL images and entity previews within 640 × 360 pixels in landscape or 360 × 640 in portrait, then scales them to the panel. For a shorter download, use a URL that serves a smaller JPEG.

The two `send_expiring_…` actions let you override the panel setting for one notification. Enter `0` for manual dismissal or a positive number of seconds. For example, this shows a snapshot for five seconds after it loads.

```yaml
action: esphome.hall_panel_send_expiring_image_notification
data:
  image_url: "/local/front-door.jpg"
  image_sizing: "fit"
  title: "Front door"
  message: "Someone rang the bell."
  message_id: "doorbell"
  timeout: 5
```

| Action suffix | Fields to send |
| --- | --- |
| `send_notification` | `title`, `message`, `message_id` |
| `send_expiring_notification` | Same text fields plus `timeout` in seconds |
| `send_image_entity_notification` | `entity_id` |
| `send_image_entity_notification_with_title` | `entity_id`, `title` |
| `send_image_entity_notification_with_caption` | `entity_id`, `title`, `message` |
| `send_image_url_notification` | `image_url`, `title`, `message` |
| `send_image_notification` | Same text fields plus `image_url` and `image_sizing` |
| `send_expiring_image_notification` | Same image fields plus `timeout` in seconds |

Supply every field listed for the action. Use `""` for an unused title, message, or ID. For actions that take `image_sizing`, pass `fit` to show the whole picture or `fill` to fill the frame for that notification. `cover` and `""` also fill the frame. Use a panel-accessible HTTP(S) URL or a path on the configured Home Assistant artwork server. For a protected camera snapshot, pass the camera's current `entity_picture` attribute including its token. The title and message appear at the bottom left and can scroll if they run long. While an image loads, a photo icon appears in the center. You can dismiss it during loading. The timeout starts once the image is shown or the panel falls back to text.

Tap the popup or the back button in the top-left corner to send `esphome.notification_acknowledged`. Expiry sends `esphome.notification_expired`. Both Home Assistant events carry `device_name` and `message_id` and require the permission enabled above. A popup arriving during an active alarm waits for the alarm controls to close before its timeout starts. Sending a new notification replaces the previous one silently, including any pending image download.

## Device Not Showing Up?

If you don't see your EspControl device in the ESPHome integration, it may not have been added to Home Assistant yet. Head back to the [Install](/getting-started/install#add-to-home-assistant) guide to add it first.
