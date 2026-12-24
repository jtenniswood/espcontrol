import {
  GENERATED_DOMAIN_ICONS,
  GENERATED_ICON_EXCEPTIONS,
  GENERATED_HIDDEN_ICON_NAMES,
  GENERATED_ICON_NAMES,
} from "../generated/icons";

export const hiddenIconNames: ReadonlySet<string> = new Set(GENERATED_HIDDEN_ICON_NAMES);
export const iconOptions: readonly string[] = ["Auto", "None", ...GENERATED_ICON_NAMES.filter(
  (name) => !hiddenIconNames.has(name),
).sort()];
export const domainIcons: Readonly<Record<string, string>> = GENERATED_DOMAIN_ICONS;

export function uniqueOptions(options?: unknown[]): string[] {
  const output: string[] = [];
  for (const option of options || []) {
    const value = String(option);
    if (output.indexOf(value) < 0) output.push(value);
  }
  return output;
}

export function setSelectValue(
  select: HTMLSelectElement | null | undefined,
  value: unknown,
  label?: unknown,
): void {
  if (!select) return;
  const normalized = String(value);
  const found = Array.from(select.options).some((option) => option.value === normalized);
  if (!found) {
    const option = select.ownerDocument.createElement("option");
    option.value = normalized;
    option.textContent = label == null ? normalized : String(label);
    select.appendChild(option);
  }
  select.value = normalized;
}

export function escHtml(value: unknown): string {
  return String(value).replace(/&/g, "&amp;").replace(/</g, "&lt;")
    .replace(/>/g, "&gt;").replace(/"/g, "&quot;");
}

export function escAttr(value: unknown): string {
  return String(value == null ? "" : value).replace(/&/g, "&amp;").replace(/"/g, "&quot;")
    .replace(/</g, "&lt;").replace(/>/g, "&gt;");
}

// Custom icons are stored as "mdi:<hex codepoint>" (for example "mdi:F0F92").
// The firmware renders them directly once the glyph is added to the device
// font in the user's ESPHome YAML. Matches find_icon() in icons.h.
const CUSTOM_ICON_RE = /^mdi:([0-9A-Fa-f]{5,6})$/;

function isIconCodepoint(codepoint: number): boolean {
  // Material Design Icons only use the supplementary Private Use Areas.
  return codepoint >= 0xF0000 && codepoint <= 0x10FFFD;
}

export function customIconCodepoint(value: unknown): number | null {
  const match = CUSTOM_ICON_RE.exec(String(value || ""));
  if (!match || !match[1]) return null;
  const codepoint = parseInt(match[1], 16);
  return isIconCodepoint(codepoint) ? codepoint : null;
}

// Turn what someone typed in the icon picker ("F0F92", "mdi:F0F92",
// "\U000F0F92", "U+F0F92", "0xF0F92") into a saved custom icon value.
export function normalizeCustomIcon(input: unknown): string | null {
  const hex = String(input || "").trim()
    .replace(/^mdi:/i, "")
    .replace(/^(?:\\U0*|U\+|0x)/i, "");
  const codepoint = customIconCodepoint("mdi:" + hex);
  return codepoint === null ? null : "mdi:" + codepoint.toString(16).toUpperCase();
}

const customIconRules = new Set<string>();
let customIconStyle: HTMLStyleElement | null = null;

// The same Material Design Icons font the custom icon docs tell people to
// compile in through `extras`.
export const CUSTOM_ICON_FONT_URL =
  "https://cdn.jsdelivr.net/npm/@mdi/font@7.4.47/fonts/materialdesignicons-webfont.woff2";

// The bundled icon font only has the built-in icons, and CSS classes exist
// only for those. Add a class for each custom codepoint the first time it is
// shown so every existing preview renders it unchanged. The bundled font stays
// first, so a built-in codepoint looks the same as on the display; the browser
// only downloads the Material Design Icons font for glyphs the bundled font
// lacks, so pages without custom icons never fetch it.
function customIconSlug(codepoint: number): string {
  const hex = codepoint.toString(16);
  const slug = "custom-" + hex;
  if (!customIconRules.has(slug) && typeof document !== "undefined" && document.head) {
    if (!customIconStyle) {
      customIconStyle = document.createElement("style");
      customIconStyle.appendChild(document.createTextNode(
        "@font-face{font-family:'EspControl Custom Icons';src:url(" + CUSTOM_ICON_FONT_URL +
        ") format('woff2');font-weight:normal;font-style:normal;font-display:block}"));
      document.head.appendChild(customIconStyle);
    }
    customIconStyle.appendChild(document.createTextNode(
      ".mdi-" + slug + "::before{content:'\\" + hex +
      "';font-family:'EspControl Icons','EspControl Custom Icons'}"));
    customIconRules.add(slug);
  }
  return slug;
}

export function iconSlug(name: unknown): string {
  const value = String(name || "");
  const customCodepoint = customIconCodepoint(value);
  if (customCodepoint !== null) return customIconSlug(customCodepoint);
  // Malformed custom values show the cog, matching the firmware fallback.
  if (/^mdi:/i.test(value)) return "cog";
  return GENERATED_ICON_EXCEPTIONS[value] || value.toLowerCase().replace(/[^a-z0-9]/g, (character) =>
    character === " " ? "-" : "") || "cog";
}

export function mdiIcon(icon?: unknown, className?: string): HTMLSpanElement {
  const iconName = String(icon || "cog").trim();
  const span = document.createElement("span");
  span.className = className || "mdi";
  span.classList.add("mdi-" + (/^[a-z0-9]+(?:-[a-z0-9]+)*$/.test(iconName) ? iconName : iconSlug(iconName)));
  return span;
}

export function textSpan(text?: unknown, className?: string): HTMLSpanElement {
  const span = document.createElement("span");
  if (className) span.className = className;
  span.textContent = text == null ? "" : String(text);
  return span;
}

export function createTypePickerOption(option: { label: string; icon?: string; disabled?: boolean }): HTMLButtonElement {
  const button = document.createElement("button");
  button.type = "button";
  button.className = "sp-card-type-option";
  button.disabled = !!option.disabled;
  const icon = mdiIcon(option.icon || "card-outline", "sp-card-type-icon mdi");
  icon.setAttribute("aria-hidden", "true");
  button.append(icon, textSpan(option.label, "sp-card-type-title"));
  return button;
}

export function createReorderableToggleRow(
  doc: Document,
  { id, label: text, checked, available = true }: {
    id: string; label: string; checked: boolean; available?: boolean;
  },
) {
  const row = doc.createElement("div");
  row.className = "sp-light-tab-row";
  row.classList.toggle("sp-disabled", !available);
  row.draggable = available;

  const controls = doc.createElement("div");
  controls.className = "sp-light-tab-controls";
  function control(className: string, label: string) {
    const button = doc.createElement("button");
    button.type = "button";
    button.className = className;
    button.setAttribute("aria-label", label);
    return button;
  }
  const drag = control("sp-light-tab-drag mdi mdi-drag", "Drag " + text);
  drag.tabIndex = -1;
  const moveUp = control("sp-light-tab-move mdi mdi-chevron-up", "Move " + text + " up");
  const moveDown = control("sp-light-tab-move mdi mdi-chevron-down", "Move " + text + " down");
  moveUp.disabled = moveDown.disabled = !available;
  controls.append(drag, moveUp, moveDown);

  const label = doc.createElement("label");
  label.className = "sp-light-tab-label";
  label.htmlFor = id;
  label.textContent = text;
  const toggle = doc.createElement("label");
  toggle.className = "sp-toggle";
  const input = doc.createElement("input");
  input.type = "checkbox";
  input.id = id;
  input.checked = checked;
  input.disabled = !available;
  const track = doc.createElement("span");
  track.className = "sp-toggle-track";
  toggle.append(input, track);
  row.append(controls, label, toggle);
  return { row, drag, moveUp, moveDown, input };
}
