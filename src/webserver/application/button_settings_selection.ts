import { createClockBarEditor } from "./clock_bar_editor";
import { state } from "../state/app_instance";
import type { UiRuntimeState } from "./state";
import type { ClockBarFeature } from "./clock_bar_state";
import type { EntityStateFeature } from "./entity_state";
import type { ControlsShellFeature } from "./controls_shell";
import type { AppStatusPreviewFeature } from "./app_status_preview";
import type { GridFeature } from "./grid";
import type { ButtonSettingsRenderQueueFeature } from "./button_settings_render_queue";
import type { ControlsFieldsFeature } from "./controls_fields";

const clockBarBackground = "@clock-bar";
const clockBarGroupNames = { left: "Left", middle: "Centre", right: "Right" } as const;

export interface ButtonSettingsSelectionFeature {
    hideSettingsOverlay(): void;
    updatePreviewHint(context?: any): void;
    renderSelectionBar(context?: any): void;
    closeSettings(): void;
    clearCardSelection(): void;
    isSelectionControlTarget(target?: any): boolean;
    handleDocumentSelectionMouseDown(event?: any): void;
    openSelectedCardSettings(): void;
    selectClockBarItem(item?: string, event?: Pick<MouseEvent, "shiftKey" | "ctrlKey" | "metaKey">): void;
    selectClockBarMenuItem(item: string): void;
    toggleClockBarMultiSelect(): void;
    clockBarMultiSelect(): boolean;
    openClockBarTemperatureSettings(): void;
    openClockBarEditor(id?: string): void;
    deleteClockBarItems(ids: readonly string[]): Promise<boolean>;
    duplicateClockBarItems(ids: readonly string[]): Promise<boolean>;
}

export interface ButtonSettingsSelectionDependencies {
    readonly document: Document;
    readonly fields: Pick<ControlsFieldsFeature, "fieldLabel" | "toggleRow" | "selectField" | "fieldWithControl" | "textInput">;
    readonly renderPreview: () => void;
    readonly renderButtonSettings: (force?: boolean) => void;
    readonly showClockBarMenu: (event: MouseEvent) => void;
    readonly showSelectionMenu: (event?: any) => void;
    readonly contextMenuContains: (target?: any) => boolean;
    readonly openVoiceServicesSettings: () => void;
}

export function createButtonSettingsSelectionFeature(runtime: UiRuntimeState, clockBar: ClockBarFeature, entityState: Pick<EntityStateFeature, "entityInput">, shell: Pick<ControlsShellFeature, "isConfigLocked" | "createActionButton">, statusPreview: Pick<AppStatusPreviewFeature, "clockBarItemActive" | "clockBarItemLabel" | "clockBarItems" | "isClockBarTemperatureItem" | "updateClockBarItemUi">, grid: Pick<GridFeature, "ctx">, renderQueue: ButtonSettingsRenderQueueFeature, dependencies: ButtonSettingsSelectionDependencies): ButtonSettingsSelectionFeature {
    const { document, fields: { fieldLabel, toggleRow, selectField }, renderPreview, renderButtonSettings, showSelectionMenu, openVoiceServicesSettings } = dependencies;
    const { entityInput } = entityState;
    const { isConfigLocked, createActionButton } = shell;
    const els = runtime.els;
    const { clockBarItemActive, clockBarItemLabel, clockBarItems, isClockBarTemperatureItem, updateClockBarItemUi } = statusPreview;
    const { ctx } = grid;
    const {
        primaryTemperatureEntity: primaryClockBarTemperatureEntity,
        saveTemperatureSettings: saveClockBarTemperatureSettings,
        setItemVisible: setClockBarItemVisible,
    } = clockBar;
    const editor = createClockBarEditor(runtime, clockBar, {
        entityInput, fields: dependencies.fields, createActionButton, locked: isConfigLocked, close: closeSettings,
    });
    let clockBarMultiSelect = false;
    let clockBarAnchor = "";
    // ── Button Settings Selection ─────────────────────────────────────
    function hideSettingsOverlay(this: any) {
        if (els.settingsOverlay)
            els.settingsOverlay.classList.remove("sp-visible");
    }
    function updatePreviewHint(this: any, c?: any) {
        if (!els.previewHint)
            return;
        c = c || ctx();
        els.previewHint.style.display = "";
        if (isConfigLocked()) {
            els.previewHint.textContent = "Editing is paused while the device reconnects";
        }
        else if (clockBarMultiSelect && state.clockBarSelectedItems.length) {
            els.previewHint.textContent = "Tap clock bar elements to change the selection";
        }
        else if (c.selected.length > 1) {
            els.previewHint.textContent = c.selected.length + " buttons selected \u2022 right click to copy, cut, or delete";
        }
        else {
            els.previewHint.textContent = "tap to select \u2022 shift/ctrl+tap to multi-select \u2022 right click to manage";
        }
    }
    function renderClockBarSelectionBar(this: any) {
        const selected = state.clockBarSelectedItems;
        if (!els.selectionBar || !selected.length) return false;
        els.selectionBar.className = "sp-selection-bar sp-visible";
        if (state.clockBarLayoutSupported) {
            const background = selected[0] === clockBarBackground;
            const label = document.createElement("span");
            label.className = "sp-selection-label";
            label.textContent = background ? "Clock bar selected" :
                selected.length + (selected.length === 1 ? " element selected" : " elements selected");
            const actions = document.createElement("div");
            actions.className = "sp-selection-actions";
            if (selected.length === 1 && !background) {
                const edit = createActionButton("sp-selection-btn sp-selection-btn-primary", "Edit", "pencil");
                edit.disabled = state.clockBarLayoutSaving;
                edit.addEventListener("click", openSelectedCardSettings);
                actions.appendChild(edit);
            }
            const menu = createActionButton("sp-selection-btn", "", "dots-horizontal", "Clock bar actions");
            menu.id = "sp-clockbar-actions";
            menu.disabled = state.clockBarLayoutSaving;
            menu.setAttribute("aria-haspopup", "true");
            menu.addEventListener("click", (event: MouseEvent) => {
                event.stopPropagation();
                dependencies.showClockBarMenu(event);
            });
            actions.appendChild(menu);
            els.selectionBar.append(label, actions);
            return true;
        }
        var canEditClockBarItem: any = isClockBarTemperatureItem(selected[0]) ||
            selected[0] === "voice";
        var label: any = document.createElement("span");
        label.className = "sp-selection-label";
        label.textContent = clockBarItemLabel(selected[0]) + " selected";
        els.selectionBar.appendChild(label);
        var actions: any = document.createElement("div");
        actions.className = "sp-selection-actions";
        var editBtn: any = createActionButton("sp-selection-btn sp-selection-btn-primary", "Edit", "pencil");
        editBtn.disabled = !canEditClockBarItem;
        editBtn.addEventListener("click", function (this: any, e?: any) {
            e.preventDefault();
            e.stopPropagation();
            if (editBtn.disabled)
                return;
            if (isClockBarTemperatureItem(selected[0])) {
                openClockBarTemperatureSettings();
            }
            else if (selected[0] === "voice") {
                openVoiceServicesSettings();
            }
        });
        actions.appendChild(editBtn);
        var visible: any = clockBarItemActive(selected[0]);
        var hideBtn: any = createActionButton("sp-selection-btn", visible ? "Hide" : "Show", visible ? "eye-off-outline" : "eye-outline");
        hideBtn.addEventListener("click", function (this: any, e?: any) {
            e.preventDefault();
            e.stopPropagation();
            setClockBarItemVisible(selected[0], !visible);
            renderSelectionBar(ctx());
        });
        actions.appendChild(hideBtn);
        els.selectionBar.appendChild(actions);
        return true;
    }
    function renderSelectionBar(this: any, c?: any) {
        if (!els.selectionBar)
            return;
        c = c || ctx();
        els.selectionBar.innerHTML = "";
        if (!state.clockBarSelectedItems.length) { clockBarMultiSelect = false; clockBarAnchor = ""; }
        if (!isConfigLocked() && renderClockBarSelectionBar())
            return;
        if (isConfigLocked() || !c.selected.length) {
            els.selectionBar.className = "sp-selection-bar";
            return;
        }
        els.selectionBar.className = "sp-selection-bar sp-visible";
        var label: any = document.createElement("span");
        label.className = "sp-selection-label";
        if (c.selected.length === 1 && c.selected[0] === -2) {
            label.textContent = "Back button selected";
        }
        else {
            label.textContent = c.selected.length === 1 ? "1 card selected" : c.selected.length + " cards selected";
        }
        els.selectionBar.appendChild(label);
        var actions: any = document.createElement("div");
        actions.className = "sp-selection-actions";
        if (c.selected.length === 1) {
            var editBtn: any = createActionButton("sp-selection-btn sp-selection-btn-primary", "Edit", "pencil");
            editBtn.addEventListener("click", function (this: any, e?: any) {
                e.preventDefault();
                e.stopPropagation();
                openSelectedCardSettings();
            });
            actions.appendChild(editBtn);
        }
        var menuBtn: any = createActionButton("sp-selection-btn", "", "dots-horizontal", "Card actions");
        menuBtn.addEventListener("click", function (this: any, e?: any) {
            e.preventDefault();
            e.stopPropagation();
            showSelectionMenu(e);
        });
        actions.appendChild(menuBtn);
        els.selectionBar.appendChild(actions);
    }
    function closeSettings(this: any) {
        hideSettingsOverlay();
        renderQueue.clearDeferred();
        state.settingsDraft = null;
        ctx().setSelected([]);
        state.clockBarSelectedItems = [];
        updateClockBarItemUi();
        renderPreview();
    }
    function clearCardSelection(this: any) {
        var c: any = ctx();
        if (!c.selected.length && c.getLastClicked() < 0 && !state.clockBarSelectedItems.length)
            return;
        c.setSelected([]);
        c.setLastClicked(-1);
        state.clockBarSelectedItems = [];
        hideSettingsOverlay();
        updateClockBarItemUi();
        renderPreview();
        renderButtonSettings();
    }
    function isSelectionControlTarget(this: any, target?: any) {
        return !!((els.previewMain && els.previewMain.contains(target)) ||
            (els.topbar && els.topbar.contains(target)) ||
            (els.selectionBar && els.selectionBar.contains(target)) ||
            (els.settingsOverlay && els.settingsOverlay.contains(target)) ||
            dependencies.contextMenuContains(target) ||
            (target.closest && target.closest(".sp-ctx-menu")));
    }
    function handleDocumentSelectionMouseDown(this: any, e?: any) {
        if (e.button !== 0)
            return;
        if (isSelectionControlTarget(e.target))
            return;
        clearCardSelection();
    }
    function openSelectedCardSettings(this: any) {
        if (isConfigLocked())
            return;
        if (state.clockBarSelectedItems.length) {
            if (state.clockBarLayoutSupported) {
                if (state.clockBarSelectedItems.length === 1 && state.clockBarSelectedItems[0] !== clockBarBackground && !state.clockBarLayoutSaving)
                    editor.open(state.clockBarSelectedItems[0]);
                return;
            }
            if (isClockBarTemperatureItem(state.clockBarSelectedItems[0]))
                openClockBarTemperatureSettings();
            if (state.clockBarSelectedItems[0] === "voice")
                openVoiceServicesSettings();
            return;
        }
        var c: any = ctx();
        if (c.selected.length !== 1)
            return;
        renderButtonSettings(true);
    }
    function applyClockBarSelection(ids: string[]) {
        const c = ctx();
        c.setSelected([]);
        c.setLastClicked(-1);
        hideSettingsOverlay();
        state.clockBarSelectedItems = ids;
        updateClockBarItemUi();
        renderPreview();
        renderButtonSettings();
    }
    function selectClockBarItem(item?: string, event?: Pick<MouseEvent, "shiftKey" | "ctrlKey" | "metaKey">) {
        if (isConfigLocked()) return;
        const editable = state.clockBarLayoutSupported && state.clockBarOn;
        const selected = state.clockBarSelectedItems;
        if (!item && editable) {
            clockBarMultiSelect = false;
            clockBarAnchor = "";
            applyClockBarSelection(selected[0] === clockBarBackground ? [] : [clockBarBackground]);
            return;
        }
        if (!item || !clockBarItems().includes(item)) return;
        if (editable && event?.shiftKey && clockBarAnchor) {
            const ordered = ["left", "middle", "right"].flatMap(group => clockBar.layout().items
                .filter(entry => entry.group === group).map(entry => entry.id));
            const start = ordered.indexOf(clockBarAnchor);
            const end = ordered.indexOf(item);
            if (start >= 0) {
                applyClockBarSelection(ordered.slice(Math.min(start, end), Math.max(start, end) + 1));
                return;
            }
        }
        if (editable && (event?.ctrlKey || event?.metaKey || clockBarMultiSelect)) {
            if (!selected.includes(item)) clockBarAnchor = item;
            applyClockBarSelection(selected.includes(item) ? selected.filter(id => id !== item) :
                [...selected.filter(id => id !== clockBarBackground), item]);
            return;
        }
        clockBarAnchor = item;
        applyClockBarSelection(selected.length === 1 && selected[0] === item ? [] : [item]);
    }
    function selectClockBarMenuItem(item: string) {
        if (isConfigLocked() || !clockBarItems().includes(item) || state.clockBarSelectedItems.includes(item)) return;
        clockBarAnchor = item;
        applyClockBarSelection([item]);
    }
    function openClockBarTemperatureSettings(this: any) {
        if (isConfigLocked())
            return;
        var container: any = els.buttonSettings;
        if (!container)
            return;
        state.clockBarSelectedItems = ["temperature"];
        container.innerHTML = "";
        if (els.settingsOverlay)
            els.settingsOverlay.classList.add("sp-visible");
        var title: any = document.createElement("div");
        title.className = "sp-section-title";
        title.textContent = "Temperature";
        container.appendChild(title);
        var panel: any = document.createElement("div");
        panel.className = "sp-panel";
        var entityField: any = document.createElement("div");
        entityField.className = "sp-field";
        entityField.appendChild(fieldLabel("Entity", "sp-clockbar-temperature-entity"));
        var entityInp: any = entityInput("sp-clockbar-temperature-entity", primaryClockBarTemperatureEntity(), "sensor.outdoor_temperature", ["sensor"]);
        entityField.appendChild(entityInp);
        panel.appendChild(entityField);
        var precisionField = selectField("Unit Precision", "sp-clockbar-temperature-precision", [
            ["0", "10"],
            ["1", "10.2"],
            ["2", "10.21"],
        ], state.clockBarTemperaturePrecision);
        panel.appendChild(precisionField.field);
        var degreeToggle: any = toggleRow("Show Degree Symbol", "sp-clockbar-temperature-degree-symbol", state.temperatureDegreeSymbolOn);
        panel.appendChild(degreeToggle.row);
        var saveRow: any = document.createElement("div");
        saveRow.className = "sp-btn-row sp-btn-row--save sp-has-secondary";
        var visible: any = clockBarItemActive("temperature");
        var hideBtn: any = createActionButton("sp-action-btn sp-hide-btn", visible ? "Hide" : "Show", visible ? "eye-off-outline" : "eye-outline");
        hideBtn.addEventListener("click", function (this: any) {
            setClockBarItemVisible("temperature", !visible);
            closeSettings();
        });
        saveRow.appendChild(hideBtn);
        var saveBtn: any = createActionButton("sp-action-btn sp-save-btn", "Save");
        saveBtn.addEventListener("click", function (this: any) {
            saveClockBarTemperatureSettings(entityInp.value, degreeToggle.input.checked, precisionField.select.value);
            closeSettings();
        });
        saveRow.appendChild(saveBtn);
        panel.appendChild(saveRow);
        container.appendChild(panel);
        entityInp.focus();
    }
    return {
        hideSettingsOverlay,
        updatePreviewHint,
        renderSelectionBar,
        closeSettings,
        clearCardSelection,
        isSelectionControlTarget,
        handleDocumentSelectionMouseDown,
        openSelectedCardSettings,
        selectClockBarItem,
        openClockBarTemperatureSettings,
        openClockBarEditor: editor.open,
        selectClockBarMenuItem,
        toggleClockBarMultiSelect: () => { clockBarMultiSelect = !clockBarMultiSelect; updatePreviewHint(); },
        clockBarMultiSelect: () => clockBarMultiSelect,
        deleteClockBarItems: editor.remove,
        duplicateClockBarItems: editor.duplicate,
    };
}
