---
title: "Show Today’s Calendar Events"
description: Display today's Home Assistant calendar events on an EspControl panel.
---

# Agenda

The Agenda card shows up to three all-day, ongoing, or upcoming events from one Home Assistant calendar. It lists any additional events as a count. It uses the Home Assistant timezone and displays start times in 24-hour format.

1. Add an **Agenda** card in the EspControl editor.
2. Choose a **Calendar**, such as `calendar.family`.
3. Resize the card to **Large** or bigger and save.

The panel needs [permission to perform Home Assistant actions](/getting-started/home-assistant-actions). The agenda refreshes every 15 minutes, at midnight, and when Home Assistant reconnects. The editor preview shows sample events.

## Now and Next

Choose **Now** or **Next** in the card picker and select a **Calendar**. These compact cards show an icon and the event title. They fit in a single slot. A **Wide**, **Tall**, or larger card shows one extra detail. For timed events today, that’s the countdown. For later events, it’s **Tomorrow** or the date. An all-day event happening today shows **All day**.

**Now** shows an event already in progress, with timed events taking priority over all-day events. It shows **Free** between events. **Next** shows the first event that has yet to start and looks up to 30 days ahead. Both cards update when an event starts or ends.
