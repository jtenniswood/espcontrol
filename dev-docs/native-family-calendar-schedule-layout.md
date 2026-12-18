# Native Family Calendar schedule layout

The 10-inch landscape panel opens **Multi Day** when a card uses the **Automatic** start view. Start with five days on the 1280 × 800 display. Its default 30-minute scale keeps several hours visible while giving event labels room. Day uses a compact agenda with one row per event. Saved Week and Schedule choices open Multi Day. Compact screens open **Day** automatically and display fewer columns in Multi Day.

```text
‹                                         ←   [today]   →   [view]   + Event
                Wed 2        Thu 3        Fri 4          Sat 5          Sun 6
All day         ┌──────────── Family away ────────────┐  ┌ Concert ┐
                ┌ School ┐                +2 more
────────────────────────────────────────────────────────────────────────────────────
09:00           ┌ Swim ┐ ┌ Club ┐
                │ team │ │     │         ┌ Breakfast ┐
                │      │ └─────┘         │ with Sam  │
                │      │ ┌ Lesson ┐      └───────────┘
10:00           └──────┘ │        │
                         └────────┘
```

The toolbar, calendar grid, event details and editing controls share a rounded panel. It uses the climate modal’s frame calculation, corner radius and inner spacing, including the dashboard margins for both clock-bar settings. The grid fills the space below the toolbar. Status text and paging actions take space at the bottom only while visible. The header uses unboxed left and right arrows, a calendar icon for Today and an unboxed icon for the active layout. Each tap advances from Day to Multi Day to Month and back to Day. A long press refreshes the active layout. Each column carries its date. Event names, controls and hour labels use the subtitle size. Dates use the primary label size. Contrasting grid lines separate days and times in both themes. Rounded event blocks borrow their colour from the configured profile and adapt to EspControl’s light or dark theme. Shared events show a few profile markers within one block. **+ Event** appears for an editable calendar.

## Timed overlaps

- Place a card at its actual local start and end. Events that meet at an endpoint can reuse the same lane. Order simultaneous starts by longest duration, then by their stable order in the source list.
- Show up to three side-by-side lanes in a day column. Keep lane widths consistent across each connected group of overlaps. An event becomes a full-width card again in the next group when it has no conflict.
- Inset timed cards from the hour rules and both sides of their lane. Use the drawn card bounds for its hit area. Left-align the title and vertically centre as many complete lines as fit. The hourly ruler shows when events fall. Tapping a block opens its full title and exact start and end times.
- Keep event counts out of the date heading. An ellipsis indicates incomplete calendar data. Tapping a crowded or very short event opens the event list. Tapping the date heading opens the agenda directly. The agenda lists every available event independently and offers paging for dense sources.
- An overnight timed event continues into the next column. Mark the clipped edges and keep its real dates and times in details. All-day events occupy their own band and leave timed lanes available.

## All-day band

- Pin the date headings and all-day band while the hours scroll. Give wide screens room for two rows of all-day events and compact screens one row. Keep each multi-day event in a consistent row across the visible dates and show its title once. Size each occupied row for its tallest wrapped title at the actual span width. When the band would leave less than one timed row visible, it scrolls independently.
- Use local calendar dates with an exclusive end date. An all-day event from Monday through Wednesday ends at Thursday’s boundary. When a span extends outside the visible range, use a continuation marker at the corresponding edge.
- Route crowded dates to Day through the all-day band or day heading. The Day agenda puts all-day events above timed events. A hidden event is still reachable from the agenda, including when a band row is used by a multi-day span.
- Give each visible span a single hit target across its drawn width. An empty part of the band can still open that date’s agenda.

## Native implementation and acceptance

Reuse the existing bounded event snapshot, Schedule lane assignment, and Day agenda. Draw the grid and event cards with LVGL primitives and calculate touch targets from the same geometry. Keep the all-day placements in fixed-size arrays and avoid one widget per event. After assigning lanes, measure each title at its available width, allowing for profile markers. Store the wrapped line count with the timed block or all-day span so scroll repaints can centre the title without measuring it again.

Multi Day follows a drag to the latest finger position at each display refresh. A quick flick glides briefly, and touching the timeline stops it. During a swipe, repaint the ruler, changed grid lines and affected timed cards. Register the Calendar panel with the shared modal redraw helper. Dashboard drawing is skipped only where the visible panel fully covers the redraw area. The dashboard supplies pixels around rounded corners and behind the clock bar. Closing the calendar restores normal dashboard redraw and its clock-bar title. The Day agenda uses the same LVGL draw buffer. It draws only visible rows and keeps one snapshot index per event. Each row shows the title above the local time range or all-day label.

In the initial 1280 × 800 P4 V3 benchmark, the 31-event fixture took 325 ms per update at the median and 444 ms at the 95th percentile. Limiting the repaint to the scrolling content brought those figures to 50 ms and 53 ms across three runs. Each run started at 08:00 in Multi Day, advanced four minutes per update for 20 updates and reversed for 20. The timer included the synchronous LVGL refresh and panel transfer. Physical touch sampling and the delay between scripted updates were outside the measurement.

A later comparison on the same 10-inch V3 alternated the previous and updated scroll renderers in one firmware image. Each workload ran three times per renderer, using the same 40 updates and four-minute steps. The figures below are the medians of the three runs.

| Multi Day workload | Median update, before → after | 95th percentile, before → after |
| --- | --- | --- |
| 31-event fixture | 39.7 → 39.5 ms | 40.7 → 41.1 ms |
| Same fixture with two 06:00–22:00 shifts in separate columns | 82.0 → 40.1 ms | 83.0 → 41.1 ms |

The renderer compares the card bounds at the two displayed offsets. A shift covering the viewport keeps its visible shape and centred title, so only moving content needs a repaint. This uses the existing draw buffer. An unchanged automatic calendar refresh also keeps the published event data and skips the grid repaint and spare-bank allocation. In a 1280 × 800 host render, a reply changing one week in Month sent 203,056 pixels, compared with 770,338 for a full render of the same state.

When Home Assistant confirms a date is empty, the panel updates its coverage directly. In a native host test of Day navigation, the first empty reply and a move to another empty date each went from 20,576 temporary bytes to zero. Revisiting the date went from 4,288 bytes to zero. A cancellation that removes previously displayed events still uses the spare bank so other dates and sources stay visible if the allocation fails. The 10-inch V3 compiler sizes the reply buffer at 4,280 bytes and the spare bank at 16,280 bytes, so a new empty date avoids 20,560 bytes of temporary allocation on that target.

Month builds each date’s event count and first two titles one calendar slice at a time. It calculates local midnight only for slices with timed events and reuses those boundaries across replies for the same grid and timezone. On the 10-inch V3, the calendar view allocation fell from 5,568 to 5,504 bytes after compacting the stored tile indices and timeline lane fields.

| Six-week Month grid | Previous layout | Updated, first pass | Updated, repeat pass |
| --- | ---: | ---: | ---: |
| Empty | 398 µs | 5 µs | 1 µs |
| Four events in one week | 406 µs | 90 µs | 11 µs |
| 128 events across six weeks | 808 µs | 492 µs | 106 µs |

The panel ran both implementations against the same synthetic March 2026 events on ESPHome 2026.11.2. Each run recorded the first pass with an empty date cache and averaged five repeat passes. The table gives the median of three runs. Every date produced the same count and title indices. Timings cover event placement from an in-memory snapshot. Home Assistant requests, drawing and panel transfers happen outside that measurement.

| Fixture | Expected result |
| --- | --- |
| Three overlapping events and another event starting at one of their end times | All three are separately tappable. The event that starts at the boundary can reuse a free lane. |
| Four overlaps, repeated titles, and a ten-minute event | The day affordance reaches all events with each event intact. The day count is exact only when the range is complete. |
| One all-day event, a three-day holiday, and a timed overnight event | A fixed all-day band shows the holiday once across three dates. The overnight event stays in the timed grid. |
| More all-day events than fit and a span crossing the visible range | The span marks continuation and the busy dates offer an agenda route. The visible bands stay fixed when swiping the hours. |
| Two shared profiles and an unassigned event | The shared event appears once with its profile markers, and the unassigned event is visible alongside it. |
| 1280 × 800, portrait P4, and 480 × 480 S3 | All controls remain reachable, the effective viewport determines the grid, and the compact display can reach every event through Day. |

The parent requirements set the hardware budget for active heap, opening latency, and touch feedback. Repeat the fixtures with both themes, both UK clock changes, and a real dashboard workload before qualifying a firmware release. [Family Calendar requirements and UI plan](https://github.com/jtenniswood/espcontrol/pull/2555)
