#!/usr/bin/env python3
"""Exercise the optional calendar action against Home Assistant Local Calendar."""

import asyncio
from datetime import datetime, timedelta
from importlib import import_module
import json
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory
from types import MappingProxyType

from homeassistant import bootstrap, loader
from homeassistant.components.calendar import DATA_COMPONENT, CalendarEvent
from homeassistant.components.esphome.manager import ESPHomeManager
from homeassistant.config_entries import ConfigEntry
from homeassistant.core import HomeAssistant
from homeassistant.exceptions import HomeAssistantError
from homeassistant.helpers import entity_registry


DOMAIN = "espcontrol_calendar"
SOURCE = "calendar.family_fixture"
OTHER = "calendar.guest_fixture"
ADAPTER = Path(__file__).resolve().parents[2] / "common/homeassistant/custom_components" / DOMAIN


async def check(directory: Path) -> None:
    (directory / ".storage").mkdir()
    shutil.copytree(ADAPTER, directory / "custom_components" / DOMAIN)
    hass = HomeAssistant(str(directory))
    loader.async_setup(hass)
    hass = await bootstrap.async_from_config_dict({
        "homeassistant": {"time_zone": "Europe/London"},
        DOMAIN: {"writable_calendars": [SOURCE]},
    }, hass)
    assert hass
    assert hass.services.has_service(DOMAIN, "panel")
    try:
        for name in ("Family Fixture", "Guest Fixture"):
            entry = ConfigEntry(
                domain="local_calendar", title=name, version=1, minor_version=1,
                data={"calendar_name": name, "storage_key": name.lower().replace(" ", "_")},
                source="user", discovery_keys=MappingProxyType({}), options={}, unique_id=None, subentries_data=None,
            )
            await hass.config_entries.async_add(entry)
            await hass.async_block_till_done()
            assert entry.state.name == "LOADED", entry.state

        entity = hass.data[DATA_COMPONENT].get_entity(SOURCE)
        assert entity

        async def action(command, source=SOURCE, **data):
            return await hass.services.async_call(
                DOMAIN, "panel", {"command": command, "entity_id": source, **data},
                blocking=True, return_response=True,
            )

        async def events():
            return await entity.async_get_events(
                hass, datetime.fromisoformat("2026-12-02T00:00:00Z"), datetime.fromisoformat("2026-12-10T00:00:00Z"),
            )

        fields = {
            "title": "Birthday 🎂", "start": "2026-12-02", "end": "2026-12-03",
            "location": "Home", "notes": "Bring photos",
        }
        assert await action("capabilities") == {
            "protocol": 1, "status": "ok", "create": True, "update": True, "delete": True,
            "profile_overrides": True,
        }
        assert (await action("capabilities", OTHER))["status"] == "read_only"
        assert (await action("create", OTHER, request_id="1" * 32, fields=json.dumps(fields)))["status"] == "read_only"
        first, second = await asyncio.gather(*(
            action("create", request_id="1" * 32, fields=json.dumps(fields)) for _ in range(2)
        ))
        assert first == second == {"protocol": 1, "status": "saved"}
        assert [event.summary for event in await events()] == [fields["title"]]
        changed = {**fields, "title": "Wrong"}
        assert (await action("create", request_id="1" * 32, fields=json.dumps(changed)))["status"] == "invalid"

        await entity.async_create_event(
            summary="Swim", dtstart=datetime.fromisoformat("2026-12-02T12:00:00Z"),
            dtend=datetime.fromisoformat("2026-12-02T13:00:00Z"), rrule="FREQ=DAILY;COUNT=3",
            location="Pool", description="Bag",
        )
        occurrence = {"start": "2026-12-03T12:00:00Z", "end": "2026-12-03T13:00:00Z", "title": "Swim"}
        result = await action("detail", **occurrence)
        assert result["status"] == "ok" and result["event"]["occurrence"], result
        assert result["event"]["location"] == "Pool" and result["event"]["notes"] == "Bag"
        edited = {**occurrence, "title": "Later swim", "start": "2026-12-03T14:00:00Z", "end": "2026-12-03T15:00:00Z"}
        assert (await action("update", ticket=result["ticket"], request_id="2" * 32, fields=json.dumps(edited)))["status"] == "saved"
        moved = next(event for event in await events() if event.summary == edited["title"])
        assert moved.start.hour == 14 and moved.location == "Pool" and moved.description == "Bag"
        assert [(event.start.day, event.summary) for event in await events() if event.summary == "Swim"] == [(2, "Swim"), (4, "Swim")]

        result = await action("detail", **edited)
        assert result["status"] == "ok"
        assert (await action("delete", ticket=result["ticket"], request_id="3" * 32))["status"] == "saved"
        assert [event.summary for event in await events()] == [fields["title"], "Swim", "Swim"]

        selection = {name: fields[name] for name in ("start", "end", "title")}
        old = await action("detail", **selection)
        newer = await action("detail", **selection)
        assert old["status"] == newer["status"] == "ok"
        modified = {**fields, "location": "", "notes": ""}
        assert (await action("update", ticket=newer["ticket"], request_id="4" * 32, fields=json.dumps(modified)))["status"] == "saved"
        assert (await action("delete", ticket=old["ticket"], request_id="5" * 32))["status"] == "conflict"
        updated = next(event for event in await events() if event.summary == fields["title"])
        assert not updated.location and not updated.description

        assert (await action("create", request_id="6" * 32, fields=json.dumps(fields)))["status"] == "saved"
        assert (await action("detail", **selection))["status"] == "ambiguous"

        create = entity.async_create_event

        async def missing_ack(**data):
            await create(**data)
            raise HomeAssistantError("Simulated missing acknowledgement")

        entity.async_create_event = missing_ack
        uncertain = json.dumps({**fields, "title": "Saved before acknowledgement"})
        assert (await action("create", request_id="7" * 32, fields=uncertain))["status"] == "unknown"
        entity.async_create_event = create
        assert (await action("create", request_id="7" * 32, fields=uncertain))["status"] == "unknown"
        assert sum(event.summary == "Saved before acknowledgement" for event in await events()) == 1

        class NativeReply:
            def __init__(self):
                self.hass = hass
                self.responses = []

            def _send_service_call_response(self, call_id, **data):
                self.responses.append((call_id, data))

        native = NativeReply()
        timed = {"title": "Morning practice", "start": "2026-12-08T08:30:00Z",
                 "end": "2026-12-08T09:00:00Z", "repeat": "daily"}
        await ESPHomeManager._handle_service_call_with_response(native, DOMAIN, "panel", {
            "command": "create", "entity_id": SOURCE, "request_id": "8" * 32, "fields": json.dumps(timed),
        }, 55)
        assert len(native.responses) == 1
        call_id, response = native.responses[0]
        assert call_id == 55 and response["success"]
        assert json.loads(response["response_data"]) == {"response": {"protocol": 1, "status": "saved"}}
        starts = [event.start.isoformat() for event in await events() if event.summary == timed["title"]]
        assert starts == ["2026-12-08T08:30:00+00:00", "2026-12-09T08:30:00+00:00"]

        # The bridge attaches a series override to the UID supplied at creation.
        swimming = {**timed, "title": "Autumn swim", "profiles": ["Alex", "Sam"]}
        assert (await action("create", request_id="9" * 32, fields=json.dumps(swimming)))["status"] == "saved"
        event_range = {"start": "2026-12-08T00:00:00Z", "end": "2026-12-10T00:00:00Z",
                       "profile_names": json.dumps(["Sam", "Guest", "alex"])}
        projected = (await action("events", **event_range))["events"]
        assert projected.startswith("FC2C\n")
        assert projected.count("|-05|Autumn swim\n") == 2, projected
        assert projected.count("|---|Morning practice\n") == 2
        before = (await action("events", offset=0, **event_range))["events"]
        assert before.startswith("FCP1 ") and before[22:] == projected
        assert (await action("events", OTHER, **event_range))["status"] == "read_only"
        assert (await action("events", **{**event_range, "end": "2027-01-01T00:00:00Z"}))["status"] == "invalid"

        second = {"title": swimming["title"], "start": "2026-12-09T08:30:00Z", "end": "2026-12-09T09:00:00Z"}
        old = await action("detail", **second)
        details = await action("detail", **second)
        assert details["event"]["profile_mask"] == "--"
        assert (await action("update", ticket=details["ticket"], request_id="a" * 32,
                             fields=json.dumps({**second, "profiles": []})))["status"] == "saved"
        assert (await action("update", ticket=old["ticket"], request_id="b" * 32,
                             fields=json.dumps(second)))["status"] == "conflict"
        edited = (await action("events", offset=0, **event_range))["events"]
        assert edited[:22] != before[:22]
        assert edited.count("|-05|Autumn swim\n") == 1 and edited.count("|-00|Autumn swim\n") == 1
        details = await action("detail", **second)
        assert details["event"]["profile_mask"] == "00"
        assert (await action("update", ticket=details["ticket"], request_id="c" * 32,
                             fields=json.dumps({**second, "profiles": None})))["status"] == "saved"
        assert (await action("events", offset=0, **event_range))["events"] == before
        assert (await action("create", request_id="d" * 32, fields=json.dumps({
            **fields, "profiles": ["Alex", "alex"],
        })))["status"] == "invalid"
        registry = entity_registry.async_get(hass).async_get(SOURCE)
        profiles_module = import_module(f"custom_components.{DOMAIN}.profiles")
        loaded = profiles_module.ProfileOverrides(hass)
        await loaded.load()
        restored = [loaded.get(registry.id, event)[1] for event in await events() if event.summary == swimming["title"]]
        assert restored == [["Alex", "Sam"], ["Alex", "Sam"]], restored

        bridge = import_module(f"custom_components.{DOMAIN}")
        start = datetime.fromisoformat(event_range["start"])
        dense = [CalendarEvent(start + timedelta(minutes=index), start + timedelta(minutes=index + 1),
                               f"Event {index:02d} " + "📅" * 23) for index in range(70)]
        offset = 0
        first_revision = None
        while offset < len(dense):
            page = bridge.project_events(dense, loaded, registry.id, ["Alex"], offset)
            assert len(json.dumps({"response": {"protocol": 1, "status": "ok", "events": page}})) <= 3500
            lines = page.splitlines()
            if first_revision is None:
                first_revision = lines[0]
            assert lines[0] == first_revision and lines[-1] == "."
            assert 0 < len(lines[2:-1]) <= 32
            assert f"Event {offset:02d}" in lines[2]
            offset += len(lines[2:-1])
            assert lines[1] == ("FC2P" if offset < len(dense) else "FC2C")
        print("Local Calendar action passed source permission, bounded detail, deduplication, saved and conflicting writes, "
              "ambiguous selection, recurring occurrence edit/delete, missing acknowledgements, the ESPHome response "
              "envelope, and persisted per-event profile overrides.")
    finally:
        await hass.async_stop(force=True)


if __name__ == "__main__":
    with TemporaryDirectory() as test_directory:
        asyncio.run(check(Path(test_directory)))
