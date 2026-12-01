import { configOptionValue, setConfigOptionValue } from "../model/config_primitives";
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
    title: "Direction as title",
    source: "Source",
    player: "Destination Player",
    media_type: "Media Type",
};

const modalMediaModes = ["off", "state"];
const playlistSupportingModes = ["off", "source", "player", "media_type"];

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
        value, function (this: HTMLSelectElement) { changed(this.value); });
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

export function additionalSupportingModes(card: any): readonly string[] {
    const type = card.type || "";
    const mode = card.sensor || "";
    const options = card.options || "";
    switch (type) {
        case "": return mode ? ["off", "reading"] : [];
        case "action":
            if (mode === "input_select.select_option" || mode === "select.select_option")
                return ["show", "off"];
            return configOptionValue(options, "state_entity") ? ["off", "reading"] : [];
        case "subpage": return mode && mode !== "indicator" ? ["off", "reading"] : [];
        case "sensor": case "local_sensor": return ["off", "reading"];
        case "cover": return mode === "toggle" || ["open", "close", "stop", "set_position"].includes(mode)
                ? ["off", "status", "position"] : [];
        case "fan_direction": return ["title", "off", "status"];
        case "fan_switch": case "fan_oscillate": case "light_switch":
        case "alarm_action": return ["off", "status"];
        case "internal": return mode === "push" ? [] : ["off", "status"];
        case "lock": return mode === "lock" || mode === "unlock" ? ["off", "status"] : [];
        case "fan_speed": case "fan_preset": case "light_brightness": case "light_temperature":
        case "slider": return ["show", "off"];
        case "vacuum": case "lawn_mower":
            return mode === "status" ? ["status", "off", "battery"] : ["off", "status", "battery"];
        case "media":
            if (mode === "playlist") return playlistSupportingModes;
            if (mode === "position") return ["off", "state", "track_title"];
            return mode === "speaker_group" ? ["off", "group"] : mode === "play_pause" ? ["off", "state"] : [];
        case "weather": return !card.precision ? ["off", "temperature", "apparent_temperature", "humidity"] : [];
        case "image": return card.entity?.startsWith("image.") ? ["off", "age", "image_age"] : ["off", "age"];
        default: return [];
    }
}

export function additionalSupportingMode(card: any, rawOptions: unknown = card.options): string {
    const modes = additionalSupportingModes(card);
    const mode = configOptionValue(rawOptions, option);
    return modes.includes(mode) ? mode : modes[0] || "";
}

export function preserveAdditionalSupportingInformation(card: any, rawOptions: unknown): string {
    const modes = additionalSupportingModes(card);
    if (!modes.length) return card.options || "";
    const mode = additionalSupportingMode(card, rawOptions);
    let rest = setConfigOptionValue(card.options, option, "");
    if (card.type === "vacuum" || card.type === "lawn_mower") {
        const battery = configOptionValue(rawOptions, "battery_entity").trim();
        if (/^sensor\.[a-z0-9_]+$/.test(battery)) rest = setConfigOptionValue(rest, "battery_entity", battery);
    }
    return mode === modes[0] ? rest : [option + "=" + mode, rest].filter(Boolean).join(",");
}

export function renderAdditionalSupportingInformation(panel: HTMLElement, card: any, helpers: any, changed: (mode: string) => void) {
    const modes = additionalSupportingModes(card);
    if (!modes.length) return;
    renderSupportingInformationSelect(panel, helpers,
        modes.map(mode => [mode, additionalSupportingLabel(card.type, mode)]),
        additionalSupportingMode(card), changed);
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
    return mode === "temperature" ? "Temperature" : labels[mode] ?? mode;
}

export function additionalSupportingSample(card: any): string {
    const mode = additionalSupportingMode(card);
    if (mode === "reading") {
        const precision = card.type === "action" ? configOptionValue(card.options, "state_precision") : card.precision;
        const unit = card.type === "action" ? configOptionValue(card.options, "state_unit") : card.unit;
        return precision === "text" || precision === "icon" ? "Active" : "42" + (unit ? " " + unit : "");
    }
    if (mode === "status") {
        switch (card.type) {
            case "cover": return "Closing";
            case "alarm_action": return "Disarmed";
            case "lock": return "Locked";
            case "fan_direction": return "Reverse";
            case "fan_oscillate": return "Oscillating";
            case "vacuum": return "Cleaning";
            case "lawn_mower": return "Mowing";
            default: return "On";
        }
    }
    return ({ state: "Playing", group: "3 speakers", position: "40% open", tilt: "25% tilt",
        battery: "85%", temperature: "21 °C", age: "15 s", image_age: "3 min",
        apparent_temperature: "19 °C", humidity: "65%", track_title: "Track title" } as Record<string, string>)[mode] || "";
}
