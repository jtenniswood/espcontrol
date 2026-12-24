import { setConfigOption, setConfigOptionValue } from "../model/config_primitives";
import { CARD_SIZE_LARGE, CARD_SIZE_SINGLE } from "../model/grid";
import { escHtml, iconSlug } from "./ui_primitives";
import type { CardRegistry } from "./card_registry";
import type { ConfigSensorOptionsFeature } from "./config_sensor_options";
import type { ControlsShellFeature } from "./controls_shell";
import type { ApplicationApiFeature } from "./api";
import type { CardImageService } from "./card_image_service";
import type { CardImageItem } from "../features/card_images";
import { createCardImageStorageBanner, syncCardImageStorageBanner } from "./card_image_storage_banner";
import {
    SENSOR_LARGE_NUMBERS_OPTION,
    cardBackgroundImage,
    cardBackgroundSupported,
    cardImageUrl,
    largeNumbersExplicitlyDisabled,
    normalizeCardBackgroundImageId,
    setCardBackgroundImage,
} from "./config_option_core";
export interface ControlsFieldsFeature {
    makeCollapsibleCard(...args: any[]): any;
    fieldLabel(text?: any, forId?: any): any;
    textInput(...args: any[]): any;
    fieldWithControl(...args: any[]): any;
    optionValue(...args: any[]): any;
    optionLabel(...args: any[]): any;
    selectField(...args: any[]): any;
    segmentControl(...args: any[]): any;
    disclosureSection(...args: any[]): any;
    markCardPrimaryField(...args: any[]): any;
    cardSettingsDisclosureIn(...args: any[]): any;
    groupCardSettingsFields(...args: any[]): any;
    colorField(...args: any[]): any;
    toggleRow(label?: any, id?: any, checked?: any): any;
    cardMetadataValue(...args: any[]): any;
    cardLargeNumbersSupportsCardSize(...args: any[]): any;
    cardLargeNumbersMetadata(...args: any[]): any;
    cardLargeNumbersActiveForCardSize(...args: any[]): any;
    cardLargeNumbersHidePreviewLabel(...args: any[]): any;
    applyCardMetadataFields(...args: any[]): any;
    renderCardModeSelector(...args: any[]): any;
    renderCardLargeNumbersToggle(...args: any[]): any;
    syncCardLargeNumbersToggle(...args: any[]): any;
    renderCardEntityField(...args: any[]): any;
    renderCardTextField(...args: any[]): any;
    renderCardNumberField(...args: any[]): any;
    renderCardIconPicker(...args: any[]): any;
    renderCardOptionToggle(...args: any[]): any;
    renderCardIconPair(...args: any[]): any;
    renderCardActiveColorToggle(...args: any[]): any;
    renderBasicCardFields(...args: any[]): any;
    renderCardSegmentControl(...args: any[]): any;
    renderCardBackgroundControl(...args: any[]): any;
    cardSensorPreviewHtml(...args: any[]): any;
    cardBadgeLabelHtml(...args: any[]): any;
    cardIconHtml(...args: any[]): any;
    cardIconSlug(...args: any[]): any;
    cardBadgePreview(...args: any[]): any;
    condField(...args: any[]): any;
    createRangeSlider(...args: any[]): any;
}

export function createControlsFieldsFeature(
    cardRegistry: CardRegistry,
    sensorOptions: ConfigSensorOptionsFeature,
    shell: Pick<ControlsShellFeature, "createDisclosureChevron" | "showBanner">,
    requestApi: Pick<ApplicationApiFeature, "postNumber">,
    cardImages: CardImageService,
    renderUi: { renderPreview(): void },
): ControlsFieldsFeature {
    const { createDisclosureChevron } = shell;
    const { showBanner } = shell;
    const {
        cardLargeNumbersSupported,
        cardLargeNumbersEnabled,
        setSensorLargeNumbersEnabled,
    } = sensorOptions;
    // ── Settings helpers ───────────────────────────────────────────────────
    let nextCardId = 0;
    function makeCollapsibleCard(this: any, title?: any, bodyElement?: any, defaultCollapsed?: any, badgeElement?: any, actionElement?: any) {
        var card: any = document.createElement("div");
        card.className = "card";
        var header: any = document.createElement("div");
        header.className = "card-header";
        var h3: any = document.createElement("h3");
        const toggle = document.createElement("button");
        toggle.type = "button";
        toggle.textContent = title;
        toggle.setAttribute("aria-expanded", String(!defaultCollapsed));
        h3.appendChild(toggle);
        var rightWrap: any = document.createElement("div");
        rightWrap.className = "card-header-right";
        var chevron: any = createDisclosureChevron("card-chevron");
        if (badgeElement)
            rightWrap.appendChild(badgeElement);
        if (actionElement)
            rightWrap.appendChild(actionElement);
        rightWrap.appendChild(chevron);
        header.appendChild(h3);
        header.appendChild(rightWrap);
        var body: any = document.createElement("div");
        body.className = "card-body";
        body.id = "sp-card-body-" + ++nextCardId;
        toggle.setAttribute("aria-controls", body.id);
        body.appendChild(bodyElement);
        card.appendChild(header);
        card.appendChild(body);
        if (defaultCollapsed)
            card.classList.add("collapsed");
        header.onclick = () => {
            const collapsed = card.classList.toggle("collapsed");
            toggle.setAttribute("aria-expanded", String(!collapsed));
        };
        return card;
    }
    function fieldLabel(this: any, text?: any, forId?: any) {
        var el: any = document.createElement("label");
        el.className = "sp-field-label";
        el.textContent = text;
        if (forId)
            el.htmlFor = forId;
        return el;
    }
    function textInput(this: any, id?: any, value?: any, placeholder?: any) {
        var el: any = document.createElement("input");
        el.type = "text";
        el.className = "sp-input";
        if (id)
            el.id = id;
        el.value = value;
        el.placeholder = placeholder || "";
        return el;
    }
    function fieldWithControl(this: any, labelText?: any, inputId?: any, control?: any) {
        var field: any = document.createElement("div");
        field.className = "sp-field";
        field.appendChild(fieldLabel(labelText, inputId));
        if (control)
            field.appendChild(control);
        return field;
    }
    function optionValue(this: any, option?: any) {
        if (Array.isArray(option))
            return option[0];
        if (option && typeof option === "object")
            return option.value;
        return option;
    }
    function optionLabel(this: any, option?: any) {
        if (Array.isArray(option))
            return option[1];
        if (option && typeof option === "object")
            return option.label;
        return option;
    }
    function selectField(this: any, labelText?: any, inputId?: any, options?: any, value?: any, onChange?: any) {
        var select: any = document.createElement("select");
        select.className = "sp-select";
        if (inputId)
            select.id = inputId;
        (options || []).forEach(function (this: any, entry?: any) {
            var option: any = document.createElement("option");
            option.value = optionValue(entry);
            option.textContent = optionLabel(entry);
            select.appendChild(option);
        });
        select.value = value == null ? "" : String(value);
        if (onChange)
            select.addEventListener("change", onChange);
        return {
            field: fieldWithControl(labelText, inputId, select),
            select: select,
        };
    }
    function segmentControl(this: any, options?: any, value?: any, onSelect?: any, className?: any) {
        var segment: any = document.createElement("div");
        segment.className = className || "sp-segment";
        var buttons: any = {};
        (options || []).forEach(function (this: any, entry?: any) {
            var optValue: any = optionValue(entry);
            var button: any = document.createElement("button");
            button.type = "button";
            button.textContent = optionLabel(entry);
            button.classList.toggle("active", optValue === value);
            button.addEventListener("click", function (this: any) {
                for (var key in buttons)
                    buttons[key].classList.toggle("active", key === optValue);
                if (onSelect)
                    onSelect(optValue, button);
            });
            segment.appendChild(button);
            buttons[optValue] = button;
        });
        return {
            segment: segment,
            buttons: buttons,
        };
    }
    function disclosureSection(this: any, labelText?: any, inputId?: any, open?: any) {
        var panel: any = document.createElement("div");
        panel.className = "sp-disclosure" + (open ? " sp-open" : "");
        var button: any = document.createElement("button");
        button.type = "button";
        button.className = "sp-disclosure-button";
        if (inputId)
            button.id = inputId;
        button.setAttribute("aria-expanded", open ? "true" : "false");
        var label: any = document.createElement("span");
        label.textContent = labelText;
        button.appendChild(label);
        button.appendChild(createDisclosureChevron("sp-disclosure-chevron"));
        var section: any = document.createElement("div");
        section.className = "sp-disclosure-body";
        button.addEventListener("click", function (this: any) {
            open = !panel.classList.contains("sp-open");
            panel.classList.toggle("sp-open", open);
            button.setAttribute("aria-expanded", open ? "true" : "false");
        });
        panel.appendChild(button);
        panel.appendChild(section);
        return {
            panel: panel,
            button: button,
            section: section,
        };
    }
    function markCardPrimaryField(this: any, field?: any, kind?: any) {
        if (field && kind)
            field.setAttribute("data-sp-card-primary", kind);
        return field;
    }
    function cardSettingsDisclosureIn(this: any, panel?: any) {
        var children: any = panel ? Array.prototype.slice.call(panel.children || []) : [];
        for (var i: any = 0; i < children.length; i++) {
            var child: any = children[i];
            if (!child.classList || !child.classList.contains("sp-disclosure"))
                continue;
            var button: any = child.querySelector(".sp-disclosure-button");
            var label: any = button && button.firstElementChild;
            if (label && String(label.textContent || "").trim() === "Card Settings") {
                return {
                    panel: child,
                    button: button,
                    section: child.querySelector(".sp-disclosure-body"),
                };
            }
        }
        return null;
    }
    function groupCardSettingsFields(this: any, panel?: any, idPrefix?: any) {
        if (!panel)
            return null;
        var primaryKinds: any = {
            card: false,
            name: false,
            type: false,
            entity: false,
        };
        var movable: any = [];
        var firstDisclosure: any = null;
        Array.prototype.slice.call(panel.children || []).forEach(function (this: any, child?: any) {
            if (child.classList && child.classList.contains("sp-disclosure")) {
                if (!firstDisclosure)
                    firstDisclosure = child;
                return;
            }
            var kind: any = child.getAttribute && child.getAttribute("data-sp-card-primary");
            if (Object.prototype.hasOwnProperty.call(primaryKinds, kind) && !primaryKinds[kind]) {
                primaryKinds[kind] = true;
                return;
            }
            movable.push(child);
        });
        if (!movable.length)
            return cardSettingsDisclosureIn(panel);
        var disclosure: any = cardSettingsDisclosureIn(panel);
        if (!disclosure) {
            disclosure = disclosureSection("Card Settings", (idPrefix || "sp-inp-") + "card-settings", false);
            panel.insertBefore(disclosure.panel, firstDisclosure);
        }
        movable.forEach(function (this: any, child?: any) {
            disclosure.section.appendChild(child);
        });
        return disclosure;
    }
    function colorField(this: any, id?: any, value?: any, onChange?: any) {
        var row: any = document.createElement("div");
        row.className = "sp-color-row";
        var swatch: any = document.createElement("div");
        swatch.className = "sp-color-swatch";
        swatch.style.backgroundColor = "#" + (value.length === 6 ? value : "000000");
        var picker: any = document.createElement("input");
        picker.type = "color";
        picker.value = "#" + (value.length === 6 ? value : "000000");
        swatch.appendChild(picker);
        row.appendChild(swatch);
        var inp: any = document.createElement("input");
        inp.type = "text";
        inp.className = "sp-input";
        inp.id = id;
        inp.value = value;
        inp.placeholder = "6-digit hex e.g. 0073FF";
        row.appendChild(inp);
        picker.addEventListener("input", function (this: any) {
            var hex: any = this.value.replace("#", "").toUpperCase();
            inp.value = hex;
            swatch.style.backgroundColor = "#" + hex;
            onChange(hex);
        });
        inp.addEventListener("blur", function (this: any) {
            var hex: any = this.value.replace(/^#/, "").toUpperCase();
            if (/^[0-9A-F]{6}$/i.test(hex)) {
                swatch.style.backgroundColor = "#" + hex;
                picker.value = "#" + hex;
            }
            onChange(hex);
        });
        inp.addEventListener("keydown", function (this: any, e?: any) {
            if (e.key === "Enter")
                this.blur();
        });
        row._syncColor = function (this: any, hex?: any) {
            if (document.activeElement !== inp)
                inp.value = hex;
            swatch.style.backgroundColor = "#" + (hex.length === 6 ? hex : "000000");
            picker.value = "#" + (hex.length === 6 ? hex : "000000");
        };
        return row;
    }
    function toggleRow(this: any, label?: any, id?: any, checked?: any) {
        var row: any = document.createElement("div");
        row.className = "sp-toggle-row";
        var lbl: any = document.createElement("label");
        lbl.className = "sp-toggle-label";
        lbl.htmlFor = id;
        lbl.textContent = label;
        row.appendChild(lbl);
        var toggle: any = document.createElement("label");
        toggle.className = "sp-toggle";
        var inp: any = document.createElement("input");
        inp.type = "checkbox";
        inp.id = id;
        inp.checked = !!checked;
        var track: any = document.createElement("span");
        track.className = "sp-toggle-track";
        toggle.appendChild(inp);
        toggle.appendChild(track);
        row.appendChild(toggle);
        return { row: row, input: inp };
    }
    function cardMetadataValue(this: any, value?: any, b?: any, helpers?: any) {
        return typeof value === "function" ? value(b, helpers) : value;
    }
    function cardLargeNumbersSupportsCardSize(this: any, b?: any, helpers?: any, metadata?: any) {
        helpers = helpers || {};
        metadata = metadata || {};
        var large: any = metadata.largeNumbers || {};
        var cardSize: any = helpers.cardSize || 1;
        if (large.supportedCardSizes) {
            return large.supportedCardSizes.indexOf(cardSize) !== -1;
        }
        if (large.supportedCardSize) {
            return !!cardMetadataValue(large.supportedCardSize, b, helpers);
        }
        return cardSize === CARD_SIZE_LARGE;
    }
    function cardLargeNumbersMetadata(this: any, b?: any) {
        var typeDef: any = cardRegistry.definitions[(b && b.type) || ""] || null;
        return typeDef && typeDef.cardMetadata ? typeDef.cardMetadata : {};
    }
    function cardLargeNumbersActiveForCardSize(this: any, b?: any, helpers?: any, metadata?: any) {
        helpers = helpers || {};
        metadata = metadata || cardLargeNumbersMetadata(b);
        if (!cardLargeNumbersSupported(b) ||
            !cardLargeNumbersSupportsCardSize(b, helpers, metadata)) {
            return false;
        }
        if (largeNumbersExplicitlyDisabled(b && b.options))
            return false;
        var large: any = metadata.largeNumbers || {};
        var defaultEnabled: any = large.defaultEnabled;
        var defaultActive: any = typeof defaultEnabled === "function"
            ? !!defaultEnabled(b, helpers)
            : (helpers.cardSize || CARD_SIZE_SINGLE) === CARD_SIZE_LARGE;
        return defaultActive || cardLargeNumbersEnabled(b);
    }
    function cardLargeNumbersHidePreviewLabel(this: any, b?: any, helpers?: any, metadata?: any) {
        if (!cardLargeNumbersActiveForCardSize(b, helpers, metadata))
            return false;
        metadata = metadata || cardLargeNumbersMetadata(b);
        var large: any = metadata.largeNumbers || {};
        var cardSize: any = (helpers && helpers.cardSize) || 1;
        if (large.hideLabelCardSizes)
            return large.hideLabelCardSizes.indexOf(cardSize) !== -1;
        if (large.hideLabel)
            return !!cardMetadataValue(large.hideLabel, b, helpers || {});
        return false;
    }
    function applyCardMetadataFields(this: any, b?: any, helpers?: any, fields?: any) {
        fields = fields || {};
        for (var key in fields) {
            var value: any = cardMetadataValue(fields[key], b, helpers);
            b[key] = value;
            helpers.saveField(key, value);
        }
    }
    function renderCardModeSelector(this: any, panel?: any, b?: any, helpers?: any, metadata?: any) {
        metadata = metadata || {};
        var mode: any = metadata.mode || {};
        var field: any = helpers.selectField(mode.label || "Type", helpers.idPrefix + (mode.idSuffix || "mode"), cardMetadataValue(mode.options, b, helpers) || [], cardMetadataValue(mode.value, b, helpers) || "", function (this: any) {
            if (mode.onChange)
                mode.onChange.call(this, b, helpers);
        });
        panel.appendChild(field.field);
        markCardPrimaryField(field.field, "type");
        return field;
    }
    function renderCardLargeNumbersToggle(this: any, panel?: any, b?: any, helpers?: any, metadata?: any) {
        metadata = metadata || {};
        var large: any = metadata.largeNumbers || {};
        if (!large.showSettingForAnyCardSize && !cardLargeNumbersSupportsCardSize(b, helpers, metadata))
            return null;
        if (large.isVisible && !large.isVisible(b, helpers))
            return null;
        var toggle: any = helpers.toggleRow(cardMetadataValue(large.label, b, helpers) || "Large Numbers", helpers.idPrefix + (large.idSuffix || "large-numbers"), cardLargeNumbersActiveForCardSize(b, helpers, metadata));
        panel.appendChild(toggle.row);
        toggle.input.addEventListener("change", function (this: any) {
            setSensorLargeNumbersEnabled(b, this.checked);
            helpers.saveField("options", b.options);
            if (large.onChange)
                large.onChange.call(this, b, helpers);
        });
        return toggle;
    }
    function syncCardLargeNumbersToggle(this: any, toggle?: any, b?: any, helpers?: any, visible?: any) {
        if (!toggle)
            return;
        toggle.row.style.display = visible ? "" : "none";
        if (!visible && (cardLargeNumbersEnabled(b) || largeNumbersExplicitlyDisabled(b && b.options))) {
            b.options = setConfigOption(b.options, SENSOR_LARGE_NUMBERS_OPTION, false);
            b.options = setConfigOptionValue(b.options, SENSOR_LARGE_NUMBERS_OPTION, "");
            toggle.input.checked = false;
            helpers.saveField("options", b.options);
        }
    }
    function renderCardEntityField(this: any, panel?: any, b?: any, helpers?: any, metadata?: any) {
        metadata = metadata || {};
        var entity: any = metadata.entity || {};
        var bindName: any = Object.prototype.hasOwnProperty.call(entity, "bindName") ? entity.bindName : "entity";
        var value: any = entity.value != null ? cardMetadataValue(entity.value, b, helpers) : (bindName ? b[bindName] : "");
        var domains: any = cardMetadataValue(entity.domains, b, helpers) || [];
        var field: any = helpers.entityField(cardMetadataValue(entity.label, b, helpers) || "Entity", helpers.idPrefix + (entity.idSuffix || "entity"), value || "", cardMetadataValue(entity.placeholder, b, helpers) || "", domains, bindName, entity.rerender !== false, cardMetadataValue(entity.requiredMessage, b, helpers) || "");
        panel.appendChild(field.field);
        markCardPrimaryField(field.field, "entity");
        return field;
    }
    function renderCardTextField(this: any, panel?: any, b?: any, helpers?: any, metadata?: any) {
        metadata = metadata || {};
        var text: any = metadata.text || metadata;
        var hasBindName: any = Object.prototype.hasOwnProperty.call(text, "bindName");
        var bindName: any = hasBindName ? text.bindName : (text.field || "label");
        var value: any = text.value != null ? cardMetadataValue(text.value, b, helpers) : b[bindName];
        var control: any = helpers.textField(text.label || "Label", helpers.idPrefix + (text.idSuffix || bindName), value || "", cardMetadataValue(text.placeholder, b, helpers) || "", bindName, text.rerender !== false);
        panel.appendChild(control.field);
        return control;
    }
    function renderCardNumberField(this: any, panel?: any, b?: any, helpers?: any, metadata?: any) {
        metadata = metadata || {};
        var number: any = metadata.number || metadata;
        var inputId: any = helpers.idPrefix + (number.idSuffix || "number");
        var field: any = document.createElement("div");
        field.className = "sp-field";
        field.appendChild(helpers.fieldLabel(number.label || "Number", inputId));
        var input: any = document.createElement("input");
        input.type = "number";
        input.className = "sp-input";
        input.id = inputId;
        if (number.min != null)
            input.min = String(number.min);
        if (number.max != null)
            input.max = String(number.max);
        if (number.step != null)
            input.step = String(number.step);
        input.placeholder = number.placeholder || "";
        input.value = cardMetadataValue(number.value, b, helpers) || "";
        field.appendChild(input);
        panel.appendChild(field);
        return { field: field, input: input };
    }
    function renderCardIconPicker(this: any, panel?: any, b?: any, helpers?: any, metadata?: any) {
        metadata = metadata || {};
        var icon: any = metadata.icon || metadata;
        var fieldName: any = icon.field || "icon";
        var fallback: any = cardMetadataValue(icon.fallback, b, helpers) || "Auto";
        var currentValue: any = icon.value != null ? cardMetadataValue(icon.value, b, helpers) : (b[fieldName] || fallback);
        var picker: any = helpers.iconPickerField(helpers.idPrefix + (icon.pickerIdSuffix || fieldName + "-picker"), helpers.idPrefix + (icon.idSuffix || fieldName), currentValue, function (this: any, opt?: any) {
            b[fieldName] = opt || fallback;
            helpers.saveField(fieldName, b[fieldName]);
            if (icon.onChange)
                icon.onChange(b, helpers, b[fieldName]);
        }, icon.label || "Icon");
        panel.appendChild(picker);
        return picker;
    }
    function renderCardOptionToggle(this: any, panel?: any, b?: any, helpers?: any, metadata?: any) {
        metadata = metadata || {};
        var toggle: any = metadata.toggle || metadata;
        var row: any = helpers.toggleRow(toggle.label || "Enabled", helpers.idPrefix + (toggle.idSuffix || "toggle"), !!cardMetadataValue(toggle.checked, b, helpers));
        panel.appendChild(row.row);
        row.input.addEventListener("change", function (this: any) {
            if (toggle.onChange)
                toggle.onChange.call(this, b, helpers, this.checked);
        });
        return row;
    }
    function renderCardIconPair(this: any, panel?: any, b?: any, helpers?: any, offMetadata?: any, onMetadata?: any) {
        return {
            off: helpers.renderCardIconPicker(panel, b, helpers, offMetadata),
            on: helpers.renderCardIconPicker(panel, b, helpers, onMetadata),
        };
    }
    function renderCardActiveColorToggle(this: any, panel?: any, b?: any, helpers?: any, metadata?: any, setEnabled?: any) {
        return helpers.renderCardOptionToggle(panel, b, helpers, Object.assign({}, metadata, {
            onChange: function (this: any, button?: any, cardHelpers?: any, checked?: any) {
                setEnabled(button, checked);
                cardHelpers.saveField("options", button.options);
            },
        }));
    }
    function renderBasicCardFields(this: any, panel?: any, b?: any, helpers?: any, metadata?: any, options?: any) {
        options = options || {};
        if (options.entity !== false && metadata.entity) {
            helpers.renderCardEntityField(panel, b, helpers, metadata);
        }
        if (options.label !== false && metadata.labelField) {
            helpers.renderCardTextField(panel, b, helpers, metadata.labelField);
        }
        if (options.icon !== false && metadata.icon) {
            helpers.renderCardIconPicker(panel, b, helpers, metadata.icon);
        }
        if (options.iconPair !== false && (metadata.iconOff || metadata.iconOn)) {
            renderCardIconPair(panel, b, helpers, metadata.iconOff, metadata.iconOn);
        }
    }
    function renderCardSegmentControl(this: any, panel?: any, b?: any, helpers?: any, metadata?: any) {
        metadata = metadata || {};
        var segment: any = metadata.segment || metadata;
        var control: any = helpers.segmentControl(segment.options || [], cardMetadataValue(segment.value, b, helpers) || "", function (this: any, value?: any, button?: any) {
            if (segment.onSelect)
                segment.onSelect(b, helpers, value, button, control);
        });
        panel.appendChild(helpers.fieldWithControl(segment.label || "Type", segment.inputId || null, control.segment));
        if (segment.primary)
            markCardPrimaryField(control.segment.parentNode, segment.primary === true ? "type" : segment.primary);
        return control;
    }
    // Source changes rebuild the editor but keep the same draft button. Route
    // completion to its latest picker and keep later colour/image choices.
    interface BackgroundDraft {
        revision: number;
        pending?: Promise<boolean>;
        receive?: (item: CardImageItem, revision: number) => void;
        syncActions?: () => void;
    }
    const backgroundDrafts = new WeakMap<object, BackgroundDraft>();
    function renderCardBackgroundControl(this: any, panel?: any, b?: any, helpers?: any) {
        if (!cardBackgroundSupported(b))
            return null;
        var field: any = document.createElement("div");
        field.className = "sp-field sp-card-bg-field";
        var preview: any = document.createElement("div");
        preview.className = "sp-card-bg-preview";
        field.appendChild(preview);
        var select: any = document.createElement("select");
        select.className = "sp-select";
        select.id = helpers.idPrefix + "bg-image";
        select.setAttribute("aria-label", "Card image");
        field.appendChild(select);
        var actions: any = document.createElement("div");
        actions.className = "sp-card-bg-actions";
        var upload: any = document.createElement("input");
        upload.type = "file";
        upload.accept = "image/*";
        upload.className = "sp-card-bg-file";
        var uploadBtn: any = document.createElement("button");
        uploadBtn.type = "button";
        uploadBtn.className = "sp-action-btn sp-primary-btn";
        uploadBtn.innerHTML = '<span class="mdi mdi-plus" aria-hidden="true"></span>Upload';
        var deleteBtn: any = document.createElement("button");
        deleteBtn.type = "button";
        deleteBtn.className = "sp-action-btn sp-secondary-btn sp-card-bg-delete-btn";
        deleteBtn.innerHTML = '<span class="mdi mdi-trash-can-outline" aria-hidden="true"></span>';
        deleteBtn.setAttribute("aria-label", "Delete image");
        deleteBtn.title = "Delete image";
        actions.append(upload, uploadBtn, deleteBtn);
        field.appendChild(actions);
        var availability: any = createCardImageStorageBanner();
        field.appendChild(availability);
        const selectedImage = () => cardBackgroundImage(b);
        let loading = false;
        let loaded = false;
        const draft: BackgroundDraft = backgroundDrafts.get(b) ?? { revision: 0 };
        backgroundDrafts.set(b, draft);
        let deleting = false;
        const syncActions = () => {
            const uploading = !!draft.pending;
            const available = loaded && cardImages.info().available;
            select.disabled = !available || deleting;
            uploadBtn.hidden = !available || uploading || deleting;
            deleteBtn.hidden = !available || !selectedImage() || uploading || deleting;
            upload.disabled = !available || uploading || deleting;
            actions.hidden = uploadBtn.hidden && deleteBtn.hidden;
        };
        const refreshPreview = () => {
            const id = selectedImage();
            preview.style.backgroundImage = id ? "url('" + cardImageUrl(id) + "')" : "";
            preview.classList.toggle("sp-card-bg-preview-empty", !id);
            const iconName = iconSlug(b.icon && b.icon !== "Auto" ? b.icon : "gesture-tap-button");
            preview.innerHTML = '<span class="sp-card-bg-preview-icon mdi mdi-' + iconName + '"></span>' +
                '<span class="sp-card-bg-preview-title">' + escHtml(b.label || b.entity || "Configure") + '</span>';
            syncActions();
        };
        const setBackground = (value: unknown) => {
            if (!cardImages.info().available && normalizeCardBackgroundImageId(value)) return;
            draft.revision++;
            setCardBackgroundImage(b, normalizeCardBackgroundImageId(value));
            helpers.saveField("options", b.options);
            select.value = selectedImage();
            refreshPreview();
            renderUi.renderPreview();
            helpers.onBackgroundChange?.();
        };
        const addImage = (item: CardImageItem) => select.add(new Option(item.name || item.id, item.id));
        const fillSelect = (items: readonly CardImageItem[]) => {
            const current = selectedImage();
            const info = cardImages.info();
            syncCardImageStorageBanner(availability, info);
            select.replaceChildren(new Option("No image", ""));
            items.forEach(addImage);
            if (current && !items.some((item) => item.id === current)) {
                select.add(new Option(current + " (missing)", current));
            }
            select.value = current;
            refreshPreview();
        };
        select.addEventListener("change", function (this: HTMLSelectElement) { setBackground(this.value); });
        draft.syncActions = syncActions;
        draft.receive = (item, revision) => {
            if (!helpers.isCurrentDraft() || !cardBackgroundSupported(b)) return;
            if (field.isConnected && !Array.from(select.options as HTMLOptionsCollection).some(option => option.value === item.id))
                addImage(item);
            if (revision === draft.revision) setBackground(item.id);
        };
        uploadBtn.addEventListener("click", () => upload.click());
        upload.addEventListener("change", () => {
            if (!cardImages.info().available || draft.pending || deleting) return;
            const file = upload.files && upload.files[0];
            if (!file) return;
            const revision = draft.revision;
            draft.pending = cardImages.upload(file).then((item) => {
                draft.receive?.(item, revision);
                return true;
            }).catch((error) => {
                if (helpers.isCurrentDraft()) showBanner(error?.message || "Could not upload image.", "error");
                return false;
            }).finally(() => {
                upload.value = "";
                delete draft.pending;
                draft.syncActions?.();
            });
            syncActions();
        });
        // A deletion clears references across the entire panel. Keep Save
        // blocked even if the editor is rebuilt before the device replies.
        const trackDeletion = (pending: Promise<boolean>) => {
            deleting = true;
            helpers.onImageDeletion(true);
            syncActions();
            const finished = () => {
                deleting = false;
                helpers.onImageDeletion(false);
                if (field.isConnected) syncActions();
            };
            void pending.then(finished, finished);
        };
        if (cardImages.pendingDeletion) trackDeletion(cardImages.pendingDeletion);
        deleteBtn.addEventListener("click", () => {
            if (!cardImages.info().available || draft.pending || deleting) return;
            const id = selectedImage();
            if (!id) return;
            const used = cardImages.countUsage(id);
            if (used && !window.confirm("This image is used by " + used + " card" + (used === 1 ? "" : "s") + ". Delete it anyway?"))
                return;
            const pending = cardImages.deleteSafely(id);
            trackDeletion(pending);
            void pending.then(
                () => showBanner("Image deleted.", "success"),
                error => showBanner(error?.message || "Could not delete image.", "error"),
            );
        });
        // Ordinary edits never need the library. Populate it on first use,
        // then refresh just the draft label and icon when reopening the tab.
        const load = async () => {
            if (loading) return;
            if (loaded) return refreshPreview();
            loading = true;
            let items: readonly CardImageItem[];
            try {
                items = await cardImages.list();
                loaded = true;
            } catch {
                items = [];
            } finally {
                loading = false;
            }
            if (field.isConnected) fillSelect(items);
        };
        syncActions();
        panel.appendChild(field);
        return { field, load, pendingUpload: () => draft.pending, clear: () => {
            if (selectedImage()) setBackground("");
            else draft.revision++;
        } };
    }
    function cardSensorPreviewHtml(this: any, b?: any, helpers?: any, value?: any, unit?: any, extraClass?: any, valueClass?: any) {
        var className: any = "sp-sensor-preview" + (extraClass ? " " + extraClass : "") +
            (cardLargeNumbersActiveForCardSize(b, helpers) ? " sp-sensor-preview-large" : "");
        return '<span class="' + className + '">' +
            '<span class="sp-sensor-value' + (valueClass ? " " + valueClass : "") + '">' + helpers.escHtml(value) + '</span>' +
            (unit != null ? '<span class="sp-sensor-unit">' + helpers.escHtml(unit) + '</span>' : "") +
            '</span>';
    }
    function cardBadgeLabelHtml(this: any, helpers?: any, label?: any, _badgeIcon?: any, sublabel?: string) {
        const rowClass = sublabel ? "sp-btn-label-row sp-card-label-stack" : "sp-btn-label-row";
        return '<span class="' + rowClass + '"><span class="sp-btn-label">' +
            helpers.escHtml(label) + '</span>' +
            (sublabel ? '<span class="sp-card-sublabel sp-card-sublabel-line">' + helpers.escHtml(sublabel) + '</span>' : '') +
            '</span>';
    }
    function cardIconHtml(this: any, iconSlugName?: any, extraHtml?: any) {
        return '<span class="sp-btn-icon mdi mdi-' + iconSlugName + '"></span>' + (extraHtml || "");
    }
    function cardIconSlug(this: any, b?: any, helpers?: any, fallback?: any, field?: any) {
        field = field || "icon";
        var value: any = b && b[field];
        if (value && value !== "Auto")
            return iconSlug(value);
        return iconSlug(cardMetadataValue(fallback, b, helpers) || "Auto");
    }
    function cardBadgePreview(this: any, b?: any, helpers?: any, options?: any) {
        options = options || {};
        return {
            iconHtml: cardIconHtml(cardIconSlug(b, helpers, options.iconFallback, options.iconField), options.iconExtraHtml || ""),
            labelHtml: cardBadgeLabelHtml(helpers, options.label || "Configure", options.badge, options.sublabel),
            labelEditable: options.labelEditable !== false,
        };
    }
    function condField(this: any) {
        var el: any = document.createElement("div");
        el.className = "sp-cond-field";
        return el;
    }
    function createRangeSlider(this: any, label?: any, initial?: any, postName?: any, percentInputId?: string) {
        const wrap = document.createElement("div");
        wrap.className = "sp-field";
        wrap.appendChild(fieldLabel(label, percentInputId));
        const row = document.createElement("div");
        row.className = "sp-range-row";
        const range = document.createElement("input");
        range.type = "range";
        range.className = "sp-range";
        range.min = percentInputId ? "1" : "10";
        range.max = "100";
        range.step = percentInputId ? "1" : "5";
        range.value = String(initial);
        range.setAttribute("aria-label", label);
        const val = document.createElement("span");
        val.className = "sp-range-val";
        function postValue() {
            if (typeof postName === "function")
                postName(range.value);
            else if (postName)
                requestApi.postNumber(postName, range.value);
        }
        const percent = percentInputId ? document.createElement("input") : null;
        if (percent && percentInputId) {
            percent.id = percentInputId;
            percent.type = "number";
            percent.inputMode = "numeric";
            percent.className = "sp-input sp-percent-input";
            percent.min = range.min;
            percent.max = range.max;
            percent.step = range.step;
            percent.required = true;
            percent.setAttribute("aria-label", label + " (%)");
            percent.value = range.value;
            val.append(percent, "%");
            percent.addEventListener("change", () => {
                if (percent.validity.valid) {
                    range.value = percent.value;
                    postValue();
                }
                percent.value = range.value;
            });
            percent.addEventListener("blur", () => { percent.value = range.value; });
            percent.addEventListener("keydown", event => {
                if (event.key === "Enter") percent.blur();
            });
        } else {
            val.textContent = initial + "%";
        }
        function setValue(value: number | string) {
            range.value = String(value);
            if (percent) {
                if (document.activeElement !== percent) percent.value = range.value;
            } else {
                val.textContent = range.value + "%";
            }
        }
        range.addEventListener("input", () => setValue(range.value));
        range.addEventListener("change", postValue);
        row.append(range, val);
        wrap.appendChild(row);
        return { wrap, range, val, setValue };
    }
    return {
        makeCollapsibleCard, fieldLabel, textInput, fieldWithControl, optionValue, optionLabel,
        selectField, segmentControl, disclosureSection, markCardPrimaryField,
        cardSettingsDisclosureIn, groupCardSettingsFields, colorField, toggleRow,
        cardMetadataValue, cardLargeNumbersSupportsCardSize, cardLargeNumbersMetadata,
        cardLargeNumbersActiveForCardSize, cardLargeNumbersHidePreviewLabel,
        applyCardMetadataFields, renderCardModeSelector, renderCardLargeNumbersToggle,
        syncCardLargeNumbersToggle, renderCardEntityField, renderCardTextField,
        renderCardNumberField, renderCardIconPicker, renderCardOptionToggle,
        renderCardIconPair, renderCardActiveColorToggle, renderBasicCardFields,
        renderCardSegmentControl, renderCardBackgroundControl, cardSensorPreviewHtml, cardBadgeLabelHtml,
        cardIconHtml, cardIconSlug, cardBadgePreview, condField, createRangeSlider,
    };
}
