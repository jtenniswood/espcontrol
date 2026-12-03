"""Opt-in event writes for EspControl panels using the native HA action path."""

import asyncio
from collections import OrderedDict
from dataclasses import dataclass
from datetime import date, datetime, time, timedelta
import hashlib
from itertools import islice
import json
import secrets
from time import monotonic

import voluptuous as vol

from homeassistant.auth.permissions.const import POLICY_CONTROL, POLICY_READ
from homeassistant.components.calendar import (
    DATA_COMPONENT,
    EVENT_DESCRIPTION,
    EVENT_END,
    EVENT_LOCATION,
    EVENT_RRULE,
    EVENT_START,
    EVENT_SUMMARY,
    CalendarEntity,
    CalendarEntityFeature,
    CalendarEvent,
)
from homeassistant.core import HomeAssistant, ServiceCall, SupportsResponse
from homeassistant.exceptions import HomeAssistantError
from homeassistant.helpers import config_validation as cv, entity_registry
from homeassistant.util import dt as dt_util

from .profiles import ProfileEdit, ProfileOverrides, profile_mask, profile_names

DOMAIN = "espcontrol_calendar"
PROTOCOL = 1
MAX_SOURCES = 8
MAX_TICKETS = 24
MAX_RECEIPTS = 48
SESSION_SECONDS = 600
MAX_FIELDS_BYTES = 2500
TEXT_LIMITS = {"title": 120, "location": 120, "notes": 512}
FREQUENCIES = {"daily": "DAILY", "weekly": "WEEKLY", "monthly": "MONTHLY", "yearly": "YEARLY"}
COMMANDS = ("capabilities", "events", "detail", "create", "update", "delete")
MAX_PROJECTED_BYTES = 3500
MAX_PROJECTED_EVENTS = 32
MAX_EVENT_OFFSET = MAX_PROJECTED_EVENTS * 32
FEATURES = {
    "create": CalendarEntityFeature.CREATE_EVENT,
    "update": CalendarEntityFeature.UPDATE_EVENT,
    "delete": CalendarEntityFeature.DELETE_EVENT,
}

CONFIG_SCHEMA = vol.Schema({
    DOMAIN: vol.Schema({
        vol.Required("writable_calendars"): vol.All(cv.ensure_list, [cv.entity_id], vol.Length(min=1, max=MAX_SOURCES)),
    }),
}, extra=vol.ALLOW_EXTRA)
ACTION_SCHEMA = vol.Schema({
    vol.Required("command"): vol.In(COMMANDS),
    vol.Required("entity_id"): cv.entity_id,
    vol.Optional("start"): vol.All(str, vol.Length(max=32)),
    vol.Optional("end"): vol.All(str, vol.Length(max=32)),
    vol.Optional("title"): vol.All(str, vol.Length(max=96)),
    vol.Optional("ticket"): vol.Match(r"^[a-f0-9]{32}$"),
    vol.Optional("request_id"): vol.Match(r"^[a-f0-9]{32}$"),
    vol.Optional("fields"): vol.All(str, vol.Length(max=MAX_FIELDS_BYTES)),
    vol.Optional("profile_names"): vol.All(str, vol.Length(max=2048)),
    vol.Optional("offset"): vol.All(vol.Coerce(int), vol.Range(min=0, max=MAX_EVENT_OFFSET)),
})


def result(status: str, **fields) -> dict:
    return {"protocol": PROTOCOL, "status": status, **fields}


def calendar_date(value: str) -> date | datetime:
    """Match days by civil date and timed events by instant."""
    if len(value) == 10:
        return date.fromisoformat(value)
    moment = datetime.fromisoformat(value)
    if not moment.tzinfo:
        raise ValueError("Timed event requires a timezone")
    return moment.astimezone(dt_util.UTC).replace(microsecond=0)


def overlap_start(value: date | datetime) -> datetime:
    if isinstance(value, datetime):
        return value
    return datetime.combine(value, time.min, dt_util.DEFAULT_TIME_ZONE)


def interval(first: str, last: str) -> tuple[date | datetime, date | datetime]:
    start, end = calendar_date(first), calendar_date(last)
    if type(start) is not type(end) or end <= start:
        raise ValueError("Invalid calendar range")
    return start, end


def event_interval(event: CalendarEvent) -> tuple[date | datetime, date | datetime]:
    return calendar_date(event.start.isoformat()), calendar_date(event.end.isoformat())


def panel_title(summary: str) -> str:
    """Match the dashboard's UTF-8 summary budget and display normalisation."""
    title = summary[:96].replace("\r", " ").replace("\n", " ").replace("\0", "")
    title = title.replace("Ṣ", "S").replace("ṣ", "s")
    return title.encode()[:96].decode(errors="ignore")


def event_version(event: CalendarEvent) -> tuple:
    return (
        *event_interval(event), event.summary, event.location, event.description,
        event.recurrence_id, event.rrule, event.status,
    )


def fits(value: str, limit: int) -> bool:
    return "\0" not in value and len(value.encode()) <= limit


def form(payload: str, *, creating: bool) -> tuple[dict, list[str] | None | ProfileEdit]:
    if not fits(payload, MAX_FIELDS_BYTES):
        raise ValueError("Event data too long")
    fields = json.loads(payload)
    if not isinstance(fields, dict):
        raise ValueError("Invalid event fields")
    profiles = fields.pop("profiles", ProfileEdit.UNCHANGED)
    if profiles is not ProfileEdit.UNCHANGED and profiles is not None:
        profiles = profile_names(profiles)
    if fields.keys() - {"title", "start", "end", "location", "notes", "repeat"}:
        raise ValueError("Invalid event fields")
    if any(not isinstance(value, str) for value in fields.values()):
        raise ValueError("Event fields must be text")
    if not fields.get("title", "").strip():
        raise ValueError("An event title is required")
    if any(name in fields and not fits(fields[name], limit) for name, limit in TEXT_LIMITS.items()):
        raise ValueError("Event field too long")
    if any(len(fields.get(name, "")) > 32 for name in ("start", "end")):
        raise ValueError("Invalid date")
    start, end = interval(fields.get("start", ""), fields.get("end", ""))
    event = {EVENT_SUMMARY: fields["title"], EVENT_START: start, EVENT_END: end}
    for name, key in (("location", EVENT_LOCATION), ("notes", EVENT_DESCRIPTION)):
        if name in fields:
            event[key] = fields[name]
    if repeat := fields.get("repeat"):
        if not creating or repeat not in FREQUENCIES:
            raise ValueError("Unsupported repeat")
        if isinstance(start, datetime):
            event[EVENT_START] = start.astimezone(dt_util.DEFAULT_TIME_ZONE)
            event[EVENT_END] = end.astimezone(dt_util.DEFAULT_TIME_ZONE)
        event[EVENT_RRULE] = f"FREQ={FREQUENCIES[repeat]}"
    return event, profiles


def project_events(events: list[CalendarEvent], profiles: ProfileOverrides, source: str,
                   requested: list[str], offset: int | None) -> str:
    """Send the same bounded native rows as calendar.get_events with an optional mask."""
    rows: list[str] = []
    revision = hashlib.sha256() if offset is not None else None
    used = 0
    partial = False
    for index, event in enumerate(events):
        override, series = profiles.get(source, event)
        mask = profile_mask(series if override is None else override, requested)
        status = "T" if event.status == "tentative" else "-"
        title = panel_title(event.summary)
        row = f"{event.start.isoformat()}|{event.end.isoformat()}|{status}{mask}|{title}\n"
        escaped = json.dumps(row, ensure_ascii=True)
        if revision is not None:
            revision.update(escaped.encode())
        if index < (offset or 0) or partial:
            continue
        # Account for the native action envelope, status line, page header and end marker.
        next_size = used + len(escaped) - 2
        if len(rows) == MAX_PROJECTED_EVENTS or next_size > MAX_PROJECTED_BYTES - 64:
            partial = True
            if revision is None:
                break
            continue
        used = next_size
        rows.append(row)
    page = f"FCP1 {revision.hexdigest()[:16]}\n" if revision is not None else ""
    return page + ("FC2P\n" if partial else "FC2C\n") + "".join(rows) + "."


@dataclass(frozen=True, slots=True)
class EditTicket:
    source: str
    event: CalendarEvent
    profiles: tuple[list[str] | None, list[str] | None]
    expires: float


@dataclass(frozen=True, slots=True)
class WriteReceipt:
    fingerprint: str
    status: str
    expires: float


class PanelCalendar:
    """Expose supported Local Calendar operations for explicitly opted-in sources."""

    def __init__(self, hass: HomeAssistant, sources: list[str]) -> None:
        self.hass = hass
        self.sources = frozenset(sources)
        self.tickets: OrderedDict[str, EditTicket] = OrderedDict()
        self.receipts: OrderedDict[str, WriteReceipt] = OrderedDict()
        self.write_lock = asyncio.Lock()
        self.profiles = ProfileOverrides(hass)

    async def action(self, call: ServiceCall) -> dict:
        data = call.data
        source = data["entity_id"]
        command = data["command"]
        if source not in self.sources:
            return result("read_only")
        if user_id := call.context.user_id:
            user = await self.hass.auth.async_get_user(user_id)
            policy = POLICY_READ if command == "events" else POLICY_CONTROL
            if not user or not user.permissions.check_entity(source, policy):
                return result("read_only")
        registry = entity_registry.async_get(self.hass).async_get(source)
        if not registry or registry.platform != "local_calendar":
            return result("read_only")
        entity = self.hass.data[DATA_COMPONENT].get_entity(source)
        if not entity or not entity.available:
            return result("unavailable")
        features = {name: bool(entity.supported_features & flag) for name, flag in FEATURES.items()}
        if command == "capabilities":
            return result("ok", profile_overrides=True, **features)
        if command == "events":
            return await self.read_events(registry.id, entity, data)
        if command == "detail":
            return await self.detail(source, registry.id, entity, data, features)
        if not features[command]:
            return result("read_only")
        async with self.write_lock:
            return await self.write(source, registry.id, entity, command, data)

    async def read_events(self, identity: str, entity: CalendarEntity, data) -> dict:
        try:
            start, end = interval(data.get("start", ""), data.get("end", ""))
            if not isinstance(start, datetime) or end - start > timedelta(days=7, hours=1):
                return result("invalid")
            names = profile_names(json.loads(data.get("profile_names", "[]")), unique=False)
            events = await entity.async_get_events(self.hass, start, end)
            return result("ok", events=project_events(events, self.profiles, identity, names, data.get("offset")))
        except (ValueError, OverflowError, HomeAssistantError):
            return result("unavailable")

    async def events_on(self, entity: CalendarEntity, start: date | datetime) -> list[CalendarEvent]:
        day = overlap_start(start)
        return await entity.async_get_events(self.hass, day, day + timedelta(days=1))

    async def detail(self, source: str, identity: str, entity: CalendarEntity, data, features: dict) -> dict:
        try:
            start, end = interval(data.get("start", ""), data.get("end", ""))
            matches = list(islice((
                event for event in await self.events_on(entity, start)
                if event_interval(event) == (start, end) and panel_title(event.summary) == data.get("title", "")
            ), 2))
        except (ValueError, OverflowError, HomeAssistantError):
            return result("unavailable")
        if len(matches) != 1:
            return result("ambiguous" if matches else "conflict")
        event = matches[0]
        if not event.uid or (event.rrule and not event.recurrence_id):
            return result("read_only")
        values = {"title": event.summary, "location": event.location or "", "notes": event.description or ""}
        if any(not fits(values[name], limit) for name, limit in TEXT_LIMITS.items()):
            return result("too_long")
        if not (features["update"] or features["delete"]):
            return result("read_only")
        ticket = secrets.token_hex(16)
        profiles = self.profiles.get(identity, event)
        try:
            names = profile_names(json.loads(data.get("profile_names", "[]")), unique=False)
        except ValueError:
            return result("invalid")
        self.tickets[ticket] = EditTicket(source, event, profiles, monotonic() + SESSION_SECONDS)
        if len(self.tickets) > MAX_TICKETS:
            self.tickets.popitem(last=False)
        return result(
            "ok", ticket=ticket, update=features["update"], delete=features["delete"],
            event={**values, "start": event.start.isoformat(), "end": event.end.isoformat(),
                   "occurrence": bool(event.recurrence_id), "profile_mask": profile_mask(profiles[0], names)},
        )

    async def write(self, source: str, identity: str, entity: CalendarEntity, command: str, data) -> dict:
        request_id = data.get("request_id")
        token = data.get("ticket", "")
        payload = data.get("fields", "")
        if not request_id:
            return result("invalid")
        fingerprint = hashlib.sha256(json.dumps([source, command, token, payload]).encode()).hexdigest()
        now = monotonic()
        if (receipt := self.receipts.get(request_id)) and receipt.expires > now:
            return result(receipt.status if receipt.fingerprint == fingerprint else "invalid")
        try:
            patch, profiles = (form(payload, creating=command == "create") if command != "delete"
                               else (None, ProfileEdit.UNCHANGED))
        except (ValueError, OverflowError):
            return result("invalid")

        if command == "create":
            uid = secrets.token_hex(16) if isinstance(profiles, list) else ""
            recurrence = ""
            if uid:
                patch["uid"] = uid
            mutation = entity.async_create_event(**patch)
        else:
            ticket = self.tickets.get(token)
            if not ticket or ticket.source != source or ticket.expires <= now:
                return result("conflict")
            selected = ticket.event
            try:
                events = await self.events_on(entity, event_interval(selected)[0])
                match = next((event for event in events if event.uid == selected.uid and
                              event.recurrence_id == selected.recurrence_id), None)
                if (not match or event_version(match) != event_version(selected)
                        or self.profiles.get(identity, match) != ticket.profiles):
                    self.tickets.pop(token, None)
                    return result("conflict")
            except (ValueError, OverflowError, HomeAssistantError):
                return result("unavailable")
            if self.tickets.pop(token, None) is not ticket or ticket.expires <= monotonic():
                return result("conflict")
            uid = selected.uid
            recurrence = selected.recurrence_id or ""
            if command == "delete":
                mutation = entity.async_delete_event(selected.uid, recurrence_id=selected.recurrence_id)
            else:
                mutation = entity.async_update_event(selected.uid, patch, recurrence_id=selected.recurrence_id)

        expiry = monotonic() + SESSION_SECONDS
        self.receipts[request_id] = WriteReceipt(fingerprint, "unknown", expiry)
        self.receipts.move_to_end(request_id)
        if len(self.receipts) > MAX_RECEIPTS:
            self.receipts.popitem(last=False)
        try:
            await mutation
            if uid and (profiles is not ProfileEdit.UNCHANGED or command == "delete"):
                await self.profiles.save(identity, uid, recurrence, profiles if isinstance(profiles, list) else None,
                                         deleting=command == "delete")
        except (HomeAssistantError, ValueError, OSError):
            return result("unknown")
        self.receipts[request_id] = WriteReceipt(fingerprint, "saved", expiry)
        return result("saved")


async def async_setup(hass: HomeAssistant, config: dict) -> bool:
    """Register the versioned panel action."""
    bridge = PanelCalendar(hass, config[DOMAIN]["writable_calendars"])
    await bridge.profiles.load()
    hass.services.async_register(DOMAIN, "panel", bridge.action, ACTION_SCHEMA, supports_response=SupportsResponse.ONLY)
    return True
