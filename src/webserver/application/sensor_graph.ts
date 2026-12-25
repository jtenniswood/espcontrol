import { createColorSwatches } from "../components/color_swatches";
import { setConfigOptionValue } from "../model/config_primitives";
import { graphBound, normalizedSensorGraph } from "../model/sensor_graph";
import type { CardConfig } from "../contracts/types";

export function renderGraphSettings(panel: HTMLElement, card: CardConfig, helpers: any) {
    const [span, style, rgb, low, high] = normalizedSensorGraph(card.options, card.precision).split("/");
    const id = helpers.idPrefix + "sensor-graph-";
    const settings = document.createElement("div");
    const bounds = document.createElement("div");
    function choice(parent: HTMLElement, label: string, key: string, options: string[][], value: string): HTMLSelectElement {
        const field = helpers.selectField(label, id + key, options, value, () => {
            sync();
            save();
        });
        parent.appendChild(field.field);
        return field.select;
    }
    function bound(label: string, key: string, value: string): HTMLInputElement {
        const el = document.createElement("input");
        el.className = "sp-input";
        el.type = "number";
        el.step = "any";
        el.id = id + key;
        // Saved numbers may use a leading + or trailing decimal point, both
        // valid on the panel but rejected by HTML number inputs.
        el.value = value;
        if (value && !el.value) el.value = String(Number(value));
        bounds.appendChild(helpers.fieldWithControl(label, el.id, el));
        el.addEventListener("input", save);
        return el;
    }
    const mode = choice(panel, "Graph", "style", [["", "Off"], ["line", "Line"], ["bars", "Bars"]], style || "");
    panel.appendChild(settings);
    const note = document.createElement("div");
    note.className = "sp-setting-note";
    note.textContent = "The preview uses sample readings. To load Home Assistant history, install the EspControl integration.";
    settings.appendChild(note);
    const hours = choice(settings, "Time span", "hours", [["1", "1 hour"], ["6", "6 hours"], ["24", "24 hours"]], span || "6");
    const colour = choice(settings, "Graph colour", "colour", [["", "Automatic"], ["custom", "Custom"]], rgb ? "custom" : "");
    let ink = rgb || "53e0d5";
    const palette = document.createElement("div");
    settings.appendChild(palette);
    const scale = choice(settings, "Graph scale", "axis-range", [["", "Automatic"], ["fixed", "Fixed"]], low ? "fixed" : "");
    settings.appendChild(bounds);
    const lower = bound("Minimum", "min", low || "");
    const upper = bound("Maximum", "max", high || "");
    const fixed = () => !!mode.value && !!scale.value && panel.classList.contains("sp-visible");
    const validLower = () => Number.isFinite(graphBound(lower.value));
    const validUpper = () => Number.isFinite(graphBound(upper.value)) &&
        (!validLower() || graphBound(lower.value) < graphBound(upper.value));
    helpers.requireField(lower, "Enter a valid minimum.", fixed, validLower);
    helpers.requireField(upper, "Enter a maximum greater than the minimum.", fixed, validUpper);
    function sync() {
        settings.hidden = !mode.value;
        palette.hidden = !colour.value;
        bounds.hidden = !scale.value;
        if (mode.value && colour.value && !palette.firstChild) {
            const swatches = createColorSwatches(ink, hex => {
                ink = hex;
                save();
            }, "Custom graph colour");
            palette.appendChild(helpers.fieldWithControl("Custom graph colour", undefined, swatches));
        }
        if (!mode.value || !scale.value) {
            helpers.clearFieldError(lower);
            helpers.clearFieldError(upper);
        }
    }
    function save() {
        if (fixed()) {
            if (validUpper()) helpers.clearFieldError(upper);
            if (!validLower() || !validUpper()) return;
        }
        const value = mode.value ? [hours.value, mode.value, colour.value ? ink : "",
            fixed() ? lower.value : "", fixed() ? upper.value : ""].join("/") : "";
        card.options = setConfigOptionValue(card.options, "sensor_graph", value);
        helpers.saveField("options", card.options);
        helpers.renderDraft();
    }
    sync();
    return () => {
        if (!mode.value) return;
        mode.value = "";
        sync();
        helpers.renderDraft();
    };
}
