import { state } from "../state/app_instance";
import { firmwareVersionWithChannel, compareFirmwareReleases, firmwareVersionsSame, isSpecificFirmwareVersion, type FirmwareReleaseChannel } from "./firmware_metadata";
import { escHtml } from "./ui_primitives";
import type { UiRuntimeState } from "./state";
import { DEVELOPMENT_FIRMWARE_LABEL, type FirmwareVersionFeature } from "./firmware_version_state";

export interface FirmwareUpdateFeature {
    updateAvailable(): boolean;
    publicInstallAvailable(): boolean;
    latestInfo(): any;
    latestInstallAvailable(): boolean;
    setReleaseChannel(channel: FirmwareReleaseChannel | null): void;
    latestInstallAction(): string;
    findVersionInfo(version?: any): any;
    infoForVersion(version?: any): any;
    selectedInfo(): any;
    previousInfos(): any[];
    selectedPreviousInfo(): any;
    previousInstallAvailable(): boolean;
    versionSelectorVisible(): boolean;
    syncVersionSelect(): void;
    syncPreviousUi(): void;
    setPublicInfo(info?: any): boolean;
    setPublicVersions(infos?: any, standardHistory?: any[]): boolean;
    controlsVisible(): boolean;
    syncCardBadge(): void;
    syncUi(): void;
    renderStatus(): void;
    setInfo(data?: any): void;
    pauseInstallRefresh(): void;
    stopInstallRefresh(): void;
    stopInstallRefreshIfComplete(): boolean;
    startInstallRefresh(restartWindow?: boolean): void;
    clearWebOtaFallback(): void;
    scheduleWebOtaFallback(): void;
}

export function createFirmwareUpdateFeature(
    runtime: UiRuntimeState,
    deviceId: string,
    firmwareVersion: FirmwareVersionFeature,
    dependencies: {
        postInstall(): void;
        refreshVersion(): Promise<void>;
        installViaWebOta(info?: any): void;
        c6UpdateKnownAvailable(): boolean;
    },
): FirmwareUpdateFeature {
    const els = runtime.els;
    const { set: setFirmwareVersion } = firmwareVersion;
    // ── Firmware Update State ─────────────────────────────────────────────
    var firmwareInstallRefreshTimer: any = null;
    var firmwareInstallRefreshUntil: any = 0;
    let firmwareInstallRefreshGeneration = 0;
    var firmwareWebOtaFallbackTimer: any = null;
    const webOtaFallbackDelayMs = 12000;
    function setReleaseChannel(channel: FirmwareReleaseChannel | null) {
        if (state.firmwareReleaseChannel === channel) return;
        state.firmwareReleaseChannel = channel;
        state.firmwareLatestVersion = "";
        state.firmwareReleaseUrl = "";
        state.firmwareOtaUrl = "";
        state.firmwareOtaMd5 = "";
        state.firmwareOtaFilename = "";
        state.firmwareVersionOptions = [];
        state.firmwareVersionIndexLoaded = false;
        state.firmwareSelectedVersion = "";
        state.firmwareInstallError = "";
        state.firmwareChecking = false;
        stopFirmwareInstallRefresh();
        state.firmwareUpdateState = "";
        syncFirmwareVersionSelect();
        renderFirmwareUpdateStatus();
    }
    function publicFirmwareVersionCanInstall() {
        if (state.firmwareReleaseChannel === "Nightly" && !/^v0\.0\.0-nightly\.\d+$/.test(state.firmwareVersion))
            return /^v0\.0\.0-nightly\.\d+$/.test(state.firmwareLatestVersion);
        if (state.firmwareReleaseChannel && state.firmwareVersion === DEVELOPMENT_FIRMWARE_LABEL)
            return compareFirmwareReleases(state.firmwareLatestVersion, state.firmwareLatestVersion) === 0;
        return state.firmwareReleaseChannel
            ? (compareFirmwareReleases(state.firmwareVersion, state.firmwareLatestVersion) ?? 0) > 0
            : !installedFirmwareMatchesPublicRelease();
    }
    function firmwareUpdateAvailable(this: any) {
        return state.firmwareUpdateState === "UPDATE AVAILABLE" &&
            isSpecificFirmwareVersion(state.firmwareLatestVersion);
    }
    function publicFirmwareInstallAvailable(this: any) {
        return publicFirmwareReleaseKnown() && publicFirmwareVersionCanInstall();
    }
    function latestFirmwareInfo(this: any) {
        return findFirmwareVersionInfo(state.firmwareLatestVersion) || latestFirmwareInfoFromState();
    }
    function latestFirmwareInstallAvailable(this: any) {
        var info: any = latestFirmwareInfo();
        return state.firmwareInstallControlsSupported === true &&
            !!info &&
            isSpecificFirmwareVersion(info.latest_version) &&
            publicFirmwareVersionCanInstall();
    }
    function latestFirmwareInstallAction(this: any) {
        if (!latestFirmwareInstallAvailable())
            return "check";
        return state.firmwareReleaseChannel || firmwareUpdateAvailable() ? "install" : "check_then_install";
    }
    function latestFirmwareInfoFromState(this: any) {
        if (!isSpecificFirmwareVersion(state.firmwareLatestVersion))
            return null;
        return {
            latest_version: state.firmwareLatestVersion,
            release_url: state.firmwareReleaseUrl,
            ota_url: state.firmwareOtaUrl,
            ota_filename: state.firmwareOtaFilename || (deviceId + ".ota.bin"),
            ota_md5: state.firmwareOtaMd5,
        };
    }
    function findFirmwareVersionInfo(this: any, version?: any) {
        version = String(version || "").trim();
        if (!version)
            return null;
        for (var i: any = 0; i < state.firmwareVersionOptions.length; i++) {
            var info: any = state.firmwareVersionOptions[i];
            if (firmwareVersionsSame(info.latest_version, version))
                return info;
        }
        var latest: any = latestFirmwareInfoFromState();
        if (latest && firmwareVersionsSame(latest.latest_version, version))
            return latest;
        return null;
    }
    function firmwareInfoForVersion(this: any, version?: any) {
        return isSpecificFirmwareVersion(version) ? findFirmwareVersionInfo(version) : selectedFirmwareInfo();
    }
    function selectedFirmwareInfo(this: any) {
        return findFirmwareVersionInfo(state.firmwareSelectedVersion) ||
            (state.firmwareVersionOptions.length ? state.firmwareVersionOptions[0] : null) ||
            latestFirmwareInfoFromState();
    }
    function previousFirmwareInfos(this: any) {
        return state.firmwareVersionOptions.filter(function (this: any, info?: any) {
            var version: any = info && info.latest_version;
            return isSpecificFirmwareVersion(version) &&
                !firmwareVersionsSame(version, state.firmwareLatestVersion) &&
                !firmwareVersionsSame(version, state.firmwareVersion);
        });
    }
    function selectedPreviousFirmwareInfo(this: any) {
        var options: any = previousFirmwareInfos();
        for (var i: any = 0; i < options.length; i++) {
            if (firmwareVersionsSame(options[i].latest_version, state.firmwareSelectedVersion)) {
                return options[i];
            }
        }
        return options.length ? options[0] : null;
    }
    function previousFirmwareInstallAvailable(this: any) {
        var info: any = selectedPreviousFirmwareInfo();
        return state.firmwareInstallControlsSupported === true &&
            !!info &&
            !firmwareVersionsSame(info.latest_version, state.firmwareVersion);
    }
    function firmwareVersionSelectorVisible(this: any) {
        return state.firmwareVersionIndexLoaded && previousFirmwareInfos().length > 0;
    }
    function syncFirmwareVersionSelect(this: any) {
        if (!els.fwVersionSelect)
            return;
        var options: any = previousFirmwareInfos();
        els.fwVersionSelect.innerHTML = "";
        if (!options.length) {
            state.firmwareSelectedVersion = "";
            syncPreviousFirmwareUi();
            return;
        }
        state.firmwareSelectedVersion = selectedPreviousFirmwareInfo().latest_version;
        for (var i: any = 0; i < options.length; i++) {
            var info: any = options[i];
            var option: any = document.createElement("option");
            option.value = info.latest_version;
            option.textContent = info.latest_version;
            els.fwVersionSelect.appendChild(option);
        }
        els.fwVersionSelect.value = state.firmwareSelectedVersion;
        syncPreviousFirmwareUi();
    }
    function syncPreviousFirmwareUi(this: any) {
        var show: any = firmwareUpdateControlsVisible() && firmwareVersionSelectorVisible();
        if (els.fwPreviousPanel)
            els.fwPreviousPanel.style.display = show ? "" : "none";
        var busy: any = state.firmwareUpdateState === "INSTALLING" || state.firmwareChecking || state.firmwareReleaseChannelSaving;
        if (els.fwVersionSelect)
            els.fwVersionSelect.disabled = busy || !show;
        if (els.fwPreviousInstallBtn) {
            els.fwPreviousInstallBtn.disabled = busy || !show || !previousFirmwareInstallAvailable();
            els.fwPreviousInstallBtn.className = "sp-fw-btn" + (busy ? " sp-fw-btn-busy" : "");
            els.fwPreviousInstallBtn.textContent = state.firmwareUpdateState === "INSTALLING" ? "Installing…" : "Install";
        }
    }
    function setPublicFirmwareInfo(this: any, info?: any) {
        if (!info)
            return false;
        var latest: any = String(info.latest_version || "").trim();
        if (!isSpecificFirmwareVersion(latest))
            return false;
        state.firmwareLatestVersion = latest;
        if (info.release_url)
            state.firmwareReleaseUrl = String(info.release_url).trim();
        if (info.ota_url)
            state.firmwareOtaUrl = String(info.ota_url).trim();
        if (info.ota_filename)
            state.firmwareOtaFilename = String(info.ota_filename).trim();
        if (info.ota_md5)
            state.firmwareOtaMd5 = String(info.ota_md5).trim();
        syncFirmwareVersionSelect();
        renderFirmwareUpdateStatus();
        return true;
    }
    function setPublicFirmwareVersions(infos?: any, standardHistory: any[] = []) {
        const versions = Array.isArray(infos) ? infos : [];
        if (!versions.length && !standardHistory.length) return false;
        state.firmwareVersionOptions = [...versions, ...standardHistory.filter(previous =>
            !versions.some(info => firmwareVersionsSame(info.latest_version, previous.latest_version)))];
        state.firmwareVersionIndexLoaded = true;
        if (versions.length) return setPublicFirmwareInfo(versions[0]);
        syncFirmwareVersionSelect();
        renderFirmwareUpdateStatus();
        return false;
    }
    function publicFirmwareReleaseKnown(this: any) {
        return isSpecificFirmwareVersion(state.firmwareLatestVersion);
    }
    function installedFirmwareMatchesPublicRelease(this: any) {
        return publicFirmwareReleaseKnown() &&
            isSpecificFirmwareVersion(state.firmwareVersion) &&
            firmwareVersionsSame(state.firmwareVersion, state.firmwareLatestVersion);
    }
    function firmwareUpdateControlsVisible(this: any) {
        return state.firmwareUpdateControlsSupported === true;
    }
    function syncFirmwareCardBadge(this: any) {
        if (els.firmwareCardBadge) {
            els.firmwareCardBadge.classList.toggle("sp-hidden",
                !latestFirmwareInstallAvailable() && !dependencies.c6UpdateKnownAvailable());
        }
    }
    function syncFirmwareUpdateUi(this: any) {
        var show: any = firmwareUpdateControlsVisible();
        if (els.fwActions)
            els.fwActions.style.display = show ? "" : "none";
        if (els.fwStatus)
            els.fwStatus.style.display = show ? "" : "none";
        if (els.autoUpdatePanel)
            els.autoUpdatePanel.style.display = show ? "" : "none";
        if (els.autoUpdateBadge)
            els.autoUpdateBadge.classList.toggle("sp-hidden", !state.autoUpdate);
        if (els.firmwareUpdatesBadge)
            els.firmwareUpdatesBadge.classList.toggle("sp-hidden", !latestFirmwareInstallAvailable());
        syncFirmwareCardBadge();
        if (els.setAutoUpdateRow)
            els.setAutoUpdateRow.style.display = show ? "" : "none";
        if (els.updateFreqWrap) {
            els.updateFreqWrap.style.display = show && state.autoUpdate ? "" : "none";
        }
        if (els.fwChannelWrap) els.fwChannelWrap.hidden = !state.firmwareReleaseChannel || !show;
        if (els.fwChannelSelect) {
            if (!state.firmwareReleaseChannelSaving) els.fwChannelSelect.value = state.firmwareReleaseChannel ?? "Stable";
            els.fwChannelSelect.disabled = state.firmwareChecking || state.firmwareReleaseChannelSaving || state.firmwareUpdateState === "INSTALLING";
        }
        syncPreviousFirmwareUi();
    }
    function renderFirmwareUpdateStatus(this: any) {
        if (!els.fwStatus)
            return;
        var cls: any = "sp-fw-status";
        var status: any = "";
        if (els.fwLatestVersion) {
            if (publicFirmwareReleaseKnown()) {
                els.fwLatestVersion.textContent = state.firmwareReleaseChannel
                    ? firmwareVersionWithChannel(state.firmwareLatestVersion, state.firmwareReleaseChannel)
                    : state.firmwareLatestVersion;
            }
            else if (state.firmwareChecking) {
                els.fwLatestVersion.textContent = "Checking\u2026";
            }
            else {
                els.fwLatestVersion.textContent = state.firmwareReleaseChannel ? "Unavailable" : "Not checked";
            }
        }
        if (state.firmwareInstallError) {
            status = escHtml(state.firmwareInstallError);
            cls += " sp-update-error";
        }
        else if (state.firmwareInstallStatus) {
            status = escHtml(state.firmwareInstallStatus);
            if (state.firmwareUpdateState === "INSTALLING")
                cls += " sp-update-installing";
        }
        els.fwStatus.className = cls;
        els.fwStatus.innerHTML = status;
        if (els.fwCheckBtn) {
            var isBusy: any = state.firmwareUpdateState === "INSTALLING" || state.firmwareChecking || state.firmwareReleaseChannelSaving;
            els.fwCheckBtn.className = "sp-fw-btn" + (isBusy ? " sp-fw-btn-busy" : "");
            if (state.firmwareUpdateState === "INSTALLING") {
                els.fwCheckBtn.className += " sp-fw-btn-installing";
                els.fwCheckBtn.disabled = true;
                els.fwCheckBtn.textContent = "Installing\u2026";
            }
            else if (latestFirmwareInstallAvailable()) {
                els.fwCheckBtn.disabled = state.firmwareReleaseChannelSaving;
                els.fwCheckBtn.textContent = "Install Update";
            }
            else {
                els.fwCheckBtn.disabled = state.firmwareChecking || state.firmwareReleaseChannelSaving;
                els.fwCheckBtn.textContent = state.firmwareChecking ? "Checking\u2026" : "Check for Update";
            }
        }
        syncFirmwareUpdateUi();
    }
    function setFirmwareUpdateInfo(this: any, d?: any) {
        state.firmwareUpdateControlsSupported = true;
        state.firmwareInstallControlsSupported = true;
        var latest: any = d.latest_version || d.value || "";
        var updateState: any = String(d.state || state.firmwareUpdateState || "").trim().toUpperCase();
        if (d.current_version)
            setFirmwareVersion(d.current_version);
        if (latest && !state.firmwareReleaseChannel)
            state.firmwareLatestVersion = String(latest).trim();
        var installWindowActive: any = !!state.firmwareInstallTargetVersion &&
            Date.now() < firmwareInstallRefreshUntil;
        if (state.firmwareInstallPostPending) {
            if (installWindowActive && updateState === "UPDATE AVAILABLE") {
                state.firmwareInstallPostPending = false;
                clearFirmwareWebOtaFallback();
                state.firmwareInstallStatus = "";
                dependencies.postInstall();
                updateState = "INSTALLING";
            }
            else if (!installWindowActive || (updateState === "NO UPDATE" && !publicFirmwareInstallAvailable())) {
                state.firmwareInstallPostPending = false;
            }
        }
        // Keep the controls busy while the final asynchronous refresh is pending.
        if (state.firmwareInstallTargetVersion &&
            (firmwareInstallRefreshUntil || state.firmwareWebOtaDownloadPending) &&
            (updateState === "UPDATE AVAILABLE" || updateState === "NO UPDATE")) {
            updateState = "INSTALLING";
        }
        state.firmwareUpdateState = updateState;
        if (!state.firmwareReleaseChannel) state.firmwareReleaseUrl = d.release_url || state.firmwareReleaseUrl || "";
        if (state.firmwareUpdateState)
            state.firmwareChecking = false;
        if (state.firmwareUpdateState === "INSTALLING" && !state.firmwareWebOtaDownloadPending) {
            startFirmwareInstallRefresh();
        }
        else {
            stopFirmwareInstallRefreshIfComplete();
        }
        renderFirmwareUpdateStatus();
    }
    function stopFirmwareInstallRefresh(this: any) {
        firmwareInstallRefreshGeneration++;
        if (firmwareInstallRefreshTimer)
            clearTimeout(firmwareInstallRefreshTimer);
        firmwareInstallRefreshTimer = null;
        firmwareInstallRefreshUntil = 0;
        state.firmwareWebOtaDownloadPending = false;
        clearFirmwareWebOtaFallback();
        state.firmwareInstallTargetVersion = "";
        state.firmwareInstallPostPending = false;
        state.firmwareInstallStatus = "";
    }
    function pauseFirmwareInstallRefresh(this: any) {
        firmwareInstallRefreshGeneration++;
        if (firmwareInstallRefreshTimer)
            clearTimeout(firmwareInstallRefreshTimer);
        firmwareInstallRefreshTimer = null;
        firmwareInstallRefreshUntil = 0;
        state.firmwareWebOtaDownloadPending = true;
    }
    function stopFirmwareInstallRefreshIfComplete(this: any) {
        var target: any = state.firmwareInstallTargetVersion;
        if (!isSpecificFirmwareVersion(target) || !firmwareVersionsSame(state.firmwareVersion, target))
            return false;
        stopFirmwareInstallRefresh();
        state.firmwareUpdateState = "";
        state.firmwareInstallError = "";
        state.firmwareInstallStatus = "Firmware " + target + " installed.";
        renderFirmwareUpdateStatus();
        return true;
    }
    async function pollFirmwareInstallRefresh(this: any) {
        const generation = firmwareInstallRefreshGeneration;
        firmwareInstallRefreshTimer = null;
        let refreshTimeout: ReturnType<typeof setTimeout> | undefined;
        try {
            // Allow the last check to finish, but bound requests to an offline panel.
            await Promise.race([
                dependencies.refreshVersion(),
                new Promise<void>(resolve => { refreshTimeout = setTimeout(resolve, 15000); }),
            ]);
        }
        catch (_) {
            // A failed refresh can be retried until the installation deadline.
        }
        finally {
            clearTimeout(refreshTimeout);
        }
        // Version callbacks can complete this attempt, or a new attempt can start,
        // while the requests above are pending.
        if (generation !== firmwareInstallRefreshGeneration || !firmwareInstallRefreshUntil)
            return;
        if (stopFirmwareInstallRefreshIfComplete())
            return;
        if (Date.now() >= firmwareInstallRefreshUntil) {
            stopFirmwareInstallRefresh();
            state.firmwareUpdateState = "";
            state.firmwareInstallError = "Firmware update could not be confirmed. Reconnect to the display and check its current version before retrying.";
            renderFirmwareUpdateStatus();
            return;
        }
        firmwareInstallRefreshTimer = setTimeout(pollFirmwareInstallRefresh, 5000);
    }
    function startFirmwareInstallRefresh(this: any, restartWindow?: boolean) {
        if (firmwareInstallRefreshUntil && !restartWindow)
            return;
        firmwareInstallRefreshGeneration++;
        state.firmwareInstallError = "";
        if (!state.firmwareInstallTargetVersion && isSpecificFirmwareVersion(state.firmwareLatestVersion)) {
            state.firmwareInstallTargetVersion = state.firmwareLatestVersion;
        }
        firmwareInstallRefreshUntil = Date.now() + 180000;
        if (firmwareInstallRefreshTimer)
            clearTimeout(firmwareInstallRefreshTimer);
        firmwareInstallRefreshTimer = setTimeout(pollFirmwareInstallRefresh, 5000);
    }
    function clearFirmwareWebOtaFallback(this: any) {
        if (firmwareWebOtaFallbackTimer)
            clearTimeout(firmwareWebOtaFallbackTimer);
        firmwareWebOtaFallbackTimer = null;
    }
    function scheduleFirmwareWebOtaFallback(this: any) {
        clearFirmwareWebOtaFallback();
        firmwareWebOtaFallbackTimer = setTimeout(function (this: any) {
            firmwareWebOtaFallbackTimer = null;
            if (!state.firmwareInstallPostPending)
                return;
            if (firmwareUpdateAvailable())
                return;
            if (!publicFirmwareInstallAvailable())
                return;
            dependencies.installViaWebOta(latestFirmwareInfo());
        }, webOtaFallbackDelayMs);
    }
    return {
        updateAvailable: firmwareUpdateAvailable,
        publicInstallAvailable: publicFirmwareInstallAvailable,
        latestInfo: latestFirmwareInfo,
        latestInstallAvailable: latestFirmwareInstallAvailable,
        setReleaseChannel,
        latestInstallAction: latestFirmwareInstallAction,
        findVersionInfo: findFirmwareVersionInfo,
        infoForVersion: firmwareInfoForVersion,
        selectedInfo: selectedFirmwareInfo,
        previousInfos: previousFirmwareInfos,
        selectedPreviousInfo: selectedPreviousFirmwareInfo,
        previousInstallAvailable: previousFirmwareInstallAvailable,
        versionSelectorVisible: firmwareVersionSelectorVisible,
        syncVersionSelect: syncFirmwareVersionSelect,
        syncPreviousUi: syncPreviousFirmwareUi,
        setPublicInfo: setPublicFirmwareInfo,
        setPublicVersions: setPublicFirmwareVersions,
        controlsVisible: firmwareUpdateControlsVisible,
        syncCardBadge: syncFirmwareCardBadge,
        syncUi: syncFirmwareUpdateUi,
        renderStatus: renderFirmwareUpdateStatus,
        setInfo: setFirmwareUpdateInfo,
        pauseInstallRefresh: pauseFirmwareInstallRefresh,
        stopInstallRefresh: stopFirmwareInstallRefresh,
        stopInstallRefreshIfComplete: stopFirmwareInstallRefreshIfComplete,
        startInstallRefresh: startFirmwareInstallRefresh,
        clearWebOtaFallback: clearFirmwareWebOtaFallback,
        scheduleWebOtaFallback: scheduleFirmwareWebOtaFallback,
    };
}
