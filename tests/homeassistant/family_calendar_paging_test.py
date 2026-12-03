#!/usr/bin/env python3
"""Render the firmware's page projection with the real Home Assistant template engine."""

import asyncio
from datetime import datetime, timedelta
import json
from pathlib import Path
import tempfile

from homeassistant import bootstrap, loader
from homeassistant.core import HomeAssistant
from homeassistant.helpers.template import Template


SOURCE = Path(__file__).resolve().parents[2] / "components/espcontrol/family_calendar_response.h"


async def check(directory: str) -> None:
    (Path(directory) / ".storage").mkdir()
    hass = HomeAssistant(directory)
    loader.async_setup(hass)
    hass = await bootstrap.async_from_config_dict({"homeassistant": {"name": "Calendar paging fixture"}}, hass)
    assert hass
    try:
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
