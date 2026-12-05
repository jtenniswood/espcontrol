import * as EspControlModel from "../model";
import type { ApplicationLayoutState } from "./application_context";
import type { AppState } from "../state/types";
import type { UiRuntimeState } from "./state";
import { syncPreviewCorners } from "./preview_corners";
import { cardCurveRadius } from "../model/settings";
import { subpageKind, subpageSensorPrecision } from "./config_subpage_options";

export interface CoreFeatureDependencies {
    readonly state: AppState;
    readonly document: Document;
    readonly clockBarVisibleInPreview: () => boolean;
    readonly postButtonOrder: (value: string) => void;
    readonly saveSubpage: (homeSlot: string) => void;
}

export interface CoreFeature {
    isPortraitRotation(value?: any): boolean;
    activeLayout(): any;
    layoutSection(layout?: any, key?: any): any;
    scaledCqw(value?: any, scale?: any): string;
    scaledCqwText(value?: any, scale?: any): string;
    syncPreviewGridTop(layout?: any, scale?: any): void;
    clockBarVisibleInPreview(): boolean;
    syncPreviewStyleVars(layout?: any, scale?: any): void;
    normalizeGridSpansForLayout(grid?: any, sizes?: any, maxSlots?: any, gridCols?: any, onChanged?: any, maxCardId?: number): any;
    syncPreviewOrientation(preservePendingGrid?: any): void;
    subpageStateDisplayMode(button?: any): string;
    mockNowIso: any;
    useMockNowForTest: any;
    mockNow(): Date;
    now(): Date;
    withMockNow<T>(callback: () => T): T;
}

export function createCoreFeature(
    applicationLayout: ApplicationLayoutState,
    serializeSubpageGrid: (subpage: any) => any,
    runtime: UiRuntimeState,
    dependencies: CoreFeatureDependencies,
): CoreFeature {
    const { state, document, clockBarVisibleInPreview, postButtonOrder, saveSubpage } = dependencies;
    function isPortraitRotation(this: any, value?: any) {
        value = String(value == null ? "0" : value);
        return value === "90" || value === "270";
    }
    function activeLayout(this: any) {
        if (isPortraitRotation(state.screenRotation) && applicationLayout.config.portrait)
            return applicationLayout.config.portrait;
        return applicationLayout.config;
    }
    function previewLayoutScale(): number {
        const { displayWidth, displayHeight, portrait } = applicationLayout.config;
        return portrait && isPortraitRotation(state.screenRotation) && displayWidth && displayHeight
            ? displayWidth / displayHeight
            : 1;
    }
    function layoutSection(this: any, layout?: any, key?: any) {
        return (layout && layout[key]) || (applicationLayout.config as any)[key] || {};
    }
    function scaledCqw(this: any, value?: any, scale?: any) {
        value = parseFloat(value);
        if (!isFinite(value))
            value = 0;
        return (value * scale) + "cqw";
    }
    function scaledCqwText(this: any, value?: any, scale?: any) {
        return String(value || "").replace(/(-?[0-9]+(?:\.[0-9]+)?)cqw/g, function (this: any, _?: any, num?: any) {
            return scaledCqw(num, scale);
        });
    }
    function syncPreviewGridTop(this: any, layout?: any, scale?: any) {
        var grid: any = layoutSection(layout || activeLayout(), "grid");
        scale = scale || previewLayoutScale();
        var compactTop: any = grid.compactTop != null ? grid.compactTop : grid.bottom;
        var gridTop: any = clockBarVisibleInPreview() ? grid.top : compactTop;
        document.documentElement.style.setProperty("--grid-top", scaledCqw(gridTop, scale));
    }
    function syncPreviewStyleVars(this: any, layout?: any, scale?: any) {
        var r: any = document.documentElement.style;
        var topbar: any = layoutSection(layout, "topbar");
        var grid: any = layoutSection(layout, "grid");
        var btn: any = layoutSection(layout, "btn");
        const baseRadius = applicationLayout.config.cardRadiusPixels || 1;
        const curveScale = cardCurveRadius(baseRadius, state.cardCurveSupported ? state.cardCurve : "Large", applicationLayout.config.cardCurveRadii) / baseRadius;
        var sensorBadge: any = layoutSection(layout, "sensorBadge");
        var emptyCell: any = layoutSection(layout, "emptyCell");
        var subpageBadge: any = layoutSection(layout, "subpageBadge");
        r.setProperty("--topbar-h", scaledCqw(topbar.height, scale));
        r.setProperty("--topbar-pad", scaledCqwText(topbar.padding, scale));
        r.setProperty("--topbar-fs", scaledCqw(topbar.fontSize, scale));
        r.setProperty("--topbar-icon", scaledCqw(topbar.iconSize, scale));
        syncPreviewGridTop(layout, scale);
        r.setProperty("--grid-left", scaledCqw(grid.left, scale));
        r.setProperty("--grid-right", scaledCqw(grid.right, scale));
        r.setProperty("--grid-bottom", scaledCqw(grid.bottom, scale));
        r.setProperty("--grid-gap", scaledCqw(grid.gap, scale));
        const columns = applicationLayout.gridCols;
        const horizontalSpacing = Number(grid.left) + Number(grid.right) + (columns - 1) * Number(grid.gap);
        r.setProperty("--grid-column-fraction", String((1 - horizontalSpacing * scale / 100) / columns));
        r.setProperty("--btn-r", scaledCqw(btn.radius * curveScale, scale));
        var previewScreen = document.querySelector(".sp-screen");
        if (previewScreen) {
            const continuous = !!applicationLayout.config.continuousCorners;
            previewScreen.classList.toggle("sp-continuous-corners", continuous);
            syncPreviewCorners(previewScreen as HTMLElement, btn.radius * curveScale * scale,
                emptyCell.radius * curveScale * scale, continuous);
        }
        r.setProperty("--btn-pad", scaledCqw(btn.padding, scale));
        r.setProperty("--btn-icon", scaledCqw(btn.iconSize, scale));
        r.setProperty("--sensor-value", scaledCqw(btn.sensorSize, scale));
        r.setProperty("--sensor-value-large", scaledCqw(btn.largeSensorSize, scale));
        r.setProperty("--btn-label", scaledCqw(btn.labelSize, scale));
        r.setProperty("--btn-small-text", scaledCqw(btn.smallTextSize, scale));
        r.setProperty("--media-title", scaledCqw(btn.mediaTitleSize, scale));
        r.setProperty("--media-cover-title", scaledCqw(btn.coverArtTitleSize, scale));
        r.setProperty("--media-cover-artist", scaledCqw(btn.coverArtArtistSize, scale));
        r.setProperty("--media-control-title", scaledCqw(btn.mediaControlTitleSize, scale));
        r.setProperty("--btn-label-weight", String(btn.labelWeight || 400));
        var labelLines: any = btn.labelLines || 1;
        var labelLinesDouble: any = btn.labelLinesDouble || labelLines;
        r.setProperty("--btn-lines", String(labelLines));
        r.setProperty("--btn-lines-dbl", String(labelLinesDouble));
        r.setProperty("--btn-label-max-height", scaledCqw(btn.labelSize * 1.2 * labelLines, scale));
        r.setProperty("--btn-label-max-height-dbl", scaledCqw(btn.labelSize * 1.2 * labelLinesDouble, scale));
        r.setProperty("--sensor-top", scaledCqw(sensorBadge.top, scale));
        r.setProperty("--sensor-right", scaledCqw(sensorBadge.right, scale));
        r.setProperty("--sensor-fs", scaledCqw(sensorBadge.fontSize, scale));
        r.setProperty("--empty-r", scaledCqw(emptyCell.radius * curveScale, scale));
        r.setProperty("--subpage-fs", scaledCqw(subpageBadge.fontSize, scale));
    }
    function normalizeGridSpansForLayout(this: any, grid?: any, sizes?: any, maxSlots?: any, gridCols?: any, onChanged?: any, maxCardId: number = maxSlots) {
        var previousOrder: any = EspControlModel.serializeGridOrder(grid, sizes || {});
        EspControlModel.clearSpans(grid, maxSlots);
        EspControlModel.applySpans(grid, sizes || {}, maxSlots, gridCols, maxCardId);
        var normalizedOrder: any = EspControlModel.serializeGridOrder(grid, sizes || {});
        if (normalizedOrder !== previousOrder && typeof onChanged === "function")
            onChanged(normalizedOrder);
        return normalizedOrder;
    }
    function syncPreviewOrientation(this: any, preservePendingGrid?: any) {
        var layout: any = activeLayout();
        var screen: any = layout.screen || applicationLayout.config.screen;
        var scale: any = previewLayoutScale();
        applicationLayout.previewSlots = layout.slots || applicationLayout.totalSlots;
        applicationLayout.gridCols = layout.cols || applicationLayout.config.cols;
        applicationLayout.gridRows = layout.rows || Math.ceil(applicationLayout.previewSlots / applicationLayout.gridCols);
        var r: any = document.documentElement.style;
        r.setProperty("--screen-w", screen.width || applicationLayout.config.screen.width);
        r.setProperty("--screen-aspect", screen.aspect || applicationLayout.config.screen.aspect);
        r.setProperty("--grid-cols", "repeat(" + applicationLayout.gridCols + "," + applicationLayout.config.grid!.fr + ")");
        r.setProperty("--grid-rows", "repeat(" + applicationLayout.gridRows + "," + applicationLayout.config.grid!.fr + ")");
        syncPreviewStyleVars(layout, scale);
        var largeSensorUnitOffsetPercent: any = typeof applicationLayout.config.largeSensorUnitOffsetPercent === "number"
            ? applicationLayout.config.largeSensorUnitOffsetPercent : -10;
        r.setProperty("--large-sensor-unit-offset-y", "calc(var(--sensor-value-large) * " + (largeSensorUnitOffsetPercent / 100) + ")");
        if (!preservePendingGrid && state.grid && state.grid.length) {
            normalizeGridSpansForLayout(state.grid, state.sizes, applicationLayout.previewSlots, applicationLayout.gridCols, function (this: any, normalizedOrder?: any) {
                if (runtime.orderReceived && !runtime.nativeLayoutActive)
                    postButtonOrder(normalizedOrder);
            });
        }
        if (!preservePendingGrid && runtime.orderReceived) {
            for (var homeSlot in state.subpages) {
                var sp: any = state.subpages[homeSlot];
                if (!sp || !sp.grid || !sp.grid.length)
                    continue;
                var previousSubpageOrder: any = JSON.stringify(serializeSubpageGrid(sp));
                normalizeGridSpansForLayout(sp.grid, sp.sizes, applicationLayout.previewSlots, applicationLayout.gridCols, undefined, EspControlModel.PANEL_CONFIG_MAX_SLOT_COUNT);
                sp.order = serializeSubpageGrid(sp);
                if (!runtime.nativeLayoutActive && JSON.stringify(sp.order) !== previousSubpageOrder) {
                    saveSubpage(homeSlot);
                }
            }
        }
    }
    // ── Button type plugin registry ──────────────────────────────────────
    function subpageStateDisplayMode(this: any, b?: any) {
        if (!b || !b.sensor)
            return "off";
        if (b.sensor === "indicator")
            return "icon";
        const precision = subpageKind(b) === "sensor"
            ? subpageSensorPrecision(b.sensor, b.precision)
            : b.precision;
        return precision === "text" ? "text" : "numeric";
    }
    var WEBSERVER_MOCK_NOW_ISO: any = "2026-01-01T09:00:00Z";
    var webserverUseMockNowForTest: any = false;
    function webserverMockNow(this: any) {
        return new Date(WEBSERVER_MOCK_NOW_ISO);
    }
    function webserverNow(this: any) {
        return webserverUseMockNowForTest ? webserverMockNow() : new Date();
    }
    function withWebserverMockNow(this: any, callback?: any) {
        var previous: any = webserverUseMockNowForTest;
        webserverUseMockNowForTest = true;
        try {
            return callback();
        }
        finally {
            webserverUseMockNowForTest = previous;
        }
    }
    return {
        isPortraitRotation,
        activeLayout,
        layoutSection,
        scaledCqw,
        scaledCqwText,
        syncPreviewGridTop,
        clockBarVisibleInPreview,
        syncPreviewStyleVars,
        normalizeGridSpansForLayout,
        syncPreviewOrientation,
        subpageStateDisplayMode,
        get mockNowIso() { return WEBSERVER_MOCK_NOW_ISO; },
        set mockNowIso(value: any) { WEBSERVER_MOCK_NOW_ISO = value; },
        get useMockNowForTest() { return webserverUseMockNowForTest; },
        set useMockNowForTest(value: any) { webserverUseMockNowForTest = value; },
        mockNow: webserverMockNow,
        now: webserverNow,
        withMockNow: withWebserverMockNow,
    };
}
