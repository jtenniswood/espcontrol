import { additionalSupportingMode, renderSupportingInformation, supportingInformation } from "../application/card_supporting_information";
import { preserveCardColorOptions } from "../model/config_primitives";
import { iconSlug } from "../application/ui_primitives";
import type { CardRegistry, CardUiServices } from "../application/card_registry";
import type { ConfigModalTabOptionsFeature } from "../application/config_modal_tab_options";
import type { ControlsFieldsFeature } from "../application/controls_fields";
export function registerFanCardTypes(
    registry: CardRegistry,
    modalTabs: ConfigModalTabOptionsFeature,
    fields: ControlsFieldsFeature,
    cardUi: CardUiServices,
): void {
    const { renderButtonSettings } = cardUi;
    const { cardBadgeLabelHtml } = fields;
    const {
        fanControlTabDefinitions,
        fanControlTabs,
        fanLightEntity,
        normalizeFanControlOptions,
        setFanControlTabs,
        setFanLightEntity,
        renderModalTabSettings,
    } = modalTabs;
    // Fan cards: grouped controls for Home Assistant fan entities.
    var FAN_CONTROL_TYPE_OPTIONS: any = [
        ["fan_control", "All Controls"],
        ["fan_switch", "Switch"],
        ["fan_speed", "Speed"],
        ["fan_oscillate", "Oscillation"],
        ["fan_direction", "Direction"],
        ["fan_preset", "Preset"],
    ];
    function normalizeFanControlType(this: any, type?: any) {
        if (type === "fan_control")
            return type;
        if (type === "fan_switch" ||
            type === "fan_oscillate" ||
            type === "fan_direction" ||
            type === "fan_preset")
            return type;
        return "fan_speed";
    }
    function fanControlDefaultIcon(this: any, type?: any) {
        if (type === "fan_control")
            return "Fan";
        if (type === "fan_switch")
            return "Fan Off";
        if (type === "fan_oscillate")
            return "Fan";
        if (type === "fan_direction")
            return "Swap Horizontal";
        if (type === "fan_preset")
            return "Fan Auto";
        return "Fan Speed 2";
    }
    function fanControlBadgeIcon(this: any, type?: any) {
        if (type === "fan_control")
            return "fan";
        if (type === "fan_switch")
            return "fan";
        if (type === "fan_oscillate")
            return "sync";
        if (type === "fan_direction")
            return "swap-horizontal";
        if (type === "fan_preset")
            return "fan-auto";
        return "fan-speed-2";
    }
    var FAN_CARD_METADATA: any = {
        mode: {
            label: "Type",
            idSuffix: "fan-control-type",
            options: FAN_CONTROL_TYPE_OPTIONS,
            value: function (this: any, b?: any) {
                return normalizeFanControlType(b.type);
            },
        },
        entity: {
            label: "Fan Entity",
            idSuffix: "fan-entity",
            placeholder: "e.g. fan.bedroom",
            domains: ["fan"],
            bindName: "entity",
            rerender: true,
            requiredMessage: "Add a fan entity before saving.",
        },
        labelField: {
            label: "Label",
            idSuffix: "fan-label",
            field: "label",
            placeholder: "e.g. Bedroom Fan",
            rerender: true,
        },
    };
    function setFanControlType(this: any, b?: any, type?: any, helpers?: any) {
        var nextType: any = normalizeFanControlType(type);
        if (b.type === nextType)
            return;
        b.type = nextType;
        var td: any = registry.definitions[nextType];
        if (td && td.onSelect)
            td.onSelect(b);
        helpers.saveField("type", nextType);
        helpers.saveField("sensor", b.sensor || "");
        helpers.saveField("unit", b.unit || "");
        helpers.saveField("precision", b.precision || "");
        helpers.saveField("options", b.options || "");
        helpers.saveField("icon", b.icon || "Auto");
        helpers.saveField("icon_on", b.icon_on || "Auto");
        renderButtonSettings();
    }
    function renderFanControlTypeField(this: any, panel?: any, b?: any, helpers?: any) {
        helpers.renderCardModeSelector(panel, b, helpers, Object.assign({}, FAN_CARD_METADATA, {
            mode: Object.assign({}, FAN_CARD_METADATA.mode, {
                onChange: function (this: any) {
                    setFanControlType(b, this.value, helpers);
                },
            }),
        }));
    }
    function renderFanControlTabSettings(this: any, panel?: any, b?: any, helpers?: any) {
        var modalSettingsDisclosure: any = helpers.disclosureSection("Modal Settings", helpers.idPrefix + "fan-modal-settings", b._modalSettingsOpen === true);
        renderModalTabSettings(modalSettingsDisclosure.section, b, helpers, {
            definitions: fanControlTabDefinitions,
            tabs: fanControlTabs,
            normalizeOptions: normalizeFanControlOptions,
            setTabs: setFanControlTabs,
            idPrefix: "fan-tab-",
            hideHeading: true,
            tabAvailable: function (this: any, button?: any, tab?: any) {
                return tab !== "light" || !!fanLightEntity(button);
            },
        });
        var lightDisclosure: any = helpers.disclosureSection(
            "Optional Light", helpers.idPrefix + "fan-optional-light",
            b._fanOptionalLightOpen === true);
        var lightEntityField: any = helpers.renderCardEntityField(lightDisclosure.section, b, helpers, {
            entity: {
                label: "Light Entity",
                idSuffix: "fan-light-entity",
                value: function (this: any) { return fanLightEntity(b); },
                placeholder: "e.g. light.bedroom_fan",
                domains: ["light"],
                bindName: null,
                rerender: false,
            },
        });
        function syncLightEntity(this: any) {
            setFanLightEntity(b, helpers.entityValue(lightEntityField.input));
            b._modalSettingsOpen = true;
            b._fanOptionalLightOpen = true;
            helpers.saveField("options", b.options);
        }
        function saveLightEntity(this: any) {
            syncLightEntity();
            renderButtonSettings();
        }
        lightEntityField.input.addEventListener("input", syncLightEntity);
        lightEntityField.input.addEventListener("change", saveLightEntity);
        lightEntityField.input.addEventListener("blur", saveLightEntity);
        lightEntityField.input.addEventListener("keydown", function (this: any, event?: any) {
            if (event.key === "Enter") {
                saveLightEntity();
                this.blur();
            }
        });
        modalSettingsDisclosure.section.appendChild(lightDisclosure.panel);
        panel.appendChild(modalSettingsDisclosure.panel);
    }
    function fanTypeFactory(this: any, opts?: any) {
        return {
            label: "Fans",
            allowInSubpage: true,
            hideLabel: true,
            pickerKey: opts.pickerKey,
            isAvailable: opts.hidden ? function (this: any) { return false; } : null,
            labelPlaceholder: "e.g. Bedroom Fan",
            cardMetadata: FAN_CARD_METADATA,
            onSelect: function (this: any, b?: any) {
                b.sensor = "";
                b.unit = "";
                b.precision = "";
                b.options = opts.type === "fan_control" ? normalizeFanControlOptions(b.options) : preserveCardColorOptions(b.options, "");
                b.icon = fanControlDefaultIcon(opts.type);
                b.icon_on = opts.type === "fan_switch" ? "Fan" : "Auto";
            },
            renderSettings: function (this: any, panel?: any, b?: any, slot?: any, helpers?: any) {
                b.sensor = "";
                b.unit = "";
                b.precision = "";
                b.options = b.type === "fan_control" ? normalizeFanControlOptions(b.options) : preserveCardColorOptions(b.options, "");
                if (!b.icon || b.icon === "Auto")
                    b.icon = fanControlDefaultIcon(b.type);
                if (b.type === "fan_switch") {
                    if (!b.icon_on || b.icon_on === "Auto")
                        b.icon_on = "Fan";
                }
                else if (b.icon_on !== "Auto") {
                    b.icon_on = "Auto";
                    helpers.saveField("icon_on", "Auto");
                }
                renderFanControlTypeField(panel, b, helpers);
                helpers.renderCardEntityField(panel, b, helpers, FAN_CARD_METADATA);
                helpers.renderCardTextField(panel, b, helpers, FAN_CARD_METADATA.labelField);
                if (b.type === "fan_control") {
                    renderSupportingInformation(panel, b, helpers);
                    renderFanControlTabSettings(panel, b, helpers);
                }
                if (b.type === "fan_switch") {
                    helpers.renderCardIconPicker(panel, b, helpers, {
                        pickerIdSuffix: "fan-icon-picker",
                        idSuffix: "fan-icon",
                        field: "icon",
                        fallback: "Fan Off",
                        label: "Off Icon",
                    });
                    helpers.renderCardIconPicker(panel, b, helpers, {
                        pickerIdSuffix: "fan-icon-on-picker",
                        idSuffix: "fan-icon-on",
                        field: "icon_on",
                        fallback: "Fan",
                        label: "On Icon",
                    });
                }
                else {
                    helpers.renderCardIconPicker(panel, b, helpers, {
                        pickerIdSuffix: "fan-icon-picker",
                        idSuffix: "fan-icon",
                        field: "icon",
                        fallback: function (this: any) { return fanControlDefaultIcon(b.type); },
                        label: "Icon",
                    });
                }
            },
            renderPreview: function (this: any, b?: any, helpers?: any) {
                var type: any = normalizeFanControlType(b.type);
                var label: any = b.label || b.entity || "Fan";
                var iconName: any = b.icon && b.icon !== "Auto" ? iconSlug(b.icon) : iconSlug(fanControlDefaultIcon(type));
                var iconHtml: any = '<span class="sp-btn-icon mdi mdi-' + iconName + '"></span>';
                if (type === "fan_speed") {
                    iconHtml +=
                        '<span class="sp-slider-preview"><span class="sp-slider-track">' +
                            '<span class="sp-slider-fill"></span>' +
                            '</span></span>';
                }
                const mode = type === "fan_control" ? supportingInformation(type, b.options) : "off";
                const directionTitle = type === "fan_direction" && additionalSupportingMode(b) === "title";
                return {
                    iconHtml: iconHtml,
                    labelEditable: !directionTitle,
                    labelHtml: cardBadgeLabelHtml(helpers, directionTitle ? "Reverse" : label, fanControlBadgeIcon(type),
                        type === "fan_speed" || mode === "speed" ? "80%"
                            : type === "fan_preset" || mode === "preset" ? "Sleep" : mode === "power" ? "On" : undefined),
                };
            },
        };
    }
    registry.register("fan_control", fanTypeFactory({ type: "fan_control", pickerKey: "fan_speed", hidden: true }));
    registry.register("fan_speed", fanTypeFactory({ type: "fan_speed" }));
    registry.register("fan_switch", fanTypeFactory({ type: "fan_switch", pickerKey: "fan_speed", hidden: true }));
    registry.register("fan_oscillate", fanTypeFactory({ type: "fan_oscillate", pickerKey: "fan_speed", hidden: true }));
    registry.register("fan_direction", fanTypeFactory({ type: "fan_direction", pickerKey: "fan_speed", hidden: true }));
    registry.register("fan_preset", fanTypeFactory({ type: "fan_preset", pickerKey: "fan_speed", hidden: true }));
}
