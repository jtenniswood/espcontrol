---
title: "Home Assistant Lawn Mower Cards"
description:
  How to show or control a Home Assistant lawn mower entity from your EspControl panel.
---

# Lawn Mower

Lawn Mower cards are built for robotic lawn mower controls that make sense as simple touchscreen buttons.

Use a Lawn Mower card when you want to show the mower state, start mowing, send it back to the dock, or pause and resume mowing.

## Setting Up a Lawn Mower Card

1. Select a card and change its type to **Lawn Mower**.
2. Choose a **Type**.
3. Enter the **Lawn Mower Entity**, such as `lawn_mower.backyard`.
4. Set a **Label** if you want custom text on the card.
5. Choose an **Icon**.

To show charge, select **Supporting Information → Battery** and enter the Home Assistant **Battery sensor**. The panel can also use a legacy `battery_level` reading when the robot provides one. Select **Off** to hide the line.

## Lawn Mower Types

| Type | What it does |
|---|---|
| **Status** | Shows the mower state below the card name. With the label left blank, it uses the Home Assistant friendly name when available. |
| **Start Mowing** | Sends `lawn_mower.start_mowing`. |
| **Dock** | Sends `lawn_mower.dock`. |
| **Pause / Resume** | Sends `lawn_mower.pause` while the mower is mowing, and `lawn_mower.start_mowing` otherwise. |

When the mower entity is unavailable or unknown, status cards show that state and control cards keep their normal appearance. Any command still depends on Home Assistant accepting the action.

::: info Requires Home Assistant actions
Lawn Mower control cards send Home Assistant actions from the panel. If tapping a card does nothing, check [Enable Actions](/getting-started/home-assistant-actions).
:::
