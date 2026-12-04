import { createColorSwatches } from "./color_swatches";
import { cardPreviewTextColor } from "../features/preview";
import type { ControlsFieldsFeature } from "../application/controls_fields";
import {
    extendedSensorColorCondition, firstSensorColorRule, SENSOR_COLOR_RULE_LIMIT, sensorColorConditionHasValue, sensorColorConditions,
    type SensorColorCondition, type SensorColorRules,
} from "../model/sensor_threshold_colors";

export function createSensorColorTest(
    id: string,
    fields: Pick<ControlsFieldsFeature, "disclosureSection" | "fieldWithControl" | "textInput">,
    numeric: boolean,
    renderCard?: (sample: string | null) => string,
) {
    const sample = fields.textInput(id + "-sample", "", numeric ? "e.g. 42" : "e.g. -20 or running") as HTMLInputElement;
    if (numeric) {
        sample.type = "number";
        sample.step = "any";
    }
    const result = document.createElement("output");
    result.className = "sp-color-rule-result";
    result.htmlFor.add(sample.id);
    const sampleField = fields.fieldWithControl(numeric ? "Preview a value" : "Preview a value or state", sample.id, sample);
    sampleField.appendChild(result);

    let element = sampleField;
    let sampleCard: HTMLDivElement | undefined;
    if (renderCard) {
        const frame = document.createElement("div");
        frame.className = "sp-color-rule-preview-frame";
        frame.setAttribute("aria-hidden", "true");
        // Grid card styling measures container units against a full screen.
        const screen = document.createElement("div");
        screen.className = "sp-color-rule-preview-screen";
        sampleCard = document.createElement("div");
        sampleCard.className = "sp-btn sp-color-rule-preview";
        screen.appendChild(sampleCard);
        frame.appendChild(screen);
        const disclosure = fields.disclosureSection("Test your conditions", id + "-test", false);
        disclosure.panel.classList.add("sp-color-rule-test");
        disclosure.section.append(sampleField, frame);
        element = disclosure.panel;
    }

    return {
        element,
        sample,
        show(message: string, matchColour: string | undefined, background: string, displayedSample = sample.value || null) {
            result.textContent = message;
            result.style.borderInlineStartColor = matchColour ? "#" + matchColour : "";
            if (sampleCard && renderCard) {
                sampleCard.innerHTML = renderCard(displayedSample);
                sampleCard.style.backgroundColor = "#" + background;
                sampleCard.style.setProperty("--card-text-color", cardPreviewTextColor(background));
            }
        },
    };
}

export function createSensorColorRulesEditor(
    idPrefix: string,
    data: SensorColorRules,
    fields: Pick<ControlsFieldsFeature, "disclosureSection" | "fieldWithControl" | "selectField" | "textInput">,
    entityInput: (id: string, value: string, placeholder: string) => HTMLInputElement,
    onChange: () => void,
    extended: boolean,
    renderCard: (sample: string | null) => string,
    normalColour: (fallback: string) => string,
    entityPlaceholder = "Use the displayed sensor",
) {
    const element = document.createElement("div");
    element.className = "sp-card-color-editor";
    const entity = entityInput(idPrefix + "color-entity", data.entity, entityPlaceholder);
    element.appendChild(fields.fieldWithControl("Colour entity (optional)", entity.id, entity));

    const rules = document.createElement("div");
    rules.id = idPrefix + "color-rules";
    rules.className = "sp-card-color-editor";
    rules.setAttribute("role", "group");
    rules.setAttribute("aria-label", "Colour rules");
    rules.tabIndex = -1;
    element.appendChild(fields.fieldWithControl("Rules match from top to bottom", undefined, rules));

    const add = document.createElement("button");
    add.type = "button";
    add.className = "sp-action-btn";
    add.textContent = "Add rule";
    element.appendChild(add);

    const fallbackMode = (data.fallback && data.fallback !== "theme") ? "custom" : data.fallback || "";
    const fallback = fields.selectField("Default colour", idPrefix + "colour-rule-default",
        [["", "Regular card colour"], ["theme", "Theme default"], ["custom", "Custom colour"]], fallbackMode);
    const fallbackSwatches = createColorSwatches(() => data.fallback || "", hex => {
        data.fallback = hex;
        update();
    }, "Default colour presets");
    fallback.field.appendChild(fallbackSwatches);
    if (extended) element.appendChild(fallback.field);
    fallback.select.addEventListener("change", () => {
        data.fallback = fallback.select.value === "custom" ? "FFFFFF" : fallback.select.value;
        syncFallback();
        update();
    });

    const test = createSensorColorTest(idPrefix + "color-rule", fields, false, extended ? renderCard : undefined);
    element.appendChild(test.element);

    function syncFallback() {
        fallback.select.value = (data.fallback && data.fallback !== "theme") ? "custom" : data.fallback || "";
        fallbackSwatches.hidden = fallback.select.value !== "custom";
        fallbackSwatches._syncColor();
    }

    function refreshPreview() {
        const match = firstSensorColorRule(data.rules, test.sample.value);
        const fallback = data.fallback || "";
        const message = match ? "Rule " + (match.index + 1) + " · #" + match.color :
            fallback === "theme" ? "Theme default" : fallback ? "Default colour · #" + fallback : "Normal card colour";
        test.show(message, match?.color, match?.color || normalColour(fallback),
            data.entity ? null : test.sample.value || null);
    }

    function update() {
        refreshPreview();
        onChange();
    }

    function renderRules() {
        rules.replaceChildren();
        add.disabled = data.rules.length >= SENSOR_COLOR_RULE_LIMIT;
        data.rules.forEach((rule, index) => {
            const id = idPrefix + "color-rule-" + (index + 1);
            const name = "Rule " + (index + 1);
            const row = document.createElement("div");
            row.className = "sp-color-rule sp-card-color-editor";
            row.setAttribute("role", "group");
            row.setAttribute("aria-label", name);
            const header = document.createElement("div");
            header.className = "sp-color-rule-header";
            const title = document.createElement("span");
            title.textContent = name;
            header.appendChild(title);
            const actions = document.createElement("div");
            actions.className = "sp-color-rule-actions";
            function action(text: string, label: string, disabled: boolean, run: () => void) {
                const button = document.createElement("button");
                button.type = "button";
                button.className = "sp-icon-button";
                button.textContent = text;
                button.setAttribute("aria-label", label + " " + name.toLowerCase());
                button.disabled = disabled;
                button.addEventListener("click", () => {
                    run();
                    renderRules();
                    update();
                    const next = rules.children[Math.min(index, data.rules.length - 1)]?.querySelector("select") ?? add;
                    next.focus();
                });
                actions.appendChild(button);
            }
            action("↑", "Move up", index === 0, () => {
                data.rules.splice(index, 1);
                data.rules.splice(index - 1, 0, rule);
            });
            action("↓", "Move down", index === data.rules.length - 1, () => {
                data.rules.splice(index, 1);
                data.rules.splice(index + 1, 0, rule);
            });
            action("×", "Remove", false, () => { data.rules.splice(index, 1); });
            header.appendChild(actions);
            row.appendChild(header);

            const conditions = extended ? sensorColorConditions
                : sensorColorConditions.filter(([condition]) => !extendedSensorColorCondition(condition));
            const { field, select } = fields.selectField("Condition", id + "-condition", conditions, rule.condition);
            const value = fields.textInput(id + "-value", rule.value) as HTMLInputElement;
            const upper = fields.textInput(id + "-upper", rule.upper) as HTMLInputElement;
            const valueField = fields.fieldWithControl("Value", value.id, value);
            const upperField = fields.fieldWithControl("Upper value", upper.id, upper);
            const picker = createColorSwatches(rule.color, hex => {
                rule.color = hex;
                swatch.style.backgroundColor = "#" + hex;
                update();
            }, name + " colour");
            const colour = document.createElement("div");
            colour.className = "sp-color-rule-picker";
            const openColour = document.createElement("button");
            openColour.type = "button";
            openColour.textContent = "Colour";
            picker.id = id + "-swatches";
            openColour.setAttribute("aria-controls", picker.id);
            openColour.setAttribute("aria-expanded", "false");
            picker.style.display = "none";
            openColour.addEventListener("click", () => {
                const open = picker.style.display === "none";
                picker.style.display = open ? "" : "none";
                openColour.setAttribute("aria-expanded", String(open));
            });
            const swatch = document.createElement("span");
            swatch.className = "sp-color-rule-swatch";
            swatch.setAttribute("aria-hidden", "true");
            openColour.appendChild(swatch);
            colour.append(openColour, picker);
            function syncControls() {
                valueField.hidden = !sensorColorConditionHasValue(rule.condition);
                upperField.hidden = rule.condition !== "in";
                colour.hidden = rule.condition === "rgb";
                swatch.style.backgroundColor = rule.color ? "#" + rule.color : "";
            }
            select.addEventListener("change", () => {
                rule.condition = select.value as SensorColorCondition;
                syncControls();
                update();
            });
            value.addEventListener("input", () => { rule.value = value.value; update(); });
            upper.addEventListener("input", () => { rule.upper = upper.value; update(); });
            row.append(field, valueField, upperField, colour);
            syncControls();
            rules.appendChild(row);
        });
    }

    entity.addEventListener("input", () => { data.entity = entity.value.trim(); update(); });
    test.sample.addEventListener("input", refreshPreview);
    add.addEventListener("click", () => {
        if (data.rules.length >= SENSOR_COLOR_RULE_LIMIT) return;
        data.rules.push({ condition: "lt", value: "", upper: "", color: "" });
        renderRules();
        update();
        rules.lastElementChild?.querySelector("select")?.focus();
    });
    renderRules();
    syncFallback();
    refreshPreview();
    return {
        element, entity, rules, refreshPreview,
        refresh: () => {
            entity.value = data.entity;
            renderRules();
            syncFallback();
            refreshPreview();
        },
    };
}
