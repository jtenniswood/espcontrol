import type { HomeAssistantEntityRecord } from "./entity_catalog";
import { setConfigOptionValue } from "./config_primitives";
import { validPowerEntity } from "./power_card";

export const flowRoles = ["Home", "Solar", "Grid", "Battery"] as const;
type Role = typeof flowRoles[number];
export type EnergySource = Role | "Water" | "Gas" | "Carbon" | "Electricity";
export interface EnergyReading {
    id: string;
    name: string;
    unit: string;
    location: string;
    source: EnergySource;
    group: "Power" | "Energy" | "Utilities" | "Levels";
    meter?: Role | "SOC";
}
export interface EnergyDraft {
    type: "power" | "sensor";
    label: string;
    entity?: string;
    options?: string;
    sensor?: string;
    unit?: string;
}

function electricalSource(words: string): Role | undefined {
    const roles: Role[] = [];
    if (/\b(home|house|household|whole home|house load)\b/.test(words)) roles.push("Home");
    if (/\b(pv|solar|photovoltaic)\b/.test(words)) roles.push("Solar");
    if (/\b(grid|mains)\b/.test(words)) roles.push("Grid");
    if (/\b(battery|batteries|storage)\b/.test(words)) roles.push("Battery");
    return roles.length === 1 ? roles[0] : undefined;
}

// The native catalog supplies metadata, with no statistics, period or polarity.
// Keep one-way and ambiguous meters available as individual readings.
export function energyReading(record: HomeAssistantEntityRecord): EnergyReading | undefined {
    const id = record.entity_id;
    if (!record.available || record.hidden || record.disabled || record.domain !== "sensor" ||
        !id || !validPowerEntity(id) || id !== id.trim()) return;
    const unit = record.unit?.trim();
    if (!unit) return;
    const name = record.name?.trim() || id;
    const location = record.area_name || record.device_name || "";
    const words = (name + " " + id.slice(7)).toLowerCase().replace(/[_-]+/g, " ");
    const kind = record.device_class;
    const base = { id, name, location, unit };
    const vehicle = /\b(ev|car|vehicle|charger|wallbox)\b/.test(words);
    const carbon = /\b(low carbon|clean energy|non fossil|fossil fuel|renewable)\b/.test(words);
    if ((kind === "water" || kind === "gas" || !kind) && /^(L|gal|m³|m3|ft³|ft3|CCF)$/i.test(unit)) {
        if (kind === "water" || (!kind && /\bwater\b/.test(words)))
            return { ...base, source: "Water", group: "Utilities" };
        if (kind === "gas" || (!kind && /\bgas\b/.test(words)))
            return { ...base, source: "Gas", group: "Utilities" };
    }
    if (unit === "%") {
        if (carbon) return { ...base, source: "Carbon", group: "Levels" };
        if (kind && kind !== "battery") return;
        const level = /\b(soc|state of charge|battery level|battery capacity)\b/.test(words);
        const storage = /\b(storage|inverter|solar|home battery|house battery)\b/.test(words);
        if ((level && storage) || /\b(soc|state of charge)\b/.test(words) || (kind === "battery" && storage)) {
            const target = /\b(min|max|minimum|maximum|limit|target|reserve)\b/.test(words);
            return { ...base, source: "Battery", group: "Levels", ...(!target && !vehicle ? { meter: "SOC" as const } : {}) };
        }
        return;
    }
    const role = electricalSource(words);
    if ((!kind || kind === "energy") && /^(Wh|kWh|MWh|GWh)$/.test(unit))
        return { ...base, source: carbon ? "Carbon" : role || "Electricity", group: "Energy" };
    if ((kind && kind !== "power") || !/^(W|kW)$/.test(unit)) return;
    const directional = /\b(import|export|importing|exporting|imported|exported|charge|discharge|charging|discharging|feed in|to grid|from grid|purchased|sold|input)\b/.test(words);
    const gridLeg = role === "Grid" && /\b(consumption|production|delivered|returned|received|feed|draw|buy|sell)\b/.test(words);
    const partial = /\b(phase|l1|l2|l3|pv1|pv2|pv3|peak|forecast|limit|max|min|maximum|minimum|average|rated|target)\b/.test(words);
    const output = role !== "Solar" && /\boutput\b/.test(words);
    const meter = partial || vehicle || gridLeg || directional || output ? undefined : role;
    return { ...base, source: role || "Electricity", group: "Power", ...(meter ? { meter } : {}) };
}

export function suggestFlow(readings: EnergyReading[]) {
    const matches: Partial<Record<Role | "SOC", EnergyReading | null>> = {};
    for (const reading of readings) {
        if (reading.meter) matches[reading.meter] = reading.meter in matches ? null : reading;
    }
    return matches;
}

export function powerDraft(matches: ReturnType<typeof suggestFlow>): EnergyDraft {
    let options = "";
    for (const [role, key] of [["Solar", "solar_entity"], ["Grid", "grid_entity"],
        ["Battery", "battery_entity"], ["SOC", "battery_soc_entity"]] as const) {
        if (matches[role]) options = setConfigOptionValue(options, key, matches[role].id);
    }
    return { type: "power", label: "Power", entity: matches.Home?.id || "", options };
}

export function sensorDraft(reading: EnergyReading): EnergyDraft {
    return { type: "sensor", label: reading.name, sensor: reading.id, unit: reading.unit };
}
