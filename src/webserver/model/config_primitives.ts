export function trimConfigFields(fields: string[]): string[] {
  while (fields.length > 1 && !fields[fields.length - 1]) fields.pop();
  return fields;
}

export function encodeConfigField(value: string | number | boolean | null | undefined): string {
  const text = String(value || "");
  if (!/[%,;|:]/.test(text)) return text;
  return text.replace(/[%,;|:]/g, (ch) => {
    const hex = ch.charCodeAt(0).toString(16).toUpperCase();
    return "%" + (hex.length < 2 ? "0" : "") + hex;
  });
}

export function decodeConfigField(value: string | number | boolean | null | undefined): string {
  const str = String(value || "");
  if (!str.includes("%")) return str;
  // Decode complete UTF-8 runs so multi-byte sequences such as %C2%B0 become °.
  return str.replace(/(%[0-9a-fA-F]{2})+/g, (run) => {
    try {
      return decodeURIComponent(run);
    } catch {
      return run;
    }
  });
}

export function legacyButtonConfigSafe(fields: readonly string[]): boolean {
  return fields.join(";").charAt(0) !== "~" && fields.every((field) => {
    return String(field || "").indexOf(";") < 0;
  });
}

// A card can read many flags and values while rendering. Match complete
// tokens in place so each lookup avoids allocating an array of all options.
function optionStart(text: string, key: string, flag: boolean): number {
  if (key.includes(",")) return -1;
  for (let start = 0; start <= text.length;) {
    const index = text.indexOf(key, start);
    if (index < 0) break;
    const end = index + key.length;
    if ((index === 0 || text[index - 1] === ",") && (!flag || end === text.length || text[end] === ",")) {
      return index;
    }
    start = index + 1;
  }
  return -1;
}

export function configOptionEnabled(options: unknown, name: string): boolean {
  return optionStart(String(options || ""), name, true) >= 0;
}

export function setConfigOption(options: unknown, name: string, enabled: boolean): string {
  const out: string[] = [];
  let found = false;
  for (const part of String(options || "").split(",")) {
    if (!part) continue;
    if (part === name) {
      found = true;
      if (enabled) out.push(part);
    } else if (out.indexOf(part) < 0) {
      out.push(part);
    }
  }
  if (enabled && !found) out.push(name);
  return out.join(",");
}

export function configOptionValue(options: unknown, name: string): string {
  const prefix = name + "=";
  const text = String(options || "");
  const index = optionStart(text, prefix, false);
  if (index < 0) return "";
  const start = index + prefix.length;
  const end = text.indexOf(",", start);
  return decodeConfigField(text.slice(start, end < 0 ? undefined : end));
}

export function setConfigOptionValue(options: unknown, name: string, value: unknown): string {
  const prefix = name + "=";
  const out: string[] = [];
  for (const part of String(options || "").split(",")) {
    if (!part || part.indexOf(prefix) === 0) continue;
    if (out.indexOf(part) < 0) out.push(part);
  }
  const text = String(value || "").trim();
  if (text) out.push(prefix + encodeConfigField(text));
  return out.join(",");
}

const CARD_COLOR_OPTIONS = ["card_on_color", "card_off_color", "card_active_color"] as const;

function normalizedColor(value: unknown): string {
  const hex = String(value || "").replace(/^#/, "").toUpperCase();
  return /^[0-9A-F]{6}$/.test(hex) ? hex : "";
}

export function cardActiveColorMode(options: unknown): "matching" | "theme" | "custom" {
  const mode = configOptionValue(options, "card_active_color");
  return mode === "theme" || mode === "custom" ? mode : "matching";
}

export function normalizedCardColorOptions(options: unknown): string {
  if (!String(options || "").includes("card_")) return "";
  const mode = cardActiveColorMode(options);
  const on = normalizedColor(configOptionValue(options, "card_on_color"));
  // Unmarked legacy active-only customisations still migrate to the card colour.
  const off = normalizedColor(configOptionValue(options, "card_off_color")) || (mode === "matching" ? on : "");
  const out = off ? ["card_off_color=" + off] : [];
  if (mode !== "matching") out.push("card_active_color=" + mode);
  if (mode === "custom" && on) out.push("card_on_color=" + on);
  return out.join(",");
}

export function withoutCardColorOptions(options: unknown): string {
  const text = String(options || "");
  if (!text.includes("card_") && !text.startsWith(",") && !text.endsWith(",") && !text.includes(",,")) return text;
  return text.split(",").filter((part) =>
    !CARD_COLOR_OPTIONS.some((name) => part.indexOf(name + "=") === 0),
  ).filter(Boolean).join(",");
}

export function preserveCardColorOptions(options: unknown, normalized: unknown): string {
  return [withoutCardColorOptions(normalized), normalizedCardColorOptions(options)].filter(Boolean).join(",");
}

export function setCardColor(options: unknown, value: unknown): string {
  const normalized = preserveCardColorOptions(options, options);
  return setConfigOptionValue(normalized, "card_off_color", normalizedColor(String(value || "").replace(/^#/, "").trim()));
}

export function setCardActiveColor(options: unknown, mode: "matching" | "theme" | "custom", color?: string): string {
  let out = preserveCardColorOptions(options, options);
  out = setConfigOptionValue(out, "card_active_color", mode === "matching" ? "" : mode);
  return setConfigOptionValue(out, "card_on_color", mode === "custom" ? normalizedColor(color) : "");
}

export function cardActiveColor(options: unknown, themeColor: string): string {
  const mode = cardActiveColorMode(options);
  if (mode === "custom") {
    const color = normalizedColor(configOptionValue(options, "card_on_color"));
    if (color) return color;
  }
  if (mode !== "theme") {
    const matching = activeCardColor(configOptionValue(options, "card_off_color"));
    if (matching) return matching;
  }
  return normalizedColor(themeColor) || "FF8C00";
}

export function activeCardColor(color: string): string {
  const hex = color.replace(/^#/, "");
  if (!/^[0-9A-F]{6}$/i.test(hex)) return "";
  const channels = [parseInt(hex.slice(0, 2), 16), parseInt(hex.slice(2, 4), 16), parseInt(hex.slice(4, 6), 16)] as const;
  // Match active_card_color in the firmware, including round-to-nearest channels.
  const pale = channels[0] * 299 + channels[1] * 587 + channels[2] * 114 >= 160000;
  return channels.map(channel => {
    const active = pale ? Math.floor((channel * 75 + 50) / 100)
      : channel + Math.floor(((255 - channel) * 40 + 50) / 100);
    return active.toString(16).padStart(2, "0").toUpperCase();
  }).join("");
}

export function lighterCardColor(color: string): string {
  const hex = color.replace(/^#/, "");
  if (!/^[0-9A-F]{6}$/i.test(hex)) return "";
  // Match lighter_card_color in the firmware, including round-to-nearest channels.
  return [0, 2, 4].map((offset) => {
    const channel = parseInt(hex.slice(offset, offset + 2), 16);
    const lighter = channel + Math.floor(((255 - channel) * 30 + 50) / 100);
    return ("0" + lighter.toString(16)).slice(-2).toUpperCase();
  }).join("");
}
