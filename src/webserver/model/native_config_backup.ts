import { createPanelConfigBackupPayload, decodePanelConfigBackupPayload, decodePanelConfig, encodePanelConfig,
  encodeBase64, decodeBase64, PanelConfigError, type PanelConfigBackupPayload, type PanelConfigDocument } from "./panel_config";
import { decodePanelPageDocument, encodePanelPageDocument } from "./panel_config_conversion";

import { decodeConfigField, encodeConfigField } from "./config_primitives";

const MAX_GRAPH_BYTES = 512 * 1024;
export function nativeConfigDocumentVersion(bytes: Uint8Array): 1 | 2 {
  if (bytes.length < 16) throw new PanelConfigError("Native backup document is incomplete");
  const version = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength).getUint16(4, true);
  if (version !== 1 && version !== 2) throw new PanelConfigError("Native backup document version is unsupported");
  return version;
}
export function decodeNativeConfigDocument(bytes: Uint8Array): PanelConfigDocument {
  if (nativeConfigDocumentVersion(bytes) === 1) return decodePanelConfig(bytes);
  if (bytes.length > MAX_GRAPH_BYTES) throw new PanelConfigError("Native backup exceeds the graph byte limit");
  return decodePanelPageDocument(bytes);
}
/** Preserve original bytes, including graph identities and record order. */
export function createNativeConfigBackupPayload(bytes: Uint8Array): PanelConfigBackupPayload {
  if (nativeConfigDocumentVersion(bytes) === 1) return createPanelConfigBackupPayload(bytes);
  const document = decodeNativeConfigDocument(bytes);
  return { document_version: 2, device_profile: document.deviceProfile, payload: encodeBase64(bytes) };
}
export function decodeNativeConfigBackupPayload(value: unknown): Uint8Array {
  if (!value || typeof value !== "object" || Array.isArray(value)) throw new PanelConfigError("Native backup section is invalid");
  const payload = value as Partial<PanelConfigBackupPayload>;
  if (payload.document_version === 1) return decodePanelConfigBackupPayload(value);
  if (payload.document_version !== 2 || typeof payload.device_profile !== "string" ||
      typeof payload.payload !== "string" || payload.payload.length > 4 * Math.ceil(MAX_GRAPH_BYTES / 3))
    throw new PanelConfigError("Native backup version, profile or byte limit is invalid");
  const bytes = decodeBase64(payload.payload);
  if (nativeConfigDocumentVersion(bytes) !== 2) throw new PanelConfigError("Native backup version does not match its document");
  const document = decodeNativeConfigDocument(bytes);
  if (document.deviceProfile !== payload.device_profile) throw new PanelConfigError("Native backup device profile does not match its document");
  return bytes;
}


/** Replace archived asset IDs in saved card options, including inactive and nested pages. */
export function remapNativeBackupCardImages(payload: PanelConfigBackupPayload,
    references: Readonly<Record<string, string>>): PanelConfigBackupPayload {
  if (!Object.entries(references).some(([id, target]) => id !== target)) return payload;
  const bytes = decodeNativeConfigBackupPayload(payload);
  const document = decodeNativeConfigDocument(bytes);
  let changed = false;
  function remap(raw: string, child: boolean, compact: boolean): string {
    const prefix = !child && compact ? "~" : "";
    const separator = compact ? "," : child ? ":" : ";";
    const fields = raw.slice(prefix.length).split(separator);
    if (!fields[8]) return raw;
    const options = compact ? decodeConfigField(fields[8]) : fields[8];
    const updated = options.split(",").map(option => {
      if (!option.startsWith("bg_image=")) return option;
      const id = option.slice("bg_image=".length);
      return Object.hasOwn(references, id) ? "bg_image=" + references[id] : option;
    }).join(",");
    if (updated === options) return raw;
    changed = true;
    fields[8] = compact ? encodeConfigField(updated) : updated;
    return prefix + fields.join(separator);
  }
  for (const slot of Object.keys(document.buttons)) {
    const raw = document.buttons[Number(slot)];
    document.buttons[Number(slot)] = remap(raw, false, raw.startsWith("~"));
  }
  for (const slot of Object.keys(document.subpages)) {
    const raw = document.subpages[Number(slot)];
    const [order, ...cards] = raw.split("|");
    document.subpages[Number(slot)] = [order, ...cards.map(card => remap(card, true, raw.startsWith("~")))].join("|");
  }
  if (!changed) return payload;
  return createNativeConfigBackupPayload(payload.document_version === 2
    ? encodePanelPageDocument(document) : encodePanelConfig(document));
}
