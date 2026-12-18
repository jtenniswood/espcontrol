import { setConfigOptionValue } from "../model/config_primitives";
import { normalizedSensorGraph, validGraphRange } from "../model/sensor_graph";
import type { CardConfig } from "../contracts/types";

export function renderGraphSettings(panel: HTMLElement, card: CardConfig, helpers: any) {
    const [span, style, rgb, low, high] = normalizedSensorGraph(card.options, card.precision).split("/");
    const id = helpers.idPrefix + "sensor-graph-";
    function choice(label: string, key: string, options: string[][], value: string): HTMLSelectElement {
        const field = helpers.selectField(label, id + key, options, value, save);
        panel.appendChild(field.field);
        return field.select;
    }
    function input(label: string, key: string, type: string, value: string): HTMLInputElement {
        const el = document.createElement("input");
        el.className = "sp-input";
        el.type = type;
        if (type === "number") el.step = "any";
        el.id = id + key;
        el.value = value;
        panel.appendChild(helpers.fieldWithControl(label, el.id, el));
        el.addEventListener("input", save);
        return el;
    }
    const mode = choice("Graph", "style", [["", "Off"], ["line", "Line"], ["bars", "Bars"]], style || "");
    const hours = choice("Time span", "hours", [["1", "1 hour"], ["6", "6 hours"], ["24", "24 hours"]], span || "6");
    const colour = choice("Graph colour", "colour", [["", "Automatic"], ["custom", "Custom"]], rgb ? "custom" : "");
    const ink = input("Custom colour", "rgb", "color", "#" + (rgb || "53e0d5"));
    const scale = choice("Graph scale", "axis-range", [["", "Automatic"], ["fixed", "Fixed"]], low ? "fixed" : "");
    const lower = input("Minimum", "min", "number", low || "");
    const upper = input("Maximum", "max", "number", high || "");
    const fixed = () => !!mode.value && !!scale.value && !["icon", "text", "time"].includes(card.precision);
    helpers.requireField(lower, "Enter a minimum.", fixed, () => lower.value !== "");
    helpers.requireField(upper, "Enter a maximum greater than the minimum.", fixed,
        () => validGraphRange(lower.value, upper.value));
    function sync() {
        for (const field of [hours, colour, ink, scale, lower, upper]) {
            const show = !!mode.value && (field !== ink || !!colour.value) &&
                (field !== lower && field !== upper || fixed());
            field.closest<HTMLElement>(".sp-field")!.style.display = show ? "" : "none";
        }
    }
    function save() {
        sync();
        if (fixed() && !validGraphRange(lower.value, upper.value)) return;
        const value = mode.value ? [hours.value, mode.value, colour.value ? ink.value.slice(1) : "",
            fixed() ? lower.value : "", fixed() ? upper.value : ""].join("/") : "";
        card.options = setConfigOptionValue(card.options, "sensor_graph", value);
        helpers.saveField("options", card.options);
    }
    sync();
    return () => {
        mode.value = "";
        sync();
    };
}
