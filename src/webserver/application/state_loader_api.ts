import { state } from "../state/app_instance";
import { WEB_UI_COLORS } from "../state/ui_tokens";
import { ENTITY_CATALOG } from "../generated/entity_catalog";
import type { PanelConfigDocument } from "../model";
import type { UiRuntimeState } from "./state";
import type { ApplicationLayoutState } from "./application_context";
import {
    FIRMWARE_VERSION_METADATA_PATH,
    firmwareInfoFromPublicManifest,
    firmwareReleaseChannelPaths,
    parseFirmwareReleaseChannel,
    firmwareInfosFromPublicVersions,
    firmwareVersionFromMetadata,
    publicFirmwareManifestUrl,
    publicFirmwareVersionsUrl,
} from "./firmware_metadata";
import type { ScreensaverTimeoutFeature } from "./screensaver_timeout";
import type { FirmwareVersionFeature } from "./firmware_version_state";
import type { FirmwareUpdateFeature } from "./firmware_update_state";
import type { C6FirmwareFeature } from "./c6_firmware_ui";
import type { EntityStateFeature } from "./entity_state";
import type { ControlsShellFeature } from "./controls_shell";
import type { ApplicationApiFeature } from "./api";
import type { GridMigrationFeature } from "./grid_migration";
export interface StateLoaderDependencies {
    readonly subpageEntityKeys: () => string[];
    readonly connectEvents: () => void;
    readonly readNativeLayout: () => Promise<PanelConfigDocument | "unavailable" | "legacy">;
    readonly applyNativeLayout: (document: PanelConfigDocument) => void;
}

export interface StateLoaderFeature {
    eventStreamEnabled(): boolean;
    cardStateEntities(): any[];
    settingsStateEntities(): any[];
    subpageStateEntities(): any[];
    loadStateItems(items?: any[], handleState?: (state: any) => void, concurrency?: number, strict?: boolean): Promise<number>;
    loadInitialState(handleState: (event: unknown) => void, onLoaded?: () => void): Promise<void>;
    waitForInitialState(): Promise<void>;
    refreshFirmwareVersion(): Promise<void>;
    refreshScreensaverTimeout(): void;
    waitForReboot(): void;
}

export function createStateLoaderFeature(runtime: UiRuntimeState, layout: ApplicationLayoutState, screensaverTimeout: ScreensaverTimeoutFeature, firmwareVersion: FirmwareVersionFeature, firmwareUpdate: FirmwareUpdateFeature, c6Firmware: C6FirmwareFeature, entityState: Pick<EntityStateFeature, "entityStateItems" | "entityStateItemsForSlots" | "entityLookupNames" | "rememberEntityPostPath" | "entityName" | "entityObjectIds">, shell: Pick<ControlsShellFeature, "setConfigLocked" | "showBanner">, requestApi: Pick<ApplicationApiFeature, "getJsonQuietly" | "getJsonFirst" | "entityDetailPath" | "entityDetailPaths" | "entityInitialDetail">, gridMigration: Pick<GridMigrationFeature, "schedule">, dependencies: StateLoaderDependencies): StateLoaderFeature {
    const { entityStateItems, entityStateItemsForSlots, entityLookupNames, rememberEntityPostPath, entityName, entityObjectIds } = entityState;
    const { setConfigLocked, showBanner } = shell;
    const { getJsonQuietly, getJsonFirst, entityDetailPath, entityDetailPaths, entityInitialDetail } = requestApi;
    const { applyState: applyScreensaverTimeoutState } = screensaverTimeout;
    const { render: renderFirmwareVersion, set: setFirmwareVersion } = firmwareVersion;
    const {
        setReleaseChannel,
        setPublicInfo: setPublicFirmwareInfo,
        setPublicVersions: setPublicFirmwareVersions,
        setInfo: setFirmwareUpdateInfo,
        syncUi: syncFirmwareUpdateUi,
        renderStatus: renderFirmwareUpdateStatus,
    } = firmwareUpdate;
    const {
        setCurrentVersion: setC6FirmwareCurrentVersion,
        setLatestVersion: setC6FirmwareLatestVersion,
        setUpdateAvailable: setC6FirmwareUpdateAvailable,
        syncUi: syncC6FirmwareUi,
    } = c6Firmware;
    // ── State Loader API ──────────────────────────────────────────────────
    function eventStreamEnabled(this: any) {
        try {
            return new URLSearchParams(window.location.search).get("events") === "1";
        }
        catch (_) {
            return false;
        }
    }
    function cardStateEntities(this: any) {
        return entityStateItems(ENTITY_CATALOG.groups.card)
            .concat(entityStateItemsForSlots(ENTITY_CATALOG.groups.card_slot));
    }
    function settingsStateEntities(this: any) {
        var items: any = entityStateItems(ENTITY_CATALOG.groups.settings);
        if (layout.config.features && layout.config.features.screenRotation) {
            items = items.concat(entityStateItems(ENTITY_CATALOG.groups.settings_optional));
        }
        if (layout.config.features && layout.config.features.battery) {
            items = items.concat(entityStateItems(ENTITY_CATALOG.groups.settings_battery));
        }
        return items;
    }
    function subpageStateEntities(this: any) {
        return entityStateItemsForSlots(dependencies.subpageEntityKeys());
    }
    let initialRead: Promise<void> | null = null;
    function loadStateItems(this: any, items?: any, handleState?: any, concurrency?: any, strict = false) {
        var index: any = 0;
        var active: any = 0;
        var loadedCount: any = 0;
        let failed = false;
        var limit: any = Math.max(1, concurrency || 1);
        return new Promise<number>(function (this: any, resolve?: any, reject?: any) {
            function done(this: any) {
                active--;
                run();
            }
            function run(this: any) {
                if (index >= items.length && active === 0) {
                    if (strict && failed) reject(new Error("Could not read the saved configuration."));
                    else resolve(loadedCount);
                    return;
                }
                while (active < limit && index < items.length) {
                    var item: any = items[index++];
                    active++;
                    getJsonQuietly(entityDetailPath(item[0], item[1], entityInitialDetail(item[0])), undefined, { strict }).then(function (this: any, data?: any) {
                        if (data) {
                            loadedCount++;
                            handleState(data);
                        }
                    }).then(done, () => { failed = true; done(); });
                }
            }
            run();
        });
    }
    function loadInitialState(handleState: (event: unknown) => void, onLoaded?: () => void): Promise<void> {
        runtime.nativeLayoutActive = true;
        const pending = Promise.resolve().then(async () => {
            const nativeLayout = await dependencies.readNativeLayout();
            if (initialRead !== pending) return;
            const legacy = nativeLayout === "legacy";
            runtime.nativeLayoutActive = !legacy;
            const available = legacy
                ? (await loadStateItems(cardStateEntities(), handleState, 4, true)) > 0
                : nativeLayout !== "unavailable" && nativeLayout.deviceProfile === layout.deviceId;
            if (!available) throw new Error("Could not read the saved configuration.");
            if (initialRead !== pending) return;
            onLoaded?.();
            if (nativeLayout !== "legacy" && nativeLayout !== "unavailable") {
                dependencies.applyNativeLayout(nativeLayout);
                handleState({ id: "text-button_order", state: nativeLayout.settings.button_order || "" });
                handleState({ id: "text-button_on_color", state: nativeLayout.settings.button_on_color || WEB_UI_COLORS.primary });
            }
            await loadStateItems(settingsStateEntities(), handleState, 2, true);
            if (legacy) await loadStateItems(subpageStateEntities(), handleState, 2, true);
        });
        initialRead = pending;
        // Keep partial reads out of backups and retry through the normal
        // connection lifecycle. An older failed read cannot reset a newer one.
        void pending.catch(() => {
            if (initialRead !== pending) return;
            setConfigLocked(true, "Reconnecting to device\u2026");
            showBanner("Reconnecting to device\u2026", "offline");
            clearTimeout(runtime.migrationTimer as any);
            runtime.migrationTimer = setTimeout(dependencies.connectEvents, 5000);
        });
        return pending.catch(() => {});
    }
    async function waitForInitialState(): Promise<void> {
        if (!initialRead) throw new Error("Configuration is still loading.");
        let pending: Promise<void>;
        do {
            pending = initialRead;
            try { await pending; }
            catch (error) { if (pending === initialRead) throw error; }
        } while (pending !== initialRead);
    }
    let firmwareFeedRefresh = 0;
    function refreshFirmwareVersion(this: any): Promise<void> {
        const feedRefresh = ++firmwareFeedRefresh;
        let pending = 13;
        let completeRefresh!: () => void;
        const completed = new Promise<void>(resolve => { completeRefresh = resolve; });
        if (!state.firmwareVersion) {
            state.firmwareVersionRefreshPending = true;
            renderFirmwareVersion();
        }
        function finishFirmwareVersionRefresh(this: any) {
            pending--;
            if (pending > 0)
                return;
            state.firmwareVersionRefreshPending = false;
            renderFirmwareVersion();
            completeRefresh();
        }
        getJsonQuietly(FIRMWARE_VERSION_METADATA_PATH, function (this: any, d?: any) {
            setFirmwareVersion(firmwareVersionFromMetadata(d));
        }).then(finishFirmwareVersionRefresh, finishFirmwareVersionRefresh);
        // The device owns the setting. Choose the public feed only after
        // reading it, and drop responses for a channel that has since changed.
        getJsonFirst(firmwareReleaseChannelPaths).then(data => {
            if (feedRefresh !== firmwareFeedRefresh) return;
            const channel = parseFirmwareReleaseChannel(data?.value ?? data?.state);
            if (channel || !state.firmwareReleaseChannel) setReleaseChannel(channel);
            const selected = state.firmwareReleaseChannel;
            const manifest = publicFirmwareManifestUrl(selected);
            const versions = publicFirmwareVersionsUrl(selected);
            return Promise.all([
                getJsonQuietly(manifest, undefined, { credentials: "omit" }),
                getJsonQuietly(versions, undefined, { credentials: "omit" }),
            ]).then(([manifestData, versionsData]) => {
                if (feedRefresh !== firmwareFeedRefresh || state.firmwareReleaseChannel !== selected) return;
                if (!setPublicFirmwareVersions(firmwareInfosFromPublicVersions(versionsData, versions)))
                    setPublicFirmwareInfo(firmwareInfoFromPublicManifest(manifestData, manifest));
                renderFirmwareUpdateStatus();
            });
        }).then(finishFirmwareVersionRefresh, finishFirmwareVersionRefresh);
        getJsonFirst([
            "/text_sensor/firmware__stable_restore_status",
            "/text_sensor/" + encodeURIComponent("Firmware: Stable Restore Status"),
        ], data => {
            if ((data.value ?? data.state) !== "Incompatible" ||
                !state.firmwareInstallTargetVersion || !firmwareUpdate.olderStableAvailable()) return;
            firmwareUpdate.stopInstallRefresh();
            state.firmwareUpdateState = "";
            state.firmwareInstallError = "This saved layout could not be verified for Stable. Your installed firmware was kept.";
            renderFirmwareUpdateStatus();
        }).then(finishFirmwareVersionRefresh, finishFirmwareVersionRefresh);
        getJsonFirst(entityDetailPaths("text_sensor", entityLookupNames("firmware_version")), function (this: any, d?: any) {
            setFirmwareVersion(d.state || d.value);
        }).then(finishFirmwareVersionRefresh, finishFirmwareVersionRefresh);
        getJsonFirst(entityDetailPaths("update", entityLookupNames("firmware_update")), function (this: any, d?: any) {
            rememberEntityPostPath(d);
            setFirmwareUpdateInfo(d);
        }).then(function (this: any, data?: any) {
            if (!data && state.firmwareUpdateControlsSupported !== true) {
                state.firmwareUpdateControlsSupported = false;
                syncFirmwareUpdateUi();
            }
            finishFirmwareVersionRefresh();
        }, finishFirmwareVersionRefresh);
        getJsonFirst(entityDetailPaths("button", entityLookupNames("firmware_install_update")), function (this: any, d?: any) {
            rememberEntityPostPath(d);
            state.firmwareUpdateControlsSupported = true;
            state.firmwareInstallControlsSupported = true;
            renderFirmwareUpdateStatus();
            syncFirmwareUpdateUi();
        }).then(finishFirmwareVersionRefresh, finishFirmwareVersionRefresh);
        getJsonFirst(entityDetailPaths("button", entityLookupNames("firmware_check_for_update")), function (this: any, d?: any) {
            rememberEntityPostPath(d);
            state.firmwareUpdateControlsSupported = true;
            renderFirmwareUpdateStatus();
            syncFirmwareUpdateUi();
        }).then(finishFirmwareVersionRefresh, finishFirmwareVersionRefresh);
        getJsonFirst(entityDetailPaths("text_sensor", entityLookupNames("esp32_c6_current_firmware")), function (this: any, d?: any) {
            rememberEntityPostPath(d);
            setC6FirmwareCurrentVersion(d.state || d.value);
        }).then(finishFirmwareVersionRefresh, finishFirmwareVersionRefresh);
        getJsonFirst(entityDetailPaths("text_sensor", entityLookupNames("esp32_c6_latest_firmware")), function (this: any, d?: any) {
            rememberEntityPostPath(d);
            setC6FirmwareLatestVersion(d.state || d.value);
        }).then(finishFirmwareVersionRefresh, finishFirmwareVersionRefresh);
        getJsonFirst(entityDetailPaths("text_sensor", entityLookupNames("esp32_c6_update_available")), function (this: any, d?: any) {
            rememberEntityPostPath(d);
            setC6FirmwareUpdateAvailable(d.state || d.value);
        }).then(finishFirmwareVersionRefresh, finishFirmwareVersionRefresh);
        getJsonFirst(entityDetailPaths("button", entityLookupNames("esp32_c6_install_update")), function (this: any, d?: any) {
            rememberEntityPostPath(d);
            state.c6FirmwareUpdateControlsSupported = true;
            state.c6FirmwareInstallControlsSupported = true;
            syncC6FirmwareUi();
        }).then(finishFirmwareVersionRefresh, finishFirmwareVersionRefresh);
        getJsonFirst(entityDetailPaths("button", entityLookupNames("esp32_c6_check_for_update")), function (this: any, d?: any) {
            rememberEntityPostPath(d);
            state.c6FirmwareUpdateControlsSupported = true;
            syncC6FirmwareUi();
        }).then(finishFirmwareVersionRefresh, finishFirmwareVersionRefresh);
        getJsonFirst(entityDetailPaths("switch", entityLookupNames("esp32_c6_auto_update")), function (this: any, d?: any) {
            rememberEntityPostPath(d);
            state.c6FirmwareUpdateControlsSupported = true;
            state.c6FirmwareAutoUpdateSupported = true;
            state.c6FirmwareAutoUpdate = d.value === true || d.state === "ON";
            syncC6FirmwareUi();
        }).then(finishFirmwareVersionRefresh, finishFirmwareVersionRefresh);
        return completed;
    }
    function refreshScreensaverTimeout(this: any) {
        getJsonQuietly("/number/" + encodeURIComponent(entityName("screensaver_timeout")) + "?detail=all", applyScreensaverTimeoutState)
            .then(function (this: any, data?: any) {
            if (!data) {
                getJsonQuietly("/number/" + encodeURIComponent(entityObjectIds("screensaver_timeout")[0]!) + "?detail=all", applyScreensaverTimeoutState);
            }
        });
    }
    function waitForReboot(this: any) {
        if (runtime.eventSource) {
            runtime.eventSource.close();
            runtime.eventSource = null;
        }
        setConfigLocked(true, "Restarting device\u2026");
        showBanner("Restarting device\u2026", "offline");
        setTimeout(function (this: any) {
            dependencies.connectEvents();
        }, 15000);
    }
    return {
        eventStreamEnabled,
        cardStateEntities,
        settingsStateEntities,
        subpageStateEntities,
        loadStateItems,
        loadInitialState,
        waitForInitialState,
        refreshFirmwareVersion,
        refreshScreensaverTimeout,
        waitForReboot,
    };
}
