import { dashboardChoices, energyReading, flowRoles, powerDraft, sensorDraft, suggestFlow } from "../model/energy_discovery";
import type { EnergyDraft, EnergyReading, EnergySource } from "../model/energy_discovery";
import type { HomeAssistantEntityRecord } from "../model/entity_catalog";
import type { EntityCatalogClient } from "./entity_catalog";
import { mdiIcon, textSpan } from "./ui_primitives";

const icons: Record<EnergySource, string> = {
    Home: "home", Solar: "solar-power", Grid: "transmission-tower", Battery: "battery",
    Carbon: "leaf", Electricity: "flash", Water: "water", Gas: "fire",
};

function sourceIcon(source: EnergySource) {
    const icon = mdiIcon(icons[source], "mdi sp-energy-icon");
    icon.dataset.source = source;
    icon.setAttribute("aria-hidden", "true");
    return icon;
}

function action(label: string, click: () => void, className = "sp-secondary-btn") {
    const button = document.createElement("button");
    button.type = "button";
    button.className = className;
    button.textContent = label;
    button.addEventListener("click", click);
    return button;
}

export function energyPickerEntry(panel: HTMLElement, title: HTMLElement, catalog: EntityCatalogClient,
    back: () => void, choose: (draft: EnergyDraft) => void,
    addCards: (drafts: EnergyDraft[]) => Promise<void>, spaces: number) {
    const entry = action("Discover energy cards", () => {
        title.textContent = "Energy cards";
        const cancel = new AbortController();
        const overlay = panel.closest(".sp-settings-overlay")!;
        const observer = new MutationObserver(() => {
            if (!panel.isConnected || !overlay.classList.contains("sp-visible")) {
                cancel.abort();
                observer.disconnect();
            }
        });
        observer.observe(overlay, { attributes: true, attributeFilter: ["class"] });
        observer.observe(panel.parentElement!, { childList: true });
        const previous = action("All cards", () => { cancel.abort(); back(); }, "sp-energy-back");
        previous.setAttribute("aria-label", "All cards");
        previous.prepend(mdiIcon("chevron-left"));
        const status = document.createElement("div");
        status.className = "sp-energy-note";
        status.setAttribute("role", "status");
        const flow = document.createElement("div");
        const search = document.createElement("input");
        search.type = "search";
        search.className = "sp-input";
        search.placeholder = "Search by name, area or unit";
        search.setAttribute("aria-label", "Filter energy sensors");
        const list = document.createElement("div");
        const readings = new Map<string, EnergyReading>();
        const sensors = document.createElement("div");
        sensors.hidden = true;
        const filters = document.createElement("div");
        filters.className = "sp-segment sp-energy-filter";
        filters.setAttribute("role", "group");
        filters.setAttribute("aria-label", "Measurement type");
        sensors.append(textSpan("Individual sensors", "sp-energy-heading"), filters, search, list);
        panel.replaceChildren(previous, status, flow, sensors);
        panel.scrollTop = 0;
        previous.focus();

        let group = "All";
        let limit = 24;
        function renderFilters() {
            const groups = new Set([...readings.values()].map(item => item.group));
            if (groups.size < 2) return;
            for (const key of ["All", "Power", "Energy", "Utilities", "Levels"] as const) {
                if (key !== "All" && !groups.has(key)) continue;
                const button = action(key, () => {
                    group = key;
                    for (const choice of filters.querySelectorAll("button")) {
                        choice.classList.toggle("active", choice === button);
                        choice.setAttribute("aria-pressed", String(choice === button));
                    }
                    limit = 24;
                    renderList();
                }, key === group ? "active" : "");
                button.setAttribute("aria-pressed", String(key === group));
                filters.append(button);
            }
        }
        function renderList() {
            const query = search.value.trim().toLowerCase();
            list.replaceChildren();
            let shown = 0;
            for (const item of readings.values()) {
                if (group !== "All" && item.group !== group) continue;
                if (query && ![item.name, item.id, item.unit, item.location, item.source, item.group]
                    .some(value => value.toLowerCase().includes(query))) continue;
                if (shown === limit) {
                    list.append(action("Show more", () => {
                        limit += 24;
                        renderList();
                        list.querySelectorAll("button")[shown]?.focus();
                    }));
                    break;
                }
                const row = action("", () => choose(sensorDraft(item)), "sp-energy-row");
                const description = textSpan("");
                description.append(textSpan(item.name), textSpan(item.id, "sp-energy-detail"));
                row.append(sourceIcon(item.source), description, textSpan(item.unit, "sp-energy-unit"));
                list.append(row);
                shown++;
            }
            if (!shown) list.append(textSpan("No matching sensors", "sp-energy-note"));
        }
        search.addEventListener("input", () => { limit = 24; renderList(); });

        function renderFlow() {
            const matches = suggestFlow([...readings.values()]);
            if (!flowRoles.some(role => matches[role] !== undefined)) return;
            const tiles = document.createElement("div");
            tiles.className = "sp-energy-tiles";
            for (const role of flowRoles) {
                const reading = matches[role];
                const tile = document.createElement("div");
                const name = textSpan(reading?.name || (reading === null ? "Multiple matches" : "Choose in editor"), "sp-energy-detail");
                if (reading) name.title = reading.id;
                tile.append(sourceIcon(role), textSpan(role), name);
                tiles.append(tile);
            }
            flow.append(textSpan("Live power flow", "sp-energy-heading"), tiles);
            if (matches.SOC) flow.append(textSpan("Battery level · " + matches.SOC.id, "sp-energy-note"));
            flow.append(textSpan("Check the suggested W or kW meters and their directions before saving.", "sp-energy-note"),
                action("Review Power card", () => choose(powerDraft(matches)), "sp-secondary-btn sp-energy-action"));
        }

        let scanned = 0;
        function addPage(records: HomeAssistantEntityRecord[]) {
            if (cancel.signal.aborted) return;
            scanned += records.length;
            const count = readings.size;
            for (const record of records) {
                const item = energyReading(record);
                if (item) readings.set(item.id, item);
            }
            if (count !== readings.size) {
                sensors.hidden = false;
                // Do not replace focused rows as subsequent catalog pages arrive.
                if (!search.value && count > limit) return;
                const focus = Array.from(list.children).indexOf(document.activeElement!);
                renderList();
                if (focus >= 0) list.querySelectorAll("button")[focus]?.focus({ preventScroll: true });
            }
        }
        function browseMeters() {
            status.textContent = "Looking for Home Assistant sensors…";
            // Only suggest a combined card once all pages have been checked for duplicates.
            catalog.search("", ["sensor"], { signal: cancel.signal, onPage: addPage }).then(records => {
                if (cancel.signal.aborted) return;
                addPage(records.slice(scanned));
                if (readings.size) {
                    status.remove();
                    renderFlow();
                    renderFilters();
                } else {
                    status.textContent = "No compatible sensors found. Choose All cards to set up a card manually.";
                }
            }).catch(() => {
                if (cancel.signal.aborted) return;
                status.textContent = "Couldn’t finish reading Home Assistant sensors. Check the connection or use All cards.";
            });
        }

        async function discover() {
            status.textContent = "Reading the Home Assistant Energy dashboard…";
            const snapshot = await catalog.energyDashboard?.(cancel.signal).catch(() => null);
            if (cancel.signal.aborted) return;
            const choices = dashboardChoices(snapshot);
            if (!choices.length) return browseMeters();
            const selected = new Set<string>();
            const tiles = document.createElement("div");
            tiles.className = "sp-energy-summaries";
            const hint = textSpan("", "sp-energy-note");
            hint.setAttribute("role","status");
            const add = action("Add cards", () => {
                add.disabled = true;
                previous.disabled = true;
                hint.textContent = "Adding cards…";
                addCards(choices.filter(choice => selected.has(choice.id)).map(choice => choice.draft))
                    .catch(error => {
                        previous.disabled = false;
                        add.disabled = false;
                        hint.textContent = error.message || "Could not save the cards.";
                    });
            }, "sp-action-btn sp-save-btn sp-energy-action");
            const update = () => {
                const n = selected.size;
                add.disabled = !n || n > spaces;
                add.textContent = n ? "Add " + n + (n === 1 ? " card" : " cards") : "Add cards";
                hint.textContent = n > spaces ? "Only " + spaces + " spaces available. Select fewer cards." :
                    spaces + " empty spaces · Existing cards stay in place";
            };
            for (const choice of choices) {
                const tile = action("", () => {
                    if (!selected.delete(choice.id)) selected.add(choice.id);
                    tile.setAttribute("aria-pressed", String(selected.has(choice.id)));
                    update();
                }, "sp-energy-choice sp-energy-" + choice.id);
                tile.setAttribute("aria-pressed", "false");
                tile.append(textSpan(choice.draft.label,"sp-energy-title"),
                    textSpan(choice.value,"sp-energy-value"), textSpan(choice.detail,"sp-energy-detail"));
                tiles.append(tile);
            }
            update();
            status.textContent = "Choose summaries from your Energy dashboard. Tap any saved card to see the full dashboard.";
            const footer = document.createElement("div");
            footer.className = "sp-energy-footer";
            footer.append(hint,add);
            flow.append(tiles,action("Browse individual meters", () => {
                flow.replaceChildren();
                browseMeters();
            },"sp-secondary-btn sp-energy-action"),footer);
        }
        void discover();
    }, "sp-secondary-btn sp-energy-action");
    entry.prepend(mdiIcon("flash"));
    return entry;
}
