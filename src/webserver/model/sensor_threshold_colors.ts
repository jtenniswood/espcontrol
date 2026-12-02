import { configOptionValue, decodeConfigField, setConfigOptionValue } from "./config_primitives";
import { sensorColourCasefold } from "../generated/sensor_colour_casefold";

// One option keeps the thresholds and their three colours together in saved cards.
export const SENSOR_THRESHOLD_COLORS_OPTION = "threshold_colors";
export const SENSOR_COLOR_RULES_OPTION = "color_rules";
export const SENSOR_COLOR_RULE_LIMIT = 8;

export const sensorColorConditions = [
    ["lt", "Below"], ["le", "At or below"], ["in", "Between (inclusive)"],
    ["ge", "At or above"], ["gt", "Above"], ["eq", "State equals"],
    ["na", "Unavailable"], ["rgb", "Use reported colour"],
    ["num", "Exactly"], ["ci", "State equals (ignore case)"],
] as const;
export type SensorColorCondition = typeof sensorColorConditions[number][0];

export interface SensorColorRule {
    condition: SensorColorCondition;
    value: string;
    upper: string;
    color: string;
}

export interface SensorColorRules {
    entity: string;
    rules: SensorColorRule[];
    fallback?: string;
}

export function sensorThresholdColorsSupported(precision: string): boolean {
    return precision !== "icon" && precision !== "text" && precision !== "time";
}

export function sensorColorRulesSupported(precision: string, extended = false): boolean {
    return extended || (precision !== "icon" && precision !== "time");
}

export function extendedSensorColorCondition(condition: SensorColorCondition): boolean {
    return condition === "num" || condition === "ci";
}

export function validSensorColorFallback(fallback: string): boolean {
    return fallback === "" || fallback === "theme" || /^[0-9a-f]{6}$/i.test(fallback);
}

export function sensorColorConditionHasValue(condition: SensorColorCondition): boolean {
    return condition !== "na" && condition !== "rgb";
}

export function sensorThresholdNumber(value: string): number {
    if (!/^[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?$/.test(value)) return NaN;
    const number = Math.fround(Number(value));
    return Number.isFinite(number) ? number : NaN;
}

export function normalizedSensorThresholdColors(options: unknown, precision: string): string {
    if (!sensorThresholdColorsSupported(precision)) return "";
    const value = configOptionValue(options, SENSOR_THRESHOLD_COLORS_OPTION);
    const fields = value.split("/");
    if (fields.length !== 5 || !(sensorThresholdNumber(fields[0]!) < sensorThresholdNumber(fields[1]!))) return "";
    return fields.slice(2).every(color => /^[0-9A-Fa-f]{6}$/.test(color)) ? value : "";
}

export function sensorThresholdRules(value: string): SensorColorRule[] {
    const [lower = "", upper = "", below = "", within = "", above = ""] = value.split("/");
    return [
        { condition: "lt", value: lower, upper: "", color: below },
        { condition: "in", value: lower, upper, color: within },
        { condition: "gt", value: upper, upper: "", color: above },
    ];
}

export function validSensorColorEntity(value: string): boolean {
    return value === "" || /^[a-z0-9_]+\.[a-z0-9_]+$/.test(value);
}

export function validSensorColorRule(rule: SensorColorRule): boolean {
    if (rule.condition === "rgb") return true;
    if (!/^[0-9A-Fa-f]{6}$/.test(rule.color)) return false;
    if (rule.condition === "na") return true;
    if (rule.condition === "eq" || rule.condition === "ci") {
        const value = rule.condition === "ci" ? rule.value.trim() : rule.value;
        return value.length > 0 && Array.from(value).every(character => {
            const code = character.charCodeAt(0);
            return code >= 32 && code !== 127;
        });
    }
    const lower = sensorThresholdNumber(rule.value);
    return rule.condition === "in"
        ? lower <= sensorThresholdNumber(rule.upper)
        : Number.isFinite(lower);
}

// The option codec escapes the full payload. Escape slashes and percent signs
// separately inside operands so literal Home Assistant states can round-trip.
export function encodeSensorColorRules({ entity, rules, fallback = "" }: SensorColorRules, extended = false): string {
    const operand = (value: string) => value.replace(/%/g, "%25").replace(/\//g, "%2F");
    const versionTwo = extended || fallback !== "" || rules.some(rule => extendedSensorColorCondition(rule.condition));
    const fields = versionTwo ? ["2", operand(entity), fallback] : ["1", operand(entity)];
    for (const rule of rules) {
        fields.push(rule.condition);
        if (sensorColorConditionHasValue(rule.condition)) fields.push(operand(rule.value));
        if (rule.condition === "in") fields.push(operand(rule.upper));
        if (rule.condition !== "rgb") fields.push(rule.color);
    }
    return fields.join("/");
}

// Drafts can contain incomplete predicates until the card is saved.
export function decodeSensorColorRules(payload: string): SensorColorRules | null {
    const [version, entity = "", ...fields] = payload.split("/");
    if (version !== "1" && version !== "2") return null;
    const fallback = version === "2" ? fields.shift() : "";
    if (fallback === undefined || !validSensorColorFallback(fallback)) return null;
    const rules: SensorColorRule[] = [];
    let index = 0;
    while (index < fields.length) {
        const operator = fields[index++];
        const condition = sensorColorConditions.find(([key]) => key === operator)?.[0];
        if (!condition || (version === "1" && extendedSensorColorCondition(condition)) ||
            rules.length >= SENSOR_COLOR_RULE_LIMIT) return null;
        const value = sensorColorConditionHasValue(condition) ? fields[index++] : "";
        const upper = condition === "in" ? fields[index++] : "";
        const color = condition === "rgb" ? "" : fields[index++];
        if (value === undefined || upper === undefined || color === undefined) return null;
        rules.push({ condition, value: decodeConfigField(value), upper: decodeConfigField(upper), color });
    }
    return { entity: decodeConfigField(entity), rules, fallback };
}

function validCardColorRules(payload: string): SensorColorRules | null {
    const rules = decodeSensorColorRules(payload);
    return rules?.rules.length && rules.rules.every(validSensorColorRule) && validSensorColorEntity(rules.entity)
        ? rules : null;
}

export function sensorColorFallback(options: unknown): string {
    return validCardColorRules(configOptionValue(options, SENSOR_COLOR_RULES_OPTION))?.fallback || "";
}

export function normalizeCardColorRulesOption(options: unknown, output: string): string {
    const payload = configOptionValue(options, SENSOR_COLOR_RULES_OPTION);
    return setConfigOptionValue(output, SENSOR_COLOR_RULES_OPTION, validCardColorRules(payload) ? payload : "");
}

export function normalizeSensorColorOptions(options: unknown, precision: string, output: string): string {
    const payload = configOptionValue(options, SENSOR_COLOR_RULES_OPTION);
    const advanced = validCardColorRules(payload);
    if (advanced) {
        const needsExtendedMode = !sensorColorRulesSupported(precision);
        return setConfigOptionValue(output, SENSOR_COLOR_RULES_OPTION,
            needsExtendedMode && payload.startsWith("1/") ? encodeSensorColorRules(advanced, true) : payload);
    }
    return setConfigOptionValue(output, SENSOR_THRESHOLD_COLORS_OPTION, normalizedSensorThresholdColors(options, precision));
}

export function firstSensorColorRule(rules: readonly SensorColorRule[], state: string): { index: number; color: string } | null {
    const unavailable = ["", "unknown", "unavailable"].includes(state.trim().toLowerCase());
    const reading = sensorThresholdNumber(state);
    const reported = state.trim().replace(/^#|^0x/i, "").toUpperCase();
    const index = rules.findIndex(rule => {
        if (!validSensorColorRule(rule)) return false;
        if (rule.condition === "na") return unavailable;
        if (rule.condition === "eq") return state === rule.value;
        if (rule.condition === "ci") return sensorColourCasefold(state.trim()) === sensorColourCasefold(rule.value.trim());
        if (unavailable) return false;
        if (rule.condition === "rgb") return /^[0-9A-F]{6}$/.test(reported);
        const value = sensorThresholdNumber(rule.value);
        switch (rule.condition) {
            case "lt": return reading < value;
            case "le": return reading <= value;
            case "in": return value <= reading && reading <= sensorThresholdNumber(rule.upper);
            case "ge": return reading >= value;
            case "gt": return reading > value;
            case "num": return reading === value;
        }
    });
    const rule = rules[index];
    return rule ? { index, color: rule.condition === "rgb" ? reported : rule.color } : null;
}
