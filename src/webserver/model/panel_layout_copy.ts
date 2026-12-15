import { findPlacementCell, placeSlotAt } from "../features/preview_grid";
import type { CardConfig } from "../contracts/types";
import { CARD_CONTRACT_SUBPAGE_TYPES_BY_CODE } from "../generated/card_contract";
import { validateBackupEnvelope } from "./backup";
import { parseRawButtonConfig } from "./card";
import { cardSizeDefinition, serializeGridOrder, sizeFromToken, type SlotSizeMap } from "./grid";
import { decodeNativeConfigBackupPayload, decodeNativeConfigDocument } from "./native_config_backup";
import { childPageKey, pageDepth, pageOwnerSlot, parentPageKey } from "./page_keys";
import type { PanelConfigDocument } from "./panel_config";
import { panelPageDocumentDepth } from "./panel_config_conversion";
import { isBackOrderToken, parseBackOrderToken, parseRawSubpageConfig, serializeSubpageGrid } from "./subpage";

interface CopyTarget {
  slots: number;
  cells: number;
  columns: number;
  navigationDepth: number;
  maxValueBytes: number;
  supports(card: CardConfig): boolean;
}

export interface LayoutCopyPlan {
  document: PanelConfigDocument;
  blocked: string[];
  references: string[];
  sourceProfile: string;
  pages: { path: string; cards: string[] }[];
}

export function readLayoutCopyBackup(data: unknown): PanelConfigDocument {
  const backup = validateBackupEnvelope(data);
  if (!backup.native_config) {
    throw new Error("Layout copy requires a backup with a native layout. Export a new backup from the source panel.");
  }
  return decodeNativeConfigDocument(decodeNativeConfigBackupPayload(backup.native_config));
}

export function planPanelLayoutCopy(source: PanelConfigDocument, destination: PanelConfigDocument,
                                    target: CopyTarget): LayoutCopyPlan {
  const document: PanelConfigDocument = { deviceProfile: destination.deviceProfile, buttons: {}, subpages: {},
    settings: { ...destination.settings, button_order: "" } };
  const pages: LayoutCopyPlan["pages"] = [];
  const blocked: string[] = [];
  const references = new Set<string>();
  const paths = new Map<number, string>([[0, "Home"]]);
  const rootSlots = new Map<number, number>();
  const byteLength = (value: string) => new TextEncoder().encode(value).length;
  const entityId = /^[a-z0-9_]+\.[a-z0-9_]+$/;
  const subpageTypes: Readonly<Record<string, string>> = CARD_CONTRACT_SUBPAGE_TYPES_BY_CODE;

  if (panelPageDocumentDepth(source) > target.navigationDepth) {
    blocked.push("This panel's firmware does not support the backup's nested folders.");
  }

  const placePage = (path: string, sourceCards: Map<number, CardConfig>, sourceOrder: string[],
                     newSlot: (slot: number) => number, back?: { label: string; color?: string }) => {
    const positionBySlot = new Map<number, number>();
    for (const raw of sourceOrder) {
      const { token } = parseBackOrderToken(raw);
      if (!token || token === "0") continue;
      const slot = back && isBackOrderToken(token) ? -2 : Number.parseInt(token, 10);
      if ((slot !== -2 && !sourceCards.has(slot)) || positionBySlot.has(slot)) {
        blocked.push(`${path} has an invalid or duplicate saved card position.`);
        continue;
      }
      positionBySlot.set(slot, sizeFromToken(token.at(-1) ?? ""));
    }
    if (back && !positionBySlot.has(-2)) {
      const ordered = [...positionBySlot];
      positionBySlot.clear();
      positionBySlot.set(-2, 1);
      for (const [slot, size] of ordered) positionBySlot.set(slot, size);
    }
    for (const slot of sourceCards.keys()) {
      if (!positionBySlot.has(slot)) positionBySlot.set(slot, 1);
    }
    const grid = Array<number>(target.cells).fill(0);
    const sizes: SlotSizeMap = {};
    const preview = { path, cards: [] as string[] };
    pages.push(preview);
    for (const [slot, size] of positionBySlot) {
      const card = sourceCards.get(slot);
      const label = slot === -2 ? back!.label : card?.label || `Card ${slot}`;
      if (card) {
        if (!target.supports(card)) blocked.push(`${path} → ${label} uses an unsupported card type (${card.type}).`);
        for (const id of [card.entity, card.sensor]) {
          if (entityId.test(id)) references.add(id);
        }
      }
      const mapped = slot === -2 ? -2 : newSlot(slot);
      const cell = findPlacementCell(grid, 0, size, target.cells, target.columns);
      if (cell < 0 || mapped === 0) {
        blocked.push(`${path} → ${label} does not fit the ${target.cells}-cell screen at its saved size.`);
        continue;
      }
      placeSlotAt(grid, mapped, cell, size, target.columns);
      sizes[mapped] = size;
      const { colSpan, rowSpan } = cardSizeDefinition(size);
      preview.cards.push(`${label} · cell ${cell + 1} · ${colSpan} × ${rowSpan}`);
    }
    return { grid, sizes };
  };

  const rootCards = new Map(Object.entries(source.buttons).filter(([, raw]) => raw !== "")
    .map(([slot, raw]) => [Number(slot), parseRawButtonConfig(raw)]));
  const root = placePage("Home", rootCards, (source.settings.button_order ?? "").split(","), (slot) => {
    const next = rootSlots.size + 1;
    rootSlots.set(slot, next);
    if (next > target.slots) return 0;
    document.buttons[next] = source.buttons[slot]!;
    return next;
  });
  document.settings.button_order = serializeGridOrder(root.grid, root.sizes);
  if (!rootCards.size) blocked.push("The backup has no home-screen cards to copy.");

  for (const [key, raw] of Object.entries(source.subpages)) {
    const slot = Number(key);
    const depth = pageDepth(slot);
    const parent = parentPageKey(slot);
    const owner = pageOwnerSlot(slot);
    const rootSlot = rootSlots.get(depth === 1 ? slot : parent);
    if (!rootSlot || rootSlot > target.slots) continue;
    const ownerCard = depth === 1 ? rootCards.get(owner) : parseRawSubpageConfig(source.subpages[parent],
      (code) => subpageTypes[code] ?? code).buttons[owner - 1];
    const path = `${paths.get(parent) ?? "Home"} → ${ownerCard?.label || `Folder ${owner}`}`;
    paths.set(slot, path);
    const parsed = parseRawSubpageConfig(raw, (code) => subpageTypes[code] ?? code);
    const cards = new Map(parsed.buttons.map((card, index) => [index + 1, card]));
    const { grid, sizes } = placePage(path, cards, parsed.order, (card) => card, {
      label: parsed.backLabel, ...(parsed.backColor ? { color: parsed.backColor } : {}),
    });
    const compact = raw.startsWith("~");
    // The child slot IDs refer to the original token order, so only replace the grid header.
    const marker = raw.indexOf("|");
    const children = marker < 0 ? "" : raw.slice(marker);
    const order = serializeSubpageGrid(grid, sizes, parsed.backLabel, parsed.backColor).join(",");
    document.subpages[depth === 1 ? rootSlot : childPageKey(rootSlot, owner)] = (compact ? "~" : "") + order + children;
  }
  if ([...Object.values(document.buttons), ...Object.values(document.subpages)]
    .some((value) => byteLength(value) > target.maxValueBytes)) {
    blocked.push("At least one card or folder exceeds the destination firmware's record size limit.");
  }
  return { document, blocked, references: [...references].sort(), sourceProfile: source.deviceProfile, pages };
}
