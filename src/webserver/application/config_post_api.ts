import { powerGridLayoutError } from "../model/power_card";
import { state } from "../state/app_instance";
import * as EspControlModel from "../model";
import { ENTITY_CATALOG } from "../generated/entity_catalog";
import type { NativePanelConfigController } from "../controllers/native_panel_config_controller";
import type { ConfigCodecFeature } from "./config_codec";
import type { UiRuntimeState } from "./state";
import type { ApplicationLayoutState } from "./application_context";
import type { EntityStateFeature } from "./entity_state";
import type { ControlsShellFeature } from "./controls_shell";
import type { ApplicationApiFeature } from "./api";
import { serializedConfigContainsWifiSharing } from "../features/wifi_sharing_config";

export interface ConfigPersistenceFeature {
    connectCodec(codec: Pick<ConfigCodecFeature, "serializeButtonConfig" | "serializeSubpageConfig">): void;
    connectRequestApi(requestApi: ApplicationApiFeature): void;
    subpageEntityKeys(): string[];
    buttonConfigByteLimit(): number;
    supportsSensorColorRules(): boolean;
    supportsExtendedSensorColorRules(): boolean;
    supportsActionColorRules(): boolean;
    writableNavigationDepth(): number;
    subpageConfigFits(value: string): boolean;
    saveButtonConfig(slot: number): Promise<any>;
    saveButtonConfigAndOrder(slot: number, order: string): Promise<any>;
    saveSubpageEntity(slot: number): unknown;
    subpageChunkShouldPost(slot?: any, keys?: any, chunks?: any, index?: any, previousPendingChunks?: any): boolean;
    scheduleSliderSubpageMigration(slot?: any): void;
}

export function createConfigPersistenceFeature(
    nativePanelConfig: NativePanelConfigController | null = null,
    runtime: UiRuntimeState,
    layout: ApplicationLayoutState,
    entityState: Pick<EntityStateFeature, "entityName" | "entityNameForSlot" | "hasRememberedPostPath">,
    shell: Pick<ControlsShellFeature, "showBanner">,
): ConfigPersistenceFeature {
    const { entityName, entityNameForSlot, hasRememberedPostPath } = entityState;
    const { showBanner } = shell;
    let codec: Pick<ConfigCodecFeature, "serializeButtonConfig" | "serializeSubpageConfig"> | undefined;
    let requestApi: ApplicationApiFeature | undefined;
    function connectCodec(value: Pick<ConfigCodecFeature, "serializeButtonConfig" | "serializeSubpageConfig">) {
        codec = value;
    }
    function connectRequestApi(value: ApplicationApiFeature) {
        requestApi = value;
    }
    function requests(): ApplicationApiFeature {
        if (!requestApi)
            throw new Error("Configuration persistence used before the application API was connected");
        return requestApi;
    }
    function serializeButtonConfig(button: any) {
        if (!codec)
            throw new Error("Configuration persistence used before the codec was connected");
        return codec.serializeButtonConfig(button);
    }
    function serializeSubpageConfig(subpage: any) {
        if (!codec)
            throw new Error("Configuration persistence used before the codec was connected");
        return codec.serializeSubpageConfig(subpage);
    }
    function isWifiSharingButton(button: any) {
        return button && (button.type === "wifi_qr" || button.type === "wifi_qr_card");
    }
    function rejectLegacyWifiSharingSave(api: ApplicationApiFeature) {
        api.postQueueError = true;
        showBanner("Wifi Sharing requires current device firmware. Update the panel before saving this card.", "error");
        return "unsupported";
    }
    function queueNativeSave(nativeSave: Promise<any>, legacyFallback: () => any) {
        var api: any = requests();
        api.postQueue = api.postQueue.then(function () { return nativeSave; }).then(function (result: any) {
            if (result === "legacy-fallback")
                return legacyFallback();
            if (result !== "saved")
                api.postQueueError = true;
            return result;
        });
        return api.postQueue;
    }
    function buttonConfigByteLimit(): number {
        return nativePanelConfig?.maxConfigValueBytes() ?? 255;
    }
    function subpageConfigFits(value: string): boolean {
        var nativeLimit = nativePanelConfig?.maxConfigValueBytes();
        return nativeLimit != null
            ? new TextEncoder().encode(value).length <= nativeLimit
            : !!EspControlModel.splitSubpageConfigChunks(value, subpageEntityKeys().length, 255);
    }
    function rejectOversizedSubpage() {
        requests().postQueueError = true;
        showBanner("Subpage is too large to save. Update the panel firmware for more space, or shorten labels and entity IDs.", "error");
        return Promise.resolve("failed");
    }
    function rejectPowerLayout(buttons: any[], grid: number[], sizes: any, slots: number) {
        const error = powerGridLayoutError(buttons, grid, sizes, slots, layout.gridCols);
        if (!error) return false;
        requests().postQueueError = true;
        showBanner(error, "error");
        return true;
    }
    // ── Config Post API ───────────────────────────────────────────────────
    function saveButtonConfig(this: any, slot?: any) {
        var b: any = state.buttons[slot - 1];
        if (b.type === "power" && rejectPowerLayout(state.buttons, state.grid, state.sizes, layout.numSlots)) return Promise.resolve("unsupported");
        var value: any = serializeButtonConfig(b);
        if (!isWifiSharingButton(b))
            return requests().postText(entityNameForSlot("button_config", slot), value);
        var nativeSave: any = nativePanelConfig
            ? nativePanelConfig.writeText(entityNameForSlot("button_config", slot), value)
            : null;
        if (nativeSave)
            return queueNativeSave(nativeSave, function () { return rejectLegacyWifiSharingSave(requests()); });
        return Promise.resolve(rejectLegacyWifiSharingSave(requests()));
    }
    function saveButtonConfigAndOrder(this: any, slot?: any, order?: any) {
        var b: any = state.buttons[slot - 1];
        var value: any = serializeButtonConfig(b);
        if (b.type === "power") {
            const parsed = EspControlModel.parseGridOrder(String(order || ""), layout.numSlots, layout.gridCols, {});
            if (rejectPowerLayout(state.buttons, parsed.grid, parsed.sizes, layout.numSlots)) return Promise.resolve("unsupported");
        }
        var wifiSharing: any = isWifiSharingButton(b);
        var nativeSave: any = nativePanelConfig
            ? nativePanelConfig.writeButtonAndOrder(Number.parseInt(String(slot), 10), value, String(order || ""))
            : null;
        function saveLegacy(this: any) {
            var api: any = requests();
            if (wifiSharing)
                return rejectLegacyWifiSharingSave(api);
            return api.postTextLegacy(entityNameForSlot("button_config", slot), value)
                .then(function () { return api.postTextLegacy(entityName("button_order"), order); });
        }
        if (nativeSave)
            return queueNativeSave(nativeSave, saveLegacy);
        var api: any = requests();
        api.postQueue = api.postQueue.then(saveLegacy);
        return api.postQueue;
    }
    function subpageEntityKeys(this: any) {
        var keys: any = ENTITY_CATALOG.groups.subpage_slot || [];
        var count: any = (layout.config.features && layout.config.features.subpageConfigChunks) || keys.length;
        count = Math.max(1, Math.min(keys.length, parseInt(count, 10) || keys.length));
        return keys.slice(0, count);
    }
    var SUBPAGE_RAW_CHUNK_FIELDS: any = ["main", "ext", "ext2", "ext3", "ext4", "ext5", "ext6", "ext7"];
    function subpageChunkShouldPost(this: any, slot?: any, keys?: any, chunks?: any, index?: any, previousPendingChunks?: any) {
        if (chunks[index] || index === 0)
            return true;
        var chunkName: any = entityNameForSlot(keys[index], slot);
        if (hasRememberedPostPath("text", chunkName, []))
            return true;
        var raw: any = state.subpageRaw[slot];
        var rawField: any = SUBPAGE_RAW_CHUNK_FIELDS[index];
        return !!((raw && rawField && raw[rawField]) ||
            (previousPendingChunks && previousPendingChunks[index]));
    }
    function saveSubpageEntityLegacy(this: any, slot?: any, full?: any, direct?: any) {
        var keys: any = subpageEntityKeys();
        var chunks: any = EspControlModel.splitSubpageConfigChunks(full, keys.length, 255);
        if (!chunks)
            return rejectOversizedSubpage();
        var previousPendingChunks: any = EspControlModel.splitSubpageConfigChunks(state.subpageSavePending[slot] || "", keys.length, 255) || [];
        state.subpageSavePending[slot] = full;
        var directPosts: any = [];
        for (var ki: any = 0; ki < keys.length; ki++) {
            var chunkName: any = entityNameForSlot(keys[ki], slot);
            var chunk: any = chunks[ki] || "";
            if (!subpageChunkShouldPost(slot, keys, chunks, ki, previousPendingChunks))
                continue;
            if (direct)
                directPosts.push(requests().postTextLegacy(chunkName, chunk));
            else
                requests().postText(chunkName, chunk);
        }
        if (direct)
            return Promise.all(directPosts);
    }
    function saveSubpageEntity(this: any, slot?: any) {
        var sp: any = state.subpages[slot];
        if (sp && rejectPowerLayout(sp.buttons, sp.grid, sp.sizes || {}, layout.totalSlots)) return Promise.resolve("unsupported");
        var full: any = sp ? serializeSubpageConfig(sp) : "";
        if (!subpageConfigFits(full))
            return rejectOversizedSubpage();
        var nativeSave: any = nativePanelConfig
            ? nativePanelConfig.writeSubpage(Number.parseInt(String(slot), 10), full)
            : null;
        if (nativeSave) {
            state.subpageSavePending[slot] = full;
            var api: any = requests();
            api.postQueue = api.postQueue.then(function () { return nativeSave; }).then(function (result: any) {
                if (result === "legacy-fallback" && serializedConfigContainsWifiSharing(full))
                    return rejectLegacyWifiSharingSave(api);
                if (result === "legacy-fallback")
                    return saveSubpageEntityLegacy(slot, full, true);
                if (result !== "saved")
                    api.postQueueError = true;
                return result;
            });
            return api.postQueue;
        }
        if (serializedConfigContainsWifiSharing(full))
            return Promise.resolve(rejectLegacyWifiSharingSave(requests()));
        saveSubpageEntityLegacy(slot, full);
    }
    function scheduleSliderSubpageMigration(this: any, slot?: any) {
        if (state.nativeConfigLoading || state.nativeTransferActive || state.nativeHasNestedPages) return;
        runtime.pendingSliderSubpageMigrations[slot] = true;
        clearTimeout(runtime.sliderMigrationTimer as any);
        runtime.sliderMigrationTimer = setTimeout(function (this: any) {
            var pending: any = runtime.pendingSliderSubpageMigrations;
            runtime.pendingSliderSubpageMigrations = {};
            for (var key in pending) {
                if (state.subpages[key])
                    saveSubpageEntity(key);
            }
        }, 5000);
    }
    return {
        connectCodec,
        connectRequestApi,
        subpageEntityKeys,
        buttonConfigByteLimit,
        supportsSensorColorRules: () => nativePanelConfig?.supportsSensorColorRules() ?? false,
        supportsExtendedSensorColorRules: () => nativePanelConfig?.supportsExtendedSensorColorRules() ?? false,
        supportsActionColorRules: () => nativePanelConfig?.supportsActionColorRules() ?? false,
        writableNavigationDepth: () => nativePanelConfig?.writableNavigationDepth() ?? 1,
        subpageConfigFits,
        saveButtonConfig: (slot) => saveButtonConfig(slot),
        saveButtonConfigAndOrder: (slot, order) => saveButtonConfigAndOrder(slot, order),
        saveSubpageEntity: (slot) => saveSubpageEntity(slot),
        subpageChunkShouldPost,
        scheduleSliderSubpageMigration,
    };
}
