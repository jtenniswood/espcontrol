export const CALENDAR_SOURCE_COLOURS = "calendar_source_colours";
export const MAX_CALENDAR_SOURCES = 8;

export function decodeCalendarSourceColours(packed: string): string[] {
  const entries = packed.toUpperCase().split("|");
  if (entries.length > MAX_CALENDAR_SOURCES || !entries.every(entry => entry === "-" || /^[0-9A-F]{6}$/.test(entry))) return [];
  return entries.map(entry => entry === "-" ? "" : entry);
}

export function encodeCalendarSourceColours(colours: string[]): string {
  return colours.some(Boolean) ? colours.map(colour => colour || "-").join("|") : "";
}
