import { state } from "../state/app_instance";
import { ENTITY_CATALOG } from "../generated/entity_catalog";
import { entityStateKeys } from "../state/event_state";
import type { HomeAssistantEntityRecord } from "../model/entity_catalog";
import type { ConfigConfirmationOptionsFeature } from "./config_confirmation_options";
import { UnsupportedEntityCatalogProtocolError, type EntityCatalogClient } from "./entity_catalog";

type EntityDefinition = {
    readonly domain?: string;
    readonly name?: string;
    readonly template?: string;
    readonly objectIds?: readonly string[];
};

const entityDefinitions = ENTITY_CATALOG.entities as unknown as Readonly<Record<string, EntityDefinition>>;

// The picker shows a friendly name after selection. Save the underlying ID.
export function entityValue(input?: (HTMLInputElement & {
    _entityDisplayValue?: string;
    _entityValue?: string;
}) | null): string {
    if (!input) return "";
    return input.value === input._entityDisplayValue ? input._entityValue ?? "" : input.value;
}

export interface EntityPickerOptions {
    readonly catalogQuery?: string;
}

export interface EntityStateDependencies {
    readonly actionCardStateEntity: ConfigConfirmationOptionsFeature["actionCardStateEntity"];
    readonly totalSlots: () => number;
    readonly clockBarTemperatureEntities: () => any[];
    readonly textInput: (id: any, value: any, placeholder: any) => any;
    readonly entityCatalog?: EntityCatalogClient;
}

export function createEntityStateFeature(dependencies: EntityStateDependencies) {
    const { actionCardStateEntity, clockBarTemperatureEntities } = dependencies;
    const entityCatalog = dependencies.entityCatalog;
    // ── Entity State Helpers ───────────────────────────────────────────────
    function uniquePush(this: any, list?: any, value?: any) {
        if (value && list.indexOf(value) === -1)
            list.push(value);
    }
    function entityDef(this: any, key?: any) {
        return entityDefinitions[String(key)] || {};
    }
    function entityName(this: any, key?: any) {
        return entityDef(key).name || "";
    }
    function entityNameForSlot(this: any, key?: any, slot?: any) {
        return String(entityDef(key).template || "").replace("{slot}", String(slot));
    }
    function entityObjectIds(this: any, key?: any) {
        return (entityDef(key).objectIds || []).slice();
    }
    function entityLookupNames(this: any, key?: any) {
        var names: any = [];
        uniquePush(names, entityName(key));
        entityObjectIds(key).forEach(function (this: any, objectId?: any) { uniquePush(names, objectId); });
        return names;
    }
    function entityStateItem(this: any, key?: any) {
        var def: any = entityDef(key);
        return [def.domain, def.name];
    }
    function entityStateItems(this: any, keys?: any) {
        return keys.map(entityStateItem);
    }
    function entityStateItemsForSlots(this: any, keys?: any) {
        var items: any = [];
        for (var i: any = 1; i <= dependencies.totalSlots(); i++) {
            keys.forEach(function (this: any, key?: any) {
                items.push([entityDef(key).domain, entityNameForSlot(key, i)]);
            });
        }
        return items;
    }
    function esphomeObjectId(this: any, value?: any) {
        return String(value || "").replace(/./g, function (this: any, ch?: any) {
            if (ch === " ")
                return "_";
            var lower: any = ch.toLowerCase();
            if ((lower >= "a" && lower <= "z") || (ch >= "0" && ch <= "9") || ch === "-" || ch === "_")
                return lower;
            return "_";
        });
    }
    function parseEntityId(this: any, value?: any) {
        var id: any = String(value || "");
        if (!id)
            return null;
        if (id.indexOf("/") !== -1) {
            var parts: any = id.split("/");
            if (parts.length < 2 || !parts[0] || !parts[parts.length - 1])
                return null;
            return {
                raw: id,
                domain: parts[0],
                name: parts[parts.length - 1],
                objectId: esphomeObjectId(parts[parts.length - 1]),
                path: "/" + parts.map(encodeURIComponent).join("/"),
            };
        }
        var dash: any = id.indexOf("-");
        if (dash <= 0)
            return null;
        return {
            raw: id,
            domain: id.substring(0, dash),
            objectId: id.substring(dash + 1),
            path: "/" + encodeURIComponent(id.substring(0, dash)) + "/" + encodeURIComponent(id.substring(dash + 1)),
        };
    }
    function parseHomeAssistantEntity(this: any, value?: any) {
        var text: any = String(value || "").trim();
        var dot: any = text.indexOf(".");
        if (dot <= 0 || dot >= text.length - 1)
            return null;
        return {
            id: text,
            domain: text.substring(0, dot),
            objectId: text.substring(dot + 1),
        };
    }
    function titleFromEntityId(this: any, entityId?: any) {
        var parsed: any = parseHomeAssistantEntity(entityId);
        if (!parsed)
            return entityId;
        return parsed.objectId.replace(/_/g, " ").replace(/\b\w/g, function (this: any, ch?: any) {
            return ch.toUpperCase();
        });
    }
    function rememberEntityName(this: any, entityId?: any, name?: any) {
        var parsed: any = parseHomeAssistantEntity(entityId);
        if (!parsed || !name)
            return;
        if (!state.entityNames[parsed.id])
            state.entityNames[parsed.id] = [];
        uniquePush(state.entityNames[parsed.id], String(name));
    }
    function rememberEntityRecord(this: any, record?: any) {
        if (!record || !record.entity_id)
            return;
        rememberEntityName(record.entity_id, record.name || titleFromEntityId(record.entity_id));
        if (!state.entityCatalogRecords)
            state.entityCatalogRecords = {};
        state.entityCatalogRecords[record.entity_id] = record;
    }
    function rememberConfiguredButtonEntities(this: any, button?: any) {
        if (!button)
            return;
        var label: any = button.label || "";
        if (button.entity)
            rememberEntityName(button.entity, label || titleFromEntityId(button.entity));
        if (button.sensor && parseHomeAssistantEntity(button.sensor)) {
            rememberEntityName(button.sensor, label || titleFromEntityId(button.sensor));
        }
        if (button.type === "action") {
            var stateEntity: any = actionCardStateEntity(button);
            if (stateEntity)
                rememberEntityName(stateEntity, titleFromEntityId(stateEntity));
        }
    }
    function rememberConfiguredEntities(this: any) {
        for (var i: any = 0; i < state.buttons.length; i++)
            rememberConfiguredButtonEntities(state.buttons[i]);
        for (var slot in state.subpages) {
            var sp: any = state.subpages[slot];
            if (!sp || !sp.buttons)
                continue;
            for (var bi: any = 0; bi < sp.buttons.length; bi++)
                rememberConfiguredButtonEntities(sp.buttons[bi]);
        }
        rememberEntityName(state.indoorEntity, "Indoor Temperature");
        rememberEntityName(state.outdoorEntity, "Outdoor Temperature");
        clockBarTemperatureEntities().forEach(function (this: any, entityId?: any, index?: any) {
            rememberEntityName(entityId, "Clock Bar Temperature " + (index + 1));
        });
        rememberEntityName(state.presenceEntity, "Presence Sensor");
        rememberEntityName(state.coverArtMediaPlayerEntity, "Media Player");
        rememberEntityName(state.coverArtSecondaryMediaPlayerEntity, "External Source Media Player");
    }
    function optionLabelForEntity(this: any, entityId?: any) {
        var names: any = state.entityNames[entityId] || [];
        if (!names.length)
            return titleFromEntityId(entityId);
        return names.join(" / ");
    }
    function entitySuggestions(domains: readonly string[], query: string, ids: Set<string>) {
        const records = state.entityCatalogRecords;
        const suggestions = [];
        for (const id of ids) {
            const parsed = parseHomeAssistantEntity(id);
            if (!parsed || (domains.length && !domains.includes(parsed.domain))) continue;
            const record = records[id];
            if (record?.hidden || record?.disabled) continue;
            const name = record?.name || optionLabelForEntity(id);
            const label = name === id ? titleFromEntityId(id) : name;
            const location = (record?.area_name || "").trim();
            const device = (record?.device_name || "").trim();
            if (query && ![id, label, location, device, record?.mirror_source_entity_id]
                .some(value => value?.toLowerCase().includes(query))) continue;
            suggestions.push({ value: id, label, location, device });
        }
        return suggestions.sort((a, b) => Number(!a.location) - Number(!b.location)
            || a.location.localeCompare(b.location) || a.label.localeCompare(b.label) || a.value.localeCompare(b.value));
    }
    let nextPickerId = 0;
    function ensureEntityDropdown(this: any, input?: any) {
        if (!input || input._entityDropdown || !input.parentNode)
            return;
        var wrap: any = document.createElement("div");
        wrap.className = "sp-entity-input-wrap";
        input.parentNode.insertBefore(wrap, input);
        wrap.appendChild(input);
        var dropdown: any = document.createElement("div");
        dropdown.className = "sp-entity-dropdown";
        dropdown.id = "sp-entity-list-" + ++nextPickerId;
        dropdown.setAttribute("role", "listbox");
        input.setAttribute("role", "combobox");
        input.setAttribute("aria-autocomplete", "list");
        input.setAttribute("aria-expanded", "false");
        input.setAttribute("aria-controls", dropdown.id);
        // Pressing a heading should not blur the field.
        dropdown.addEventListener("mousedown", (event: MouseEvent) => event.preventDefault());
        wrap.appendChild(dropdown);
        input._entityDropdown = dropdown;
    }
    function cancelEntitySearch(input: any) {
        clearTimeout(input._remoteEntityTimer);
        input._remoteEntityAbort?.abort();
        input._remoteEntityAbort = null;
        input._remoteEntityKey = "";
        input._entityIds = undefined;
        input._catalogNeedsUpdate = false;
        input._remoteEntityLoading = false;
    }
    function closeEntityDropdown(input: any) {
        if (!input) return;
        cancelEntitySearch(input);
        input._entityHint?.remove();
        input.removeAttribute("aria-activedescendant");
        input.setAttribute("aria-expanded", "false");
        const list = input._entityDropdown;
        if (list) {
            list.classList.remove("sp-open");
            list.onscroll = null;
            list.replaceChildren();
        }
    }
    function pickerHasFocus(input: any): boolean {
        return document.activeElement === input || !!input._entityDropdown?.contains(document.activeElement);
    }
    function showSelectedEntityLabel(input: any) {
        if (!pickerHasFocus(input) && input._entityValue && input.value === input._entityValue)
            input.value = input._entityDisplayValue;
    }
    function scheduleEntitySearch(input: any, query: string) {
        if (!entityCatalog) return;
        const domains: string[] = input._entityDomains.slice();
        const key = JSON.stringify([query, domains]);
        if (input._remoteEntityKey === key) return;
        cancelEntitySearch(input);
        input._remoteEntityKey = key;
        input._remoteEntityLoading = true;
        const controller = input._remoteEntityAbort = new AbortController();
        const active = () => !controller.signal.aborted && pickerHasFocus(input);
        input._remoteEntityTimer = setTimeout(async () => {
            // Let the previous request finish polling before opening another page on the panel.
            await input._remoteEntityRequest;
            if (!active()) return;
            const ids = new Set<string>();
            function addRecords(records: HomeAssistantEntityRecord[]) {
                if (!active()) return;
                for (const record of records) {
                    if (ids.has(record.entity_id)) continue;
                    rememberEntityRecord(record);
                    ids.add(record.entity_id);
                }
                input._entityIds = ids;
            }
            input._remoteEntityRequest = entityCatalog.search(query, domains, {
                signal: controller.signal,
                onPage(records) {
                    if (!active()) return;
                    addRecords(records);
                    refreshEntityDatalist(input, true);
                },
            }).then(addRecords).catch(error => {
                if (!active()) return;
                input._entityIds = undefined;
                input._catalogNeedsUpdate = error instanceof UnsupportedEntityCatalogProtocolError;
            });
            await input._remoteEntityRequest;
            if (!active()) return;
            input._remoteEntityLoading = false;
            refreshEntityDatalist(input, true);
        }, 180);
    }
    function refreshEntityDatalist(this: any, input?: any, preserveSelection = false) {
        if (!input || !pickerHasFocus(input)) return;
        ensureEntityDropdown(input);
        var dropdown: any = input._entityDropdown;
        if (!dropdown)
            return;
        if (input._entitySuppressDropdown) {
            closeEntityDropdown(input);
            return;
        }
        const catalogQuery = input._entityPickerOptions.catalogQuery;
        const typedQuery = input._entityBrowsing ? "" : input.value.trim();
        const remoteQuery = catalogQuery ?? typedQuery;
        const scroll = dropdown.scrollTop;
        const activeOptionId = preserveSelection ? input.getAttribute("aria-activedescendant") : null;
        const previousCount = scroll ? dropdown.querySelectorAll(".sp-entity-option").length : 0;
        input.removeAttribute("aria-activedescendant");
        dropdown.replaceChildren();
        input._entityHint?.remove();
        scheduleEntitySearch(input, remoteQuery);
        const query = typedQuery.toLowerCase();
        const catalogIds = input._entityIds;
        // Keep manual entry free of suggestions until this search returns live data.
        if (!catalogIds) {
            dropdown.classList.remove("sp-open");
            dropdown.onscroll = null;
            input.setAttribute("aria-expanded", "false");
            if (!input._remoteEntityLoading) {
                // Keep the setup button outside the listbox so it can receive focus.
                const hint = document.createElement("div");
                hint.className = "sp-entity-dropdown sp-open sp-entity-catalog-status sp-entity-catalog-setup";
                const message = document.createElement("p");
                message.textContent = input._catalogNeedsUpdate
                    ? "Update the EspControl Companion in Home Assistant to enable related entities to be automatically listed"
                    : "Install the EspControl Companion in Home Assistant to enable related entities to be automatically listed";
                const button = document.createElement("button");
                button.type = "button";
                button.textContent = input._catalogNeedsUpdate ? "Update EspControl Companion" : "Install EspControl Companion";
                button.addEventListener("click", () => {
                    window.open("https://github.com/jtenniswood/espcontrol-assistant", "_blank", "noopener,noreferrer");
                });
                hint.append(message, button);
                // Keep the prompt visible until the click in browsers that don't focus buttons.
                button.addEventListener("mousedown", event => event.preventDefault());
                button.addEventListener("blur", () => {
                    closeEntityDropdown(input);
                    showSelectedEntityLabel(input);
                });
                dropdown.after(hint);
                input._entityHint = hint;
            }
            return;
        }
        const items = entitySuggestions(input._entityDomains, query, catalogIds);
        const groups = document.createElement("div");
        dropdown.appendChild(groups);
        const activeIndex = activeOptionId
            ? items.findIndex(item => dropdown.id + "-" + item.value === activeOptionId)
            : -1;
        let group: HTMLElement;
        let currentArea: string | undefined;
        let rendered = 0;
        function appendOptions() {
            // Bound the initial DOM work even on installations with thousands
            // of sensors. Filtering always searches the entire result set.
            const end = Math.min(items.length, Math.max(activeIndex + 1, previousCount, rendered + 80));
            for (; rendered < end; rendered++) {
                const item = items[rendered]!;
                if (currentArea !== item.location) {
                    currentArea = item.location;
                    group = document.createElement("div");
                    group.setAttribute("role", "group");
                    const heading = document.createElement("div");
                    heading.className = "sp-entity-area";
                    heading.textContent = currentArea || "No area";
                    group.setAttribute("aria-label", heading.textContent);
                    group.appendChild(heading);
                    groups.appendChild(group);
                }
                const option = document.createElement("button");
                option.type = "button";
                option.className = "sp-entity-option";
                option.id = dropdown.id + "-" + item.value;
                option.tabIndex = -1;
                option.setAttribute("role", "option");
                const name = document.createElement("span");
                name.className = "sp-entity-option-name";
                name.textContent = item.label;
                option.appendChild(name);
                if (item.device) {
                    const device = document.createElement("span");
                    device.className = "sp-entity-option-device";
                    device.textContent = item.device;
                    option.appendChild(device);
                }
                if (option.id === activeOptionId) {
                    option.setAttribute("aria-selected", "true");
                    input.setAttribute("aria-activedescendant", option.id);
                }
                option.addEventListener("click", () => {
                    input._entitySuppressDropdown = true;
                    input._entityValue = item.value;
                    input._entityDisplayValue = item.label;
                    input.value = item.value;
                    rememberEntityName(item.value, item.label || titleFromEntityId(item.value));
                    input.dispatchEvent(new Event("input", { bubbles: true }));
                    input.dispatchEvent(new Event("change", { bubbles: true }));
                    closeEntityDropdown(input);
                    input._entitySuppressDropdown = false;
                    input.blur();
                });
                group.appendChild(option);
            }
        }
        appendOptions();
        dropdown.onscroll = () => {
            if (rendered < items.length && dropdown.scrollTop + dropdown.clientHeight >= dropdown.scrollHeight - 100)
                appendOptions();
        };
        if (input._remoteEntityLoading) {
            var loading: any = document.createElement("div");
            loading.className = "sp-entity-catalog-status";
            loading.textContent = query ? "Searching Home Assistant…" : "Loading entities…";
            dropdown.appendChild(loading);
        } else if (!items.length) {
            var empty: any = document.createElement("div");
            empty.className = "sp-entity-catalog-status";
            empty.textContent = "No matching Home Assistant entities.";
            dropdown.appendChild(empty);
        }
        const wasOpen = dropdown.classList.contains("sp-open");
        dropdown.classList.add("sp-open");
        input.setAttribute("aria-expanded", "true");
        dropdown.scrollTop = scroll;
        if (!wasOpen) input.parentElement.scrollIntoView({ block: "nearest", inline: "nearest" });
    }
    function attachEntitySuggestions(this: any, input?: any, domains?: any, options: EntityPickerOptions = {}) {
        if (!input || input._entitySuggestionsAttached) return input;
        input._entityDomains = domains || [];
        input._entityPickerOptions = options;
        input._entitySuggestionsAttached = true;
        input._remoteEntityKey = "";
        // Build the wrapper after the caller attaches the field. Moving an
        // already focused input into it would interrupt the first keystroke.
        queueMicrotask(() => ensureEntityDropdown(input));
        function openPicker() {
            ensureEntityDropdown(input);
            if (input._entityValue && input.value === input._entityDisplayValue) {
                input.value = input._entityValue;
                input.select();
            }
            // Browsing an already configured field must not change its ID.
            if (!input._entityDropdown.classList.contains("sp-open")) input._entityBrowsing = true;
            input._entityDropdown.scrollTop = 0;
            refreshEntityDatalist(input);
        }
        input.addEventListener("focus", openPicker);
        input.addEventListener("click", () => {
            if (!input._entityDropdown?.classList.contains("sp-open")) openPicker();
        });
        input.addEventListener("input", () => {
            if (input._entityValue && input.value !== input._entityValue) {
                input._entityValue = "";
                input._entityDisplayValue = "";
            }
            input._entityBrowsing = false;
            if (input._entityDropdown) input._entityDropdown.scrollTop = 0;
            refreshEntityDatalist(input);
        });
        function closeAfterBlur() {
            if (pickerHasFocus(input)) return;
            // Collapsing the inline list moves nearby controls. Keep the pressed
            // control in place until the browser has delivered its click.
            if (document.body.matches(":active")) {
                requestAnimationFrame(closeAfterBlur);
                return;
            }
            closeEntityDropdown(input);
            showSelectedEntityLabel(input);
        }
        input.addEventListener("blur", (event: FocusEvent) => {
            if (!input._entityHint?.contains(event.relatedTarget)) closeAfterBlur();
        });
        input.addEventListener("keydown", (event: KeyboardEvent) => {
            const list: HTMLElement = input._entityDropdown;
            if (!list?.classList.contains("sp-open")) {
                if (event.key !== "Escape" || !input._entityHint?.isConnected) return;
            }
            if (event.key === "Escape") {
                event.preventDefault();
                closeEntityDropdown(input);
                return;
            }
            if (event.key !== "Enter" && event.key !== "ArrowDown" && event.key !== "ArrowUp") return;
            const selected = list.querySelector<HTMLElement>('[aria-selected="true"]');
            if (event.key === "Enter") {
                if (selected) {
                    event.preventDefault();
                    selected.click();
                }
                return;
            }
            event.preventDefault();
            const rows = list.getElementsByClassName("sp-entity-option");
            const index = selected ? Array.prototype.indexOf.call(rows, selected) : -1;
            const next = rows.item(Math.max(0, index + (event.key === "ArrowDown" ? 1 : -1)));
            if (!next) return;
            selected?.removeAttribute("aria-selected");
            next.setAttribute("aria-selected", "true");
            input.setAttribute("aria-activedescendant", next.id);
            next.scrollIntoView({ block: "nearest" });
        });
        return input;
    }
    function entityInput(this: any, id?: any, value?: any, placeholder?: any, domains?: any, options?: EntityPickerOptions) {
        var el: any = dependencies.textInput(id, value, placeholder);
        return attachEntitySuggestions(el, domains, options);
    }
    function rememberEntityPostPath(this: any, data?: any) {
        var preferred: any = parseEntityId(data && data.name_id) || parseEntityId(data && data.id);
        if (data && data.domain && data.name)
            rememberEntityName(data.domain + "." + esphomeObjectId(data.name), data.name);
        if (!preferred || !preferred.path)
            return;
        entityStateKeys(data).forEach(function (this: any, key?: any) {
            state.entityPostPaths[key] = preferred.path;
        });
        if (preferred.domain && preferred.name)
            state.entityPostPaths[preferred.domain + ":" + preferred.name] = preferred.path;
        if (preferred.domain && preferred.objectId)
            state.entityPostPaths[preferred.domain + ":" + preferred.objectId] = preferred.path;
    }
    function rememberedPostUrls(this: any, domain?: any, name?: any, objectIds?: any, action?: any) {
        var urls: any = [];
        var keys: any = [domain + ":" + name, domain + "-" + esphomeObjectId(name)];
        objectIds.forEach(function (this: any, objectId?: any) {
            keys.push(domain + ":" + objectId);
            keys.push(domain + "-" + objectId);
        });
        keys.forEach(function (this: any, key?: any) {
            if (state.entityPostPaths[key])
                uniquePush(urls, state.entityPostPaths[key] + "/" + action);
        });
        return urls;
    }
    function hasRememberedPostPath(this: any, domain?: any, name?: any, objectIds?: any) {
        var keys: any = [domain + ":" + name, domain + "-" + esphomeObjectId(name)];
        (objectIds || []).forEach(function (this: any, objectId?: any) {
            keys.push(domain + ":" + objectId);
            keys.push(domain + "-" + objectId);
        });
        return keys.some(function (this: any, key?: any) {
            return !!state.entityPostPaths[key];
        });
    }
    function entityPostUrls(this: any, domain?: any, name?: any, objectIds?: any, action?: any) {
        var urls: any = [];
        rememberedPostUrls(domain, name, objectIds || [], action).forEach(function (this: any, url?: any) {
            uniquePush(urls, url);
        });
        (objectIds || []).forEach(function (this: any, objectId?: any) {
            uniquePush(urls, "/" + domain + "/" + encodeURIComponent(objectId) + "/" + action);
        });
        uniquePush(urls, "/" + domain + "/" + encodeURIComponent(name) + "/" + action);
        uniquePush(urls, "/" + domain + "/" + encodeURIComponent(esphomeObjectId(name)) + "/" + action);
        return urls;
    }
    return {
        uniquePush,
        entityDef,
        entityName,
        entityNameForSlot,
        entityObjectIds,
        entityLookupNames,
        entityStateItem,
        entityStateItems,
        entityStateItemsForSlots,
        esphomeObjectId,
        parseEntityId,
        parseHomeAssistantEntity,
        titleFromEntityId,
        rememberEntityName,
        rememberConfiguredButtonEntities,
        rememberConfiguredEntities,
        optionLabelForEntity,
        entitySuggestions,
        ensureEntityDropdown,
        closeEntityDropdown,
        refreshEntityDatalist,
        attachEntitySuggestions,
        entityInput,
        entityValue,
        rememberEntityPostPath,
        rememberedPostUrls,
        hasRememberedPostPath,
        entityPostUrls,
    };
}

export type EntityStateFeature = ReturnType<typeof createEntityStateFeature>;
