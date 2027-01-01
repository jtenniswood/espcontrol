import { clockDateValues } from "../model/date_locale";
import { editorPageOwner } from "../features/page_editor";
import { CLOCK_BAR_CATALOG, DEFAULT_CLOCK_BAR_DATE_PARTS, isClockBarSensor, type ClockBarDatePart } from "../model/clock_bar";
import { clockBarPreviewReading, parseClockBarPreview, placeClockBarItems, type ClockBarPreview } from "../model/clock_bar_layout";
import { mdiIcon } from "./ui_primitives";
import { state } from "../state/app_instance";
import { normalizeBrightnessMode } from "../model/settings";
import type { UiRuntimeState } from "./state";
import type { CoreFeature } from "./core";
import type { ApplicationLayoutState } from "./application_context";
import type { EnvironmentStateFeature } from "./environment_state";
import type { ClockBarFeature } from "./clock_bar_state";

export interface AppStatusPreviewFeature {
    getTzId(timezone?: any): any;
    formatGmtOffset(minutes?: any): any;
    timezoneOffsetMinutes(timezoneId?: any, date?: any): any;
    formatTimezoneOption(option?: any): any;
    appendTimezoneOption(select?: any, option?: any): void;
    updateClockText(): void;
    updateClock(): void;
    clockBarTemperatureActive(): any;
    clockBarTemperatureItemId(index?: any): any;
    clockBarTemperatureItemIndex(item?: any): any;
    isClockBarTemperatureItem(item?: any): any;
    clockBarTemperatureItemIds(): any;
    clockBarItems(): any;
    clockBarDefaultSection(item?: any): any;
    clockBarItemActive(item?: any): any;
    clockBarItemElement(item?: any): any;
    clockBarItemLabel(item?: any): any;
    createClockBarItemElement(item?: any, section?: any): any;
    renderClockBarLayout(): void;
    syncClockBarItemElement(item?: any): void;
    updateClockBarItemUi(): void;
    syncInput(element?: any, value?: any): void;
    updateSunInfo(): void;
    updateTempPreview(): void;
    normalizeNetworkTransport(value?: any): any;
    normalizeWifiStrengthPercent(value?: any): any;
    networkPreviewIconSlug(transport?: any, strengthPercent?: any): any;
    updateNetworkPreview(): void;
    updateVoicePreview(): void;
}

export function createAppStatusPreviewFeature(runtime: UiRuntimeState, core: CoreFeature, layout: ApplicationLayoutState, environment: EnvironmentStateFeature, clockBar: ClockBarFeature): AppStatusPreviewFeature {
    const { now: webserverNow } = core;
    const { isHomeAssistantAutoTimezone, effectiveTimezoneOptionForWeb, voiceServicesUiState } = environment;
    const els = runtime.els;
    const {
        clockBarTemperatureUnitSymbol,
        temperatureVisible: clockBarTemperatureVisible,
        visibleInPreview: clockBarVisibleInPreview,
    } = clockBar;
    // ── Clock (minute-aligned) ─────────────────────────────────────────────
    function getTzId(this: any, tz?: any) {
        if (isHomeAssistantAutoTimezone(tz))
            return "UTC";
        var idx: any = tz.indexOf(" (");
        return idx > 0 ? tz.substring(0, idx) : tz;
    }
    function formatGmtOffset(this: any, minutes?: any) {
        var sign: any = minutes >= 0 ? "+" : "-";
        var abs: any = Math.abs(minutes);
        var h: any = Math.floor(abs / 60);
        var m: any = abs % 60;
        return "GMT" + sign + h + (m ? ":" + String(m).padStart(2, "0") : "");
    }
    function timezoneOffsetMinutes(this: any, tzId?: any, date?: any) {
        try {
            var parts: any = new Intl.DateTimeFormat("en-US", {
                timeZone: tzId,
                hourCycle: "h23",
                year: "numeric",
                month: "2-digit",
                day: "2-digit",
                hour: "2-digit",
                minute: "2-digit",
                second: "2-digit"
            }).formatToParts(date);
            var values: any = {};
            for (var i: any = 0; i < parts.length; i++) {
                if (parts[i].type !== "literal")
                    values[parts[i].type] = parts[i].value;
            }
            var localAsUtc: any = Date.UTC(Number(values.year), Number(values.month) - 1, Number(values.day), Number(values.hour), Number(values.minute), Number(values.second));
            return Math.round((localAsUtc - date.getTime()) / 60000);
        }
        catch (_) {
            return null;
        }
    }
    function formatTimezoneOption(this: any, opt?: any) {
        if (isHomeAssistantAutoTimezone(opt))
            return opt;
        var tzId: any = getTzId(opt);
        var offset: any = timezoneOffsetMinutes(tzId, webserverNow());
        if (offset == null || !isFinite(offset))
            return opt;
        return tzId + " (" + formatGmtOffset(offset) + ")";
    }
    function appendTimezoneOption(this: any, select?: any, opt?: any) {
        var o: any = document.createElement("option");
        o.value = opt;
        o.textContent = formatTimezoneOption(opt);
        select.appendChild(o);
    }
    let previewClockText = "--:--";
    let previewDateParts: Intl.DateTimeFormatPart[] = [];
    let hasDateElement = false;
    function updateClockText(this: any) {
        if (!els.clock && !hasDateElement) return;
        const now = webserverNow();
        const tzId = getTzId(effectiveTimezoneOptionForWeb(state.timezone));
        if (hasDateElement) {
            const dateParts = (timeZone: string) => new Intl.DateTimeFormat("en-US", {
                timeZone, day: "numeric", month: "numeric", year: "numeric",
            }).formatToParts(now);
            try {
                previewDateParts = dateParts(tzId);
            } catch {
                previewDateParts = dateParts("UTC");
            }
        }
        if (els.clock) updateTimeText(now, tzId);
        refitClockBar?.();
    }
    function previewDateText(parts: readonly ClockBarDatePart[] = DEFAULT_CLOCK_BAR_DATE_PARTS) {
        const date = clockDateValues(previewDateParts, state.language);
        const values = parts.map(type => date?.[type]);
        return values.every(Boolean) ? values.join(" ") : "--";
    }
    function updateTimeText(now: Date, tzId: string) {
        try {
            var parts: any = new Intl.DateTimeFormat("en-US", {
                timeZone: tzId, hour: "numeric", minute: "2-digit",
                hour12: state.clockFormat === "12h"
            }).formatToParts(now);
            var h: any = "", m: any = "";
            for (var i: any = 0; i < parts.length; i++) {
                if (parts[i].type === "hour")
                    h = parts[i].value;
                else if (parts[i].type === "minute")
                    m = parts[i].value;
            }
            els.clock.textContent = (state.clockFormat === "24h"
                ? h.padStart(2, "0") : h) + ":" + m;
        }
        catch (_) {
            var hr: any = now.getUTCHours();
            var mn: any = String(now.getUTCMinutes()).padStart(2, "0");
            els.clock.textContent = String(hr).padStart(2, "0") + ":" + mn;
        }
        previewClockText = els.clock.textContent;
    }
    let clockTimer: ReturnType<typeof setTimeout> | undefined;
    function updateClock(this: any) {
        clearTimeout(clockTimer);
        updateClockText();
        var now: any = webserverNow();
        var msToNext: any = (60 - now.getSeconds()) * 1000 - now.getMilliseconds();
        clockTimer = setTimeout(updateClock, msToNext + 50);
    }
    function clockBarTemperatureActive(this: any) {
        return clockBarTemperatureVisible();
    }
    function clockBarTemperatureItemId(this: any, index?: any) {
        return index === 0 ? "temperature" : "temperature_" + (index + 1);
    }
    function clockBarTemperatureItemIndex(this: any, item?: any) {
        if (item === "temperature")
            return 0;
        return -1;
    }
    function isClockBarTemperatureItem(this: any, item?: any) {
        return clockBarTemperatureItemIndex(item) >= 0;
    }
    function clockBarTemperatureItemIds(this: any) {
        return ["temperature"];
    }
    function clockBarItems(this: any) {
        if (state.clockBarLayoutSupported) return clockBar.layout().items.map(item => item.id);
        var items: any = ["temperature", "time"];
        if (voiceServicesUiState().clockBarItemVisible)
            items.push("voice");
        items.push("network");
        return items;
    }
    function clockBarDefaultSection(this: any, item?: any) {
        if (isClockBarTemperatureItem(item))
            return "left";
        if (item === "time")
            return "middle";
        if (item === "voice")
            return "right";
        if (item === "network")
            return "right";
        return "left";
    }
    function clockBarItemActive(this: any, item?: any) {
        if (state.clockBarLayoutSupported) return clockBar.layout().items.some(entry => entry.id === item);
        var tempIndex: any = clockBarTemperatureItemIndex(item);
        if (tempIndex >= 0)
            return clockBarTemperatureVisible();
        if (item === "time")
            return !!state.clockBarTimeOn;
        if (item === "voice")
            return voiceServicesUiState().iconVisible;
        if (item === "network")
            return !!state.networkStatusOn;
        return false;
    }
    function clockBarItemElement(this: any, item?: any) {
        return els.clockBarItems && els.clockBarItems[item] || null;
    }
    function clockBarItemLabel(this: any, item?: any) {
        const custom = state.clockBarLayoutSupported && clockBar.layout().items.find(entry => entry.id === item);
        if (custom) return custom.label || CLOCK_BAR_CATALOG[custom.type].label;
        if (isClockBarTemperatureItem(item))
            return "Temperature";
        if (item === "time")
            return "Clock";
        if (item === "voice")
            return "Voice Services";
        if (item === "network")
            return "Connectivity";
        return "Clock Bar";
    }
    function createClockBarItemElement(this: any, item?: any, section?: any) {
        var button: any = document.createElement("div");
        button.className = "sp-clockbar-item sp-clockbar-" + (isClockBarTemperatureItem(item) ? "temperature" : item);
        button.setAttribute("data-clockbar-item", item);
        button.setAttribute("data-clockbar-section", section);
        button.setAttribute("aria-label", clockBarItemLabel(item));
        button.setAttribute("role", "button");
        button.setAttribute("tabindex", "0");
        if (isClockBarTemperatureItem(item)) {
            var temp: any = document.createElement("span");
            temp.className = "sp-temp";
            temp.textContent = "--";
            button.appendChild(temp);
            if (!els.temps)
                els.temps = {};
            els.temps[item] = temp;
        }
        else if (item === "time") {
            var clock: any = document.createElement("span");
            clock.className = "sp-clock";
            clock.textContent = "--:--";
            button.appendChild(clock);
            els.clock = clock;
        }
        else if (item === "network") {
            var network: any = document.createElement("span");
            network.className = "sp-network-preview mdi mdi-wifi-strength-4";
            button.appendChild(network);
            els.networkPreview = network;
        }
        else if (item === "voice") {
            var voice: any = document.createElement("span");
            voice.className = "sp-voice-preview mdi mdi-microphone";
            button.appendChild(voice);
            els.voicePreview = voice;
        }
        return button;
    }
    let resizeObserver: ResizeObserver | null = null;
    let refitClockBar: (() => void) | null = null;
    let liveFrame: ClockBarPreview | null = null;
    let liveFrameKey = "";
    let previewTimer: number | undefined;
    let previewLoading = false;
    let previewUnsupported = false;
    async function refreshLivePreview() {
        if (previewTimer !== undefined || previewLoading || previewUnsupported || !state.clockBarLayout) return;
        previewLoading = true;
        try {
            if (!document.hidden && state.activeTab === "screen") {
                const response = await clockBar.readPreview();
                previewUnsupported = response === undefined;
                const frame = parseClockBarPreview(response);
                if (frame) {
                    const key = JSON.stringify(frame);
                    if (key !== liveFrameKey) {
                        liveFrame = frame;
                        liveFrameKey = key;
                        refitClockBar?.();
                    }
                }
            }
        } catch {
            // Keep the last readings during a temporary connection loss.
        } finally {
            previewLoading = false;
            if (!previewUnsupported) previewTimer = window.setTimeout(() => {
                previewTimer = undefined;
                void refreshLivePreview();
            }, 5000);
        }
    }
    function renderEditableClockBar() {
        if (!els.topbar || !els.clockBarSections) return;
        els.topbar.classList.add("sp-clockbar-editable");
        els.topbar.tabIndex = 0;
        els.topbar.setAttribute("role", "group");
        els.topbar.setAttribute("aria-label", "Clock bar");
        refitClockBar = null;
        const elements: Record<string, HTMLDivElement> = Object.create(null);
        els.clockBarItems = elements;
        els.temps = {};
        els.clock = null;
        els.networkPreview = null;
        els.voicePreview = null;
        for (const group of ["left", "middle", "right"] as const) els.clockBarSections[group].innerHTML = "";
        const items = clockBar.layout().items;
        hasDateElement = items.some(item => item.type === "date");
        const placeholders = new Map<string, { element: HTMLSpanElement; text: string; className: string }>();
        let title: HTMLElement | null = null;
        if (state.editingSubpage != null) {
            title = document.createElement("span");
            title.className = "sp-clockbar-subpage-title";
            const owner = editorPageOwner(state.editingSubpage, state.buttons, state.subpages);
            title.textContent = String(owner?.label || "").trim() || "Subpage";
            els.clockBarSections.left.appendChild(title);
        }
        for (const item of items) {
            const element = document.createElement("div");
            element.className = "sp-clockbar-item sp-clockbar-custom";
            if (item.prominence === "subtle") element.classList.add("sp-clockbar-subtle");
            element.dataset.clockbarItem = item.id;
            element.dataset.clockbarSection = item.group;
            element.setAttribute("role", "button");
            element.tabIndex = 0;
            element.draggable = !state.configLocked && !state.clockBarLayoutSaving;
            element.setAttribute("aria-label", clockBarItemLabel(item.id));
            const content = document.createElement("span");
            if (item.type === "battery" || item.type === "device_battery") {
                content.className = "mdi mdi-battery-unknown";
                element.classList.add("sp-clockbar-battery");
                content.setAttribute("aria-hidden", "true");
            } else if (isClockBarSensor(item.type)) {
                if (item.icon) element.appendChild(mdiIcon(item.icon, "sp-clockbar-sensor-icon mdi"));
                content.textContent = (item.label ? item.label + " " : "") + "--" + item.unit;
                content.className = "sp-clockbar-value";
                element.classList.add("sp-clockbar-reading");
            } else if (item.type === "time") {
                content.textContent = "--:--";
                content.className = "sp-clockbar-clock";
                if (!els.clock) els.clock = content;
            } else if (item.type === "date") {
                content.className = "sp-clockbar-value";
            } else {
                const icon = item.type === "network" ? networkPreviewIconSlug(state.networkTransport, state.wifiStrengthPercent) :
                    item.type === "weather" ? "weather-sunny-off" : "weather-night";
                content.className = "mdi mdi-" + icon;
                if (item.type === "network") content.setAttribute("data-clockbar-network", "");
            }
            placeholders.set(item.id, { element: content, text: content.textContent || "", className: content.className });
            element.appendChild(content);
            els.clockBarSections[item.group].appendChild(element);
            elements[item.id] = element;
        }
        updateClockText();
        const fit = () => {
            if (els.clockBarItems !== elements) return;
            const barWidth = els.topbar.clientWidth;
            if (!barWidth) return;
            const frame = state.clockBarLayout ? liveFrame : null;
            const readings = frame ? items.map(item => clockBarPreviewReading(frame, item)) : [];
            const scale = frame ? barWidth / frame.screenWidth : 1;
            const margin = 6 * scale;
            const width = Math.max(0, (frame?.screenWidth ?? barWidth) - 12);
            const gap = Math.max(4, frame ? Math.floor(width * .006) : width * .006);
            els.topbar.classList.toggle("sp-clockbar-live", !!frame);
            if (frame) {
                els.topbar.style.setProperty("--clockbar-live-inset", margin + "px");
                els.topbar.style.setProperty("--clockbar-live-icon-gap", 4 * scale + "px");
            }
            for (const [index, item] of items.entries()) {
                const placeholder = placeholders.get(item.id)!;
                const reading = readings[index];
                const icon = item.type === "battery" || !isClockBarSensor(item.type) && item.type !== "time" && item.type !== "date";
                const className = icon && reading ? "mdi" : item.type === "network"
                    ? "mdi mdi-" + networkPreviewIconSlug(state.networkTransport, state.wifiStrengthPercent)
                    : placeholder.className;
                const fallbackText = item.type === "time" ? previewClockText
                    : item.type === "date" ? previewDateText(item.dateParts) : placeholder.text;
                const text = reading?.text ?? fallbackText;
                if (placeholder.element.className !== className) placeholder.element.className = className;
                if (placeholder.element.textContent !== text) placeholder.element.textContent = text;
            }
            for (const element of Object.values(elements)) {
                element.style.display = "";
                element.style.width = "max-content";
            }
            if (title) { title.style.width = ""; title.style.display = ""; }
            const measured = items.map(({ id, group }, index) => {
                const deviceWidth = readings[index]?.width;
                // The browser font can be wider than the panel's LVGL font.
                // Reserve enough room for the browser text before placing items.
                const browserWidth = Math.ceil(elements[id]!.getBoundingClientRect().width / scale);
                return { id, group, width: deviceWidth === 0 ? 0 : Math.max(deviceWidth ?? 0, browserWidth) };
            }).filter(item => item.width > 0 && item.width <= width);
            let titleWidth = 0;
            if (title) {
                const range = document.createRange();
                range.selectNodeContents(title);
                const measuredTitleWidth = range.getBoundingClientRect().width / scale;
                titleWidth = Math.min(width, Math.ceil(measuredTitleWidth) + (frame ? 0 : 2));
            }
            const result = placeClockBarItems(measured, width, gap, titleWidth);
            const groups = new Map(items.map(item => [item.id, item.group]));
            let leftEnd = result.titleWidth ? result.titleWidth * scale + margin : 0;
            let rightStart = barWidth;
            let middleStart = Infinity;
            let middleEnd = 0;
            for (const item of result.items) {
                const start = item.x * scale + margin;
                const end = start + item.width * scale;
                switch (groups.get(item.id)) {
                    case "left": leftEnd = Math.max(leftEnd, end); break;
                    case "right": rightStart = Math.min(rightStart, start); break;
                    case "middle":
                        middleStart = Math.min(middleStart, start);
                        middleEnd = Math.max(middleEnd, end);
                }
            }
            if (middleStart === Infinity) {
                middleStart = middleEnd = Math.max(leftEnd, Math.min(barWidth / 2, rightStart));
            }
            // Keep the hit areas outside adjacent content and leave space for
            // the add shortcut next to each outer group when possible.
            const boundary = (preferred: number, start: number, end: number) => {
                const reserve = Math.min(36, (end - start) / 2);
                return Math.max(start + reserve, Math.min(preferred, end - reserve));
            };
            const leftBoundary = boundary(barWidth / 3, leftEnd, middleStart);
            const rightBoundary = boundary(barWidth * 2 / 3, middleEnd, rightStart);
            els.topbar.style.gridTemplateColumns = `${leftBoundary}px ${rightBoundary - leftBoundary}px ${barWidth - rightBoundary}px`;
            const visible = new Set(result.items.map(item => item.id));
            for (const item of items) {
                const el = els.clockBarItems[item.id];
                el.style.display = visible.has(item.id) ? "" : "none";
                el.dataset.overflow = visible.has(item.id) ? "false" : "true";
            }
            for (const item of result.items) {
                const el = els.clockBarItems[item.id];
                el.style.left = (item.x * scale + margin) + "px";
                el.style.width = item.width * scale + "px";
            }
            if (title) { title.style.width = result.titleWidth * scale + "px"; title.style.left = margin + "px"; }
        };
        refitClockBar = fit;
        fit();
        resizeObserver?.disconnect();
        resizeObserver = typeof ResizeObserver === "function" ? new ResizeObserver(fit) : null;
        resizeObserver?.observe(els.topbar);
        void document.fonts?.ready.then(fit);
        void refreshLivePreview();
    }
    function renderClockBarLayout(this: any) {
        if (state.clockBarLayoutSupported) { renderEditableClockBar(); return; }
        hasDateElement = false;
        refitClockBar = null;
        els.topbar?.classList.remove("sp-clockbar-editable");
        els.topbar?.style.removeProperty("grid-template-columns");
        for (const attribute of ["tabindex", "role", "aria-label"]) els.topbar?.removeAttribute(attribute);
        if (!els.clockBarSections)
            return;
        var layout: any = {
            left: ["temperature"],
            middle: ["time"],
            right: voiceServicesUiState().clockBarItemVisible ? ["voice", "network"] : ["network"],
        };
        els.clockBarItems = {};
        els.temps = {};
        els.clock = null;
        els.networkPreview = null;
        els.voicePreview = null;
        ["left", "middle", "right"].forEach(function (this: any, section?: any) {
            var container: any = els.clockBarSections[section];
            if (!container)
                return;
            container.innerHTML = "";
            if (section === "left" && state.editingSubpage != null) {
                const parent = editorPageOwner(state.editingSubpage, state.buttons, state.subpages);
                const title = document.createElement("span");
                title.className = "sp-clockbar-subpage-title";
                title.textContent = String(parent?.label || "").trim() || "Subpage";
                title.title = title.textContent;
                container.className = "sp-clockbar-section sp-clockbar-left";
                container.appendChild(title);
                return;
            }
            var rendered: any = 0;
            layout[section].forEach(function (this: any, item?: any) {
                var itemEl: any = createClockBarItemElement(item, section);
                container.appendChild(itemEl);
                els.clockBarItems[item] = itemEl;
                rendered++;
            });
            container.className = "sp-clockbar-section sp-clockbar-" + section + (rendered ? "" : " sp-clockbar-section-empty");
        });
        updateTempPreview();
        updateClockText();
        updateNetworkPreview();
        updateVoicePreview();
    }
    function syncClockBarItemElement(this: any, item?: any) {
        var el: any = clockBarItemElement(item);
        if (!el)
            return;
        var active: any = clockBarItemActive(item);
        el.className = el.className
            .replace(/\s?sp-clockbar-hidden/g, "")
            .replace(/\s?sp-selected/g, "");
        if (!active)
            el.className += " sp-clockbar-hidden";
        if (state.clockBarSelectedItems.includes(item))
            el.className += " sp-selected";
        el.setAttribute("title", clockBarItemLabel(item));
        el.setAttribute("aria-pressed", state.clockBarSelectedItems.includes(item) ? "true" : "false");
    }
    function updateClockBarItemUi(this: any) {
        renderClockBarLayout();
        clockBarItems().forEach(syncClockBarItemElement);
    }
    function syncInput(this: any, el?: any, val?: any) {
        if (el && document.activeElement !== el)
            el.value = val;
    }
    function updateSunInfo(this: any) {
        var el: any = els.sunInfo;
        if (!el)
            return;
        if (normalizeBrightnessMode(state.brightnessMode) !== "sunrise_sunset" ||
            (!state.sunrise && !state.sunset)) {
            el.classList.remove("sp-visible");
            return;
        }
        el.classList.add("sp-visible");
        var parts: any = [];
        if (state.sunrise)
            parts.push("Sunrise: " + state.sunrise);
        if (state.sunset)
            parts.push("Sunset: " + state.sunset);
        el.textContent = parts.join(" \u00a0/\u00a0 ");
    }
    function updateTempPreview(this: any) {
        if (!els.temps)
            return;
        var show: any = clockBarVisibleInPreview();
        var unit: any = clockBarTemperatureUnitSymbol();
        clockBarTemperatureItemIds().forEach(function (this: any, item?: any, index?: any) {
            var el: any = els.temps[item];
            if (!el)
                return;
            const value = index === 0 ? state._outdoorVal : null;
            el.className = "sp-temp" + (show ? " sp-visible" : "");
            el.textContent = (value != null && Number.isFinite(value)
                ? value.toFixed(state.clockBarTemperaturePrecision)
                : "--") + unit;
        });
    }
    function normalizeNetworkTransport(this: any, value?: any) {
        value = String(value == null ? "" : value).trim().toLowerCase();
        return value === "ethernet" ? "ethernet" : "wifi";
    }
    function normalizeWifiStrengthPercent(this: any, value?: any) {
        var n: any = parseFloat(value);
        if (!isFinite(n))
            return 100;
        if (n < 0)
            return 0;
        if (n > 100)
            return 100;
        return n;
    }
    function networkPreviewIconSlug(this: any, transport?: any, strengthPercent?: any) {
        if (normalizeNetworkTransport(transport) === "ethernet")
            return "ethernet";
        var strength: any = normalizeWifiStrengthPercent(strengthPercent);
        if (strength < 25)
            return "wifi-strength-1";
        if (strength < 50)
            return "wifi-strength-2";
        if (strength < 75)
            return "wifi-strength-3";
        return "wifi-strength-4";
    }
    function updateNetworkPreview(this: any) {
        const customIcons = els.topbar?.querySelectorAll("[data-clockbar-network]") as NodeListOf<HTMLElement> | undefined;
        const networkClass = "mdi mdi-" + networkPreviewIconSlug(state.networkTransport, state.wifiStrengthPercent);
        let changed = false;
        customIcons?.forEach((icon: HTMLElement) => {
            if (icon.className === networkClass) return;
            icon.className = networkClass;
            changed = true;
        });
        if (changed) refitClockBar?.();
        if (!els.networkPreview)
            return;
        var show: any = clockBarVisibleInPreview();
        els.networkPreview.className = "sp-network-preview mdi mdi-" +
            networkPreviewIconSlug(state.networkTransport, state.wifiStrengthPercent) +
            (show ? " sp-visible" : "");
    }
    function updateVoicePreview(this: any) {
        if (!els.voicePreview)
            return;
        var show: any = clockBarVisibleInPreview();
        els.voicePreview.className = "sp-voice-preview mdi mdi-microphone" +
            (show && voiceServicesUiState().iconVisible ? " sp-visible" : "");
    }
    return {
        getTzId,
        formatGmtOffset,
        timezoneOffsetMinutes,
        formatTimezoneOption,
        appendTimezoneOption,
        updateClockText,
        updateClock,
        clockBarTemperatureActive,
        clockBarTemperatureItemId,
        clockBarTemperatureItemIndex,
        isClockBarTemperatureItem,
        clockBarTemperatureItemIds,
        clockBarItems,
        clockBarDefaultSection,
        clockBarItemActive,
        clockBarItemElement,
        clockBarItemLabel,
        createClockBarItemElement,
        renderClockBarLayout,
        syncClockBarItemElement,
        updateClockBarItemUi,
        syncInput,
        updateSunInfo,
        updateTempPreview,
        normalizeNetworkTransport,
        normalizeWifiStrengthPercent,
        networkPreviewIconSlug,
        updateNetworkPreview,
        updateVoicePreview,
    };
}
