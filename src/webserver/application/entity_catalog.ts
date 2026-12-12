import {
    CATALOG_FIELD_DOMAINS,
    CATALOG_PICKER_FIELDS,
    CATALOG_PICKER_GROUPS,
    CATALOG_PANEL_ROOM_FIELD,
    CATALOG_PANEL_AREAS_FIELD,
    CATALOG_PROTOCOL_VERSION,
    CATALOG_TRANSPORTS,
} from "../generated/ha_catalog_contract";
import type { HomeAssistantEntityPage, HomeAssistantEntityRecord } from "../model/entity_catalog";

export class UnsupportedEntityCatalogProtocolError extends Error {}

export interface EntityCatalogClient {
    panelRoom(): Promise<string | null>;
    areaPage(cursor: number, signal: AbortSignal): Promise<{ areas: string[]; nextCursor: number | null } | null>;
    searchPage(query: string, domains?: string[], options?: EntityCatalogSearchOptions, cursor?: number): Promise<HomeAssistantEntityPage>;
    /** Search the HA catalog through the display's native ESPHome connection. */
    search(
        query: string,
        domains?: string[],
        options?: EntityCatalogSearchOptions,
    ): Promise<HomeAssistantEntityRecord[]>;
}

export interface EntityCatalogSearchOptions {
    signal?: AbortSignal;
    onPage?: (records: HomeAssistantEntityRecord[]) => void;
    area?: string;
    deviceId?: string;
    includeHidden?: boolean;
    includeDisabled?: boolean;
    capabilities?: string[];
}

function fieldForDomains(domains: string[]): string {
    const fields: Readonly<Record<string, string>> = CATALOG_PICKER_FIELDS;
    const normalized = new Set(domains);
    if (normalized.size > 1) {
        for (const field of CATALOG_PICKER_GROUPS) {
            const accepted: readonly string[] = CATALOG_FIELD_DOMAINS[field];
            if ([...normalized].every((domain) => accepted.includes(domain))) return field;
        }
    }
    const mapped = domains.map((domain) => fields[domain]).filter(Boolean);
    const commonField = mapped[0];
    if (normalized.size > 1 && mapped.length === domains.length &&
        commonField && mapped.every((field) => field === commonField)) {
        return commonField;
    }
    const first = domains[0];
    if (domains.length === 1 && first && fields[first]) return fields[first];
    return "entity";
}

const SEARCH_PATH = "/api/v1/ha/entities/search";
// Keep each native response below HA_ENTITY_CATALOG_MAX_BODY even when HA
// includes long names, areas, devices, and capability metadata.
const PAGE_LIMIT = CATALOG_TRANSPORTS.native.default_limit;
const MAX_PAGES = Math.floor(CATALOG_TRANSPORTS.native.max_cursor / PAGE_LIMIT) + 1;
const POLL_DELAY_MS = 100;
const MAX_POLLS = 150;
const ROOM_CACHE_MS = 30_000;
const ROOM_TIMEOUT_MS = 1_400;

interface PendingCatalogResponse {
    status?: string;
    request_id?: number;
    error?: string;
}

function wait(milliseconds: number): Promise<void> {
    return new Promise((resolve) => setTimeout(resolve, milliseconds));
}

export function createEntityCatalogClient(
    _storage?: Storage,
    fetchImpl: typeof fetch = fetch,
): EntityCatalogClient {
    let room: Promise<string | null> | undefined;
    let roomExpires = 0;

    function panelRoom(): Promise<string | null> {
        if (room && Date.now() < roomExpires) return room;
        const controller = new AbortController();
        const timeout = setTimeout(() => controller.abort(), ROOM_TIMEOUT_MS);
        const params = new URLSearchParams({ field: CATALOG_PANEL_ROOM_FIELD, limit: "1", cursor: "0" });
        roomExpires = Date.now() + ROOM_CACHE_MS;
        room = requestPage(params, 0, controller.signal)
            .then((page) => typeof page.panel_area === "string" && page.panel_area ? page.panel_area : null)
            .catch(() => null)
            .finally(() => clearTimeout(timeout));
        return room;
    }
    async function areaPage(cursor: number, signal: AbortSignal) {
        const params = new URLSearchParams({
            field: CATALOG_PANEL_AREAS_FIELD, limit: String(PAGE_LIMIT), cursor: String(cursor),
        });
        const page = await requestPage(params, cursor, signal);
        if (page.areas === undefined) return null;
        if (!Array.isArray(page.areas) || !page.areas.every(area => typeof area === "string" && area.length)) {
            throw new Error("Home Assistant returned an invalid area list");
        }
        return { areas: page.areas, nextCursor: page.next_cursor };
    }

    async function search(
        query: string,
        domains: string[] = [],
        options: EntityCatalogSearchOptions = {},
    ): Promise<HomeAssistantEntityRecord[]> {
        const entities: HomeAssistantEntityRecord[] = [];
        let cursor = 0;
        for (let pageNumber = 0; pageNumber < MAX_PAGES; pageNumber += 1) {
            const page = await searchPage(query, domains, options, cursor);
            entities.push(...page.entities);
            if (page.next_cursor === null) return entities;
            options.onPage?.(page.entities);
            cursor = page.next_cursor;
        }
        throw new Error("Entity catalog exceeded the page limit");
    }
    async function searchPage(
        query: string, domains: string[] = [], options: EntityCatalogSearchOptions = {}, cursor = 0,
    ): Promise<HomeAssistantEntityPage> {
        const params = new URLSearchParams({
            query,
            field: fieldForDomains(domains),
            limit: String(PAGE_LIMIT),
            cursor: String(cursor),
        });
        if (options.area) params.set("area", options.area);
        if (options.deviceId) params.set("device_id", options.deviceId);
        if (options.includeHidden) params.set("include_hidden", "1");
        if (options.includeDisabled) params.set("include_disabled", "1");
        if (options.capabilities?.length) params.set("capabilities", options.capabilities.join(","));
        // A new search can cancel before opening a page, while an open page
        // must drain its result to free the panel's slot.
        options.signal?.throwIfAborted();
        return requestPage(params, cursor);
    }

    async function requestPage(
        params: URLSearchParams, cursor: number, signal?: AbortSignal,
    ): Promise<HomeAssistantEntityPage> {
        const cancellation = signal ? { signal } : {};
        const start = await fetchImpl(`${SEARCH_PATH}?${params}`, {
            credentials: "same-origin",
            cache: "no-store",
            ...cancellation,
        });
        const pending = await start.json().catch(() => ({})) as PendingCatalogResponse;
        // Older firmware used 202 for this response, while the ESP-IDF
        // web-server adapter can surface that as 500. The JSON state is
        // authoritative, so accept a pending response from either form.
        if (!start.ok && start.status !== 202 && pending.status !== "pending") {
            throw new Error(pending.error || `Entity catalog request failed (${start.status})`);
        }
        if (typeof pending.request_id !== "number") {
            throw new Error(pending.error || "Entity catalog did not return a request ID");
        }
        let page: HomeAssistantEntityPage | null = null;
        for (let poll = 0; poll < MAX_POLLS; poll += 1) {
            await wait(POLL_DELAY_MS);
            signal?.throwIfAborted();
            const response = await fetchImpl(`${SEARCH_PATH}?request_id=${pending.request_id}`, {
                credentials: "same-origin",
                cache: "no-store",
                ...cancellation,
            });
            const payload = await response.json().catch(() => ({})) as PendingCatalogResponse &
                Partial<HomeAssistantEntityPage> & { error?: string };
            if (response.status === 202 || payload.status === "pending") continue;
            if (!response.ok) {
                throw new Error(payload.error || `Entity catalog request failed (${response.status})`);
            }
            page = payload as HomeAssistantEntityPage;
            break;
        }
        if (!page || !Array.isArray(page.entities)) throw new Error("Home Assistant entity catalog timed out");
        if (page.protocol_version !== CATALOG_PROTOCOL_VERSION) {
            throw new UnsupportedEntityCatalogProtocolError("Home Assistant entity catalog uses an unsupported protocol version");
        }
        if (page.next_cursor !== null && (!Number.isInteger(page.next_cursor) || page.next_cursor <= cursor ||
            page.next_cursor > CATALOG_TRANSPORTS.native.max_cursor)) {
            throw new Error("Home Assistant entity catalog returned invalid pagination");
        }
        return page;
    }
    return { search, searchPage, panelRoom, areaPage };
}
