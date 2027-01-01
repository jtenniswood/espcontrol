import { normalizeSensorOptions } from "./config_sensor_options";
import { preserveCardColorOptions } from "../model/config_primitives";
import {
    configOptionEnabled,
    configOptionValue,
    setConfigOptionValue,
} from "../model/config_primitives";
import {
    SENSOR_LARGE_NUMBERS_OPTION,
    SUBPAGE_KIND_OPTION,
    copyLargeNumbersOption,
    largeNumbersExplicitlyDisabled,
} from "./config_option_core";
    // ── Subpage Card Options ───────────────────────────────────────────
    function normalizeSubpageKind(this: any, value?: any) {
        value = String(value || "").trim();
        return subpagePresetDefaults(value) ? value : "";
    }
    function subpageKind(this: any, b?: any) {
        return normalizeSubpageKind(configOptionValue(b && b.options, SUBPAGE_KIND_OPTION));
    }
    var SUBPAGE_KIND_PRESET_DEFINITIONS: any = [
        { value: "", label: "Generic" },
        { value: "switch", label: "Switch", preset: { label: "Switch", icon: "Power Plug", entityDomains: ["light", "switch", "input_boolean", "fan"], placeholder: "e.g. switch.living_room" } },
        { value: "lights", label: "Lights", preset: { label: "Lighting", icon: "Lightbulb", entityDomains: ["light"], placeholder: "e.g. light.living_room" } },
        { value: "climate", label: "Climate", preset: { label: "Climate", icon: "Thermostat", entityDomains: ["climate"], placeholder: "e.g. climate.living_room" } },
        { value: "presence", label: "Presence", preset: { label: "Presence", icon: "Account", entityDomains: ["person", "device_tracker", "binary_sensor", "input_boolean"], placeholder: "e.g. person.jane" } },
        { value: "media", label: "Media", preset: { label: "Media", icon: "Speaker", entityDomains: ["media_player"], placeholder: "e.g. media_player.living_room" } },
        { value: "alarm", label: "Alarm", preset: { label: "Alarm", icon: "Security", entityDomains: ["alarm_control_panel"], placeholder: "e.g. alarm_control_panel.home" } },
        { value: "cover", label: "Cover", preset: { label: "Cover", icon: "Blinds", entityDomains: ["cover", "binary_sensor", "input_boolean", "sensor"], placeholder: "e.g. cover.office_blind" } },
        { value: "garage", label: "Garage Door", preset: { label: "Garage", icon: "Garage", entityDomains: ["cover"], placeholder: "e.g. cover.garage_door" } },
        { value: "gate", label: "Gate", preset: { label: "Gate", icon: "Gate", entityDomains: ["cover"], placeholder: "e.g. cover.driveway_gate" } },
        { value: "lock", label: "Lock", preset: { label: "Lock", icon: "Lock", entityDomains: ["lock"], placeholder: "e.g. lock.front_door" } },
        { value: "vacuum", label: "Vacuum", preset: { label: "Vacuum", icon: "Robot Vacuum", entityDomains: ["vacuum"], placeholder: "e.g. vacuum.downstairs" } },
        { value: "lawn_mower", label: "Lawn Mower", preset: { label: "Lawn Mower", icon: "Robot Mower", entityDomains: ["lawn_mower", "binary_sensor", "input_boolean", "sensor"], placeholder: "e.g. lawn_mower.backyard" } },
        { value: "weather", label: "Weather", preset: { label: "Weather", icon: "Weather Partly Cloudy", entityDomains: ["weather"], placeholder: "e.g. weather.home" } },
        { value: "sensor", label: "Sensor", preset: { label: "Sensor", icon: "Gauge", entityDomains: ["sensor", "binary_sensor", "text_sensor"], placeholder: "e.g. sensor.open_windows" } },
        { value: "image", label: "Camera/Image", preset: { label: "Camera", icon: "Camera", entityDomains: ["camera", "image"], placeholder: "e.g. camera.front_door" } },
    ];
    export function subpageHasOnIcon(kind: string): boolean {
        return ["switch", "lights", "presence", "climate", "garage", "gate", "lock"].includes(kind);
    }
    function subpageKindOptions(this: any) {
        return SUBPAGE_KIND_PRESET_DEFINITIONS.map(function (this: any, definition?: any) {
            return [definition.value, definition.label];
        });
    }
    function subpagePresetDefaults(this: any, kind?: any) {
        kind = String(kind || "").trim();
        for (var i: any = 0; i < SUBPAGE_KIND_PRESET_DEFINITIONS.length; i++) {
            var definition: any = SUBPAGE_KIND_PRESET_DEFINITIONS[i];
            if (definition.value === kind)
                return definition.preset || null;
        }
        return null;
    }
    const CLIMATE_SUBPAGE_NUMBERS: [string, string][] = [
        ["icon", "Icon"], ["actual", "Actual"], ["target", "Target"],
    ];
    const CLIMATE_SUBPAGE_LABELS: [string, string][] = [
        ["off", "Off"], ["label", "Auto"], ["status", "Status"],
        ["actual", "Actual temperature"], ["target", "Target temperature"],
        ["fan_mode", "Fan Mode"], ["preset", "Preset"],
    ];
    function subpageClimateDisplayMode(options: string, field: "number_display" | "label_display"): string {
        const modes = field === "number_display" ? CLIMATE_SUBPAGE_NUMBERS : CLIMATE_SUBPAGE_LABELS;
        const value = configOptionValue(options, field);
        return modes.some(([mode]) => mode === value) ? value : field === "number_display" ? "icon" : "off";
    }
    function subpageSensorPrecision(sensor: string, precision: string): string {
        return precision || (/^(binary_sensor|text_sensor|input_text)\./.test(sensor) ? "text" : "");
    }
    function savedSubpageEntity(button?: { type?: string; options?: string; entity?: string; sensor?: string }): string {
        // Older firmware reads the entity field and treats Sensor presets as indicators.
        return button?.type === "subpage" && subpageKind(button) === "sensor"
            ? (button.sensor || "")
            : (button?.entity || "");
    }
    function applySubpagePresetConfig(this: any, b?: any, forceDisplayDefaults?: any) {
        if (!b)
            return;
        const kind = subpageKind(b);
        var defaults: any = subpagePresetDefaults(kind);
        if (!defaults) {
            if (forceDisplayDefaults) {
                b.options = preserveCardColorOptions(b.options, "");
                b.precision = b.sensor = b.unit = b.entity = "";
            }
            return;
        }
        if (forceDisplayDefaults) {
            b.options = preserveCardColorOptions(b.options, "subpage_kind=" + kind + (kind === "image" ? ",image_label" : ""));
            b.precision = "";
            b.unit = "";
            b.sensor = "";
        }
        if (forceDisplayDefaults || !b.label)
            b.label = defaults.label;
        if (forceDisplayDefaults || !b.icon || b.icon === "Auto")
            b.icon = defaults.icon;
        const paired = b.sensor === "indicator" && subpageHasOnIcon(kind);
        if (forceDisplayDefaults || (!paired && (kind !== "sensor" || b.precision !== "icon"))) b.icon_on = "Auto";
        if (kind === "sensor") {
            if (!b.sensor || b.sensor === "indicator") {
                // A type change can inherit another preset's entity. Saved Sensor
                // presets may contain a manually entered entity from any domain.
                b.sensor = !forceDisplayDefaults || /^(sensor|binary_sensor|text_sensor|input_text)\./.test(b.entity || "")
                    ? (b.entity || "") : "";
            }
            b.precision = subpageSensorPrecision(b.sensor, b.precision);
            b.entity = "";
            return;
        }
        if (kind === "weather") {
            if (b.precision !== "wind" || configOptionValue(b.options, "wind_source") !== "sensors")
                b.sensor = "indicator";
            else if (b.sensor === "indicator") b.sensor = "";
            if (b.precision !== "rainfall") b.unit = "";
            return;
        }
        b.sensor = "indicator";
        b.unit = "";
        if (!(kind === "cover" && b.precision === "position") &&
            !(kind === "climate" && b.precision === "1")) b.precision = "";
    }
    function normalizeSubpageOptions(this: any, options?: any, sensor?: any, precision?: any) {
        var out: any = "";
        var kind: any = normalizeSubpageKind(configOptionValue(options, SUBPAGE_KIND_OPTION));
        if (kind)
            out = setConfigOptionValue(out, SUBPAGE_KIND_OPTION, kind);
        if (kind === "sensor") {
            const normalized = normalizeSensorOptions(options, precision);
            return normalized ? out + "," + normalized : out;
        }
        if (kind === "climate") {
            const number = subpageClimateDisplayMode(options, "number_display");
            const label = subpageClimateDisplayMode(options, "label_display");
            if (label !== "off") out = setConfigOptionValue(out, "label_display", label);
            if (number !== "icon") {
                out = setConfigOptionValue(out, "number_display", number);
                out = copyLargeNumbersOption(out, options);
            }
        }
        if (!kind && sensor && sensor !== "indicator" && precision !== "text" &&
            (configOptionEnabled(options, SENSOR_LARGE_NUMBERS_OPTION) || largeNumbersExplicitlyDisabled(options))) {
            out = copyLargeNumbersOption(out, options);
        }
        return preserveCardColorOptions(options, out);
    }
export {
    normalizeSubpageKind,
    CLIMATE_SUBPAGE_LABELS,
    CLIMATE_SUBPAGE_NUMBERS,
    subpageClimateDisplayMode,
    subpageKind,
    SUBPAGE_KIND_PRESET_DEFINITIONS,
    subpageKindOptions,
    subpagePresetDefaults,
    subpageSensorPrecision,
    savedSubpageEntity,
    applySubpagePresetConfig,
    normalizeSubpageOptions,
};
