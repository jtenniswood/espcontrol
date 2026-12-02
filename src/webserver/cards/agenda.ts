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

export function registerAgendaCardType(registry: CardRegistry, cardUi: CardUiServices): void {
  const agendaSettings = (type: AgendaType): CardDefinition => ({
    label: cardContractCardLabel(type),
    pickerKey: cardContractPickerKey(type),
    allowInSubpage: true,
    hideLabel: true,
    cardMetadata: AGENDA_METADATA,
    defaultConfig: () => cardContractDefaultConfig(type),
    onSelect: (button: object) => { Object.assign(button, cardContractDefaultConfig(type)); },
    renderSettings(panel, button, _slot, helpers) {
      helpers.renderCardModeSelector(panel, button, helpers, {
        mode: {
          idSuffix: "calendar-type",
          options: AGENDA_TYPES,
          value: type,
          onChange(this: HTMLSelectElement) {
            const nextType = this.value;
            button.type = nextType;
            button.icon = cardContractDefaultConfig(nextType).icon;
            helpers.saveField("type", nextType);
            helpers.saveField("icon", button.icon);
            cardUi.renderButtonSettings();
            cardUi.renderPreview();
          },
        },
      });
      const { input } = helpers.renderCardEntityField(panel, button, helpers, AGENDA_METADATA);
      helpers.requireEntityDomain(input, ["calendar"], "Choose a calendar entity (calendar.*).");
    },
  });
  registry.register("agenda", {
    ...agendaSettings("agenda"),
    renderPreview(_button, helpers) {
      const { rowSpan, colSpan } = cardSizeDefinition(helpers.cardSize);
      const tall = rowSpan > 1;
      const wide = !tall && colSpan > 1;
      return {
        buttonClass: "sp-agenda-card" + (wide ? " sp-agenda-wide" : ""),
        iconHtml: (tall ? '<span class="sp-btn-icon mdi mdi-calendar" aria-hidden="true"></span>' : "") +
          (tall || wide ? '<span class="sp-agenda"><strong>Today</strong>' +
          '<span class="sp-agenda-events"><span>All day</span><span>School holidays</span>' +
          '<span>09:30</span><span>Dentist</span>' +
          (tall ? '<span>16:00</span><span>Football practice</span>' : "") + '</span>' +
          '<span class="sp-agenda-overflow">' + (tall ? "+2 more" : "+3 more") + '</span></span>' :
          '<span class="sp-agenda">Resize to Large</span>'),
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
        const { rowSpan, colSpan } = cardSizeDefinition(helpers.cardSize);
        const { selected } = agendaDetails(type, button.options);
        const caption = '<span class="sp-btn-label">' + title + '</span>';
        const detail = '<span class="sp-card-sublabel">' + (selected === "time_range" ? range : timing) + '</span>';
        return {
          iconHtml: '<span class="sp-btn-icon mdi mdi-' + icon + '" aria-hidden="true"></span>',
          labelHtml: (rowSpan > 1 || colSpan > 1) && selected !== "off"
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
