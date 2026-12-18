#!/usr/bin/env python3
"""Read a subscribed ICS calendar through the action used by the firmware."""

import asyncio
from contextlib import asynccontextmanager
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory
from types import MappingProxyType

from aiohttp import web
from homeassistant import bootstrap, loader
from homeassistant.config_entries import ConfigEntry
from homeassistant.core import HomeAssistant
from homeassistant.helpers.template import Template


ROOT = Path(__file__).resolve().parents[2]
SOURCE = "calendar.club_fixture"
ICS = """BEGIN:VCALENDAR
VERSION:2.0
PRODID:-//EspControl//Calendar Test//EN
BEGIN:VEVENT
UID:visit
DTSTAMP:20261101T000000Z
DTSTART;VALUE=DATE:20261201
DTEND;VALUE=DATE:20261205
SUMMARY:Family visit
END:VEVENT
BEGIN:VEVENT
UID:swim
DTSTAMP:20261101T000000Z
DTSTART:20261202T160000Z
DTEND:20261202T170000Z
RRULE:FREQ=DAILY;COUNT=3
EXDATE:20261203T160000Z
SUMMARY:Swim
END:VEVENT
BEGIN:VEVENT
UID:swim
DTSTAMP:20261102T000000Z
RECURRENCE-ID:20261203T160000Z
DTSTART:20261203T180000Z
DTEND:20261203T190000Z
SUMMARY:Moved swim
STATUS:TENTATIVE
END:VEVENT
BEGIN:VEVENT
UID:cancelled
DTSTAMP:20261101T000000Z
DTSTART:20261202T120000Z
DTEND:20261202T123000Z
SUMMARY:Cancelled event
STATUS:CANCELLED
END:VEVENT
END:VCALENDAR
""".replace("\n", "\r\n")


@asynccontextmanager
async def running_feed(app):
    runner = web.AppRunner(app)
    await runner.setup()
    try:
        yield runner
    finally:
        await runner.cleanup()


async def check(directory: Path) -> None:
    (directory / ".storage").mkdir()
    shutil.copytree(ROOT / "common/homeassistant/custom_components/espcontrol_calendar",
                    directory / "custom_components/espcontrol_calendar")
    app = web.Application()

    async def feed(_request):
        return web.Response(text=ICS, content_type="text/calendar")

    app.router.add_get("/club.ics", feed)
    async with running_feed(app) as runner:
        site = web.TCPSite(runner, "127.0.0.1", 0)
        await site.start()
        port = runner.addresses[0][1]
        hass = HomeAssistant(str(directory))
        loader.async_setup(hass)
        hass = await bootstrap.async_from_config_dict({
            "homeassistant": {"time_zone": "Europe/London"},
            "espcontrol_calendar": {"writable_calendars": [SOURCE]},
        }, hass)
        assert hass
        try:
            entry = ConfigEntry(
                domain="remote_calendar", title="Club Fixture", version=1, minor_version=1,
                data={"calendar_name": "Club Fixture", "url": f"http://127.0.0.1:{port}/club.ics"},
                source="user", discovery_keys=MappingProxyType({}), options={}, unique_id=None, subentries_data=None,
            )
            await hass.config_entries.async_add(entry)
            await hass.async_block_till_done()
            assert entry.state.name == "LOADED", entry.state
            response = await hass.services.async_call(
                "calendar", "get_events", {"entity_id": SOURCE, "start_date_time": "2026-12-02T00:00:00Z",
                                           "end_date_time": "2026-12-05T00:00:00Z"},
                blocking=True, return_response=True,
            )
            projection = (ROOT / "components/espcontrol/family_calendar_response.h").read_text()
            projection = projection.split('R"jinja(', 1)[1].split(')jinja"', 1)[0]
            payload = Template(projection, hass).async_render({"response": response})
            assert payload.splitlines() == [
                "FC1C", "2026-12-01|2026-12-05|-|Family visit",
                "2026-12-02T16:00:00+00:00|2026-12-02T17:00:00+00:00|-|Swim",
                "2026-12-03T18:00:00+00:00|2026-12-03T19:00:00+00:00|T|Moved swim",
                "2026-12-04T16:00:00+00:00|2026-12-04T17:00:00+00:00|-|Swim", ".",
            ], payload
            capability = await hass.services.async_call(
                "espcontrol_calendar", "panel", {"command": "capabilities", "entity_id": SOURCE},
                blocking=True, return_response=True,
            )
            assert capability == {"protocol": 1, "status": "read_only"}
            print("Subscribed ICS read passed: multi-day dates, repeating event with an exception, tentative status, "
                  "cancelled event exclusion, and read-only access.")
        finally:
            await hass.async_stop(force=True)


if __name__ == "__main__":
    with TemporaryDirectory() as config:
        asyncio.run(check(Path(config)))
