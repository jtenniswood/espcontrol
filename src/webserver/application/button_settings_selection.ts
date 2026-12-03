import { createClockBarEditor } from "./clock_bar_editor";
import { CLOCK_BAR_MAX_ITEMS, moveClockBarElement, type ClockBarGroup } from "../model/clock_bar";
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
    selectClockBarItem(item?: any): void;
    openClockBarTemperatureSettings(): void;
    openClockBarEditor(id?: string): void;
    deleteClockBarItem(id: string): Promise<boolean>;
    duplicateClockBarItem(id: string): Promise<void>;
}

export interface ButtonSettingsSelectionDependencies {
    readonly document: Document;
    readonly fields: Pick<ControlsFieldsFeature, "fieldLabel" | "toggleRow" | "selectField" | "fieldWithControl" | "textInput">;
    readonly renderPreview: () => void;
    readonly renderButtonSettings: (force?: boolean) => void;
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
        else if (state.clockBarSelectedItem) {
            els.previewHint.textContent = state.clockBarSelectedItem === clockBarBackground
                ? "Clock bar selected" : clockBarItemLabel(state.clockBarSelectedItem) + " selected";
        }
        else if (c.selected.length > 1) {
            els.previewHint.textContent = c.selected.length + " buttons selected \u2022 right click to copy, cut, or delete";
        }
        else {
            els.previewHint.textContent = "tap to select \u2022 shift/ctrl+tap to multi-select \u2022 right click to manage";
        }
    }
    function renderClockBarSelectionBar(this: any) {
        if (!els.selectionBar || !state.clockBarSelectedItem)
            return false;
        els.selectionBar.className = "sp-selection-bar sp-visible";
        if (state.clockBarLayoutSupported) {
            const layout = clockBar.layout();
            const id = state.clockBarSelectedItem;
            const item = layout.items.find(entry => entry.id === id);
            els.selectionBar.classList.add("sp-clockbar-selection");
            const label = document.createElement("span");
            label.className = "sp-selection-label";
            label.textContent = item ? clockBarItemLabel(id) + " selected" : "Clock bar selected";
            const actions = document.createElement("div");
            actions.className = "sp-selection-actions";
            function addAction(text: string, action: () => unknown, disabled = false) {
                const button = createActionButton("sp-selection-btn", text);
                button.disabled = disabled || state.clockBarLayoutSaving;
                button.addEventListener("click", () => {
                    if (!isConfigLocked() && !state.clockBarLayoutSaving) void action();
                });
                actions.appendChild(button);
            }
            if (item) {
                addAction("Edit", () => editor.open(id));
                addAction("Duplicate", () => editor.duplicate(id), layout.items.length >= CLOCK_BAR_MAX_ITEMS);
                addAction("Delete", () => editor.remove(id));
                const siblings = layout.items.filter(entry => entry.group === item.group);
                const index = siblings.findIndex(entry => entry.id === id);
                const choices: [string, string][] = [["", "Move…"]];
                for (const [group, name] of Object.entries(clockBarGroupNames)) {
                    if (group !== item.group) choices.push([group, name]);
                }
                if (index > 0) choices.push(["earlier", "Earlier"]);
                if (index < siblings.length - 1) choices.push(["later", "Later"]);
                const move = selectionSelect("sp-clockbar-move", "Move clock bar element", choices);
                move.addEventListener("change", async () => {
                    const destination = move.value;
                    move.value = "";
                    if (!destination || isConfigLocked() || state.clockBarLayoutSaving) return;
                    const reorder = destination === "earlier" || destination === "later";
                    const before = reorder ? siblings[index + (destination === "earlier" ? -1 : 2)]?.id : undefined;
                    const group = reorder ? item.group : destination as ClockBarGroup;
                    const restoreFocus = document.activeElement === move;
                    move.disabled = true;
                    let saved = false;
                    try { saved = await clockBar.saveLayout(moveClockBarElement(layout, id, group, before)); }
                    catch { /* Show a retry message below the toolbar. */ }
                    if (state.clockBarSelectedItem !== id) return;
                    if (restoreFocus && document.activeElement === document.body) document.getElementById(move.id)?.focus();
                    if (!saved) {
                        const error = document.createElement("span");
                        error.className = "sp-field-hint sp-clockbar-move-error";
                        error.setAttribute("role", "alert");
                        error.textContent = "Could not move this element. Try again.";
                        els.selectionBar.appendChild(error);
                    }
                });
                actions.appendChild(move);
            } else if (layout.items.length) {
                const choices: [string, string][] = [["", "Choose element…"]];
                for (const entry of layout.items) {
                    const details = [clockBarItemLabel(entry.id), entry.entity, clockBarGroupNames[entry.group]].filter(Boolean);
                    choices.push([entry.id, details.join(" · ")]);
                }
                const picker = selectionSelect("sp-clockbar-element", "Choose clock bar element", choices);
                picker.addEventListener("change", () => {
                    if (!picker.value || isConfigLocked() || state.clockBarLayoutSaving) return;
                    selectClockBarItem(picker.value);
                    els.selectionBar.querySelector("button")?.focus();
                });
                actions.appendChild(picker);
            }
            const hasRoom = layout.items.length < CLOCK_BAR_MAX_ITEMS;
            addAction(hasRoom ? "Add element" : "12-element limit reached", () => editor.open(), !hasRoom);
            els.selectionBar.append(label, actions);
            return true;
        }
        var canEditClockBarItem: any = isClockBarTemperatureItem(state.clockBarSelectedItem) ||
            state.clockBarSelectedItem === "voice";
        var label: any = document.createElement("span");
        label.className = "sp-selection-label";
        label.textContent = clockBarItemLabel(state.clockBarSelectedItem) + " selected";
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
            if (isClockBarTemperatureItem(state.clockBarSelectedItem)) {
                openClockBarTemperatureSettings();
            }
            else if (state.clockBarSelectedItem === "voice") {
                openVoiceServicesSettings();
            }
        });
        actions.appendChild(editBtn);
        var visible: any = clockBarItemActive(state.clockBarSelectedItem);
        var hideBtn: any = createActionButton("sp-selection-btn", visible ? "Hide" : "Show", visible ? "eye-off-outline" : "eye-outline");
        hideBtn.addEventListener("click", function (this: any, e?: any) {
            e.preventDefault();
            e.stopPropagation();
            setClockBarItemVisible(state.clockBarSelectedItem, !visible);
            renderSelectionBar(ctx());
        });
        actions.appendChild(hideBtn);
        els.selectionBar.appendChild(actions);
        return true;
    }
    function selectionSelect(id: string, label: string, choices: [string, string][]) {
        const { select } = selectField(label, id, choices, "");
        select.setAttribute("aria-label", label);
        select.disabled = state.clockBarLayoutSaving;
        return select;
    }
    function renderSelectionBar(this: any, c?: any) {
        if (!els.selectionBar)
            return;
        c = c || ctx();
        els.selectionBar.innerHTML = "";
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
        state.clockBarSelectedItem = "";
        updateClockBarItemUi();
        renderPreview();
    }
    function clearCardSelection(this: any) {
        var c: any = ctx();
        if (!c.selected.length && c.getLastClicked() < 0 && !state.clockBarSelectedItem)
            return;
        c.setSelected([]);
        c.setLastClicked(-1);
        state.clockBarSelectedItem = "";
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
        if (state.clockBarSelectedItem) {
            if (state.clockBarLayoutSupported) {
                editor.open(state.clockBarSelectedItem === clockBarBackground ? undefined : state.clockBarSelectedItem);
                return;
            }
            if (isClockBarTemperatureItem(state.clockBarSelectedItem))
                openClockBarTemperatureSettings();
            if (state.clockBarSelectedItem === "voice")
                openVoiceServicesSettings();
            return;
        }
        var c: any = ctx();
        if (c.selected.length !== 1)
            return;
        renderButtonSettings(true);
    }
    function selectClockBarItem(this: any, item?: any) {
        if (item == null && state.clockBarLayoutSupported && state.clockBarOn) item = clockBarBackground;
        if (isConfigLocked() || (item !== clockBarBackground && !clockBarItems().includes(item)))
            return;
        var c: any = ctx();
        c.setSelected([]);
        c.setLastClicked(-1);
        hideSettingsOverlay();
        state.clockBarSelectedItem = state.clockBarSelectedItem === item ? "" : item;
        updateClockBarItemUi();
        renderPreview();
        renderButtonSettings();
    }
    function openClockBarTemperatureSettings(this: any) {
        if (isConfigLocked())
            return;
        var container: any = els.buttonSettings;
        if (!container)
            return;
        state.clockBarSelectedItem = "temperature";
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
        deleteClockBarItem: editor.remove,
        duplicateClockBarItem: editor.duplicate,
    };
}
