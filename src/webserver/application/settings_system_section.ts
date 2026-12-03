import { copyText } from "./clipboard_text";
import type { PanelConfigDocument } from "../model/panel_config";
import { aiLayoutAccessEnabled } from "../model/ai_layout_access";
import type { NativePanelConfigController } from "../controllers/native_panel_config_controller";
import { buildResetSettings } from "./settings_reset_section";
import { buildDiagnosticsCard } from "./settings_diagnostics";
import { state } from "../state/app_instance";
import { ENTITY_CATALOG } from "../generated/entity_catalog";
import { syncNotificationSettingsUi } from "./notification_settings_ui";
import { normalizeHomeAssistantArtworkEndpointMode, normalizeHomeAssistantArtworkPort, normalizeHomeAssistantArtworkProtocol, parseNotificationImageFit, parseNotificationTimeout } from "../model/settings";
import type { UiRuntimeState } from "./state";
import {
    firmwareReleaseChannelPaths,
    parseFirmwareReleaseChannel,
    firmwareChannelLabel,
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
    buildWifiCard?(): HTMLElement;
    buildIdentityCard?(): HTMLElement;
    nativePanelConfig: Pick<NativePanelConfigController, "readSnapshot" | "writeAiLayoutAccess">;
    exportBackup(): void;
    importBackup(): void;
}

export interface SettingsSystemSectionFeature {
    syncAiLayoutAccessBadge(document: PanelConfigDocument | null): void;
    buildSystemSettingsCards(...args: any[]): any;
}

export function createSettingsSystemSectionFeature(
    actions: SettingsSystemSectionActions,
    runtime: UiRuntimeState,
    firmwareVersion: FirmwareVersionFeature,
    firmwareUpdate: FirmwareUpdateFeature,
    c6Firmware: C6FirmwareFeature,
    shell: Pick<ControlsShellFeature, "createActionButton">,
    requestApi: Pick<ApplicationApiFeature, "getJsonFirst" | "getJsonQuietly" | "postNumber" | "postSelect" | "post" | "postSwitch" | "postFirmwareAutoUpdate" | "postFirmwareUpdateFrequency" | "postC6FirmwareAutoUpdate">,
    stateLoader: Pick<StateLoaderFeature, "refreshFirmwareVersion">,
    firmwarePostApi: FirmwareUpdatePostApiFeature,
    artworkPostApi: Pick<ArtworkPostApiFeature, "postHomeAssistantArtworkPort" | "postHomeAssistantArtworkProtocol" | "postHomeAssistantArtworkHost" | "postHomeAssistantArtworkEndpointMode" | "readHomeAssistantArtworkEndpointState">,
    publicFirmwareInstall: Pick<PublicFirmwareInstallFeature, "installPublicFirmwareViaWebOta">,
    fields: Pick<ControlsFieldsFeature, "fieldLabel" | "fieldWithControl" | "makeCollapsibleCard" | "selectField" | "toggleRow">,
    helpers: Pick<SettingsPageHelpersFeature, "disclosureBadge" | "inlineDisclosure" | "statusBadge" | "infoPanel">,
): SettingsSystemSectionFeature {
    const { fieldLabel, fieldWithControl, makeCollapsibleCard, selectField, toggleRow } = fields;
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
    let aiLayoutAccess = false;
    let aiLayoutAccessBadge: HTMLElement | undefined;
    function syncAiLayoutAccessBadge(document: PanelConfigDocument | null): void {
        aiLayoutAccess = !!document && aiLayoutAccessEnabled(document);
        aiLayoutAccessBadge?.classList.toggle("sp-hidden", !aiLayoutAccess);
    }

    function buildAiLayoutAccessCard(): HTMLElement {
        const badge: HTMLElement = statusBadge("MCP server on");
        badge.className = "sp-card-badge";
        badge.classList.toggle("sp-hidden", !aiLayoutAccess);
        aiLayoutAccessBadge = badge;
        const body = document.createElement("div");
        const { row, input } = toggleRow("Allow AI layout access", "sp-set-ai-layout-access", false);
        const description = infoPanel(
            "sp-ai-layout-access-description",
            "Turn on access to arrange your display with your AI assistant.",
        );
        const instruction: HTMLElement = description.lastElementChild;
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
        guide.textContent = "Setup guide";

        const connection = document.createElement("div");
        connection.className = "sp-mcp-setup";

        const address = new URL("/api/v1/espcontrol/mcp", window.location.href).href;
        const url = document.createElement("input");
        url.id = "sp-mcp-url";
        url.className = "sp-input";
        url.readOnly = true;
        url.value = address;
        const urlLabel = fieldLabel("Server URL", url.id);
        const urlRow = document.createElement("div");
        urlRow.className = "sp-mcp-field";
        const copyUrl = createActionButton("sp-action-btn sp-cancel-btn", "Copy URL");
        urlRow.append(url, copyUrl);
        const manualFields = document.createElement("div");
        manualFields.append(urlLabel, urlRow);
        const manual = inlineDisclosure("Manual setup", manualFields, false);
        manual.hidden = true;

        const prompt = document.createElement("textarea");
        prompt.id = "sp-mcp-prompt";
        prompt.className = "sp-input sp-textarea";
        prompt.readOnly = true;
        prompt.spellcheck = false;
        prompt.rows = 3;
        prompt.setAttribute("aria-label", "Setup prompt");
        prompt.value = `Help me connect my EspControl display using MCP at ${address}.`;
        const copyPrompt = createActionButton("sp-action-btn sp-save-btn", "Copy prompt");
        const promptField = document.createElement("div");
        promptField.className = "sp-mcp-prompt";
        promptField.append(prompt, copyPrompt);
        const promptPanel = inlineDisclosure("Setup prompt", promptField, false);
        promptPanel.hidden = true;

        async function copyField(field: HTMLInputElement | HTMLTextAreaElement, label: string) {
            const value = field.value;
            if (!value) return;
            if (await copyText(document, value)) {
                status.textContent = `${label} copied.`;
            } else if (input.checked && field.value === value) {
                field.focus();
                field.select();
                status.textContent = `Use your browser’s Copy command to copy the selected ${label.toLowerCase()}.`;
            }
        }
        copyUrl.addEventListener("click", () => void copyField(url, "Server URL"));
        copyPrompt.addEventListener("click", () => void copyField(prompt, "Setup prompt"));

        connection.append(promptPanel, manual, guide, status);
        body.append(row, description, connection);

        function showConnection(enabled: boolean) {
            promptPanel.hidden = !enabled;
            manual.hidden = !enabled;
            instruction.textContent = enabled
                ? "Open Setup prompt, then copy and paste it into your AI assistant."
                : "Turn on access to arrange your display with your AI assistant.";
        }

        let refreshing = false;
        let saving = false;
        async function refresh(): Promise<void> {
            if (refreshing || saving) return;
            refreshing = true;
            input.disabled = true;
            try {
                const snapshot = await actions.nativePanelConfig.readSnapshot();
                syncAiLayoutAccessBadge(snapshot?.document ?? null);
                if (!snapshot) {
                    showConnection(false);
                    status.textContent = "This firmware does not support AI layout access.";
                    return;
                }
                input.checked = aiLayoutAccessEnabled(snapshot.document);
                showConnection(input.checked);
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
        const card: HTMLElement = makeCollapsibleCard("MCP Server", body, true, badge);
        // Collapsible cards update their class before this click listener runs.
        card.querySelector(".card-header")?.addEventListener("click", () => {
            if (!card.classList.contains("collapsed")) {
                status.textContent = "";
                void refresh();
            }
        });
        return card;
    }

    function buildNotificationSettingsCard(): HTMLElement {
        const body = document.createElement("div");
        const delay = document.createElement("input");
        delay.id = "sp-set-notification-delay";
        delay.className = "sp-input";
        delay.type = "number";
        delay.inputMode = "numeric";
        delay.min = "1";
        delay.max = "3600";
        delay.step = "1";
        delay.value = "5";
        const delayField = fieldWithControl("Dismiss after (seconds)", delay.id, delay);
        function saveTimeout(seconds: number): void {
            state.notificationTimeout = seconds;
            syncNotificationSettingsUi(state, runtime);
            void requestApi.postNumber(ENTITY_CATALOG.entities.notification_timeout.name, seconds);
        }
        const dismiss = selectField("Dismiss", "sp-set-notification-dismiss", [
            { value: "manual", label: "Until dismissed" },
            { value: "delay", label: "After a delay" },
        ], "manual", () => {
            saveTimeout(dismiss.select.value === "delay" ? parseNotificationTimeout(delay.value) || 5 : 0);
        });
        delay.addEventListener("change", () => {
            if (!state.notificationTimeout) return;
            const seconds = parseNotificationTimeout(delay.value);
            if (seconds && delay.validity.valid) saveTimeout(seconds);
            else syncNotificationSettingsUi(state, runtime);
        });

        const imageFit = selectField("Image fit", "sp-set-notification-image-fit", [
            { value: "Fit", label: "Fit (show whole image)" },
            { value: "Fill", label: "Fill (crop to fit)" },
        ], "Fit", () => {
            const fit = parseNotificationImageFit(imageFit.select.value);
            if (fit === null) return;
            state.notificationImageFit = fit;
            void requestApi.postSelect(ENTITY_CATALOG.entities.notification_image_fit.name, fit);
        });
        body.append(dismiss.field, delayField, imageFit.field);
        const card = makeCollapsibleCard("Notifications", body, true);
        els.notificationSettingsCard = card;
        els.notificationDismissField = dismiss.field;
        els.notificationDelayField = delayField;
        els.notificationImageFitField = imageFit.field;
        els.setNotificationDelay = delay;
        els.setNotificationDismiss = dismiss.select;
        els.setNotificationImageFit = imageFit.select;
        syncNotificationSettingsUi(state, runtime);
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
        fwCheckBtn.id = "sp-fw-check-btn";
        fwCheckBtn.addEventListener("click", async function (this: any) {
            if (!firmwareUpdateControlsVisible() || state.firmwareChecking || state.firmwareUpdateState === "INSTALLING")
                return;
            state.firmwareInstallError = "";
            state.firmwareInstallStatus = "";
            var installAction: any = latestFirmwareInstallAction();
            if (installAction !== "check") {
                const channel = state.firmwareReleaseChannel;
                if (channel) {
                    const offered = state.firmwareLatestVersion;
                    state.firmwareChecking = true;
                    renderFirmwareUpdateStatus();
                    const result = await requestApi.getJsonFirst(firmwareReleaseChannelPaths);
                    state.firmwareChecking = false;
                    const actual = parseFirmwareReleaseChannel(result?.value ?? result?.state);
                    if (actual !== channel || state.firmwareReleaseChannel !== channel || state.firmwareLatestVersion !== offered) {
                        if (actual && state.firmwareReleaseChannel === channel) firmwareUpdate.setReleaseChannel(actual);
                        state.firmwareInstallError = "The release channel or available version could not be confirmed. Check the available update and try again.";
                        renderFirmwareUpdateStatus();
                        void stateLoader.refreshFirmwareVersion();
                        return;
                    }
                }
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
            void stateLoader.refreshFirmwareVersion().finally(() => {
                state.firmwareChecking = false;
                renderFirmwareUpdateStatus();
            });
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
        const channelField = document.createElement("div");
        channelField.className = "sp-field";
        const channelSelect = document.createElement("select");
        channelSelect.className = "sp-select";
        channelSelect.id = "sp-set-firmware-channel";
        for (const channel of ["Stable", "Latest", "Nightly"] as const) {
            const option = document.createElement("option");
            option.value = channel;
            option.textContent = firmwareChannelLabel(channel);
            channelSelect.appendChild(option);
        }
        const channelStatus = document.createElement("div");
        channelStatus.role = "status";
        let savingChannel = false;
        channelSelect.addEventListener("change", async () => {
            const channel = parseFirmwareReleaseChannel(channelSelect.value);
            if (!channel || !state.firmwareReleaseChannel || savingChannel) return;
            savingChannel = true;
            channelSelect.disabled = true;
            channelStatus.textContent = "Saving…";
            state.firmwareChecking = true;
            renderFirmwareUpdateStatus();
            try {
                const query = "/set?option=" + encodeURIComponent(channel);
                const response = await requestApi.post(firmwareReleaseChannelPaths.map(path => path + query), undefined, "Could not save the release channel.");
                if (!response?.ok) {
                    channelStatus.textContent = "Could not save the release channel.";
                    return;
                }
                // ESPHome acknowledges the POST before its main loop applies the option.
                for (let attempt = 0; attempt < 8; attempt++) {
                    if (attempt) await new Promise(resolve => setTimeout(resolve, 250));
                    const result = await requestApi.getJsonFirst(firmwareReleaseChannelPaths);
                    if (parseFirmwareReleaseChannel(result?.value ?? result?.state) === channel) {
                        firmwareUpdate.setReleaseChannel(channel);
                        channelStatus.textContent = "";
                        void stateLoader.refreshFirmwareVersion();
                        return;
                    }
                }
                channelStatus.textContent = "Could not confirm the saved channel. Reopen this panel to check.";
                void stateLoader.refreshFirmwareVersion();
            } finally {
                savingChannel = false;
                channelSelect.disabled = false;
                state.firmwareChecking = false;
                renderFirmwareUpdateStatus();
            }
        });
        channelField.append(fieldLabel("Release channel", channelSelect.id), channelSelect, channelStatus);
        const channelPanel = inlineDisclosure("Release channel", channelField, false);
        channelPanel.id = "sp-fw-channel-panel";
        channelPanel.hidden = !state.firmwareReleaseChannel;
        firmwareSubpanels.appendChild(channelPanel);
        els.fwChannelWrap = channelPanel;
        els.fwChannelSelect = channelSelect;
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
        const homeAssistantBadge: HTMLElement = statusBadge("Home Assistant connected", "Connected");
        homeAssistantBadge.className = "sp-card-badge sp-hidden";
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
        let endpointModeChange = 0;
        haModeSelect.addEventListener("change", async () => {
            const change = ++endpointModeChange;
            const previousMode = state.homeAssistantArtworkEndpointMode;
            const previousHealth = state.homeAssistantArtworkEndpointHealth;
            const previousStatus = state.homeAssistantArtworkEndpointStatus;
            const mode = normalizeHomeAssistantArtworkEndpointMode(
                haModeSelect.value, state.homeAssistantArtworkProtocol, state.coverArtHomeAssistantPort);
            state.homeAssistantArtworkEndpointMode = haModeSelect.value = mode;
            if (mode === "Automatic") {
                state.homeAssistantArtworkEndpointHealth = "Checking connection";
                state.homeAssistantArtworkEndpointStatus = "Discovering";
            }
            syncHomeAssistantEndpointFields();
            syncHomeAssistantArtworkEndpoint();
            const response = await postHomeAssistantArtworkEndpointMode(mode);
            if (change !== endpointModeChange || !haModeSelect.isConnected) return;
            if (!response?.ok) {
                state.homeAssistantArtworkEndpointMode = haModeSelect.value = previousMode;
                state.homeAssistantArtworkEndpointHealth = previousHealth;
                state.homeAssistantArtworkEndpointStatus = previousStatus;
                syncHomeAssistantEndpointFields();
                syncHomeAssistantArtworkEndpoint();
                return;
            }
            await waitForArtworkEndpointStatus(mode, change);
        });
        haModeField.appendChild(haModeSelect);
        homeAssistantSettingsBody.appendChild(haModeField);
        els.setHomeAssistantArtworkEndpointMode = haModeSelect;
        var haStatus: any = infoPanel("sp-ha-artwork-endpoint-status", "");
        var haStatusText: any = haStatus.lastElementChild;
        haStatusText.textContent = "Home Assistant artwork endpoint:";
        haStatusText.appendChild(document.createTextNode(" "));
        const haStatusOutput = document.createElement("code");
        haStatusText.appendChild(haStatusOutput);
        haStatusText.appendChild(document.createTextNode("."));
        const haHealth = document.createElement("p");
        haHealth.id = "sp-ha-artwork-endpoint-health";
        haHealth.setAttribute("role", "status");
        const haCheck = document.createElement("span");
        haCheck.className = "mdi mdi-check";
        haCheck.setAttribute("aria-hidden", "true");
        const haHealthText = document.createTextNode("");
        haHealth.append(haCheck, haHealthText);
        homeAssistantSettingsBody.append(haStatus, haHealth);
        async function waitForArtworkEndpointStatus(mode: string, change: number) {
            const isCurrent = () => change === endpointModeChange && haModeSelect.isConnected &&
                state.homeAssistantArtworkEndpointMode === mode;
            // The default editor has no event stream. Keep the bounded refresh
            // active long enough for the firmware's first probe retry.
            for (let attempt = 0; attempt < 24; attempt++) {
                await new Promise(resolve => setTimeout(resolve, 750));
                if (!isCurrent()) return;
                const health = await artworkPostApi.readHomeAssistantArtworkEndpointState("health");
                if (!isCurrent()) return;
                if (!health || (mode === "Manual") !== (health === "Manual connection") ||
                    health === "Checking connection") continue;
                // The resolver also reports this while waiting to retry a
                // failed probe. Keep checking without rereading the same status.
                const canRetry = health === "Connection failed";
                if (canRetry && state.homeAssistantArtworkEndpointHealth === health) continue;
                const status = await artworkPostApi.readHomeAssistantArtworkEndpointState("status");
                if (!isCurrent()) return;
                state.homeAssistantArtworkEndpointHealth = health;
                if (status) state.homeAssistantArtworkEndpointStatus = status;
                syncHomeAssistantArtworkEndpoint();
                if (!canRetry) return;
            }
            const health = state.homeAssistantArtworkEndpointHealth;
            if (mode === "Automatic" && isCurrent() &&
                (!health || health === "Checking connection" || health === "Manual connection")) {
                state.homeAssistantArtworkEndpointHealth = "Check timed out. Refresh the page for the latest status.";
                syncHomeAssistantArtworkEndpoint();
            } else if (mode === "Automatic" && isCurrent() && health === "Connection failed") {
                state.homeAssistantArtworkEndpointHealth = "Connection failed. Refresh the page for the latest status.";
                syncHomeAssistantArtworkEndpoint();
            }
        }
        function syncHomeAssistantArtworkEndpoint() {
            const automatic = state.homeAssistantArtworkEndpointMode === "Automatic";
            const endpoint = formatHomeAssistantArtworkEndpointStatus(state.homeAssistantArtworkEndpointStatus);
            const health = automatic && state.homeAssistantArtworkEndpointHealth === "Manual connection"
                ? "Checking connection" : state.homeAssistantArtworkEndpointHealth;
            const imagesReceived = automatic && health === "Images received";
            const connected = imagesReceived || (automatic && health === "Connection checked");
            homeAssistantBadge.classList.toggle("sp-hidden", !connected);
            haStatus.hidden = imagesReceived;
            haStatusOutput.textContent = automatic && endpoint.startsWith("Manual — ") ? "Discovering" : endpoint;
            haHealth.hidden = !health;
            haHealth.className = imagesReceived ? "sp-info-panel sp-success" : "";
            haCheck.hidden = !imagesReceived;
            if (haHealthText.data !== health) haHealthText.data = health;
        }
        els.syncHomeAssistantArtworkEndpoint = syncHomeAssistantArtworkEndpoint;
        syncHomeAssistantArtworkEndpoint();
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
        var homeAssistantSettingsCard: any = makeCollapsibleCard("Home Assistant", homeAssistantSettingsBody, true, homeAssistantBadge);
        return {
            wifiCard: actions.buildWifiCard?.(),
            identityCard: actions.buildIdentityCard?.(),
            notificationCard: buildNotificationSettingsCard(),
            backupCard: backupCard,
            diagnosticsCard: buildDiagnosticsCard(makeCollapsibleCard, createActionButton, toggleRow, requestApi.postSwitch),
            aiLayoutAccessCard: buildAiLayoutAccessCard(),
            resetCard: buildResetSettings(actions.exportBackup, makeCollapsibleCard, infoPanel),
            firmwareCard: firmwareCard,
            homeAssistantSettingsCard: homeAssistantSettingsCard,
        };
    }
    return {
        buildSystemSettingsCards,
        syncAiLayoutAccessBadge,
    };
}
