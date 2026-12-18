import { renderCalendarTypeSelector } from "./agenda";
import type { CardRegistry, CardUiServices } from "../application/card_registry";
import type { ControlsFieldsFeature } from "../application/controls_fields";
import { mdiIcon } from "../application/ui_primitives";
import { cardContractAllowInSubpage, cardContractCardLabel, cardContractDefaultConfig, cardContractPickerKey } from "../generated/card_contract";
import { configOptionEnabled, configOptionValue, setConfigOption, setConfigOptionValue } from "../model/config_primitives";
import { CALENDAR_SOURCE_PROFILES, CALENDAR_WRITABLE_SOURCES, calendarAssignmentAt } from "../model/family_calendar_profiles";

import { CALENDAR_SOURCE_COLOURS, MAX_CALENDAR_SOURCES, decodeCalendarSourceColours,
  encodeCalendarSourceColours } from "../model/family_calendar_colours";

const TYPE = "family_calendar";
const SOURCES = "calendar_sources";
const START_VIEW = "calendar_view";
const WEEK_START = "calendar_week_start";
const SCHEDULE_DAYS = "calendar_schedule_days";
const SHOW_NEXT = "calendar_show_next";
const ADDITIONAL_LIMIT = MAX_CALENDAR_SOURCES - 1;

const PREFERENCES: Array<{ key: string; label: string; options: [string, string][] }> = [
  { key: START_VIEW, label: "Starting view", options: [["", "Automatic"], ["day", "Day"], ["schedule", "Multi Day"], ["month", "Month"]] },
  { key: WEEK_START, label: "Week starts on", options: [["", "Monday"], ["sunday", "Sunday"]] },
  { key: SCHEDULE_DAYS, label: "Maximum days in Multi Day", options: [["", "Automatic"], ["1", "1 day"], ["2", "2 days"],
    ["3", "3 days"], ["4", "4 days"], ["5", "5 days"], ["6", "6 days"], ["7", "7 days"]] },
];

function validCalendar(value: string): boolean {
  return /^calendar\.[a-z0-9_]{1,87}$/.test(value);
}

export function registerFamilyCalendarCard(
  registry: CardRegistry,
  cardUi: CardUiServices,
  fields: Pick<ControlsFieldsFeature, "cardBadgePreview">,
  supported: () => boolean,
  supportsWrite: () => boolean,
): void {
  registry.register("family_calendar", {
    label: () => cardContractCardLabel(TYPE),
    isAvailable: supported,
    pickerKey: cardContractPickerKey(TYPE),
    allowInSubpage: () => cardContractAllowInSubpage(TYPE),
    defaultConfig: () => cardContractDefaultConfig(TYPE),
    onSelect: button => Object.assign(button, cardContractDefaultConfig(TYPE)),
    cardMetadata: { preview: { badge: "calendar" } },
    renderSettings(panel, button, _slot, helpers) {
      panel.classList.add("sp-family-calendar-settings");
      renderCalendarTypeSelector(panel, button, helpers, cardUi, supported());
      const calendarFields = document.createElement("div");
      calendarFields.className = "sp-family-calendar-sources";
      helpers.markCardPrimaryField(calendarFields, "entity");
      panel.appendChild(calendarFields);
      const primary = helpers.renderCardEntityField(calendarFields, button, helpers, {
        entity: {
          label: "Calendar",
          domains: ["calendar"],
          placeholder: "calendar.family",
          requiredMessage: "Choose a Home Assistant calendar before saving.",
          rerender: false,
        },
      });
      helpers.requireEntityDomain(primary.input, ["calendar"], "Choose a calendar entity (calendar.*).");
      primary.input.maxLength = 96;

      const additional = document.createElement("div");
      additional.className = "sp-family-calendar-extra-sources";
      const addCalendar = document.createElement("button");
      addCalendar.type = "button";
      addCalendar.className = "sp-icon-button";
      addCalendar.title = "Add calendar";
      addCalendar.setAttribute("aria-label", "Add calendar");
      const plusIcon = mdiIcon("plus");
      plusIcon.setAttribute("aria-hidden", "true");
      addCalendar.appendChild(plusIcon);
      calendarFields.append(additional, addCalendar);
      const inputs: HTMLInputElement[] = [];
      const initial = configOptionValue(button.options, SOURCES).split("|").filter(validCalendar);
      const savedColours = decodeCalendarSourceColours(configOptionValue(button.options, CALENDAR_SOURCE_COLOURS));
      const colours = new Map([primary.input.value, ...initial].map((entity, index) => [entity, savedColours[index] || ""]));
      const colourControls = new Map<HTMLInputElement, { row: HTMLElement; input: HTMLInputElement; reset: HTMLButtonElement }>();
      const storedAssignments = configOptionValue(button.options, CALENDAR_SOURCE_PROFILES);
      const assignment = new Map([primary.input.value, ...initial].map((entity, index) =>
        [entity, calendarAssignmentAt(storedAssignments, index)] as const));
      const writable = new Set(configOptionValue(button.options, CALENDAR_WRITABLE_SOURCES).split("|").filter(validCalendar));
      const calendarSettings = helpers.disclosureSection("Calendar settings", helpers.idPrefix + "calendar-settings", false);
      const cardSettings = helpers.disclosureSection("Card Settings", helpers.idPrefix + "calendar-card-settings", false);
      const accessControls = new Map<HTMLInputElement, { row: HTMLElement; input: HTMLInputElement }>();

      const selectedCalendars = () => Array.from(new Set([primary.input, ...inputs]
        .map(input => input.value.trim()).filter(validCalendar)));
      const saveAccess = (calendars: string[]) => {
        button.options = setConfigOptionValue(button.options, CALENDAR_WRITABLE_SOURCES,
          calendars.filter(entity => writable.has(entity)).join("|"));
        helpers.saveField("options", button.options);
      };
      const refreshAccess = () => {
        for (const [source, toggle] of accessControls) {
          const entity = source.value.trim();
          toggle.row.hidden = !validCalendar(entity);
          toggle.input.checked = writable.has(entity);
        }
      };
      const refreshColours = () => {
        for (const [source, control] of colourControls) {
          const entity = source.value.trim();
          const colour = colours.get(entity);
          control.row.hidden = !validCalendar(entity);
          control.input.value = `#${colour || "808080"}`;
          control.reset.disabled = !colour;
        }
      };
      const saveColours = () => {
        const packed = encodeCalendarSourceColours(selectedCalendars().map(entity => colours.get(entity) || ""));
        button.options = setConfigOptionValue(button.options, CALENDAR_SOURCE_COLOURS, packed);
        helpers.saveField("options", button.options);
        refreshColours();
      };
      const addColour = (container: HTMLElement, source: HTMLInputElement, id: number) => {
        const row = document.createElement("div");
        row.className = "sp-family-calendar-colour";
        const input = document.createElement("input");
        input.type = "color";
        input.id = `${helpers.idPrefix}calendar-source-colour-${id}`;
        const reset = document.createElement("button");
        reset.type = "button";
        reset.className = "sp-secondary-btn";
        reset.textContent = "Default";
        reset.setAttribute("aria-label", id === 1 ? "Reset primary calendar colour" : `Reset additional calendar ${id - 1} colour`);
        row.append(helpers.fieldLabel(id === 1 ? "Calendar colour" : "Additional calendar colour", input.id), input, reset);
        colourControls.set(source, { row, input, reset });
        input.addEventListener("change", () => {
          colours.set(source.value.trim(), input.value.slice(1).toUpperCase());
          saveColours();
        });
        reset.addEventListener("click", () => {
          colours.delete(source.value.trim());
          saveColours();
          input.focus();
        });
        container.appendChild(row);
        refreshColours();
      };
      addColour(primary.field, primary.input, 1);
      const addAccess = (container: HTMLElement, source: HTMLInputElement, id: number) => {
        if (!supportsWrite()) return;
        const toggle = helpers.toggleRow("Allow editing on this panel",
          `${helpers.idPrefix}calendar-source-write-${id}`, false);
        toggle.row.classList.add("sp-family-calendar-access");
        accessControls.set(source, toggle);
        toggle.input.addEventListener("change", () => {
          const entity = source.value.trim();
          if (toggle.input.checked) writable.add(entity);
          else writable.delete(entity);
          saveAccess(selectedCalendars());
          refreshAccess();
        });
        container.appendChild(toggle.row);
        refreshAccess();
      };
      addAccess(primary.field, primary.input, 1);

      const syncSources = () => {
        const calendars = selectedCalendars();
        button.options = setConfigOptionValue(button.options, SOURCES, calendars
          .filter(entity => entity !== primary.input.value.trim()).join("|"));
        // Keep older cards' profile masks associated with their original entities when sources move.
        const masks = calendars.map(entity => assignment.get(entity) || 0);
        button.options = setConfigOptionValue(button.options, CALENDAR_SOURCE_PROFILES,
          masks.some(Boolean) ? masks.map(mask => mask.toString(16).padStart(2, "0")).join("") : "");
        saveAccess(calendars);
        saveColours();
        refreshAccess();
      };
      let nextSourceId = 2;
      const addSource = (value: string) => {
        const id = nextSourceId++;
        const row = document.createElement("div");
        row.className = "sp-family-calendar-source";
        const extra = helpers.renderCardEntityField(row, button, helpers, {
          entity: {
            label: "Additional calendar",
            idSuffix: "calendar-" + id,
            value,
            domains: ["calendar"],
            bindName: "",
            placeholder: "calendar.school",
          },
        });
        extra.input.maxLength = 96;
        helpers.requireEntityDomain(extra.input, ["calendar"], "Choose a calendar entity (calendar.*).");
        inputs.push(extra.input);
        extra.input.addEventListener("change", syncSources);
        const remove = document.createElement("button");
        remove.type = "button";
        remove.className = "sp-secondary-btn";
        remove.textContent = "Remove";
        remove.setAttribute("aria-label", "Remove additional calendar");
        remove.addEventListener("click", () => {
          inputs.splice(inputs.indexOf(extra.input), 1);
          accessControls.delete(extra.input);
          colourControls.delete(extra.input);
          row.remove();
          addCalendar.disabled = false;
          syncSources();
          addCalendar.focus();
        });
        row.appendChild(remove);
        addColour(row, extra.input, id);
        addAccess(row, extra.input, id);
        additional.appendChild(row);
        addCalendar.disabled = inputs.length >= ADDITIONAL_LIMIT;
        return extra.input;
      };
      initial.slice(0, ADDITIONAL_LIMIT).forEach(addSource);
      addCalendar.addEventListener("click", () => {
        if (inputs.length >= ADDITIONAL_LIMIT) return;
        const input = addSource("");
        helpers.refreshEntityDatalist(input);
        input.focus();
      });
      primary.input.addEventListener("change", syncSources);

      for (const { key, label, options } of PREFERENCES) {
        helpers.renderCardModeSelector(calendarSettings.section, button, helpers, {
          mode: {
            label,
            idSuffix: key.replaceAll("_", "-"),
            options,
            value: configOptionValue(button.options, key),
            onChange(this: HTMLSelectElement) {
              button.options = setConfigOptionValue(button.options, key, this.value);
              helpers.saveField("options", button.options);
            },
          },
        });
      }
      const preview = helpers.toggleRow("Show next event on wide cards", helpers.idPrefix + "calendar-show-next",
        configOptionEnabled(button.options, SHOW_NEXT));
      preview.input.addEventListener("change", () => {
        button.options = setConfigOption(button.options, SHOW_NEXT, preview.input.checked);
        helpers.saveField("options", button.options);
      });
      cardSettings.section.appendChild(preview.row);
      panel.append(calendarSettings.panel, cardSettings.panel);
    },
    renderPreview(button, helpers) {
      return fields.cardBadgePreview(button, helpers, {
        label: button.label || cardContractCardLabel(TYPE),
        iconFallback: "Clock",
      });
    },
  });
}
