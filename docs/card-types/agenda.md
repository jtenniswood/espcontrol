---
title: "Show Calendar Events"
description: Display today and tomorrow’s Home Assistant calendar events on an EspControl panel.
---

# Calendar

The Agenda card groups all-day, ongoing, and upcoming events from one Home Assistant calendar under **Today** and **Tomorrow**, with up to three events per day as space allows. Event titles appear on the left, with start times on the right in 24-hour format and in the Home Assistant timezone.

1. Add a **Calendar** card in the EspControl editor and choose **Agenda** under **Type**.
2. Choose a **Calendar**, such as `calendar.family`.
3. Resize the card to **Wide**, **Tall**, or larger and save.

Cards two or more rows tall stack the two days at the bottom, with a calendar icon at the top left. Cards one row tall and at least two columns wide show the days side by side at the top.

The panel needs [permission to perform Home Assistant actions](/getting-started/home-assistant-actions). The agenda refreshes every 15 minutes, at midnight, and when Home Assistant reconnects. The editor preview shows sample events.

## Now and Next

Choose **Now** or **Next** under **Type** and select a **Calendar** entity. These compact cards show an icon and the event title. Choose **Supporting Information** in the editor to show one extra detail at any card size.

At 1×1, the supporting detail takes one line. The title uses one line on 4-inch panels and can use a second line on larger panels when the card has enough vertical space.

- **Countdown** shows minutes left on Now or minutes until a same-day event on Next. For later events, Next shows **Tomorrow** or the date.
- **Time Range** shows the start and end time, or **All day** for an all-day event.
- **Off** hides the extra detail.

**Now** shows an event already in progress, with timed events taking priority over all-day events. It shows **Free** between events. **Next** shows the first event that has yet to start and looks up to 30 days ahead. Both cards update when an event starts or ends.
