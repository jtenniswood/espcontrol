---
title: Full-screen calendar
description: Browse events from your Home Assistant calendars on an EspControl touchscreen.
---

# Full-screen calendar

Add a **Calendar** card to open a full-screen calendar from your dashboard. You can combine up to eight Home Assistant calendars, browse a daily agenda or multi-day timeline, see a month at a glance, and tap events for details.

## Set up the card

1. Set up a calendar in Home Assistant, such as a Local Calendar or a calendar connected through Google Calendar or CalDAV.
2. In the ESPHome integration in Home Assistant, open the panel’s configuration and enable **Allow the device to perform Home Assistant actions**. The panel uses this permission to request events.
3. In the EspControl configurator, add a **Calendar** card to Home or a subpage and set **Type** to **Calendar**. Select your first calendar. Use the **+** button to add another calendar. Under **Calendar settings**, set the starting view to Day, Multi Day, Month, or Automatic.
4. Apply the dashboard changes and tap the card on your panel.

For a card at least two columns wide, turn on **Show next event on wide cards** under **Card Settings**. While that dashboard page is visible, the card can show the next event from its selected calendars for today or tomorrow. An all-day event already in progress can appear here. The preview is off by default.

## Choose calendar colours

Use the colour picker beneath each calendar to identify its events. Day and Multi Day show the calendar colour on the event cards, while Month uses it on visible event titles. Your active and custom background colours still apply to event cards. Choose **Default** to clear a calendar’s colour.

## Browse events

| To do this | On the panel |
| --- | --- |
| Change view | Tap the layout icon to cycle through **Day → Multi Day → Month → Day**. Each view opens on the same date. |
| Move forward or back | Swipe left or right across the calendar, or tap an arrow. Day moves one date, Multi Day moves by the number of columns shown, and Month moves one month. |
| Return to today | Tap the calendar icon between the arrows. Day returns to the top of today’s agenda. Multi Day scrolls to the current time. |
| Refresh events | Press and hold the layout icon. |

### Day

Day opens a compact agenda. All-day events appear first, followed by appointments in start-time order. Each appointment has its own row with the title above the local start and end times. Events that overlap are individually tappable. Empty hours take up no space.

Tap a row for details. If the agenda shows **More**, tap it to browse additional pages. Use the arrows to change pages, **Source** to switch calendars, or **Retry** if the calendar changed.

### Multi Day

Multi Day shows a timeline with five date columns by default on the 10-inch landscape panel. Set **Maximum days in Multi Day** in **Calendar settings** to change how many dates fit. The **Automatic** starting view opens Multi Day on roomy landscape displays and Day on compact panels. Cards previously set to Week open Multi Day.

Drag the timeline up or down to browse the hours. Flick to scroll further, then touch the timeline to stop it. The grid lines and labels mark whole hours. Each timed card spans its event’s start and end times, with a small gap inside the grid lines. Titles sit on the left, centred vertically, and wrap onto as many full lines as the card can show. Up to three overlapping events appear side by side.

The day headings and all-day events stay pinned above the hours. A multi-day all-day event appears as one card across the dates it covers. Each all-day row grows to fit the title that needs the most lines. Shorter titles stay vertically centred. If the band fills the available space, swipe up or down inside it to read the rest.

If you set a custom card background, past and upcoming events use that colour. Events happening now use the card’s **Active state colour**. Overlapping events each light up, and all-day events stay lit through their last day. Select **Global** to use the system on colour or **Custom** to pick a colour for this calendar.

Tap an event for details, or tap a date heading to open that day’s agenda. Tapping a crowded or very short event also opens the agenda. The back chevron returns to the previous view.

### Month

Today’s whole tile uses the calendar card’s active colour. On wider displays, each date shows up to two event names in small, coloured text. On compact displays, a count or dot marks dates with events. Tap any date to open its agenda.

Weeks start on Monday by default. To put Sunday in the first column, choose **Sunday** under **Calendar settings → Week starts on**.

## Check event details

Tap an event to see its local dates and times, assigned profiles, and source calendar. A question mark marks an event that the source reports as tentative. The panel can load a short location and notes preview when it finds a unique match in Home Assistant. The details stay open during a calendar refresh. Tap the back chevron to return to the same spot in the calendar.

If Home Assistant goes offline, the panel can show the last loaded range and its refresh time, including after you close and reopen the same card. A date outside that range shows that it hasn't loaded. The panel keeps one calendar range in memory and clears it when the dashboard configuration changes or the device needs the memory.

If the panel reports a timeout while Home Assistant is connected, check **Allow the device to perform Home Assistant actions** in the ESPHome integration, then press and hold the layout icon to retry.

## Create and edit Local Calendar events

On supported firmware, you can enable on-panel editing for Home Assistant Local Calendar. The optional [EspControl Calendar integration](https://github.com/jtenniswood/espcontrol/tree/main/common/homeassistant/custom_components/espcontrol_calendar) must be installed in Home Assistant. Copy the integration folder to `custom_components/espcontrol_calendar` next to `configuration.yaml`, add the Local Calendar entity IDs you want to allow, then restart Home Assistant.

```yaml
espcontrol_calendar:
  writable_calendars:
    - calendar.family
```

In the configurator, turn on **Allow editing on this panel** beneath each Local Calendar you want this card to edit. On the panel, tap **+ Event** to create an event. Choose the calendar, enter a title and set the dates using `YYYY-MM-DD`. For an all-day event, the end date is the last day you want included. For a timed event, enter the start and end as 24-hour times, such as `14:30`. Location, notes and repeat are optional.

Cards with existing profile assignments keep them. Use **Profiles** in the on-panel event editor to change an individual event’s assignment when the installed integration supports it.

Open an eligible event for **Edit** or **Delete**. For a repeating event, the action applies to the selected occurrence. If the panel shows **Check calendar to confirm** after saving, check whether the change is present before trying again. Google Calendar, CalDAV and subscribed calendars can be read through Home Assistant. Make changes to those calendars in Home Assistant or the calendar provider's app.
