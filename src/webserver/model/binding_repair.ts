import { decodeConfigField, encodeConfigField } from "./config_primitives";
import { decodeNativeV2, encodeNativeV2, NativeV2Kind as K, type NativeV2Record } from "./panel_config_v2";

interface BindingRepair {
  generation: number;
  page: number;
  card: number;
  slot: number;
  field: "entity" | "sensor";
  entity_id: string;
  replacement: string;
  mac_suffix: string | null;
}

const entityId = /^[a-z0-9_]+\.[a-z0-9_]+$/;
const staleMessage = "The saved binding changed. Run Check panel bindings again in Home Assistant.";

export function parseBindingRepair(fragment: string): BindingRepair {
  const invalid = "This binding repair link is invalid. Create a new link in Home Assistant.";
  try {
    if (!fragment || fragment.length > 4096) throw new Error(invalid);
    const data = JSON.parse(fragment);
    const inRange = (value: unknown, min: number, max: number) =>
      typeof value === "number" && Number.isInteger(value) && value >= min && value <= max;
    if (data?.version !== 1 || !inRange(data.generation, 0, 0xffffffff) ||
        !inRange(data.page, 0, 65534) || !inRange(data.card, 1, 65534) || !inRange(data.slot, 1, 65534) ||
        (data.field !== "entity" && data.field !== "sensor") ||
        typeof data.entity_id !== "string" || typeof data.replacement !== "string" ||
        !entityId.test(data.entity_id) || !entityId.test(data.replacement) ||
        data.entity_id === data.replacement || data.entity_id.split(".")[0] !== data.replacement.split(".")[0] ||
        (data.mac_suffix !== null && (typeof data.mac_suffix !== "string" || !/^[a-f0-9]{4}$/i.test(data.mac_suffix)))) {
      throw new Error(invalid);
    }
    return data as BindingRepair;
  } catch {
    throw new Error(invalid);
  }
}

export function planBindingRepair(source: Uint8Array, repair: BindingRepair) {
  const original = decodeNativeV2(source);
  const records: NativeV2Record[] = [...original];
  const get = (kind: K, id: number) => original.find((r) => r.kind === kind && r.id === id);
  const string = (id: number) => get(K.String, id)?.text ?? "";
  const field = repair.field === "sensor" ? 4 : 0;
  const page = get(K.Page, repair.page);
  const card = get(K.Card, repair.card);
  const oldEntity = card && get(K.Entity, card.fields[field]!);
  if (!page || !card || card.first !== repair.page || card.second !== repair.slot ||
      !oldEntity || string(oldEntity.first) !== repair.entity_id) {
    throw new Error(staleMessage);
  }

  const intern = (kind: K.String | K.Entity, data: { text: string } | { first: number }) => {
    const group = records.filter((r) => r.kind === kind);
    const entry = group.find((r) => "text" in data ? r.text === data.text : r.first === data.first);
    if (entry) return entry.id!;
    const ids = new Set(group.map((r) => r.id));
    let id = 1;
    while (ids.has(id)) ++id;
    if (id >= 65535) throw new Error("The panel configuration has no room for another binding.");
    records.push({ kind, id, ...data });
    return id;
  };
  let rawSource = card.rawSource;
  if (card.flags === 1) {
    // The firmware verifies the raw representation when it mirrors the saved layout.
    const raw = string(rawSource);
    const child = repair.page !== 0;
    const compact = child ? page.flags === 1 : raw.startsWith("~");
    const prefix = !child && compact ? "~" : "";
    const separator = compact ? "," : child ? ":" : ";";
    const parts = raw.slice(prefix.length).split(separator);
    const index = child && compact ? field + 1 : field;
    if ((compact ? decodeConfigField(parts[index]) : parts[index]) !== repair.entity_id) {
      throw new Error(staleMessage);
    }
    parts[index] = compact ? encodeConfigField(repair.replacement) : repair.replacement;
    rawSource = intern(K.String, { text: prefix + parts.join(separator) });
  }
  const fields = [...card.fields];
  fields[field] = intern(K.Entity, { first: intern(K.String, { text: repair.replacement }) });
  records[records.indexOf(card)] = { ...card, rawSource, fields };

  // Remove only the dictionary entries made redundant by this edit. Flat
  // firmware compares dictionary counts during its lossless fallback.
  if (!records.some((r) => r.kind === K.Card &&
      (r.fields?.[0] === oldEntity.id || r.fields?.[4] === oldEntity.id))) {
    records.splice(records.indexOf(oldEntity), 1);
  }
  const kept = records.filter((r) => {
    if (r.kind !== K.String || (r.id !== oldEntity.first && r.id !== card.rawSource)) return true;
    return records.some((ref) => {
      if (ref.kind === K.Entity) return ref.first === r.id;
      if (ref.kind === K.Setting) return ref.id === r.id || ref.first === r.id;
      if (ref.kind === K.Page) return ref.third === r.id;
      return ref.kind === K.Card && (ref.rawSource === r.id ||
        ref.fields?.some((id, i) => i !== 0 && i !== 4 && id === r.id));
    });
  });

  const path = [string(card.fields[1]!) || `Card ${repair.slot}`];
  for (let parent = page; parent.id; parent = get(K.Page, parent.first)!) {
    const folder = get(K.Card, parent.second)!;
    path.unshift(string(folder.fields[1]!) || `Folder ${folder.second}`);
  }
  path.unshift("Home");
  return { path: path.join(" → "), bytes: encodeNativeV2(kept) };
}
