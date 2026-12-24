import { activeCardColor, lighterCardColor } from "../model/config_primitives";

export interface Point {
  readonly x: number;
  readonly y: number;
}

export interface Rect {
  readonly left: number;
  readonly top: number;
  readonly right: number;
  readonly bottom: number;
}

export interface PositionedRect extends Rect {
  readonly pos: number;
}

export interface MenuPosition {
  readonly x: number;
  readonly y: number;
}

export interface CardTypeDefinition {
  readonly key?: string;
  readonly label?: string | (() => string);
  readonly pickerKey?: string | null | (() => string | null);
  readonly allowInSubpage?: boolean | (() => boolean);
  readonly isAvailable?: ((context: { isSub: boolean }) => boolean) | null;
}

export interface CardPickerOption {
  readonly key: string;
  readonly label: string;
  readonly icon: string;
  readonly description: string;
  readonly disabled: boolean;
}

interface PickerDetails {
  readonly icon: string;
  readonly description: string;
}

const INFO_ONLY_CARD_TYPES = new Set([
  "power",
  "sensor",
  "calendar",
  "clock",
  "door_window",
  "flights",
  "image",
  "local_sensor",
  "presence",
  "timezone",
  "weather",
  "weather_forecast",
]);

const CARD_TYPE_PICKER_DETAILS: Readonly<Record<string, PickerDetails>> = {
  power: { icon: "transmission-tower", description: "Show Home power and open inferred Solar, Grid and Battery flows." },
  "": { icon: "toggle-switch", description: "Toggle lights, switches, helpers, or fans." },
  action: { icon: "flash", description: "Run a Home Assistant or local action." },
  alarm: { icon: "shield-home", description: "Control or trigger alarm panel actions." },
  calendar: { icon: "calendar-clock", description: "Show date, time, or world clock values." },
  climate: { icon: "thermostat", description: "Show climate status and temperature controls." },
  cover: { icon: "window-shutter", description: "Control blinds, curtains, or covers." },
  door_window: { icon: "door-open", description: "Show open or closed sensor state." },
  presence: { icon: "account", description: "Show person or presence status." },
  fan_speed: { icon: "fan", description: "Control fan speed, mode, or direction." },
  garage: { icon: "garage", description: "Show and control a garage door." },
  gate: { icon: "gate", description: "Show and control a gate." },
  image: { icon: "image", description: "Display an image card where supported." },
  wifi_qr: { icon: "wifi", description: "Share a Wifi network using a Connect Card or QR Card." },
  gpio_relay: { icon: "power-plug", description: "Control an external relay using a configured GPIO pin." },
  internal: { icon: "power-plug", description: "Control built-in device relays." },
  light_brightness: { icon: "lightbulb", description: "Configure light switch, brightness, or temperature controls." },
  lawn_mower: { icon: "robot-mower", description: "Show or control a robotic lawn mower." },
  local_sensor: { icon: "gauge", description: "Show a sensor value from this device." },
  lock: { icon: "lock", description: "Show and control a lock." },
  media: { icon: "speaker", description: "Control media playback or volume." },
  media_control: { icon: "music", description: "Open all media controls and volume in a modal." },
  push: { icon: "gesture-tap-button", description: "Fire a momentary button event." },
  sensor: { icon: "gauge", description: "Display sensor values or states." },
  slider: { icon: "tune-vertical", description: "Adjust a numeric or brightness value." },
  subpage: { icon: "view-grid-plus", description: "Open a nested page of cards." },
  webhook: { icon: "webhook", description: "Send a direct HTTP request." },
  vacuum: { icon: "robot-vacuum", description: "Show or control a vacuum cleaner." },
  weather: { icon: "weather-partly-cloudy", description: "Show weather or forecast data." },
};

const CARD_TYPE_PICKER_DEFAULTS: Readonly<Record<string, string>> = {
  climate: "climate_control",
  fan_speed: "fan_control",
  light_brightness: "light_control",
  media_control: "media",
};

function cardRelativeLuminance(background: string): number {
  const rgb = parseInt(background.replace(/^#/, ""), 16);
  // Match the firmware's fixed-point luminance calculation and light-background threshold.
  const linear = (channel: number) => {
    const value = channel / 255;
    return Math.round((value <= 0.04045 ? value / 12.92 : ((value + 0.055) / 1.055) ** 2.4) * 1000000);
  };
  const red = (rgb >> 16) & 255, green = (rgb >> 8) & 255, blue = rgb & 255;
  const luminance = Math.floor((linear(red) * 2126 + linear(green) * 7152 + linear(blue) * 722) / 10000);
  return luminance;
}

// Mirror power::accent when the selected colour is too close to the card.
export function powerPreviewColor(chosen: string, background: string): string {
  const bg = cardRelativeLuminance(background);
  const target = bg < 179000 ? 255 : 0;
  for (let n = 0; n < 10; ++n) {
    const color = [0, 2, 4].map(offset => {
      const channel = parseInt(chosen.slice(offset, offset + 2), 16);
      return Math.round((channel * (10 - n) + target * n) / 10).toString(16).padStart(2, "0");
    }).join("");
    const fg = cardRelativeLuminance(color);
    if ((Math.max(bg, fg) + 50000) * 2 >= (Math.min(bg, fg) + 50000) * 9) return "#" + color;
  }
  return target ? "#ffffff" : "#000000";
}

export function cardPreviewTextColor(background: string): string {
  // Prefer white on mid-tone card colours, matching the firmware's crossover.
  return cardRelativeLuminance(background) < 450000 ? "#FFFFFF" : "#212121";
}

export function cardSliderFillColor(background: string, selectedActiveColor = ""): string {
  const selected = selectedActiveColor.replace(/^#/, "").toUpperCase();
  if (/^[0-9A-F]{6}$/.test(selected)) return selected;
  const active = activeCardColor(background);
  if (!active) return "";
  const base = background.replace(/^#/, "").toUpperCase();
  const foreground = cardPreviewTextColor(background);
  const text = cardRelativeLuminance(foreground);
  const readable = (color: string) => {
    const fill = cardRelativeLuminance(color);
    return (Math.max(text, fill) + 50000) * 1000 >= (Math.min(text, fill) + 50000) * 4500;
  };
  if (active !== base && readable(active)) return active;
  for (let amount = 10; amount <= 100; amount += 10) {
    const shade = [0, 2, 4].map(offset => {
      const channel = parseInt(active.slice(offset, offset + 2), 16);
      const value = foreground === "#FFFFFF" ? Math.floor((channel * (100 - amount) + 50) / 100)
        : channel + Math.floor(((255 - channel) * amount + 50) / 100);
      return value.toString(16).padStart(2, "0").toUpperCase();
    }).join("");
    if (shade !== base && readable(shade)) return shade;
  }
  return active;
}

export function cardPatternHighlightColor(background: string): string {
  const hex = background.replace(/^#/, "").toUpperCase();
  if (!/^[0-9A-F]{6}$/.test(hex)) return "";
  const whiteText = cardPreviewTextColor(hex) === "#FFFFFF";
  return [0, 2, 4].map(offset => {
    const channel = parseInt(hex.slice(offset, offset + 2), 16);
    const shade = whiteText ? Math.floor(channel * 65 / 100)
      : channel + Math.floor((255 - channel) * 35 / 100);
    return shade.toString(16).padStart(2, "0").toUpperCase();
  }).join("");
}

export function applySliderPreviewTextContrast(card: HTMLElement, baseTextColor: string, fillColor: string): void {
  const fill = card.querySelector<HTMLElement>(".sp-slider-fill");
  if (!fill) return;
  const fillTextColor = cardPreviewTextColor(fillColor);
  if (fillTextColor === baseTextColor) return;
  const fromTop = card.classList.contains("sp-cover-preview");
  const fillBounds = fill.getBoundingClientRect();
  const edge = fromTop ? fillBounds.bottom : fillBounds.top;
  const topTextColor = fromTop ? fillTextColor : baseTextColor;
  const bottomTextColor = fromTop ? baseTextColor : fillTextColor;
  for (const label of card.querySelectorAll<HTMLElement>(".sp-btn-icon,.sp-btn-label,.sp-card-sublabel,.sp-sensor-badge,.sp-btn-label-row .mdi")) {
    const bounds = label.getBoundingClientRect();
    if (bounds.height <= 0) continue;
    const split = Math.max(0, Math.min(100, (edge - bounds.top) / bounds.height * 100));
    // A sharp text gradient follows the same boundary as the slider fill,
    // including when it crosses an icon or a wrapped label.
    label.style.backgroundImage = `linear-gradient(to bottom,${topTextColor} ${split}%,${bottomTextColor} ${split}%)`;
    label.style.backgroundClip = "text";
    label.style.color = "transparent";
  }
}

export function cardProgressColor(background: string): string {
  const hex = background.replace(/^#/, "").toUpperCase();
  if (!/^[0-9A-F]{6}$/.test(hex)) return "";
  // Keep progress shades independent of the foreground contrast rule.
  const rgb = parseInt(hex, 16);
  const red = (rgb >> 16) & 255, green = (rgb >> 8) & 255, blue = rgb & 255;
  const crossover = green >= red + 32 && blue >= red + 32 ? 550000 : 450000;
  if (cardRelativeLuminance(hex) < crossover) return lighterCardColor(hex);
  // Match the firmware's rounded 30% darkening on pale backgrounds.
  return [0, 2, 4].map((offset) => {
    const channel = parseInt(hex.slice(offset, offset + 2), 16);
    return Math.floor((channel * 70 + 50) / 100).toString(16).padStart(2, "0");
  }).join("").toUpperCase();
}

export function previewValue<T>(preview: Record<string, unknown> | null | undefined, key: string, fallback: T): T {
  return preview && Object.prototype.hasOwnProperty.call(preview, key) ? preview[key] as T : fallback;
}

export function registryValue<T>(definition: Record<string, unknown> | null | undefined, key: string, fallback: T): T {
  if (!definition || !Object.prototype.hasOwnProperty.call(definition, key)) return fallback;
  const candidate = definition[key];
  const value = typeof candidate === "function" ? (candidate as () => unknown)() : candidate;
  return value == null ? fallback : value as T;
}

export function buttonConfigDisabledForDevice(
  definitions: Readonly<Record<string, CardTypeDefinition>>,
  disabledCardTypes: readonly string[],
  button: { readonly type?: string | null } | null | undefined,
): boolean {
  const type = button?.type || "";
  if (disabledCardTypes.includes(type)) return true;
  const definition = definitions[type] as Record<string, unknown> | undefined;
  const pickerKey = registryValue(definition, "pickerKey", "");
  return !!pickerKey && disabledCardTypes.includes(pickerKey);
}

export function infoOnlyCardVisible(key: string, infoOnly: boolean): boolean {
  return !infoOnly || INFO_ONLY_CARD_TYPES.has(key || "");
}

export function defaultCardTypeForPicker(key: string): string {
  return CARD_TYPE_PICKER_DEFAULTS[key] || key;
}

export function cardTypePickerDetails(key: string, label: string): PickerDetails {
  return CARD_TYPE_PICKER_DETAILS[key || ""] || {
    icon: "card-outline",
    description: `Configure a ${label || "card"} card.`,
  };
}

export function cardTypePickerOptions(
  definitions: Readonly<Record<string, CardTypeDefinition>>,
  disabledCardTypes: readonly string[],
  infoOnly: boolean,
  isSub: boolean,
  selectedTypeKey: string | null | undefined,
): CardPickerOption[] {
  const options: CardPickerOption[] = [];
  let selectedUnsupported: { key: string; label: string } | null = null;
  const hasSelectedType = selectedTypeKey !== null && selectedTypeKey !== undefined;
  for (const [typeKey, definition] of Object.entries(definitions)) {
    const rawDefinition = definition as Record<string, unknown>;
    const pickerKey = registryValue(rawDefinition, "pickerKey", "");
    const allowInSubpage = !!registryValue(rawDefinition, "allowInSubpage", false);
    const label = registryValue(rawDefinition, "label", definition.key || "Toggle");
    if (disabledCardTypes.includes(typeKey) || disabledCardTypes.includes(pickerKey)) continue;
    if (!infoOnlyCardVisible(typeKey, infoOnly) || (pickerKey && !infoOnlyCardVisible(pickerKey, infoOnly))) {
      if (hasSelectedType && (selectedTypeKey === typeKey || (pickerKey && selectedTypeKey === pickerKey))) {
        selectedUnsupported = { key: selectedTypeKey, label };
      }
      continue;
    }
    if (pickerKey && pickerKey !== typeKey) continue;
    if (isSub && !allowInSubpage) continue;
    if (definition.isAvailable && !definition.isAvailable({ isSub }) && selectedTypeKey !== typeKey) continue;
    options.push({ key: typeKey, label, disabled: false, ...cardTypePickerDetails(typeKey, label) });
  }
  if (selectedUnsupported) {
    const label = `${selectedUnsupported.label} (not available)`;
    options.push({
      key: selectedUnsupported.key,
      label,
      disabled: true,
      ...cardTypePickerDetails(selectedUnsupported.key, label),
    });
  }
  return options.sort((a, b) => a.label.localeCompare(b.label));
}

export function closestGridCell(point: Point, cells: readonly PositionedRect[]): number {
  let bestDistance = Number.POSITIVE_INFINITY;
  let bestPosition = -1;
  for (const cell of cells) {
    if (point.x >= cell.left && point.x <= cell.right && point.y >= cell.top && point.y <= cell.bottom) {
      return cell.pos;
    }
    const centerX = (cell.left + cell.right) / 2;
    const centerY = (cell.top + cell.bottom) / 2;
    const distance = (point.x - centerX) ** 2 + (point.y - centerY) ** 2;
    if (distance < bestDistance) {
      bestDistance = distance;
      bestPosition = cell.pos;
    }
  }
  return bestPosition;
}

export function swapGridCell(
  point: Point,
  container: Rect,
  gridCols: number,
  gridRows: number,
): number {
  const width = Math.max(1, container.right - container.left);
  const height = Math.max(1, container.bottom - container.top);
  const column = Math.max(0, Math.min(Math.floor((point.x - container.left) / (width / gridCols)), gridCols - 1));
  const row = Math.max(0, Math.min(Math.floor((point.y - container.top) / (height / gridRows)), gridRows - 1));
  return row * gridCols + column;
}

export function clampMenuPosition(
  point: Point,
  menuWidth: number,
  menuHeight: number,
  viewportWidth: number,
  viewportHeight: number,
  margin = 4,
): MenuPosition {
  return {
    x: Math.max(margin, Math.min(point.x, viewportWidth - menuWidth - margin)),
    y: Math.max(margin, Math.min(point.y, viewportHeight - menuHeight - margin)),
  };
}
