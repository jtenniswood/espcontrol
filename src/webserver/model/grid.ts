export type SlotSizeMap = Record<string, number>;

export const CARD_SIZE_SINGLE = 1;
export const CARD_SIZE_TALL = 2;
export const CARD_SIZE_WIDE = 3;
export const CARD_SIZE_LARGE = 4;
export const CARD_SIZE_EXTRA_TALL = 5;
export const CARD_SIZE_EXTRA_WIDE = 6;
export const CARD_SIZE_EXTRA_LARGE = 7;
export const CARD_SIZE_MAX_WIDE = 8;
export const CARD_SIZE_MAX_TALL = 9;
export const CARD_SIZE_PORTRAIT_LARGE = 10;
export const CARD_SIZE_LANDSCAPE_LARGE = 11;
export const CARD_SIZE_ULTRA_WIDE = 12;
export const CARD_SIZE_FOUR_WIDE = 13;

export interface CardSizeDefinition {
  size: number;
  token: string;
  rowSpan: number;
  colSpan: number;
  className: string;
}

const CARD_SIZE_SINGLE_DEFINITION: CardSizeDefinition = {
  size: CARD_SIZE_SINGLE,
  token: "",
  rowSpan: 1,
  colSpan: 1,
  className: "",
};

export const CARD_SIZE_DEFINITIONS: readonly CardSizeDefinition[] = [
  CARD_SIZE_SINGLE_DEFINITION,
  { size: CARD_SIZE_TALL, token: "d", rowSpan: 2, colSpan: 1, className: "sp-btn-double" },
  { size: CARD_SIZE_WIDE, token: "w", rowSpan: 1, colSpan: 2, className: "sp-btn-wide" },
  { size: CARD_SIZE_LARGE, token: "b", rowSpan: 2, colSpan: 2, className: "sp-btn-big" },
  { size: CARD_SIZE_EXTRA_TALL, token: "t", rowSpan: 3, colSpan: 1, className: "sp-btn-extra-tall" },
  { size: CARD_SIZE_EXTRA_WIDE, token: "x", rowSpan: 1, colSpan: 3, className: "sp-btn-extra-wide" },
  { size: CARD_SIZE_EXTRA_LARGE, token: "q", rowSpan: 3, colSpan: 3, className: "sp-btn-extra-large" },
  { size: CARD_SIZE_MAX_WIDE, token: "h", rowSpan: 2, colSpan: 3, className: "sp-btn-max-wide" },
  { size: CARD_SIZE_MAX_TALL, token: "v", rowSpan: 3, colSpan: 2, className: "sp-btn-max-tall" },
  { size: CARD_SIZE_PORTRAIT_LARGE, token: "p", rowSpan: 4, colSpan: 3, className: "sp-btn-portrait-large" },
  { size: CARD_SIZE_LANDSCAPE_LARGE, token: "l", rowSpan: 3, colSpan: 4, className: "sp-btn-landscape-large" },
  { size: CARD_SIZE_ULTRA_WIDE, token: "u", rowSpan: 1, colSpan: 5, className: "sp-btn-ultra-wide" },
  { size: CARD_SIZE_FOUR_WIDE, token: "f", rowSpan: 1, colSpan: 4, className: "sp-btn-four-wide" },
];

export interface ParsedGridOrder {
  grid: number[];
  sizes: SlotSizeMap;
}

function copySizes(sizes: SlotSizeMap | undefined): SlotSizeMap {
  return { ...(sizes || {}) };
}

export function cardSizeDefinition(size: number | null | undefined): CardSizeDefinition {
  const normalized = size || CARD_SIZE_SINGLE;
  for (const definition of CARD_SIZE_DEFINITIONS) {
    if (definition.size === normalized) return definition;
  }
  return CARD_SIZE_SINGLE_DEFINITION;
}

export function sizeFromToken(token: string | null | undefined): number {
  const normalized = token || "";
  for (const definition of CARD_SIZE_DEFINITIONS) {
    if (definition.token === normalized) return definition.size;
  }
  return CARD_SIZE_SINGLE;
}

export function sizeToken(size: number | null | undefined): string {
  return cardSizeDefinition(size).token;
}

export function sizeRowSpan(size: number | null | undefined): number {
  return cardSizeDefinition(size).rowSpan;
}

export function sizeColSpan(size: number | null | undefined): number {
  return cardSizeDefinition(size).colSpan;
}

export function cardSizeClass(size: number | null | undefined): string {
  return cardSizeDefinition(size).className;
}

export function coveredCells(
  pos: number,
  size: number | null | undefined,
  _maxSlots: number,
  gridCols: number,
  includeOrigin: boolean,
): number[] {
  const cells: number[] = [];
  const rowSpan = sizeRowSpan(size);
  const colSpan = sizeColSpan(size);
  for (let r = 0; r < rowSpan; r += 1) {
    for (let c = 0; c < colSpan; c += 1) {
      if (!includeOrigin && r === 0 && c === 0) continue;
      cells.push(pos + r * gridCols + c);
    }
  }
  return cells;
}

export function sizeFitsAt(
  pos: number,
  size: number | null | undefined,
  maxSlots: number,
  gridCols: number,
): boolean {
  if (pos < 0 || pos >= maxSlots || gridCols <= 0) return false;
  const col = pos % gridCols;
  const row = Math.floor(pos / gridCols);
  const rows = Math.ceil(maxSlots / gridCols);
  return col + sizeColSpan(size) <= gridCols &&
    row + sizeRowSpan(size) <= rows &&
    pos + (sizeRowSpan(size) - 1) * gridCols + sizeColSpan(size) - 1 < maxSlots;
}

export function markSpannedCells(
  grid: number[],
  pos: number,
  size: number | null | undefined,
  maxSlots: number,
  gridCols: number,
): void {
  const cells = coveredCells(pos, size, maxSlots, gridCols, false);
  for (const cell of cells) {
    if (cell >= 0 && cell < maxSlots) grid[cell] = -1;
  }
}

export function applySpans(
  grid: number[],
  sizes: SlotSizeMap,
  maxSlots: number,
  gridCols: number,
  maxCardId: number = maxSlots,
): void {
  let entries = grid.slice(0, maxSlots);
  const unavailablePositions: number[] = [];
  for (let i = 0; i < entries.length; i += 1) {
    if (entries[i]! > maxCardId) unavailablePositions.push(i);
  }
  const preservedEntries = unavailablePositions.length > 0
    ? grid.filter((slot) => slot > maxCardId)
    : [];
  const trailingCapacity = Math.max(0, grid.length - maxSlots);
  if (preservedEntries.length > trailingCapacity) return;
  if (unavailablePositions.length > 0) {
    const visibleEntries = entries.filter(
      (slot) => slot === -2 || (slot > 0 && slot <= maxCardId),
    );
    const trailingVisibleEntries = grid.slice(maxSlots).filter(
      (slot) => slot === -2 || (slot > 0 && slot <= maxCardId),
    );
    if (visibleEntries.length + trailingVisibleEntries.length > maxSlots) return;
    visibleEntries.push(...trailingVisibleEntries);
    entries = visibleEntries;
  }

  interface GridEntry {
    readonly slot: number;
    readonly originalPos: number;
    readonly size: number;
    readonly area: number;
    readonly candidates: number[];
  }
  const items: GridEntry[] = [];
  for (let i = 0; i < maxSlots; i += 1) {
    const slot = entries[i] ?? 0;
    if (!(slot > 0 && slot <= maxCardId || slot === -2)) continue;
    const size = sizes[String(slot)] || 1;
    const candidates: number[] = [];
    for (let offset = 0; offset < maxSlots; offset += 1) {
      const candidate = (i + offset) % maxSlots;
      if (sizeFitsAt(candidate, size, maxSlots, gridCols)) candidates.push(candidate);
    }
    items.push({
      slot,
      originalPos: i,
      size,
      area: sizeRowSpan(size) * sizeColSpan(size),
      candidates,
    });
  }
  const multiItems = items
    .filter((item) => item.size > 1)
    .sort((a, b) => a.candidates.length - b.candidates.length || b.area - a.area || a.originalPos - b.originalPos);
  let bestPenalty = Number.POSITIVE_INFINITY;
  let bestGrid: number[] | null = null;
  let bestDowngraded: Record<string, boolean> = {};

  const canPlace = (targetGrid: readonly number[], pos: number, itemSize: number): boolean => {
    if (targetGrid[pos] !== 0) return false;
    return coveredCells(pos, itemSize, maxSlots, gridCols, true).every((cell) => targetGrid[cell] === 0);
  };
  const place = (targetGrid: number[], item: GridEntry, pos: number): void => {
    targetGrid[pos] = item.slot;
    markSpannedCells(targetGrid, pos, item.size, maxSlots, gridCols);
  };
  const completeWithSingles = (
    targetGrid: number[],
    downgraded: Record<string, boolean>,
    penalty: number,
  ): boolean => {
    const singleItems = items.filter((item) => item.size <= 1 || downgraded[String(item.slot)]);
    if (targetGrid.filter((cell) => cell === 0).length < singleItems.length) return false;
    for (const item of singleItems) {
      let destination = targetGrid[item.originalPos] === 0 ? item.originalPos : -1;
      for (let offset = 0; destination < 0 && offset < maxSlots; offset += 1) {
        const candidate = (item.originalPos + offset) % maxSlots;
        if (targetGrid[candidate] === 0) destination = candidate;
      }
      if (destination < 0) return false;
      targetGrid[destination] = item.slot;
    }
    if (penalty < bestPenalty) {
      bestPenalty = penalty;
      bestGrid = targetGrid;
      bestDowngraded = { ...downgraded };
    }
    return penalty === 0;
  };
  const search = (
    index: number,
    targetGrid: number[],
    downgraded: Record<string, boolean>,
    penalty: number,
  ): boolean => {
    if (penalty >= bestPenalty) return false;
    if (index >= multiItems.length) return completeWithSingles(targetGrid, downgraded, penalty);
    const item = multiItems[index]!;
    for (const candidate of item.candidates) {
      if (!canPlace(targetGrid, candidate, item.size)) continue;
      const nextGrid = targetGrid.slice();
      place(nextGrid, item, candidate);
      if (search(index + 1, nextGrid, downgraded, penalty)) return true;
    }
    const slotKey = String(item.slot);
    downgraded[slotKey] = true;
    const foundExact = search(index + 1, targetGrid, downgraded, penalty + item.area - 1);
    delete downgraded[slotKey];
    return foundExact;
  };

  search(0, Array<number>(maxSlots).fill(0), {}, 0);
  const plannedGrid = bestGrid || Array<number>(maxSlots).fill(0);
  for (let i = 0; i < maxSlots; i += 1) grid[i] = plannedGrid[i] ?? 0;
  if (unavailablePositions.length > 0) {
    for (let i = maxSlots; i < grid.length; i += 1) {
      grid[i] = preservedEntries[i - maxSlots] ?? 0;
    }
  }
  for (const item of items) {
    if (item.size <= 1 || bestDowngraded[String(item.slot)]) delete sizes[String(item.slot)];
  }
}

export function parseGridOrder(
  order: string | null | undefined,
  maxSlots: number,
  gridCols: number,
  initialSizes?: SlotSizeMap,
  activeSlots: number = maxSlots,
): ParsedGridOrder {
  const grid = Array<number>(maxSlots).fill(0);
  const sizes = copySizes(initialSizes);
  if (!order || !order.trim()) return { grid, sizes };
  const parts = order.split(",");
  for (let i = 0; i < parts.length && i < maxSlots; i += 1) {
    const value = (parts[i] || "").trim();
    if (!value) continue;
    const last = value.charAt(value.length - 1);
    const parsedSize = sizeFromToken(last);
    const slot = parseInt(value, 10);
    if (slot >= 1 && slot <= maxSlots && !Number.isNaN(slot)) {
      grid[i] = slot;
      if (parsedSize > 1) sizes[String(slot)] = parsedSize;
    }
  }
  applySpans(grid, sizes, activeSlots, gridCols);
  return { grid, sizes };
}

export function serializeGridOrder(grid: readonly number[], sizes: SlotSizeMap): string {
  let last = -1;
  for (let i = grid.length - 1; i >= 0; i -= 1) {
    if ((grid[i] ?? 0) > 0) {
      last = i;
      break;
    }
  }
  if (last < 0) return "";
  return grid.slice(0, last + 1).map((slot) => {
    if (slot <= 0) return "";
    return String(slot) + sizeToken(sizes[String(slot)]);
  }).join(",");
}

export function clearSpans(grid: number[], maxSlots: number): void {
  for (let i = 0; i < maxSlots; i += 1) {
    if (grid[i] === -1) grid[i] = 0;
  }
}
