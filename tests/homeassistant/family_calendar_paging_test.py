#!/usr/bin/env python3
"""Render the firmware's page projection with the real Home Assistant template engine."""

import ast
import asyncio
from datetime import datetime, timedelta
import json
from pathlib import Path
import tempfile

from homeassistant import bootstrap, loader
from homeassistant.core import HomeAssistant
from homeassistant.helpers.template import Template
from homeassistant.util import dt as dt_util


SOURCE = Path(__file__).resolve().parents[2] / "components/espcontrol/family_calendar_response.h"


def check_agenda(hass: HomeAssistant) -> None:
    # The firmware sends one fixed template for any single-calendar response.
    header = SOURCE.with_name("page_ha_agenda.h").read_text()
    literals = header.split("AGENDA_RESPONSE_TEMPLATE[] =", 1)[1].split(";\n", 1)[0]
    template = Template(ast.literal_eval(f"({literals})"), hass)
    today = dt_util.now().date()
    tomorrow = today + timedelta(days=1)
    for entity, title in (("calendar.family", "Holiday"), ("calendar.school", "Inset day")):
        events = [
            {"summary": title, "start": str(today), "end": str(tomorrow)},
            {"summary": "Trip", "start": str(tomorrow), "end": str(tomorrow + timedelta(days=1))},
        ]
        rows = template.async_render({"response": {entity: {"events": events}}}).splitlines()
        assert rows[0] == "AG7" and rows[2].endswith(f"||A||{title}") and rows[3].endswith("|T|A||Trip"), rows
        assert rows[4:] == ["1", f"A|{title}", "1", "A|Trip"], rows


async def check(directory: str) -> None:
    (Path(directory) / ".storage").mkdir()
    hass = HomeAssistant(directory)
    loader.async_setup(hass)
    hass = await bootstrap.async_from_config_dict({"homeassistant": {"name": "Calendar paging fixture"}}, hass)
    assert hass
    try:
        check_agenda(hass)
        projection = SOURCE.read_text().split('R"jinja(', 1)[1].split(')jinja"', 1)[0]
        start = datetime.fromisoformat("2026-12-02T08:00:00Z")
        length = timedelta(minutes=5)

        for suffix in ("Practice", "🍰" * 90):
            events = [
                {"summary": f"{index} | {suffix}", "start": (start + index * length).isoformat(),
                 "end": (start + (index + 1) * length).isoformat()}
                for index in range(70)
            ]
            response = {"calendar.family": {"events": events}}

            def render(offset=None):
                prefix = f"{{% set offset={offset} %}}" if offset is not None else ""
                return Template(prefix + projection, hass).async_render({"response": response})

            assert render().startswith("FC1P\n")
            cursor = 0
            heads = []
            received = []
            while True:
                page = render(cursor)
                assert len(json.dumps({"response": page}, ensure_ascii=True)) <= 3550
                head, status, *rows, end = page.split("\n")
                assert head.startswith("FCP1 ") and len(head) == 21 and end == "."
                assert 0 < len(rows) <= 32
                heads.append(head)
                received.extend(int(row.split("|", 3)[3].split(" ", 1)[0]) for row in rows)
                cursor += len(rows)
                if status == "FC1C":
                    break
                assert status == "FC1P"
            assert received == list(range(len(events)))
            assert heads == [heads[0]] * len(heads)
            events[0]["summary"] += " edited between pages"
            assert render(0).split("\n", 1)[0] != heads[0]
        print("Calendar paging delivered all 70 rows, honoured the escaped payload cap, and detected source changes.")
    finally:
        await hass.async_stop(force=True)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as config:
        asyncio.run(check(config))
