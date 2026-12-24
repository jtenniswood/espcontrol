import type { CardConfig } from "../contracts/types";
import { cardContractSubpageTypeFromCode } from "../generated/card_contract";
import { configOptionValue, decodeConfigField, encodeConfigField, setConfigOptionValue } from "./config_primitives";
import type { PanelConfigDocument } from "./panel_config";

export const TAP_SETTING = "card_tap_events";
export function tapsEnabled(doc?: PanelConfigDocument | null): boolean {
  return doc?.settings[TAP_SETTING] === "1";
}

// Keep this list aligned with tap_card_type in card_tap_event.h. In particular,
// viewing a forecast, image or QR code is not a control action.
const controls = new Set([
  "action", "alarm", "alarm_action", "climate", "climate_control", "cover", "fan_control",
  "fan_direction", "fan_oscillate", "fan_preset", "fan_switch", "fan_speed", "garage", "gate",
  "gpio_relay", "internal", "light_brightness", "light_control", "light_switch", "local", "lock",
  "option_select", "push", "screen_lock", "screensaver", "subpage", "timer", "webhook",
]);
export function interactiveCard(card: Partial<CardConfig>): boolean {
  const { type, sensor, entity, precision } = card;
  if (!type) return !!entity;
  if (type === "slider") return /^(light|fan|cover)\./.test(entity || "");
  if (type === "vacuum" || type === "lawn_mower") return sensor !== "status";
  if (type === "media") return sensor === "now_playing" ? precision === "play_pause" :
    sensor !== "position" && sensor !== "cover_art";
  return controls.has(type);
}

export function tapKey(options: unknown): string {
  const id = configOptionValue(options, "tid");
  return /^[0-9a-f]{16}$/.test(id) ? id : "";
}

export function newTapKey(): string {
  return Array.from(crypto.getRandomValues(new Uint8Array(8)), b => b.toString(16).padStart(2, "0")).join("");
}

export function withTapKey(options: string, key: string): string {
  if (!key && !options?.includes("tid=")) return options;
  return setConfigOptionValue(options, "tid", key);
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
export function prepareTapIds(doc: PanelConfigDocument): PanelConfigDocument {
  if (!tapsEnabled(doc)) return doc;
  const seen = new Set<string>();
  function assign(card: Partial<CardConfig>) {
    if (!interactiveCard(card)) return "";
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
