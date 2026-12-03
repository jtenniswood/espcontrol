---
title: "Show Calendar Events"
description: Use Agenda, Now, and Next cards to show events from a Home Assistant calendar on your EspControl panel.
---

# Calendar

Use **Calendar** to display plans from a Home Assistant calendar, such as a shared family calendar.

| Type | What it shows |
|---|---|
| **Calendar** | Opens the full-screen calendar |
| **Agenda** | Events for today and tomorrow, grouped by day |
| **Now** | The event in progress, or **Free** between events |
| **Next** | The next event, looking up to 30 days ahead |

## Set Up a Calendar Card

1. Open the panel’s web editor and go to **Layout**.
2. Select an empty space and choose **Calendar** in the card picker.
3. Choose **Calendar**, **Agenda**, **Now**, or **Next** under **Type**, then select a calendar entity such as `calendar.family`.
4. Resize **Agenda** to **Wide**, **Tall**, or larger. **Now** and **Next** fit in one slot.
5. Select **Save**. The editor shows sample events. Check your calendar on the panel itself.

The panel uses a Home Assistant action to read events. If the panel shows **Calendar unavailable**, check that the selected entity is available and that the panel has permission to perform Home Assistant actions. [Enable Home Assistant actions](/getting-started/home-assistant-actions)

## Agenda

**Today** shows all-day events, events in progress, and events still to come. **Tomorrow** shows the next day’s events. The panel shows up to three entries per day as space allows, with titles on the left and dimmed start times on the right. The times use 24-hour format and Home Assistant’s timezone.

On tall cards, the days stack at the bottom below a calendar icon. On cards one row tall and at least two columns wide, the days sit side by side at the top. Longer titles end in an ellipsis.

The calendar refreshes every 15 minutes, when an event starts or ends, at midnight, and when Home Assistant reconnects.

## Now and Next

Tap either card to open today’s [Calendar](/card-types/family-calendar) agenda for its selected calendar. Use the arrows or swipe to browse other dates.

Now and Next show an icon and the event title. If events overlap, Now prefers a timed event over an all-day event. Choose **Supporting Information** in the editor to show one extra detail at any card size.

At 1×1, the supporting detail takes one line. The title uses one line on 4-inch panels and can use a second line on larger panels when the card has enough vertical space.

- **Countdown** is the default. Now shows minutes left and Next shows minutes until a same-day event. For later events, Next shows **Tomorrow** or the date.
- **Time Range** shows the start and end time, or **All day** for an all-day event.
- **Off** hides the extra detail.
