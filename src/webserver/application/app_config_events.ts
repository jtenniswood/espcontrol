import { state } from "../state/app_instance";
import type { PanelConfigDocument } from "../model";
import * as EspControlModel from "../model";
import type { ConfigPersistenceFeature } from "./config_post_api";
import type { ConfigCodecFeature } from "./config_codec";
import type { ApplicationLayoutState } from "./application_context";
import type { ButtonSettingsRenderQueueFeature } from "./button_settings_render_queue";

export interface ConfigEventPattern {
    readonly re: RegExp;
    readonly fn: (match: RegExpMatchArray, value: string, data: unknown) => void;
}

export interface AppConfigEventsFeature {
    ensureSubpageRaw(slot: number): any;
    applyButtonConfigStateEvent(slot: number, value: string): void;
    applySubpageConfigStateEvent(slot: number, key: string, value: string): void;
    applyNativeLayout(document: PanelConfigDocument): void;
    patterns(): ConfigEventPattern[];
}

export function createAppConfigEventsFeature(
    configPersistence: ConfigPersistenceFeature,
    codec: ConfigCodecFeature,
    layout: ApplicationLayoutState,
    renderQueue: ButtonSettingsRenderQueueFeature,
): AppConfigEventsFeature {
    const { parseButtonConfig, buttonConfigNeedsMigration, applySubpageRaw, parseSubpageConfig, buildSubpageGrid } = codec;
    // ── Config Event Handlers ─────────────────────────────────────────────
    function ensureSubpageRaw(this: any, slot?: any) {
        if (!state.subpageRaw[slot]) {
            state.subpageRaw[slot] = { main: "", ext: "", ext2: "", ext3: "", ext4: "", ext5: "", ext6: "", ext7: "" };
        }
        return state.subpageRaw[slot];
    }
    function applyButtonConfigStateEvent(this: any, slot?: any, val?: any) {
        if (state.nativePageSnapshotLoaded || state.nativeHasNestedPages) return;
        var b: any = state.buttons[slot - 1];
        var migrateConfig: any = buttonConfigNeedsMigration(val || "");
        var parsed: any = parseButtonConfig(val || "");
        b.entity = parsed.entity;
        b.label = parsed.label;
        b.icon = parsed.icon;
        b.icon_on = parsed.icon_on;
        b.sensor = parsed.sensor;
        b.unit = parsed.unit;
        b.type = parsed.type;
        b.precision = parsed.precision;
        b.options = parsed.options;
        EspControlModel.setCardBackgroundAssetId(
            b, EspControlModel.cardBackgroundAssetId(parsed));
        if (migrateConfig && !state.nativeConfigLoading && !state.nativeTransferActive)
            configPersistence.saveButtonConfig(slot);
        renderQueue.schedule();
    }
    function applySubpageConfigStateEvent(this: any, slot?: any, key?: any, val?: any) {
        // Native snapshots are complete transactions. Late legacy chunks can
        // belong to the initial read or an older generation and must not be
        // combined with a newly accepted snapshot.
        if (state.nativePageSnapshotLoaded || state.nativeHasNestedPages) return;
        ensureSubpageRaw(slot)[key] = val || "";
        applySubpageRaw(slot);
    }
    function applyNativeLayout(document: PanelConfigDocument): void {
        // The graph loader owns refreshes after its first complete snapshot.
        if (state.nativePageSnapshotLoaded) return;
        state.subpages = {};
        state.subpageRaw = {};
        state.subpageSavePending = {};
        for (let slot = 1; slot <= layout.totalSlots; slot++) {
            state.buttons[slot - 1] = parseButtonConfig(document.buttons[slot] || "");
            const subpage = document.subpages[slot];
            if (subpage) {
                const parsed = parseSubpageConfig(subpage);
                buildSubpageGrid(parsed);
                state.subpages[slot] = parsed;
            }
        }
        renderQueue.schedule();
    }
    function configEventPatterns(this: any) {
        return [
            {
                re: /^text-button_(\d+)_config$/,
                fn: function (this: any, m?: any, val?: any) {
                    var slot: any = parseInt(m[1], 10);
                    if (slot < 1 || slot > layout.totalSlots)
                        return;
                    applyButtonConfigStateEvent(slot, val);
                },
            },
            {
                re: /^text-subpage_(\d+)_config$/,
                fn: function (this: any, m?: any, val?: any) {
                    var slot: any = parseInt(m[1], 10);
                    if (slot < 1 || slot > layout.totalSlots)
                        return;
                    applySubpageConfigStateEvent(slot, "main", val);
                },
            },
            {
                re: /^text-subpage_(\d+)_config_ext$/,
                fn: function (this: any, m?: any, val?: any) {
                    var slot: any = parseInt(m[1], 10);
                    if (slot < 1 || slot > layout.totalSlots)
                        return;
                    applySubpageConfigStateEvent(slot, "ext", val);
                },
            },
            {
                re: /^text-subpage_(\d+)_config_ext_2$/,
                fn: function (this: any, m?: any, val?: any) {
                    var slot: any = parseInt(m[1], 10);
                    if (slot < 1 || slot > layout.totalSlots)
                        return;
                    applySubpageConfigStateEvent(slot, "ext2", val);
                },
            },
            {
                re: /^text-subpage_(\d+)_config_ext_3$/,
                fn: function (this: any, m?: any, val?: any) {
                    var slot: any = parseInt(m[1], 10);
                    if (slot < 1 || slot > layout.totalSlots)
                        return;
                    applySubpageConfigStateEvent(slot, "ext3", val);
                },
            },
            {
                re: /^text-subpage_(\d+)_config_ext_4$/,
                fn: function (this: any, m?: any, val?: any) {
                    var slot: any = parseInt(m[1], 10);
                    if (slot < 1 || slot > layout.totalSlots)
                        return;
                    applySubpageConfigStateEvent(slot, "ext4", val);
                },
            },
            {
                re: /^text-subpage_(\d+)_config_ext_5$/,
                fn: function (this: any, m?: any, val?: any) {
                    var slot: any = parseInt(m[1], 10);
                    if (slot < 1 || slot > layout.totalSlots)
                        return;
                    applySubpageConfigStateEvent(slot, "ext5", val);
                },
            },
            {
                re: /^text-subpage_(\d+)_config_ext_6$/,
                fn: function (this: any, m?: any, val?: any) {
                    var slot: any = parseInt(m[1], 10);
                    if (slot < 1 || slot > layout.totalSlots)
                        return;
                    applySubpageConfigStateEvent(slot, "ext6", val);
                },
            },
            {
                re: /^text-subpage_(\d+)_config_ext_7$/,
                fn: function (this: any, m?: any, val?: any) {
                    var slot: any = parseInt(m[1], 10);
                    if (slot < 1 || slot > layout.totalSlots)
                        return;
                    applySubpageConfigStateEvent(slot, "ext7", val);
                },
            },
        ];
    }
    return {
        ensureSubpageRaw,
        applyButtonConfigStateEvent,
        applySubpageConfigStateEvent,
        applyNativeLayout,
        patterns: configEventPatterns,
    };
}
