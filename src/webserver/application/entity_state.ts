import { state } from "../state/app_instance";
import { ENTITY_CATALOG } from "../generated/entity_catalog";
import { entityStateKeys } from "../state/event_state";
import type { ConfigConfirmationOptionsFeature } from "./config_confirmation_options";
import { UnsupportedEntityCatalogProtocolError, type EntityCatalogClient } from "./entity_catalog";

type EntityDefinition = {
    readonly domain?: string;
    readonly name?: string;
    readonly template?: string;
    readonly objectIds?: readonly string[];
};

const entityDefinitions = ENTITY_CATALOG.entities as unknown as Readonly<Record<string, EntityDefinition>>;

export interface EntityPickerOptions {
    readonly allRooms?: boolean;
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
    function entitySuggestions(domains: readonly string[] = [], query = "", catalog?: Set<string>) {
        if (!catalog) rememberConfiguredEntities();
        const records = state.entityCatalogRecords;
        const ids = catalog ?? new Set([...Object.keys(state.entityNames), ...Object.keys(records)]);
        const counts = new Map<string, number>();
        const suggestions = [];
        for (const id of ids) {
            const parsed = parseHomeAssistantEntity(id);
            if (!parsed || (domains.length && !domains.includes(parsed.domain))) continue;
            const record = records[id];
            if (record?.hidden || record?.disabled) continue;
            const label = String(record?.name || optionLabelForEntity(id));
            const location = String(record?.area_name || "").trim();
            const key = (label + "\u0000" + location).toLowerCase();
            counts.set(key, (counts.get(key) || 0) + 1);
            const source = record?.mirror_source_entity_id;
            const context = [record?.device_name, location].filter(name => name && name !== label);
            if (typeof source === "string" && source !== id && parseHomeAssistantEntity(source)) {
                context.push(`EspControl mirror of ${source}`);
            }
            const details = context.join(" · ");
            const showId = !!query && !key.includes(query);
            if (showId && !id.toLowerCase().includes(query) && !details.toLowerCase().includes(query)) continue;
            suggestions.push({ value: id, label, location, context: details, key, showId });
        }
        suggestions.sort((a, b) => Number(!a.location) - Number(!b.location)
            || a.location.localeCompare(b.location) || a.label.localeCompare(b.label) || a.value.localeCompare(b.value));
        return suggestions.map(({ value, label, location, context, key, showId }) => ({
            value, label, location, context, showValue: showId || counts.get(key)! > 1,
        }));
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
        dropdown.addEventListener("mousedown", (event: MouseEvent) => {
            if (!(event.target instanceof HTMLSelectElement)) event.preventDefault();
        });
        wrap.appendChild(dropdown);
        input._entityDropdown = dropdown;
    }
    function cancelEntitySearch(input: any) {
        clearTimeout(input._remoteEntityTimer);
        input._remoteEntityAbort?.abort();
        input._remoteEntityAbort = null;
        input._remoteEntityKey = "";
        input._remoteEntityError = null;
        input._remoteEntityLoading = false;
    }
    function closeEntityDropdown(input: any) {
        if (!input) return;
        cancelEntitySearch(input);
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
    function entityArea(input: any): string {
        if (input._entityRoomScope === "all") return "";
        return input._entityRoomScope?.startsWith("area:")
            ? input._entityRoomScope.slice(5) : input._entityPanelRoom || "";
    }
    function showSelectedEntityLabel(input: any) {
        if (!pickerHasFocus(input) && input._entityValue && input.value === input._entityValue)
            input.value = input._entityDisplayValue;
    }
    function scheduleEntitySearch(input: any, query: string, cursor = 0) {
        if (!entityCatalog || input._entityRoomPending) return;
        const domains: string[] = input._entityDomains.slice();
        const area = entityArea(input);
        const key = JSON.stringify([query, domains, area]);
        if (!cursor) {
            if (input._remoteEntityKey === key) return;
            cancelEntitySearch(input);
            input._remoteEntityKey = key;
            input._remoteEntityNextCursor = null;
            input._entityIds = undefined;
        }
        if (input._remoteEntityLoading) return;
        input._remoteEntityLoading = true;
        const controller = input._remoteEntityAbort = new AbortController();
        const active = () => !controller.signal.aborted && pickerHasFocus(input);
        input._remoteEntityTimer = setTimeout(async () => {
            await input._remoteEntityRequest;
            if (!active()) return;
            input._remoteEntityRequest = entityCatalog.searchPage(query, domains, { area, signal: controller.signal }, cursor)
                .then(page => {
                    if (!active()) return;
                    const ids: Set<string> = input._entityIds ?? new Set<string>();
                    for (const record of page.entities) {
                        rememberEntityRecord(record);
                        ids.add(record.entity_id);
                    }
                    input._entityIds = ids;
                    input._remoteEntityNextCursor = page.next_cursor;
                })
                .catch(error => {
                    if (!active()) return;
                    input._remoteEntityError = error instanceof UnsupportedEntityCatalogProtocolError
                        ? "Update the EspControl integration to browse entities, or enter an entity ID."
                        : "Live list unavailable. Choose a remembered entity or enter an entity ID.";
                });
            await input._remoteEntityRequest;
            if (!active()) return;
            input._remoteEntityLoading = false;
            refreshEntityDatalist(input);
        }, cursor ? 0 : 180);
    }
    function refreshEntityDatalist(this: any, input?: any) {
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
        const previousCount = scroll ? dropdown.querySelectorAll(".sp-entity-option").length : 0;
        input.removeAttribute("aria-activedescendant");
        dropdown.replaceChildren();
        scheduleEntitySearch(input, remoteQuery);
        const query = typedQuery.toLowerCase();
        const area = entityArea(input);
        const catalogIds = input._entityIds;
        const allItems = entitySuggestions(input._entityDomains, query, catalogIds);
        // Before a scoped catalog responds, only offer remembered IDs with
        // the expected prefix. The response can also contain renamed helpers.
        const items = allItems.filter(item =>
            (!area || item.location === area)
            && (!catalogQuery || catalogIds || item.value.startsWith(catalogQuery)));
        const panelRoom = input._entityPanelRoom;
        const areas = input._entityPickerOptions.allRooms ? []
            : [...new Set(entitySuggestions(input._entityDomains).map(item => item.location).filter(Boolean))];
        if (area && !areas.includes(area)) areas.unshift(area);
        if (entityCatalog && !input._entityPickerOptions.allRooms && (panelRoom || areas.length)) {
            const room = document.createElement("select");
            room.setAttribute("aria-label", "Filter Home Assistant entities by room");
            room.className = "sp-entity-catalog-retry";
            if (panelRoom) room.add(new Option(`This room (${panelRoom})`, "local"));
            room.add(new Option("All rooms", "all"));
            for (const name of areas) {
                if (name !== panelRoom) room.add(new Option(name, `area:${name}`));
            }
            room.value = area && area === panelRoom ? "local" : area ? `area:${area}` : "all";
            room.addEventListener("change", () => {
                input._entityRoomScope = room.value;
                input._entityDropdown.scrollTop = 0;
                input.focus();
                refreshEntityDatalist(input);
            });
            room.addEventListener("blur", () => {
                queueMicrotask(() => {
                    if (!pickerHasFocus(input)) closeEntityDropdown(input);
                });
            });
            dropdown.appendChild(room);
        }
        const groups = document.createElement("div");
        dropdown.appendChild(groups);
        let group: HTMLElement;
        let currentArea: string | undefined;
        let rendered = 0;
        function appendOptions() {
            // Bound the initial DOM work even on installations with thousands
            // of sensors. Filtering always searches the entire result set.
            const end = Math.min(items.length, Math.max(previousCount, rendered + 80));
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
                option.title = item.value;
                option.id = dropdown.id + "-" + rendered;
                option.tabIndex = -1;
                option.setAttribute("role", "option");
                const name = document.createElement("span");
                name.className = "sp-entity-option-name";
                name.textContent = item.label;
                option.appendChild(name);
                if (item.context) {
                    const context = document.createElement("span");
                    context.className = "sp-entity-option-location";
                    context.textContent = item.context;
                    option.appendChild(context);
                }
                if (item.showValue) {
                    const id = document.createElement("span");
                    id.className = "sp-entity-option-id";
                    id.textContent = item.value;
                    option.appendChild(id);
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
        if (input._remoteEntityLoading || input._entityRoomPending) {
            var loading: any = document.createElement("div");
            loading.className = "sp-entity-catalog-status";
            loading.textContent = input._entityRoomPending ? "Checking this panel's room…"
                : query ? "Searching Home Assistant…" : "Loading entities…";
            dropdown.appendChild(loading);
        } else if (input._remoteEntityError) {
            var error: any = document.createElement("div");
            error.className = "sp-entity-catalog-error";
            error.textContent = String(input._remoteEntityError);
            dropdown.appendChild(error);
            var retry: any = document.createElement("button");
            retry.type = "button";
            retry.className = "sp-entity-catalog-retry";
            retry.textContent = "Retry search";
            retry.addEventListener("click", () => {
                input._remoteEntityKey = "";
                refreshEntityDatalist(input);
            });
            dropdown.appendChild(retry);
        } else if (!items.length) {
            var empty: any = document.createElement("div");
            empty.className = "sp-entity-catalog-status";
            empty.textContent = "No matching Home Assistant entities.";
            dropdown.appendChild(empty);
        }
        if (!input._remoteEntityLoading && !input._remoteEntityError &&
            Number.isInteger(input._remoteEntityNextCursor)) {
            const more = document.createElement("button");
            more.type = "button";
            more.className = "sp-entity-catalog-retry";
            more.textContent = "More results";
            more.addEventListener("click", () => {
                scheduleEntitySearch(input, remoteQuery, input._remoteEntityNextCursor);
                refreshEntityDatalist(input);
            });
            dropdown.appendChild(more);
        }
        const open = !!(items.length || input._remoteEntityKey || input._entityRoomPending);
        dropdown.classList.toggle("sp-open", open);
        input.setAttribute("aria-expanded", String(open));
        dropdown.scrollTop = scroll;
        if (open) input.parentElement.scrollIntoView({ block: "nearest", inline: "nearest" });
    }
    function attachEntitySuggestions(this: any, input?: any, domains?: any, options: EntityPickerOptions = {}) {
        if (!input || input._entitySuggestionsAttached) return input;
        input._entityDomains = domains || [];
        input._entityPickerOptions = options;
        if (options.allRooms) input._entityRoomScope = "all";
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
            if (entityCatalog && !options.allRooms && !input._entityRoomPending) {
                input._entityRoomPending = true;
                void entityCatalog.panelRoom().then(room => {
                    input._entityPanelRoom = room;
                    input._entityRoomPending = false;
                    refreshEntityDatalist(input);
                });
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
        input.addEventListener("blur", closeAfterBlur);
        input.addEventListener("keydown", (event: KeyboardEvent) => {
            const list: HTMLElement = input._entityDropdown;
            if (!list?.classList.contains("sp-open")) return;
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
    function entityValue(this: any, input?: any) {
        if (!input)
            return "";
        return input.value === input._entityDisplayValue ? input._entityValue : input.value || "";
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
