import { clearScreensaverPinForRestore } from "./screensaver_pin";
import { resetAwareFetch } from "../api/reset_session";
import type { ClockBarLayout } from "../model/clock_bar";
import type { PanelIdentityBackup } from "../model/panel_identity";
import type { PanelIdentityFeature } from "./panel_identity";
import { exportBackupArchive } from "../features/backup_archive_export";
import { state } from "../state/app_instance";
import { WEB_UI_COLORS } from "../state/ui_tokens";
import * as EspControlModel from "../model";
import {
    normalizeBrightnessMode,
    normalizeHexColor,
    normalizeHomeAssistantArtworkPort,
    normalizeHomeAssistantArtworkProtocol,
    normalizeHomeAssistantArtworkEndpointMode,
    normalizeHour,
    normalizeLanguage,
    normalizeScheduleClockBrightness,
    normalizeScheduleDimmedBrightness,
    normalizeScheduleMode,
    normalizeScheduleSensorActivation,
    normalizeScheduleTrigger,
    normalizeScheduleWakeBrightness,
    normalizeScheduleWakeTimeout,
    normalizeScreensaverAction,
    normalizeScreensaverCameraImageMode,
    normalizeScreensaverDimmedBrightness,
    normalizeTemperatureUnit,
    normalizeForecastOrder,
    VOLUME_INCREMENT_OPTIONS,
    normalizeTimeOfDay,
    normalizeThemeMode,
    normalizeThemeAutoMethod,
    parseThemeSunOffset,
} from "../model/settings";
import { syncThemeSettingsUi } from "./theme_settings_ui";
import { normalizeCardCurve } from "../model/settings";
import { syncCardCurveUi } from "./card_curve_ui";
import type { BackupImportController } from "../features/backup_import_controller";
import type { BackupExportController } from "../features/backup_export_controller";
import type { BackupFileController } from "../features/backup_file_controller";
import type { BackupRestoreController, BackupRestoreProgress } from "../features/backup_restore_controller";
import type { ApplicationLayoutState } from "./application_context";
import type { NativePanelConfigController } from "../controllers/native_panel_config_controller";
import type { PanelConfigDocument } from "../model";
import type { ConfigCodecFeature } from "./config_codec";
import type { UiRuntimeState } from "./state";
import type { CoreFeature } from "./core";
import { syncLanguageSelect } from "./language_state";
import { hasCustomNtpServers, syncNtpServerUi } from "./ntp_state";
import { syncIdleUi } from "./idle_state";
import { getActiveScreensaverMode } from "./screensaver_state";
import type { ScreenScheduleStateFeature } from "./screen_schedule_state";
import type { ScreensaverTimeoutFeature } from "./screensaver_timeout";
import type { FirmwareUpdateFeature } from "./firmware_update_state";
import type { ClockBarFeature } from "./clock_bar_state";
import type { EntityStateFeature } from "./entity_state";
import type { ControlsShellFeature } from "./controls_shell";
import type { ApplicationApiFeature } from "./api";
import type { AppStatusPreviewFeature } from "./app_status_preview";
import type { GridFeature } from "./grid";
import type { ArtworkPostApiFeature } from "./artwork_post_api";
import type { ScreenSchedulePostApiFeature } from "./screen_schedule_post_api";
import type { ClockBarPostApiFeature } from "./clock_bar_post_api";
import type { ConfigPersistenceFeature } from "./config_post_api";
import type { BackupContractFeature } from "./backup_contract";
import type { SettingsPageHelpersFeature } from "./settings_page_helpers";
import type { PreviewRenderFeature } from "./preview_render";
import type { ButtonSettingsFeature } from "./button_settings";
import type { CardImageService } from "./card_image_service";
import { legacyRestoreFailureMessage, restoreLegacyLayoutDocument } from "../features/legacy_layout_restore";
import { panelConfigDocumentContainsWifiSharing } from "../features/wifi_sharing_config";
import { NATIVE_BACKUP_UPDATE_REQUIRED_MESSAGE, nativeBackupHasInactiveRecords } from "../features/native_panel_config";
import { decodeNativeConfigBackupPayload, decodeNativeConfigDocument, remapNativeBackupCardImages } from "../model/native_config_backup";
import { panelPageDocumentDepth } from "../model/panel_config_conversion";

export interface AppBackupControllers {
    readonly identity?: PanelIdentityFeature;
    readonly waitForInitialState: () => Promise<void>;
    readonly layout: ApplicationLayoutState;
    readonly backupExport: BackupExportController;
    readonly backupImport: BackupImportController<any, any, any>;
    readonly backupRestore: BackupRestoreController<any, any>;
    readonly backupFile: BackupFileController;
    readonly cardImages: Pick<CardImageService, "backupAssetProvider">;
    readonly normalizeImportedPanelSettings: (settings: any) => any;
    readonly gridColsForImportedSettings: (settings: any) => number;
    readonly nativePanelConfig?: NativePanelConfigController;
    readonly codec: ConfigCodecFeature;
    readonly configPersistence: Pick<ConfigPersistenceFeature, "subpageEntityKeys">;
    readonly backupContract: Pick<BackupContractFeature, "createBackupConfig" | "normalizeButtonConfig">;
    readonly runtime: UiRuntimeState;
    readonly core: Pick<CoreFeature, "syncPreviewOrientation">;
    readonly screenScheduleState: ScreenScheduleStateFeature;
    readonly screensaverTimeout: ScreensaverTimeoutFeature;
    readonly firmwareUpdate: FirmwareUpdateFeature;
    readonly clockBar: ClockBarFeature;
    readonly entityState: Pick<EntityStateFeature, "entityName" | "entityNameForSlot">;
    readonly shell: Pick<ControlsShellFeature, "showBanner" | "switchTab">;
    readonly requestApi: ApplicationApiFeature;
    readonly statusPreview: Pick<AppStatusPreviewFeature, "syncInput" | "updateTempPreview">;
    readonly grid: Pick<GridFeature, "applyImportedButtonOrder" | "cancelMainGridSave" | "flushMainGridSave" | "serializeGrid">;
    readonly artworkPostApi: ArtworkPostApiFeature;
    readonly schedulePostApi: ScreenSchedulePostApiFeature;
    readonly clockBarPostApi: ClockBarPostApiFeature;
    readonly settingsHelpers: Pick<SettingsPageHelpersFeature, "syncAlarmDelayAudioUi" | "syncClockScreensaverControls" | "syncCoverArtScreensaverUi" | "syncMediaPlayerSleepPreventionUi">;
    readonly preview: Pick<PreviewRenderFeature, "render">;
    readonly buttonSettings: Pick<ButtonSettingsFeature, "render">;
}

export interface AppBackupFeature {
    backupExportFileName(value?: unknown): string;
    normalizeImportedPanelSettings(settings?: unknown): unknown;
    gridColsForImportedSettings(settings?: unknown): number;
    exportConfig(): Promise<void>;
    importConfig(): void;
}

export function createAppBackupFeature(controllers: AppBackupControllers): AppBackupFeature {
    const { syncAlarmDelayAudioUi, syncClockScreensaverControls, syncCoverArtScreensaverUi, syncMediaPlayerSleepPreventionUi } = controllers.settingsHelpers;
    const { render: renderPreview } = controllers.preview;
    const { render: renderButtonSettings } = controllers.buttonSettings;
    const { subpageEntityKeys } = controllers.configPersistence;
    const { createBackupConfig, normalizeButtonConfig: backupNormalizeButtonConfig } = controllers.backupContract;
    const { entityName, entityNameForSlot } = controllers.entityState;
    const { switchTab } = controllers.shell;
    const requestApi = controllers.requestApi;
    const { syncInput, updateTempPreview } = controllers.statusPreview;
    const { applyImportedButtonOrder, cancelMainGridSave, serializeGrid } = controllers.grid;
    const {
        postPresenceSensorEntity,
        postScreensaverCameraImageMode,
        postMediaPlayerSleepPrevention,
        postMediaPlayerSleepPreventionEntity,
        postCoverArtPlaybackControl,
        postCoverArtTrackControls,
        postCoverArtScreensaver,
        postClockOverlay,
        postCoverArtMediaPlayerEntity,
        postCoverArtSecondaryMediaPlayerEntity,
        postCoverArtConditions,
        postCoverArtDelay,
        postCoverArtTrackOverlayDuration,
        postCoverArtHideExternalInput,
        postHomeAssistantArtworkProtocol,
        postHomeAssistantArtworkHost,
        postHomeAssistantArtworkPort,
        postHomeAssistantArtworkEndpointMode,
    } = controllers.artworkPostApi;
    const {
        postBrightnessMode,
        postDisplayBacklightBrightness,
        postBrightnessDawnTime,
        postBrightnessDuskTime,
        postScreenScheduleEnabled,
        postScreenScheduleTrigger,
        postScreenScheduleSensorActivation,
        postScreenScheduleSensorEntity,
        postScreenScheduleOnHour,
        postScreenScheduleOffHour,
        postScreenScheduleMode,
        postScreenScheduleWakeTimeout,
        postScreenScheduleWakeBrightness,
        postScreenScheduleDimmedBrightness,
        postScreenScheduleClockBrightness,
    } = controllers.schedulePostApi;
    const {
        postClockBrightnessDay,
        postClockBrightnessNight,
        postClockScreensaver,
        postClockBar,
        postClockBarTemperatureEntities,
        postClockBarTime,
        postClockBarNightMode,
        postNetworkStatusIcon,
        postVoiceServices,
        postAlarmDelayAudio,
        postAlarmDelayTts,
        postAlarmDelayEntryAnnouncement,
        postAlarmDelayExitAnnouncement,
        postAlarmDelayBeepVolume,
        postAlarmDelayFinalCountdown,
        postClockBarTemperaturePrecision,
        postTemperatureDegreeSymbol,
        postSubpageChevron,
    } = controllers.clockBarPostApi;
    const {
        postText,
        postSwitch,
        postSelect,
        postScreensaverMode,
        postFirmwareAutoUpdate,
        postFirmwareUpdateFrequency,
        postScreensaverAction,
        postScreensaverDimmedBrightness,
        postScreensaverDimmedBrightnessDay,
        postScreensaverDimmedBrightnessNight,
        postScreensaverTimeout,
        postHomeScreenTimeout,
        postNumber,
    } = requestApi;
    const { syncPreviewOrientation } = controllers.core;
    const {
        buildSubpageGrid,
        parseButtonConfig,
        parseSubpageConfig,
        serializeButtonConfig,
        serializeSubpageConfig,
    } = controllers.codec;
    const els = controllers.runtime.els;
    const { syncUi: syncScreenScheduleUi } = controllers.screenScheduleState;
    const { syncUi: syncScreensaverTimeoutUi } = controllers.screensaverTimeout;
    const { controlsVisible: firmwareUpdateControlsVisible, syncUi: syncFirmwareUpdateUi } = controllers.firmwareUpdate;
    const {
        applyTemperatureEntities: applyClockBarTemperatureEntities,
        temperatureEntities: clockBarTemperatureEntities,
        serializeTemperatureEntities: serializeClockBarTemperatureEntities,
        syncUi: syncClockBarUi,
        syncTemperatureUi,
    } = controllers.clockBar;
    // ── Export / Import ────────────────────────────────────────────────────
    var backupExportController: BackupExportController = controllers.backupExport;
    function backupExportScreenSizeSlug(this: any, value?: any) {
        return backupExportController.screenSizeSlug(value);
    }
    function backupExportFileDate(this: any, value?: any) {
        return backupExportController.fileDate(value);
    }
    function backupExportFileName(this: any, value?: any) {
        return backupExportController.fileName(controllers.layout.config.screenSize, value, controllers.identity?.backup());
    }
    function normalizeImportedPanelSettings(this: any, settings?: any) {
        return controllers.normalizeImportedPanelSettings(settings);
    }
    function gridColsForImportedSettings(this: any, importedSettings?: any) {
        return controllers.gridColsForImportedSettings(importedSettings);
    }
    var backupImportController: BackupImportController<any, any, any> = controllers.backupImport;
    var backupRestoreController: BackupRestoreController<any, any> = controllers.backupRestore;
    var backupFileController: BackupFileController = controllers.backupFile;
    var cardImageBackupAssetProvider = controllers.cardImages.backupAssetProvider;
    function addNativeConfigToBackup(this: any, data: any, nativeDocumentBytes?: Uint8Array) {
        return backupExportController.addNativeConfig(data, {
            "deviceProfile": controllers.layout.deviceId,
            "buttons": state.buttons,
            "subpages": state.subpages,
            "buttonOrder": data.button_order,
            "buttonOnColor": data.button_on_color,
            ...(nativeDocumentBytes ? { nativeDocumentBytes } : {}),
        });
    }
    async function exportConfig(this: any) {
        try { await controllers.clockBar.ensureLayoutLoaded(); }
        catch (error) {
            controllers.shell.showBanner?.((error as Error).message, "error");
            return;
        }
        let identity: PanelIdentityBackup | undefined;
        let identityUnavailable = false;
        try {
            await controllers.identity?.load();
            identity = controllers.identity?.backup();
        } catch { identityUnavailable = true; }
        let nativeDocumentBytes: Uint8Array | undefined;
        let nativeDocument: PanelConfigDocument | undefined;
        try {
            await controllers.waitForInitialState();
            // Publish a debounced layout move before reading the saved snapshot.
            controllers.grid.flushMainGridSave();
            await requestApi.postQueue;
            if (requestApi.postQueueError) throw new Error("Pending changes did not save.");
            nativeDocumentBytes = await controllers.nativePanelConfig?.readForBackup() ?? undefined;
            if (nativeDocumentBytes) nativeDocument = decodeNativeConfigDocument(nativeDocumentBytes);
        } catch {
            controllers.shell.showBanner?.("Could not export the backup. Check that changes have saved and the panel is connected, then try again.", "error");
            return;
        }
        // Project the same saved layout into the portable part of the backup.
        // SSE state can still be arriving or can lag another browser's edits.
        const nativeGrid = nativeDocument ? EspControlModel.parseGridOrder(
            nativeDocument.settings.button_order, controllers.layout.numSlots, controllers.layout.gridCols,
        ) : undefined;
        var data: any = createBackupConfig({
            device: controllers.layout.deviceId,
            slots: controllers.layout.numSlots,
            exported_at: new Date().toISOString(),
            grid: nativeGrid?.grid ?? state.grid,
            sizes: nativeGrid?.sizes ?? state.sizes,
            button_order: nativeDocument ? nativeDocument.settings.button_order || "" : serializeGrid(state.grid),
            button_on_color: nativeDocument ? nativeDocument.settings.button_on_color || "" : state.onColor,
            buttons: nativeDocument ? Array.from({ length: controllers.layout.numSlots }, (_, index) =>
                parseButtonConfig(nativeDocument.buttons[index + 1] || "")) : state.buttons,
            subpages: nativeDocument ? Object.fromEntries(Object.entries(nativeDocument.subpages).map(
                ([slot, value]) => [slot, parseSubpageConfig(value)],
            )) : state.subpages,
            settings: {
                indoor_temp_enable: state._indoorOn,
                outdoor_temp_enable: state._outdoorOn,
                clock_bar_layout: state.clockBarLayout,
                clock_bar_temperature_entities: serializeClockBarTemperatureEntities(clockBarTemperatureEntities()),
                indoor_temp_entity: state.indoorEntity,
                outdoor_temp_entity: state.outdoorEntity,
                temperature_unit: normalizeTemperatureUnit(state.temperatureUnit),
                forecast_order: normalizeForecastOrder(state.forecastOrder),
                clock_bar: state.clockBarOn,
                clock_bar_time: state.clockBarTimeOn,
                clock_bar_night_mode: state.clockBarNightModeOn,
                network_status_icon: state.networkStatusOn,
                voice_services: state.voiceServicesOn,
                alarm_delay_audio: state.alarmDelayAudioOn,
                alarm_delay_tts: state.alarmDelayTtsOn,
                alarm_delay_entry_announcement: state.alarmDelayEntryAnnouncement,
                alarm_delay_exit_announcement: state.alarmDelayExitAnnouncement,
                alarm_delay_beep_volume: state.alarmDelayBeepVolume,
                alarm_delay_final_countdown: state.alarmDelayFinalCountdown,
                clock_bar_temperature_precision: state.clockBarTemperaturePrecision,
                temperature_degree_symbol: state.temperatureDegreeSymbolOn,
                subpage_chevron: state.subpageChevronsOn,
                timezone: state.timezone,
                language: normalizeLanguage(state.language),
                clock_format: state.clockFormat,
                ntp_server_1: state.ntpServer1,
                ntp_server_2: state.ntpServer2,
                ntp_server_3: state.ntpServer3,
                screensaver_mode: getActiveScreensaverMode(),
                presence_sensor_entity: state.presenceEntity,
                ...(state.screensaverSensorSupported ? {
                    screensaver_sensor_entity: state.screensaverSensor.entity,
                    screensaver_sensor_label: state.screensaverSensor.label,
                    screensaver_sensor_unit: state.screensaverSensor.unit,
                } : {}),
                screensaver_camera_entity: state.screensaverCameraEntity,
                screensaver_metadata_entity: state.screensaverMetadataEntity,
                metadata_overlay: state.metadataOverlayOn,
                screensaver_camera_dimming: state.screensaverCameraDimmingSupported ? state.screensaverCameraDimming : undefined,
                screensaver_camera_image_mode: normalizeScreensaverCameraImageMode(state.screensaverCameraImageMode),
                media_player_sleep_prevention: state.mediaPlayerSleepPreventionOn,
                media_player_sleep_prevention_entity: state.mediaPlayerSleepPreventionEntity || state.coverArtMediaPlayerEntity,
                cover_art_screensaver: state.coverArtScreensaverOn,
                clock_date: state.clockDateOn,
                clock_overlay: state.clockOverlayOn,
                cover_art_media_player_entity: state.coverArtMediaPlayerEntity,
                cover_art_secondary_media_player_entity: state.coverArtSecondaryMediaPlayerEntity,
                cover_art_attribute_conditions: state.coverArtAttributeConditions,
                cover_art_delay: state.coverArtDelay,
                cover_art_playback_control: state.coverArtPlaybackControlOn,
                cover_art_track_controls: state.coverArtTrackControlsOn,
                cover_art_track_overlay_duration: state.coverArtTrackOverlayDuration,
                cover_art_hide_external_input: state.coverArtHideExternalInputOn,
                home_assistant_artwork_protocol: normalizeHomeAssistantArtworkProtocol(state.homeAssistantArtworkProtocol),
                home_assistant_artwork_host: String(state.homeAssistantArtworkHost || "").trim().slice(0, 253),
                home_assistant_artwork_port: normalizeHomeAssistantArtworkPort(state.coverArtHomeAssistantPort),
                home_assistant_artwork_endpoint_mode: normalizeHomeAssistantArtworkEndpointMode(
                    state.homeAssistantArtworkEndpointMode,
                    state.homeAssistantArtworkProtocol,
                    state.coverArtHomeAssistantPort),
                firmware_auto_update: !!state.autoUpdate,
                firmware_update_frequency: state.updateFrequency,
                screensaver_action: normalizeScreensaverAction(state.screensaverAction),
                clock_screensaver: state.clockScreensaverOn,
                clock_brightness: state.clockBrightnessDay,
                clock_brightness_day: state.clockBrightnessDay,
                clock_brightness_night: state.clockBrightnessNight,
                screensaver_dimmed_brightness: normalizeScreensaverDimmedBrightness(state.screensaverDimmedBrightness),
                screensaver_dimmed_brightness_day: normalizeScreensaverDimmedBrightness(state.screensaverDimmedBrightnessDay),
                screensaver_dimmed_brightness_night: normalizeScreensaverDimmedBrightness(state.screensaverDimmedBrightnessNight),
                screensaver_timeout: state.screensaverTimeout,
                home_screen_timeout: state.homeScreenTimeout,
                screen_rotation: state.screenRotation,
            },
            screen: {
                brightness_day: Math.round(state.brightnessDayVal),
                brightness_night: Math.round(state.brightnessNightVal),
                brightness_mode: normalizeBrightnessMode(state.brightnessMode),
                theme_mode: normalizeThemeMode(state.themeMode),
                volume_increment: state.volumeIncrement,
                card_curve: state.cardCurveSupported ? normalizeCardCurve(state.cardCurve) : undefined,
                theme_auto_method: normalizeThemeAutoMethod(state.themeAutoMethod),
                theme_light_start: normalizeTimeOfDay(state.themeLightStart, "07:00"),
                theme_dark_start: normalizeTimeOfDay(state.themeDarkStart, "20:00"),
                theme_sunrise_offset: state.themeSunriseOffset,
                theme_sunset_offset: state.themeSunsetOffset,
                manual_brightness: Math.round(state.manualBrightnessVal),
                brightness_dawn_time: normalizeTimeOfDay(state.brightnessDawnTime, "06:00"),
                brightness_dusk_time: normalizeTimeOfDay(state.brightnessDuskTime, "18:00"),
                schedule_trigger: normalizeScheduleTrigger(state.scheduleTrigger, state.scheduleEnabled),
                schedule_enabled: !!state.scheduleEnabled,
                schedule_sensor_activation: normalizeScheduleSensorActivation(state.scheduleSensorActivation),
                schedule_sensor_entity: state.scheduleSensorEntity,
                schedule_on_hour: normalizeHour(state.scheduleOnHour, 6),
                schedule_off_hour: normalizeHour(state.scheduleOffHour, 23),
                schedule_mode: normalizeScheduleMode(state.scheduleMode),
                schedule_wake_timeout: normalizeScheduleWakeTimeout(state.scheduleWakeTimeout),
                schedule_wake_brightness: normalizeScheduleWakeBrightness(state.scheduleWakeBrightness),
                schedule_dimmed_brightness: normalizeScheduleDimmedBrightness(state.scheduleDimmedBrightness),
                schedule_clock_brightness: normalizeScheduleClockBrightness(state.scheduleClockBrightness),
                schedule_clock_text_color: normalizeHexColor(state.scheduleClockTextColor, "FFFFFF"),
            },
        } as any);
        data = addNativeConfigToBackup(data, nativeDocumentBytes);
        if (identity) data.identity = identity;
        var archiveName: any = backupExportController.fileName(controllers.layout.config.screenSize, undefined, identity).replace(/\.json$/i, ".zip");
        const exported = await exportBackupArchive({
            createImageEntries: () => cardImageBackupAssetProvider.createArchiveEntries(),
            download: (entries) => backupFileController.downloadArchive(data, entries, archiveName),
            showBanner: controllers.shell.showBanner,
            async chooseAfterFailure(message) {
                if (window.confirm(message + "\nRetry exporting the full backup?")) return "retry";
                return window.confirm("Export a configuration-only backup without images instead?")
                    ? "configuration-only" : "cancel";
            },
        }).catch((error: unknown) => {
            controllers.shell.showBanner(error instanceof Error ? error.message : "Could not export backup.", "error");
            return false;
        });
        if (exported && identityUnavailable) controllers.shell.showBanner(
            "Backup exported without the panel name because naming is unavailable.", "warning");
    }
    function importConfig(this: any) {
        backupFileController.import(function (data: any, archiveEntries?: any) {
            void (async () => {
                // Validate the complete backup before offering identity changes.
                const validatedPlan = backupImportController.plan(data, { device: controllers.layout.deviceId, slots: controllers.layout.numSlots });
                const themeScreen = validatedPlan.backupPlan.screen || {};
                for (const key of ["theme_sunrise_offset", "theme_sunset_offset"]) {
                    if (Object.prototype.hasOwnProperty.call(themeScreen, key) && parseThemeSunOffset(themeScreen[key]) === null)
                        throw new Error("Invalid " + key.replace(/_/g, " ") + " in backup; use a whole number from -180 to 180 minutes.");
                }
                await controllers.clockBar.ensureLayoutLoaded();
                const restoredClockBar: ClockBarLayout | null | undefined = validatedPlan.importedSettings?.clockBarLayout;
                if (restoredClockBar && !state.clockBarLayoutSupported) throw new Error("Update the device firmware before restoring an editable clock bar.");
                if (restoredClockBar?.items.some(item => item.type === "date") && !controllers.clockBar.availableTypes().includes("date"))
                    throw new Error("Update the device firmware before restoring a clock bar with a Date element.");
                if (restoredClockBar?.items.some(item => item.dateParts !== undefined) && !controllers.clockBar.supportsDateParts())
                    throw new Error("Update the device firmware before restoring custom Clock Bar date details.");
                const restoredName = await controllers.identity?.chooseRestoreName(data);
                if (restoredName === null) return;
                async function applyBackupRestorePlan(this: any, plannedImport: any, restoreProgress: BackupRestoreProgress) {
                var importedSettings: any = plannedImport.importedSettings;
                var importedGridCols: any = plannedImport.importedGridCols;
                var backupPlan: any = plannedImport.backupPlan;
                var nativeDocument: PanelConfigDocument = {
                    deviceProfile: controllers.layout.deviceId,
                    buttons: {},
                    subpages: {},
                    settings: {
                        button_order: "",
                        button_on_color: backupPlan.config.button_on_color,
                    },
                };
                for (var nativeButtonIndex: any = 0; nativeButtonIndex < controllers.layout.numSlots; nativeButtonIndex++) {
                    var nativeButtonValue: any = serializeButtonConfig(backupNormalizeButtonConfig(backupPlan.buttons[nativeButtonIndex]));
                    if (nativeButtonValue)
                        nativeDocument.buttons[nativeButtonIndex + 1] = nativeButtonValue;
                }
                for (var nativeSubpageKey in backupPlan.subpages) {
                    var nativeSubpageValue: any = serializeSubpageConfig(backupPlan.subpages[nativeSubpageKey]);
                    if (nativeSubpageValue)
                        nativeDocument.subpages[Number(nativeSubpageKey)] = nativeSubpageValue;
                }
                var backedUpNativeConfig: any = backupPlan.config.native_config;
                const exactGraph = backedUpNativeConfig?.document_version === 2 &&
                    backedUpNativeConfig.device_profile === controllers.layout.deviceId;
                if (backedUpNativeConfig &&
                    backedUpNativeConfig.device_profile === controllers.layout.deviceId) {
                    nativeDocument = decodeNativeConfigDocument(decodeNativeConfigBackupPayload(backedUpNativeConfig));
                }
                if (!exactGraph) {
                    nativeDocument.settings.button_order = String(nativeDocument.settings.button_order || backupPlan.button_order || "");
                    nativeDocument.settings.button_on_color = String(nativeDocument.settings.button_on_color || backupPlan.config.button_on_color || "");
                    var parsedButtonOrder: any = EspControlModel.parseGridOrder(
                        nativeDocument.settings.button_order,
                        controllers.layout.numSlots,
                        importedGridCols,
                        {});
                    nativeDocument.settings.button_order = EspControlModel.serializeGridOrder(
                        parsedButtonOrder.grid,
                        parsedButtonOrder.sizes);
                }

                function readLegacyText(name: string) {
                    return requestApi.getJsonFirst(requestApi.entityDetailPaths("text", [name], "state"));
                }
                function rejectBackup(message: string): never {
                    requestApi.postQueueError = true;
                    throw Object.assign(new Error(message), { backupMessage: message });
                }
                function queueLegacyLayoutRestore() {
                    if (panelConfigDocumentContainsWifiSharing(nativeDocument)) {
                        const message = "This backup contains Wifi Sharing cards, which require current device firmware. Update the panel before restoring this backup.";
                        rejectBackup(message);
                    }
                    return restoreLegacyLayoutDocument(nativeDocument, {
                        slotCount: controllers.layout.numSlots,
                        subpageEntityKeys: subpageEntityKeys(),
                        entityName: entityName,
                        entityNameForSlot: entityNameForSlot,
                        splitSubpageConfigChunks: EspControlModel.splitSubpageConfigChunks,
                        postText: requestApi.postTextLegacy,
                        readText: readLegacyText,
                    }).then(function (result: any) {
                        if (!result.ok) {
                            requestApi.postQueueError = true;
                            throw Object.assign(new Error(legacyRestoreFailureMessage(result)), {
                                backupMessage: legacyRestoreFailureMessage(result),
                            });
                        }
                        return "legacy-fallback";
                    });
                }
                // Finish a pending grid move before the replacement so its
                // debounce cannot publish the old order after the restore.
                controllers.grid.flushMainGridSave();
                await requestApi.postQueue;
                var nativeController: any = controllers.nativePanelConfig;
                var nativeAvailability: any = nativeController && nativeController.client
                    ? await nativeController.waitForDiscovery()
                    : "legacy-fallback";
                if (nativeAvailability === "failed") {
                    rejectBackup("Could not confirm that this device can safely restore the layout. Check the connection and try again.");
                }
                if (panelPageDocumentDepth(nativeDocument) > 1 &&
                    (nativeAvailability !== true || nativeController.writableNavigationDepth() < 2))
                    rejectBackup(NATIVE_BACKUP_UPDATE_REQUIRED_MESSAGE);
                if ((nativeBackupHasInactiveRecords(nativeDocument, controllers.layout.numSlots) &&
                     nativeController?.client?.preservesInactiveRecords() !== true) ||
                    (nativeAvailability === "legacy-fallback" && Object.keys(nativeDocument.settings)
                      .some(key => key !== "button_order" && key !== "button_on_color"))) {
                    rejectBackup(NATIVE_BACKUP_UPDATE_REQUIRED_MESSAGE);
                }
                var layoutRestoreResult: any;
                if (nativeAvailability === "legacy-fallback") {
                    restoreProgress.layoutWriteStarted();
                    layoutRestoreResult = await queueLegacyLayoutRestore();
                }
                else {
                    restoreProgress.layoutWriteStarted();
                    var nativeRestore: any = nativeController.writeDocument(nativeDocument);
                    layoutRestoreResult = nativeRestore ? await nativeRestore : "failed";
                    if (layoutRestoreResult === "legacy-fallback") {
                        layoutRestoreResult = await queueLegacyLayoutRestore();
                    }
                    else if (layoutRestoreResult === "firmware-update-required") {
                        rejectBackup(NATIVE_BACKUP_UPDATE_REQUIRED_MESSAGE);
                    }
                    else if (layoutRestoreResult === "mirror-failed") {
                        // The native document is durable, but the controller has
                        // already warned that its downgrade copy is stale.
                        requestApi.postQueueError = true;
                    }
                    else if (layoutRestoreResult !== "saved") {
                        rejectBackup("The layout save could not be confirmed. Check the display before retrying. No other backup settings were changed.");
                    }
                }
                await restoreProgress.layoutPersisted();

                // Do not change the editor or unrelated device settings until
                // the complete layout has been accepted by the target firmware.
                cancelMainGridSave();
                var activeGridCols: any = controllers.layout.gridCols;
                controllers.layout.gridCols = importedGridCols;
                try {
                    state.buttons = [];
                    for (var canonicalButtonIndex: any = 0; canonicalButtonIndex < controllers.layout.numSlots; canonicalButtonIndex++)
                        state.buttons[canonicalButtonIndex] = parseButtonConfig(nativeDocument.buttons[canonicalButtonIndex + 1] || "");
                    state.subpages = {};
                    state.subpageRaw = {};
                    for (var canonicalSubpageKey in nativeDocument.subpages) {
                        var canonicalSubpage: any = parseSubpageConfig(nativeDocument.subpages[Number(canonicalSubpageKey)] || "");
                        buildSubpageGrid(canonicalSubpage);
                        state.subpages[canonicalSubpageKey] = canonicalSubpage;
                    }
                    const displayOrder = applyImportedButtonOrder(nativeDocument.settings.button_order || "", {});
                    if (!exactGraph) nativeDocument.settings.button_order = displayOrder;
                }
                finally {
                    controllers.layout.gridCols = activeGridCols;
                }
                state.nativePanelDocument = { ...nativeDocument, buttons: { ...nativeDocument.buttons }, subpages: { ...nativeDocument.subpages }, settings: { ...nativeDocument.settings } };
                state.nativeHasNestedPages = panelPageDocumentDepth(nativeDocument) > 1;
                state.nativeConfigReadOnly = false;
                state.subpageSavePending = {};
                state.pendingButtonOrderRaw = nativeDocument.settings.button_order || "";
                state.onColor = nativeDocument.settings.button_on_color || backupPlan.config.button_on_color || WEB_UI_COLORS.primary;
                if (els.setOnColor && els.setOnColor._syncColor)
                    els.setOnColor._syncColor(state.onColor);
                if (backupPlan.settings) {
                    var s: any = backupPlan.settings;
                    if (state.clockBarLayoutSupported) {
                        const response = await resetAwareFetch("/api/v1/clock-bar", { method: "POST", credentials: "include", headers: { "Content-Type": "application/json" }, body: importedSettings.clockBarLayout ? JSON.stringify(importedSettings.clockBarLayout) : '{"legacy":true}' });
                        if (!response.ok) throw new Error("Could not restore clock bar layout.");
                    }
                    state._clockBarTemperatureVisibilityReceived = true;
                    state._outdoorOn = importedSettings.outdoorTempEnable;
                    state._indoorOn = importedSettings.indoorTempEnable;
                    applyClockBarTemperatureEntities(importedSettings.clockBarTemperatureEntities, false);
                    postClockBarTemperatureEntities(serializeClockBarTemperatureEntities(importedSettings.clockBarTemperatureEntities));
                    postSwitch(entityName("outdoor_temp_enable"), importedSettings.outdoorTempEnable);
                    postSwitch(entityName("indoor_temp_enable"), importedSettings.indoorTempEnable);
                    postText(entityName("outdoor_temp_entity"), importedSettings.outdoorTempEntity);
                    postText(entityName("indoor_temp_entity"), importedSettings.indoorTempEntity);
                    postClockBar(importedSettings.clockBar);
                    postClockBarTime(importedSettings.clockBarTime);
                    postClockBarNightMode(importedSettings.clockBarNightMode);
                    postNetworkStatusIcon(importedSettings.networkStatusIcon);
                    if (controllers.layout.config.features && controllers.layout.config.features.voiceServices)
                        postVoiceServices(importedSettings.voiceServices);
                    if (controllers.layout.config.features && controllers.layout.config.features.alarmDelayAudio) {
                        postAlarmDelayAudio(importedSettings.alarmDelayAudio);
                        postAlarmDelayTts(importedSettings.alarmDelayTts);
                        postAlarmDelayEntryAnnouncement(importedSettings.alarmDelayEntryAnnouncement);
                        postAlarmDelayExitAnnouncement(importedSettings.alarmDelayExitAnnouncement);
                        postAlarmDelayBeepVolume(importedSettings.alarmDelayBeepVolume);
                        postAlarmDelayFinalCountdown(importedSettings.alarmDelayFinalCountdown);
                    }
                    postClockBarTemperaturePrecision(importedSettings.clockBarTemperaturePrecision);
                    postTemperatureDegreeSymbol(importedSettings.temperatureDegreeSymbol);
                    postSubpageChevron(importedSettings.subpageChevron);
                    var importedTimezone: any = importedSettings.timezone;
                    var importedTemperatureUnit: any = importedSettings.temperatureUnit;
                    var importedForecastOrder: any = importedSettings.forecastOrder;
                    var importedLanguage: any = importedSettings.language;
                    var importedClockFormat: any = importedSettings.clockFormat;
                    var hasNtpServer1: any = importedSettings.hasNtpServer1;
                    var hasNtpServer2: any = importedSettings.hasNtpServer2;
                    var hasNtpServer3: any = importedSettings.hasNtpServer3;
                    var importedNtpServer1: any = importedSettings.ntpServer1;
                    var importedNtpServer2: any = importedSettings.ntpServer2;
                    var importedNtpServer3: any = importedSettings.ntpServer3;
                    if (s.timezone)
                        postSelect(entityName("screen_timezone"), importedTimezone);
                    if (s.language)
                        postSelect(entityName("screen_language"), importedLanguage);
                    postSelect(entityName("screen_temperature_unit"), importedTemperatureUnit);
                    postSelect(entityName("screen_forecast_order"), importedForecastOrder);
                    if (s.clock_format)
                        postSelect(entityName("screen_clock_format"), importedClockFormat);
                    if (hasNtpServer1) {
                        postText(entityName("screen_ntp_server_1"), importedNtpServer1);
                    }
                    if (hasNtpServer2) {
                        postText(entityName("screen_ntp_server_2"), importedNtpServer2);
                    }
                    if (hasNtpServer3) {
                        postText(entityName("screen_ntp_server_3"), importedNtpServer3);
                    }
                    var importedScreensaverMode: any = importedSettings.screensaverMode;
                    postScreensaverMode(importedScreensaverMode);
                    postPresenceSensorEntity(importedSettings.presenceSensorEntity);
                    if (state.screensaverSensorSupported) {
                        const readings = {
                            entity: importedSettings.screensaverSensorEntity,
                            label: importedSettings.screensaverSensorLabel,
                            unit: importedSettings.screensaverSensorUnit,
                        };
                        for (const key of ["entity", "label", "unit"] as const) {
                            const value = readings[key];
                            if (value === undefined) continue;
                            postText(entityName(`screen_saver_sensor_${key}`), value);
                            state.screensaverSensor[key] = value;
                        }
                    }
                    if (controllers.layout.config.features?.cameraScreensaver && state.screensaverCameraSupported)
                        postText(entityName("screen_saver_camera_entity"), importedSettings.screensaverCameraEntity);
                    if (controllers.layout.config.features?.cameraScreensaver && state.screensaverCameraSupported)
                        postText(entityName("screen_saver_metadata_entity"), importedSettings.screensaverMetadataEntity);
                    if (controllers.layout.config.features?.cameraScreensaver && state.screensaverCameraSupported)
                        postScreensaverCameraImageMode(importedSettings.screensaverCameraImageMode);
                    const hasCameraDimming = s.screensaver_camera_dimming !== undefined;
                    if (hasCameraDimming && controllers.layout.config.features?.cameraScreensaver && state.screensaverCameraDimmingSupported)
                        controllers.artworkPostApi.postScreensaverCameraDimming(importedSettings.screensaverCameraDimming);
                    postMediaPlayerSleepPrevention(importedSettings.mediaPlayerSleepPrevention);
                    postMediaPlayerSleepPreventionEntity(importedSettings.mediaPlayerSleepPreventionEntity);
                    postCoverArtPlaybackControl(importedSettings.coverArtPlaybackControl);
                    if (s.cover_art_track_controls !== undefined)
                        postCoverArtTrackControls(importedSettings.coverArtTrackControls);
                    postCoverArtScreensaver(importedSettings.coverArtScreensaver);
                    if (state.clockDateSupported) controllers.clockBarPostApi.postClockDate(importedSettings.clockDate);
                    if (state.clockOverlaySupported) postClockOverlay(importedSettings.clockOverlay);
                    if (controllers.layout.config.features?.cameraScreensaver && state.screensaverCameraSupported)
                        controllers.artworkPostApi.postMetadataOverlay(importedSettings.metadataOverlay);
                    postCoverArtMediaPlayerEntity(importedSettings.coverArtMediaPlayerEntity);
                    postCoverArtSecondaryMediaPlayerEntity(importedSettings.coverArtSecondaryMediaPlayerEntity);
                    postCoverArtConditions(importedSettings.coverArtAttributeConditions);
                    postCoverArtDelay(importedSettings.coverArtDelay);
                    postCoverArtTrackOverlayDuration(importedSettings.coverArtTrackOverlayDuration);
                    postCoverArtHideExternalInput(importedSettings.coverArtHideExternalInput);
                    postHomeAssistantArtworkProtocol(importedSettings.coverArtHomeAssistantProtocol);
                    postHomeAssistantArtworkHost(importedSettings.coverArtHomeAssistantHost);
                    postHomeAssistantArtworkPort(importedSettings.coverArtHomeAssistantPort);
                    postHomeAssistantArtworkEndpointMode(importedSettings.coverArtHomeAssistantEndpointMode);
                    if (firmwareUpdateControlsVisible()) {
                        postFirmwareAutoUpdate(importedSettings.autoUpdate);
                        postFirmwareUpdateFrequency(importedSettings.updateFrequency);
                    }
                    var importedScreensaverAction: any = importedSettings.screensaverAction;
                    if (importedScreensaverAction === "camera" &&
                        (!controllers.layout.config.features?.cameraScreensaver || !state.screensaverCameraSupported))
                        importedScreensaverAction = "off";
                    if (importedScreensaverAction === "sensor_value" && !state.screensaverSensorSupported)
                        importedScreensaverAction = "off";
                    var importedScreensaverDimmedBrightness: any = importedSettings.screensaverDimmedBrightness;
                    var importedScreensaverDimmedBrightnessDay: any = importedSettings.screensaverDimmedBrightnessDay;
                    var importedScreensaverDimmedBrightnessNight: any = importedSettings.screensaverDimmedBrightnessNight;
                    var importedClockBrightnessDay: any = importedSettings.clockBrightnessDay;
                    var importedClockBrightnessNight: any = importedSettings.clockBrightnessNight;
                    postScreensaverAction(importedScreensaverAction);
                    postClockScreensaver(importedScreensaverAction === "clock");
                    postClockBrightnessDay(importedClockBrightnessDay);
                    postClockBrightnessNight(importedClockBrightnessNight);
                    postScreensaverDimmedBrightness(importedScreensaverDimmedBrightness);
                    postScreensaverDimmedBrightnessDay(importedScreensaverDimmedBrightnessDay);
                    postScreensaverDimmedBrightnessNight(importedScreensaverDimmedBrightnessNight);
                    postScreensaverTimeout(importedSettings.screensaverTimeout);
                    postHomeScreenTimeout(importedSettings.homeScreenTimeout);
                    var importedScreenRotation: any = importedSettings.screenRotation;
                    if (controllers.layout.config.features && controllers.layout.config.features.screenRotation)
                        postSelect(entityName("screen_rotation"), importedScreenRotation);
                    state.clockBarLayout = importedSettings.clockBarLayout;
                    state.clockBarTemperatureEntities = importedSettings.clockBarTemperatureEntities;
                    state._clockBarTemperatureEntitiesReceived = true;
                    state._indoorOn = importedSettings.indoorTempEnable;
                    state._outdoorOn = importedSettings.outdoorTempEnable;
                    state.indoorEntity = importedSettings.indoorTempEntity;
                    state.outdoorEntity = importedSettings.outdoorTempEntity;
                    state.temperatureUnit = importedTemperatureUnit;
                    state.forecastOrder = importedForecastOrder;
                    state.clockBarOn = importedSettings.clockBar;
                    state.clockBarTimeOn = importedSettings.clockBarTime;
                    state.clockBarNightModeOn = importedSettings.clockBarNightMode;
                    state.networkStatusOn = importedSettings.networkStatusIcon;
                    state.voiceServicesOn = importedSettings.voiceServices;
                    state.alarmDelayAudioOn = importedSettings.alarmDelayAudio;
                    state.alarmDelayTtsOn = importedSettings.alarmDelayTts;
                    state.alarmDelayEntryAnnouncement = importedSettings.alarmDelayEntryAnnouncement;
                    state.alarmDelayExitAnnouncement = importedSettings.alarmDelayExitAnnouncement;
                    state.alarmDelayBeepVolume = importedSettings.alarmDelayBeepVolume;
                    state.alarmDelayFinalCountdown = importedSettings.alarmDelayFinalCountdown;
                    state.clockBarTemperaturePrecision = importedSettings.clockBarTemperaturePrecision;
                    state.temperatureDegreeSymbolOn = importedSettings.temperatureDegreeSymbol;
                    state.subpageChevronsOn = importedSettings.subpageChevron;
                    state.timezone = importedTimezone;
                    state.language = importedLanguage;
                    state.clockFormat = importedClockFormat;
                    state.ntpServer1 = importedNtpServer1;
                    state.ntpServer2 = importedNtpServer2;
                    state.ntpServer3 = importedNtpServer3;
                    state.customNtpServers = hasCustomNtpServers();
                    state.screensaverMode = importedScreensaverMode;
                    state._screensaverModeReceived = true;
                    state.presenceEntity = importedSettings.presenceSensorEntity;
                    state.screensaverCameraEntity = importedSettings.screensaverCameraEntity;
                    state.screensaverMetadataEntity = importedSettings.screensaverMetadataEntity;
                    state.metadataOverlayOn = importedSettings.metadataOverlay;
                    if (hasCameraDimming && state.screensaverCameraDimmingSupported)
                        state.screensaverCameraDimming = importedSettings.screensaverCameraDimming;
                    state.screensaverCameraImageMode = normalizeScreensaverCameraImageMode(importedSettings.screensaverCameraImageMode);
                    state.mediaPlayerSleepPreventionOn = importedSettings.mediaPlayerSleepPrevention;
                    state.mediaPlayerSleepPreventionEntity = importedSettings.mediaPlayerSleepPreventionEntity;
                    state.coverArtScreensaverOn = importedSettings.coverArtScreensaver;
                    state.clockDateOn = importedSettings.clockDate;
                    state.clockOverlayOn = importedSettings.clockOverlay;
                    state.coverArtMediaPlayerEntity = importedSettings.coverArtMediaPlayerEntity;
                    state.coverArtSecondaryMediaPlayerEntity = importedSettings.coverArtSecondaryMediaPlayerEntity;
                    state.coverArtAttributeConditions = importedSettings.coverArtAttributeConditions;
                    state.coverArtDelay = importedSettings.coverArtDelay;
                    state.coverArtPlaybackControlOn = importedSettings.coverArtPlaybackControl;
                    if (s.cover_art_track_controls !== undefined)
                        state.coverArtTrackControlsOn = importedSettings.coverArtTrackControls;
                    state.coverArtTrackOverlayDuration = importedSettings.coverArtTrackOverlayDuration;
                    state.coverArtHideExternalInputOn = importedSettings.coverArtHideExternalInput;
                    state.homeAssistantArtworkProtocol = importedSettings.coverArtHomeAssistantProtocol;
                    state.homeAssistantArtworkHost = importedSettings.coverArtHomeAssistantHost;
                    state.coverArtHomeAssistantPort = importedSettings.coverArtHomeAssistantPort;
                    state.homeAssistantArtworkEndpointMode = importedSettings.coverArtHomeAssistantEndpointMode;
                    state.autoUpdate = importedSettings.autoUpdate;
                    state.updateFrequency = importedSettings.updateFrequency;
                    state.screensaverAction = importedScreensaverAction;
                    state._screensaverActionReceived = true;
                    state.clockScreensaverOn = importedScreensaverAction === "clock";
                    state.clockBrightnessDay = importedClockBrightnessDay;
                    state.clockBrightnessNight = importedClockBrightnessNight;
                    state.screensaverDimmedBrightness = importedScreensaverDimmedBrightness;
                    state.screensaverDimmedBrightnessDay = importedScreensaverDimmedBrightnessDay;
                    state.screensaverDimmedBrightnessNight = importedScreensaverDimmedBrightnessNight;
                    state.screensaverTimeout = importedSettings.screensaverTimeout;
                    state.homeScreenTimeout = importedSettings.homeScreenTimeout;
                    state.screenRotation = importedScreenRotation;
                    syncTemperatureUi();
                    syncClockBarUi();
                    syncAlarmDelayAudioUi();
                    if (els.setTemperatureUnit)
                        els.setTemperatureUnit.value = state.temperatureUnit;
                    if (els.setForecastOrder)
                        els.setForecastOrder.value = state.forecastOrder;
                    syncInput(els.setPresence, state.presenceEntity);
                    syncInput(els.setScreensaverCamera, state.screensaverCameraEntity);
                    syncInput(els.setScreensaverMetadata, state.screensaverMetadataEntity);
                    syncInput(els.setSchedulePresence, state.scheduleSensorEntity);
                    syncMediaPlayerSleepPreventionUi();
                    syncInput(els.setCoverArtMediaPlayer, state.coverArtMediaPlayerEntity);
                    syncInput(els.setCoverArtSecondaryMediaPlayer, state.coverArtSecondaryMediaPlayerEntity);
                    syncInput(els.setCoverArtConditions, state.coverArtAttributeConditions);
                    syncCoverArtScreensaverUi();
                    if (els.setAutoUpdate)
                        els.setAutoUpdate.checked = state.autoUpdate;
                    if (els.setUpdateFreq)
                        els.setUpdateFreq.value = state.updateFrequency;
                    syncFirmwareUpdateUi();
                    if (els.setTimezone)
                        els.setTimezone.value = state.timezone;
                    syncLanguageSelect(controllers.runtime);
                    if (els.setClockFormat)
                        els.setClockFormat.value = state.clockFormat;
                    syncNtpServerUi(controllers.runtime, syncInput);
                    syncClockScreensaverControls();
                    syncScreensaverTimeoutUi();
                    syncIdleUi(controllers.runtime);
                    if (els.setScreenRotation)
                        els.setScreenRotation.value = state.screenRotation;
                    syncPreviewOrientation();
                    if (els.setSsMode)
                        els.setSsMode(getActiveScreensaverMode());
                    updateTempPreview();
                }
                var screenSettings: any = backupPlan.screen;
                if (screenSettings) {
                    var importedScreenSettings: any = EspControlModel.normalizeBackupScreenSettings(screenSettings, {
                        scheduleWakeBrightness: state.scheduleWakeBrightness,
                        scheduleDimmedBrightness: state.scheduleDimmedBrightness,
                        scheduleClockBrightness: state.scheduleClockBrightness,
                        scheduleClockTextColor: state.scheduleClockTextColor,
                        scheduleSensorActivation: state.scheduleSensorActivation,
                        manualBrightnessVal: state.manualBrightnessVal,
                    }, importedSettings ? importedSettings.presenceSensorEntity : state.presenceEntity);
                    state.brightnessDayVal = importedScreenSettings.brightnessDayVal;
                    state.brightnessNightVal = importedScreenSettings.brightnessNightVal;
                    state.brightnessMode = importedScreenSettings.brightnessMode;
                    // Optional fields keep older backups compatible and leave
                    // an existing theme choice alone when those fields are absent.
                    if (Object.prototype.hasOwnProperty.call(screenSettings, "theme_mode"))
                        state.themeMode = normalizeThemeMode(screenSettings.theme_mode);
                    if (state.cardCurveSupported && Object.prototype.hasOwnProperty.call(screenSettings, "card_curve")) {
                        state.cardCurve = normalizeCardCurve(screenSettings.card_curve);
                        syncCardCurveUi(state, controllers.runtime);
                        syncPreviewOrientation(true);
                    }
                    if (Object.prototype.hasOwnProperty.call(screenSettings, "theme_auto_method") ||
                        screenSettings.theme_mode === "Sun" || screenSettings.theme_mode === "Schedule")
                        state.themeAutoMethod = normalizeThemeAutoMethod(screenSettings.theme_auto_method || screenSettings.theme_mode);
                    if (Object.prototype.hasOwnProperty.call(screenSettings, "theme_light_start"))
                        state.themeLightStart = normalizeTimeOfDay(screenSettings.theme_light_start, "07:00");
                    if (Object.prototype.hasOwnProperty.call(screenSettings, "theme_dark_start"))
                        state.themeDarkStart = normalizeTimeOfDay(screenSettings.theme_dark_start, "20:00");
                    if (Object.prototype.hasOwnProperty.call(screenSettings, "theme_sunrise_offset"))
                        state.themeSunriseOffset = parseThemeSunOffset(screenSettings.theme_sunrise_offset)!;
                    if (Object.prototype.hasOwnProperty.call(screenSettings, "theme_sunset_offset"))
                        state.themeSunsetOffset = parseThemeSunOffset(screenSettings.theme_sunset_offset)!;
                    state.manualBrightnessVal = importedScreenSettings.manualBrightnessVal;
                    state.brightnessDawnTime = importedScreenSettings.brightnessDawnTime;
                    state.brightnessDuskTime = importedScreenSettings.brightnessDuskTime;
                    state.scheduleTrigger = importedScreenSettings.scheduleTrigger;
                    state.scheduleEnabled = importedScreenSettings.scheduleEnabled;
                    state.scheduleSensorActivation = importedScreenSettings.scheduleSensorActivation;
                    state.scheduleSensorEntity = importedScreenSettings.scheduleSensorEntity;
                    state.scheduleOnHour = importedScreenSettings.scheduleOnHour;
                    state.scheduleOffHour = importedScreenSettings.scheduleOffHour;
                    state.scheduleMode = importedScreenSettings.scheduleMode;
                    state.scheduleWakeTimeout = importedScreenSettings.scheduleWakeTimeout;
                    state.scheduleWakeBrightness = importedScreenSettings.scheduleWakeBrightness;
                    state.scheduleDimmedBrightness = importedScreenSettings.scheduleDimmedBrightness;
                    state.scheduleClockBrightness = importedScreenSettings.scheduleClockBrightness;
                    state.scheduleClockTextColor = importedScreenSettings.scheduleClockTextColor;
                    postNumber(entityName("screen_daytime_brightness"), state.brightnessDayVal);
                    postNumber(entityName("screen_nighttime_brightness"), state.brightnessNightVal);
                    postBrightnessMode(state.brightnessMode);
                    if (Object.prototype.hasOwnProperty.call(screenSettings, "theme_light_start"))
                        requestApi.postText(entityName("screen_theme_light_start"), state.themeLightStart);
                    if (Object.prototype.hasOwnProperty.call(screenSettings, "theme_dark_start"))
                        requestApi.postText(entityName("screen_theme_dark_start"), state.themeDarkStart);
                    if (Object.prototype.hasOwnProperty.call(screenSettings, "theme_sunrise_offset"))
                        requestApi.postNumber(entityName("screen_theme_sunrise_offset"), state.themeSunriseOffset);
                    if (Object.prototype.hasOwnProperty.call(screenSettings, "theme_sunset_offset"))
                        requestApi.postNumber(entityName("screen_theme_sunset_offset"), state.themeSunsetOffset);
                    if (Object.prototype.hasOwnProperty.call(screenSettings, "theme_auto_method") ||
                        screenSettings.theme_mode === "Sun" || screenSettings.theme_mode === "Schedule")
                        requestApi.postSelect(entityName("screen_theme_auto_method"), state.themeAutoMethod);
                    if (Object.prototype.hasOwnProperty.call(screenSettings, "theme_mode"))
                        requestApi.postSelect(entityName("screen_theme_mode"), state.themeMode);
                    const volumeIncrement = String(screenSettings.volume_increment ?? "");
                    if (state.volumeIncrement !== undefined && VOLUME_INCREMENT_OPTIONS.includes(volumeIncrement))
                        requestApi.postSelect(entityName("screen_volume_increment"), volumeIncrement);
                    if (state.cardCurveSupported && Object.prototype.hasOwnProperty.call(screenSettings, "card_curve"))
                        requestApi.postSelect(entityName("screen_card_curve"), state.cardCurve);
                    if (state.brightnessMode === "manual")
                        postDisplayBacklightBrightness(state.manualBrightnessVal);
                    postBrightnessDawnTime(state.brightnessDawnTime);
                    postBrightnessDuskTime(state.brightnessDuskTime);
                    postScreenScheduleTrigger(state.scheduleTrigger);
                    postScreenScheduleSensorActivation(state.scheduleSensorActivation);
                    postScreenScheduleSensorEntity(state.scheduleSensorEntity);
                    postScreenScheduleOnHour(state.scheduleOnHour);
                    postScreenScheduleOffHour(state.scheduleOffHour);
                    postScreenScheduleMode(state.scheduleMode);
                    postScreenScheduleWakeTimeout(state.scheduleWakeTimeout);
                    postScreenScheduleWakeBrightness(state.scheduleWakeBrightness);
                    postScreenScheduleDimmedBrightness(state.scheduleDimmedBrightness);
                    postScreenScheduleClockBrightness(state.scheduleClockBrightness);
                    postText(entityName("screen_schedule_clock_text_color"), state.scheduleClockTextColor);
                    postScreenScheduleEnabled(state.scheduleEnabled);
                    els.setManualBrightness?.(state.manualBrightnessVal);
                    els.setDayBrightness?.(state.brightnessDayVal);
                    els.setNightBrightness?.(state.brightnessNightVal);
                    syncScreenScheduleUi();
                    syncThemeSettingsUi(state, controllers.runtime);
                }
                state.selectedSlots = [];
                state.lastClickedSlot = -1;
                renderPreview();
                renderButtonSettings();
                switchTab("screen");
                await requestApi.postQueue;
                if (!requestApi.postQueueError) {
                    await clearScreensaverPinForRestore(resetAwareFetch);
                    await els.syncScreensaverPinUi?.();
                }
                return layoutRestoreResult;
                }
                const restore = archiveEntries
                    ? cardImageBackupAssetProvider.createRestore(archiveEntries) : undefined;
                const restored = await backupRestoreController.restore(data, {
                    device: controllers.layout.deviceId,
                    slots: controllers.layout.numSlots,
                }, applyBackupRestorePlan, restore ? {
                    stage: () => restore.stage(),
                    remap(plannedImport) {
                        const references = restore.remapImportedReferences(plannedImport.backupPlan);
                        const config = plannedImport.backupPlan.config;
                        if (config.native_config) {
                            config.native_config = remapNativeBackupCardImages(config.native_config, references);
                        }
                    },
                    commit: () => restore.commit(),
                    rollback: () => restore.rollback(),
                } : undefined);
                if (restored && typeof restoredName === "string") {
                    try { await controllers.identity?.saveAndRestart(restoredName); }
                    catch (error) {
                        throw Object.assign(new Error("Configuration restored, but panel naming or restart failed: " + (error as Error).message), {
                            backupMessage: "Configuration restored, but panel naming or restart failed: " + (error as Error).message,
                        });
                    }
                }
            })().catch((error) => {
                controllers.shell.showBanner?.((error as Error).message || "Could not restore backup", "error");
            });
        });
    }
    return {
        backupExportFileName: (value) => backupExportFileName(value),
        normalizeImportedPanelSettings: (settings) => normalizeImportedPanelSettings(settings),
        gridColsForImportedSettings: (settings) => gridColsForImportedSettings(settings),
        exportConfig: () => exportConfig(),
        importConfig: () => importConfig(),
    };
}
