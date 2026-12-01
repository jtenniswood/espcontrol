---
title: "Home Assistant Climate Cards"
description:
  How to use climate cards on your EspControl panel to control Home Assistant climate entities.
---

# Climate

A Climate card controls a Home Assistant `climate` entity, such as a thermostat, heat pump, air conditioner, or radiator thermostat.

![Climate card showing target temperature and current idle status](/images/card-climate.png)

## Setting Up a Climate Card

1. Select a card and change its type to **Climate**.
2. Enter the **Climate Entity**, for example `climate.living_room`.
3. Choose **Supporting Information** for the line below the card name.
   - **Auto (Target temperature)** appears when the top reading is actual temperature. **Auto (Status)** appears when the top shows the target or an icon. The dropdown offers the temperature that differs from the top reading.
   - **Status** shows the current HVAC status.
   - **Actual** or **Target** shows that temperature. If the main reading already shows the same temperature, the supporting line shows the status.
   - **Off** hides the line so a long card name can wrap. The selected icon or main temperature stays visible.
4. Set a **Label** if you want custom text. The default label is **Climate**.
5. Choose **Icon & Temperatures**:
   - **Icon** shows the selected icon instead of a large temperature. Choose separate **Off Icon** and **On Icon** values if you want the icon to change when the climate entity is on.
   - **Actual** shows the current measured temperature as the large number.
   - **Target** shows the target temperature as the large number.
6. Choose **Temperature Display**:
   - **10** shows whole numbers.
   - **10.2** shows one decimal place.
7. In **Advanced**, choose **Temperature Step** for this card.
   - **1 degree** is the default and changes the target by whole degrees.
   - **0.5 degree** changes the target by half degrees.
   - **0.1 degree** shows the target to one decimal place and changes it by tenths. For example, one tap of **+** changes 20.0°C to 20.1°C on a compatible thermostat. If Home Assistant reports a larger `target_temp_step`, this option uses that step.
8. **Advanced** also lets you override the minimum or maximum temperature shown on the panel. Negative values are supported, for example `-25` to `5` for a freezer thermostat.

## How It Works on the Panel

The card can show either an icon or a large temperature. It lights up when Home Assistant reports that the climate entity is actively heating, cooling, drying, or running the fan. Idle and off states do not show as active. Off always takes priority over previously reported activity, while Auto can be either active or idle. An idle climate entity in an enabled mode keeps its On icon but does not light up the card.

Tapping the card opens a climate control popup. From there, you can:

- Change the target temperature.
- Adjust separate low and high targets when Home Assistant reports a target temperature range.
- Change HVAC mode, such as Off, Heat, Cool, Heat/Cool, Auto, Dry, or Fan.
- Change fan, vertical swing, horizontal swing, or preset modes when the entity exposes those options.

The card follows Home Assistant attributes such as current temperature, target temperature, min/max temperature, target step, HVAC mode, fan mode, vertical and horizontal swing modes, and preset mode.

### Low and High Targets

For climate entities with separate heating and cooling targets, the popup shows both temperatures together. The orange section and handle represent the low heating target; the blue section and handle represent the high cooling target. The neutral gap between them is the temperature range where neither target is active.

Tap either temperature, drag its handle, or tap near a handle on the arc to select it. The plus and minus buttons change the selected target, and the two targets always remain at least one configured temperature step apart.

- **Cool** and **Dry** select the high target when the popup opens or the mode changes.
- **Heat** selects the low target.
- **Auto**, **Heat/Cool**, and **Off** keep the target you selected previously.

Both targets remain visible in every mode, including Off. If Home Assistant reports range support before both target values are available, the missing value appears as `--` and adjustments remain disabled until the complete range arrives. Ordinary single-target thermostats keep the standard one-handle popup.

::: info Physical device testing
Automated checks verify the climate logic, documentation, and firmware builds, but they cannot confirm how a specific heating or cooling unit responds. Test target changes on the physical device before relying on the new controls.
:::

::: info Requires Home Assistant actions
Climate cards send Home Assistant climate actions from the panel. If controls do not respond, check [Enable Actions](/getting-started/home-assistant-actions).
:::
