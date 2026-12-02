# Native family calendar requirements and UI plan

**Status** Proposed · 2 December 2026

## Goal

Make a shared household calendar usable from an EspControl touchscreen. A family member should be able to see what's next, check a week or month, filter by person and, on a writable calendar, manage an event. Implement the display, navigation and forms in native C++ and LVGL. Home Assistant (HA) owns calendar records, provider credentials and synchronisation. The embedded web configurator sets up the feature.

EspControl’s existing [Date & Time card](../docs/card-types/calendar.md) displays the clock and date. Its [page runtime](../components/espcontrol/page_calendar_runtime.h) holds scalar date and time state. Add a separate **Family Calendar** launcher with an optional next-event preview. This also addresses the existing requests for an [event list across multiple calendars](https://github.com/jtenniswood/espcontrol/issues/1664) and a [next-event card](https://github.com/jtenniswood/espcontrol/issues/71).

## Skylight benchmark and delivery scope

| Skylight behaviour | EspControl plan |
| --- | --- |
| Day agenda, Week and Month grids, and a time-grid Schedule showing one to seven days. Tap an event for details, jump to Today, and open overflow days. [Device views](https://skylight.zendesk.com/hc/en-us/articles/48026687853083-Example-Calendar-Views) · [Calendar controls](https://skylight.zendesk.com/hc/en-us/articles/36625171368987-The-Calendar-Tab) | **First release.** All four native views. Include readable layouts for small panels, a clear way to reach dense events and single-touch zoom controls for Schedule. |
| Colour-coded family profiles, view filters and configurable week start. [Calendar controls](https://skylight.zendesk.com/hc/en-us/articles/36625171368987-The-Calendar-Tab) · [Calendar settings](https://skylight.zendesk.com/hc/en-us/articles/36835449004315-Calendar-Settings) | **First release.** Map HA calendars to one or more household profiles and filter by profile. **Editing release.** Allow per-event profile overrides when the HA-side write integration is available. |
| Shared calendars, two-way Google and iCloud sync, and one-way Outlook, Cozi, TeamSnap and calendar URL feeds. [Sync support](https://skylight.zendesk.com/hc/en-us/articles/35986090425627-What-does-Skylight-Calendar-sync-with) | **First release.** Read selected HA calendar entities. **Editing release.** Verify writes per integration and per action. Multiple panels and phones see the same provider data through HA or the provider’s own app. |
| On-device event creation, editing and deletion, including timed or all-day events and repeats. [Calendar controls](https://skylight.zendesk.com/hc/en-us/articles/36625171368987-The-Calendar-Tab) | **Editing release.** Native forms with controls gated by the source’s capabilities and the identity of the event. |
| Cached events during a connection outage. [Offline behaviour](https://skylight.zendesk.com/hc/en-us/articles/47603193659035-Can-I-Use-My-Calendar-Without-Wi-Fi-Access) | **First release.** Keep the last loaded range in RAM through a connection outage. **Enhancements.** Evaluate an opt-in cache that survives reboot using the available storage and write budget. |
| Event countdowns, reminders, mobile search and a calendar on the home screen. [Countdowns](https://skylight.zendesk.com/hc/en-us/articles/40459070511515-Countdowns) · [Reminders](https://skylight.zendesk.com/hc/en-us/articles/32083277890075-How-to-Set-Reminders) · [Mobile calendar](https://skylight.zendesk.com/hc/en-us/articles/44738510847259-Calendar) · [Home views](https://skylight.zendesk.com/hc/en-us/articles/55564416758427--Feature-Schedule-and-Month-View-in-Calendar-Home) | **Enhancements.** A bounded event search, countdowns and HA-driven reminders, plus an optional home view. The first release provides the home launcher and next-event preview. |

Chores, rewards, lists, meal planning, photo display and Sidekick import belong to separate feature plans. Calendar overlays for weather, meals and task progress can be considered after the event views fit the hardware budgets. [Skylight UK product page](https://myskylight.com/en-gb/calendar) · [Calendar overlays](https://skylight.zendesk.com/hc/en-us/articles/36625171368987-The-Calendar-Tab)

## Functional requirements

| ID | Requirement | Acceptance |
| --- | --- | --- |
| CAL-01 | Enable Family Calendar through the configurator. Select up to eight HA `calendar.*` entities and configure up to eight named, coloured profiles, a default view, week start and Schedule day count. Source rows show their assigned profiles and read/write state. | Add an HA Local calendar and a subscribed calendar, assign different colours, save, then open the calendar on the panel. A Date & Time card in an older saved layout still works as before. |
| CAL-02 | Merge sources in date order. Show titled all-day, timed, overnight, multi-day and recurring events. Show tentative status when provided. Repeated occurrences render on their actual dates. | A fixture containing overlapping events, repeats with an exception, and a multi-day holiday displays correctly in all four views. A ten-minute event still has a tappable route through the Day agenda. |
| CAL-03 | Filter by one or more profiles and provide **Show all** and **Unassigned**. An event assigned to multiple profiles is visible when any assigned profile is selected and appears once. Use profile names or initials alongside colour. | Turn two filters on together and verify shared events appear once. With every profile hidden, explain how to restore the view. |
| CAL-04 | Support Previous, Next, Today, view selection, date drill-down and event details. Preserve the selected date when switching view and the previous scroll position when returning from a detail. Provide a next-event launcher preview and quick access to tomorrow in the Day agenda. | From Month, open an overflow day, open an event, then return to the same Month. Today returns to the current local day. The next-event preview can be disabled to avoid background refreshes. |
| CAL-05 | Distinguish loading, fresh, stale, partly loaded, empty, unconfigured, time unavailable and permission-denied states. Refresh automatically while visible, after reconnect and on a local date change. Offer a manual refresh. | Disconnect HA, browse the cached range and see when it last refreshed. Open an uncached day and see that data is unavailable. Reconnect and see cancellations disappear once their source and range are refreshed successfully. |
| CAL-06 | Display dates in the panel timezone and reuse existing locale, 12/24-hour preference and translation infrastructure. Default to Monday week start for UK setups and allow Sunday. | In Europe/London, a timed event shows correctly across both DST transitions, an all-day event stays on its intended date, and a Sunday/Monday week-start change updates every applicable view. |
| CAL-07 | In the editing release, create, edit and delete eligible events. Form fields are title, destination calendar, date, timed or all-day, start and end, optional location and notes, profiles and supported repeat choices. Show the supported scope for recurring updates and deletes. | Create a timed and an all-day event on HA Local calendar and see them in HA. Edit or delete a permitted recurring occurrence without altering its siblings. On a read-only feed, display details with a Read-only label. |
| CAL-08 | Use one save per tap and show Saving, Saved, Failed or “Check calendar to confirm” as appropriate. Keep the draft on a recoverable failure and refresh affected ranges after confirmed writes. Honour the panel lock and a per-source write opt-in. | Double-tap Save and disconnect during the request. The panel makes at most one write attempt, retains the draft while the editor is open and asks the user to check the calendar before retrying an unclear result. |

## On-device UI

Use the EspControl theme, existing fonts and panel touch sizes. The main calendar is a full-screen native scene. The launcher can sit on Home or a subpage. Back returns to the invoking dashboard page. A new installation opens Day on compact displays and Week on wide displays, anchored to today. The selected date, view and active filters carry through the current session.

~~~text
Wide Week view
┌──────────────────────────────────────────────────────────────────────────┐
│ ‹ Dashboard   30 Nov – 6 Dec 2026       [‹] [Today] [›] [Week ▾] [Filter]│
├──────────────────────────────────────────────────────────────────────────┤
│ Mon 30    Tue 1    Wed 2      Thu 3      Fri 4       Sat 5      Sun 6    │
│                    ┌─ Family visit through Friday ──┐                    │
│ 08:30 Gym          16:00 Swim            18:00 Film                      │
│                    +3 more                                               │
└──────────────────────────────────────────────────────────────────────────┘

Compact Day view
┌──────────────────────────────────────┐
│ [‹ Dashboard]    Wed 2 Dec 2026      │
│ [‹] [Today] [›] [Day ▾] [Filter]     │
│ [Tomorrow]                           │
├──────────────────────────────────────┤
│ All day   Family visit        Family │
│ 16:00     Swim practice         Alex │
│ 18:30     Food shop             Sam  │
└──────────────────────────────────────┘
~~~

| Surface | Layout and interaction |
| --- | --- |
| Launcher | A single tile shows **Family Calendar**. Wide tiles can show the next event title and start time or **All day**. Open to the configured start view. For a locked panel, follow the existing dashboard lock policy. |
| Calendar toolbar | Back, date range, Previous, Today, Next, view selector and Filter. Today resets the selected date and, on Schedule, brings the current time into view. Add **+ Event** in the editing release when a destination is writable. Compact layouts may use a second toolbar row. |
| Day | One scrolling agenda with an all-day section followed by timed events. Show date, time, title and profile. Show a Tomorrow shortcut when viewing today. The toolbar’s Today action returns from any date. Previous/Next moves a day. |
| Week | Wide panels show seven day columns with a shared row for spanning all-day events. Compact panels show a seven-day selector above the selected day’s agenda. Previous/Next moves a week and keeps the weekday. A day header or overflow opens Day. |
| Month | Seven columns with up to six week rows. Wide cells show a bounded number of event titles and **+N** when the exact additional count is known. Compact cells show the date and an event count or marker. Tap the day or overflow to open its agenda. Previous/Next moves a calendar month and clamps the selected day if needed. |
| Schedule | Scroll a time grid vertically under a fixed day header and bounded all-day band. Clip overnight events at day boundaries and mark continuations. Show the current-time line only on today. Fit one to seven columns by viewport, with one day on 480-pixel-wide compact layouts. Previous/Next moves by the visible number of days. Give simultaneous events separate lanes, with crowded slots opening the Day agenda. Two labelled time scales cover single-touch panels. |
| Filter | A sheet with labelled profile toggles, Show all, Unassigned and a Refresh action. Apply immediately to the cached events. The config screen owns profile names and colour assignments. |
| Event details | Show title, local date and time, source, profile labels and available location and notes preview. A source’s read-only or unavailable status appears here. Edit/Delete are separate actions with Delete confirmation. Use a side sheet on wide panels and a full-width sheet on compact panels. |
| Event editor | Reuse one form for Add and Edit, with a single bounded draft. Keep title, destination, date and time controls first. Use an all-day toggle, native pickers and an on-demand keyboard. Advanced fields hold notes, location and repeat. Show occurrence/series choices only for supported operations. |
| Screen states | Display a brief status line for partial data, offline with last refresh, or missing permissions. Distinguish “No events” from “No events match your filters” and “This date hasn’t loaded.” Keep the toolbar available so a user can change range or retry. A dense day with unknown overflow count shows **More events** and loads the next bounded page when supported. |

The wide Schedule and compact Month share the same toolbar. Schedule’s time scale control applies to the grid below it. In Month, the full cell opens Day so small event markers never require precise taps.

~~~text
Wide Schedule                               Compact Month
08:00–18:00 [More hours]                    December 2026
          Wed 2   Thu 3   Fri 4             Mon Tue Wed Thu Fri Sat Sun
All day   └────── Family visit ──────┘          1  2•  3•  4•  5   6
16:00     │Swim│  │    │  │    │              7   8   9  10  11  12  13
17:00     │    │  │    │  │    │             14  15  16  17  18  19  20
18:00     │    │  │    │  │Film│             21  22  23  24  25  26  27
                                            28  29  30  31
~~~

On the configurator’s Family Calendar settings, select sources from the existing HA entity picker, add profiles with a name and colour, assign profiles to each source, and set the launch view and preview preference. Apply using the existing configuration save path. Calendar data lives on the panel and in HA during normal use, so starting the configurator does not fetch events.

Validate the 480 × 480 S3 first as the minimum tested layout. Also cover the 480 × 800 portrait P4, the 1024 × 600 landscape P4 and the 1280 × 800 landscape P4. Choose visible columns from the effective viewport after rotation and use the existing device touch-target tokens for interactive controls. On Month, select the whole cell on compact panels to keep the tap target large enough. Use shape, text and contrast to distinguish Today, selected dates and profile assignments. [Device manifest](../devices/manifest.json)

## Native firmware design

- **Scene and lifecycle.** Reuse the active renderer’s display lifecycle, input admission and modal styling. Add one owner for the calendar view and event cache. Wire the first release into the production UI and use the same owner/model with the pooled scene when applicable. The existing [date/time state](../components/espcontrol/page_calendar_runtime.h) lacks a year, so read actual local dates from the time service. Back, lock, screen sleep and configuration replacement revoke input and invalidate requests. Publish new widget state only on the UI loop.
- **Draw and interaction.** Reuse a fixed toolbar and a single calendar surface across modes. Start with custom grid/time drawing using LVGL primitives, coordinate hit-testing against bounded geometry, and a recycled Day row pool. Share the same event and day indexes across views. The number of live LVGL objects depends on viewport and component count. Reuse existing display buffers and fonts. Redraw only affected regions on minute changes, scrolling or data updates. Open one sheet or editor at a time. Keep navigation, filtering and scrolling allocation-free after the scene opens.
- **Read transport.** Use `calendar.get_events` over the existing ESPHome Native API action-response path, following the [weather request implementation](../components/espcontrol/page_ha_forecast_requests.h). Require the existing HA device permission to make actions. Query one source at a time in at most seven-day slices of the visible range; render the selected day or week first. Project and cap the response in HA using a response template before transmission. Prototype escaped UTF-8 worst cases, the complete on-wire envelope limit and the ESPHome receive/JSON allocation peak on both chips before fixing chunk sizes. Start with 8 KiB per response on S3 and 12 KiB on P4 as ceilings, including envelope and escaping, with lower limits if needed. [HA calendar actions](https://www.home-assistant.io/integrations/calendar/#list-of-actions) · [ESPHome response templates](https://esphome.io/components/api/#using-response-templates)
- **Cache and refresh.** Keep one hot visible range, at most 42 days. Use interruption-safe bounded staging to replace successfully fetched source/range data, and mark failed slices separately with their last successful refresh. Keep the last working range across reconnect or return to the dashboard until it is superseded or evicted under memory pressure. Prioritise the newest date anchor, cancel or ignore superseded callbacks using configuration, connection and range generations, and cap retry frequency after failures. Start with a 120-second visible refresh interval after a completed range refresh, coalesce manual/reconnect refreshes and suspend them when hidden. An explicitly enabled next-event preview refreshes only today and tomorrow, or reuses the hot range when it already covers both days. Provider polling delay still controls how soon remote changes reach HA.
- **Event model.** Pack source ID, profile bitmask, time representation, flags and offsets into a compact event record, with UTF-8-safe title previews in one string arena. Read-only mode can include capped location previews and a bounded notes preview where available. Fetch the full editable fields on demand before editing. Decode timed events as instants and convert only for display, using half-open intervals. Keep all-day start and exclusive end as calendar dates. Use calendar arithmetic for local day boundaries, including 23- and 25-hour days. Expand recurrence in HA or the provider. Prefer provider UIDs and recurrence IDs where available. Use a source-scoped display identity for read-only results, handling overlapping fetch slices without collapsing distinct but identical-looking events. A bounded synthetic display key never authorises a write.
- **Overflow.** Bound the number of sources, event records, strings, draw commands and in-flight requests. Treat source or cache truncation as partial coverage. Preserve browsing and prioritise the selected date. If a day is incomplete, drill down and fetch a narrower range or a bounded page through the same HA action path when available. Measure how many rows a dense day can show without increasing the cache. Show more events via paging where supported and a clear limit if the provider cannot supply another page.
- **Settings and privacy.** Store only the calendar configuration, source IDs and preferences in the device configuration. Validate them through the existing prepare/commit path and advertise the feature through existing capability negotiation. Existing layouts and backup imports must load. Calendar titles, notes and provider credentials stay out of dashboard backups, routine logs and device diagnostics. Disable the feature by default and allocate its event and UI resources only when required. Clear cached events on removal of a source or reset.

### Editing transport and provider qualification

The built-in HA action can fetch events or create one, but HA Core 2026.11.3 leaves UID and recurrence ID out of `calendar.get_events` and exposes edit and delete as WebSocket commands. Use native action responses for the reader. Spike a small optional HA-side integration for the writing release. It should expose bounded action responses with stable event identity, supported operations, and the full original fields on demand. With the integration installed, use those actions for panel writes to keep the same transport. HA enforces the configured source allow-list and write permissions. The device uses its existing HA connection throughout. Confirm the HA-side installation and update path on both HA OS and container installations before making this integration a release dependency. [HA action response fields](https://github.com/home-assistant/core/blob/2026.11.3/homeassistant/components/calendar/const.py#L79-L87) · [HA mutation handlers](https://github.com/home-assistant/core/blob/2026.11.3/homeassistant/components/calendar/__init__.py#L319-L407) · [HA calendar entity capabilities](https://contributors.home-assistant.io/core/entities/calendar/)

| Source | Validation target |
| --- | --- |
| HA Local calendar | First read/write reference. Test timed and all-day events, repeat creation and occurrence versus series edits. [HA Local calendar](https://www.home-assistant.io/integrations/local_calendar/) |
| Google Calendar | Validate reads and verify create, edit and delete with a writable Google calendar. Label the capabilities the integration and user account actually support. [HA Google Calendar](https://www.home-assistant.io/integrations/google/) |
| Apple iCloud via CalDAV | Validate discovery and reads, then qualify each write and recurrence scope separately. Verify stable event IDs along the chosen HA path. [HA CalDAV](https://www.home-assistant.io/integrations/caldav/) |
| Outlook, Cozi and other subscribed calendars | First release reads a provider feed exposed as an HA calendar where export and administrative policy permit. Test a subscribed ICS feed and leave these sources read-only in the first release. [HA Remote Calendar](https://www.home-assistant.io/integrations/remote_calendar/) |

For editing, require the matching capability, full event detail, identity and a stable target calendar. Preserve provider fields outside the form and block submission if the provider record changed after it was opened. Default to “This occurrence” only when supported and explicitly confirm series-wide changes. Disable writes while offline. After an ambiguous timeout, reconcile against HA before retrying. Use a write request ID for deduplication if the bridge can persist it safely. Provider-specific metadata such as profile overrides and countdowns should live in HA and be keyed to the source and event or series identity.

## Performance gates

The figures below are initial acceptance targets. Record baseline and feature results with the same production config, firmware settings, enabled cards and HA fixture. Compare internal heap and PSRAM independently using the [memory diagnostics](../common/addon/memory_diagnostics.yaml), including minimum free bytes and largest free block. Use instrumented action/UI timestamps for latency and confirm the visible response on the physical panel.

| Metric | Initial target |
| --- | --- |
| Disabled | No calendar event arena, widget tree, request, subscription or timer at runtime. Record the firmware image size delta and preserve existing OTA headroom checks. |
| Active memory, S3 | At most 16 KiB additional retained internal heap and 48 KiB additional retained PSRAM, including the active UI and cache. Start with up to 128 records and a 12 KiB string arena. |
| Active memory, P4 | At most 16 KiB additional retained internal heap and 64 KiB additional retained PSRAM, including the active UI and cache. Start with up to 192 records and a 16 KiB string arena. |
| Internal peak | At most 24 KiB additional internal allocation at peak during data receipt, redraw or editor open. Existing transport and display heap-admission floors must still pass under load. Measure transient PSRAM and largest-block deltas too. |
| Cached interactions | p95 touch-to-visible feedback ≤ 100 ms on S3 and ≤ 75 ms on P4 for navigation, filter and opening a cached detail. Score at least 100 interactions per tested profile. Warm-cache feedback appears without waiting for network. |
| Cold open | Under a controlled local HA fixture, p95 first useful Day/Week render ≤ 2 s after opening, with toolbar acknowledgement inside the touch budget. Slow sources retain the last good data and display coverage status. |
| Stability | After 1,000 open/close, navigation and filter operations plus 10 HA reconnects, no monotonic retained growth, registration leaks, reboots, missed dashboard touches or persistent loss of the largest free block. Repeat with a realistic dashboard and an active image or weather workload. |

At a target of 24 bytes per summary record, the S3 record array is 3 KiB and the P4 array is 4.5 KiB. With the proposed string arenas, each summary snapshot is roughly 15 KiB or 20.5 KiB before indexes and bookkeeping. Count staging, native widgets, response decoding and editor allocation independently. If measured costs exceed the budget, reduce record or chunk limits, draw density or retained data before raising the targets. Keep the cached experience, visibility of partial data and touch targets intact.

## Build sequence and acceptance

1. **Prototype and measure.** On the 4-inch S3 and a working 10-inch P4, exercise real HA Native API action permission, response projection, UTF-8 payload caps, temporary memory and callback cleanup. Build a native Day view backed by fixed fixture data to measure layout, input and draw costs independently of the network. Resolve the payload and memory ceilings before integrating Month.
2. **Ship the read-only calendar.** Add capability-gated configuration, launcher, Day and event details, then Week, Month and Schedule. Add profile filters, range navigation, manual refresh, cached offline browsing and overflow. Cover dates spanning both London clock changes, end-exclusive all-day dates, Leap Day, overlapping events, recurring exceptions, duplicate-looking rows, long UTF-8 titles, empty feeds, permissions and stale responses arriving after navigation or configuration changes.
3. **Add native editing.** Qualify the identity and mutation actions in HA, beginning with Local calendar. Test provider permissions, single-event and recurring writes, conflicts, double taps, draft retention and ambiguous acknowledgements. Verify Google and iCloud independently end to end before advertising those two-way capabilities.
4. **Add optional features after hardware qualification.** Measure the cost of offline cache across reboot, bounded search, countdowns, HA reminders and optional home placement one at a time. Keep the feature suitable for the S3 as well as wide P4 panels.

For each firmware release, run the firmware host tests and CI compilation for the chip families. Physically exercise the 4-inch S3, 10-inch P4, and at least one portrait P4 or supported rotation. Verify Today/Back, clear overflow navigation, readable labels, offline and reconnect states, lock and screensaver transitions, and other dashboard controls during sync. Record physical latency and heap results against the gates above before expanding the support claim. Inspect the first-release UI and the later editor independently on compact and wide displays.
