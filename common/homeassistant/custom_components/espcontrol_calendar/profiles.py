"""Profile overrides stored independently of the provider's calendar fields."""

import json
from enum import Enum
import unicodedata

from homeassistant.components.calendar import CalendarEvent
from homeassistant.core import HomeAssistant
from homeassistant.helpers.storage import Store

MAX_PROFILES = 8
MAX_NAME_BYTES = 31


class ProfileEdit(Enum):
    UNCHANGED = "unchanged"


def profile_names(values: object, *, unique: bool = True) -> list[str]:
    if not isinstance(values, list) or len(values) > MAX_PROFILES:
        raise ValueError("Invalid profile list")
    parsed: list[str] = []
    seen: set[str] = set()
    for name in values:
        if (
            not isinstance(name, str)
            or not name.strip()
            or len(name.encode()) > MAX_NAME_BYTES
            or any(ord(character) < 32 or ord(character) == 127 for character in name)
        ):
            raise ValueError("Invalid profile name")
        key = profile_key(name)
        if unique and key in seen:
            raise ValueError("Duplicate profile name")
        seen.add(key)
        parsed.append(name)
    return parsed


def profile_key(name: str) -> str:
    return unicodedata.normalize("NFC", name).casefold()


def profile_mask(names: list[str] | None, requested: list[str]) -> str:
    if names is None:
        return "--"
    keys = {profile_key(name) for name in names}
    mask = sum(1 << index for index, name in enumerate(requested) if profile_key(name) in keys)
    return f"{mask:02x}"


class ProfileOverrides:
    def __init__(self, hass: HomeAssistant) -> None:
        self.store = Store(hass, 1, "espcontrol_calendar.profiles")
        self.values: dict[str, list[str]] = {}

    async def load(self) -> None:
        values = await self.store.async_load()
        if isinstance(values, dict):
            self.values = values

    @staticmethod
    def key(source: str, uid: str, recurrence: str = "") -> str:
        return json.dumps([source, uid, recurrence], ensure_ascii=False, separators=(",", ":"))

    def get(self, source: str, event: CalendarEvent) -> tuple[list[str] | None, list[str] | None]:
        if not event.uid:
            return None, None
        series = self.values.get(self.key(source, event.uid))
        if not event.recurrence_id:
            return series, None
        return self.values.get(self.key(source, event.uid, event.recurrence_id)), series

    async def save(self, source: str, uid: str, recurrence: str, names: list[str] | None, *, deleting: bool) -> None:
        key = self.key(source, uid, recurrence)
        if deleting and not recurrence:
            prefix = json.dumps([source, uid], ensure_ascii=False, separators=(",", ":")).removesuffix("]") + ","
            updated = {item: value for item, value in self.values.items() if not item.startswith(prefix)}
        else:
            updated = dict(self.values)
            if names is None:
                updated.pop(key, None)
            else:
                updated[key] = names
        if updated != self.values:
            await self.store.async_save(updated)
            self.values = updated
