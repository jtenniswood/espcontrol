import { copyText } from "./clipboard_text";
import { messageAction, newTapKey, supportsMessage, tapKey, withTapKey } from "../model/card_identity";
import { additionalSupportingMode, additionalSupportingModes, renderAdditionalSupportingInformation, withSupportingMode } from "./card_supporting_information";
import { state } from "../state/app_instance";
import { subpageKind } from "./config_subpage_options";
import { actionCardSupportsConditionalColours } from "./config_action_contract";
import * as EspControlModel from "../model";
import { configOptionValue, setConfigOptionValue, setCardColor, cardActiveColorMode, cardActiveColor, setCardActiveColor, withoutCardColorOptions } from "../model/config_primitives";
import {
    decodeSensorColorRules, encodeSensorColorRules, extendedSensorColorCondition, firstSensorColorRule, SENSOR_COLOR_RULES_OPTION,
    SENSOR_THRESHOLD_COLORS_OPTION, sensorColorRulesSupported, sensorThresholdColorsSupported,
    sensorThresholdNumber, sensorThresholdRules, validSensorColorEntity, validSensorColorRule,
} from "../model/sensor_threshold_colors";
import { LOCAL_SENSOR_SOURCE } from "../features/sensor_card_mode_controller";
import { createColorSwatches } from "../components/color_swatches";
import { createSensorColorRulesEditor, createSensorColorTest } from "../components/sensor_color_rules_editor";
import { defaultCardBackgroundColor } from "../state/preview_theme";
import { applySpans, CARD_SIZE_SINGLE, clearSpans } from "../model/grid";
import { createTypePickerOption, escHtml, iconSlug, mdiIcon, textSpan } from "./ui_primitives";
import type { CardPickerOption } from "../features/preview";
import type { CardEditorDraftController } from "../features/card_editor_draft_controller";
import type { CardEditorValidationController } from "../features/card_editor_validation_controller";
import type { CardEditorSaveController } from "../features/card_editor_save_controller";
import type { ConfigPersistenceFeature } from "./config_post_api";
import type { CardRegistry } from "./card_registry";
import { isWeatherRadarCard, type ConfigImageOptionsFeature } from "./config_image_options";
import type { ConfigConfirmationOptionsFeature } from "./config_confirmation_options";
import type { ConfigCodecFeature } from "./config_codec";
import type { ApplicationLayoutState } from "./application_context";
import type { UiRuntimeState } from "./state";
import type { EntityPickerOptions, EntityStateFeature } from "./entity_state";
import type { ControlsShellFeature } from "./controls_shell";
import type { ApplicationApiFeature } from "./api";
import type { GridFeature } from "./grid";
import type { ButtonSettingsIconPickerFeature } from "./button_settings_icon_picker";
import type { ButtonSettingsSelectionFeature } from "./button_settings_selection";
import type { PreviewRenderFeature } from "./preview_render";
import type { PreviewInteractionsFeature } from "./preview_interactions";
import type { ControlsFieldsFeature } from "./controls_fields";

export function entityMatchesDomains(entityId?: any, domains?: any): boolean {
    var value: any = String(entityId || "").trim();
    var dot: any = value.indexOf(".");
    return dot > 0 && !!domains && domains.indexOf(value.slice(0, dot)) >= 0;
}

export interface ButtonSettingsFeature {
    openCardSettings(...args: any[]): any;
    renderBackButtonSettings(...args: any[]): any;
    render(...args: any[]): any;
}

export function createButtonSettingsFeature(
    cardEditorDraftController: CardEditorDraftController,
    cardEditorValidationController: CardEditorValidationController,
    cardEditorSaveController: CardEditorSaveController,
    configPersistence: ConfigPersistenceFeature,
    cardRegistry: CardRegistry,
    imageOptions: ConfigImageOptionsFeature,
    confirmationOptions: ConfigConfirmationOptionsFeature,
    codec: ConfigCodecFeature,
    layout: ApplicationLayoutState,
    runtime: UiRuntimeState,
    entityState: Pick<EntityStateFeature, "entityName" | "entityInput" | "entityValue">,
    shell: Pick<ControlsShellFeature, "isConfigLocked" | "createActionButton" | "showBanner">,
    requestApi: Pick<ApplicationApiFeature, "postText">,
    grid: Pick<GridFeature, "ctx" | "serializeGrid">,
    iconPicker: ButtonSettingsIconPickerFeature,
    selection: Pick<ButtonSettingsSelectionFeature, "closeSettings" | "hideSettingsOverlay">,
    preview: Pick<PreviewRenderFeature, "defaultTypeForPicker" | "pickerOptions" | "registryValue" | "render" | "renderDraft">,
    interactions: Pick<PreviewInteractionsFeature, "deleteSlot" | "emptyButtonConfig">,
    fields: ControlsFieldsFeature,
    panelHostname: () => string | undefined,
    messageSupport: () => boolean,
    previewSupport: () => boolean,
    panelFetch: typeof fetch,
): ButtonSettingsFeature {
    const { entityName, entityInput, entityValue } = entityState;
    const { isConfigLocked, createActionButton, showBanner } = shell;
    const els = runtime.els;
    const { ctx, serializeGrid } = grid;
    const { closeSettings, hideSettingsOverlay } = selection;
    const { defaultTypeForPicker: defaultButtonTypeForPicker, pickerOptions: buttonTypePickerOptionList, registryValue: buttonTypeRegistryValue, render: renderPreview } = preview;
    const { deleteSlot, emptyButtonConfig } = interactions;
    const {
        applyCardMetadataFields, condField, disclosureSection, fieldLabel, fieldWithControl,
        groupCardSettingsFields, markCardPrimaryField, renderBasicCardFields,
        renderCardActiveColorToggle, renderCardEntityField, renderCardIconPair,
        renderCardIconPicker, renderCardLargeNumbersToggle, renderCardModeSelector,
        renderCardNumberField, renderCardOptionToggle, renderCardSegmentControl,
        renderCardTextField, segmentControl, selectField, syncCardLargeNumbersToggle,
        textInput, toggleRow,
    } = fields;
    const {
        imageSlotCapacity,
        imageCardCountWithCandidate,
        showImageCardLimitBanner,
    } = imageOptions;
    const { cardOnPattern, setCardOnPattern } = confirmationOptions;
    const {
        normalizeButtonConfig,
        normalizeCardSizeForConfig,
        serializeButtonConfig,
        getSubpage,
        saveSubpageConfig,
    } = codec;
    // ── Button settings panel (unified) ────────────────────────────────────
    function openCardSettings(this: any, slot?: any) {
        if (isConfigLocked())
            return;
        var c: any = ctx();
        if ((slot > 0 || (slot === -2 && c.isSub)) && c.selected.indexOf(slot) === -1) {
            c.setSelected([slot]);
            c.setLastClicked(slot);
            renderPreview();
        }
        renderButtonSettings(true);
    }
    function renderColourSettings(panel: HTMLElement, idPrefix: string, value: () => string, onChange: (hex: string) => void, onReset?: () => void, title = "Custom Colours") {
        var cardAppearance: any = disclosureSection(title, idPrefix + "card-colours", false);
        var cardColorEditor: any = document.createElement("div");
        cardColorEditor.className = "sp-card-color-editor";
        function saveCardColor(this: any, hex?: any) {
            onChange(hex);
            presetGrid._syncColor();
        }
        var presetGrid = createColorSwatches(value,
            saveCardColor, "Card colour presets");
        els.cardColorPresets = presetGrid;
        cardColorEditor.appendChild(presetGrid);
        var resetCardColors: any = createActionButton("sp-icon-button sp-card-header-action", "", "restore", "Reset colours to defaults");
        resetCardColors.title = "Reset colours";
        resetCardColors.addEventListener("click", function () {
            if (onReset) {
                onReset();
                presetGrid._syncColor();
            } else saveCardColor("");
        });
        var cardColorHeader: any = document.createElement("div");
        cardColorHeader.className = "sp-card-color-header";
        cardAppearance.panel.replaceChild(cardColorHeader, cardAppearance.button);
        cardColorHeader.appendChild(cardAppearance.button);
        cardColorHeader.appendChild(resetCardColors);
        cardAppearance.section.appendChild(cardColorEditor);
        panel.appendChild(cardAppearance.panel);
        return { editor: cardColorEditor, section: cardAppearance.section, reset: resetCardColors };
    }
    function renderBackButtonSettings(this: any, container?: any, c?: any) {
        if (!c.isSub || c.selected[0] !== -2)
            return false;
        if (els.settingsOverlay)
            els.settingsOverlay.classList.add("sp-visible");
        var sp: any = getSubpage(state.editingSubpage);
        var title: any = document.createElement("div");
        title.className = "sp-section-title";
        title.textContent = "Back Button";
        container.appendChild(title);
        var panel: any = document.createElement("div");
        panel.className = "sp-panel";
        var lf: any = document.createElement("div");
        lf.className = "sp-field";
        lf.appendChild(fieldLabel("Label", "sp-sp-inp-back-label"));
        var labelInp: any = textInput("sp-sp-inp-back-label", sp.backLabel || "Back", "Back");
        lf.appendChild(labelInp);
        panel.appendChild(lf);
        function saveBackLabel(this: any) {
            sp.backLabel = labelInp.value || "Back";
            saveSubpageConfig(state.editingSubpage);
            renderPreview();
        }
        labelInp.addEventListener("input", saveBackLabel);
        labelInp.addEventListener("change", saveBackLabel);
        labelInp.addEventListener("blur", saveBackLabel);
        labelInp.addEventListener("keydown", function (this: any, e?: any) {
            if (e.key === "Enter") {
                saveBackLabel();
                this.blur();
            }
        });
        renderColourSettings(panel, "sp-sp-back-", () =>
            sp.backColor || defaultCardBackgroundColor("", state), (hex: string) => {
                sp.backColor = hex;
                saveSubpageConfig(state.editingSubpage);
                renderPreview();
            });
        var doneRow: any = document.createElement("div");
        doneRow.className = "sp-btn-row sp-btn-row--save";
        var doneBtn: any = createActionButton("sp-action-btn sp-save-btn", "Done");
        doneBtn.addEventListener("click", closeSettings);
        doneRow.appendChild(doneBtn);
        panel.appendChild(doneRow);
        container.appendChild(panel);
        return true;
    }
    function renderButtonSettings(this: any, forceOpen?: any) {
        els.cardColorPresets = null;
        var container: any = els.buttonSettings;
        container.innerHTML = "";
        var settingsModal: any = els.settingsOverlay ? els.settingsOverlay.querySelector(".sp-settings-modal") : null;
        if (settingsModal)
            settingsModal.classList.remove("sp-card-chooser-open");
        var c: any = ctx();
        if (isConfigLocked()) {
            hideSettingsOverlay();
            return;
        }
        if (c.selected.length === 0) {
            hideSettingsOverlay();
            return;
        }
        if (c.selected.length > 1) {
            hideSettingsOverlay();
            return;
        }
        if (!forceOpen && !runtime.isSettingsOpen()) {
            hideSettingsOverlay();
            return;
        }
        if (els.settingsOverlay)
            els.settingsOverlay.classList.add("sp-visible");
        if (renderBackButtonSettings(container, c))
            return;
        var slot: any = c.selected[0];
        var bIdx: any = slot - 1;
        var location: any = { slot: slot, homeSlot: state.editingSubpage, isSub: c.isSub };
        var pendingNewDraft: any = cardEditorDraftController.matchesNewDraft(state.settingsDraft, location);
        if (bIdx < 0 || (!pendingNewDraft && bIdx >= c.buttons.length))
            return;
        var liveButton: any = pendingNewDraft ? null : c.buttons[bIdx];
        var draftKey: any = pendingNewDraft ? state.settingsDraft!.key : cardEditorDraftController.keyFor(location);
        function cloneButtonConfig(this: any, src?: any) {
            return EspControlModel.cloneCardConfig(src);
        }
        function copyButtonConfig(this: any, target?: any, src?: any) {
            EspControlModel.copyCardConfig(target, src);
            normalizeButtonConfig(target);
        }
        if (!pendingNewDraft)
            state.settingsDraft = cardEditorDraftController.ensureExistingDraft(state.settingsDraft, location, liveButton);
        var b: any = state.settingsDraft!.button;
        var isNewDraft: any = !!state.settingsDraft!.isNew;
        var title: any = document.createElement("div");
        title.className = "sp-section-title";
        title.textContent = "Settings";
        container.appendChild(title);
        var panel: any = document.createElement("div");
        panel.className = "sp-panel";
        var idPrefix: any = c.isSub ? "sp-sp-inp-" : "sp-inp-";
        var requiredFields: any = [];
        let syncThresholdVisibility: (() => void) | undefined;
        let syncSupportingInformation: (() => void) | undefined;
        let syncConditionalPrecision: (() => void) | undefined;
        const supportingType = b.type;
        const canMessage = messageSupport() && (supportsMessage(b) ||
            (isNewDraft && state.settingsDraft!.typeSelected && !b.type));
        const identity = state.settingsDraft!.cardKey ||= tapKey(b.options) ||
            (canMessage ? newTapKey() : "");
        function retainIdentity() {
            if (identity) b.options = withTapKey(b.options, identity);
        }
        let addedInformation = additionalSupportingMode(b);
        function retainSupportingInformation() {
            if (b.type === supportingType && addedInformation)
                b.options = withSupportingMode(b.options || "", additionalSupportingModes(b), addedInformation);
        }
        function markDraftDirty(this: any) {
            cardEditorDraftController.markDirty(state.settingsDraft, draftKey);
        }
        function saveField(this: any, field?: any, val?: any) {
            retainSupportingInformation();
            markDraftDirty();
            syncSupportingInformation?.();
            if (field === "precision") syncConditionalPrecision?.();
        }
        function fieldContainer(this: any, input?: any) {
            return input && input.closest ? input.closest(".sp-field") : null;
        }
        function clearFieldError(this: any, input?: any) {
            if (!input)
                return;
            input.classList.remove("sp-input-error");
            input.removeAttribute("aria-invalid");
            input.removeAttribute("aria-describedby");
            var field: any = fieldContainer(input);
            if (field)
                field.classList.remove("sp-field-invalid");
            var existing: any = field ? field.querySelector(".sp-field-error") : null;
            if (existing && existing.parentNode)
                existing.parentNode.removeChild(existing);
        }
        function showFieldError(this: any, input?: any, message?: any) {
            if (!input)
                return;
            var field: any = fieldContainer(input);
            input.classList.add("sp-input-error");
            input.setAttribute("aria-invalid", "true");
            if (field)
                field.classList.add("sp-field-invalid");
            var existing: any = field ? field.querySelector(".sp-field-error") : null;
            if (!existing && field) {
                existing = document.createElement("div");
                existing.className = "sp-field-error";
                existing.id = (input.id || "sp-field") + "-error";
                field.appendChild(existing);
            }
            if (existing) {
                existing.textContent = message || "Add an entity before saving.";
                input.setAttribute("aria-describedby", existing.id);
            }
        }
        function requireField(this: any, input?: any, message?: any, isActive?: any, hasValue?: any) {
            if (!input)
                return;
        requiredFields.push({
                input: input,
                message: message || "Add an entity before saving.",
                isActive: isActive || function (this: any) { return true; },
                hasValue: hasValue,
            });
            function fieldHasValue(this: any) {
                const value = entityValue(input);
                return hasValue ? hasValue(value) : Boolean(value.trim());
            }
            function maybeClearError(this: any) {
                if (!isActive || isActive()) {
                    if (fieldHasValue())
                        clearFieldError(input);
                }
                else {
                    clearFieldError(input);
                }
            }
            input.addEventListener("input", maybeClearError);
            input.addEventListener("change", maybeClearError);
        }
        function requireEntityDomain(this: any, input?: any, domains?: any, message?: any, isActive?: any) {
            if (!input || !domains || !domains.length)
                return;
            requiredFields.push({
                input: input,
                message: message || "Choose a compatible entity before saving.",
                isActive: isActive || function (this: any) { return true; },
                allowEmpty: true,
                isValid: function (this: any, value?: any) {
                    return entityMatchesDomains(entityValue(input), domains);
                },
            });
            function maybeClearError(this: any) {
                var value: any = String(entityValue(input) || "").trim();
                if ((!isActive || isActive()) && value) {
                    if (entityMatchesDomains(value, domains))
                        clearFieldError(input);
                }
                else if (isActive && !isActive()) {
                    clearFieldError(input);
                }
            }
            input.addEventListener("input", maybeClearError);
            input.addEventListener("change", maybeClearError);
        }
        function validateSettingsDraft(this: any) {
            var validation: any = cardEditorValidationController.validateRequiredFields(requiredFields.map(function (this: any, rule?: any) {
                const value = entityValue(rule.input);
                return {
                    value,
                    active: !rule.isActive || rule.isActive(),
                    present: rule.allowEmpty && !value.trim()
                        ? true
                        : rule.hasValue
                            ? Boolean(rule.hasValue(value))
                            : rule.isValid
                                ? Boolean(value.trim() && rule.isValid(value))
                                : undefined,
                };
            }));
            var firstInvalid: any = validation.firstInvalidIndex >= 0 ? requiredFields[validation.firstInvalidIndex].input : null;
            for (var i: any = 0; i < requiredFields.length; i++) {
                var rule: any = requiredFields[i];
                if (rule.isActive && !rule.isActive()) {
                    clearFieldError(rule.input);
                    continue;
                }
                const value = entityValue(rule.input);
                if (!value.trim() && rule.allowEmpty)
                    continue;
                var isPresent: any = rule.hasValue
                    ? rule.hasValue(value)
                    : Boolean(value.trim());
                if (isPresent && (!rule.isValid || rule.isValid(value))) {
                    clearFieldError(rule.input);
                    continue;
                }
                showFieldError(rule.input, rule.message);
            }
            for (var j: any = 0; j < requiredFields.length; j++) {
                var validityRule: any = requiredFields[j];
                if (validityRule.isActive && !validityRule.isActive()) continue;
                if (validityRule.input.checkValidity && !validityRule.input.checkValidity()) {
                    showFieldError(validityRule.input, validityRule.input.validationMessage);
                    if (!firstInvalid) firstInvalid = validityRule.input;
                }
            }
            if (!firstInvalid)
                return true;
            openDisclosureForField(firstInvalid);
            firstInvalid.focus();
            return false;
        }
        function openDisclosureForField(this: any, input?: any) {
            if (!input || !input.closest)
                return;
            var disclosure: any = input.closest(".sp-disclosure");
            if (!disclosure)
                return;
            disclosure.classList.add("sp-open");
            var button: any = disclosure.querySelector(".sp-disclosure-button");
            if (button)
                button.setAttribute("aria-expanded", "true");
        }
        function validateConfigSize(this: any) {
            return validateSaveLimits().reason !== "config-size";
        }
        function validateImageCardLimit(this: any) {
            var count: any = imageCardCountWithCandidate({
                isSub: c.isSub,
                homeSlot: state.editingSubpage,
                slot: slot,
                button: b,
            });
            var validation: any = cardEditorValidationController.validateSave({
                fields: [], isSubpage: c.isSub, serializedConfigLength: 0,
                imageCardCount: count, imageCardCapacity: imageSlotCapacity(),
            });
            if (validation.reason !== "image-limit")
                return true;
            showImageCardLimitBanner();
            return false;
        }
        function validateSaveLimits(this: any) {
            var validation: any = cardEditorValidationController.validateSave({
                fields: [], isSubpage: c.isSub, serializedConfigLength: new TextEncoder().encode(serializeButtonConfig(b)).length,
                configByteLimit: configPersistence.buttonConfigByteLimit(),
                imageCardCount: 0, imageCardCapacity: imageSlotCapacity(),
            });
            if (validation.reason === "config-size") {
                showBanner("Card settings are too large to save. Shorten confirmation text, labels, or entity IDs.", "error");
            }
            return validation;
        }
        function applyCardSizeConstraint(this: any, savedButton?: any) {
            var currentSize: any = c.sizes[slot] || CARD_SIZE_SINGLE;
            var nextSize: any = normalizeCardSizeForConfig(savedButton, currentSize);
            if (nextSize === currentSize)
                return false;
            if (nextSize === CARD_SIZE_SINGLE)
                delete c.sizes[slot];
            else
                c.sizes[slot] = nextSize;
            clearSpans(c.grid, c.maxSlots);
            applySpans(c.grid, c.sizes, c.maxSlots, layout.gridCols);
            return true;
        }
        function saveResultSucceeded(this: any, result?: any) {
            return typeof result === "string" ? result === "saved" || result === "mirror-failed" : result !== false;
        }
        function applySettingsDraft(this: any) {
            if (!state.settingsDraft || state.settingsDraft.key !== draftKey)
                return Promise.resolve(false);
            var draft: any = state.settingsDraft;
            if (draft.button.type === "subpage" && !codec.canCreateSubpage(c.isSub ? state.editingSubpage : null)) {
                showBanner("Subpages are not available at this level on this firmware.", "error");
                return Promise.resolve(false);
            }
            var originalGrid: any = c.grid.slice();
            var originalButtons: any = c.buttons.map(cloneButtonConfig);
            var originalSizes: any = Object.assign({}, c.sizes || {});
            var subpageHomeSlot: any = state.editingSubpage;
            var originalSubpageOrder: any = c.isSub
                ? (getSubpage(subpageHomeSlot).order || []).slice() : null;
            var originalSubpagePending: any = c.isSub
                ? state.subpageSavePending[subpageHomeSlot] : undefined;
            function restoreDraftState(this: any) {
                c.grid.splice.apply(c.grid, [0, c.grid.length].concat(originalGrid));
                c.buttons.splice.apply(c.buttons, [0, c.buttons.length].concat(originalButtons));
                Object.keys(c.sizes || {}).forEach(function (key) { delete c.sizes[key]; });
                Object.assign(c.sizes, originalSizes);
                if (c.isSub) {
                    getSubpage(subpageHomeSlot).order = originalSubpageOrder;
                    if (originalSubpagePending === undefined)
                        delete state.subpageSavePending[subpageHomeSlot];
                    else
                        state.subpageSavePending[subpageHomeSlot] = originalSubpagePending;
                }
                renderPreview();
            }
            var saved: any = cardEditorSaveController.apply(draft, {
                slot: slot, maxSlots: c.maxSlots, isSubpage: c.isSub,
                grid: c.grid, buttons: c.buttons,
            });
            if (!saved.accepted) {
                if (draft.isNew)
                    showBanner("That grid space is no longer available. Close this window and try again.", "error");
                return Promise.resolve(false);
            }
            var savedButton: any = saved.button;
            var sizeChanged: any = applyCardSizeConstraint(savedButton);
            var orderChanged: any = !saved.saveSubpage && (saved.saveGrid || sizeChanged);
            var persistence: any;
            if (saved.saveSubpage)
                persistence = saveSubpageConfig(subpageHomeSlot);
            else if (saved.saveButton && orderChanged)
                persistence = configPersistence.saveButtonConfigAndOrder(slot, serializeGrid(state.grid));
            else if (saved.saveButton)
                persistence = configPersistence.saveButtonConfig(slot);
            else if (orderChanged)
                persistence = requestApi.postText(entityName("button_order"), serializeGrid(state.grid));
            else
                persistence = Promise.resolve("saved");
            return Promise.resolve(persistence).then(function (result: any) {
                if (!saveResultSucceeded(result)) {
                    restoreDraftState();
                    return false;
                }
                state.settingsDraft = null;
                var savedTypeDef: any = cardRegistry.definitions[savedButton.type || ""];
                if (savedTypeDef && savedTypeDef.afterSave) {
                    savedTypeDef.afterSave(savedButton, slot, { isSub: c.isSub });
                }
                renderPreview();
                return true;
            }).catch(function () {
                restoreDraftState();
                showBanner("Could not save the configuration. Check the connection and try again.", "error");
                return false;
            });
        }
        function bindField(this: any, input?: any, field?: any, rerender?: any) {
            function syncValue(this: any) {
                const value = entityValue(input);
                if (b[field] === value)
                    return;
                b[field] = value;
                markDraftDirty();
                if (field === "sensor") syncSupportingInformation?.();
                if (rerender)
                    preview.renderDraft();
            }
            input.addEventListener("input", function (this: any) {
                syncValue();
            });
            input.addEventListener("change", syncValue);
            input.addEventListener("blur", syncValue);
            input.addEventListener("keydown", function (this: any, e?: any) {
                if (e.key === "Enter") {
                    syncValue();
                    this.blur();
                }
            });
        }
        function makeIconPicker(this: any, pickerId?: any, inputId?: any, currentVal?: any, onSelect?: any, labelText?: any) {
            var icf: any = document.createElement("div");
            icf.className = "sp-field";
            if (labelText === "On Icon")
                icf.classList.add("sp-icon-on-field");
            icf.appendChild(fieldLabel(labelText || "Icon", inputId));
            var picker: any = document.createElement("div");
            picker.className = "sp-icon-picker";
            if (pickerId)
                picker.id = pickerId;
            picker.appendChild(mdiIcon(currentVal, "sp-icon-picker-preview mdi"));
            var input: any = document.createElement("input");
            input.className = "sp-icon-picker-input";
            if (inputId)
                input.id = inputId;
            input.type = "text";
            input.placeholder = "Search icons\u2026";
            input.value = currentVal || "";
            input.autocomplete = "off";
            picker.appendChild(input);
            var dropdown: any = document.createElement("div");
            dropdown.className = "sp-icon-dropdown";
            picker.appendChild(dropdown);
            icf.appendChild(picker);
            iconPicker.init(picker, currentVal, onSelect);
            return icf;
        }
        function entityField(this: any, labelText?: any, inputId?: any, value?: any, placeholder?: any, domains?: any, bindName?: any, rerender?: any, requiredMessage?: any, picker?: EntityPickerOptions) {
            var input: any = entityInput(inputId, value, placeholder, domains, picker);
            var field: any = fieldWithControl(labelText, inputId, input);
            if (bindName)
                bindField(input, bindName, rerender);
            if (requiredMessage)
                requireField(input, requiredMessage);
            return {
                field: field,
                input: input,
            };
        }
        function textField(this: any, labelText?: any, inputId?: any, value?: any, placeholder?: any, bindName?: any, rerender?: any) {
            var input: any = textInput(inputId, value, placeholder);
            var field: any = fieldWithControl(labelText, inputId, input);
            if (bindName)
                bindField(input, bindName, rerender);
            return {
                field: field,
                input: input,
            };
        }
        function toggleSection(this: any, labelText?: any, inputId?: any, checked?: any) {
            return {
                toggle: toggleRow(labelText, inputId, checked),
                section: condField(),
            };
        }
        function precisionField(this: any, inputId?: any, value?: any, onChange?: any) {
            return selectField("Unit Precision", inputId, [
                ["0", "10"],
                ["1", "10.2"],
                ["2", "10.21"],
            ], value || "0", onChange);
        }
        function clearAutomaticTypeDefaults(this: any) {
            var draft: any = state.settingsDraft;
            var automatic: any = draft && draft.key === draftKey && draft.autoSelectedButton;
            if (!isNewDraft || !automatic)
                return;
            var empty: any = emptyButtonConfig();
            ["entity", "label", "icon", "icon_on", "sensor", "unit", "precision", "options"].forEach(function (this: any, field?: any) {
                if (b[field] === automatic[field])
                    b[field] = empty[field];
            });
            draft.autoSelectedButton = null;
        }
        function selectCardType(this: any, newType?: any) {
            if (!isNewDraft)
                return;
            var pickerType: any = newType;
            newType = defaultButtonTypeForPicker(newType);
            var wasNewDraftWithoutType: any = isNewDraft && state.settingsDraft &&
                state.settingsDraft.key === draftKey && !state.settingsDraft.typeSelected;
            var keepMediaEntity: any = pickerType === "media_control" && b.type === "media";
            clearAutomaticTypeDefaults();
            if (isNewDraft && b.type === "action" && newType !== "action") {
                b.sensor = "";
                b.unit = "";
                b.precision = "";
                b.options = "";
            }
            b.type = newType;
            if (state.settingsDraft && state.settingsDraft.key === draftKey) {
                state.settingsDraft.typeSelected = true;
            }
            var td: any = cardRegistry.definitions[newType];
            if (td && td.onSelect && !keepMediaEntity)
                td.onSelect(b);
            if (pickerType === "media_control") {
                b.sensor = "cover_art";
                b.label = "Cover Art";
                b.icon = "Auto";
                b.icon_on = "Auto";
                b.unit = "";
                b.precision = "";
                b.options = "";
            }
            if (wasNewDraftWithoutType && state.settingsDraft && state.settingsDraft.key === draftKey) {
                state.settingsDraft.autoSelectedButton = cloneButtonConfig(b);
            }
            saveField("type", b.type);
            renderButtonSettings();
            if (settingsModal) settingsModal.scrollTop = 0;
        }
        function renderCardTypeList(options: CardPickerOption[]) {
            const list = document.createElement("div");
            list.className = "sp-card-type-list";
            list.id = "sp-card-type-picker";
            list.setAttribute("role", "group");
            list.setAttribute("aria-label", "Card type");
            for (const { key, label, icon, disabled } of options) {
                const item = createTypePickerOption({ label, icon, disabled });
                item.dataset.cardType = key;
                item.setAttribute("aria-label", label + " card type");
                item.addEventListener("click", () => {
                    if (!item.disabled) selectCardType(key);
                });
                list.appendChild(item);
            }
            return list;
        }
        function renderActiveDisplaySettings(this: any, panel?: any, button?: any, idPrefix?: any) {
            var hasIconOn: any = button.icon_on && button.icon_on !== "Auto";
            var hasSensor: any = !!button.sensor;
            var activeEnabled: any = hasIconOn || hasSensor || !!button._whenOnActive;
            var activeMode: any = button._whenOnMode || (hasSensor ? "sensor" : "icon");
            var activeToggle: any = toggleRow("Active Display", idPrefix + "whenon-toggle", activeEnabled);
            panel.appendChild(activeToggle.row);
            var activeFields: any = condField();
            if (activeEnabled)
                activeFields.classList.add("sp-visible");
            var modeControl: any = segmentControl([
                ["icon", "On Icon"],
                ["sensor", "Numeric"],
            ], activeMode, function (this: any, mode?: any) {
                setActiveDisplayMode(mode);
            });
            activeFields.appendChild(modeControl.segment);
            var iconSection: any = condField();
            if (activeMode === "icon")
                iconSection.classList.add("sp-visible");
            var iconOnPicker: any = makeIconPicker(idPrefix + "icon-on-picker", idPrefix + "icon-on", hasIconOn ? button.icon_on : "Auto", function (this: any, opt?: any) {
                button.icon_on = opt;
                saveField("icon_on", opt);
            }, "On Icon");
            iconSection.appendChild(iconOnPicker);
            activeFields.appendChild(iconSection);
            var sensorSection: any = condField();
            if (activeMode === "sensor")
                sensorSection.classList.add("sp-visible");
            var sensorField: any = entityField("Sensor Entity", idPrefix + "sensor", button.sensor, "e.g. sensor.printer_percent_complete", ["sensor", "binary_sensor", "text_sensor"], "sensor", true);
            sensorSection.appendChild(sensorField.field);
            var unitField: any = textField("Unit", idPrefix + "unit", button.unit, "e.g. %", "unit", false);
            sensorSection.appendChild(unitField.field);
            var precision: any = precisionField(idPrefix + "precision", button.precision || "0", function (this: any) {
                button.precision = this.value === "0" ? "" : this.value;
                saveField("precision", button.precision);
            });
            sensorSection.appendChild(precision.field);
            activeFields.appendChild(sensorSection);
            panel.appendChild(activeFields);
            function syncIconPicker(this: any, value?: any) {
                if (value === "Auto") {
                    var autoPreview: any = iconOnPicker.querySelector(".sp-icon-picker-preview");
                    if (autoPreview)
                        autoPreview.className = "sp-icon-picker-preview mdi mdi-cog";
                    var autoInput: any = iconOnPicker.querySelector(".sp-icon-picker-input");
                    if (autoInput)
                        autoInput.value = "Auto";
                    return;
                }
                var picker: any = iconOnPicker.querySelector(".sp-icon-picker");
                if (picker && picker._setIcon) {
                    picker._setIcon(value);
                    return;
                }
                var preview: any = iconOnPicker.querySelector(".sp-icon-picker-preview");
                if (preview)
                    preview.className = "sp-icon-picker-preview mdi mdi-" + iconSlug(value);
                var input: any = iconOnPicker.querySelector(".sp-icon-picker-input");
                if (input)
                    input.value = value;
            }
            function resetSensorFields(this: any) {
                sensorField.input.value = "";
                unitField.input.value = "";
                precision.select.value = "0";
                button.sensor = "";
                button.unit = "";
                button.precision = "";
                saveField("sensor", "");
                saveField("unit", "");
                saveField("precision", "");
            }
            function setActiveDisplayMode(this: any, mode?: any) {
                activeMode = mode;
                button._whenOnActive = true;
                button._whenOnMode = mode;
                modeControl.buttons.icon.classList.toggle("active", mode === "icon");
                modeControl.buttons.sensor.classList.toggle("active", mode === "sensor");
                iconSection.classList.toggle("sp-visible", mode === "icon");
                sensorSection.classList.toggle("sp-visible", mode === "sensor");
                if (mode === "icon") {
                    resetSensorFields();
                }
                else {
                    button.icon_on = "Auto";
                    saveField("icon_on", "Auto");
                    syncIconPicker("Auto");
                }
            }
            activeToggle.input.addEventListener("change", function (this: any) {
                if (this.checked) {
                    button._whenOnActive = true;
                    activeFields.classList.add("sp-visible");
                }
                else {
                    button._whenOnActive = false;
                    button._whenOnMode = null;
                    activeFields.classList.remove("sp-visible");
                    resetSensorFields();
                    button.icon_on = "Auto";
                    saveField("icon_on", "Auto");
                    syncIconPicker("Auto");
                }
            });
        }
        var isNewDraftWithoutType: any = isNewDraft && !state.settingsDraft?.typeSelected;
        const editorType = isWeatherRadarCard(b) ? "weather" : b.type || "";
        var rawTypeDef: any = isNewDraftWithoutType ? null : (cardRegistry.definitions[editorType] || cardRegistry.definitions[""]);
        var typeDef: any = rawTypeDef;
        {
            var selectedTypeKey: any = isNewDraftWithoutType
                ? null
                : buttonTypeRegistryValue(rawTypeDef, "pickerKey", "") || (b.type || "");
            var typeOpts: any = buttonTypePickerOptionList(c.isSub, selectedTypeKey);
            if (isNewDraftWithoutType) {
                if (settingsModal)
                    settingsModal.classList.add("sp-card-chooser-open");
                title.textContent = "Choose a card";
                panel.appendChild(renderCardTypeList(typeOpts));
                container.appendChild(panel);
                return;
            }
            var selectedTypeOption: any = typeOpts.find(function (o: any) { return o.key === selectedTypeKey; });
            title.textContent = selectedTypeOption ? selectedTypeOption.label : buttonTypeRegistryValue(rawTypeDef, "label", "Card");
        }
        var typeHelpers: any = {
            makeIconPicker: makeIconPicker,
            iconPickerField: makeIconPicker,
            fieldWithControl: fieldWithControl,
            selectField: selectField,
            entityField: entityField,
            textField: textField,
            segmentControl: segmentControl,
            toggleSection: toggleSection,
            disclosureSection: disclosureSection,
            markCardPrimaryField: markCardPrimaryField,
            precisionField: precisionField,
            fieldLabel: fieldLabel,
            textInput: textInput,
            entityInput: entityInput,
            entityValue: entityValue,
            bindField: bindField,
            saveField: saveField,
            applyCardMetadataFields: applyCardMetadataFields,
            renderCardModeSelector: renderCardModeSelector,
            renderCardLargeNumbersToggle: renderCardLargeNumbersToggle,
            syncCardLargeNumbersToggle: syncCardLargeNumbersToggle,
            renderCardEntityField: renderCardEntityField,
            renderCardTextField: renderCardTextField,
            renderCardNumberField: renderCardNumberField,
            renderCardIconPicker: renderCardIconPicker,
            renderCardIconPair: renderCardIconPair,
            renderCardOptionToggle: renderCardOptionToggle,
            renderCardActiveColorToggle: renderCardActiveColorToggle,
            renderBasicCardFields: renderBasicCardFields,
            renderCardSegmentControl: renderCardSegmentControl,
            requireField: requireField,
            requireEntityDomain: requireEntityDomain,
            clearFieldError: clearFieldError,
            toggleRow: toggleRow,
            cardSize: c.sizes[slot] || 1,
            idPrefix: idPrefix,
            isSub: c.isSub,
        };
        if (typeDef && typeDef.renderSettingsBeforeLabel &&
            (!c.isSub || buttonTypeRegistryValue(typeDef, "allowInSubpage", false))) {
            typeDef.renderSettingsBeforeLabel(panel, b, slot, typeHelpers);
        }
        if (!typeDef || !typeDef.hideLabel) {
            var lf: any = document.createElement("div");
            lf.className = "sp-field";
            lf.appendChild(fieldLabel("Label", idPrefix + "label"));
            var labelPlaceholder: any = (typeDef && typeDef.labelPlaceholder) || "e.g. Kitchen";
            var labelInp: any = textInput(idPrefix + "label", b.label, labelPlaceholder);
            lf.appendChild(labelInp);
            panel.appendChild(lf);
            bindField(labelInp, "label", true);
        }
        if (typeDef && typeDef.renderSettings &&
            (!c.isSub || buttonTypeRegistryValue(typeDef, "allowInSubpage", false))) {
            typeDef.renderSettings(panel, b, slot, typeHelpers);
        }
        else {
            // Toggle fallback: entity, icons, sensor data
            var ef: any = document.createElement("div");
            ef.className = "sp-field";
            ef.appendChild(fieldLabel("Entity", idPrefix + "entity"));
            var entityInp: any = entityInput(idPrefix + "entity", b.entity, "e.g. light.kitchen", [
                "light", "switch", "input_boolean", "fan"
            ]);
            ef.appendChild(entityInp);
            panel.appendChild(ef);
            markCardPrimaryField(ef, "entity");
            bindField(entityInp, "entity", true);
            requireField(entityInp, "Add an entity before saving.");
            panel.appendChild(makeIconPicker(idPrefix + "icon-picker", idPrefix + "icon", b.icon || "Auto", function (this: any, opt?: any) {
                b.icon = opt;
                saveField("icon", opt);
            }, "Off Icon"));
            renderActiveDisplaySettings(panel, b, idPrefix);
            var patternField: any = selectField("On State Pattern", idPrefix + "on-pattern", [
                ["", "Solid"],
                ["stripes", "Stripes"],
            ], cardOnPattern(b), function (this: any) {
                setCardOnPattern(b, this.value);
                saveField("options", b.options);
                preview.renderDraft();
            });
            panel.appendChild(patternField.field);
        }
        retainSupportingInformation();
        const supportingInformationPanel = document.createElement("div");
        let groupedSettings: ReturnType<typeof groupCardSettingsFields> | undefined;
        let supportingModes: readonly string[] | undefined;
        syncSupportingInformation = () => {
            const modes = additionalSupportingModes(b);
            if (supportingModes === modes) return;
            supportingModes = modes;
            supportingInformationPanel.replaceChildren();
            if (!modes.length) {
                supportingInformationPanel.remove();
                return;
            }
            if (!supportingInformationPanel.parentElement)
                (groupedSettings?.section ?? panel).appendChild(supportingInformationPanel);
            renderAdditionalSupportingInformation(supportingInformationPanel, b, typeHelpers, modes, mode => {
                addedInformation = mode;
                retainSupportingInformation();
                markDraftDirty();
            });
        };
        syncSupportingInformation();
        const sensorColours = (b.type === "sensor" && b.sensor !== LOCAL_SENSOR_SOURCE) ||
            (b.type === "subpage" && subpageKind(b) === "sensor");
        const actionColours = actionCardSupportsConditionalColours(b) && configPersistence.supportsActionColorRules();
        const hasConditionalColourSettings = sensorColours || actionColours;
        let colourControls: ReturnType<typeof renderColourSettings> | undefined;
        let resetConditionalColours: (() => void) | undefined;
        if (b.type !== "image" && b.type !== "wifi_qr_card") {
            let refreshActiveColourControls: (() => void) | undefined;
            // Keep the draft choice while Matching or Global is selected.
            let customActiveColor = configOptionValue(b.options, "card_on_color");
            colourControls = renderColourSettings(panel, idPrefix, () =>
                configOptionValue(b.options, "card_off_color") || defaultCardBackgroundColor(b.type || "", state),
                (hex: string) => {
                    b.options = setCardColor(b.options, hex);
                    refreshActiveColourControls?.();
                    saveField("options", b.options);
                    preview.renderDraft();
                }, () => {
                    b.options = withoutCardColorOptions(b.options);
                    resetConditionalColours?.();
                    customActiveColor = "";
                    refreshActiveColourControls?.();
                    saveField("options", b.options);
                    preview.renderDraft();
                }, hasConditionalColourSettings ? "Colours" : "Custom Colours");
            if (b.type !== "flights") {
                var activeColorField = document.createElement("div");
                activeColorField.className = "sp-field";
                activeColorField.appendChild(fieldLabel("Active state colour", idPrefix + "active-colour"));
                var activeColorTabs = segmentControl([
                    ["matching", "Matching"], ["theme", "Global"], ["custom", "Custom"],
                ], cardActiveColorMode(b.options), function (mode: "matching" | "theme" | "custom") {
                    b.options = setCardActiveColor(b.options, mode, customActiveColor);
                    syncActiveColorControls();
                    saveField("options", b.options);
                    preview.renderDraft();
                });
                activeColorTabs.segment.id = idPrefix + "active-colour";
                activeColorTabs.segment.setAttribute("role", "group");
                activeColorTabs.segment.setAttribute("aria-label", "Active state colour");
                activeColorField.appendChild(activeColorTabs.segment);
                var activeColorPicker = createColorSwatches(() => customActiveColor || cardActiveColor(b.options, state.onColor), function (hex) {
                    customActiveColor = hex;
                    b.options = setCardActiveColor(b.options, "custom", hex);
                    saveField("options", b.options);
                    preview.renderDraft();
                }, "Active state colour presets", "active");
                activeColorField.appendChild(activeColorPicker);
                function syncActiveColorControls() {
                    var mode = cardActiveColorMode(b.options);
                    for (var key in activeColorTabs.buttons) {
                        activeColorTabs.buttons[key].classList.toggle("active", key === mode);
                        activeColorTabs.buttons[key].setAttribute("aria-pressed", String(key === mode));
                    }
                    activeColorPicker.style.display = mode === "custom" ? "" : "none";
                    activeColorPicker._syncColor();
                }
                refreshActiveColourControls = syncActiveColorControls;
                syncActiveColorControls();
                colourControls.editor.appendChild(activeColorField);
            }
        }
        if (hasConditionalColourSettings && colourControls) {
            const { editor: staticEditor, section, reset } = colourControls;
            const saved = sensorColours ? configOptionValue(b.options, SENSOR_THRESHOLD_COLORS_OPTION) : "";
            const [lowerValue = "", upperValue = "", ...savedColours] = saved.split("/");
            const savedRules = decodeSensorColorRules(configOptionValue(b.options, SENSOR_COLOR_RULES_OPTION));
            const advanced = savedRules ?? { entity: "", rules: [] };
            const canUseRules = actionColours || configPersistence.supportsSensorColorRules();
            const extended = actionColours || configPersistence.supportsExtendedSensorColorRules();
            const conditionalEditor = document.createElement("div");
            conditionalEditor.className = "sp-card-color-editor";
            const settings = document.createElement("div");
            settings.className = "sp-card-color-editor";
            const simpleSupported = () => sensorColours && sensorThresholdColorsSupported(b.precision);
            const supported = () => actionColours || simpleSupported() ||
                (canUseRules && sensorColorRulesSupported(b.precision, extended));
            let mode = savedRules || !simpleSupported() ? "rules" : "thresholds";
            let colourTab: "static" | "conditional" = saved || savedRules ? "conditional" : "static";
            const useRules = () => mode === "rules" || !simpleSupported();
            const isActive = () => supported() && colourTab === "conditional";
            const simpleActive = () => isActive() && !useRules();
            const rulesActive = () => isActive() && useRules();

            function thresholdField(label: string, suffix: string, value: string): HTMLInputElement {
                const input = textInput(idPrefix + suffix, value);
                input.type = "number";
                input.step = "any";
                settings.appendChild(fieldWithControl(label, input.id, input));
                input.addEventListener("input", updateThresholds);
                return input;
            }

            const lower = thresholdField("Lower threshold", "threshold-lower", lowerValue);
            const upper = thresholdField("Upper threshold", "threshold-upper", upperValue);
            const validLower = () => Number.isFinite(sensorThresholdNumber(lower.value));
            const validUpper = () => Number.isFinite(sensorThresholdNumber(upper.value)) &&
                (!validLower() || sensorThresholdNumber(lower.value) < sensorThresholdNumber(upper.value));
            requireField(lower, "Enter a valid lower threshold.", simpleActive, validLower);
            requireField(upper, "Enter an upper threshold greater than the lower threshold.", simpleActive, validUpper);

            const rangeLabels = ["Below lower threshold", "Within range (inclusive)", "Above upper threshold"];
            const colours = rangeLabels.map((label, index) => {
                const colour = { value: savedColours[index] || "" };
                const picker = createColorSwatches(colour.value, hex => {
                    colour.value = hex;
                    clearFieldError(picker);
                    updateThresholds();
                }, label);
                picker.id = idPrefix + "threshold-colour-" + index;
                picker.tabIndex = -1;
                settings.appendChild(fieldWithControl(label, undefined, picker));
                requireField(picker, "Choose a colour for this range.", simpleActive, () => Boolean(colour.value));
                return { colour, picker };
            });

            const simpleValue = () => [lower.value, upper.value, ...colours.map(({ colour }) => colour.value)].join("/");
            const thresholdsReady = () => validLower() && validUpper() && colours.every(({ colour }) => colour.value);
            const renderTestCard = (sample: string | null) => {
                const preview: any = cardRegistry.definitions[b.type]?.renderPreview?.(b, {
                    escHtml, cardSize: CARD_SIZE_SINGLE, sensorSampleValue: sample,
                });
                return (preview?.iconHtml || "") + (preview?.labelHtml || "");
            };
            const normalColour = (fallback: string) => {
                const theme = defaultCardBackgroundColor(b.type, state);
                return fallback === "theme" ? theme : fallback || configOptionValue(b.options, "card_off_color") || theme;
            };
            const thresholdTest = createSensorColorTest(idPrefix + "threshold-colour", fields, true, renderTestCard);
            settings.appendChild(thresholdTest.element);
            thresholdTest.sample.addEventListener("input", refreshThresholdTest);
            function refreshThresholdTest() {
                const ready = thresholdsReady();
                const match = ready ? firstSensorColorRule(sensorThresholdRules(simpleValue()), thresholdTest.sample.value) : null;
                const message = match ? rangeLabels[match.index] + " · #" + match.color :
                    ready ? "Normal card colour" : "Set both thresholds and choose all three colours to preview.";
                thresholdTest.show(message, match?.color, match?.color || normalColour(""));
            }
            const rulesEditor = createSensorColorRulesEditor(idPrefix, advanced, fields, entityInput, updateThresholds,
                extended, renderTestCard, normalColour,
                actionColours ? "Use the State Entity or Action Entity" : undefined);
            const validRules = () => canUseRules && advanced.rules.length > 0 &&
                advanced.rules.every(rule => validSensorColorRule(rule) &&
                    (extended || !extendedSensorColorCondition(rule.condition))) && (extended || !advanced.fallback);
            requireField(rulesEditor.entity, "Enter a Home Assistant entity ID.", rulesActive,
                () => validSensorColorEntity(advanced.entity));
            requireField(rulesEditor.rules, canUseRules
                ? "Add at least one rule and complete its condition and colour."
                : "Update the panel firmware to save advanced colour rules.", rulesActive, validRules);
            const modeField = selectField("Colour mode", idPrefix + "threshold-colour-mode",
                [["thresholds", "Thresholds"], ["rules", "Advanced rules"]], mode, () => {
                    mode = modeField.select.value;
                    if (useRules() && !advanced.rules.length && thresholdsReady()) {
                        advanced.rules = sensorThresholdRules(simpleValue());
                        rulesEditor.refresh();
                    }
                    syncThresholdVisibility?.();
                    updateThresholds();
                });

            const tabs = segmentControl([["static", "Static"], ["conditional", "Conditional"]], colourTab,
                (next: "static" | "conditional") => {
                    colourTab = next;
                    if (!simpleSupported()) mode = "rules";
                    syncThresholdVisibility?.();
                    updateThresholds();
                });
            tabs.segment.setAttribute("role", "tablist");
            tabs.segment.setAttribute("aria-label", "Card colours");
            const panels = { static: staticEditor, conditional: conditionalEditor };
            for (const name of ["static", "conditional"] as const) {
                const tab = tabs.buttons[name] as HTMLButtonElement;
                const editor = panels[name] as HTMLElement;
                tab.id = idPrefix + name + "-colours-tab";
                editor.id = idPrefix + name + "-colours";
                tab.setAttribute("role", "tab");
                tab.setAttribute("aria-controls", editor.id);
                tab.addEventListener("keydown", event => {
                    let target: "static" | "conditional";
                    if (event.key === "Home") target = "static";
                    else if (event.key === "End") target = "conditional";
                    else if (event.key === "ArrowLeft" || event.key === "ArrowRight") {
                        target = name === "static" ? "conditional" : "static";
                    } else return;
                    event.preventDefault();
                    tabs.buttons[target].click();
                    tabs.buttons[target].focus();
                });
            }

            function updateThresholds() {
                b.options = setConfigOptionValue(b.options, SENSOR_THRESHOLD_COLORS_OPTION, simpleActive() ? simpleValue() : "");
                b.options = setConfigOptionValue(b.options, SENSOR_COLOR_RULES_OPTION,
                    rulesActive() ? encodeSensorColorRules(advanced, sensorColours && !sensorColorRulesSupported(b.precision)) : "");
                if (!simpleActive() || validUpper()) clearFieldError(upper);
                if (validRules()) clearFieldError(rulesEditor.rules);
                saveField("options", b.options);
                refreshThresholdTest();
                preview.renderDraft();
            }

            syncThresholdVisibility = () => {
                const applies = supported();
                if (!applies || (!simpleSupported() && mode === "thresholds")) colourTab = "static";
                tabs.segment.style.display = applies ? "" : "none";
                for (const name of ["static", "conditional"] as const) {
                    const tab = tabs.buttons[name] as HTMLButtonElement;
                    const editor = panels[name] as HTMLElement;
                    const selected = name === colourTab;
                    tab.classList.toggle("active", selected);
                    tab.setAttribute("aria-selected", String(selected));
                    tab.tabIndex = selected ? 0 : -1;
                    editor.style.display = selected ? "" : "none";
                    if (applies) {
                        editor.setAttribute("role", "tabpanel");
                        editor.setAttribute("aria-labelledby", tab.id);
                    } else {
                        editor.removeAttribute("role");
                        editor.removeAttribute("aria-labelledby");
                    }
                }
                reset.style.display = extended || colourTab === "static" ? "" : "none";
                modeField.select.value = mode;
                modeField.field.hidden = !isActive() || !simpleSupported() || (!canUseRules && !savedRules);
                settings.style.display = simpleActive() ? "" : "none";
                rulesEditor.element.style.display = rulesActive() ? "" : "none";
                refreshThresholdTest();
                rulesEditor.refreshPreview();
            };
            if (extended) {
                resetConditionalColours = () => {
                    advanced.rules = [];
                    advanced.entity = "";
                    advanced.fallback = "";
                    lower.value = "";
                    upper.value = "";
                    clearFieldError(lower);
                    clearFieldError(upper);
                    clearFieldError(rulesEditor.entity);
                    clearFieldError(rulesEditor.rules);
                    for (const { colour, picker } of colours) {
                        colour.value = "";
                        picker._syncColor("");
                        clearFieldError(picker);
                    }
                    mode = simpleSupported() ? "thresholds" : "rules";
                    colourTab = "static";
                    rulesEditor.refresh();
                    syncThresholdVisibility?.();
                    updateThresholds();
                };
            }
            conditionalEditor.append(modeField.field, settings, rulesEditor.element);
            section.prepend(tabs.segment);
            section.appendChild(conditionalEditor);
            syncThresholdVisibility();
            syncConditionalPrecision = () => {
                syncThresholdVisibility?.();
                updateThresholds();
            };
        }
        groupedSettings = groupCardSettingsFields(panel, idPrefix);
        if (identity && canMessage) {
            const advanced = disclosureSection("Advanced", idPrefix + "advanced", false);
            const id = idPrefix + "card-id";
            const input = textInput(id, "card_" + identity, "");
            input.readOnly = true;
            const field = document.createElement("div");
            field.className = "sp-field";
            const copy = createActionButton("sp-action-btn", "Copy");
            copy.addEventListener("click", async () => {
                if (await copyText(document, input.value)) copy.textContent = "Copied";
                else { input.focus(); input.select(); }
            });
            const yaml = createActionButton("sp-action-btn", "Copy action YAML");
            yaml.addEventListener("click", async () => {
                const host = panelHostname();
                if (!host) return showBanner("Waiting for the display name. Please try again.", "error");
                if (await copyText(document, messageAction(host, identity, b.label || b.entity || b.sensor || b.type))) yaml.textContent = "Copied";
                else showBanner("Could not copy the action. See the setup guide.", "error");
            });
            const guide = document.createElement("a");
            guide.href = "https://espcontrol.app/guides/card-messages";
            guide.target = "_blank";
            guide.rel = "noopener";
            guide.textContent = "Sublabel setup guide";
            field.append(fieldLabel("Card ID", id), input, copy, yaml, guide);
            const saved = !isNewDraft && tapKey(liveButton?.options) === identity;
            if (previewSupport()) {
                const test = createActionButton("sp-action-btn", "Send test message");
                const status = document.createElement("small");
                status.setAttribute("role", "status");
                test.disabled = !saved;
                test.addEventListener("click", async () => {
                    test.disabled = true;
                    status.textContent = "Sending…";
                    const controller = new AbortController();
                    const timeout = setTimeout(() => controller.abort(), 8000);
                    try {
                        const response = await panelFetch("/api/v1/card-message/test", {
                            method: "POST", credentials: "include", signal: controller.signal,
                            headers: { "X-EspControl-Card": input.value },
                        });
                        if (response.status === 401 || response.status === 403) {
                            status.textContent = "Sign in to the display and try again.";
                            return;
                        }
                        if (response.status === 503) {
                            status.textContent = "Display starting up. Try again shortly.";
                            return;
                        }
                        if (!response.ok) throw new Error();
                        const messages: Record<string, string> = {
                            ok: "Sent “Test message” for 10 seconds. View the card on the display.",
                            screen_hidden: "Wake or unlock the display and close any open controls, then try again.",
                            card_hidden: "Open the page containing this card on the display, then try again.",
                            message_active: "This card already has a message. Wait for it to end or clear it first.",
                            storage_full: "All eight messages are in use. Clear one or wait for it to end.",
                            unknown_card: "Card not found. Save the card and reopen it.",
                            ambiguous_card: "Duplicate card ID. Save the layout and reopen the card.",
                            unsupported_layout: "This layout has no sublabel. Choose another layout.",
                        };
                        status.textContent = messages[await response.text()] || "Display busy. Try again shortly.";
                    } catch {
                        status.textContent = controller.signal.aborted
                            ? "No reply from the display. Check the card before trying again."
                            : "Could not reach the display. Check the connection and retry.";
                    } finally {
                        clearTimeout(timeout);
                        test.disabled = false;
                    }
                });
                field.append(test, status);
            }
            if (!saved) {
                const hint = document.createElement("small");
                hint.textContent = "Save and reopen this card before testing or using its ID.";
                field.appendChild(hint);
            }
            advanced.section.appendChild(field);
            panel.appendChild(advanced.panel);
        } else if (messageSupport() && b.type && !canMessage) {
            const advanced = disclosureSection("Advanced", idPrefix + "advanced", false);
            const hint = document.createElement("small");
            hint.textContent = "This layout has no sublabel for Home Assistant messages.";
            advanced.section.appendChild(hint);
            panel.appendChild(advanced.panel);
        }
        var saveRow: any = document.createElement("div");
        saveRow.className = "sp-btn-row sp-btn-row--save";
        if (!isNewDraft) {
            var delBtn: any = createActionButton("sp-action-btn sp-delete-btn", "", "trash-can-outline");
            delBtn.addEventListener("click", function (this: any) {
                state.settingsDraft = null;
                deleteSlot(slot);
            });
            saveRow.appendChild(delBtn);
            saveRow.classList.add("sp-has-delete");
        }
        var rightGroup: any = document.createElement("div");
        rightGroup.className = "sp-btn-group-right";
        var editSubBtn: any = panel.querySelector(".sp-edit-subpage-btn");
        if (editSubBtn && isNewDraft && editSubBtn.parentNode) {
            editSubBtn.parentNode.removeChild(editSubBtn);
        }
        else if (editSubBtn) {
            rightGroup.appendChild(editSubBtn);
        }
        var saveBtn: any = createActionButton("sp-action-btn sp-save-btn", "Save");
        saveBtn.addEventListener("click", async function (this: any) {
            if (saveBtn.disabled)
                return;
            if (!validateSettingsDraft())
                return;
            if (!validateImageCardLimit())
                return;
            retainIdentity();
            if (!validateConfigSize())
                return;
            saveBtn.disabled = true;
            if (await applySettingsDraft()) {
                closeSettings();
                return;
            }
            saveBtn.disabled = false;
        });
        rightGroup.appendChild(saveBtn);
        saveRow.appendChild(rightGroup);
        panel.appendChild(saveRow);
        container.appendChild(panel);
    }
    return {
        openCardSettings,
        renderBackButtonSettings,
        render: renderButtonSettings,
    };
}
