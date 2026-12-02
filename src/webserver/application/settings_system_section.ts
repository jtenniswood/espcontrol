import { copyText } from "./clipboard_text";
import { resetAwareFetch } from "../api/reset_session";
import { aiLayoutAccessEnabled } from "../model/ai_layout_access";
import type { NativePanelConfigController } from "../controllers/native_panel_config_controller";
import { buildResetSettings } from "./settings_reset_section";
import { state } from "../state/app_instance";
import { normalizeHomeAssistantArtworkEndpointMode, normalizeHomeAssistantArtworkPort, normalizeHomeAssistantArtworkProtocol } from "../model/settings";
import type { UiRuntimeState } from "./state";
import {
    firmwareInfoFromPublicManifest,
    firmwareInfosFromPublicVersions,
    publicFirmwareManifestUrl,
    publicFirmwareVersionsUrl,
} from "./firmware_metadata";
import type { FirmwareVersionFeature } from "./firmware_version_state";
import type { FirmwareUpdateFeature } from "./firmware_update_state";
import type { C6FirmwareFeature } from "./c6_firmware_ui";
import type { ControlsShellFeature } from "./controls_shell";
import type { ApplicationApiFeature } from "./api";
import type { StateLoaderFeature } from "./state_loader_api";
import type { FirmwareUpdatePostApiFeature } from "./firmware_update_post_api";
import type { ArtworkPostApiFeature } from "./artwork_post_api";
import type { PublicFirmwareInstallFeature } from "./public_firmware_install";
import type { ControlsFieldsFeature } from "./controls_fields";
import { formatHomeAssistantArtworkEndpointStatus, type SettingsPageHelpersFeature } from "./settings_page_helpers";

const MCP_SETUP_GUIDE = "https://jtenniswood.github.io/espcontrol/guides/ai-layout-setup";

export interface SettingsSystemSectionActions {
    buildIdentityCard?(): HTMLElement;
    nativePanelConfig: Pick<NativePanelConfigController, "readSnapshot" | "writeAiLayoutAccess">;
    exportBackup(): void;
    importBackup(): void;
}

export interface SettingsSystemSectionFeature {
    buildSystemSettingsCards(...args: any[]): any;
}

export function createSettingsSystemSectionFeature(
    actions: SettingsSystemSectionActions,
    runtime: UiRuntimeState,
    firmwareVersion: FirmwareVersionFeature,
    firmwareUpdate: FirmwareUpdateFeature,
    c6Firmware: C6FirmwareFeature,
    shell: Pick<ControlsShellFeature, "createActionButton">,
    requestApi: Pick<ApplicationApiFeature, "getJsonQuietly" | "postFirmwareAutoUpdate" | "postFirmwareUpdateFrequency" | "postC6FirmwareAutoUpdate">,
    stateLoader: Pick<StateLoaderFeature, "refreshFirmwareVersion">,
    firmwarePostApi: FirmwareUpdatePostApiFeature,
    artworkPostApi: Pick<ArtworkPostApiFeature, "postHomeAssistantArtworkPort" | "postHomeAssistantArtworkProtocol" | "postHomeAssistantArtworkHost" | "postHomeAssistantArtworkEndpointMode">,
    publicFirmwareInstall: Pick<PublicFirmwareInstallFeature, "installPublicFirmwareViaWebOta">,
    fields: Pick<ControlsFieldsFeature, "fieldLabel" | "makeCollapsibleCard" | "toggleRow">,
    helpers: Pick<SettingsPageHelpersFeature, "disclosureBadge" | "inlineDisclosure" | "statusBadge" | "infoPanel">,
): SettingsSystemSectionFeature {
    const { fieldLabel, makeCollapsibleCard, toggleRow } = fields;
    const { disclosureBadge, inlineDisclosure, statusBadge, infoPanel } = helpers;
    const { createActionButton } = shell;
    const els = runtime.els;
    const { render: renderFirmwareVersion } = firmwareVersion;
    const {
        controlsVisible: firmwareUpdateControlsVisible,
        latestInstallAction: latestFirmwareInstallAction,
        latestInfo: latestFirmwareInfo,
        renderStatus: renderFirmwareUpdateStatus,
        clearWebOtaFallback: clearFirmwareWebOtaFallback,
        startInstallRefresh: startFirmwareInstallRefresh,
        scheduleWebOtaFallback: scheduleFirmwareWebOtaFallback,
        setPublicInfo: setPublicFirmwareInfo,
        setPublicVersions: setPublicFirmwareVersions,
        syncUi: syncFirmwareUpdateUi,
        syncPreviousUi: syncPreviousFirmwareUi,
        selectedPreviousInfo: selectedPreviousFirmwareInfo,
        syncVersionSelect: syncFirmwareVersionSelect,
    } = firmwareUpdate;
    const { updateKnownAvailable: c6FirmwareUpdateKnownAvailable, syncUi: syncC6FirmwareUi } = c6Firmware;
    const {
        postFirmwareUpdateInstall,
        postFirmwareUpdateCheck,
        postC6FirmwareUpdateInstall,
        postC6FirmwareUpdateCheck,
    } = firmwarePostApi;
    const { postHomeAssistantArtworkPort, postHomeAssistantArtworkProtocol, postHomeAssistantArtworkHost, postHomeAssistantArtworkEndpointMode } = artworkPostApi;
    const { installPublicFirmwareViaWebOta } = publicFirmwareInstall;
    function buildAiLayoutAccessCard(): HTMLElement {
        const body = document.createElement("div");
        const { row, input } = toggleRow("Allow AI layout access", "sp-set-ai-layout-access", false);
        const description = infoPanel(
            "sp-ai-layout-access-description",
            "Allow the EspControl connector to read this layout and draft changes for you to review. Use your own AI assistant to rearrange or resize cards on this display.",
        );
        input.setAttribute("aria-describedby", description.id);
        input.disabled = true;
        const status = document.createElement("p");
        status.className = "sp-mcp-status";
        status.setAttribute("role", "status");

        const guide = document.createElement("a");
        guide.id = "sp-mcp-guide";
        guide.href = MCP_SETUP_GUIDE;
        guide.target = "_blank";
        guide.rel = "noopener noreferrer";
        guide.textContent = "Setup guide for your AI client";

        const connection = document.createElement("div");
        connection.className = "sp-mcp-setup";
        connection.hidden = true;

        const address = new URL("/api/v1/espdesktop/mcp", window.location.href).href;
        const url = document.createElement("input");
        url.id = "sp-mcp-url";
        url.className = "sp-input";
        url.readOnly = true;
        url.value = address;
        const urlLabel = document.createElement("label");
        urlLabel.htmlFor = url.id;
        urlLabel.textContent = "Server URL";
        const urlRow = document.createElement("div");
        urlRow.className = "sp-mcp-field";
        const copyUrl = createActionButton("sp-fw-btn", "Copy URL");
        urlRow.append(url, copyUrl);

        const key = document.createElement("input");
        key.id = "sp-mcp-key";
        key.className = "sp-input";
        key.type = "password";
        key.readOnly = true;
        key.autocomplete = "off";
        key.addEventListener("blur", () => { key.type = "password"; });
        key.hidden = true;
        const keyLabel = document.createElement("span");
        keyLabel.id = "sp-mcp-key-label";
        keyLabel.textContent = "Connection key";
        key.setAttribute("aria-labelledby", keyLabel.id);
        const keyRow = document.createElement("div");
        keyRow.className = "sp-mcp-field";
        const copyKey = createActionButton("sp-fw-btn", "Copy key");
        copyKey.hidden = true;
        const generate = createActionButton("sp-fw-btn", "Generate key");
        keyRow.append(key, copyKey, generate);

        const prompt = document.createElement("textarea");
        prompt.className = "sp-input sp-textarea";
        prompt.readOnly = true;
        prompt.hidden = true;
        prompt.setAttribute("aria-label", "Setup prompt");
        prompt.value = `Help me connect my EspControl display as an MCP server named espdesktop. The Streamable HTTP URL is ${address}. Follow the setup guide at ${MCP_SETUP_GUIDE} for my AI client, and tell me where to enter the connection key as a bearer token. I will enter the key myself in the client settings. Once connected, read the home-screen layout and summarize the cards.`;
        const copyPrompt = createActionButton("sp-fw-btn", "Copy setup prompt");

        async function copyField(field: HTMLInputElement | HTMLTextAreaElement, label: string) {
            const value = field.value;
            if (!value) return;
            if (await copyText(document, value)) {
                status.textContent = `${label} copied.`;
            } else if (input.checked && field.value === value) {
                field.hidden = false;
                if (field === key) key.type = "text";
                field.focus();
                field.select();
                status.textContent = `Use your browser’s Copy command to copy the selected ${label.toLowerCase()}.`;
            }
        }
        copyUrl.addEventListener("click", () => void copyField(url, "Server URL"));
        copyKey.addEventListener("click", () => void copyField(key, "Connection key"));
        copyPrompt.addEventListener("click", () => void copyField(prompt, "Setup prompt"));

        function clearKey() {
            key.value = "";
            key.type = "password";
            key.hidden = true;
            copyKey.hidden = true;
            generate.textContent = "Generate key";
        }

        let pairing = false;
        generate.addEventListener("click", async () => {
            if (pairing || !input.checked || input.disabled) return;
            pairing = true;
            input.disabled = true;
            generate.disabled = true;
            status.textContent = "Generating connection key…";
            try {
                const response = await resetAwareFetch("/api/v1/espdesktop/key", {
                    method: "POST", credentials: "include", headers: { "X-EspControl-Request": "espdesktop-key" },
                });
                if (!response.ok) throw new Error("Could not generate a connection key.");
                const value: unknown = (await response.json()).key;
                if (typeof value !== "string" || !/^[a-f0-9]{32}$/.test(value)) throw new Error("Invalid connection key.");
                key.value = value;
                key.hidden = false;
                copyKey.hidden = false;
                generate.textContent = "Generate new key";
                status.textContent = "Enter the key in your AI client’s settings. A new key replaces the previous one.";
            } catch {
                status.textContent = "Could not generate a key. Check that your display firmware supports the on-device server.";
            } finally {
                pairing = false;
                input.disabled = false;
                generate.disabled = false;
            }
        });
        connection.append(urlLabel, urlRow, keyLabel, keyRow, copyPrompt, prompt);
        body.append(row, description, guide, connection, status);

        let refreshing = false;
        let saving = false;
        async function refresh(): Promise<void> {
            if (refreshing || saving || pairing) return;
            refreshing = true;
            input.disabled = true;
            try {
                const snapshot = await actions.nativePanelConfig.readSnapshot();
                if (!snapshot) {
                    connection.hidden = true;
                    clearKey();
                    status.textContent = "This firmware does not support AI layout access.";
                    return;
                }
                input.checked = aiLayoutAccessEnabled(snapshot.document);
                connection.hidden = !input.checked;
                if (!input.checked) { clearKey(); prompt.hidden = true; }
                input.disabled = false;
            } catch {
                status.textContent = "Could not read this setting. Close and reopen it to try again.";
            } finally {
                refreshing = false;
            }
        }

        input.addEventListener("change", async () => {
            if (input.disabled) return;
            saving = true;
            input.disabled = true;
            try {
                const saved = await actions.nativePanelConfig.writeAiLayoutAccess(input.checked);
                status.textContent = saved === "saved" || saved === "mirror-failed"
                    ? "" : "Could not save AI layout access.";
            } catch {
                status.textContent = "Could not save AI layout access.";
            } finally {
                saving = false;
            }
            await refresh();
        });
        const card: HTMLElement = makeCollapsibleCard("MCP Server", body, true);
        // Collapsible cards update their class before this click listener runs.
        card.querySelector(".card-header")?.addEventListener("click", () => {
            if (!card.classList.contains("collapsed")) {
                status.textContent = "";
                void refresh();
            }
        });
        return card;
    }

    // ── Settings System Section ────────────────────────────────────────
    function buildSystemSettingsCards(this: any) {
        var backupBody: any = document.createElement("div");
        var backupRow: any = document.createElement("div");
        backupRow.className = "sp-backup-btns";
        var exportBtn: any = createActionButton("sp-backup-btn", "Export", "download");
        exportBtn.addEventListener("click", actions.exportBackup);
        backupRow.appendChild(exportBtn);
        var importBtn: any = createActionButton("sp-backup-btn", "Import", "upload");
        importBtn.addEventListener("click", actions.importBackup);
        backupRow.appendChild(importBtn);
        backupBody.appendChild(backupRow);
        var backupCard: any = makeCollapsibleCard("Backup", backupBody, true);
        var fwBody: any = document.createElement("div");
        var fwOverview: any = document.createElement("div");
        fwOverview.className = "sp-fw-overview";
        var fwCurrentRow: any = document.createElement("div");
        fwCurrentRow.className = "sp-fw-row sp-fw-info-row";
        var fwCurrentLabel: any = document.createElement("span");
        fwCurrentLabel.className = "sp-fw-label";
        fwCurrentLabel.textContent = "Current version";
        var fwVersionLabel: any = document.createElement("span");
        fwVersionLabel.className = "sp-fw-version";
        fwCurrentRow.appendChild(fwCurrentLabel);
        fwCurrentRow.appendChild(fwVersionLabel);
        els.fwVersionLabel = fwVersionLabel;
        renderFirmwareVersion();
        var fwLatestRow: any = document.createElement("div");
        fwLatestRow.className = "sp-fw-row sp-fw-info-row";
        var fwLatestLabel: any = document.createElement("span");
        fwLatestLabel.className = "sp-fw-label";
        fwLatestLabel.textContent = "Available version";
        var fwLatestValue: any = document.createElement("span");
        fwLatestValue.className = "sp-fw-version";
        fwLatestRow.appendChild(fwLatestLabel);
        fwLatestRow.appendChild(fwLatestValue);
        els.fwLatestVersion = fwLatestValue;
        fwOverview.appendChild(fwCurrentRow);
        fwOverview.appendChild(fwLatestRow);
        var fwActions: any = document.createElement("div");
        fwActions.className = "sp-fw-actions sp-fw-actions-full";
        els.fwActions = fwActions;
        var fwCheckBtn: any = createActionButton("sp-fw-btn", "Check for Update");
        fwCheckBtn.addEventListener("click", function (this: any) {
            if (!firmwareUpdateControlsVisible())
                return;
            state.firmwareInstallError = "";
            state.firmwareInstallStatus = "";
            var installAction: any = latestFirmwareInstallAction();
            if (installAction !== "check") {
                var latestInfo: any = latestFirmwareInfo();
                state.firmwareInstallTargetVersion = latestInfo && latestInfo.latest_version ?
                    latestInfo.latest_version :
                    state.firmwareLatestVersion;
                state.firmwareInstallPostPending = installAction === "check_then_install";
                state.firmwareChecking = false;
                if (installAction === "install") {
                    state.firmwareUpdateState = "INSTALLING";
                    renderFirmwareUpdateStatus();
                    clearFirmwareWebOtaFallback();
                    postFirmwareUpdateInstall();
                    startFirmwareInstallRefresh();
                }
                else {
                    state.firmwareUpdateState = "INSTALLING";
                    state.firmwareInstallStatus = "Checking update before install\u2026";
                    renderFirmwareUpdateStatus();
                    postFirmwareUpdateCheck();
                    scheduleFirmwareWebOtaFallback();
                    startFirmwareInstallRefresh();
                }
                return;
            }
            state.firmwareChecking = true;
            renderFirmwareUpdateStatus();
            postFirmwareUpdateCheck();
            requestApi.getJsonQuietly(publicFirmwareManifestUrl(), function (this: any, d?: any) {
                setPublicFirmwareInfo(firmwareInfoFromPublicManifest(d));
            }, { credentials: "omit" });
            requestApi.getJsonQuietly(publicFirmwareVersionsUrl(), function (this: any, d?: any) {
                setPublicFirmwareVersions(firmwareInfosFromPublicVersions(d));
            }, { credentials: "omit" });
            setTimeout(function (this: any) {
                state.firmwareChecking = false;
                stateLoader.refreshFirmwareVersion();
                renderFirmwareUpdateStatus();
            }, 10000);
        });
        fwActions.appendChild(fwCheckBtn);
        els.fwCheckBtn = fwCheckBtn;
        fwOverview.appendChild(fwActions);
        var fwStatus: any = document.createElement("div");
        fwStatus.className = "sp-fw-status";
        fwOverview.appendChild(fwStatus);
        els.fwStatus = fwStatus;
        renderFirmwareUpdateStatus();
        var firmwareSubpanels: any = document.createElement("div");
        firmwareSubpanels.className = "sp-fw-subpanels";
        var firmwareUpdatesBadge: any = disclosureBadge("Update available", "Firmware update available");
        var firmwareUpdatesPanel: any = inlineDisclosure("Firmware updates", fwOverview, false, firmwareUpdatesBadge);
        firmwareUpdatesPanel.id = "sp-fw-updates-panel";
        els.firmwareUpdatesBadge = firmwareUpdatesBadge;
        firmwareSubpanels.appendChild(firmwareUpdatesPanel);
        var autoUpdateBody: any = document.createElement("div");
        var autoUpdateToggle: any = toggleRow("Auto Update", "sp-set-auto-update", state.autoUpdate);
        autoUpdateBody.appendChild(autoUpdateToggle.row);
        autoUpdateToggle.input.addEventListener("change", function (this: any) {
            if (!firmwareUpdateControlsVisible()) {
                syncFirmwareUpdateUi();
                return;
            }
            state.autoUpdate = this.checked;
            requestApi.postFirmwareAutoUpdate(state.autoUpdate);
            syncFirmwareUpdateUi();
        });
        els.setAutoUpdateRow = autoUpdateToggle.row;
        els.setAutoUpdate = autoUpdateToggle.input;
        var freqWrap: any = document.createElement("div");
        freqWrap.className = "sp-field";
        freqWrap.style.display = state.autoUpdate ? "" : "none";
        freqWrap.appendChild(fieldLabel("Update Frequency", "sp-set-update-freq"));
        var freqSelect: any = document.createElement("select");
        freqSelect.className = "sp-select";
        freqSelect.id = "sp-set-update-freq";
        state.updateFreqOptions.forEach(function (this: any, opt?: any) {
            var o: any = document.createElement("option");
            o.value = opt;
            o.textContent = opt;
            freqSelect.appendChild(o);
        });
        freqSelect.value = state.updateFrequency;
        freqSelect.addEventListener("change", function (this: any) {
            if (!firmwareUpdateControlsVisible())
                return;
            state.updateFrequency = this.value;
            requestApi.postFirmwareUpdateFrequency(state.updateFrequency);
        });
        freqWrap.appendChild(freqSelect);
        autoUpdateBody.appendChild(freqWrap);
        els.updateFreqWrap = freqWrap;
        els.setUpdateFreq = freqSelect;
        var autoUpdateBadge: any = disclosureBadge("On", "Automatic firmware updates on");
        var autoUpdatePanel: any = inlineDisclosure("Auto updates", autoUpdateBody, false, autoUpdateBadge);
        autoUpdatePanel.id = "sp-fw-auto-panel";
        els.autoUpdateBadge = autoUpdateBadge;
        els.autoUpdatePanel = autoUpdatePanel;
        firmwareSubpanels.appendChild(autoUpdatePanel);
        var wifiFirmwareBody: any = document.createElement("div");
        var c6CurrentRow: any = document.createElement("div");
        c6CurrentRow.className = "sp-fw-row sp-fw-info-row";
        var c6CurrentLabel: any = document.createElement("span");
        c6CurrentLabel.className = "sp-fw-label";
        c6CurrentLabel.textContent = "Current";
        var c6CurrentValue: any = document.createElement("span");
        c6CurrentValue.className = "sp-fw-version";
        c6CurrentRow.appendChild(c6CurrentLabel);
        c6CurrentRow.appendChild(c6CurrentValue);
        wifiFirmwareBody.appendChild(c6CurrentRow);
        els.c6FirmwareCurrent = c6CurrentValue;
        var c6LatestRow: any = document.createElement("div");
        c6LatestRow.className = "sp-fw-row sp-fw-info-row";
        var c6LatestLabel: any = document.createElement("span");
        c6LatestLabel.className = "sp-fw-label";
        c6LatestLabel.textContent = "Available";
        var c6LatestValue: any = document.createElement("span");
        c6LatestValue.className = "sp-fw-version";
        c6LatestRow.appendChild(c6LatestLabel);
        c6LatestRow.appendChild(c6LatestValue);
        wifiFirmwareBody.appendChild(c6LatestRow);
        els.c6FirmwareLatest = c6LatestValue;
        var c6AutoUpdateToggle: any = toggleRow("Auto Update", "sp-set-c6-auto-update", state.c6FirmwareAutoUpdate);
        c6AutoUpdateToggle.input.addEventListener("change", function (this: any) {
            if (!state.c6FirmwareAutoUpdateSupported) {
                syncC6FirmwareUi();
                return;
            }
            state.c6FirmwareAutoUpdate = this.checked;
            requestApi.postC6FirmwareAutoUpdate(state.c6FirmwareAutoUpdate);
            syncC6FirmwareUi();
        });
        wifiFirmwareBody.appendChild(c6AutoUpdateToggle.row);
        els.c6FirmwareAutoUpdateRow = c6AutoUpdateToggle.row;
        els.c6FirmwareAutoUpdate = c6AutoUpdateToggle.input;
        var c6Actions: any = document.createElement("div");
        c6Actions.className = "sp-fw-actions sp-fw-actions-full";
        var c6UpdateBtn: any = createActionButton("sp-fw-btn", "Check for Update");
        c6UpdateBtn.addEventListener("click", function (this: any) {
            if (!state.c6FirmwareUpdateControlsSupported)
                return;
            if (c6FirmwareUpdateKnownAvailable() && state.c6FirmwareInstallControlsSupported) {
                state.c6FirmwareInstalling = true;
                state.c6FirmwareChecking = false;
                syncC6FirmwareUi();
                postC6FirmwareUpdateInstall();
                setTimeout(function (this: any) {
                    stateLoader.refreshFirmwareVersion();
                }, 5000);
                return;
            }
            state.c6FirmwareChecking = true;
            syncC6FirmwareUi();
            postC6FirmwareUpdateCheck();
            setTimeout(function (this: any) {
                state.c6FirmwareChecking = false;
                stateLoader.refreshFirmwareVersion();
                syncC6FirmwareUi();
            }, 10000);
        });
        c6Actions.appendChild(c6UpdateBtn);
        wifiFirmwareBody.appendChild(c6Actions);
        els.c6FirmwareUpdateBtn = c6UpdateBtn;
        var c6Status: any = document.createElement("div");
        c6Status.className = "sp-fw-status";
        wifiFirmwareBody.appendChild(c6Status);
        els.c6FirmwareStatus = c6Status;
        var c6Badge: any = disclosureBadge("Update available", "WiFi firmware update available");
        var wifiFirmwarePanel: any = inlineDisclosure("WiFi firmware", wifiFirmwareBody, false, c6Badge);
        wifiFirmwarePanel.id = "sp-fw-wifi-panel";
        els.c6FirmwareBadge = c6Badge;
        els.c6FirmwareCard = wifiFirmwarePanel;
        firmwareSubpanels.appendChild(wifiFirmwarePanel);
        var previousFirmwareBody: any = document.createElement("div");
        var fwVersionField: any = document.createElement("div");
        fwVersionField.className = "sp-field sp-fw-version-field";
        fwVersionField.appendChild(fieldLabel("Version", "sp-set-firmware-version"));
        var fwVersionSelect: any = document.createElement("select");
        fwVersionSelect.className = "sp-select";
        fwVersionSelect.id = "sp-set-firmware-version";
        fwVersionSelect.addEventListener("change", function (this: any) {
            state.firmwareSelectedVersion = this.value;
            syncPreviousFirmwareUi();
        });
        fwVersionField.appendChild(fwVersionSelect);
        previousFirmwareBody.appendChild(fwVersionField);
        els.fwVersionField = fwVersionField;
        els.fwVersionSelect = fwVersionSelect;
        var previousFirmwareActions: any = document.createElement("div");
        previousFirmwareActions.className = "sp-fw-previous-actions";
        var previousFirmwareInstallBtn: any = createActionButton("sp-fw-btn", "Install");
        previousFirmwareInstallBtn.addEventListener("click", function (this: any) {
            var info: any = selectedPreviousFirmwareInfo();
            if (!info || !firmwareUpdateControlsVisible())
                return;
            if (!window.confirm("Install older firmware " + info.latest_version + "? The display will restart during installation.")) {
                return;
            }
            installPublicFirmwareViaWebOta(info);
        });
        previousFirmwareActions.appendChild(previousFirmwareInstallBtn);
        previousFirmwareBody.appendChild(previousFirmwareActions);
        els.fwPreviousInstallBtn = previousFirmwareInstallBtn;
        var previousFirmwarePanel: any = inlineDisclosure("Previous firmware", previousFirmwareBody, false);
        previousFirmwarePanel.id = "sp-fw-previous-panel";
        els.fwPreviousPanel = previousFirmwarePanel;
        firmwareSubpanels.appendChild(previousFirmwarePanel);
        fwBody.appendChild(firmwareSubpanels);
        var firmwareCardBadge: any = statusBadge("Firmware update available", "Update available");
        firmwareCardBadge.className = "sp-card-badge sp-hidden";
        els.firmwareCardBadge = firmwareCardBadge;
        var firmwareCard: any = makeCollapsibleCard("Firmware", fwBody, true, firmwareCardBadge);
        syncFirmwareVersionSelect();
        syncFirmwareUpdateUi();
        syncC6FirmwareUi();
        stateLoader.refreshFirmwareVersion();
        var homeAssistantSettingsBody: any = document.createElement("div");
        var haModeField: any = document.createElement("div");
        haModeField.className = "sp-field";
        haModeField.appendChild(fieldLabel("Connection", "sp-set-ha-artwork-endpoint-mode"));
        var haModeSelect: any = document.createElement("select");
        haModeSelect.className = "sp-select";
        haModeSelect.id = "sp-set-ha-artwork-endpoint-mode";
        ["Automatic", "Manual"].forEach(function (option: any) {
            var item: any = document.createElement("option");
            item.value = option;
            item.textContent = option;
            haModeSelect.appendChild(item);
        });
        haModeSelect.value = normalizeHomeAssistantArtworkEndpointMode(
            state.homeAssistantArtworkEndpointMode,
            state.homeAssistantArtworkProtocol,
            state.coverArtHomeAssistantPort);
        haModeSelect.addEventListener("change", function (this: any) {
            state.homeAssistantArtworkEndpointMode = normalizeHomeAssistantArtworkEndpointMode(
                this.value, state.homeAssistantArtworkProtocol, state.coverArtHomeAssistantPort);
            this.value = state.homeAssistantArtworkEndpointMode;
            postHomeAssistantArtworkEndpointMode(state.homeAssistantArtworkEndpointMode);
            syncHomeAssistantEndpointFields();
        });
        haModeField.appendChild(haModeSelect);
        homeAssistantSettingsBody.appendChild(haModeField);
        els.setHomeAssistantArtworkEndpointMode = haModeSelect;
        var haStatus: any = infoPanel("sp-ha-artwork-endpoint-status", "");
        var haStatusText: any = haStatus.lastElementChild;
        haStatusText.textContent = "Home Assistant artwork endpoint:";
        haStatusText.appendChild(document.createTextNode(" "));
        var haStatusOutput: any = document.createElement("code");
        haStatusOutput.textContent = formatHomeAssistantArtworkEndpointStatus(state.homeAssistantArtworkEndpointStatus);
        haStatusText.appendChild(haStatusOutput);
        haStatusText.appendChild(document.createTextNode("."));
        homeAssistantSettingsBody.appendChild(haStatus);
        els.homeAssistantArtworkEndpointStatus = haStatus;
        els.homeAssistantArtworkEndpointStatusOutput = haStatusOutput;
        var haHealth: any = document.createElement("p");
        haHealth.id = "sp-ha-artwork-endpoint-health";
        haHealth.textContent = state.homeAssistantArtworkEndpointHealth;
        haHealth.hidden = !state.homeAssistantArtworkEndpointHealth;
        homeAssistantSettingsBody.appendChild(haHealth);
        els.homeAssistantArtworkEndpointHealth = haHealth;
        var haProtocolField: any = document.createElement("div");
        haProtocolField.className = "sp-field";
        haProtocolField.appendChild(fieldLabel("Home Assistant Protocol", "sp-set-ha-artwork-protocol"));
        var haProtocolSelect: any = document.createElement("select");
        haProtocolSelect.className = "sp-select";
        haProtocolSelect.id = "sp-set-ha-artwork-protocol";
        ["http", "https"].forEach(function (this: any, option?: any) {
            var item: any = document.createElement("option");
            item.value = option;
            item.textContent = option;
            haProtocolSelect.appendChild(item);
        });
        haProtocolSelect.value = normalizeHomeAssistantArtworkProtocol(state.homeAssistantArtworkProtocol);
        haProtocolSelect.addEventListener("change", function (this: any) {
            state.homeAssistantArtworkProtocol = normalizeHomeAssistantArtworkProtocol(this.value);
            this.value = state.homeAssistantArtworkProtocol;
            postHomeAssistantArtworkProtocol(state.homeAssistantArtworkProtocol);
        });
        haProtocolField.appendChild(haProtocolSelect);
        homeAssistantSettingsBody.appendChild(haProtocolField);
        els.setHomeAssistantArtworkProtocol = haProtocolSelect;
        els.setHomeAssistantArtworkProtocolField = haProtocolField;
        var haHostField: any = document.createElement("div");
        haHostField.className = "sp-field";
        haHostField.appendChild(fieldLabel("Home Assistant Host", "sp-set-ha-artwork-host"));
        var haHostInput: any = document.createElement("input");
        haHostInput.className = "sp-input";
        haHostInput.id = "sp-set-ha-artwork-host";
        haHostInput.type = "text";
        haHostInput.maxLength = 253;
        haHostInput.autocomplete = "url";
        haHostInput.placeholder = "e.g. homeassistant.local";
        haHostInput.value = state.homeAssistantArtworkHost;
        haHostInput.addEventListener("change", function (this: any) {
            state.homeAssistantArtworkHost = String(this.value || "").trim().slice(0, 253);
            this.value = state.homeAssistantArtworkHost;
            postHomeAssistantArtworkHost(state.homeAssistantArtworkHost);
        });
        haHostField.appendChild(haHostInput);
        homeAssistantSettingsBody.appendChild(haHostField);
        els.setHomeAssistantArtworkHost = haHostInput;
        els.setHomeAssistantArtworkHostField = haHostField;
        var haPortField: any = document.createElement("div");
        haPortField.className = "sp-field";
        haPortField.appendChild(fieldLabel("Home Assistant Port", "sp-set-ha-artwork-port"));
        var haPortInput: any = document.createElement("input");
        haPortInput.className = "sp-input sp-input--no-stepper";
        haPortInput.id = "sp-set-ha-artwork-port";
        haPortInput.type = "number";
        haPortInput.min = "1";
        haPortInput.max = "65535";
        haPortInput.step = "1";
        haPortInput.inputMode = "numeric";
        haPortInput.value = String(normalizeHomeAssistantArtworkPort(state.coverArtHomeAssistantPort));
        haPortInput.addEventListener("change", function (this: any) {
            state.coverArtHomeAssistantPort = normalizeHomeAssistantArtworkPort(this.value);
            this.value = String(state.coverArtHomeAssistantPort);
            postHomeAssistantArtworkPort(state.coverArtHomeAssistantPort);
        });
        haPortField.appendChild(haPortInput);
        homeAssistantSettingsBody.appendChild(haPortField);
        els.setCoverArtHomeAssistantPort = haPortInput;
        els.setCoverArtHomeAssistantPortField = haPortField;
        function syncHomeAssistantEndpointFields() {
            var manualEndpoint: any = state.homeAssistantArtworkEndpointMode === "Manual";
            haProtocolField.classList.toggle("sp-hidden", !manualEndpoint);
            haPortField.classList.toggle("sp-hidden", !manualEndpoint);
            haHostField.classList.toggle("sp-hidden", !manualEndpoint);
            haProtocolSelect.disabled = !manualEndpoint;
            haPortInput.disabled = !manualEndpoint;
            haHostInput.disabled = !manualEndpoint;
        }
        syncHomeAssistantEndpointFields();
        var homeAssistantSettingsCard: any = makeCollapsibleCard("Home Assistant Settings", homeAssistantSettingsBody, true);
        return {
            identityCard: actions.buildIdentityCard?.(),
            backupCard: backupCard,
            aiLayoutAccessCard: buildAiLayoutAccessCard(),
            resetCard: buildResetSettings(actions.exportBackup, makeCollapsibleCard, infoPanel),
            firmwareCard: firmwareCard,
            homeAssistantSettingsCard: homeAssistantSettingsCard,
        };
    }
    return {
        buildSystemSettingsCards,
    };
}
