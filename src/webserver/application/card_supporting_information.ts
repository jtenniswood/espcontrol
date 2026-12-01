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
};

export function supportingInformation(type: string, options: unknown): string {
    const value = configOptionValue(options, option);
    const spec = cardContractOptionSpec(type, option);
    return spec?.values?.includes(value) ? value : spec?.defaultValue ?? "off";
}

export function normalizeSupportingInformation(type: string, options: unknown): string {
    const mode = supportingInformation(type, options);
    const defaultMode = cardContractOptionSpec(type, option)?.defaultValue ?? "off";
    return mode === defaultMode ? "" : setConfigOptionValue("", option, mode);
}

export function renderSupportingInformation(panel: HTMLElement, card: any, helpers: any, onChange?: () => void) {
    const modes: string[] = cardContractOptionSpec(card.type, option)?.values ?? [];
    helpers.renderCardSegmentControl(panel, card, helpers, {
        label: "Supporting Information",
        options: modes.map(mode => [mode, labels[mode]]),
        value: () => supportingInformation(card.type, card.options),
        onSelect: (_card: any, _helpers: any, mode: string) => {
            const defaultMode = cardContractOptionSpec(card.type, option)?.defaultValue ?? "off";
            card.options = setConfigOptionValue(card.options, option, mode === defaultMode ? "" : mode);
            helpers.saveField("options", card.options);
            onChange?.();
        },
    });
}
