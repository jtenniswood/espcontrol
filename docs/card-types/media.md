---
title: "Control Home Assistant Media Players from Your Touchscreen"
description:
  How to use media cards on your EspControl panel to control Home Assistant media players.
---

# Control Home Assistant Media Players

A Media card controls a Home Assistant `media_player`. Choose a small one-job card, or use **All Controls** for the main playback screen.

Add your Sonos, Spotify, Apple TV, Plex, Music Assistant, or other player integration in Home Assistant first. EspControl uses the entities and capabilities that integration exposes; it does not connect a speaker or streaming account for you.

![Wide media card showing now-playing title and artist](/images/card-media.png)

## Set Up a Media Card

1. Select a card and change its type to **Media**. New Media cards start as **Cover Art**.
2. Choose a **Type** and enter the player entity, such as `media_player.living_room`.
3. For **Cover Art** and **All Controls**, enter a **Name** below Entity. This appears in the clock bar while the media popup is open. All Controls also uses it on the card when Label is selected. Other types offer a label or icon where supported.

| Type | Best for |
|---|---|
| **All Controls** | Playback, volume, progress, and any supported power or speaker controls in one popup. |
| **Cover Art** | Showing current artwork; tapping it opens All Controls. |
| **Track, Album or Playlist** | Playing a saved playlist, source, URL, or other media content. |
| **Speaker Group** | Opening the speaker-group screen directly. |
| **Play/Pause**, **Previous**, **Next** | A simple playback shortcut. |
| **Volume** | Opening a volume control. **Maximum Volume** can cap the level. |
| **Track Position** | Seeing and, where supported, seeking through the current item. |
| **Now Playing** | Showing title and artist, with optional progress or play/pause. |

## What to Expect

- Playback buttons send the matching Home Assistant media action.
- Titles and artists display fullwidth Latin characters as ordinary letters (for example, `ＯＳＡＫＡ` becomes `OSAKA`) and omit emoji. This also applies to the Cover Art screensaver. Supported accented, Greek, and Cyrillic text is preserved; other scripts still depend on the panel's font coverage. The original Home Assistant metadata is unchanged.
- Shuffle and Repeat appear in **All Controls** only when the player advertises support for them. A supported control stays disabled until Home Assistant reports its current state, then continues to follow changes made elsewhere.
- Repeat cycles through **Off**, **All**, and **One**. Its icon changes to Repeat Once in **One** mode, while active Shuffle and Repeat modes use the accent colour.
- Volume and track position follow changes made elsewhere in Home Assistant. Some players show progress but do not support seeking; some only support volume up and down rather than an exact level.
- All Controls hides tabs that the selected player does not support. Its speaker tab appears only when compatible speakers are available.
- For **Track, Album or Playlist**, choose the speaker, then provide the content ID or URI. You can also set the player source or input when the integration uses one.

To change how much the volume +/− buttons adjust per tap, use **System > Preferences > Media > Volume Increment**. [Media preferences](/settings/system#media)

## Modal Settings

For **All Controls** and **Cover Art**, open **Modal Settings** to reorder the popup tabs by dragging or using the up/down arrows, and switch off tabs you do not want. The popup opens the first available tab in your order. Unsupported tabs stay hidden; if none of your selected tabs is available, Controls remains available as a fallback.

### Separate Power Device

Inside **Modal Settings**, open **Optional Power** and enter a **Power Entity** to control another device from the Power tab. For example, use `media_player.living_room_sonos` as the main entity for playback and volume, and `media_player.living_room_tv` as the Power Entity for the TV. You can also select a `switch`, `input_boolean`, `light`, or `fan` entity.

The Power tab follows that device's on/off state and stays disabled while its state is unknown or unavailable. Power stays off and unavailable until a Power Entity is entered. Adding an entity enables the tab automatically; you can still switch it off in the tab list. Clear Power Entity to disable the Power tab again. To control the main player's power, enter its entity here. Both **All Controls** and **Cover Art** use these settings.

If the main player becomes unavailable, you can still open the popup to use the enabled Power tab while the separate power device has a known, available state. The other tabs return when the player becomes available again.

## Cover Art

Cover Art is available in square **1×1**, **2×2**, and **3×3** card sizes. It uses one of the panel's shared image slots. ESP32-P4 screens have six slots shared between Camera and Cover Art cards across all pages. If the card shows **Too many**, remove one of those image cards.

### Preload the next cover with Music Assistant

The Cover Art card and screensaver can each prepare the next still image while you listen. The panel keeps one extra cover, sized for the visible view. It checks available PSRAM and internal memory before downloading. If memory is low, the queue changes, or a track starts before its cover is ready, the panel uses its usual artwork refresh.

In Home Assistant, create an automation and paste the YAML below into its YAML editor. Replace `media_player.office_music_assistant` with the Music Assistant speaker, `media_player.office` with the player displayed on the panel, and the ESPHome action name with your panel's **Preload cover art** action from **Developer tools → Actions**. Both player IDs can refer to the same speaker. A universal player must expose the same `media_content_id` as the queue item's `media_item.uri`.

```yaml
alias: Preload the next office cover
mode: restart
triggers:
  - trigger: state
    entity_id: media_player.office
    attribute: media_content_id
  - trigger: time_pattern
    seconds: "/30"
conditions:
  - condition: state
    entity_id: media_player.office
    state: playing
actions:
  - action: music_assistant.get_queue
    target:
      entity_id: media_player.office_music_assistant
    response_variable: queue
  - variables:
      details: "{{ queue.get('media_player.office_music_assistant', {}) }}"
      playing: "{{ (details.get('current_item') or {}).get('media_item') or {} }}"
      upcoming: "{{ (details.get('next_item') or {}).get('media_item') or {} }}"
  - action: esphome.office_panel_preload_cover_art
    data:
      player: media_player.office
      current_track: "{{ playing.get('uri') or '' }}"
      next_track: "{{ upcoming.get('uri') or '' }}"
      artwork_url: "{{ upcoming.get('image') or '' }}"
```

The periodic check picks up queue edits during a track. You can also call the same panel action from another integration. Supply the current and next `media_content_id` values and an HTTP or HTTPS image URL for that specific next track that the panel can reach. An empty next track clears the prediction for the current track. A successful switch logs `Applied preloaded cover`.

## Speaker Groups

Use **Speaker Group** to open the speaker controls directly, or access them from **All Controls**. Follow the [Speaker Groups setup guide](/features/speaker-groups) for the Home Assistant discovery sensor templates, Music Assistant options, card setup, group volume, and troubleshooting.

::: info Requires Home Assistant actions
Media cards send Home Assistant actions. If a control does not respond, check [Enable Actions](/getting-started/home-assistant-actions).
:::
