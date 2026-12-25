import { configOptionValue } from "./config_primitives";
import { sensorThresholdColorsSupported, sensorThresholdNumber } from "./sensor_threshold_colors";

// Match the firmware's bounded float parser, including values that round to the same float.
export function graphBound(value: string): number {
    return value.length <= 256 ? sensorThresholdNumber(value) : NaN;
}

export function normalizedSensorGraph(options: unknown, precision: string): string {
    if (!sensorThresholdColorsSupported(precision)) return "";
    const raw = configOptionValue(options, "sensor_graph");
    if (!raw) return "";
    const fields = raw.split("/");
    const [hours = "", style = "", color = "", low = "", high = ""] = fields;
    if (fields.length !== 5 || !["1", "6", "24"].includes(hours) || !["line", "bars"].includes(style) ||
        (color && !/^[0-9a-f]{6}$/i.test(color)) || ((low || high) && !(graphBound(low) < graphBound(high)))) return "";
    return raw;
}
