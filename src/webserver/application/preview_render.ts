import { additionalSupportingMode, additionalSupportingSample } from "./card_supporting_information";
import { state } from "../state/app_instance";
import { actionCardSupportsConditionalColours } from "./config_action_contract";
import { cardContractCard } from "../generated/card_contract";
import { WEB_UI_COLORS } from "../state/ui_tokens";
import { PREVIEW_THEME_COLORS, defaultCardBackgroundColor, previewEffectiveTheme } from "../state/preview_theme";
import { configOptionValue, cardActiveColor } from "../model/config_primitives";
import { sensorColorFallback } from "../model/sensor_threshold_colors";
import { LOCAL_SENSOR_SOURCE } from "../features/sensor_card_mode_controller";
import { PANEL_CONFIG_MAX_SLOT_COUNT } from "../model/panel_config";
import { escHtml } from "./ui_primitives";
import { createWeatherDailyPreviewLayout } from "./weather_daily_preview";
import {
    buttonConfigDisabledForDevice as isButtonConfigDisabledForDevice,
    cardPreviewTextColor,
    cardProgressColor,
    cardSliderFillColor,
    applySliderPreviewTextContrast,
    cardPatternHighlightColor,
    cardTypePickerDetails,
    cardTypePickerOptions,
    defaultCardTypeForPicker,
    infoOnlyCardVisible,
    previewValue,
    registryValue,
} from "../features/preview";
import type { ApplicationLayoutState } from "./application_context";
import type { CardRegistry } from "./card_registry";
import type { ConfigConfirmationOptionsFeature } from "./config_confirmation_options";
import type { ConfigCodecFeature } from "./config_codec";
import type { UiRuntimeState } from "./state";
import type { ScreenRotationFeature } from "./screen_rotation_state";
import type { ControlsShellFeature } from "./controls_shell";
import type { GridFeature } from "./grid";
import type { ButtonSettingsSelectionFeature } from "./button_settings_selection";

export interface PreviewRenderDependencies {
    readonly updateClockBarItemUi: () => void;
    readonly document: Document;
    readonly layout: ApplicationLayoutState;
    readonly cards: CardRegistry;
    readonly confirmationOptions: ConfigConfirmationOptionsFeature;
    readonly codec: ConfigCodecFeature;
    readonly runtime: UiRuntimeState;
    readonly screenRotation: ScreenRotationFeature;
    readonly shell: Pick<ControlsShellFeature, "isConfigLocked">;
    readonly grid: Pick<GridFeature, "ctx" | "resolveIcon" | "sizeClass">;
    readonly selection: Pick<ButtonSettingsSelectionFeature, "renderSelectionBar" | "updatePreviewHint">;
}
export interface PreviewRenderFeature {
    render(): void;
    renderDraft(): void;
    registryValue(typeDefinition?: any, key?: any, fallback?: any): any;
    configDisabled(button?: any): boolean;
    defaultTypeForPicker(key?: any): any;
    pickerOptions(isSubpage?: any, selectedTypeKey?: any): any[];
    pickerKeys(isSubpage?: any, selectedTypeKey?: any): any[];
    typeVisibleInPicker(key?: any, isSubpage?: any): boolean;
}

export function createPreviewRenderFeature(dependencies: PreviewRenderDependencies): PreviewRenderFeature {
    const document = dependencies.document;
    const els = dependencies.runtime.els;
    const { cardOnPattern } = dependencies.confirmationOptions;
    const { getSubpage } = dependencies.codec;
    const { gridPreviewBlocked: gridPreviewBlockedByRotationStartup } = dependencies.screenRotation;
    const { isConfigLocked } = dependencies.shell;
    const { ctx, resolveIcon, sizeClass } = dependencies.grid;
    const { renderSelectionBar, updatePreviewHint } = dependencies.selection;
    const weatherLayout = createWeatherDailyPreviewLayout(document, dependencies.layout.config,
        () => state.screenRotation === "90" || state.screenRotation === "270");
    const { displayWidth = 0, displayHeight = 0 } = dependencies.layout.config;
    const allowTwoCalendarLines = Math.max(displayWidth, displayHeight) > 720;
    function sizeCalendarPreview(card: HTMLElement) {
        const view = document.defaultView;
        if (!view) return;
        const icon = card.querySelector<HTMLElement>(".sp-btn-icon");
        const style = view.getComputedStyle(card);
        const height = card.clientHeight - parseFloat(style.paddingTop) - parseFloat(style.paddingBottom);
        const iconHeight = icon?.getBoundingClientRect().height ?? 0;
        const agenda = card.querySelector<HTMLElement>(".sp-agenda-events");
        if (agenda) {
            const listStyle = view.getComputedStyle(agenda);
            const line = parseFloat(listStyle.lineHeight);
            const gap = parseFloat(listStyle.rowGap);
            const iconGap = icon ? parseFloat(view.getComputedStyle(icon).marginBottom) : 0;
            const [today = [], tomorrow = []] = Array.from(agenda.querySelectorAll(".sp-agenda-day"),
                group => Array.from(group.querySelectorAll<HTMLElement>(".sp-agenda-row")));
            const horizontal = agenda.classList.contains("sp-agenda-horizontal");
            const lines = Math.floor((height - iconHeight - iconGap + gap + .5) / (line + gap));
            const available = Math.max(0, lines - (horizontal ? 1 : 2));
            const todayShare = Math.min(today.length, Math.ceil(available / 2));
            const tomorrowShare = Math.min(tomorrow.length, available - todayShare);
            for (const [rows, limit] of [
                [today, horizontal ? available : available - tomorrowShare],
                [tomorrow, horizontal ? available : tomorrowShare],
            ] as const) {
                rows.forEach((row, index) => { row.hidden = index >= limit; });
            }
            return;
        }
        const title = card.querySelector<HTMLElement>(".sp-btn-label");
        if (!title) return;
        const line = parseFloat(view.getComputedStyle(title).lineHeight);
        const detail = card.querySelector<HTMLElement>(".sp-card-sublabel");
        const available = height - iconHeight - (detail?.getBoundingClientRect().height ?? 0) - line / 3;
        card.classList.toggle("sp-calendar-two-line", available >= 2 * line);
    }
    const ResizeObserver = document.defaultView?.ResizeObserver;
    const calendarLayout = ResizeObserver ? new ResizeObserver(entries => {
        for (const { target } of entries) sizeCalendarPreview(target as HTMLElement);
    }) : null;
    // ── Preview rendering (unified) ────────────────────────────────────────
    function previewHtmlValue(this: any, typePreview?: any, key?: any, fallback?: any) {
        return previewValue(typePreview, key, fallback);
    }
    function buttonTypeRegistryValue(this: any, typeDef?: any, key?: any, fallback?: any) {
        return registryValue(typeDef, key, fallback);
    }
    function buttonTypeDisabledForDevice(this: any, key?: any) {
        var disabled: any = dependencies.layout.config.disabledCardTypes || [];
        return disabled.indexOf(key || "") !== -1;
    }
    function buttonConfigDisabledForDevice(this: any, button?: any) {
        return isButtonConfigDisabledForDevice(
            dependencies.cards.definitions,
            dependencies.layout.config.disabledCardTypes || [],
            button,
        );
    }
    function buttonTypeInfoOnlyVisible(this: any, key?: any) {
        return infoOnlyCardVisible(key || "", !!dependencies.layout.config.infoOnly);
    }
    function defaultButtonTypeForPicker(this: any, key?: any) {
        return defaultCardTypeForPicker(key);
    }
    function buttonTypePickerDetails(this: any, key?: any, label?: any) {
        return cardTypePickerDetails(key || "", label || "");
    }
    function buttonTypePickerOptionList(this: any, isSub?: any, selectedTypeKey?: any) {
        return cardTypePickerOptions(dependencies.cards.definitions, dependencies.layout.config.disabledCardTypes || [], !!dependencies.layout.config.infoOnly, !!isSub, selectedTypeKey);
    }
    function buttonTypePickerKeys(this: any, isSub?: any, selectedTypeKey?: any) {
        return buttonTypePickerOptionList(!!isSub, selectedTypeKey).map(function (this: any, opt?: any) {
            return opt.key;
        });
    }
    function buttonTypeVisibleInPicker(this: any, key?: any, isSub?: any) {
        return buttonTypePickerKeys(!!isSub, null).indexOf(key) >= 0;
    }
    function appendResizeHandle(card: HTMLElement) {
        if (isConfigLocked()) return;
        const handle = document.createElement("button");
        handle.type = "button";
        handle.className = "sp-resize-handle";
        handle.setAttribute("aria-label", "Resize card");
        handle.title = "Drag to resize";
        handle.innerHTML = '<svg viewBox="0 0 32 32" aria-hidden="true"><path d="M 27 8 Q 24 24 8 27"/></svg>';
        card.appendChild(handle);
    }
    function makeTitleEditable(card: HTMLElement, image = false) {
        if (isConfigLocked()) return;
        const title = card.querySelector<HTMLElement>(image ? ".sp-image-label-stack" : ".sp-btn-label:not(.sp-media-now-artist)");
        if (!title) return;
        title.classList.add("sp-editable-title");
        title.tabIndex = 0;
        title.setAttribute("role", "button");
        title.setAttribute("aria-label", "Rename card");
        title.title = "Click to rename; Enter to save";
    }
    // Screen and System still receive state changes. switchTab refreshes Layout on return.
    function renderPreview(this: any) {
        if (state.activeTab !== "screen") return;
        const previewColors = PREVIEW_THEME_COLORS[previewEffectiveTheme(state)];
        dependencies.updateClockBarItemUi();
        var main: any = els.previewMain;
        weatherLayout.disconnect();
        calendarLayout?.disconnect();
        // Keep title focus and the active editor selection through device state refreshes.
        const editor = main.querySelector(".sp-card-name-input") as HTMLInputElement | null;
        const focused = editor && document.activeElement === editor;
        const activeElement = document.activeElement;
        const focusedTitleSlot = activeElement?.matches(".sp-editable-title") && main.contains(activeElement)
            ? activeElement.closest("[data-slot]")?.getAttribute("data-slot")
            : null;
        const selectionStart = editor?.selectionStart ?? null;
        const selectionEnd = editor?.selectionEnd ?? null;
        const editorSlot = editor?.closest("[data-slot]")?.getAttribute("data-slot");
        main.innerHTML = "";
        main.className = "sp-main" + (state.subpageChevronsOn ? "" : " sp-hide-subpage-chevrons");
        if (gridPreviewBlockedByRotationStartup()) {
            main.className += " sp-grid-loading";
            main.setAttribute("aria-busy", "true");
            return;
        }
        main.removeAttribute("aria-busy");
        var c: any = ctx();
        updatePreviewHint(c);
        for (let pos = 0; pos < c.maxSlots; pos++) {
            if (c.grid[pos] !== -1) renderCell(c, pos, previewColors);
        }
        if (focused && editor && editor.dataset.homeSlot === String(state.editingSubpage || "")) {
            const title = (main as HTMLElement).querySelector('[data-slot="' + editorSlot + '"] .sp-editable-title');
            if (title) {
                title.closest<HTMLElement>("[data-slot]")!.draggable = false;
                title.replaceChildren(editor);
                editor.focus();
                editor.setSelectionRange(selectionStart, selectionEnd);
            }
        } else if (focusedTitleSlot) {
            (main as HTMLElement).querySelector<HTMLElement>(
                '[data-slot="' + focusedTitleSlot + '"] .sp-editable-title'
            )?.focus({ preventScroll: true });
        }
        renderSelectionBar(c);
    }
    function renderDraft() {
        const draft = state.settingsDraft;
        if (!draft || state.activeTab !== "screen") return;
        const c = ctx();
        if (draft.isSub !== c.isSub || (c.isSub && draft.homeSlot !== state.editingSubpage)) return;
        const pos = c.grid.indexOf(draft.slot);
        // Unsaved new cards do not occupy the grid until Save.
        if (pos < 0 || pos >= c.maxSlots) return;
        const current = els.previewMain.querySelector(`[data-pos="${pos}"][data-slot="${draft.slot}"]`);
        if (!current) return renderPreview();
        renderCell(c, pos, PREVIEW_THEME_COLORS[previewEffectiveTheme(state)], current);
    }
    function renderCell(c: ReturnType<typeof ctx>, pos: number, previewColors: typeof PREVIEW_THEME_COLORS[keyof typeof PREVIEW_THEME_COLORS], current?: HTMLElement) {
        function mount(cell: HTMLElement) {
            if (current) {
                weatherLayout.unobserve(current);
                calendarLayout?.unobserve(current);
                current.replaceWith(cell);
            } else {
                els.previewMain.appendChild(cell);
            }
        }
        var slot: any = c.grid[pos];
        if (slot === -2) {
            var backBtn: any = document.createElement("div");
            var bkSz: any = c.sizes[-2];
            var subpage = c.isSub ? getSubpage(state.editingSubpage) : null;
            var backLabel = subpage?.backLabel || "Back";
            var backColor = subpage?.backColor || previewColors.surfaceCard;
            backBtn.className = "sp-btn sp-back-btn" + sizeClass(bkSz) +
                (c.selected.indexOf(-2) !== -1 ? " sp-selected" : "");
            backBtn.innerHTML =
                '<span class="sp-btn-icon sp-back-hit mdi mdi-chevron-left"></span>' +
                    '<span class="sp-btn-label">' + escHtml(backLabel) + '</span>';
            backBtn.style.backgroundColor = "#" + backColor;
            backBtn.style.setProperty("--card-text-color", subpage?.backColor
                ? cardPreviewTextColor(backColor) : "#" + previewColors.textPrimary);
            backBtn.style.cursor = "pointer";
            backBtn.setAttribute("data-pos", pos);
            backBtn.draggable = !isConfigLocked();
            backBtn.setAttribute("data-slot", "-2");
            makeTitleEditable(backBtn);
            appendResizeHandle(backBtn);
            mount(backBtn);
        }
        else if (slot > 0) {
            if (slot > PANEL_CONFIG_MAX_SLOT_COUNT || slot > c.buttons.length ||
                (!c.isSub && slot > dependencies.layout.numSlots)) {
                var unavailable: any = document.createElement("div");
                unavailable.className = "sp-empty-cell";
                unavailable.setAttribute("data-pos", pos);
                mount(unavailable);
                return;
            }
            var bIdx: any = slot - 1;
            var b: any = c.buttons[bIdx];
            if (state.settingsDraft &&
                state.settingsDraft.slot === slot &&
                state.settingsDraft.isSub === c.isSub &&
                (!c.isSub || state.settingsDraft.homeSlot === state.editingSubpage)) {
                b = state.settingsDraft.button;
            }
            if (!buttonTypeInfoOnlyVisible(b.type || "")) {
                var hidden: any = document.createElement("div");
                hidden.className = "sp-empty-cell sp-info-only-hidden";
                hidden.setAttribute("data-pos", pos);
                mount(hidden);
                return;
            }
            var iconName: any = resolveIcon(b);
            const label = b.type === "sensor" && b.sensor !== LOCAL_SENSOR_SOURCE
                ? b.label || b.sensor || "Sensor"
                : b.label || b.entity || "Configure";
            var color: any = defaultCardBackgroundColor(b.type || "", state);
            var previewTypeDef: any = dependencies.cards.definitions[b.type || ""] || null;
            if (previewTypeDef && c.isSub && !buttonTypeRegistryValue(previewTypeDef, "allowInSubpage", false)) {
                previewTypeDef = null;
            }
            var slotSz: any = c.sizes[slot];
            var cardOffColor: any = configOptionValue(b.options, "card_off_color").replace(/^#/, "").toUpperCase();
            if (!/^[0-9A-F]{6}$/.test(cardOffColor)) cardOffColor = "";
            if ((b.type === "sensor" && b.sensor !== LOCAL_SENSOR_SOURCE) || actionCardSupportsConditionalColours(b)) {
                const fallback = sensorColorFallback(b.options);
                if (fallback) cardOffColor = fallback === "theme" ? "" : fallback;
            }
            var cardOnColor: any = cardActiveColor(b.options, state.onColor || WEB_UI_COLORS.primary);
            var typePreview: any = previewTypeDef && previewTypeDef.renderPreview
                ? previewTypeDef.renderPreview(b, {
                    escHtml: escHtml, cardSize: slotSz || 1,
                    cardBackgroundColor: cardOffColor,
                    cardProgressColor: cardProgressColor(cardOffColor),
                    cardTextColor: cardOffColor ? cardPreviewTextColor(cardOffColor) : "#" + previewColors.textPrimary,
                })
                : null;
            var btn: any = document.createElement("div");
            const cardSizeClass = sizeClass(slotSz);
            btn.className = "sp-btn" +
                (typePreview && typePreview.buttonClass ? " " + typePreview.buttonClass : "") +
                (cardSizeClass || " sp-btn-compact") +
                (c.selected.indexOf(slot) !== -1 ? " sp-selected" : "");
            btn.style.backgroundColor = "#" + (cardOffColor || color);
            btn.style.setProperty("--card-active-color", "#" + (cardOnColor || state.onColor || WEB_UI_COLORS.primary));
            var activeMode: any = configOptionValue(b.options, "card_active_color");
            var customActive: any = configOptionValue(b.options, "card_on_color").replace(/^#/, "");
            var explicitActive: any = activeMode === "theme" || (activeMode === "custom" && /^[0-9A-F]{6}$/i.test(customActive));
            var sliderFillColor: any = cardSliderFillColor(cardOffColor, explicitActive ? cardOnColor : "") || cardOnColor;
            if (sliderFillColor) btn.style.setProperty("--card-slider-fill-color", "#" + sliderFillColor);
            var contrastBackground: any = cardOffColor || color;
            btn.draggable = !isConfigLocked();
            btn.setAttribute("data-pos", pos);
            btn.setAttribute("data-slot", slot);
            var hasWhenOn: any = !typePreview && (b.sensor || (b.icon_on && b.icon_on !== "Auto"));
            if (!typePreview && hasWhenOn && typeof cardOnPattern === "function" && cardOnPattern(b) === "stripes") {
                var onColor: any = cardOnColor || (state.onColor && state.onColor.length === 6 ? state.onColor : WEB_UI_COLORS.primary);
                contrastBackground = onColor;
                btn.style.backgroundImage =
                    "repeating-linear-gradient(135deg,#" + onColor + " 0,#" + onColor +
                        " 12px,#" + cardPatternHighlightColor(onColor) + " 12px,#" + cardPatternHighlightColor(onColor) + " 20px)";
            }
            if (!btn.classList.contains("sp-image-card")) {
                btn.style.setProperty("--card-text-color", cardOffColor || contrastBackground !== color
                    ? cardPreviewTextColor(contrastBackground) : "#" + previewColors.textPrimary);
            }
            var badgeIcon: any = b.sensor ? "gauge" : "swap-horizontal";
            var sensorBadge: any = hasWhenOn
                ? '<span class="sp-sensor-badge mdi mdi-' + badgeIcon + '"></span>'
                : '';
            var labelHtml: any = previewHtmlValue(typePreview, "labelHtml", '<span class="sp-btn-label">' + escHtml(label) + '</span>');
            var iconHtml: any = previewHtmlValue(typePreview, "iconHtml", '<span class="sp-btn-icon mdi mdi-' + iconName + '"></span>');
            const supportingMode = additionalSupportingMode(b);
            const detail = additionalSupportingSample(b, supportingMode);
            if (detail && b.type !== "image") {
                labelHtml = '<span class="sp-btn-label-row sp-card-label-stack"><span class="sp-btn-label">' +
                    escHtml(b.type === "weather" ? "Cloudy" : label) + '</span><span class="sp-card-sublabel sp-card-sublabel-line">' +
                    escHtml(detail) + '</span></span>';
                if (supportingMode === "reading")
                    iconHtml = '<span class="sp-btn-icon mdi mdi-' + iconName + '"></span>';
            } else if (supportingMode === "off" && ["light_brightness", "light_temperature", "fan_speed", "fan_preset", "slider"].includes(b.type)) {
                labelHtml = '<span class="sp-btn-label">' + escHtml(label) + '</span>';
            } else if (supportingMode === "off" && (b.type === "vacuum" || b.type === "lawn_mower") && b.sensor === "status") {
                labelHtml = '<span class="sp-btn-label">' + escHtml(label) + '</span>';
            } else if (supportingMode === "off" && b.type === "action" &&
                       ["select.select_option", "input_select.select_option"].includes(b.sensor)) {
                labelHtml = '<span class="sp-btn-label">' + escHtml(label) + '</span>';
            }
            btn.innerHTML =
                sensorBadge +
                    iconHtml +
                    labelHtml;
            // Offer renaming only when the preview displays a name that can be saved.
            if (cardContractCard(b.type)?.normalization?.fields.label.policy !== "clear" &&
                ((detail && b.type !== "weather") || previewHtmlValue(typePreview, "labelEditable", true))) {
                makeTitleEditable(btn, b.type === "image");
            }
            appendResizeHandle(btn);
            mount(btn);
            if (["light_brightness", "fan_speed", "cover", "slider", "light_temperature"].indexOf(b.type) !== -1) {
                applySliderPreviewTextContrast(btn, cardOffColor ? cardPreviewTextColor(cardOffColor) : "#" + previewColors.textPrimary, sliderFillColor);
            }
            if (btn.classList.contains("sp-weather-daily-card")) weatherLayout.observe(btn);
            if (btn.classList.contains("sp-agenda-card") ||
                (allowTwoCalendarLines && btn.classList.contains("sp-calendar-single"))) {
                sizeCalendarPreview(btn);
                calendarLayout?.observe(btn);
            }
        }
        else {
            var empty: any = document.createElement("div");
            empty.className = "sp-empty-cell";
            empty.setAttribute("data-pos", pos);
            empty.innerHTML = '<span class="sp-add-pill"><span class="sp-add-icon mdi mdi-plus"></span></span>';
            mount(empty);
        }
    }
    return {
        render: renderPreview,
        renderDraft,
        registryValue: buttonTypeRegistryValue,
        configDisabled: buttonConfigDisabledForDevice,
        defaultTypeForPicker: defaultButtonTypeForPicker,
        pickerOptions: buttonTypePickerOptionList,
        pickerKeys: buttonTypePickerKeys,
        typeVisibleInPicker: buttonTypeVisibleInPicker,
    };
}
