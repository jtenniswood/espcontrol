import manifest from "../../devices/manifest.json";
import { parseRawButtonConfig } from "../../src/webserver/model/card";
import { CARD_SIZE_DEFINITIONS, coveredCells, parseGridOrder, serializeGridOrder, sizeToken } from "../../src/webserver/model/grid";
import { canPlaceSlotAt, placeSlotAt } from "../../src/webserver/features/preview_grid";
import type { PanelConfigDocument } from "../../src/webserver/model/panel_config";

interface Profile {
  slots: number;
  layout: { cols: number };
  rotation?: { enabled: boolean; default?: string };
  web: { screen: { aspect: string }; portrait?: { cols: number; slots?: number } };
}

const profiles: Record<string, Profile> = manifest.devices;

export function inspectLayout(document: PanelConfigDocument) {
  const profile = profiles[document.deviceProfile];
  if (!profile) throw new Error("This display profile is unavailable in this version of the connector.");
  const rotation = document.settings.screen_rotation || profile.rotation?.default;
  const portrait = (rotation === "90" || rotation === "270") ? profile.web.portrait : undefined;
  const columns = portrait?.cols ?? profile.layout.cols;
  const cells = portrait?.slots ?? profile.slots;
  const tokens = (document.settings.button_order ?? "").split(",");
  const { grid, sizes } = parseGridOrder(tokens.slice(0, cells).join(","), 32, columns, {}, cells);
  const cards = grid.slice(0, cells).flatMap((slot, position) => {
    if (slot <= 0) return [];
    const card = parseRawButtonConfig(document.buttons[slot]);
    const privateCard = card.type === "wifi_qr" || card.type === "wifi_qr_card";
    const entityLabel = /^[a-z_]+\.[a-z0-9_]+$/.test(card.entity) ? card.entity : "";
    return [{
      slot, position: position + 1, size: sizes[slot] ?? 1,
      type: card.type || "switch",
      label: privateCard ? "Wi-Fi Sharing" : card.label || entityLabel || `Card ${slot}`,
    }];
  });
  return { columns, cells, grid, sizes, cards, tokens };
}

export type LayoutChange = { slot: number; position: number; size?: number | undefined };

export function planLayout(document: PanelConfigDocument, changes: LayoutChange[]) {
  const before = inspectLayout(document);
  // Decline malformed or overlapping saved layouts rather than normalize away cards.
  if (before.tokens.slice(0, before.cells).some((token, index) =>
    token.trim() && token.trim() !== `${before.grid[index]}${sizeToken(before.sizes[before.grid[index]!])}`) ||
    new Set(before.cards.map(card => card.slot)).size !== before.cards.length) {
    throw new Error("The saved home screen has conflicting placements. Review it in the panel editor first.");
  }
  const { grid, sizes } = before;
  for (const change of changes) {
    const card = before.cards.find(card => card.slot === change.slot);
    if (!card) throw new Error(`Card ${change.slot} is not on the home screen.`);
    if (!Number.isInteger(change.position) || change.position < 1 || change.position > before.cells) {
      throw new Error(`Choose a cell from 1 to ${before.cells}.`);
    }
    const currentSize = sizes[change.slot] ?? 1;
    const size = change.size ?? currentSize;
    if (change.size !== undefined && (!Number.isInteger(size) || size < 1 || size > 7)) {
      throw new Error("Choose a size from 1 to 7.");
    }
    if (size !== currentSize && ["wifi_qr", "wifi_qr_card"].includes(card.type)) {
      throw new Error("Resize Wi-Fi Sharing from the panel editor.");
    }
    const oldPosition = grid.indexOf(change.slot);
    for (const cell of coveredCells(oldPosition, currentSize, before.cells, before.columns, true)) grid[cell] = 0;
    const position = change.position - 1;
    if (!canPlaceSlotAt(grid, position, size, before.cells, before.columns)) {
      throw new Error(`Card ${change.slot} does not fit in cell ${change.position}. Clear the destination first.`);
    }
    placeSlotAt(grid, change.slot, position, size, before.columns);
    sizes[change.slot] = size;
  }
  const visibleOrder = serializeGridOrder(grid, sizes);
  const inactive = before.tokens.slice(before.cells);
  const active = visibleOrder.split(",");
  while (inactive.length && active.length < before.cells) active.push("");
  const order = inactive.length ? [...active, ...inactive].join(",") : visibleOrder;
  if (order === (document.settings.button_order ?? "")) throw new Error("The draft has no changes.");
  return { ...document, settings: { ...document.settings, button_order: order } };
}

export function layoutForReview(document: PanelConfigDocument) {
  const { columns, cells, cards } = inspectLayout(document);
  return { columns, cells, cards, sizes: CARD_SIZE_DEFINITIONS.slice(0, 7).map(({ size, rowSpan, colSpan }) =>
    ({ size, rows: rowSpan, columns: colSpan })) };
}
