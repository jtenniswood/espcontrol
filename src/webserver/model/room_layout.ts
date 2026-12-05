import type { CardConfig } from "../contracts/types";
import { cloneCardConfig } from "./card";
import type { HomeAssistantEntityRecord } from "./entity_catalog";
import { parseGridOrder } from "./grid";
import type { PanelConfigDocument } from "./panel_config";
import { planPageCardPaste, type PageTransferLayout } from "./page_card_transfer";

export const ROOM_CARD_TYPES = {
  light: "light_control",
  climate: "climate_control",
  fan: "fan_control",
  sensor: "sensor",
} as const;
export type RoomCardDomain = keyof typeof ROOM_CARD_TYPES;

const shortLabel = (value: string) => Array.from(value.replace(/[\r\n]/g, " ")).slice(0, 40).join("");
const transfer = (button: CardConfig) => ({ button, size: 1, subtree: null });

export function suggestRoomCards(
  area: string, records: readonly HomeAssistantEntityRecord[], limit: number,
  prepare: (card: CardConfig) => CardConfig | null,
): CardConfig[] {
  const seen = new Set<string>();
  const byType = new Map<string, CardConfig[]>();
  for (const record of records) {
    const domain = record.entity_id.split(".")[0];
    if (!domain || !Object.hasOwn(ROOM_CARD_TYPES, domain) || record.domain !== domain ||
        !/^[a-z0-9_]+\.[a-z0-9_]+$/.test(record.entity_id) || record.area_name !== area ||
        record.available !== true || record.hidden || record.disabled || seen.has(record.entity_id)) continue;
    const type = ROOM_CARD_TYPES[domain as RoomCardDomain];
    const card = prepare(cloneCardConfig({
      type, entity: record.entity_id, label: shortLabel(record.name || record.entity_id),
    }));
    if (!card) continue;
    seen.add(record.entity_id);
    const choices = byType.get(type) ?? [];
    choices.push(card);
    byType.set(type, choices);
  }

  const suggested: CardConfig[] = [];
  // Draw a card from each compatible group before adding more from a busy domain.
  const groups = Object.values(ROOM_CARD_TYPES).map(type => byType.get(type) ?? []);
  for (let index = 0; index < limit; index += 1) {
    for (const group of groups) {
      const card = group[index];
      if (card) suggested.push(card);
      if (suggested.length === limit) return suggested;
    }
  }
  return suggested;
}

export function planRoomLayout(
  document: PanelConfigDocument, layout: PageTransferLayout, homeCell: number,
  area: string, cards: readonly CardConfig[], maxValueBytes: number,
): PanelConfigDocument {
  const folder = planPageCardPaste(document, 0, homeCell, [
    transfer(cloneCardConfig({ type: "subpage", label: shortLabel(area) })),
  ], layout);
  const folderSlot = folder.slots[0]!;
  const { grid } = parseGridOrder(folder.document.settings.button_order, 32, layout.columns, {}, layout.slots);
  if (grid[homeCell] !== folderSlot) throw new Error("This cell is no longer empty. Close the preview and choose an empty cell.");
  // The existing placement planner reserves the Back card and any dormant data.
  const plan = planPageCardPaste(folder.document, folderSlot, 0, cards.map(transfer), layout).document;
  const encoder = new TextEncoder();
  for (const value of [plan.buttons[folderSlot]!, plan.settings.button_order!, plan.subpages[folderSlot]!]) {
    if (encoder.encode(value).length > maxValueBytes) throw new Error("These cards exceed the room folder's storage limit. Clear some cards and try again.");
  }
  return plan;
}
