import { DEFAULT_CLOCK_BAR_DATE_PARTS, parseClockBarLayout, type ClockBarElement, type ClockBarGroup } from "./clock_bar";

export interface ClockBarPreview {
  items: ClockBarElement[];
  screenWidth: number;
  readings: { width: number; text: string }[];
}

export function parseClockBarPreview(value: unknown): ClockBarPreview | null {
  if (!value || typeof value !== "object") return null;
  const { layout, screen_width, readings } = value as Record<string, unknown>;
  if (typeof layout !== "string" || typeof screen_width !== "number" ||
      !Number.isInteger(screen_width) || screen_width <= 12 || screen_width > 4096 || !Array.isArray(readings)) return null;
  const document = parseClockBarLayout(layout);
  if (!document || readings.length !== document.items.length ||
      readings.some(reading => !reading || typeof reading.text !== "string" || reading.text.length > 208 ||
        !Number.isInteger(reading.width) || reading.width < 0 || reading.width > screen_width)) return null;
  return { items: document.items, screenWidth: screen_width, readings };
}
// A layout edit can move or dim a reading without changing its value or measured width.
export function clockBarPreviewReading(frame: ClockBarPreview, item: ClockBarElement) {
  const index = frame.items.findIndex(previous => previous.id === item.id && previous.type === item.type &&
    previous.source === item.source && previous.entity === item.entity && previous.label === item.label &&
    previous.unit === item.unit && previous.precision === item.precision && previous.icon === item.icon &&
    (item.type !== "date" || (previous.dateParts ?? DEFAULT_CLOCK_BAR_DATE_PARTS).join() ===
      (item.dateParts ?? DEFAULT_CLOCK_BAR_DATE_PARTS).join()));
  return frame.readings[index];
}
export interface ClockBarMeasuredItem { id: string; group: ClockBarGroup; width: number }
export interface ClockBarPlacement { id: string; x: number; width: number }
/** Preserve outer anchors, drop middle first, and never overlap. Widths include each element's hit box. */
export function placeClockBarItems(input: readonly ClockBarMeasuredItem[], width: number, gap: number, titleWidth = 0): { items: ClockBarPlacement[]; titleWidth: number } {
  const groups = { left: input.filter(i => i.group === "left" && !titleWidth), middle: input.filter(i => i.group === "middle"), right: input.filter(i => i.group === "right") };
  const size = (items: readonly ClockBarMeasuredItem[]) => items.reduce((sum, i) => sum + i.width, 0) + Math.max(0, items.length - 1) * gap;
  const left = titleWidth || size(groups.left);
  const right = size(groups.right);
  const inset = Math.max(left, right);
  const centreSpace = width - 2 * (inset ? inset + gap : 0);
  while (groups.middle.length && size(groups.middle) > centreSpace) groups.middle.pop();
  while (groups.left.length && size(groups.left) + (right ? gap : 0) + right > width) groups.left.pop();
  // Keep a readable title beside the right group. Right elements nearest the middle go first.
  while ((size(groups.right) > width || (titleWidth > 0 && size(groups.right) + gap + Math.min(titleWidth, 48) > width)) && groups.right.length) groups.right.shift();
  const rightWidth = size(groups.right);
  const actualTitle = titleWidth ? Math.max(0, Math.min(titleWidth, width - rightWidth - (rightWidth ? gap : 0))) : 0;
  const middleWidth = size(groups.middle);
  const placements: ClockBarPlacement[] = [];
  const append = (items: ClockBarMeasuredItem[], start: number) => {
    let x = start;
    for (const item of items) { placements.push({ id: item.id, x, width: item.width }); x += item.width + gap; }
  };
  append(groups.left, 0);
  append(groups.middle, Math.floor((width - middleWidth) / 2));
  append(groups.right, width - rightWidth);
  return { items: placements, titleWidth: actualTitle };
}
