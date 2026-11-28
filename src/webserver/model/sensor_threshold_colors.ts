import { configOptionValue } from "./config_primitives";

// One option keeps the thresholds and their three colours together in saved cards.
export const SENSOR_THRESHOLD_COLORS_OPTION = "threshold_colors";

export function sensorThresholdColorsSupported(precision: string): boolean {
    return precision !== "icon" && precision !== "text" && precision !== "time";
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
