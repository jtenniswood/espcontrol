---
title: "Waste Collection Cards"
description:
  How to show the next waste collection date on your EspControl panel using a Home Assistant calendar.
---

# Waste Collection

A Waste Collection card shows when bins are next collected: **Today**, **Tomorrow**, or a date such as **Mon, 28.12.** in the panel's language. On the day before and the day of collection the card is highlighted. Tap it to see which bins are due.

## Home Assistant Template Sensor

The card reads one `sensor` entity. Its state is the next collection date, with these attributes:

| Attribute | Meaning |
| --- | --- |
| `days_until` | Days from today (`0` = today, `1` = tomorrow) |
| `bins` | Comma-separated bin names for that date |
| `color` | `#RRGGBB` highlight colour, or empty to use the card's accent colour |

The example below builds it from a calendar with one all-day event per bin. Add it to `configuration.yaml`, replace `calendar.mullabfuhr` (in three places) with your calendar, and adjust the names in the `color` attribute to match your event titles exactly.

```yaml
template:
  - triggers:
      - trigger: homeassistant
        event: start
      - trigger: event
        event_type: event_template_reloaded
      - trigger: time
        at: "00:00:05"
      - trigger: time_pattern
        hours: "/1"
      - trigger: state
        entity_id: calendar.mullabfuhr
    actions:
      - action: calendar.get_events
        target:
          entity_id: calendar.mullabfuhr
        data:
          start_date_time: "{{ today_at() }}"
          duration:
            days: 60
        response_variable: agenda
      - variables:
          events: >
            {{ agenda['calendar.mullabfuhr'].events
               | selectattr('start', 'ge', now().date() | string)
               | sort(attribute='start') | list }}
          next_date: "{{ events[0].start[:10] if events else '' }}"
          bins: >
            {{ events | selectattr('start', 'search', next_date)
               | map(attribute='summary') | map('trim') | unique | list
               if next_date else [] }}
    sensor:
      - name: "Müllabfuhr"
        unique_id: waste_collection_next
        default_entity_id: sensor.mullabfuhr
        icon: mdi:trash-can
        device_class: date
        state: "{{ next_date if next_date else none }}"
        attributes:
          days_until: >
            {{ (as_datetime(next_date).date() - now().date()).days
               if next_date else -1 }}
          bins: "{{ bins | join(', ') }}"
          color: >
            {% set colors = {
              'Restmülltonne': '#000000',
              'Biotonne': '#2E7D32',
              'Papiertonne': '#795548',
              'Gelbe Tonne': '#FDD835'
            } %}
            {{ colors.get(bins[0], '') if bins | count == 1 else '' }}
```

Check the configuration under **Developer Tools → YAML**, then restart Home Assistant (or reload **Template Entities** if you already use `template:`).

## Setting Up the Card

1. Select a card and change its type to **Waste Collection**.
2. Set **Waste Sensor** to your template sensor, for example `sensor.mullabfuhr`.
3. Optionally choose another **Icon**.
4. Apply the configuration.

The card shows `--` while the sensor has no upcoming date or is unavailable. A very dark highlight colour gets a light border so it stays visible on the black screen.
