import { decodeConfigField, encodeConfigField } from "./config_primitives";

export const MAX_CALENDAR_PROFILES = 8;
const NAME_BYTES = 31;
export const CALENDAR_PROFILES = "calendar_profiles";
export const CALENDAR_SOURCE_PROFILES = "calendar_source_profiles";
export const CALENDAR_WRITABLE_SOURCES = "calendar_writable_sources";

export type CalendarProfile = { name: string; colour: string };

export function calendarProfileName(name: string): string {
  let result = "";
  let bytes = 0;
  for (const character of name.trim()) {
    if (character.charCodeAt(0) < 32 || character.charCodeAt(0) === 127) continue;
    const point = character.codePointAt(0)!;
    const size = point < 0x80 ? 1 : point < 0x800 ? 2 : point < 0x10000 ? 3 : 4;
    if (bytes + size > NAME_BYTES) break;
    result += character;
    bytes += size;
  }
  return result.trimEnd();
}

export function decodeCalendarProfiles(packed: string): CalendarProfile[] {
  if (!packed || packed.length > MAX_CALENDAR_PROFILES * (8 + 3 * NAME_BYTES)) return [];
  const profiles = packed.split("|");
  if (profiles.length > MAX_CALENDAR_PROFILES) return [];
  const result: CalendarProfile[] = [];
  for (const row of profiles) {
    if (!/^[0-9a-f]{6}:/i.test(row)) return [];
    const name = decodeConfigField(row.slice(7));
    if (!name || calendarProfileName(name) !== name) return [];
    result.push({ name, colour: row.slice(0, 6) });
  }
  return result;
}

export function encodeCalendarProfiles(profiles: CalendarProfile[]): string {
  return profiles.map(({ name, colour }) => `${colour}:${encodeConfigField(name)}`).join("|");
}

export function validCalendarAssignments(packed: string): boolean {
  return /^(?:[0-9a-f]{2}){1,8}$/i.test(packed);
}

export function calendarAssignmentAt(packed: string, index: number): number {
  return validCalendarAssignments(packed) ? Number.parseInt(packed.slice(index * 2, index * 2 + 2), 16) || 0 : 0;
}
