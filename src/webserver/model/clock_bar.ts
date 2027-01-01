import { GENERATED_ICON_NAMES } from "../generated/icons";

/** Compact clock bar elements. Catalogue entries can be added without changing the editor. */
export const CLOCK_BAR_CATALOG = {
  temperature: { label: "Temperature", unit: "°", precision: 1 },
  humidity: { label: "Humidity", unit: "%", precision: 0 },
  battery: { label: "Battery level", unit: "%", precision: 0 },
  power: { label: "Power", unit: "W", precision: 0 },
  energy: { label: "Energy", unit: "kWh", precision: 1 },
  illuminance: { label: "Illuminance", unit: "lx", precision: 0 },
  pressure: { label: "Pressure", unit: "hPa", precision: 0 },
  co2: { label: "CO₂", unit: "ppm", precision: 0 },
  weather: { label: "Current Weather", unit: "", precision: 0 },
  time: { label: "Clock", unit: "", precision: 0 },
  date: { label: "Date", unit: "", precision: 0 },
  network: { label: "Settings", unit: "", precision: 0 },
  night: { label: "Night mode", unit: "", precision: 0 },
  device_battery: { label: "Device battery status", unit: "", precision: 0 },
} as const;
export type ClockBarType = keyof typeof CLOCK_BAR_CATALOG;
export type ClockBarGroup = "left" | "middle" | "right";
export const CLOCK_BAR_DATE_PARTS = ["day", "month", "year", "weekday"] as const;
export type ClockBarDatePart = (typeof CLOCK_BAR_DATE_PARTS)[number];
export const DEFAULT_CLOCK_BAR_DATE_PARTS: readonly ClockBarDatePart[] = ["day", "month"];
export interface ClockBarElement {
  id: string;
  type: ClockBarType;
  group: ClockBarGroup;
  source: "ha" | "local";
  entity: string;
  label: string;
  unit: string;
  precision: number;
  icon?: string;
  prominence?: "normal" | "subtle";
  dateParts?: ClockBarDatePart[];
}
export interface ClockBarLayout { version: 1; items: ClockBarElement[] }
export const CLOCK_BAR_MAX_ITEMS = 12;
export const CLOCK_BAR_MAX_BYTES = 4096;
export function isClockBarSensor(type: ClockBarType): boolean {
  return !["weather", "time", "date", "network", "night", "device_battery"].includes(type);
}
export function createClockBarElement(type: ClockBarType, group: ClockBarGroup, existing: readonly ClockBarElement[]): ClockBarElement {
  let index = 1;
  while (existing.some(item => item.id === "cb" + index)) index++;
  return { id: "cb" + index, type, group, source: "ha", entity: "", label: "",
    unit: CLOCK_BAR_CATALOG[type].unit, precision: CLOCK_BAR_CATALOG[type].precision };
}
/** Reject malformed documents rather than silently losing configured elements. Empty means legacy layout. */
export function parseClockBarLayout(value: unknown): ClockBarLayout | null {
  if (value === "" || value == null) return null;
  const raw = typeof value === "string" ? JSON.parse(value) : value;
  if (!raw || raw.version !== 1 || !Array.isArray(raw.items) || raw.items.length > CLOCK_BAR_MAX_ITEMS)
    throw new Error("Unsupported clock bar layout");
  const ids = new Set<string>();
  const items: ClockBarElement[] = raw.items.map((item: any) => {
    if (!item || typeof item.id !== "string" || !/^[a-zA-Z0-9_-]{1,24}$/.test(item.id) || ids.has(item.id) ||
        !Object.prototype.hasOwnProperty.call(CLOCK_BAR_CATALOG, item.type) || !["left", "middle", "right"].includes(item.group) ||
        !["ha", "local"].includes(item.source) || typeof item.entity !== "string" || item.entity.length > 120 ||
        (item.type === "weather" && (item.source !== "ha" || (item.entity !== "" && !/^weather\.[a-z0-9_]+$/.test(item.entity)))) ||
        typeof item.label !== "string" || item.label.length > 32 || typeof item.unit !== "string" || item.unit.length > 12 ||
        !Number.isInteger(item.precision) || item.precision < 0 || item.precision > 3 ||
        (item.prominence !== undefined && item.prominence !== "normal" && item.prominence !== "subtle") ||
        (item.icon !== undefined && (typeof item.icon !== "string" || item.icon.length > 48 ||
          (item.icon !== "" && !GENERATED_ICON_NAMES.includes(item.icon)))))
      throw new Error("Invalid clock bar element");
    const dateParts = item.dateParts;
    if (dateParts !== undefined && (item.type !== "date" || !Array.isArray(dateParts) ||
        dateParts.length === 0 || dateParts.length > CLOCK_BAR_DATE_PARTS.length ||
        new Set(dateParts).size !== dateParts.length || [...dateParts].some(part => !CLOCK_BAR_DATE_PARTS.includes(part))))
      throw new Error("Invalid clock bar date details");
    ids.add(item.id);
    return { id: item.id, type: item.type, group: item.group, source: item.source, entity: item.entity,
      label: item.label, unit: item.unit, precision: item.precision,
      ...(item.icon === undefined ? {} : { icon: item.icon }),
      ...(item.prominence === undefined ? {} : { prominence: item.prominence }),
      ...(dateParts === undefined ? {} : { dateParts: [...dateParts] }) };
  });
  const result: ClockBarLayout = { version: 1, items };
  if (new TextEncoder().encode(JSON.stringify(result)).length > CLOCK_BAR_MAX_BYTES)
    throw new Error("Clock bar configuration is too large");
  return result;
}
export function moveClockBarElement(layout: ClockBarLayout, id: string, group: ClockBarGroup, beforeId?: string): ClockBarLayout {
  if (!layout.items.some(item => item.id === id) || beforeId === id) return layout;
  return moveClockBarElements(layout, [id], group, beforeId);
}

export function moveClockBarElements(layout: ClockBarLayout, ids: readonly string[], group: ClockBarGroup, beforeId?: string): ClockBarLayout {
  const groups: ClockBarGroup[] = ["left", "middle", "right"];
  const moving = groups.flatMap(section => layout.items.filter(item => item.group === section && ids.includes(item.id)));
  if (!moving.length || (beforeId && ids.includes(beforeId))) return layout;
  const stationary = layout.items.filter(item => !ids.includes(item.id));
  const before = beforeId ? stationary.findIndex(item => item.id === beforeId && item.group === group) : -1;
  stationary.splice(before < 0 ? stationary.length : before, 0, ...moving.map(item => ({ ...item, group })));
  const originalGroup = layout.items.filter(item => item.group === group);
  const nextGroup = stationary.filter(item => item.group === group);
  if (originalGroup.length === nextGroup.length && originalGroup.every((item, index) => item.id === nextGroup[index]?.id)) return layout;
  return { version: 1, items: stationary };
}
