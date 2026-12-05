import { rekeySubpageTriggers, rekeyTriggerCard } from "../model/trigger_card_id";
import { CLOCK_BAR_MAX_ITEMS, moveClockBarElements, type ClockBarGroup } from "../model/clock_bar";
import type { ClockBarFeature } from "./clock_bar_state";
import { state } from "../state/app_instance";
import type { NativePageTransfersFeature } from "./native_page_transfers";
import * as EspControlModel from "../model";
import { coveredCells } from "../model/grid";
import type { CardEditorDraftController } from "../features/card_editor_draft_controller";
import type { ConfigPersistenceFeature } from "./config_post_api";
import type { ApplicationLayoutState } from "./application_context";
import type { ConfigImageOptionsFeature } from "./config_image_options";
import type { ConfigCodecFeature } from "./config_codec";
import type { UiRuntimeState } from "./state";
import type { EntityStateFeature } from "./entity_state";
import type { ControlsShellFeature } from "./controls_shell";
import type { ApplicationApiFeature } from "./api";
import type { GridFeature } from "./grid";
import type { ButtonSettingsSelectionFeature } from "./button_settings_selection";
import type { PreviewGridPlacementFeature } from "./preview_grid_placement";
import type { PreviewContextMenuFeature } from "./preview_context_menu";
export interface PreviewInteractionsDependencies {
    readonly nativeTransfers?: NativePageTransfersFeature;
    readonly clockBar: Pick<ClockBarFeature, "layout" | "saveLayout">;
    readonly cardEditorDraft: CardEditorDraftController;
    readonly configPersistence: ConfigPersistenceFeature;
    readonly layout: ApplicationLayoutState;
    readonly window: Window;
    readonly imageOptions: ConfigImageOptionsFeature;
    readonly codec: ConfigCodecFeature;
    readonly runtime: UiRuntimeState;
    readonly entityState: Pick<EntityStateFeature, "entityName">;
    readonly shell: Pick<ControlsShellFeature, "isConfigLocked" | "showBanner">;
    readonly requestApi: Pick<ApplicationApiFeature, "postText">;
    readonly grid: Pick<GridFeature, "ctx" | "serializeGrid">;
    readonly selection: Pick<ButtonSettingsSelectionFeature, "clearCardSelection" | "hideSettingsOverlay" | "selectClockBarItem" | "selectClockBarItems" | "openClockBarEditor">;
    readonly placement: Pick<PreviewGridPlacementFeature, "findDuplicatePlacement" | "getCellFromEvent" | "moveSelectedToCell" | "moveToCell" | "placeSlotAt">;
    readonly contextMenu: PreviewContextMenuFeature;
    readonly renderPreview: () => void;
    readonly renderButtonSettings: (force?: boolean) => void;
}
export interface PreviewInteractionsFeature {
    clearPlaceholder(): void;
    setup(): void;
    addSlot(position?: any): void;
    addSubpageSlot(position?: any): void;
    duplicateCards(slots: readonly number[]): void;
    deleteSlot(slot?: any): void;
    deleteButtons(slots?: any): void;
    emptyButtonConfig(): any;
}

export function createPreviewInteractionsFeature(
    dependencies: PreviewInteractionsDependencies,
): PreviewInteractionsFeature {
    const cardEditorDraftController = dependencies.cardEditorDraft;
    const configPersistence = dependencies.configPersistence;
    const window = dependencies.window;
    const runtime = dependencies.runtime;
    const { entityName } = dependencies.entityState;
    const { isConfigLocked, showBanner } = dependencies.shell;
    const { ctx, serializeGrid } = dependencies.grid;
    const { clearCardSelection, hideSettingsOverlay, selectClockBarItem } = dependencies.selection;
    const { findDuplicatePlacement, getCellFromEvent, moveSelectedToCell, moveToCell, placeSlotAt } = dependencies.placement;
    const { renderPreview, renderButtonSettings } = dependencies;
    const { showClockBar, showEmpty, showCard, showBack } = dependencies.contextMenu;
    const els = runtime.els;
    const {
        isImageCard,
        imageCardCountInSubpage,
        canAddImageCards,
        showImageCardLimitBanner,
    } = dependencies.imageOptions;
    const {
        parseSubpageConfig,
        serializeSubpageConfig,
        getSubpage,
        buildSubpageGrid,
        serializeSubpageGrid,
        enterChildSubpage,
        exitSubpage,
        saveSubpageConfig,
        subpageFirstFreeSlot,
    } = dependencies.codec;
    function editCardTitle(title: HTMLElement) {
        if (title.querySelector("input")) return;
        const card = title.closest<HTMLElement>("[data-slot]");
        const slot = Number(card?.dataset.slot);
        const c = ctx();
        const homeSlot = state.editingSubpage;
        const button = c.buttons[slot - 1];
        const back = slot === -2 && c.isSub ? getSubpage(homeSlot) : null;
        if (!button && !back) return;
        const input = title.ownerDocument.createElement("input");
        input.type = "text";
        input.className = "sp-card-name-input";
        input.setAttribute("aria-label", "Card name");
        input.dataset.homeSlot = String(homeSlot || "");
        input.value = back ? back.backLabel || "Back" : button.label || "";
        input.placeholder = title.textContent || "Card name";
        let finished = false;
        function finish(save: boolean) {
            if (finished) return;
            finished = true;
            const current = ctx();
            if (save && !isConfigLocked() && current.isSub === c.isSub &&
                state.editingSubpage === homeSlot && current.grid.includes(slot)) {
                const label = input.value.trim();
                if (back) {
                    getSubpage(homeSlot).backLabel = label || "Back";
                    saveSubpageConfig(homeSlot);
                } else {
                    const live = current.buttons[slot - 1];
                    if (live && live.label !== label) {
                        live.label = label;
                        const draft = state.settingsDraft;
                        if (draft && draft.slot === slot && draft.isSub === c.isSub &&
                            (!c.isSub || draft.homeSlot === homeSlot)) draft.button.label = label;
                        if (c.isSub) saveSubpageConfig(homeSlot);
                        else configPersistence.saveButtonConfig(slot);
                    }
                }
                renderButtonSettings();
            }
            // Remove before rendering so the preview does not restore this editor.
            input.remove();
            renderPreview();
        }
        input.addEventListener("keydown", (event) => {
            event.stopPropagation();
            if (event.isComposing) return;
            if (event.key === "Enter" || event.key === "Escape") {
                event.preventDefault();
                finish(event.key === "Enter");
                (els.previewMain as HTMLElement).querySelector<HTMLElement>('[data-slot="' + slot + '"] .sp-editable-title')?.focus();
            }
        });
        input.addEventListener("blur", () => {
            // A preview refresh temporarily detaches and then refocuses the input.
            window.setTimeout(() => {
                if (input.isConnected && input.ownerDocument.activeElement !== input) finish(false);
            }, 0);
        });
        if (card) card.draggable = false;
        title.replaceChildren(input);
        input.focus();
        input.select();
    }
    // ── Preview event delegation & drag ────────────────────────────────────
    function clearPlaceholder(this: any) {
        if (runtime.previewPlaceholder) {
            runtime.previewPlaceholder.classList.remove("sp-drop-placeholder");
            runtime.previewPlaceholder = null;
        }
    }
    function clearTextSelection(this: any) {
        var selection: any = window.getSelection && window.getSelection();
        if (selection && selection.removeAllRanges)
            selection.removeAllRanges();
    }
    function setupBoxSelection(wrap: HTMLElement, grid: HTMLElement) {
        const document = grid.ownerDocument;
        const topbar = els.topbar as HTMLElement | undefined;
        const box = document.createElement("div");
        box.className = "sp-selection-box";
        box.setAttribute("aria-hidden", "true");

        document.addEventListener("pointerdown", start => {
            const target = start.target as Element;
            // The icon build scans quoted literals for glyph names.
            const isMouse = /^mouse$/.test(start.pointerType);
            if (!start.isPrimary || !isMouse || start.button !== 0 ||
                state.activeTab !== "screen" || isConfigLocked() || grid.classList.contains("sp-grid-loading") ||
                target.closest("[data-pos], [data-clockbar-item], [data-clockbar-add]")) return;

            const insideTopbar = topbar?.contains(target);
            const topbarBounds = topbar?.getBoundingClientRect();
            const acrossTopbar = topbarBounds && start.clientY >= topbarBounds.top && start.clientY < topbarBounds.bottom;
            const selectingClockBar = topbar && acrossTopbar && state.clockBarLayoutSupported &&
                state.clockBarOn && !state.clockBarLayoutSaving;
            if (insideTopbar && !selectingClockBar) return;
            const surface = selectingClockBar ? topbar : grid;
            const selector = selectingClockBar ? "[data-clockbar-item]" : ".sp-btn[data-slot]";

            if (!wrap.contains(target)) {
                // Include the blank margins alongside the preview without taking over other controls.
                if (target !== document.body && target !== document.documentElement) return;
                const { top, bottom } = wrap.getBoundingClientRect();
                if (start.clientY < top || start.clientY >= bottom) return;
            }

            // Preserve the starting selection before the document's mousedown handler can clear it.
            start.preventDefault();
            const page = state.editingSubpage;
            const toggle = start.metaKey || start.ctrlKey;
            const extend = toggle || start.shiftKey;
            const initial = new Set<string>(extend ?
                selectingClockBar ? state.clockBarSelectedItems : ctx().selected.map(String) : []);
            const listeners = new AbortController();
            const options = { signal: listeners.signal };
            let pointer = start;
            let selected: string[] = [];
            // Device events can replace all the cards during a drag.
            const refresh = new MutationObserver(update);
            wrap.setPointerCapture(start.pointerId);

            function finish() {
                refresh.disconnect();
                listeners.abort();
                box.remove();
                if (wrap.hasPointerCapture(start.pointerId)) wrap.releasePointerCapture(start.pointerId);
            }
            function cancel() {
                const dragging = box.isConnected;
                finish();
                if (dragging) renderPreview();
            }
            function update() {
                if (state.activeTab !== "screen" || state.editingSubpage !== page ||
                    isConfigLocked() || grid.classList.contains("sp-grid-loading") ||
                    (selectingClockBar && (!state.clockBarOn || !state.clockBarLayoutSupported || state.clockBarLayoutSaving))) {
                    cancel();
                    return;
                }
                if (!box.isConnected && Math.hypot(pointer.clientX - start.clientX, pointer.clientY - start.clientY) < 4) return;

                const left = Math.min(start.clientX, pointer.clientX);
                const top = Math.min(start.clientY, pointer.clientY);
                const right = Math.max(start.clientX, pointer.clientX);
                const bottom = Math.max(start.clientY, pointer.clientY);
                selected = [];
                // Read all bounds before updating outlines.
                const items = Array.from(surface.querySelectorAll<HTMLElement>(selector), element => {
                    const id = selectingClockBar ? element.dataset.clockbarItem! : element.dataset.slot!;
                    const rect = element.getBoundingClientRect();
                    const hit = rect.width > 0 && rect.height > 0 &&
                        left < rect.right && right > rect.left && top < rect.bottom && bottom > rect.top;
                    const wasSelected = initial.has(id);
                    const include = (selectingClockBar || Number(id) > 0) && (toggle ? hit !== wasSelected : hit || wasSelected);
                    if (include) selected.push(id);
                    return { element, include };
                });
                for (const { element, include } of items) element.classList.toggle("sp-selected", include);
                Object.assign(box.style, {
                    left: left + "px", top: top + "px", width: (right - left) + "px", height: (bottom - top) + "px",
                });
                if (!box.isConnected) {
                    wrap.appendChild(box);
                    refresh.observe(surface, { childList: true, subtree: Boolean(selectingClockBar) });
                }
            }

            wrap.addEventListener("pointermove", event => {
                if (event.pointerId !== start.pointerId) return;
                pointer = event;
                update();
            }, options);
            wrap.addEventListener("pointerup", event => {
                if (event.pointerId !== start.pointerId) return;
                pointer = event;
                update();
                if (listeners.signal.aborted) return;
                const dragging = box.isConnected;
                finish();
                if (!dragging) {
                    if (insideTopbar) selectClockBarItem();
                    else if (!extend && !grid.contains(target)) clearCardSelection();
                    return;
                }

                if (selectingClockBar) {
                    dependencies.selection.selectClockBarItems(selected);
                    return;
                }
                const slots = selected.map(Number);
                const c = ctx();
                c.setSelected(slots);
                c.setLastClicked(slots.at(-1) ?? -1);
                state.clockBarSelectedItems = [];
                hideSettingsOverlay();
                renderPreview();
            }, options);
            const cancelPointer = (event: PointerEvent) => {
                if (event.pointerId === start.pointerId) cancel();
            };
            wrap.addEventListener("pointercancel", cancelPointer, options);
            wrap.addEventListener("lostpointercapture", cancelPointer, options);
            window.addEventListener("blur", cancel, options);
            document.addEventListener("keydown", event => {
                if (event.key === "Escape") cancel();
            }, { ...options, capture: true });
        });
    }
    function setupPreviewEvents(this: any) {
        var container: any = els.previewMain;
        setupBoxSelection(els.previewWrap, container);
        const document: Document = container.ownerDocument;
        document.addEventListener("keydown", event => {
            if ((event.key !== "Delete" && event.key !== "Backspace") ||
                event.defaultPrevented || event.isComposing || event.repeat ||
                event.altKey || event.ctrlKey || event.metaKey || event.shiftKey ||
                state.activeTab !== "screen" || isConfigLocked() || runtime.dragSrcPos !== -1) return;

            const target = event.target as HTMLElement;
            if (target.isContentEditable || target.closest("input, textarea, select") ||
                document.querySelector("dialog[open], .sp-transfer-overlay, .sp-settings-overlay.sp-visible, .sp-selection-box, .sp-resizing")) return;

            const c = ctx();
            const slots = c.selected.filter((slot: number) => slot > 0 && c.grid.includes(slot));
            if (!slots.length) return;
            event.preventDefault();
            dependencies.contextMenu.hide();
            deleteButtons(slots);
        });
        var pendingCellIdx: any = -1;
        state.clockBarDragItem = "";
        if (els.topbar) {
            const topbar: HTMLElement = els.topbar;
            let clockBarDidDrag = false;
            let movingClockBarItems: readonly string[] = [];
            let dropLine: HTMLDivElement | undefined;
            function visibleClockBarItems() {
                return Array.from(topbar.querySelectorAll<HTMLElement>("[data-clockbar-item], .sp-clockbar-subpage-title"))
                    .map(element => ({ element, bounds: element.getBoundingClientRect() }))
                    .filter(({ bounds }) => bounds.width > 0)
                    .sort((a, b) => a.bounds.left - b.bounds.left);
            }
            let addButton: HTMLButtonElement | undefined;
            let addGroup: ClockBarGroup | undefined;
            let hoveredSection: HTMLElement | undefined;
            const groupNames = { left: "Left", middle: "Centre", right: "Right" };
            function highlightSection(group?: ClockBarGroup) {
                const section = group ? els.clockBarSections[group] as HTMLElement : undefined;
                if (section === hoveredSection) return;
                hoveredSection?.removeAttribute("data-clockbar-hover");
                hoveredSection = section;
                if (section) section.dataset.clockbarHover = "";
            }
            function hideClockBarHover() {
                if (addButton) addButton.hidden = true;
                highlightSection();
            }
            function canAddClockBarItem() {
                return state.clockBarLayoutSupported && state.clockBarOn &&
                    !isConfigLocked() && !state.clockBarLayoutSaving && !state.clockBarDragItem &&
                    dependencies.clockBar.layout().items.length < CLOCK_BAR_MAX_ITEMS;
            }
            topbar.addEventListener("pointermove", event => {
                if (event.pointerType === "touch" || !canAddClockBarItem()) {
                    hideClockBarHover();
                    return;
                }
                if (event.target === addButton) return;
                const target = (event.target as HTMLElement).closest<HTMLElement>(".sp-clockbar-section");
                const group = target?.dataset.clockbarSection as ClockBarGroup | undefined;
                if (!target || !group) {
                    hideClockBarHover();
                    return;
                }
                const items = visibleClockBarItems();
                if (items.some(({ bounds }) => event.clientX >= bounds.left && event.clientX <= bounds.right)) {
                    hideClockBarHover();
                    return;
                }
                const own = items.filter(({ element }) => (element.dataset.clockbarSection ?? "left") === group);
                const section = target.getBoundingClientRect();
                const first = own[0]?.bounds;
                const last = own.at(-1)?.bounds;
                const buttonWidth = 28;
                const gap = 4;
                const before = (first?.left ?? section.right) - gap - buttonWidth;
                const after = (last?.right ?? section.left) + gap;
                let x = (section.left + section.right - buttonWidth) / 2;
                if (first && last) {
                    if (event.clientX < first.left) x = before;
                    else if (event.clientX > last.right) x = after;
                    else {
                        hideClockBarHover();
                        return;
                    }
                } else if (group === "left") x = after;
                else if (group === "right") x = before;
                highlightSection(group);
                if (x < section.left + gap - 0.5 || x + buttonWidth > section.right - gap + 0.5 ||
                    items.some(({ bounds }) => x < bounds.right + gap - 0.5 && x + buttonWidth > bounds.left - gap + 0.5)) {
                    if (addButton) addButton.hidden = true;
                    return;
                }
                if (!addButton) {
                    addButton = document.createElement("button");
                    addButton.type = "button";
                    addButton.className = "sp-clockbar-add";
                    addButton.textContent = "+";
                    addButton.addEventListener("click", click => {
                        click.stopPropagation();
                        hideClockBarHover();
                        if (addGroup && canAddClockBarItem()) dependencies.selection.openClockBarEditor(undefined, addGroup);
                    });
                    topbar.appendChild(addButton);
                }
                const bar = topbar.getBoundingClientRect();
                addGroup = group;
                addButton.dataset.clockbarAdd = group;
                addButton.setAttribute("aria-label", "Add clock bar element to " + groupNames[group]);
                addButton.style.left = ((x - bar.left + buttonWidth / 2) / bar.width * 100) + "%";
                addButton.hidden = false;
            });
            topbar.addEventListener("pointerleave", hideClockBarHover);
            window.addEventListener("resize", hideClockBarHover);
            function showDropLine(target: NonNullable<ReturnType<typeof dropTarget>>) {
                const bar = topbar.getBoundingClientRect();
                const items = visibleClockBarItems();
                let before = target.side === "before" || (target.side === "group" && target.group === "right");
                let anchor = target.item ? items.find(entry => entry.element === target.element) :
                    items.filter(({ element }) => element.dataset.clockbarSection === target.group &&
                        !movingClockBarItems.includes(element.dataset.clockbarItem ?? "")).at(before ? 0 : -1);
                let x = target.group === "middle" ? bar.left + bar.width / 2 :
                    target.group === "left" ? bar.left + 6 : bar.right - 6;
                if (!anchor) {
                    // An empty group can share space with a long title or a neighbouring group.
                    anchor = items.find(({ bounds }) => x >= bounds.left && x <= bounds.right);
                    if (anchor) before = x < (anchor.bounds.left + anchor.bounds.right) / 2;
                }
                if (anchor) {
                    const neighbour = items[items.indexOf(anchor) + (before ? -1 : 1)];
                    const edge = before ? anchor.bounds.left : anchor.bounds.right;
                    const gap = neighbour ? (before ? edge - neighbour.bounds.right : neighbour.bounds.left - edge) : 6;
                    x = edge + (before ? -1 : 1) * Math.max(0, Math.min(gap / 2, 3));
                }
                if (!dropLine) {
                    dropLine = document.createElement("div");
                    dropLine.className = "sp-clockbar-drop-line";
                    dropLine.setAttribute("aria-hidden", "true");
                    topbar.appendChild(dropLine);
                }
                const left = Math.max(bar.left + 2, Math.min(x, bar.right - 2));
                dropLine.style.left = ((left - bar.left) / bar.width * 100) + "%";
                dropLine.hidden = false;
            }
            function hideDropLine() {
                if (dropLine) dropLine.hidden = true;
            }
            function dropTarget(event: DragEvent) {
                if (isConfigLocked() || state.clockBarLayoutSaving) return null;
                const element = (event.target as HTMLElement).closest<HTMLElement>("[data-clockbar-section]");
                const group = element?.dataset.clockbarSection as ClockBarGroup | undefined;
                const item = element?.dataset.clockbarItem;
                if (!item) {
                    const items = visibleClockBarItems();
                    const nextIndex = items.findIndex(entry => entry.bounds.left >= event.clientX);
                    const next = items[nextIndex];
                    const previous = items[nextIndex - 1];
                    const gapGroup = next?.element.dataset.clockbarSection as ClockBarGroup | undefined;
                    if (previous && next && gapGroup === previous.element.dataset.clockbarSection && gapGroup &&
                        event.clientX >= previous.bounds.right) {
                        const nextId = next.element.dataset.clockbarItem;
                        const previousId = previous.element.dataset.clockbarItem;
                        if (nextId && !movingClockBarItems.includes(nextId))
                            return { element: next.element, group: gapGroup, item: nextId, side: "before" };
                        if (previousId && !movingClockBarItems.includes(previousId))
                            return { element: previous.element, group: gapGroup, item: previousId, side: "after" };
                    }
                    return element && group ? { element, group, item, side: "group" } : null;
                }
                if (!element || !group) return null;
                if (movingClockBarItems.includes(item)) return null;
                const bounds = element.getBoundingClientRect();
                const side = event.clientX < bounds.left + bounds.width / 2 ? "before" : "after";
                return { element, group, item, side };
            }
            els.topbar.addEventListener("dragstart", (event: DragEvent) => {
                const target = (event.target as HTMLElement).closest<HTMLElement>("[data-clockbar-item]");
                const id = target?.dataset.clockbarItem;
                if (!id || !state.clockBarLayoutSupported || isConfigLocked() || state.clockBarLayoutSaving) { event.preventDefault(); return; }
                const selected = state.clockBarSelectedItems;
                movingClockBarItems = selected.includes(id) ? [...selected] : [id];
                hideClockBarHover();
                state.clockBarDragItem = id;
                clockBarDidDrag = true;
                event.dataTransfer?.setData("application/x-espcontrol-clockbar", state.clockBarDragItem);
                if (event.dataTransfer) event.dataTransfer.effectAllowed = "move";
            });
            els.topbar.addEventListener("dragover", (event: DragEvent) => {
                if (!state.clockBarDragItem) return;
                const target = dropTarget(event);
                if (!target) {
                    highlightSection();
                    hideDropLine();
                    if (event.dataTransfer) event.dataTransfer.dropEffect = "none";
                    return;
                }
                event.preventDefault();
                highlightSection(target.group);
                showDropLine(target);
                if (event.dataTransfer) event.dataTransfer.dropEffect = "move";
            });
            els.topbar.addEventListener("dragleave", (event: DragEvent) => {
                if (!els.topbar.contains(event.relatedTarget)) {
                    hideDropLine();
                    hideClockBarHover();
                }
            });
            function clearClockBarDrag() {
                state.clockBarDragItem = "";
                movingClockBarItems = [];
                hideClockBarHover();
                hideDropLine();
                setTimeout(() => { clockBarDidDrag = false; }, 0);
            }
            els.topbar.addEventListener("drop", (event: DragEvent) => {
                if (!state.clockBarDragItem) return;
                event.preventDefault();
                event.stopPropagation();
                const target = dropTarget(event);
                const moving = movingClockBarItems;
                clearClockBarDrag();
                if (!target) return;
                const layout = dependencies.clockBar.layout();
                let before = target.item;
                if (target.side === "after") {
                    const group = layout.items.filter(entry => entry.group === target.group);
                    const index = group.findIndex(entry => entry.id === target.item);
                    before = group.slice(index + 1).find(entry => !moving.includes(entry.id))?.id;
                } else if (target.side === "group" && target.group === "right") {
                    before = layout.items.find(entry => entry.group === "right" && !moving.includes(entry.id))?.id;
                }
                const next = moveClockBarElements(layout, moving, target.group, before);
                if (next !== layout) void dependencies.clockBar.saveLayout(next);
            });
            els.topbar.addEventListener("dragend", clearClockBarDrag);
            els.topbar.addEventListener("click", function (this: any, e?: any) {
                if (clockBarDidDrag) return;
                if (isConfigLocked()) {
                    e.preventDefault();
                    e.stopPropagation();
                    return;
                }
                var target: any = e.target.closest("[data-clockbar-item]");
                if (!target && !state.clockBarLayoutSupported) return;
                e.preventDefault();
                e.stopPropagation();
                selectClockBarItem(target?.getAttribute("data-clockbar-item"), e);
            });
            topbar.addEventListener("keydown", event => {
                const element = event.target as HTMLElement;
                if (element.closest("[data-clockbar-add]") || isConfigLocked()) return;
                const target = element.closest<HTMLElement>("[data-clockbar-item]");
                if (state.clockBarLayoutSupported && (event.key === "ContextMenu" || (event.shiftKey && event.key === "F10"))) {
                    event.preventDefault();
                    hideClockBarHover();
                    const bounds = (target ?? topbar).getBoundingClientRect();
                    const menuEvent = new MouseEvent("contextmenu", { clientX: bounds.left, clientY: bounds.bottom });
                    showClockBar(menuEvent, target?.dataset.clockbarItem, true);
                    return;
                }
                if (!target || (event.key !== "Enter" && event.key !== " ")) return;
                event.preventDefault();
                selectClockBarItem(target.dataset.clockbarItem, event);
                if (state.clockBarSelectedItems.length && !event.shiftKey && !event.ctrlKey && !event.metaKey)
                    els.selectionBar?.querySelector("select, button")?.focus();
                else if (target.dataset.clockbarItem) els.clockBarItems?.[target.dataset.clockbarItem]?.focus();
            });
            topbar.addEventListener("contextmenu", event => {
                if (isConfigLocked()) {
                    event.preventDefault();
                    return;
                }
                const item = (event.target as HTMLElement).closest<HTMLElement>("[data-clockbar-item]")?.dataset.clockbarItem;
                if (!item && !state.clockBarLayoutSupported) return;
                event.preventDefault();
                event.stopPropagation();
                hideClockBarHover();
                showClockBar(event, item);
            });
        }
        function isBackExitTarget(this: any, e?: any, target?: any) {
            var icon: any = target.querySelector(".sp-back-hit");
            if (!icon)
                return false;
            var rect: any = icon.getBoundingClientRect();
            var pad: any = 12;
            return e.clientX >= rect.left - pad &&
                e.clientX <= rect.right + pad &&
                e.clientY >= rect.top - pad &&
                e.clientY <= rect.bottom + pad;
        }
        container.addEventListener("mousedown", function (this: any, e?: any) {
            if (isConfigLocked())
                return;
            if (!e.target.closest("[data-pos]"))
                return;
            if (e.shiftKey || e.ctrlKey || e.metaKey)
                e.preventDefault();
        });
        container.addEventListener("keydown", (event: KeyboardEvent) => {
            const title = (event.target as HTMLElement).closest<HTMLElement>(".sp-editable-title");
            if (title && event.target === title && !isConfigLocked() && (event.key === "Enter" || event.key === " ")) {
                event.preventDefault();
                event.stopPropagation();
                editCardTitle(title);
            }
        });
        // Click delegation
        container.addEventListener("click", function (this: any, e?: any) {
            if (isConfigLocked()) {
                e.preventDefault();
                e.stopPropagation();
                if (state.nativeConfigReadOnly && state.nativePanelDocument && !state.configLocked && !state.nativeConfigLoading && !state.nativeTransferActive) {
                    const target = e.target.closest("[data-slot]");
                    const slot = Number(target?.getAttribute("data-slot"));
                    if (slot === -2) exitSubpage();
                    else if (slot > 0 && ctx().buttons[slot - 1]?.type === "subpage")
                        enterChildSubpage(state.editingSubpage, slot);
                }
                return;
            }
            if (e.target.closest(".sp-card-name-input")) return;
            var title: HTMLElement | null = e.target.closest(".sp-editable-title");
            if (title && !e.shiftKey && !e.ctrlKey && !e.metaKey && !runtime.didDrag) {
                e.preventDefault();
                e.stopPropagation();
                editCardTitle(title);
                return;
            }
            if (e.target.closest(".sp-subpage-badge")) {
                var btnEl: any = e.target.closest("[data-slot]");
                if (btnEl) {
                    var badgeSlot: any = parseInt(btnEl.getAttribute("data-slot"), 10);
                    enterChildSubpage(state.editingSubpage, badgeSlot);
                    return;
                }
            }
            var target: any = e.target.closest("[data-pos]");
            if (!target)
                return;
            var pos: any = parseInt(target.getAttribute("data-pos"), 10);
            var c: any = ctx();
            var slot: any = c.grid[pos];
            if (slot > 0) {
                handleBtnClick(e, slot, pos);
            }
            else if (slot === -2) {
                if (runtime.didDrag) {
                    runtime.didDrag = false;
                    return;
                }
                if (isBackExitTarget(e, target)) {
                    exitSubpage();
                }
                else {
                    handleBtnClick(e, slot, pos);
                }
            }
            else if (slot === 0) {
                if (state.clipboard) {
                    e.preventDefault();
                    e.stopPropagation();
                    showEmpty(e, pos);
                }
                else {
                    addSlot(pos);
                }
            }
        });
        // Context menu delegation
        container.addEventListener("contextmenu", function (this: any, e?: any) {
            if (isConfigLocked()) {
                e.preventDefault();
                return;
            }
            if (e.target.closest(".sp-card-name-input")) return;
            var target: any = e.target.closest("[data-pos]");
            if (!target)
                return;
            e.preventDefault();
            var pos: any = parseInt(target.getAttribute("data-pos"), 10);
            var c: any = ctx();
            var slot: any = c.grid[pos];
            if (slot > 0) {
                showCard(e, slot);
            }
            else if (slot === -2) {
                showBack(e);
            }
            else if (slot === 0) {
                showEmpty(e, pos);
            }
        });
        // Drag delegation
        container.addEventListener("dragstart", function (this: any, e?: any) {
            if (e.target.closest(".sp-resize-handle,.sp-resizing,.sp-card-name-input")) {
                e.preventDefault();
                return;
            }
            if (isConfigLocked()) {
                e.preventDefault();
                return;
            }
            var target: any = e.target.closest(".sp-btn") || e.target.closest(".sp-back-btn");
            if (!target)
                return;
            var pos: any = parseInt(target.getAttribute("data-pos"), 10);
            runtime.dragSrcPos = pos;
            if (dependencies.layout.config.dragAnimation)
                runtime.dragSrcEl = target;
            runtime.didDrag = true;
            runtime.dragEnterCount = 0;
            container.classList.add("sp-drag-active");
            e.dataTransfer.effectAllowed = "move";
            e.dataTransfer.setData("text/plain", String(pos));
            if (dependencies.layout.config.dragAnimation) {
                requestAnimationFrame(function (this: any) { target.classList.add("sp-dragging"); });
            }
        });
        container.addEventListener("dragend", function (this: any) {
            runtime.dragSrcPos = -1;
            runtime.previewDropIdx = -1;
            runtime.dragEnterCount = 0;
            clearPlaceholder();
            if (runtime.dragSrcEl) {
                runtime.dragSrcEl.classList.remove("sp-dragging");
                runtime.dragSrcEl = null;
            }
            setTimeout(function (this: any) { container.classList.remove("sp-drag-active"); }, 50);
        });
        // Drop zone
        function updatePlaceholder(this: any, cellIdx?: any) {
            if (cellIdx === runtime.previewDropIdx)
                return;
            runtime.previewDropIdx = cellIdx;
            clearPlaceholder();
            var target: any = container.querySelector('[data-pos="' + cellIdx + '"]');
            if (target) {
                runtime.previewPlaceholder = target;
                runtime.previewPlaceholder.classList.add("sp-drop-placeholder");
            }
        }
        container.addEventListener("dragenter", function (this: any, e?: any) {
            if (isConfigLocked())
                return;
            if (runtime.dragSrcPos < 0)
                return;
            e.preventDefault();
            runtime.dragEnterCount++;
        });
        container.addEventListener("dragover", function (this: any, e?: any) {
            if (isConfigLocked())
                return;
            if (runtime.dragSrcPos < 0)
                return;
            e.preventDefault();
            e.dataTransfer.dropEffect = "move";
            if (dependencies.layout.config.dragAnimation) {
                pendingCellIdx = getCellFromEvent(e, container);
                if (runtime.dragRafPending)
                    return;
                runtime.dragRafPending = true;
                requestAnimationFrame(function (this: any) {
                    runtime.dragRafPending = false;
                    if (runtime.dragSrcPos < 0)
                        return;
                    updatePlaceholder(pendingCellIdx);
                });
            }
            else {
                updatePlaceholder(getCellFromEvent(e, container));
            }
        });
        container.addEventListener("dragleave", function (this: any) {
            runtime.dragEnterCount--;
            if (runtime.dragEnterCount <= 0) {
                runtime.dragEnterCount = 0;
                runtime.previewDropIdx = -1;
                clearPlaceholder();
            }
        });
        container.addEventListener("drop", function (this: any, e?: any) {
            if (isConfigLocked()) {
                e.preventDefault();
                return;
            }
            e.preventDefault();
            runtime.dragEnterCount = 0;
            var toPos: any = runtime.previewDropIdx;
            runtime.previewDropIdx = -1;
            clearPlaceholder();
            if (runtime.dragSrcEl) {
                runtime.dragSrcEl.classList.remove("sp-dragging");
                runtime.dragSrcEl = null;
            }
            var c: any = ctx();
            if (runtime.dragSrcPos < 0 || toPos < 0 || toPos >= c.maxSlots) {
                runtime.dragSrcPos = -1;
                return;
            }
            if (runtime.dragSrcPos === toPos) {
                runtime.dragSrcPos = -1;
                return;
            }
            if (!moveSelectedToCell(runtime.dragSrcPos, toPos))
                moveToCell(runtime.dragSrcPos, toPos);
            renderPreview();
            renderButtonSettings();
            c.save();
            runtime.dragSrcPos = -1;
        });
    }
    function handleBtnClick(this: any, e?: any, slot?: any, pos?: any) {
        if (isConfigLocked())
            return;
        if (runtime.didDrag) {
            runtime.didDrag = false;
            return;
        }
        state.clockBarSelectedItems = [];
        var c: any = ctx();
        if (e.shiftKey || e.ctrlKey || e.metaKey)
            e.preventDefault();
        if (slot === -2) {
            if (c.selected.length === 1 && c.selected[0] === -2) {
                c.setSelected([]);
            }
            else {
                c.setSelected([-2]);
            }
            c.setLastClicked(-1);
            renderPreview();
            renderButtonSettings();
            clearTextSelection();
            return;
        }
        if (e.shiftKey && c.getLastClicked() > 0) {
            var anchorPos: any = c.grid.indexOf(c.getLastClicked());
            if (anchorPos !== -1) {
                var from: any = Math.min(anchorPos, pos);
                var to: any = Math.max(anchorPos, pos);
                var newSel: any = [];
                for (var i: any = from; i <= to; i++) {
                    if (c.grid[i] > 0)
                        newSel.push(c.grid[i]);
                }
                c.setSelected(newSel);
                renderPreview();
                hideSettingsOverlay();
                clearTextSelection();
                return;
            }
        }
        if (e.ctrlKey || e.metaKey) {
            var idx: any = c.selected.indexOf(slot);
            if (idx !== -1) {
                c.selected.splice(idx, 1);
            }
            else {
                c.selected.push(slot);
                c.setLastClicked(slot);
            }
            renderPreview();
            hideSettingsOverlay();
            clearTextSelection();
            return;
        }
        if (c.selected.length === 1 && c.selected[0] === slot) {
            c.setSelected([]);
            c.setLastClicked(-1);
        }
        else {
            c.setSelected([slot]);
            c.setLastClicked(slot);
        }
        renderPreview();
        renderButtonSettings();
    }
    function selectButton(this: any, slot?: any) {
        if (isConfigLocked())
            return;
        if (slot < 1) {
            state.selectedSlots = [];
        }
        else {
            state.selectedSlots = [slot];
            state.lastClickedSlot = slot;
        }
        renderPreview();
        renderButtonSettings();
    }
    // ── Button management (unified) ────────────────────────────────────────
    function firstFreeSlot(this: any, grid = state.grid) {
        var used: any = {};
        grid.forEach(function (this: any, s?: any) {
            if (s > 0)
                used[s] = true;
        });
        for (var i: any = 1; i <= dependencies.layout.previewSlots; i++) {
            if (!used[i])
                return i;
        }
        return -1;
    }
    function firstFreeCell(this: any, afterPos?: any) {
        var start: any = afterPos != null ? afterPos : 0;
        for (var i: any = 0; i < dependencies.layout.previewSlots; i++) {
            var candidate: any = (start + i) % dependencies.layout.previewSlots;
            if (state.grid[candidate] === 0)
                return candidate;
        }
        return -1;
    }
    function emptyButtonConfig(this: any, type?: any) {
        return EspControlModel.emptyCardConfig(type);
    }
    function newCardDraftKey(this: any, isSub?: any, homeSlot?: any, pos?: any, slot?: any) {
        return cardEditorDraftController.newDraft({ slot: slot, homeSlot: homeSlot, isSub: isSub, pos: pos }).key;
    }
    function beginNewCardDraft(this: any, pos?: any, slot?: any, isSub?: any) {
        state.settingsDraft = cardEditorDraftController.newDraft({
            slot: slot, homeSlot: state.editingSubpage, isSub: isSub, pos: pos,
        });
        if (isSub) {
            state.subpageSelectedSlots = [slot];
            state.subpageLastClicked = slot;
        }
        else {
            state.selectedSlots = [slot];
            state.lastClickedSlot = slot;
        }
        renderPreview();
        renderButtonSettings(true);
    }
    function addSlot(this: any, pos?: any) {
        if (isConfigLocked())
            return;
        var c: any = ctx();
        if (pos < 0 || pos >= c.maxSlots || c.grid[pos] !== 0)
            return;
        if (c.isSub) {
            var sp: any = getSubpage(state.editingSubpage);
            var newSlot: any = subpageFirstFreeSlot(sp);
            beginNewCardDraft(pos, newSlot, true);
        }
        else {
            var slot: any = firstFreeSlot();
            if (slot < 0)
                return;
            beginNewCardDraft(pos, slot, false);
        }
    }
    function addSubpageSlot(this: any, pos?: any) {
        if (isConfigLocked())
            return;
        var c: any = ctx();
        if (c.isSub)
            return;
        var slot: any = firstFreeSlot();
        if (slot < 0)
            return;
        state.buttons[slot - 1] = emptyButtonConfig("subpage");
        state.grid[pos] = slot;
        state.subpages[slot] = { order: [], buttons: [], grid: [], sizes: {} };
        buildSubpageGrid(state.subpages[slot]);
        dependencies.requestApi.postText(entityName("button_order"), serializeGrid(state.grid));
        configPersistence.saveButtonConfig(slot);
        configPersistence.saveSubpageEntity(slot);
        selectButton(slot);
    }
    function duplicateCards(slots: readonly number[]) {
        if (isConfigLocked()) return;
        const c = ctx();
        const sourceSlots = slots.filter(slot => slot > 0 && c.grid.includes(slot) && c.buttons[slot - 1]);
        if (!sourceSlots.length) return;
        if (dependencies.nativeTransfers?.available()) {
            const origin = state.editingSubpage;
            void dependencies.nativeTransfers.duplicate(sourceSlots).then(newSlots => {
                if (!newSlots || state.editingSubpage !== origin) return;
                const current = ctx();
                current.setSelected(newSlots);
                current.setLastClicked(newSlots[newSlots.length - 1]);
                renderPreview();
            });
            return;
        }

        const grid: number[] = c.grid.slice();
        const sizes = { ...c.sizes };
        const buttons = c.buttons.slice();
        const newSlots: number[] = [];
        let extraImageCards = 0;

        for (const sourceSlot of sourceSlots) {
            const newSlot = c.isSub
                ? subpageFirstFreeSlot({ grid, buttons })
                : firstFreeSlot(grid);
            const size = c.sizes[sourceSlot] || 1;
            const placement = findDuplicatePlacement(grid, c.grid.indexOf(sourceSlot) + 1, size, c.maxSlots);
            if (newSlot < 0 || placement.pos < 0) {
                if (sourceSlots.length > 1) showBanner("There is not enough room to duplicate every card.", "error");
                return;
            }

            const source = c.buttons[sourceSlot - 1];
            const sourceSubpage = c.isSub ? null : state.subpages[sourceSlot];
            if (isImageCard(source)) extraImageCards++;
            if (sourceSubpage) extraImageCards += imageCardCountInSubpage(sourceSubpage);

            buttons[newSlot - 1] = { ...rekeyTriggerCard(source) };
            if (placement.size === 1) delete sizes[newSlot];
            else sizes[newSlot] = placement.size;
            placeSlotAt(grid, newSlot, placement.pos, placement.size);
            newSlots.push(newSlot);
        }

        if (!canAddImageCards(extraImageCards)) {
            showImageCardLimitBanner();
            return;
        }
        if (c.isSub) {
            const subpage = getSubpage(state.editingSubpage);
            const candidate = { ...subpage, grid, sizes, buttons };
            candidate.order = serializeSubpageGrid(candidate);
            if (!configPersistence.subpageConfigFits(serializeSubpageConfig(candidate))) {
                showBanner("The updated subpage is too large to save on this controller.", "error");
                return;
            }
            Object.assign(subpage, candidate);
            saveSubpageConfig(state.editingSubpage);
        } else {
            state.grid = grid;
            state.sizes = sizes;
            state.buttons = buttons;
            dependencies.requestApi.postText(entityName("button_order"), serializeGrid(grid));
            newSlots.forEach((newSlot, index) => {
                const sourceSubpage = state.subpages[sourceSlots[index]!];
                if (sourceSubpage) {
                    const copy = parseSubpageConfig(rekeySubpageTriggers(serializeSubpageConfig(sourceSubpage)));
                    copy.sizes = {};
                    buildSubpageGrid(copy);
                    state.subpages[newSlot] = copy;
                }
                configPersistence.saveButtonConfig(newSlot);
                configPersistence.saveSubpageEntity(newSlot);
            });
        }
        c.setSelected(newSlots);
        c.setLastClicked(newSlots[newSlots.length - 1]);
        renderPreview();
    }
    function deleteSlot(this: any, slot?: any) {
        if (dependencies.nativeTransfers?.available()) { void dependencies.nativeTransfers.delete([Number(slot)]); return; }
        if (isConfigLocked())
            return;
        var c: any = ctx();
        for (var i: any = 0; i < c.maxSlots; i++) {
            if (c.grid[i] === slot) {
                c.grid[i] = 0;
                var cells: any = coveredCells(i, c.sizes[slot] || 1, c.maxSlots, dependencies.layout.gridCols, false);
                for (var ci: any = 0; ci < cells.length; ci++) {
                    if (c.grid[cells[ci]] === -1)
                        c.grid[cells[ci]] = 0;
                }
                break;
            }
        }
        delete c.sizes[slot];
        var selIdx: any = c.selected.indexOf(slot);
        if (selIdx !== -1)
            c.selected.splice(selIdx, 1);
        if (c.isSub) {
            var sp: any = getSubpage(state.editingSubpage);
            if (slot >= 1 && slot <= sp.buttons.length) {
                sp.buttons[slot - 1] = emptyButtonConfig();
            }
            sp.order = serializeSubpageGrid(sp);
            state.subpageLastClicked = -1;
            saveSubpageConfig(state.editingSubpage);
        }
        else {
            dependencies.requestApi.postText(entityName("button_order"), serializeGrid(state.grid));
            state.buttons[slot - 1] = emptyButtonConfig();
            delete state.subpages[slot];
            configPersistence.saveButtonConfig(slot);
            configPersistence.saveSubpageEntity(slot);
        }
        renderPreview();
        renderButtonSettings();
    }
    function deleteButtons(this: any, slots?: any) {
        if (dependencies.nativeTransfers?.available()) { void dependencies.nativeTransfers.delete(slots.filter((slot: number) => slot > 0).map(Number)); return; }
        if (isConfigLocked())
            return;
        var c: any = ctx();
        for (var i: any = 0; i < c.maxSlots; i++) {
            if (slots.indexOf(c.grid[i]) !== -1) {
                var cells: any = coveredCells(i, c.sizes[c.grid[i]] || 1, c.maxSlots, dependencies.layout.gridCols, false);
                for (var ci: any = 0; ci < cells.length; ci++) {
                    if (c.grid[cells[ci]] === -1)
                        c.grid[cells[ci]] = 0;
                }
                c.grid[i] = 0;
            }
        }
        slots.forEach(function (this: any, slot?: any) { delete c.sizes[slot]; });
        c.setSelected([]);
        c.setLastClicked(-1);
        if (c.isSub) {
            var sp: any = getSubpage(state.editingSubpage);
            slots.forEach(function (this: any, slot?: any) {
                if (slot >= 1 && slot <= sp.buttons.length) {
                    sp.buttons[slot - 1] = emptyButtonConfig();
                }
            });
            sp.order = serializeSubpageGrid(sp);
            saveSubpageConfig(state.editingSubpage);
        }
        else {
            slots.forEach(function (this: any, slot?: any) {
                state.buttons[slot - 1] = emptyButtonConfig();
                delete state.subpages[slot];
                configPersistence.saveButtonConfig(slot);
                configPersistence.saveSubpageEntity(slot);
            });
            dependencies.requestApi.postText(entityName("button_order"), serializeGrid(state.grid));
        }
        renderPreview();
        renderButtonSettings();
    }
    return {
        clearPlaceholder,
        setup: setupPreviewEvents,
        addSlot,
        addSubpageSlot,
        duplicateCards,
        deleteSlot,
        deleteButtons,
        emptyButtonConfig,
    };
}
