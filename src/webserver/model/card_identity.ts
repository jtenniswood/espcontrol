import type { CardConfig } from "../contracts/types";
import { cardContractSubpageTypeFromCode } from "../generated/card_contract";
import { configOptionValue, decodeConfigField, encodeConfigField, setConfigOptionValue } from "./config_primitives";
import type { PanelConfigDocument } from "./panel_config";

// Share the compact tid field with outgoing card tap events. Receiving a
// message never depends on that setting.
export function supportsMessage(card: Partial<CardConfig>): boolean {
  const { type, sensor, precision, options } = card;
  if (!type) return !!card.entity;
  if (["clock", "timezone", "calendar", "flights", "weather_forecast", "screen_lock",
       "wifi_qr_card", "spacer", "empty", "back", "screensaver"].includes(type)) return false;
  if (type === "media") return sensor !== "now_playing" && sensor !== "cover_art";
  if (type === "weather") return !["today", "tomorrow", "daily"].includes(precision || "") &&
    !(precision === "rainfall" && configOptionValue(options, "rainfall_source") === "forecast");
  return true;
}

export function messageAction(hostname: string, key: string, label = ""): string {
  const alias = label ? "alias: " + JSON.stringify(hostname + " / " + label) + "\n" : "";
  return `${alias}action: esphome.${hostname.replace(/-/g, "_")}_set_card_sublabel
data:
  card_id: card_${key}
  message: "Turning off in 5 min"
  duration: 30`;
}

export function tapKey(options: unknown): string {
  const id = configOptionValue(options, "tid");
  return /^[0-9a-f]{16}$/.test(id) ? id : "";
}

export function newTapKey(): string {
  return Array.from(crypto.getRandomValues(new Uint8Array(8)), b => b.toString(16).padStart(2, "0")).join("");
}

export function withTapKey(options: string, key: string): string {
  return key || options?.includes("tid=") ? setConfigOptionValue(options, "tid", key) : options;
}

// Change only the options field. Preserve legacy delimiters, compact type codes,
// escaped payloads, page order and unknown fields byte-for-byte.
function mapCard(raw: string, child: boolean, compact: boolean, keyFor: (card: Partial<CardConfig>) => string): string {
  if (!raw) return raw;
  const separator = compact ? "," : child ? ":" : ";";
  const prefix = compact && !child ? "~" : "";
  const fields = raw.slice(prefix.length).split(separator);
  const read = (i: number) => compact ? decodeConfigField(fields[i]) : fields[i] || "";
  const coded = compact && child;
  const card = { type: coded ? cardContractSubpageTypeFromCode(read(0)) : read(6),
    entity: read(coded ? 1 : 0), sensor: read(coded ? 5 : 4), precision: read(7), options: read(8) };
  const key = keyFor(card);
  if (!key || key === tapKey(card.options)) return raw;
  const options = withTapKey(card.options, key);
  fields[8] = compact ? encodeConfigField(options) : options;
  return prefix + fields.join(separator);
}

export function mapChildTapKeys(raw: string, keyFor: (card: Partial<CardConfig>) => string): string {
  return raw.split("|").map((token, i) => i ? mapCard(token, true, raw.startsWith("~"), keyFor) : token).join("|");
}

// Run on the complete candidate, including backups and nested pages, before
// size checks and the atomic save. Never assign IDs by slot or entity.
export function prepareCardIds(doc: PanelConfigDocument): PanelConfigDocument {
  const seen = new Set<string>();
  function assign(card: Partial<CardConfig>) {
    if (!supportsMessage(card) && !tapKey(card.options)) return "";
    let key = tapKey(card.options);
    while (!key || seen.has(key)) key = newTapKey();
    seen.add(key);
    return key;
  }
  const buttons = { ...doc.buttons }, subpages = { ...doc.subpages };
  for (const [slot, raw] of Object.entries(buttons)) buttons[+slot] = mapCard(raw, false, raw.startsWith("~"), assign);
  for (const [slot, raw] of Object.entries(subpages)) subpages[+slot] = mapChildTapKeys(raw, assign);
  return { ...doc, buttons, subpages };
}

// A save may migrate sibling cards. Mirror only their keys, leaving pending
// edits alone, so a subsequent subpage save cannot regenerate those IDs.
export function syncCardIds(doc: PanelConfigDocument, buttons: CardConfig[],
    pages: Record<string, { buttons: CardConfig[] }>): void {
  function sync(current: CardConfig | undefined, saved: Partial<CardConfig>) {
    const key = tapKey(saved.options);
    if (current && key && !tapKey(current.options) && current.entity === saved.entity && current.type === saved.type)
      current.options = withTapKey(current.options, key);
    return "";
  }
  for (const [slot, raw] of Object.entries(doc.buttons))
    mapCard(raw, false, raw.startsWith("~"), card => sync(buttons[+slot - 1], card));
  for (const [page, raw] of Object.entries(doc.subpages)) {
    const children = pages[page]?.buttons;
    if (!children) continue;
    raw.split("|").slice(1).forEach((token, i) =>
      mapCard(token, true, raw.startsWith("~"), card => sync(children[i], card)));
  }
}
