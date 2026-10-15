import { rekeySubpageTriggers, rekeyTriggerCard } from "../model/trigger_card_id";
import { copyText } from "./clipboard_text";
import { CLOCK_BAR_MAX_ITEMS, createClockBarElement, parseClockBarLayout } from "../model/clock_bar";
import type { ClockBarFeature } from "./clock_bar_state";
import { powerPlacementError, powerGridLayoutError } from "../model/power_card";
import { state } from "../state/app_instance";
import * as EspControlModel from "../model";
import { sizeFromToken } from "../model/grid";
import { createClipboardEntry } from "../features/clipboard";
import type { ConfigPersistenceFeature } from "./config_post_api";
import type { PreviewRenderFeature } from "./preview_render";
import type { PreviewGridPlacementFeature } from "./preview_grid_placement";
import type { ApplicationLayoutState } from "./application_context";
import type { CardRegistry } from "./card_registry";
import type { ConfigImageOptionsFeature } from "./config_image_options";
import type { ConfigSensorOptionsFeature } from "./config_sensor_options";
import { ACTION_CARD_LOCAL_ACTION } from "./config_action_contract";
import type { ConfigCodecFeature } from "./config_codec";
import type { EntityStateFeature } from "./entity_state";
import type { ControlsShellFeature } from "./controls_shell";
import type { ApplicationApiFeature } from "./api";
import type { GridFeature } from "./grid";
import type { NativePageTransfersFeature } from "./native_page_transfers";
export interface PreviewClipboardDependencies {
    readonly nativeTransfers?: NativePageTransfersFeature;
    readonly clockBar: Pick<ClockBarFeature, "layout" | "saveLayout" | "availableTypes">;
    readonly configPersistence: ConfigPersistenceFeature;
    readonly document: Document;
    readonly layout: ApplicationLayoutState;
    readonly cards: CardRegistry;
    readonly imageOptions: ConfigImageOptionsFeature;
    readonly sensorOptions: ConfigSensorOptionsFeature;
    readonly codec: ConfigCodecFeature;
    readonly entityState: Pick<EntityStateFeature, "entityName">;
    readonly shell: Pick<ControlsShellFeature, "isConfigLocked" | "showBanner" | "createActionButton">;
    readonly requestApi: Pick<ApplicationApiFeature, "postText">;
    readonly grid: Pick<GridFeature, "ctx" | "serializeGrid">;
    readonly preview: Pick<PreviewRenderFeature, "configDisabled" | "registryValue" | "render">;
    readonly placement: Pick<PreviewGridPlacementFeature, "findDuplicatePlacement" | "placeOrderedGridEntries" | "placeSlotAt">;
    readonly deleteSlot: (slot: number) => void;
    readonly deleteButtons: (slots: number[]) => void;
    readonly emptyButtonConfig: () => any;
}
export interface PreviewClipboardFeature {
    buildEntry(slot?: any): any;
    copySlot(slot?: any): void;
    copyButtons(slots?: any): void;
    entriesFromTransfer(envelope?: any, targetIsSubpage?: any): any;
    cutSlot(slot?: any): void;
    cutButtons(slots?: any): void;
    showCopyCode(slots?: any): void;
    showPasteCode(position?: any, targetIsSubpage?: any): void;
    copyClockBarCode(ids: readonly string[]): Promise<void>;
    showPasteClockBarCode(): void;
    pasteButton(position?: any): void;
    pasteSubpageButton(position?: any): void;
}

export function createPreviewClipboardFeature(
    dependencies: PreviewClipboardDependencies,
): PreviewClipboardFeature {
    const configPersistence = dependencies.configPersistence;
    const { configDisabled: buttonConfigDisabledForDevice, registryValue: buttonTypeRegistryValue, render: renderPreview } = dependencies.preview;
    const { findDuplicatePlacement, placeOrderedGridEntries, placeSlotAt } = dependencies.placement;
    const { deleteSlot, deleteButtons, emptyButtonConfig } = dependencies;
    const document = dependencies.document;
    const { entityName } = dependencies.entityState;
    const { isConfigLocked, showBanner, createActionButton } = dependencies.shell;
    const { ctx, serializeGrid } = dependencies.grid;
    const {
        imageSlotCapacityMessage,
        imageCardCountInClipboardEntries,
        canAddImageCards,
        showImageCardLimitBanner,
    } = dependencies.imageOptions;
    const { sensorCardLocalSource: SENSOR_CARD_LOCAL_SENSOR } = dependencies.sensorOptions;
    const {
        normalizeButtonConfig,
        normalizeCardSizeForConfig,
        serializeButtonConfig,
        parseBackOrderToken,
        parseSubpageConfig,
        serializeSubpageConfig,
        getSubpage,
        buildSubpageGrid,
        serializeSubpageGrid,
        saveSubpageConfig,
    } = dependencies.codec;
    // ── Preview Clipboard ─────────────────────────────────────────────
    // ── Cut / Paste ────────────────────────────────────────────────────────
    function buildClipboardEntry(this: any, slot?: any) {
        if (slot < 1)
            return null;
        var c: any = ctx();
        var src: any = c.buttons[slot - 1];
        var subpageConfig: any = null;
        if (!c.isSub && src.type === "subpage" && state.subpages[slot]) {
            subpageConfig = serializeSubpageConfig(state.subpages[slot]);
        }
        return createClipboardEntry(src, c.sizes[slot] || 1, subpageConfig);
    }
    function copySlot(this: any, slot?: any) {
        if (dependencies.nativeTransfers?.available()) { void dependencies.nativeTransfers.copy([Number(slot)]); return; }
        var entry: any = buildClipboardEntry(slot);
        if (!entry)
            return;
        state.clipboard = { buttons: [entry] };
    }
    function copyButtons(this: any, slots?: any) {
        if (dependencies.nativeTransfers?.available()) { void dependencies.nativeTransfers.copy(slots.map(Number)); return; }
        var entries: any = [];
        slots.forEach(function (this: any, slot?: any) {
            var entry: any = buildClipboardEntry(slot);
            if (entry)
                entries.push(entry);
        });
        if (!entries.length)
            return;
        state.clipboard = { buttons: entries };
    }
    function cardTransferError(message: any) {
        var err: any = new Error(message);
        err.cardTransferMessage = message;
        return err;
    }
    function cardTransferEntryFromClipboard(entry: any) {
        var transfer: any = {
            entity: entry.entity || "",
            label: entry.label || "",
            icon: entry.icon || "Auto",
            icon_on: entry.icon_on || "Auto",
            sensor: entry.sensor || "",
            unit: entry.unit || "",
            type: entry.type || "",
            precision: entry.precision || "",
            options: entry.options || "",
            size: entry.size || 1,
        };
        if (entry.pageTree) transfer.page_tree = entry.pageTree;
        else if (entry.subpageConfig) {
            transfer.subpage = EspControlModel.structuredSubpageFromParsed(parseSubpageConfig(entry.subpageConfig));
        }
        return transfer;
    }
    async function cardTransferCodeForSlots(slots: any) {
        var entries: any = [];
        if (dependencies.nativeTransfers?.available()) {
            const captured = await dependencies.nativeTransfers.capture(slots.map(Number));
            if (!captured) throw cardTransferError("Could not read the saved cards. Try copying again.");
            entries = captured.entries.map(entry => cardTransferEntryFromClipboard({ ...entry.button, size: entry.size,
                pageTree: entry.subtree, subpageConfig: null }));
        }
        else {
            slots.forEach(function (slot: any) {
                var entry: any = buildClipboardEntry(slot);
                if (entry)
                    entries.push(cardTransferEntryFromClipboard(entry));
            });
        }
        return EspControlModel.createCardTransferCode({
            device: dependencies.layout.deviceId,
            firmware: String(state.firmwareVersion || ""),
        }, entries);
    }
    function cardTransferTypeLabel(type: any) {
        return type ? type.replace(/_/g, " ") : "switch";
    }
    function validateCardTransferButton(button: any, inSubpage: any, warnings: any) {
        var normalized: any = normalizeButtonConfig(EspControlModel.cloneCardConfig(button));
        var type: any = normalized.type || "";
        var typeDef: any = dependencies.cards.definitions[type];
        if (!typeDef) {
            throw cardTransferError("This controller does not support the " +
                cardTransferTypeLabel(type) + " card type.");
        }
        if (buttonConfigDisabledForDevice(normalized)) {
            throw cardTransferError("This controller does not support the " +
                cardTransferTypeLabel(type) + " card type.");
        }
        if (inSubpage && type === "subpage" && !dependencies.nativeTransfers?.available()) {
            throw cardTransferError("Subpage cards cannot be placed inside another subpage.");
        }
        if (inSubpage && !buttonTypeRegistryValue(typeDef, "allowInSubpage", false)) {
            throw cardTransferError("The " + cardTransferTypeLabel(type) +
                " card type cannot be placed inside a subpage.");
        }
        if (type === "internal" || type === "gpio_relay" ||
            (type === "action" && normalized.sensor === ACTION_CARD_LOCAL_ACTION) ||
            (type === "sensor" && normalized.sensor === SENSOR_CARD_LOCAL_SENSOR)) {
            warnings.local = true;
        }
        return normalized;
    }
    function prepareTransferredSubpage(parsed: any) {
        var orderedSlots: any = [];
        var layoutSlots: any = [];
        var requestedSizes: any = {};
        var seen: any = {};
        var hasBack: any = false;
        (parsed.order || []).forEach(function (item: any) {
            var token: any = parseBackOrderToken(item).token;
            if (!token) {
                layoutSlots.push(0);
                return;
            }
            if (EspControlModel.isBackOrderToken(token)) {
                if (!hasBack) {
                    orderedSlots.push(-2);
                    layoutSlots.push(-2);
                }
                else {
                    layoutSlots.push(0);
                }
                hasBack = true;
                requestedSizes[-2] = sizeFromToken(token.charAt(1));
                return;
            }
            var slot: any = parseInt(token, 10);
            if (!slot || slot > parsed.buttons.length || seen[slot]) {
                layoutSlots.push(0);
                return;
            }
            seen[slot] = true;
            orderedSlots.push(slot);
            layoutSlots.push(slot);
            requestedSizes[slot] = sizeFromToken(token.charAt(token.length - 1));
        });
        if (!hasBack) {
            orderedSlots.unshift(-2);
            layoutSlots.unshift(-2);
            requestedSizes[-2] = 1;
        }
        if (orderedSlots.length > dependencies.layout.previewSlots) {
            throw cardTransferError("A copied subpage has more cards than this controller can display.");
        }
        var targetSizes: any = {};
        for (var requestedSlot in requestedSizes) {
            var requestedSlotNumber: any = parseInt(requestedSlot, 10);
            var requestedButton: any = requestedSlotNumber > 0
                ? parsed.buttons[requestedSlotNumber - 1]
                : {};
            targetSizes[requestedSlot] = normalizeCardSizeForConfig(requestedButton, requestedSizes[requestedSlot]);
        }
        var placementOrder: any = layoutSlots.length <= dependencies.layout.previewSlots ? layoutSlots : orderedSlots;
        var targetGrid: any = placeOrderedGridEntries(placementOrder, targetSizes, dependencies.layout.previewSlots);
        var placed: any = {};
        targetGrid.forEach(function (slot: any) {
            if (slot > 0 || slot === -2)
                placed[slot] = true;
        });
        for (var orderedIndex: any = 0; orderedIndex < orderedSlots.length; orderedIndex++) {
            if (!placed[orderedSlots[orderedIndex]]) {
                throw cardTransferError("A copied subpage does not fit on this controller.");
            }
        }
        var slotMap: any = {};
        var buttons: any = [];
        var nextSlot: any = 1;
        orderedSlots.forEach(function (oldSlot: any) {
            if (oldSlot < 1)
                return;
            slotMap[oldSlot] = nextSlot++;
            buttons.push(parsed.buttons[oldSlot - 1]);
        });
        var grid: any = targetGrid.map(function (oldSlot: any) {
            return oldSlot > 0 ? slotMap[oldSlot] : oldSlot;
        });
        var sizes: any = {};
        if (targetSizes[-2] > 1)
            sizes[-2] = targetSizes[-2];
        for (var oldKey in slotMap) {
            if (targetSizes[oldKey] > 1)
                sizes[slotMap[oldKey]] = targetSizes[oldKey];
        }
        var resized: any = false;
        for (var requestedKey in requestedSizes) {
            if ((requestedSizes[requestedKey] || 1) !== (targetSizes[requestedKey] || 1))
                resized = true;
        }
        var subpage: any = {
            order: [],
            buttons: buttons,
            grid: grid,
            sizes: sizes,
            backLabel: parsed.backLabel || "Back",
            backColor: parsed.backColor || "",
        };
        subpage.order = serializeSubpageGrid(subpage);
        return { subpage: subpage, resized: resized };
    }
    function clipboardEntriesFromCardTransfer(envelope: any, targetIsSubpage: any) {
        if (envelope.version > 1 && !dependencies.nativeTransfers?.available())
            throw cardTransferError("This card code requires firmware with nested-page support.");
        var entries: any = [];
        var warnings: any = { local: false, cardResized: false, subpageResized: false };
        envelope.cards.forEach(function (transfer: any) {
            var button: any = validateCardTransferButton(transfer, targetIsSubpage, warnings);
            var requestedSize: any = transfer.size || 1;
            var normalizedSize: any = normalizeCardSizeForConfig(button, requestedSize);
            if (normalizedSize !== requestedSize)
                warnings.cardResized = true;
            var entry: any = {
                entity: button.entity,
                label: button.label,
                icon: button.icon,
                icon_on: button.icon_on,
                sensor: button.sensor,
                unit: button.unit,
                type: button.type || "",
                precision: button.precision || "",
                options: button.options || "",
                size: normalizedSize,
                subpageConfig: null,
            };
            if (transfer.page_tree) {
                entry.pageTree = transfer.page_tree;
                entry.subpageConfig = transfer.page_tree.configuration;
            }
            if (transfer.subpage) {
                if (targetIsSubpage && !dependencies.nativeTransfers?.available()) {
                    throw cardTransferError("Subpage cards can only be pasted onto the home screen.");
                }
                var parsed: any = EspControlModel.parseStructuredSubpageConfig(transfer.subpage);
                parsed.buttons = parsed.buttons.map(function (subpageButton: any) {
                    return validateCardTransferButton(subpageButton, true, warnings);
                });
                var prepared: any = prepareTransferredSubpage(parsed);
                entry.subpageConfig = serializeSubpageConfig(prepared.subpage);
                if (prepared.resized)
                    warnings.subpageResized = true;
            }
            entries.push(entry);
        });
        return { entries: entries, warnings: warnings };
    }
    function cutSlot(this: any, slot?: any) {
        if (isConfigLocked())
            return;
        if (slot < 1)
            return;
        if (dependencies.nativeTransfers?.available()) { void dependencies.nativeTransfers.copy([Number(slot)], true); return; }
        copySlot(slot);
        if (state.clipboard) state.clipboard.cut = true;
        deleteSlot(slot);
    }
    function cutButtons(this: any, slots?: any) {
        if (isConfigLocked())
            return;
        var cardSlots: any = slots.filter(function (this: any, slot?: any) { return slot > 0; });
        if (!cardSlots.length)
            return;
        if (dependencies.nativeTransfers?.available()) { void dependencies.nativeTransfers.copy(cardSlots.map(Number), true); return; }
        copyButtons(cardSlots);
        if (state.clipboard) state.clipboard.cut = true;
        deleteButtons(cardSlots);
    }
    function cloneSizeMap(sizes: any) {
        var out: any = {};
        for (var key in sizes || {})
            out[key] = sizes[key];
        return out;
    }
    function clipboardButtonConfig(entry: any) {
        return normalizeButtonConfig(EspControlModel.cloneCardConfig(entry));
    }
    function firstUnusedClipboardSlot(grid: any, maxSlots: any) {
        var used: any = {};
        grid.forEach(function (slot: any) {
            if (slot > 0)
                used[slot] = true;
        });
        for (var slot: any = 1; slot <= maxSlots; slot++) {
            if (!used[slot])
                return slot;
        }
        return -1;
    }
    function clipboardSubpageFits(sp: any) {
        var serialized: any = serializeSubpageConfig(sp);
        return configPersistence.subpageConfigFits(serialized);
    }
    function planMainClipboardPaste(entries: any, pos: any) {
        var nextGrid: any = state.grid.slice();
        var nextSizes: any = cloneSizeMap(state.sizes);
        var nextButtons: any = state.buttons.map(function (button: any) {
            return EspControlModel.cloneCardConfig(button);
        });
        var nextSubpages: any = {};
        for (var existingKey in state.subpages)
            nextSubpages[existingKey] = state.subpages[existingKey];
        var slots: any = [];
        var resized: any = 0;
        for (var i: any = 0; i < entries.length; i++) {
            var newSlot: any = firstUnusedClipboardSlot(nextGrid, dependencies.layout.previewSlots);
            if (newSlot < 0)
                return { error: "There is not enough room to paste every card." };
            var entry: any = entries[i];
            var requestedSize: any = entry.size || 1;
            var placement: any = findDuplicatePlacement(nextGrid, pos, requestedSize, dependencies.layout.previewSlots);
            if (placement.pos < 0)
                return { error: "There is not enough room to paste every card." };
            if (placement.size !== requestedSize)
                resized++;
            var buttonConfig: any = clipboardButtonConfig(entry);
            if (new TextEncoder().encode(serializeButtonConfig(buttonConfig)).length > configPersistence.buttonConfigByteLimit()) {
                return { error: "A copied card's settings are too large for this controller." };
            }
            nextButtons[newSlot - 1] = buttonConfig;
            if (placement.size === 1)
                delete nextSizes[newSlot];
            else
                nextSizes[newSlot] = placement.size;
            placeSlotAt(nextGrid, newSlot, placement.pos, placement.size);
            if (entry.subpageConfig) {
                var subpage: any = parseSubpageConfig(entry.subpageConfig);
                subpage.sizes = {};
                buildSubpageGrid(subpage);
                const powerError = powerGridLayoutError(subpage.buttons, subpage.grid, subpage.sizes,
                    dependencies.layout.previewSlots, dependencies.layout.gridCols);
                if (powerError) return { error: powerError };
                if (!clipboardSubpageFits(subpage)) {
                    return { error: "A copied subpage is too large for this controller." };
                }
                nextSubpages[newSlot] = subpage;
            }
            else {
                delete nextSubpages[newSlot];
            }
            slots.push(newSlot);
        }
        return {
            grid: nextGrid,
            sizes: nextSizes,
            buttons: nextButtons,
            subpages: nextSubpages,
            slots: slots,
            resized: resized,
        };
    }
    function cloneSubpageForClipboard(sp: any) {
        return {
            order: (sp.order || []).slice(),
            buttons: (sp.buttons || []).map(function (button: any) {
                return EspControlModel.cloneCardConfig(button);
            }),
            grid: (sp.grid || []).slice(),
            sizes: cloneSizeMap(sp.sizes),
            backLabel: sp.backLabel || "Back",
            backColor: sp.backColor || "",
        };
    }
    function planSubpageClipboardPaste(entries: any, pos: any) {
        var homeSlot: any = state.editingSubpage;
        var subpage: any = cloneSubpageForClipboard(getSubpage(homeSlot));
        var slots: any = [];
        var resized: any = 0;
        for (var i: any = 0; i < entries.length; i++) {
            var entry: any = entries[i];
            var typeDef: any = dependencies.cards.definitions[entry.type || ""];
            if (entry.subpageConfig || entry.type === "subpage") {
                return { error: "Subpage cards can only be pasted onto the home screen." };
            }
            if (!typeDef || !buttonTypeRegistryValue(typeDef, "allowInSubpage", false)) {
                return { error: "The " + cardTransferTypeLabel(entry.type || "") +
                        " card type cannot be placed inside a subpage." };
            }
            var newSlot: any = firstUnusedClipboardSlot(subpage.grid, dependencies.layout.previewSlots);
            if (newSlot < 0)
                return { error: "There is not enough room to paste every card." };
            var requestedSize: any = entry.size || 1;
            var placement: any = findDuplicatePlacement(subpage.grid, pos, requestedSize, dependencies.layout.previewSlots);
            if (placement.pos < 0)
                return { error: "There is not enough room to paste every card." };
            if (placement.size !== requestedSize)
                resized++;
            while (subpage.buttons.length < newSlot)
                subpage.buttons.push(emptyButtonConfig());
            subpage.buttons[newSlot - 1] = clipboardButtonConfig(entry);
            if (placement.size === 1)
                delete subpage.sizes[newSlot];
            else
                subpage.sizes[newSlot] = placement.size;
            placeSlotAt(subpage.grid, newSlot, placement.pos, placement.size);
            slots.push(newSlot);
        }
        subpage.order = serializeSubpageGrid(subpage);
        if (!clipboardSubpageFits(subpage)) {
            return { error: "The updated subpage is too large to save on this controller." };
        }
        return { subpage: subpage, slots: slots, resized: resized };
    }
    async function performClipboardPaste(entries: any, pos: any, targetIsSubpage: any, move = false) {
        if (isConfigLocked())
            return { ok: false, error: "Configuration is locked." };
        if (!entries || !entries.length)
            return { ok: false, error: "No copied cards are available." };
        if (dependencies.nativeTransfers?.available()) {
            const target = targetIsSubpage ? state.editingSubpage ?? 0 : 0;
            const prepared = entries.map((entry: any) => ({ button: clipboardButtonConfig(entry), size: entry.size || 1,
                subtree: entry.pageTree ?? (entry.subpageConfig === null ? null : { configuration: entry.subpageConfig, children: {} }) }));
            const result = await dependencies.nativeTransfers.paste(Number(pos), target, prepared);
            return { ...result, count: result.ok ? entries.length : 0,
                error: result.ok ? "" : "The cards could not be pasted. Check the saved pages before trying again." };
        }
        if (!move) entries = entries.map((entry: any) => ({
            ...rekeyTriggerCard(entry),
            subpageConfig: entry.subpageConfig ? rekeySubpageTriggers(entry.subpageConfig) : null,
        }));
        if (!canAddImageCards(imageCardCountInClipboardEntries(entries))) {
            showImageCardLimitBanner();
            return { ok: false, error: imageSlotCapacityMessage() };
        }
        var plan: any = targetIsSubpage
            ? planSubpageClipboardPaste(entries, pos)
            : planMainClipboardPaste(entries, pos);
        if (plan.error) {
            showBanner(plan.error, "error");
            return { ok: false, error: plan.error };
        }
        // Check staged placements before touching local state or sending any
        // writes. The generic planner may downgrade copied cards to Single.
        const placed = targetIsSubpage ? plan.subpage : plan;
        for (const slot of plan.slots) {
            const error = powerPlacementError(placed.buttons[slot - 1], placed.sizes[slot] || 1,
                placed.grid.indexOf(slot), placed.grid, placed.sizes, slot,
                dependencies.layout.previewSlots, dependencies.layout.gridCols);
            if (error) { showBanner(error, "error"); return { ok: false, error }; }
        }
        if (targetIsSubpage) {
            var homeSlot: any = state.editingSubpage;
            state.subpages[homeSlot] = plan.subpage;
            saveSubpageConfig(homeSlot);
            state.subpageSelectedSlots = [];
        }
        else {
            state.grid = plan.grid;
            state.sizes = plan.sizes;
            state.buttons = plan.buttons;
            state.subpages = plan.subpages;
            for (var i: any = 0; i < plan.slots.length; i++) {
                configPersistence.saveButtonConfig(plan.slots[i]);
                configPersistence.saveSubpageEntity(plan.slots[i]);
            }
            dependencies.requestApi.postText(entityName("button_order"), serializeGrid(state.grid));
            state.selectedSlots = [];
        }
        renderPreview();
        return { ok: true, count: plan.slots.length, resized: plan.resized };
    }
    async function pasteButton(this: any, pos?: any) {
        if (!state.clipboard)
            return;
        if (dependencies.nativeTransfers?.available()) return dependencies.nativeTransfers.paste(Number(pos), 0);
        if (state.clipboard.native) { showBanner("These copied pages require firmware with nested-page support.", "error"); return; }
        var result: any = await performClipboardPaste(state.clipboard.buttons, pos, false, state.clipboard.cut);
        if (!result.ok)
            return result;
        state.clipboard = null;
        if (result.resized)
            showBanner("Cards pasted. Some were resized to fit.", "warning");
        return result;
    }
    async function pasteSubpageButton(this: any, pos?: any) {
        if (!state.clipboard)
            return;
        if (dependencies.nativeTransfers?.available()) return dependencies.nativeTransfers.paste(Number(pos), state.editingSubpage ?? 0);
        if (state.clipboard.native) { showBanner("These copied pages require firmware with nested-page support.", "error"); return; }
        var result: any = await performClipboardPaste(state.clipboard.buttons, pos, true, state.clipboard.cut);
        if (!result.ok)
            return result;
        state.clipboard = null;
        if (result.resized)
            showBanner("Cards pasted. Some were resized to fit.", "warning");
        return result;
    }
    var cardTransferOverlay: any = null;
    var cardTransferPreviousFocus: any = null;
    var cardTransferKeyHandler: any = null;
    var cardTransferDialogCounter: any = 0;
    function closeCardTransferDialog() {
        if (!cardTransferOverlay)
            return;
        if (cardTransferKeyHandler)
            document.removeEventListener("keydown", cardTransferKeyHandler);
        cardTransferOverlay.remove();
        cardTransferOverlay = null;
        cardTransferKeyHandler = null;
        if (cardTransferPreviousFocus && cardTransferPreviousFocus.focus)
            cardTransferPreviousFocus.focus();
        cardTransferPreviousFocus = null;
    }
    function createCardTransferDialog(title: any) {
        closeCardTransferDialog();
        cardTransferPreviousFocus = document.activeElement;
        var overlay: any = document.createElement("div");
        overlay.className = "sp-transfer-overlay";
        var dialog: any = document.createElement("div");
        dialog.className = "sp-transfer-dialog";
        dialog.setAttribute("role", "dialog");
        dialog.setAttribute("aria-modal", "true");
        var titleId: any = "sp-transfer-title-" + (++cardTransferDialogCounter);
        dialog.setAttribute("aria-labelledby", titleId);
        var heading: any = document.createElement("h2");
        heading.id = titleId;
        heading.textContent = title;
        dialog.appendChild(heading);
        var close: any = document.createElement("button");
        close.type = "button";
        close.className = "sp-transfer-close";
        close.innerHTML = '<svg class="sp-transfer-close-icon" viewBox="0 0 24 24" aria-hidden="true" focusable="false">' +
            '<path d="M19 6.41 17.59 5 12 10.59 6.41 5 5 6.41 10.59 12 5 17.59 6.41 19 12 13.41 17.59 19 19 17.59 13.41 12z"></path>' +
            '</svg>';
        close.setAttribute("aria-label", "Close");
        close.addEventListener("click", closeCardTransferDialog);
        dialog.appendChild(close);
        overlay.appendChild(dialog);
        overlay.addEventListener("mousedown", function (event: any) {
            if (event.target === overlay)
                closeCardTransferDialog();
        });
        cardTransferKeyHandler = function (event: any) {
            if (event.key === "Escape")
                closeCardTransferDialog();
        };
        document.addEventListener("keydown", cardTransferKeyHandler);
        document.body.appendChild(overlay);
        cardTransferOverlay = overlay;
        return dialog;
    }
    async function showCopyCardCode(slots: any) {
        var code: string;
        try {
            code = await cardTransferCodeForSlots(slots);
        }
        catch (error: any) {
            showBanner(error.cardTransferMessage || error.message || "Could not create card code.", "error");
            return;
        }
        const copied = await copyText(document, code);
        showBanner(copied ? "Card code copied to clipboard." : "Could not copy card code. Check your browser clipboard permissions and try again.",
            copied ? "success" : "error");
    }
    function showPasteTransferDialog(title: string, label: string, onPaste: (code: string) => Promise<void>) {
        const dialog = createCardTransferDialog(title);
        const intro = document.createElement("p");
        intro.textContent = "Paste the code below. Nothing is changed until you choose Paste.";
        dialog.appendChild(intro);
        const textarea = document.createElement("textarea");
        textarea.className = "sp-input sp-textarea sp-transfer-code";
        textarea.placeholder = "Paste the code here";
        textarea.setAttribute("aria-label", label);
        dialog.appendChild(textarea);
        const errorText = document.createElement("div");
        errorText.className = "sp-transfer-error";
        errorText.setAttribute("aria-live", "assertive");
        dialog.appendChild(errorText);
        const actions = document.createElement("div");
        actions.className = "sp-transfer-actions sp-btn-row";
        const cancel = createActionButton("sp-action-btn sp-cancel-btn", "Cancel");
        cancel.addEventListener("click", closeCardTransferDialog);
        actions.appendChild(cancel);
        const paste = createActionButton("sp-action-btn sp-save-btn", "Paste") as HTMLButtonElement;
        paste.addEventListener("click", async () => {
            errorText.textContent = "";
            paste.disabled = true;
            try {
                await onPaste(textarea.value);
                if (dialog.isConnected) closeCardTransferDialog();
            } catch (error: any) {
                errorText.textContent = error.cardTransferMessage || error.message || "Invalid configuration code.";
            } finally {
                paste.disabled = false;
            }
        });
        actions.appendChild(paste);
        dialog.appendChild(actions);
        textarea.addEventListener("input", () => { errorText.textContent = ""; });
        textarea.focus();
    }
    function showPasteCardCode(pos: any, targetIsSubpage: any) {
        const targetPage = targetIsSubpage ? state.editingSubpage : null;
        showPasteTransferDialog("Paste Code", "Card transfer code", async code => {
            if (state.editingSubpage !== targetPage) throw cardTransferError("The destination page changed. Open Paste Code again.");
            const envelope = EspControlModel.parseCardTransferCode(code);
            const converted = clipboardEntriesFromCardTransfer(envelope, targetIsSubpage);
            const result = await performClipboardPaste(converted.entries, pos, targetIsSubpage);
            if (!result.ok) throw cardTransferError(result.error || "The cards could not be pasted.");
            let message = result.count === 1 ? "Card pasted." : result.count + " cards pasted.";
            if (result.resized || converted.warnings.cardResized) message += " Some were resized to fit.";
            if (converted.warnings.local) message += " Review local device references on this controller.";
            if (converted.warnings.subpageResized) message += " A subpage layout was resized to fit.";
            const warning = result.resized || converted.warnings.cardResized || converted.warnings.local || converted.warnings.subpageResized;
            showBanner(message, warning ? "warning" : "success");
        });
    }
    async function copyClockBarCode(ids: readonly string[]) {
        const items = dependencies.clockBar.layout().items.filter(item => ids.includes(item.id));
        if (!items.length) return;
        const copied = await copyText(document, JSON.stringify({ version: 1, items }));
        showBanner(copied ? "Clock bar code copied to clipboard." :
            "Could not copy clock bar code. Check your browser clipboard permissions and try again.", copied ? "success" : "error");
    }
    function showPasteClockBarCode() {
        showPasteTransferDialog("Paste Config", "Clock bar configuration code", async code => {
            if (isConfigLocked() || !state.clockBarLayoutSupported || state.clockBarLayoutSaving)
                throw new Error("The clock bar cannot be edited right now.");
            let incoming;
            try {
                incoming = parseClockBarLayout(code.trim());
            } catch {
                throw new Error("Invalid clock bar configuration code.");
            }
            if (!incoming?.items.length) throw new Error("The code contains no clock bar elements.");
            const items = [...dependencies.clockBar.layout().items];
            if (items.length + incoming.items.length > CLOCK_BAR_MAX_ITEMS)
                throw new Error("A clock bar supports up to 12 elements.");
            const availableTypes = dependencies.clockBar.availableTypes();
            for (const item of incoming.items) {
                if (!availableTypes.includes(item.type))
                    throw new Error("The code contains an element this device does not support.");
                const { id } = createClockBarElement(item.type, item.group, items);
                items.push({ ...item, id });
            }
            if (!await dependencies.clockBar.saveLayout({ version: 1, items }))
                throw new Error("The clock bar elements could not be pasted. Try again.");
            const message = incoming.items.length === 1 ? "Clock bar element pasted." : incoming.items.length + " clock bar elements pasted.";
            const hasLocalSensor = incoming.items.some(item => item.source === "local");
            showBanner(hasLocalSensor ? message + " Review local device references on this controller." : message,
                hasLocalSensor ? "warning" : "success");
        });
    }
    return {
        buildEntry: buildClipboardEntry,
        copySlot,
        copyButtons,
        entriesFromTransfer: clipboardEntriesFromCardTransfer,
        cutSlot,
        cutButtons,
        showCopyCode: showCopyCardCode,
        showPasteCode: showPasteCardCode,
        copyClockBarCode,
        showPasteClockBarCode,
        pasteButton,
        pasteSubpageButton,
    };
}
