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
    function entitySuggestions(domains: readonly string[] = [], query = "") {
        rememberConfiguredEntities();
        const records = state.entityCatalogRecords;
        const ids = new Set([...Object.keys(state.entityNames), ...Object.keys(records)]);
        const counts = new Map<string, number>();
        const suggestions = [];
        for (const id of ids) {
            const parsed = parseHomeAssistantEntity(id);
            if (!parsed || (domains.length && !domains.includes(parsed.domain))) continue;
            const record = records[id];
            if (record?.hidden || record?.disabled) continue;
            const name = optionLabelForEntity(id);
            const label = String(record?.name || name);
            const location = String(record?.area_name || "");
            const key = (label + "\u0000" + location).toLowerCase();
            counts.set(key, (counts.get(key) || 0) + 1);
            const matchedById = !!query && !key.includes(query);
            if (matchedById && !id.toLowerCase().includes(query)) continue;
            suggestions.push({ value: id, label, location, key, matchedById, order: name.toLowerCase() });
        }
        suggestions.sort((a, b) => a.order === b.order
            ? a.value.localeCompare(b.value) : a.order.localeCompare(b.order));
        return suggestions.map(({ value, label, location, key, matchedById }) => ({
            value, label, location, showValue: matchedById || counts.get(key)! > 1,
        }));
    }
    function ensureEntityDropdown(this: any, input?: any) {
        if (!input || input._entityDropdown || !input.parentNode)
            return;
        var wrap: any = document.createElement("div");
        wrap.className = "sp-entity-input-wrap";
        input.parentNode.insertBefore(wrap, input);
        wrap.appendChild(input);
        var dropdown: any = document.createElement("div");
        dropdown.className = "sp-entity-dropdown";
        wrap.appendChild(dropdown);
        input._entityDropdown = dropdown;
    }
    function closeEntityDropdown(input: any) {
        if (!input) return;
        input._entityDropdown?.classList.remove("sp-open");
        clearTimeout(input._remoteEntityTimer);
        input._remoteEntityTimer = null;
        input._remoteEntityKey = "";
        input._remoteEntityError = null;
        input._remoteEntityLoading = false;
    }
    function scheduleEntitySearch(input: any, query: string) {
        if (!entityCatalog) return;
        const domains = input._entityDomains.slice();
        const key = query ? JSON.stringify([query, domains]) : "";
        if (input._remoteEntityKey === key) return;
        clearTimeout(input._remoteEntityTimer);
        input._remoteEntityTimer = null;
        input._remoteEntityKey = key;
        input._remoteEntityError = null;
        input._remoteEntityLoading = false;
        if (!query) return;
        const cached = input._entityCatalogCache[key];
        if (cached) {
            cached.forEach(rememberEntityRecord);
            return;
        }
        // Wait for the previous lookup before sending the latest query. A
        // superseded response (including an error) must not replace newer input.
        input._remoteEntityLoading = true;
        const timer = input._remoteEntityTimer = setTimeout(async () => {
            await input._remoteEntityRequest;
            if (input._remoteEntityTimer !== timer || document.activeElement !== input) return;
            input._remoteEntityRequest = entityCatalog.search(query, domains).then(records => {
                if (input._remoteEntityTimer !== timer) return;
                input._entityCatalogCache[key] = records;
                records.forEach(rememberEntityRecord);
            }).catch(error => {
                if (input._remoteEntityTimer !== timer) return;
                input._remoteEntityError = error instanceof UnsupportedEntityCatalogProtocolError
                    ? "Home Assistant entity search requires a compatible EspControl integration. Enter an entity ID manually or update the integration."
                    : "Home Assistant entity search is unavailable. Check the ESPHome connection and retry.";
            });
            await input._remoteEntityRequest;
            if (input._remoteEntityTimer !== timer) return;
            input._remoteEntityLoading = false;
            refreshEntityDatalist(input);
        }, 180);
    }
    function refreshEntityDatalist(this: any, input?: any) {
        if (!input || document.activeElement !== input) return;
        ensureEntityDropdown(input);
        var dropdown: any = input._entityDropdown;
        if (!dropdown)
            return;
        if (input._entitySuppressDropdown) {
            closeEntityDropdown(input);
            return;
        }
        dropdown.innerHTML = "";
        const remoteQuery = input.value.trim();
        scheduleEntitySearch(input, remoteQuery);
        const query = remoteQuery.toLowerCase();
        const items = entitySuggestions(input._entityDomains, query);
        items.slice(0, 12).forEach(item => {
            var option: any = document.createElement("button");
            option.type = "button";
            option.className = "sp-entity-option";
            var name: any = document.createElement("span");
            name.className = "sp-entity-option-name";
            name.textContent = item.label;
            option.appendChild(name);
            if (item.location) {
                var location: any = document.createElement("span");
                location.className = "sp-entity-option-location";
                location.textContent = item.location;
                option.appendChild(location);
            }
            if (item.showValue) {
                var id: any = document.createElement("span");
                id.className = "sp-entity-option-id";
                id.textContent = item.value;
                option.appendChild(id);
            }
            option.addEventListener("mousedown", function (this: any, e?: any) {
                e.preventDefault();
                input._entitySuppressDropdown = true;
                input.value = item.value;
                rememberEntityName(item.value, item.label || titleFromEntityId(item.value));
                input.dispatchEvent(new Event("input", { bubbles: true }));
                input.dispatchEvent(new Event("change", { bubbles: true }));
                closeEntityDropdown(input);
                input._entitySuppressDropdown = false;
                input.blur();
            });
            dropdown.appendChild(option);
        });
        if (input._remoteEntityLoading) {
            var loading: any = document.createElement("div");
            loading.className = "sp-entity-catalog-status";
            loading.textContent = "Searching Home Assistant…";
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
            retry.addEventListener("mousedown", function (this: any, e?: any) {
                e.preventDefault();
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
        dropdown.classList.toggle("sp-open", !!(items.length || input._remoteEntityKey));
    }
    function attachEntitySuggestions(this: any, input?: any, domains?: any) {
        if (!input || input._entitySuggestionsAttached) return input;
        input._entityDomains = domains || [];
        input._entitySuggestionsAttached = true;
        input._entityCatalogCache = {};
        input._remoteEntityKey = "";
        // Build the wrapper after the caller attaches the field. Moving an
        // already focused input into it would interrupt the first keystroke.
        queueMicrotask(() => ensureEntityDropdown(input));
        input.addEventListener("focus", () => {
            ensureEntityDropdown(input);
            const modal = input.closest(".sp-settings-modal");
            if (modal) {
                const field = input.getBoundingClientRect();
                const bounds = modal.getBoundingClientRect();
                const actions = modal.querySelector(".sp-btn-row--save")?.getBoundingClientRect();
                const below = Math.min(bounds.bottom, actions?.top ?? Infinity) - field.bottom;
                const above = field.top - bounds.top;
                const openAbove = below < 230 && above > below;
                input._entityDropdown.classList.toggle("sp-above", openAbove);
                input._entityDropdown.style.maxHeight = Math.max(64, Math.min(220, (openAbove ? above : below) - 10)) + "px";
            }
            refreshEntityDatalist(input);
        });
        input.addEventListener("input", () => refreshEntityDatalist(input));
        input.addEventListener("blur", () => closeEntityDropdown(input));
        input.addEventListener("keydown", (event: KeyboardEvent) => {
            if (event.key === "Escape" && input._entityDropdown?.classList.contains("sp-open")) {
                event.preventDefault();
                closeEntityDropdown(input);
            }
        });
        return input;
    }
    function entityInput(this: any, id?: any, value?: any, placeholder?: any, domains?: any) {
        var el: any = dependencies.textInput(id, value, placeholder);
        return attachEntitySuggestions(el, domains);
    }
    function entityValue(this: any, input?: any) {
        if (!input)
            return "";
        return input.value || "";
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
