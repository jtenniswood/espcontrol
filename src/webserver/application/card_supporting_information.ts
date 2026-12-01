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
    age: "Snapshot Age",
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
        case "fan_switch": case "fan_direction": case "fan_oscillate": case "light_switch":
        case "alarm_action": return ["off", "status"];
        case "internal": return mode === "push" ? [] : ["off", "status"];
        case "lock": return mode === "lock" || mode === "unlock" ? ["off", "status"] : [];
        case "fan_speed": case "fan_preset": case "light_brightness": case "light_temperature":
        case "slider": return ["show", "off"];
        case "vacuum": case "lawn_mower":
            return mode === "status" ? ["off", "battery"] : ["off", "status", "battery"];
        case "media":
            if (mode === "playlist") return playlistSupportingModes;
            return mode === "speaker_group" ? ["off", "group"] : mode === "play_pause" || mode === "position"
                ? ["off", "state"] : [];
        case "weather": return !card.precision ? ["off", "temperature"] : [];
        case "image": return ["off", "age"];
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
    const rest = setConfigOptionValue(card.options, option, "");
    return mode === modes[0] ? rest : [option + "=" + mode, rest].filter(Boolean).join(",");
}

export function renderAdditionalSupportingInformation(panel: HTMLElement, card: any, helpers: any, changed: (mode: string) => void) {
    const modes = additionalSupportingModes(card);
    if (!modes.length) return;
    renderSupportingInformationSelect(panel, helpers,
        modes.map(mode => [mode, mode === "temperature" ? "Temperature" : labels[mode] ?? mode]),
        additionalSupportingMode(card), changed);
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
        battery: "85%", temperature: "21 °C", age: "15s" } as Record<string, string>)[mode] || "";
}
