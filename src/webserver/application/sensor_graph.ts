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

// Illustrative editor data only. The native renderer starts with empty history.
export function graphPreview(card: CardConfig): string {
    const graph = normalizedSensorGraph(card.options, card.precision);
    if (!graph) return "";
    const [, style, rgb] = graph.split("/");
    const colour = rgb ? "#" + rgb : "currentColor";
    const data = [18, 16, 17, 12, 11, 9, 10, 8, 12, 10, 6, 4, 7, 5, 6, 3];
    const path = data.map((y, i) => style === "bars" ? "M" + (i * 8 + 4) + " 20V" + y : (i ? "L" : "M") + (i * 8 + 4) + " " + y).join("");
    return '<span class="sp-graph-preview" aria-hidden="true"><svg viewBox="0 0 128 22" preserveAspectRatio="none">' +
        '<path fill="none" stroke="' + colour + '" ' + (style === "bars" ? 'stroke-width="5"' :
            'stroke-width="2" vector-effect="non-scaling-stroke" stroke-linejoin="round"') + ' d="' + path + '"/></svg></span>';
}
