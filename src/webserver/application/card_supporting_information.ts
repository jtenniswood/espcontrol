import type { CardConfig } from "../contracts/types";
import { coverCommandMode } from "./config_cover_contract";
import { configOptionEnabled, configOptionValue, setConfigOptionValue } from "../model/config_primitives";
import { cardContractOptionSpec } from "./config_option_core";

const option = "supporting_information";
const labels: Record<string, string> = {
    off: "Off",
    brightness: "Brightness",
    temperature: "Colour Temperature",
    speed: "Speed",
    preset: "Preset",
    status: "Status",
    state: "Playback State",
    show: "Show",
    reading: "Live Reading",
    position: "Position",
    tilt: "Tilt",
    group: "Speaker Count",
    battery: "Battery",
    age: "Last loaded",
    image_age: "Image age",
    power: "Power state",
    finishes_at: "Finishes at",
    track_title: "Track title",
    apparent_temperature: "Feels like",
    humidity: "Humidity",
    temperature_humidity: "Temperature / Humidity",
    title: "Direction as title",
    source: "Source",
    player: "Destination Player",
    media_type: "Media Type",
};

const modalMediaModes = ["off", "state"];
// The first mode is the stored default. The dropdown independently puts Off first.
// Stable lists also let the editor detect changes without rebuilding an open select.
const modes = {
    none: [],
    reading: ["off", "reading"],
    value: ["show", "off"],
    status: ["off", "status"],
    cover: ["off", "status", "position"],
    coverDisplay: ["off", "status", "position", "tilt"],
    lighting: ["off", "brightness", "temperature", "power"],
    direction: ["title", "off", "status"],
    robotStatus: ["status", "off", "battery"],
    robotAction: ["off", "status", "battery"],
    playlist: ["off", "source", "player", "media_type"],
    position: ["off", "state", "track_title"],
    speakers: ["off", "group"],
    weather: ["off", "temperature", "apparent_temperature", "humidity", "temperature_humidity"],
    image: ["off", "age", "image_age"],
    camera: ["off", "age"],
} as const;

export function supportingInformation(type: string, options: unknown): string {
    const value = configOptionValue(options, option);
    const spec = cardContractOptionSpec(type, option);
    return spec?.values?.includes(value) && (type !== "media" || modalMediaModes.includes(value))
        ? value : spec?.defaultValue ?? "off";
}

export function normalizeSupportingInformation(type: string, options: unknown): string {
    const mode = supportingInformation(type, options);
    const defaultMode = cardContractOptionSpec(type, option)?.defaultValue ?? "off";
    return mode === defaultMode ? "" : setConfigOptionValue("", option, mode);
}

export function renderSupportingInformationSelect(
    panel: HTMLElement, helpers: any, options: readonly [string, string][], value: string,
    changed: (mode: string) => void,
) {
    const ordered = [...options].sort((left, right) => Number(right[1] === "Off") - Number(left[1] === "Off"));
    const control = helpers.selectField("Supporting Information", helpers.idPrefix + "supporting-information", ordered,
        value, function (this: HTMLSelectElement) {
            changed(this.value);
            helpers.renderDraft?.();
        });
    panel.appendChild(control.field);
}

export function renderSupportingInformation(panel: HTMLElement, card: any, helpers: any, onChange?: () => void) {
    const modes: string[] = card.type === "media" ? modalMediaModes : (cardContractOptionSpec(card.type, option)?.values ?? []);
    renderSupportingInformationSelect(panel, helpers, modes.map(mode => [mode, labels[mode] ?? mode]),
        supportingInformation(card.type, card.options), mode => {
            const defaultMode = cardContractOptionSpec(card.type, option)?.defaultValue ?? "off";
            card.options = setConfigOptionValue(card.options, option, mode === defaultMode ? "" : mode);
            helpers.saveField("options", card.options);
            onChange?.();
        });
}

export function additionalSupportingModes(card: Partial<CardConfig>): readonly string[] {
    const mode = card.sensor;
    switch (card.type || "") {
        case "": return mode ? modes.reading : modes.none;
        case "action":
            if (mode === "input_select.select_option" || mode === "select.select_option") return modes.value;
            return configOptionValue(card.options, "state_entity") ? modes.reading : modes.none;
        case "subpage": {
            const kind = configOptionValue(card.options, "subpage_kind");
            if (kind === "lights") return modes.lighting;
            if (kind === "media") return modalMediaModes;
            if (kind === "vacuum" || kind === "lawn_mower") return modes.robotAction;
            if (kind === "cover") return card.precision === "position" ? modes.none : modes.coverDisplay;
            if (["switch", "presence", "lock", "garage", "gate", "alarm"].includes(kind)) return modes.status;
            if (kind === "weather" || kind === "image")
                return additionalSupportingModes({ ...card, type: kind === "weather" && !configOptionEnabled(card.options, "weather_radar") ? "weather" : "image" });
            return mode && mode !== "indicator" ? modes.reading : modes.none;
        }
        case "sensor": case "local_sensor": return modes.reading;
        case "cover": return mode === "toggle" || coverCommandMode(mode) ? modes.cover : modes.none;
        case "fan_direction": return modes.direction;
        case "fan_switch": case "fan_oscillate": case "light_switch":
        case "alarm_action": return modes.status;
        case "internal": return mode === "push" ? modes.none : modes.status;
        case "lock": return mode === "lock" || mode === "unlock" ? modes.status : modes.none;
        case "fan_speed": case "fan_preset": case "light_brightness": case "light_temperature":
        case "slider": return modes.value;
        case "vacuum": case "lawn_mower":
            return mode === "status" ? modes.robotStatus : modes.robotAction;
        case "media":
            if (mode === "playlist") return modes.playlist;
            if (mode === "position") return modes.position;
            if (mode === "speaker_group") return modes.speakers;
            return mode === "play_pause" ? modalMediaModes : modes.none;
        case "weather": return !card.precision ? modes.weather : modes.none;
        case "image": return card.entity?.startsWith("image.") ? modes.image : modes.camera;
        default: return modes.none;
    }
}

export function additionalSupportingMode(card: Partial<CardConfig>, available = additionalSupportingModes(card)): string {
    if (!available.length) return "";
    const mode = configOptionValue(card.options, option);
    return available.includes(mode) ? mode : available[0] ?? "";
}

export function withSupportingMode(options: string, available: readonly string[], mode: string): string {
    if (!available.length) return options;
    const rest = setConfigOptionValue(options, option, "");
    if (mode === available[0] || !available.includes(mode)) return rest;
    return option + "=" + mode + (rest ? "," + rest : "");
}

export function preserveAdditionalSupportingInformation(card: Partial<CardConfig>, rawOptions: unknown): string {
    const available = additionalSupportingModes(card);
    let rest = card.options || "";
    if (!available.length) return rest;
    const type = card.type === "subpage" ? configOptionValue(card.options, "subpage_kind") : card.type;
    if (type === "vacuum" || type === "lawn_mower") {
        const battery = configOptionValue(rawOptions, "battery_entity").trim();
        if (/^sensor\.[a-z0-9_]+$/.test(battery)) rest = setConfigOptionValue(rest, "battery_entity", battery);
    }
    return withSupportingMode(rest, available, configOptionValue(rawOptions, option));
}

export function renderAdditionalSupportingInformation(
    panel: HTMLElement, card: CardConfig, helpers: any, available: readonly string[], changed: (mode: string) => void,
) {
    renderSupportingInformationSelect(panel, helpers,
        available.map(mode => [mode, additionalSupportingLabel(card.type === "subpage" ? configOptionValue(card.options, "subpage_kind") : card.type, mode)]),
        additionalSupportingMode(card, available), changed);
}

function additionalSupportingLabel(type: string, mode: string): string {
    if (mode === "show") return ({
        action: "Selected option", slider: "Current value", light_brightness: "Brightness",
        light_temperature: "Colour temperature", fan_speed: "Speed", fan_preset: "Preset",
    } as Record<string, string>)[type] ?? "Current value";
    if (mode === "status") return ({
        fan_switch: "Power state", light_switch: "Power state", internal: "Power state",
        fan_direction: "Direction", fan_oscillate: "Oscillation",
    } as Record<string, string>)[type] ?? "Status";
    if (mode === "reading") return ({
        "": "Active reading", action: "State entity reading", subpage: "State entity reading",
        sensor: "Sensor reading", local_sensor: "Local reading",
    } as Record<string, string>)[type] ?? "Live reading";
    return mode === "temperature" && type !== "lights" ? "Temperature" : labels[mode] ?? mode;
}

const samples: Record<string, string> = {
    brightness: "75%", power: "On", state: "Playing", group: "3 speakers", position: "40% open", tilt: "25% tilt",
    battery: "85%", temperature: "21 °C", age: "15 s", image_age: "3 min",
    apparent_temperature: "19 °C", humidity: "65%", temperature_humidity: "21 °C / 65%", track_title: "Track title",
};

export function additionalSupportingSample(card: Partial<CardConfig>, mode: string, reading = "42"): string {
    if (!mode || mode === "off") return "";
    if (card.type === "subpage") {
        const kind = configOptionValue(card.options, "subpage_kind");
        if (kind === "lights" && mode === "temperature") return "3000 K";
        if (kind === "alarm" && mode === "status") return "Disarmed";
    }
    if (mode === "reading") {
        const precision = card.type === "action" ? configOptionValue(card.options, "state_precision") : card.precision;
        const unit = card.type === "action" ? configOptionValue(card.options, "state_unit") : card.unit;
        return precision === "text" || precision === "icon" ? "Active" : reading + (unit ? " " + unit : "");
    }
    if (mode === "status") {
        switch (card.type === "subpage" ? configOptionValue(card.options, "subpage_kind") : card.type) {
            case "cover": case "garage": case "gate": return "Closing";
            case "presence": return "Detected";
            case "alarm_action": return "Disarmed";
            case "lock": return "Locked";
            case "fan_direction": return "Reverse";
            case "fan_oscillate": return "Oscillating";
            case "vacuum": return "Cleaning";
            case "lawn_mower": return "Mowing";
            default: return "On";
        }
    }
    return samples[mode] || "";
}
