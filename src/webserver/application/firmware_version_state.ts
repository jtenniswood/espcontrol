import { state } from "../state/app_instance";
import { isSpecificFirmwareVersion, firmwareVersionWithChannel, parseFirmwareReleaseChannel } from "./firmware_metadata";
import type { UiRuntimeState } from "./state";

export const DEVELOPMENT_FIRMWARE_LABEL = "Dev build";

export interface FirmwareVersionFeature {
    render(): void;
    set(version?: any): void;
    display(version?: any): string;
    label(): string;
    setInstalledRelease(release: unknown): void;
}

export function createFirmwareVersionFeature(
    runtime: UiRuntimeState,
    dependencies: {
        syncVersionSelect(): void;
        renderUpdateStatus(): void;
        stopInstallRefreshIfComplete(): void;
    },
): FirmwareVersionFeature {
    const els = runtime.els;
    // ── Firmware Version State ─────────────────────────────────────────────
    const checkingLabel = "Checking version...";
    const unknownLabel = "Version unknown";
    let installedRelease = "";
    function setInstalledRelease(release: unknown) {
        installedRelease = typeof release === "string" ? release : "";
        render();
    }
    function render() {
        if (!els.fwVersionLabel)
            return;
        els.fwVersionLabel.textContent = label();
    }
    function set(version?: any) {
        version = String(version == null ? "" : version).trim();
        if (!version)
            return;
        if (isSpecificFirmwareVersion(state.firmwareVersion) && !isSpecificFirmwareVersion(version))
            return;
        state.firmwareVersion = display(version);
        render();
        dependencies.syncVersionSelect();
        dependencies.renderUpdateStatus();
        dependencies.stopInstallRefreshIfComplete();
    }
    function display(version?: any) {
        version = String(version == null ? "" : version).trim();
        if (!version)
            return unknownLabel;
        if (version === unknownLabel)
            return unknownLabel;
        return isSpecificFirmwareVersion(version) ? version : DEVELOPMENT_FIRMWARE_LABEL;
    }
    function label() {
        if (!state.firmwareVersion && state.firmwareVersionRefreshPending) {
            return checkingLabel;
        }
        const version = display(state.firmwareVersion);
        if (!isSpecificFirmwareVersion(version) || !state.firmwareReleaseChannel)
            return version;
        const [savedVersion, savedChannel] = installedRelease.split("|");
        const channel = /^v0\.0\.0-nightly\.\d+$/.test(version) ? "Nightly" :
            (savedVersion === version ? parseFirmwareReleaseChannel(savedChannel) : null) ?? "Latest";
        const releaseDate = version === state.firmwareLatestVersion ? state.firmwareLatestReleaseDate : "";
        return firmwareVersionWithChannel(version, channel, releaseDate);
    }
    return {
        render,
        set,
        display,
        label,
        setInstalledRelease,
    };
}
