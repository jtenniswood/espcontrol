import { mapChildTapKeys, newTapKey, tapKey, withTapKey } from "./card_identity";
import type { CardConfig } from "../contracts/types";
import { cardContractSubpageTypeFromCode } from "../generated/card_contract";
import { decodeConfigField } from "./config_primitives";

// Trigger cards have no Home Assistant entity. Store their opaque key in the
// existing entity field so both saved layout formats and backups preserve it.
export function triggerCardId(value: string): string {
  return /^trigger_[0-9a-f]{32}$/.test(value) ? value : "";
}

export function newTriggerCardId(): string {
  const bytes = globalThis.crypto.getRandomValues(new Uint8Array(16));
  return "trigger_" + Array.from(bytes, byte => byte.toString(16).padStart(2, "0")).join("");
}

/** Old cards may remain label-only until the owner assigns an ID. */
export function rekeyTriggerCard<T extends Pick<CardConfig, "type" | "entity"> & { options?: string }>(card: T): T {
  if (card.options && tapKey(card.options)) card = { ...card, options: withTapKey(card.options, newTapKey()) };
  return card.type === "push" && triggerCardId(card.entity)
    ? { ...card, entity: newTriggerCardId() }
    : card;
}

/** Rekey descendants without changing sibling tokens, page order or spelling. */
export function rekeySubpageTriggers(raw: string): string {
  raw = mapChildTapKeys(raw, card => tapKey(card.options) ? newTapKey() : "");
  const compact = raw.startsWith("~");
  const delimiter = compact ? "," : ":";
  return raw.split("|").map((token, index) => {
    if (index === 0) return token;
    const fields = token.split(delimiter);
    const type = compact ? cardContractSubpageTypeFromCode(fields[0] ?? "") : fields[6];
    const entityIndex = compact ? 1 : 0;
    const value = fields[entityIndex] ?? "";
    if (type !== "push" || !triggerCardId(compact ? decodeConfigField(value) : value)) return token;
    fields[entityIndex] = newTriggerCardId();
    return fields.join(delimiter);
  }).join("|");
}
