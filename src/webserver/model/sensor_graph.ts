import { configOptionValue } from "./config_primitives";

export function validGraphRange(low: string, high: string): boolean {
    const number = /^[+-]?(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?$/;
    const a = Math.fround(Number(low)), b = Math.fround(Number(high));
    return number.test(low) && number.test(high) && Number.isFinite(a) && Number.isFinite(b) && a < b;
}

export function normalizedSensorGraph(options: unknown, precision: string): string {
    if (["text", "icon", "time"].includes(precision)) return "";
    const raw = configOptionValue(options, "sensor_graph");
    const fields = raw.split("/");
    const [hours = "", style = "", color = "", low = "", high = ""] = fields;
    if (fields.length !== 5 || !["1", "6", "24"].includes(hours) || !["line", "bars"].includes(style) ||
        (color && !/^[0-9a-f]{6}$/i.test(color)) || ((low || high) && !validGraphRange(low, high))) return "";
    return raw;
}
