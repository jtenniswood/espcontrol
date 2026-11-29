---
title: "Home Assistant Sensor Cards"
description:
  How to display live readings, durations, text, or icon states from Home Assistant on EspControl.
---

# Sensor

A Sensor card is read-only. It displays a Home Assistant `sensor`, `binary_sensor`, or `text_sensor`; it can also use a [Local Sensor](/card-types/local-sensors) from the panel itself.

![Sensor card showing 0 kph wind speed](/images/card-sensor.png)

## Set Up a Sensor Card

1. Select a card and change its type to **Sensor**.
2. Leave **Source** as **Home Assistant**, choose the display type, and enter the sensor entity.
3. Set a label, unit, and icon as needed.

| Type | What it shows |
|---|---|
| **Numeric** | A live number, optional unit, and label. **Large Sensor Numbers** is available on Large cards. |
| **Time** | A compact duration such as `36m` or `1h 30m`. Leave **Incoming Value Unit** on Auto unless the entity does not report a usable unit. |
| **Text** | The live state beside a chosen icon. Advanced settings can replace up to two raw states with friendlier text. |
| **Icon** | A normal and optional active icon for a status-style sensor. |

Choose **Lit When Active** when an active status should use the on colour. It is not available for Time cards. Numeric cards treat values above zero as active; Text and Icon cards follow recognised Home Assistant active states.

## Colour a Numeric Reading by Range

For a **Numeric** card with a Home Assistant sensor, open the **Threshold colours** panel and enable the setting. Enter a lower and upper threshold in the sensor's reported units. Use the colour picker to choose a colour for each range. Both thresholds belong to the middle range. For example, use 35 and 65 for a humidity sensor that reports a percentage, with red below 35%, green from 35% to 65%, and red above 65%.

The panel uses the live reading before display rounding and gives threshold colours precedence over **Lit When Active**. An unavailable or invalid reading uses the card's normal background.

## Useful Details

- A Time card needs a value in days, hours, minutes, seconds, milliseconds, or microseconds. You can select the unit manually when Auto cannot identify it.
- Icon cards show a dimmed dash while waiting for a reading or when the entity is unknown or unavailable. Their chosen icons return when valid data arrives. Door/Window and Presence cards use the same treatment, so missing data never looks like a confirmed closed or clear state.
- Numeric and Time cards show a placeholder for unknown, unavailable, or invalid values.
- Text values wrap on the panel. Make the card taller to show more lines.
- Changes made in Home Assistant update the panel automatically.
- To show a device-local sensor, change **Source** to **Local Sensor** and follow the [Local Sensor](/card-types/local-sensors) setup.

| Example entity | Suggested type |
|---|---|
| `sensor.living_room_temperature` | Numeric |
| `sensor.ups_battery_runtime` | Time |
| `binary_sensor.laundry_running` | Icon |
| `text_sensor.washing_machine_status` | Text |
