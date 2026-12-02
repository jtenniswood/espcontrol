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
