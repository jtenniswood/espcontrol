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

export interface EnergyChoice {
    id: string;
    value: string;
    detail: string;
    draft: EnergyDraft;
}

/** Match firmware v1. Ignore incomplete, non-numeric and unsupported frames. */
export function dashboardChoices(payload: unknown): EnergyChoice[] {
    if (!payload || typeof payload !== "object") return [];
    const data = payload as Record<string, unknown>;
    const entity = data.entity_id;
    if (typeof entity !== "string" || !validPowerEntity(entity) || entity.trim() !== entity) return [];
    const read = (name: string, n: number) => {
        const frame = data[name];
        const parts = typeof frame === "string" && frame.length <= 255 ? frame.split(",") : [];
        return parts.shift() === "1" && parts.length === n ? parts : [];
    };
    const decimal = (value?: string) => value && /^-?\d+(?:\.\d+)?$/.test(value) &&
        Math.abs(Number(value)) < 1e8 ? Number(value) : null;
    const [solar, home, grid, battery, level, mask] = read("energy_live",6).map(decimal);
    const today = read("energy_today",10).map(decimal);
    const [currency, ...money] = read("energy_cost",5);
    const [buy, credit, yesterday] = [money[0], money[1], money[3]].map(decimal);
    const choices: EnergyChoice[] = [];
    function add(id: string, label: string, value: string, detail: string) {
        choices.push({ id, value, detail, draft: { type: "power", label,
            options: "energy_entity=" + entity + ",summary=" + id } });
    }
    const watts = (v: number) => Math.abs(v) < 1000 ? Math.round(Math.abs(v)) + " W" :
        Number((Math.abs(v)/1000).toFixed(2)) + " kW";
    const direction = (v: number, positive: string, negative: string) =>
        Math.abs(v) <= 1 ? "Idle" : v > 0 ? positive : negative;
    function daily(id: string, label: string, index: number, detail: string) {
        const value = today[index];
        if (value != null && value >= 0) add(id, label, value.toFixed(2) + " kWh", detail);
    }
    if (mask && Number.isInteger(mask) && mask >= 2 && mask <= 15 && (mask & 2)) {
        if ((mask & 2) && home != null && home >= 0) add("home", "Home", watts(home), "Consumption now");
        else daily("home", "Home", 0, "Today");
        if ((mask & 1) && solar != null && solar >= 0) add("solar","Solar",watts(solar),
            today[1] != null ? today[1].toFixed(1) + " kWh today" : "Generation now");
        else if (mask & 1) daily("solar", "Solar", 1, "Today");
        if ((mask & 4) && grid != null) add("grid","Grid",watts(grid),direction(grid,"Importing","Exporting"));
        else if (mask & 4) daily("grid", "Grid", 2, "Imported today");
        if (mask & 8) {
            const status = battery == null ? "Battery level" : direction(battery,"Discharging","Charging");
            if (level != null && level >= 0 && level <= 100)
                add("battery","Battery",Math.round(level) + "%",status + (battery == null ? "" : " · " + watts(battery)));
            else if (battery != null) add("battery","Battery",watts(battery),status);
            else daily("battery", "Battery", 4, "Charged today");
        }
    }
    if (buy != null && credit != null && currency && /^[A-Z]{3}$/.test(currency))
        add("cost","Energy cost",(buy-credit).toFixed(2) + " " + currency,
            yesterday == null ? "Net today" : "Yesterday · " + yesterday.toFixed(2));
    const [self, low, water, gas] = today.slice(6);
    if (self != null && self >= 0 && self <= 100) add("self","Self-sufficiency",Math.round(self) + "%","Today");
    if (low != null && low >= 0) add("carbon","Low-carbon",low.toFixed(2) + " kWh","Grid imports today");
    if (water != null && water >= 0) add("water","Water",Math.round(water) + " L","Today");
    if (gas != null && gas >= 0) add("gas","Gas",gas.toFixed(2) + " m³","Today");
    return choices;
}
