import { state } from "../state/app_instance";
import { CARD_SIZE_SINGLE, sizeColSpan } from "../model/grid";
import {
    cardContractAllowInSubpage,
    cardContractCard,
    cardContractCardLabel,
    cardContractDefaultConfig,
    cardContractDomains,
    cardContractHidden,
    cardContractPickerKey,
} from "../generated/card_contract";
import { escHtml, iconSlug } from "../application/ui_primitives";
import { configOptionValue, setConfigOptionValue } from "../model/config_primitives";
import type { CardRegistry, CardUiServices } from "../application/card_registry";
import type { ConfigSensorOptionsFeature } from "../application/config_sensor_options";
import type { ControlsFieldsFeature } from "../application/controls_fields";
// Placeholder readings for the setup preview: a plausible room value and a
// plausible humidity, so an unconfigured card never reads as a real zero.
const SENSOR_PREVIEW_VALUE = 21;
const SENSOR_PREVIEW_SECOND_VALUE = 56;
// The second reading usually shows the same kind of value as a humidity sensor,
// so an unset unit previews as a percentage instead of a bare number.
const SENSOR_PREVIEW_SECOND_UNIT = "%";

export function registerSensorCardTypes(
    registry: CardRegistry,
    sensorOptions: ConfigSensorOptionsFeature,
    fields: ControlsFieldsFeature,
    cardUi: CardUiServices,
): void {
    const { renderButtonSettings } = cardUi;
    const { cardBadgeLabelHtml, cardSensorPreviewHtml, condField, toggleRow } = fields;
    const {
        sensorCardLocalSource: SENSOR_CARD_LOCAL_SENSOR,
        sensorCardModeController,
        sensorCardIsLocal,
        normalizeSensorOptions,
        sensorActiveColorEnabled,
        sensorTimeUnit,
        setSensorTimeUnit,
        setSensorActiveColorEnabled,
        sensorStateLabelsEnabled,
        sensorStateInput,
        sensorStateOutput,
        sensorStateInput2,
        sensorStateOutput2,
        setSensorStateTranslations,
    } = sensorOptions;
    // Read-only sensor card: displays either numeric data or a text state.
    var SENSOR_CARD_METADATA: any = {
        source: {
            label: "Source",
            options: [
                ["ha", "Home Assistant"],
                [SENSOR_CARD_LOCAL_SENSOR, "Local Sensor"],
            ],
            value: function (this: any, b?: any) {
                return sensorCardIsLocal(b) ? SENSOR_CARD_LOCAL_SENSOR : "ha";
            },
        },
        entity: {
            label: "Sensor Entity",
            idSuffix: "sensor",
            placeholder: "e.g. sensor.living_room_temperature",
            domains: function (this: any) { return cardContractDomains("sensor"); },
            bindName: "sensor",
            rerender: true,
            requiredMessage: "Add a sensor entity before saving.",
        },
        mode: {
            label: "Type",
            idSuffix: "sensor-type",
            options: [
                ["numeric", "Numeric"],
                ["time", "Time"],
                ["text", "Text"],
                ["icon", "Icon"],
            ],
            value: function (this: any, b?: any) {
                if (b.precision === "icon")
                    return "icon";
                if (b.precision === "time")
                    return "time";
                return b.precision === "text" ? "text" : "numeric";
            },
        },
        largeNumbers: {
            label: "Large Sensor Numbers",
            idSuffix: "large-sensor-numbers",
            supported: function (this: any, b?: any) {
                return !sensorCardIsLocal(b) && b.precision !== "icon" && b.precision !== "text" && b.precision !== "time";
            },
        },
        activeColor: {
            label: "Lit When Active",
            idSuffix: "sensor-active-color",
            checked: sensorActiveColorEnabled,
        },
        preview: {
            iconBadge: "toggle-switch",
            numericBadge: "gauge",
            textBadge: "format-text",
        },
    };
    registry.register("sensor", {
        label: function (this: any) { return cardContractCardLabel("sensor"); },
        allowInSubpage: function (this: any) { return cardContractAllowInSubpage("sensor"); },
        pickerKey: function (this: any) { return cardContractPickerKey("sensor"); },
        hidden: function (this: any) { return cardContractHidden("sensor"); },
        hideLabel: true,
        defaultConfig: function (this: any) { return cardContractDefaultConfig("sensor"); },
        cardMetadata: SENSOR_CARD_METADATA,
        onSelect: function (this: any, b?: any) {
            b.entity = "";
            b.icon_on = "Auto";
            if (!b.precision)
                b.precision = "";
            if (b.precision !== "icon" && b.precision !== "text")
                b.icon = "Auto";
            b.options = normalizeSensorOptions(b.options, b.precision);
        },
        renderSettings: function (this: any, panel?: any, b?: any, slot?: any, helpers?: any) {
            var sourceControl: any = helpers.renderCardSegmentControl(panel, b, helpers, {
                segment: Object.assign({}, SENSOR_CARD_METADATA.source, {
                    onSelect: function (this: any, button?: any, cardHelpers?: any, value?: any) {
                        setSource(value);
                    },
                }),
            });
            var sourceButtons: any = sourceControl.buttons;
            sourceButtons.ha.classList.toggle("active", !sensorCardIsLocal(b));
            sourceButtons[SENSOR_CARD_LOCAL_SENSOR].classList.toggle("active", sensorCardIsLocal(b));
            function setSource(this: any, value?: any) {
                var fields: any = sensorCardModeController().selectSource(b, value);
                if (!fields.length)
                    return;
                fields.forEach(function (field: any) { helpers.saveField(field, b[field]); });
                renderButtonSettings();
            }
            if (sensorCardIsLocal(b)) {
                renderSensorLocalSettings(panel, b, slot, helpers);
                return;
            }
            var displayMode: any = sensorCardModeController().displayMode(b);
            var isTextMode: any = displayMode === "text";
            var modeField: any = helpers.renderCardModeSelector(panel, b, helpers, {
                mode: Object.assign({}, SENSOR_CARD_METADATA.mode, {
                    onChange: function (this: any) {
                        setMode(this.value, true);
                    },
                }),
            });
            var modeSelect: any = modeField.select;
            helpers.renderCardEntityField(panel, b, helpers, SENSOR_CARD_METADATA);
            // The second reading names a sensor this card displays, so the entity
            // belongs beside the first one; its unit and precision describe how that
            // reading is drawn and stay with the card's own unit and precision.
            var secondarySection: any = condField();
            var secondaryField: any = helpers.entityField("Second Entity", helpers.idPrefix + "secondary-entity",
                configOptionValue(b.options, "secondary_entity"), "Optional, e.g. sensor.bedroom_humidity",
                ["sensor"], "", false);
            var secondaryNote: any = document.createElement("div");
            secondaryNote.className = "sp-apply-note";
            secondaryNote.textContent = "Drawn under the value at two thirds of its size. Leave empty for a single value.";
            secondaryField.field.appendChild(secondaryNote);
            helpers.requireEntityDomain(secondaryField.input, ["sensor"], "Choose a Home Assistant sensor for the second reading.");
            secondarySection.appendChild(secondaryField.field);
            helpers.markCardPrimaryField(secondarySection, "secondary");
            panel.appendChild(secondarySection);
            var numericSection: any = condField();
            var labelField: any = helpers.renderCardTextField(numericSection, b, helpers, {
                label: "Label",
                idSuffix: "label",
                field: "label",
                placeholder: "e.g. Living Room",
                rerender: true,
            });
            var labelInp: any = labelField.input;
            var unitField: any = helpers.renderCardTextField(numericSection, b, helpers, {
                label: "Unit",
                idSuffix: "unit",
                field: "unit",
                placeholder: "e.g. \u00B0C",
                rerender: true,
            });
            var unitInp: any = unitField.input;
            unitInp.className = "sp-input";
            var precisionField: any = helpers.precisionField(helpers.idPrefix + "precision", !isTextMode ? (b.precision || "0") : "0", function (this: any) {
                b.precision = this.value === "0" ? "" : this.value;
                helpers.saveField("precision", b.precision);
            });
            var precisionSelect: any = precisionField.select;
            numericSection.appendChild(precisionField.field);
            helpers.renderCardLargeNumbersToggle(numericSection, b, helpers, SENSOR_CARD_METADATA);
            // The second reading has its own unit and rounding, matching the pair above.
            var secondaryUnitField: any = helpers.textField("Second Unit", helpers.idPrefix + "secondary-unit",
                configOptionValue(b.options, "secondary_unit"), "e.g. \u00B0C");
            var secondaryUnitNote: any = document.createElement("div");
            secondaryUnitNote.className = "sp-apply-note";
            secondaryUnitNote.textContent = "Leave empty to use the unit Home Assistant reports.";
            secondaryUnitField.field.appendChild(secondaryUnitNote);
            numericSection.appendChild(secondaryUnitField.field);
            var secondaryPrecisionField: any = helpers.selectField("Second Unit Precision",
                helpers.idPrefix + "secondary-precision", [
                    ["", "As reported"],
                    ["0", "10"],
                    ["1", "10.2"],
                    ["2", "10.21"],
                ], configOptionValue(b.options, "secondary_precision"), function (this: any) {
                    saveSecondaryReading("secondary_precision", this.value);
                });
            numericSection.appendChild(secondaryPrecisionField.field);
            secondaryUnitField.input.addEventListener("change", function (this: any) {
                saveSecondaryReading("secondary_unit", String(this.value || "").trim());
            });
            secondaryField.input.addEventListener("change", function (this: any) {
                saveSecondaryReading("secondary_entity", String(this.value || "").trim());
            });
            function saveSecondaryReading(this: any, name?: any, value?: any) {
                b.options = setConfigOptionValue(b.options, name, value);
                b.options = normalizeSensorOptions(b.options, b.precision);
                secondaryUnitField.input.value = configOptionValue(b.options, "secondary_unit");
                secondaryPrecisionField.select.value = configOptionValue(b.options, "secondary_precision");
                helpers.saveField("options", b.options);
            }
            panel.appendChild(numericSection);
            var timeSection: any = condField();
            helpers.renderCardTextField(timeSection, b, helpers, {
                label: "Label",
                idSuffix: "time-label",
                field: "label",
                placeholder: "e.g. UPS Runtime",
                rerender: true,
            });
            var timeUnitField: any = helpers.selectField("Incoming Value Unit", helpers.idPrefix + "time-unit", [
                ["", "Auto"],
                ["seconds", "Seconds"],
                ["minutes", "Minutes"],
                ["hours", "Hours"],
                ["days", "Days"],
            ], sensorTimeUnit(b), function (this: any) {
                setSensorTimeUnit(b, this.value);
                helpers.saveField("options", b.options);
            });
            var timeUnitNote: any = document.createElement("div");
            timeUnitNote.className = "sp-apply-note";
            timeUnitNote.textContent = "Auto uses the unit reported by Home Assistant. A manual choice overrides it.";
            timeUnitField.field.appendChild(timeUnitNote);
            timeSection.appendChild(timeUnitField.field);
            panel.appendChild(timeSection);
            var textSection: any = condField();
            var textIconPicker: any = helpers.renderCardIconPicker(textSection, b, helpers, {
                pickerIdSuffix: "icon-picker",
                idSuffix: "icon",
                field: "icon",
                fallback: "Auto",
            });
            panel.appendChild(textSection);
            var iconSection: any = condField();
            var offIconPicker: any = helpers.renderCardIconPicker(iconSection, b, helpers, {
                pickerIdSuffix: "icon-off-picker",
                idSuffix: "icon-off",
                field: "icon",
                fallback: "Auto",
                label: "Icon",
            });
            var onIconPicker: any = helpers.renderCardIconPicker(iconSection, b, helpers, {
                pickerIdSuffix: "icon-on-picker",
                idSuffix: "icon-on",
                field: "icon_on",
                fallback: "Auto",
                label: "On Icon",
            });
            panel.appendChild(iconSection);
            var activeColorToggle: any = helpers.renderCardActiveColorToggle(panel, b, helpers, SENSOR_CARD_METADATA.activeColor, setSensorActiveColorEnabled);
            var hasStateLabels: any = sensorStateLabelsEnabled(b);
            var advancedToggleSection: any = helpers.toggleSection("Advanced", helpers.idPrefix + "sensor-advanced-toggle", hasStateLabels);
            var advancedToggle: any = advancedToggleSection.toggle;
            var advanced: any = advancedToggleSection.section;
            panel.appendChild(advancedToggle.row);
            if (hasStateLabels && isTextMode)
                advanced.classList.add("sp-visible");
            var stateTextGrid: any = document.createElement("div");
            stateTextGrid.className = "sp-state-translation-grid";
            advanced.appendChild(stateTextGrid);
            var inputTextField: any = helpers.textField("Input Status", helpers.idPrefix + "sensor-state-input", sensorStateInput(b), "e.g. high");
            var inputTextInp: any = inputTextField.input;
            stateTextGrid.appendChild(inputTextField.field);
            var outputTextField: any = helpers.textField("Display Text", helpers.idPrefix + "sensor-state-output", sensorStateOutput(b), "e.g. Please empty");
            var outputTextInp: any = outputTextField.input;
            stateTextGrid.appendChild(outputTextField.field);
            var inputText2Field: any = helpers.textField("Input Status 2", helpers.idPrefix + "sensor-state-input-2", sensorStateInput2(b), "e.g. low");
            var inputText2Inp: any = inputText2Field.input;
            stateTextGrid.appendChild(inputText2Field.field);
            var outputText2Field: any = helpers.textField("Display Text 2", helpers.idPrefix + "sensor-state-output-2", sensorStateOutput2(b), "e.g. Full");
            var outputText2Inp: any = outputText2Field.input;
            stateTextGrid.appendChild(outputText2Field.field);
            function saveStateTranslation(this: any) {
                setSensorStateTranslations(b, advancedToggle.input.checked, inputTextInp.value, outputTextInp.value, inputText2Inp.value, outputText2Inp.value);
                helpers.saveField("options", b.options);
            }
            inputTextInp.addEventListener("change", saveStateTranslation);
            outputTextInp.addEventListener("change", saveStateTranslation);
            inputText2Inp.addEventListener("change", saveStateTranslation);
            outputText2Inp.addEventListener("change", saveStateTranslation);
            advancedToggle.input.addEventListener("change", function (this: any) {
                if (this.checked) {
                    if (!isTextMode)
                        setMode("text", true);
                    advanced.classList.add("sp-visible");
                }
                else {
                    advanced.classList.remove("sp-visible");
                    inputTextInp.value = "";
                    outputTextInp.value = "";
                    inputText2Inp.value = "";
                    outputText2Inp.value = "";
                }
                saveStateTranslation();
            });
            panel.appendChild(advanced);
            function resetIconPicker(this: any, picker?: any, value?: any, slug?: any) {
                var iconPreview: any = picker.querySelector(".sp-icon-picker-preview");
                if (iconPreview)
                    iconPreview.className = "sp-icon-picker-preview mdi mdi-" + slug;
                var iconInput: any = picker.querySelector(".sp-icon-picker-input");
                if (iconInput)
                    iconInput.value = value;
            }
            function syncAdvancedVisibility(this: any) {
                advancedToggle.row.style.display = isTextMode ? "" : "none";
                if (!isTextMode)
                    advanced.classList.remove("sp-visible");
            }
            function setMode(this: any, mode?: any, persist?: any) {
                displayMode = mode === "icon" || mode === "text" || mode === "time" ? mode : "numeric";
                isTextMode = displayMode === "text";
                modeSelect.value = displayMode;
                numericSection.classList.toggle("sp-visible", displayMode === "numeric");
                secondarySection.classList.toggle("sp-visible", displayMode === "numeric");
                timeSection.classList.toggle("sp-visible", displayMode === "time");
                textSection.classList.toggle("sp-visible", isTextMode);
                iconSection.classList.toggle("sp-visible", displayMode === "icon");
                activeColorToggle.row.style.display = displayMode === "time" ? "none" : "";
                syncAdvancedVisibility();
                if (displayMode === "time")
                    timeUnitField.select.value = sensorTimeUnit(b);
                if (!persist)
                    return;
                var transition: any = sensorCardModeController().selectDisplayMode(b, displayMode);
                if (displayMode === "time") {
                    unitInp.value = "";
                    advancedToggle.input.checked = false;
                    advanced.classList.remove("sp-visible");
                    inputTextInp.value = "";
                    outputTextInp.value = "";
                    inputText2Inp.value = "";
                    outputText2Inp.value = "";
                    resetIconPicker(textIconPicker, "Auto", "cog");
                    resetIconPicker(offIconPicker, "Auto", "cog");
                    resetIconPicker(onIconPicker, "Auto", "cog");
                }
                else if (isTextMode) {
                    labelInp.value = "";
                    unitInp.value = "";
                    resetIconPicker(onIconPicker, "Auto", "cog");
                }
                else if (displayMode === "icon") {
                    unitInp.value = "";
                    advancedToggle.input.checked = false;
                    advanced.classList.remove("sp-visible");
                    inputTextInp.value = "";
                    outputTextInp.value = "";
                    inputText2Inp.value = "";
                    outputText2Inp.value = "";
                }
                else {
                    advancedToggle.input.checked = false;
                    advanced.classList.remove("sp-visible");
                    inputTextInp.value = "";
                    outputTextInp.value = "";
                    inputText2Inp.value = "";
                    outputText2Inp.value = "";
                    resetIconPicker(textIconPicker, "Auto", "cog");
                    resetIconPicker(offIconPicker, "Auto", "cog");
                    resetIconPicker(onIconPicker, "Auto", "cog");
                    precisionSelect.value = "0";
                }
                transition.fields.forEach(function (field: any) { helpers.saveField(field, b[field]); });
                activeColorToggle.input.checked = sensorActiveColorEnabled(b);
            }
            setMode(displayMode, false);
        },
        renderPreview: function (this: any, b?: any, helpers?: any) {
            if (sensorCardIsLocal(b))
                return sensorLocalPreview(b, helpers);
            if (b.precision === "icon") {
                var stateIconName: any = b.icon && b.icon !== "Auto" ? iconSlug(b.icon) : "cog";
                return {
                    iconHtml: '<span class="sp-btn-icon mdi mdi-' + stateIconName + '"></span>',
                    labelHtml: cardBadgeLabelHtml(helpers, b.label || b.sensor || "Sensor", SENSOR_CARD_METADATA.preview.iconBadge),
                };
            }
            if (b.precision === "text") {
                var iconName: any = b.icon && b.icon !== "Auto" ? iconSlug(b.icon) : "cog";
                return {
                    iconHtml: '<span class="sp-btn-icon mdi mdi-' + iconName + '"></span>',
                    labelHtml: cardBadgeLabelHtml(helpers, helpers?.sensorSampleValue ?? "State", SENSOR_CARD_METADATA.preview.textBadge),
                    labelEditable: false,
                };
            }
            if (b.precision === "time") {
                var timeValue: any = sizeColSpan((helpers && helpers.cardSize) || CARD_SIZE_SINGLE) > 1
                    ? "1h 30m"
                    : "1h";
                return {
                    iconHtml: cardSensorPreviewHtml(b, helpers, timeValue, ""),
                    labelHtml: cardBadgeLabelHtml(helpers, b.label || b.sensor || "Sensor", SENSOR_CARD_METADATA.preview.numericBadge),
                };
            }
            var label: any = b.label || b.sensor || "Sensor";
            var unit: any = b.unit || "";
            var prec: any = parseInt(b.precision || "0", 10) || 0;
            const sample = helpers?.sensorSampleValue;
            // Without a live sample the preview shows a plausible reading instead of a
            // zero, so a room card looks like a room card while it is being set up.
            var sampleVal: any = sample == null ? (SENSOR_PREVIEW_VALUE).toFixed(prec)
                : String(sample).trim() && Number.isFinite(Number(sample)) ? Number(sample).toFixed(prec) : "—";
            // The second entity's own state is not part of this card's sample, so the
            // preview keeps a neutral reading to show the two-line layout: the card's
            // own rounding applies, and the configured unit replaces the reported one.
            var secondReading: any = "";
            if (configOptionValue(b.options, "secondary_entity")) {
                var secondDigits: any = configOptionValue(b.options, "secondary_precision");
                var secondValue: any = secondDigits === "" ? String(SENSOR_PREVIEW_SECOND_VALUE)
                    : (SENSOR_PREVIEW_SECOND_VALUE).toFixed(Number(secondDigits) || 0);
                var secondUnit: any = configOptionValue(b.options, "secondary_unit") || SENSOR_PREVIEW_SECOND_UNIT;
                secondReading = secondValue + " " + secondUnit;
            }
            return {
                iconHtml: cardSensorPreviewHtml(b, helpers, sampleVal, unit, undefined, undefined, secondReading),
                labelHtml: cardBadgeLabelHtml(helpers, label, SENSOR_CARD_METADATA.preview.numericBadge),
            };
        },
    });
    function renderSensorLocalSettings(this: any, panel?: any, b?: any, slot?: any, helpers?: any) {
        b.type = "sensor";
        b.sensor = SENSOR_CARD_LOCAL_SENSOR;
        var isTextMode: any = b.precision === "text";
        var showAll: any = false;
        var fetchedSensors: any = null;
        var modeField: any = document.createElement("div");
        modeField.className = "sp-field";
        modeField.appendChild(helpers.fieldLabel("Display"));
        var modeSeg: any = document.createElement("div");
        modeSeg.className = "sp-segment";
        var numericBtn: any = document.createElement("button");
        numericBtn.type = "button";
        numericBtn.textContent = "Numeric";
        var textBtn: any = document.createElement("button");
        textBtn.type = "button";
        textBtn.textContent = "Text";
        modeSeg.appendChild(numericBtn);
        modeSeg.appendChild(textBtn);
        modeField.appendChild(modeSeg);
        panel.appendChild(modeField);
        var pickerSection: any = document.createElement("div");
        panel.appendChild(pickerSection);
        var numericSection: any = condField();
        var lf: any = document.createElement("div");
        lf.className = "sp-field";
        lf.appendChild(helpers.fieldLabel("Label", helpers.idPrefix + "label"));
        var labelInp: any = helpers.textInput(helpers.idPrefix + "label", b.label, "e.g. Living Room");
        lf.appendChild(labelInp);
        numericSection.appendChild(lf);
        helpers.bindField(labelInp, "label", true);
        var uf: any = document.createElement("div");
        uf.className = "sp-field";
        uf.appendChild(helpers.fieldLabel("Unit", helpers.idPrefix + "unit"));
        var unitInp: any = helpers.textInput(helpers.idPrefix + "unit", b.unit, "e.g. \u00B0C");
        unitInp.className = "sp-input";
        uf.appendChild(unitInp);
        numericSection.appendChild(uf);
        helpers.bindField(unitInp, "unit", true);
        var pf: any = document.createElement("div");
        pf.className = "sp-field";
        pf.appendChild(helpers.fieldLabel("Unit Precision", helpers.idPrefix + "precision"));
        var precisionSelect: any = document.createElement("select");
        precisionSelect.className = "sp-select";
        precisionSelect.id = helpers.idPrefix + "precision";
        var precOpts: any = [["0", "10"], ["1", "10.2"], ["2", "10.21"]];
        for (var i: any = 0; i < precOpts.length; i++) {
            var opt: any = document.createElement("option");
            opt.value = precOpts[i][0];
            opt.textContent = precOpts[i][1];
            precisionSelect.appendChild(opt);
        }
        precisionSelect.value = !isTextMode ? (b.precision || "0") : "0";
        precisionSelect.addEventListener("change", function (this: any) {
            b.precision = this.value === "0" ? "" : this.value;
            helpers.saveField("precision", b.precision);
        });
        pf.appendChild(precisionSelect);
        numericSection.appendChild(pf);
        panel.appendChild(numericSection);
        var textSection: any = condField();
        var textIconPicker: any = helpers.makeIconPicker(helpers.idPrefix + "icon-picker", helpers.idPrefix + "icon", b.icon || "Auto", function (this: any, opt?: any) {
            b.icon = opt;
            helpers.saveField("icon", opt);
        });
        textSection.appendChild(textIconPicker);
        panel.appendChild(textSection);
        function setMode(this: any, mode?: any, persist?: any) {
            isTextMode = mode === "text";
            numericBtn.classList.toggle("active", !isTextMode);
            textBtn.classList.toggle("active", isTextMode);
            numericSection.classList.toggle("sp-visible", !isTextMode);
            textSection.classList.toggle("sp-visible", isTextMode);
            if (!persist)
                return;
            if (isTextMode) {
                b.precision = "text";
                b.label = "";
                b.unit = "";
                b.icon_on = "Auto";
                labelInp.value = "";
                unitInp.value = "";
                helpers.saveField("precision", "text");
                helpers.saveField("label", "");
                helpers.saveField("unit", "");
                helpers.saveField("icon_on", "Auto");
            }
            else {
                b.precision = "";
                b.icon = "Auto";
                helpers.saveField("precision", "");
                helpers.saveField("icon", "Auto");
                var iconPreview: any = textIconPicker.querySelector(".sp-icon-picker-preview");
                if (iconPreview)
                    iconPreview.className = "sp-icon-picker-preview mdi mdi-cog";
                var iconInput: any = textIconPicker.querySelector(".sp-icon-picker-input");
                if (iconInput)
                    iconInput.value = "Auto";
                precisionSelect.value = "0";
            }
        }
        numericBtn.addEventListener("click", function (this: any) {
            setMode("numeric", true);
            if (fetchedSensors)
                buildDropdown(fetchedSensors);
        });
        textBtn.addEventListener("click", function (this: any) {
            setMode("text", true);
            if (fetchedSensors)
                buildDropdown(fetchedSensors);
        });
        setMode(isTextMode ? "text" : "numeric", false);
        function buildDropdown(this: any, sensors?: any) {
            pickerSection.innerHTML = "";
            pickerSection.className = "";
            var wantType: any = isTextMode ? "text" : "numeric";
            var filtered: any = sensors.filter(function (this: any, s?: any) {
                return s.type === wantType && (showAll || !s.internal);
            });
            var sf: any = document.createElement("div");
            sf.className = "sp-field";
            sf.appendChild(helpers.fieldLabel("Local Sensor", helpers.idPrefix + "sensor-sel"));
            var sel: any = document.createElement("select");
            sel.className = "sp-select";
            sel.id = helpers.idPrefix + "sensor-sel";
            var placeholder: any = document.createElement("option");
            placeholder.value = "";
            placeholder.textContent = "Choose a sensor…";
            sel.appendChild(placeholder);
            filtered.forEach(function (this: any, s?: any) {
                var opt: any = document.createElement("option");
                opt.value = s.key;
                opt.textContent = s.name + (s.type === "text" ? " (text)" : "");
                if (s.key === b.entity)
                    opt.selected = true;
                sel.appendChild(opt);
            });
            if (b.entity && !filtered.some(function (this: any, s?: any) { return s.key === b.entity; })) {
                var curOpt: any = document.createElement("option");
                curOpt.value = b.entity;
                curOpt.textContent = b.entity + " (current)";
                curOpt.selected = true;
                sel.appendChild(curOpt);
            }
            sel.addEventListener("change", function (this: any) {
                var key: any = this.value;
                if (!key)
                    return;
                b.entity = key;
                helpers.saveField("entity", key);
                var sensor: any = sensors.find(function (this: any, s?: any) { return s.key === key; });
                if (!sensor)
                    return;
                if (!b.label) {
                    b.label = sensor.name;
                    labelInp.value = sensor.name;
                    helpers.saveField("label", sensor.name);
                }
                if (!b.unit && sensor.unit) {
                    b.unit = sensor.unit;
                    unitInp.value = sensor.unit;
                    helpers.saveField("unit", sensor.unit);
                }
                setMode(sensor.type === "text" ? "text" : "numeric", true);
            });
            sf.appendChild(sel);
            pickerSection.appendChild(sf);
            var tog: any = toggleRow("Show internal sensors", helpers.idPrefix + "show-all", showAll);
            tog.input.addEventListener("change", function (this: any) {
                showAll = this.checked;
                buildDropdown(sensors);
            });
            pickerSection.appendChild(tog.row);
        }
        function buildManualInput(this: any) {
            pickerSection.innerHTML = "";
            pickerSection.className = "sp-local-picker-fallback";
            var errDiv: any = document.createElement("div");
            errDiv.className = "sp-banner sp-error";
            errDiv.textContent = "Could not reach device. Enter sensor key manually.";
            pickerSection.appendChild(errDiv);
            var kf: any = document.createElement("div");
            kf.className = "sp-field";
            kf.appendChild(helpers.fieldLabel("Sensor Key", helpers.idPrefix + "local-sensor-key"));
            var keyInp: any = helpers.textInput(helpers.idPrefix + "local-sensor-key", b.entity, "e.g. room_temp");
            kf.appendChild(keyInp);
            pickerSection.appendChild(kf);
            helpers.bindField(keyInp, "entity", true);
            helpers.requireField(keyInp, "Add a sensor key before saving.");
        }
        var loadingDiv: any = document.createElement("div");
        loadingDiv.className = "sp-field";
        loadingDiv.textContent = "Loading sensors…";
        pickerSection.appendChild(loadingDiv);
        fetch("/local_sensors", { credentials: "include" })
            .then(function (this: any, resp?: any) {
            if (!resp.ok)
                throw new Error("HTTP " + resp.status);
            return resp.json();
        })
            .then(function (this: any, data?: any) {
            fetchedSensors = data;
            buildDropdown(data);
        })
            .catch(function (this: any) {
            buildManualInput();
        });
    }
    function sensorLocalPreview(this: any, b?: any, helpers?: any) {
        if (b.precision === "text") {
            var iconName: any = b.icon && b.icon !== "Auto" ? iconSlug(b.icon) : "cog";
            return {
                iconHtml: '<span class="sp-btn-icon mdi mdi-' + iconName + '"></span>',
                labelHtml: cardBadgeLabelHtml(helpers, "State", SENSOR_CARD_METADATA.preview.numericBadge),
                labelEditable: false,
            };
        }
        var label: any = b.label || b.entity || "Local Sensor";
        var unit: any = b.unit ? helpers.escHtml(b.unit) : "";
        var prec: any = parseInt(b.precision || "0", 10) || 0;
        var sampleVal: any = (0).toFixed(prec);
        return {
            iconHtml: cardSensorPreviewHtml(b, helpers, sampleVal, unit),
            labelHtml: cardBadgeLabelHtml(helpers, label, SENSOR_CARD_METADATA.preview.numericBadge),
        };
    }
}
