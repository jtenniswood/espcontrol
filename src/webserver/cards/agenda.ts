import { cardSizeDefinition } from "../model/grid";
import type { CardDefinition, CardRegistry, CardUiServices } from "../application/card_registry";
import { configOptionValue, setConfigOptionValue } from "../model/config_primitives";
import {
  cardContractCardLabel, cardContractDefaultConfig, cardContractDomains, cardContractOptions, cardContractPickerKey,
} from "../generated/card_contract";

const AGENDA_METADATA = {
  entity: {
    label: "Calendar",
    idSuffix: "entity",
    placeholder: "e.g. calendar.family",
    domains: cardContractDomains("agenda"),
    requiredMessage: "Choose a calendar before saving.",
  },
};

const SUPPORTING_INFORMATION = "supporting_information";
type CompactAgendaType = "agenda_now" | "agenda_next";
type AgendaType = "agenda" | CompactAgendaType;

const AGENDA_TYPES: [AgendaType, string][] = [
  ["agenda", "Agenda"],
  ["agenda_now", "Now"],
  ["agenda_next", "Next"],
];

function agendaDetails(type: CompactAgendaType, options: string) {
  const spec = cardContractOptions(type).find(option => option.name === SUPPORTING_INFORMATION);
  const stored = configOptionValue(options, SUPPORTING_INFORMATION);
  const fallback = spec?.defaultValue ?? "countdown";
  return {
    choices: spec?.values ?? [],
    selected: spec?.values?.includes(stored) ? stored : fallback,
    fallback,
  };
}

export function renderCalendarTypeSelector(
  panel: HTMLElement,
  button: { type: string; icon: string },
  helpers: any,
  cardUi: CardUiServices,
  supportsCalendar: boolean,
): void {
  const options = supportsCalendar || button.type === "family_calendar"
    ? [...AGENDA_TYPES, ["family_calendar", cardContractCardLabel("family_calendar")]]
    : AGENDA_TYPES;
  helpers.renderCardModeSelector(panel, button, helpers, {
    mode: {
      idSuffix: "calendar-type",
      options,
      value: button.type,
      onChange(this: HTMLSelectElement) {
        button.type = this.value;
        button.icon = cardContractDefaultConfig(button.type).icon;
        helpers.saveField("type", button.type);
        helpers.saveField("icon", button.icon);
        cardUi.renderButtonSettings();
        cardUi.renderPreview();
      },
    },
  });
}

export function registerAgendaCardType(registry: CardRegistry, cardUi: CardUiServices, supportsCalendar: () => boolean = () => false): void {
  const agendaSettings = (type: AgendaType): CardDefinition => ({
    label: cardContractCardLabel(type),
    pickerKey: cardContractPickerKey(type),
    allowInSubpage: true,
    hideLabel: true,
    cardMetadata: AGENDA_METADATA,
    defaultConfig: () => cardContractDefaultConfig(type),
    onSelect: (button: object) => { Object.assign(button, cardContractDefaultConfig(type)); },
    renderSettings(panel, button, _slot, helpers) {
      renderCalendarTypeSelector(panel, button, helpers, cardUi, supportsCalendar());
      const { input } = helpers.renderCardEntityField(panel, button, helpers, AGENDA_METADATA);
      helpers.requireEntityDomain(input, ["calendar"], "Choose a calendar entity (calendar.*).");
    },
  });
  registry.register("agenda", {
    ...agendaSettings("agenda"),
    renderPreview(_button, helpers) {
      const { rowSpan, colSpan } = cardSizeDefinition(helpers.cardSize);
      const tall = rowSpan > 1;
      return {
        buttonClass: "sp-agenda-card",
        iconHtml: (tall ? '<span class="sp-btn-icon mdi mdi-calendar" aria-hidden="true"></span>' : "") +
          (tall || colSpan > 1 ? '<span class="sp-agenda sp-agenda-events' + (tall ? '' : ' sp-agenda-horizontal') + '">' +
          '<span class="sp-agenda-day"><span class="sp-agenda-heading">Today</span>' +
          '<span class="sp-agenda-row"><span>School holidays</span><span class="sp-agenda-time">All day</span></span>' +
          '<span class="sp-agenda-row"><span>Dentist</span><span class="sp-agenda-time">09:30</span></span></span>' +
          '<span class="sp-agenda-day"><span class="sp-agenda-heading">Tomorrow</span>' +
          '<span class="sp-agenda-row"><span>Football practice</span><span class="sp-agenda-time">16:00</span></span></span></span>' :
          '<span class="sp-agenda sp-agenda-placeholder">Resize to Large</span>'),
        labelHtml: "",
        labelEditable: false,
      };
    },
  });

  const compact = (type: CompactAgendaType, icon: string,
                   title: string, range: string, timing: string): CardDefinition => {
    const settings = agendaSettings(type);
    return {
      ...settings,
      renderSettings(panel, button, slot, helpers) {
        settings.renderSettings?.(panel, button, slot, helpers);
        const detail = agendaDetails(type, button.options);
        const labels: Record<string, string> = { off: "Off", countdown: "Countdown", time_range: "Time Range" };
        const field = helpers.selectField("Supporting Information", helpers.idPrefix + "supporting-information",
          detail.choices.map(value => [value, labels[value]]), detail.selected, function (this: HTMLSelectElement) {
            button.options = setConfigOptionValue(button.options, SUPPORTING_INFORMATION,
              this.value === detail.fallback ? "" : this.value);
            helpers.saveField("options", button.options);
            cardUi.renderPreview();
          });
        panel.appendChild(field.field);
      },
      renderPreview(button, helpers) {
        const { selected } = agendaDetails(type, button.options);
        const { rowSpan, colSpan } = cardSizeDefinition(helpers.cardSize);
        const showDetail = selected !== "off";
        const single = rowSpan === 1 && colSpan === 1;
        const caption = '<span class="sp-btn-label">' + title + '</span>';
        const detail = '<span class="sp-card-sublabel">' + (selected === "time_range" ? range : timing) + '</span>';
        return {
          buttonClass: single ? (showDetail ? "sp-calendar-single sp-calendar-single-detail" : "sp-calendar-single") : "",
          iconHtml: '<span class="sp-btn-icon mdi mdi-' + icon + '" aria-hidden="true"></span>',
          labelHtml: showDetail
            ? '<span class="sp-btn-label-row sp-card-label-stack sp-calendar-event-label">' + caption + detail + '</span>'
            : caption,
          labelEditable: false,
        };
      },
    };
  };
  registry.register("agenda_now", compact("agenda_now", "material-symbol-calendar-check", "Dentist", "09:30 - 10:30", "32 min left"));
  registry.register("agenda_next", compact("agenda_next", "material-symbol-event-upcoming", "Football practice", "16:00 - 17:00", "In 23 min"));
}
