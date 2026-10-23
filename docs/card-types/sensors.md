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

## Conditional Colours

Open **Colours** on a Home Assistant Sensor card and select **Conditional**. Numeric cards offer a **Thresholds** mode. Enter a lower and upper threshold in the sensor's reported units and pick a colour for each range. Both boundaries belong to the middle range. For example, set 35 and 65 on a humidity sensor, with red outside that range and green within it. Select **Static** and save to use the card’s regular colours.

Choose **Advanced rules** to build up to eight ordered conditions on Numeric, Text, Time, or Icon cards. Leave **Colour entity** empty to use the displayed sensor, or choose a different Home Assistant entity to control the colour. The first matching rule sets the background. **Default colour** lets you use the card’s regular background, the current theme’s sensor background, or a separate custom colour when no rule matches.

Open **Test your conditions** in either mode to preview the card and see which range or rule matches your sample. The sample stays in the editor and leaves saved settings and Home Assistant states untouched.

| Example | Rules |
|---|---|
| Signed power | Below 0 → green. Above 0 → red. Zero uses the normal colour. |
| Battery charge and discharge | Show the battery percentage and choose the power-flow sensor as the **Colour entity**. Set below `-1000` to red, `-1000` through `-1` to yellow, and above 0 to green. With separate charge and discharge sensors, use a Home Assistant template sensor that reports positive flow when charging, negative flow when discharging, and zero when idle. |
| Dryer status | Set **State equals** to `running` and choose a highlight colour. Add a rule for each other state that counts as running. The rule reads the Home Assistant state even when the card displays a translated label. |
| Colour from Home Assistant | Choose a **Colour entity** and add **Use reported colour**. A template sensor can return a six-digit RGB colour such as `#FF0000`. |

Numeric rules use the live reading before display rounding or duration formatting. Use **Exactly** for a numerical match, **State equals** for an exact raw state, or **State equals (ignore case)** to ignore differences in capitalization and surrounding whitespace. Conditional colours take precedence over **Lit When Active**. Add an **Unavailable** rule if missing data needs its own colour. The new display modes, default colours, and matching options require updated panel firmware.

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

## Power Dashboard

Choose **Power** to show instantaneous Home consumption in **watts (W)**. Tap the card
on the panel to open **Power Flow**. The label defaults to **Power Dashboard**;
the secondary line summarizes Battery and Grid activity. Power is a navigation
card: tapping opens the view without toggling an entity or calling a service.

Power needs **at least two grid columns** on the main grid and subpages. The
editor only expands into free space; move neighboring cards yourself if needed.
Previously saved narrow cards retain label-only navigation until resized, without
moving or deleting any card. Unsupported narrow saves/restores are rejected
before writes. Existing precision settings now mean decimal places in watts;
input sensors may still report W or kW. Grid/Battery values in Power Flow retain their signs: negative means exporting
or charging. The muted status caption also names the direction. Battery SOC
and activity share one row beneath its signed watt value.

On supported landscape 7-inch panels, the diagram occupies the right three
columns and three rows; 10-inch panels use the right three columns and four rows.
A subpage-style Back card and four native Sensor-style readings fill the left
two columns. Each reading shows watts above its label, with Grid/Battery activity
below. Smaller or portrait layouts retain the compact view and Back arrow. Both
areas share the same readings. The landscape page uses six separate native cards,
including the diagram, aligned with Home's grid against the normal page background.
On every display, the diagram uses the native non-interactive information-card
surface and follows theme changes while open. Node positions and arrow attachment
points stay fixed as readings, activity and SOC availability change.

Configure four Home Assistant `sensor.*` entities reporting W or kW:

| Reading | Default sign convention |
|---|---|
| Home power | Positive consumption |
| Solar power | Positive production |
| Grid power | Positive importing; negative exporting |
| Battery power | Positive discharging; negative charging |

**Battery SOC** is optional and must report a percentage. Enable the Grid or
Battery sign inversion only if your sensors use the opposite convention.
Unknown or invalid readings are not treated as zero. Flow arrows are inferred
allocations, not measured physical routes; incomplete or inconsistent readings
hide the arrows while retaining valid readings. Valid sensor updates arriving
within a fixed 200 ms window are displayed together to reduce brief mismatches
between separately updated sensors. Unavailable inputs clear arrows immediately;
persistent imbalance still hides them after the window.

The web card preview uses placeholders, not live measurements. It follows the
selected Dark/Light theme, or Active Theme in Auto mode.

Main-grid settings must fit **255 UTF-8 bytes**. The editor shows the byte count
and rejects oversized saves without truncating them. Shorter entity IDs/labels
or omitting optional SOC can help; a subpage uses shared chunked storage and
can hold larger individual cards within its overall capacity. A configuration
that fits a subpage may still be too large to move back to the main grid.
