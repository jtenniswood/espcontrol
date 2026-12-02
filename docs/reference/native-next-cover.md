---
title: Next-track covers on the native 10-inch V3 pilot
description: Set up a Home Assistant automation to preload the next track’s artwork on the native 10-inch V3 pilot.
---

# Next-track covers on the native 10-inch V3 pilot

The optional Home Assistant action `esphome.<node>_preload_cover_art` downloads one JPEG for the next track. A Cover Art card or the cover-art screensaver must have requested artwork for that player to establish the target size. The device uses the prepared pixels when that player reports the matching `media_content_id` and the view still needs the same dimensions and crop mode. A miss follows the usual artwork path.

## Supply the prediction

Use a Home Assistant automation or script with four string fields:

| Field | Value |
| --- | --- |
| `player` | Exact media player entity used by the display, including the domain. For a universal player this may differ from the queue provider. |
| `current_track` | The currently playing `media_content_id` on the displayed entity. |
| `next_track` | The value the display's player will publish as `media_content_id` when the predicted item starts. |
| `artwork_url` | Absolute URL for the predicted item's JPEG, reachable by verified HTTPS or local HTTP. It must identify that item's artwork. |

For Music Assistant, call `music_assistant.get_queue` on its speaker entity, inspect the response in the automation trace, and map the next item's identity and artwork to those fields. Confirm the ID against the displayed player's state in Developer Tools. A provider URI, a queue entry ID and a universal player's media content ID can differ. A local image proxy must serve the specific predicted item. An endpoint that always serves the currently playing track cannot supply a prediction.

For example, this automation reads the active Music Assistant queue when its track changes. It gives the panel a few seconds to consume the previous prediction before announcing the next. Replace both player names if your queue provider and displayed player differ. Music Assistant returns the artwork and URI under `next_item.media_item`. Use the final image URL. A public CDN must present a trusted HTTPS certificate.

```yaml
mode: restart
triggers:
  - trigger: state
    entity_id: media_player.living_room_ma
    attribute: media_content_id
actions:
  - delay: "00:00:05"
  - action: music_assistant.get_queue
    target:
      entity_id: media_player.living_room_ma
    response_variable: queue_info
  - variables:
      item: "{{ ((queue_info.get('media_player.living_room_ma', {}).get('next_item') or {}).get('media_item') or {}) }}"
  - action: esphome.my_v3_preload_cover_art
    data:
      player: media_player.living_room_ma
      current_track: "{{ state_attr('media_player.living_room_ma', 'media_content_id') or '' }}"
      next_track: "{{ item.get('uri') or '' }}"
      artwork_url: "{{ item.get('image') or '' }}"
```

For another integration, a template sensor can publish the next track ID as its state and a local JPEG URL as its `artwork_url` attribute. This example also runs when just the artwork attribute changes. Replace the action with the one listed for your V3 in Home Assistant.

```yaml
triggers:
  - trigger: state
    entity_id: sensor.living_room_next_cover
actions:
  - action: esphome.my_v3_preload_cover_art
    data:
      player: media_player.living_room
      current_track: "{{ state_attr('media_player.living_room', 'media_content_id') or '' }}"
      next_track: "{{ states('sensor.living_room_next_cover') if has_value('sensor.living_room_next_cover') else '' }}"
      artwork_url: "{{ state_attr('sensor.living_room_next_cover', 'artwork_url') or '' }}"
```

Send empty next-track and URL fields when the queue clears. Clear the current track too when playback stops. New predictions replace old ones. A ready prediction has a brief grace period so a track-change automation can announce the following item while the panel processes the current one. Predictions expire after 15 minutes. Memory checks account for the JPEG source surface as well as the displayed size. A foreground image request can interrupt speculative work. Redirects, certificate failures and unsupported JPEGs use the ordinary display path when the real request arrives.

## Test on a panel

1. Build `builds/guition-esp32-p4-jc8012p4a1-v3-native-pilot.yaml`. Open a Cover Art card and play a track so the panel knows the card size.
2. Predict an upcoming track. Play it and look for `Publishing prepared next cover` in the device log. Repeat with the cover-art screensaver active.
3. Predict B, skip to C, then clear the queue. Check that B never appears over C. Try an unreachable URL, a large image, and switching views between prediction and playback.
4. Compare the time between the player state change and the first visible correct cover with the automation enabled and disabled. Record free PSRAM, largest free block and touch responsiveness during the download.
