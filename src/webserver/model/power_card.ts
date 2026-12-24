import { parseRawButtonConfig } from "./card";
import { utf8ByteLength } from "./subpage";
import type { CardConfig } from "../contracts/types";
import { configOptionEnabled, configOptionValue, encodeConfigField, setConfigOptionValue } from "./config_primitives";

export const powerSummaries = [
  ["home", "Home", "W"], ["solar", "Solar", "W"], ["grid", "Grid", "W"], ["battery", "Battery", "%"],
  ["cost", "Energy cost", ""], ["self", "Self-sufficiency", "%"], ["carbon", "Low-carbon", "kWh"],
  ["water", "Water", "L"], ["gas", "Gas", "m³"],
] as const;

export function requiresEnergyDashboard(part: string): boolean {
  return powerSummaries.slice(4).some(([id]) => id === part);
}

// Configuration only. Power calculation and live status remain firmware-owned.
export interface PowerCardConfigV1 {
  summary: string;
  energyEntity: string;
  homeEntity: string;
  solarEntity: string;
  gridEntity: string;
  batteryEntity: string;
  batterySocEntity: string;
  invertGrid: boolean;
  invertBattery: boolean;
  installedComponents: number;
}

export function validPowerEntity(value: string): boolean {
  return /^sensor\.[a-z0-9_]+$/.test(value.trim());
}

export function decodePowerCardConfigV1(saved: CardConfig): PowerCardConfigV1 {
  return {
    energyEntity: configOptionValue(saved.options, "energy_entity").trim(),
    summary: configOptionValue(saved.options, "summary").trim() || "home",
    homeEntity: saved.entity.trim(),
    solarEntity: configOptionValue(saved.options, "solar_entity").trim(),
    gridEntity: configOptionValue(saved.options, "grid_entity").trim(),
    batteryEntity: configOptionValue(saved.options, "battery_entity").trim(),
    batterySocEntity: configOptionValue(saved.options, "battery_soc_entity").trim(),
    invertGrid: configOptionEnabled(saved.options, "invert_grid"),
    invertBattery: configOptionEnabled(saved.options, "invert_battery"),
    installedComponents: ["solar", "home", "grid", "battery"].reduce((mask, name, i) =>
      name !== "home" && configOptionEnabled(saved.options, "exclude_" + name) ? mask & ~(1 << i) : mask, 15),
  };
}

// Match the firmware Summary order. Empty positions follow the theme. A
// single compact option leaves room for long entity IDs on older panels.
const colorSlots = ["solar", "home", "grid", "battery", "cost", "self", "carbon", "water", "gas"];
const cleanColor = (value = "") => /^[0-9a-f]{6}$/i.test(value) ? value.toUpperCase() : "";
function powerColors(options: string) {
  const saved = configOptionValue(options, "rgb").split(".");
  return colorSlots.map((_, i) => cleanColor(saved[i]));
}

export function powerColor(options: string, part: string): string {
  return powerColors(options)[colorSlots.indexOf(part)] || "";
}

export function setPowerColor(options: string, part: string, hex: string): string {
  const colors = powerColors(options);
  const index = colorSlots.indexOf(part);
  if (index < 0) return options;
  colors[index] = cleanColor(hex);
  return setConfigOptionValue(options, "rgb", colors.join(".").replace(/\.+$/, ""));
}

export function normalizePowerOptions(options: string): string {
  const out: string[] = [];
  for (const name of ["solar_entity", "grid_entity", "battery_entity", "battery_soc_entity", "energy_entity", "summary"]) {
    const value = configOptionValue(options, name).trim();
    if (value) out.push(name + "=" + encodeConfigField(value));
  }
  for (const name of ["invert_grid", "invert_battery", "exclude_solar", "exclude_grid", "exclude_battery"]) {
    if (configOptionEnabled(options, name)) out.push(name);
  }
  const colors = powerColors(options).join(".").replace(/\.+$/, "");
  if (colors) out.push("rgb=" + colors);
  return out.join(",");
}

/** Restore preserves missing readings in old Power cards, but never invalid IDs. */
export function powerCardConfigError(card: CardConfig): string | null {
  if (card.type !== "power") return null;
  const config = decodePowerCardConfigV1(card);
  if (!powerSummaries.some(([key]) => key === config.summary)) return "Choose a Power summary.";
  if (config.energyEntity && !validPowerEntity(config.energyEntity)) return "Choose an Energy dashboard sensor.";
  if (!config.energyEntity && requiresEnergyDashboard(config.summary))
    return "This summary requires the EspControl Energy dashboard sensor.";
  for (const [label, value, component] of [
    ["Home power", config.homeEntity, 2],
    ["Solar power", config.solarEntity, 1],
    ["Grid power", config.gridEntity, 4],
    ["Battery power", config.batteryEntity, 8],
    ["Battery SOC", config.batterySocEntity, 8],
  ] as const) {
    if ((config.installedComponents & component) && value && !validPowerEntity(value)) return "Choose a sensor entity (sensor.*) for " + label + ".";
  }
  if (String(card.options || "").split(",").some(option => /^(invert_(grid|battery)|exclude_(solar|grid|battery))=/.test(option)))
    return "Power polarity and component options must be flags, not values.";
  return null;
}

export function powerConfigSizeError(byteLimit: number): string {
  const limit = byteLimit === 255 ? "the 255-byte main-grid limit" : "this panel's " + byteLimit + "-byte card limit";
  return "Power settings exceed " + limit + ". Shorten entity IDs or the label, reset custom colours, or use a subpage.";
}

export function powerStoredConfigError(value: string, isSubpage = false, byteLimit = 255): string | null {
  const card = parseRawButtonConfig(value);
  if (card.type !== "power") return null;
  if (!isSubpage && utf8ByteLength(value) > byteLimit)
    return powerConfigSizeError(byteLimit);
  return powerCardConfigError(card);
}
