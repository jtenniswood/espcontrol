import { cardSizeDefinition } from "../model/grid";
import type { CardDefinition, CardRegistry } from "../application/card_registry";
import { cardContractDefaultConfig, cardContractDomains } from "../generated/card_contract";

const AGENDA_METADATA = {
  entity: {
    label: "Calendar",
    idSuffix: "entity",
    placeholder: "e.g. calendar.family",
    domains: cardContractDomains("agenda"),
    requiredMessage: "Choose a calendar before saving.",
  },
};

export function registerAgendaCardType(registry: CardRegistry): void {
  const agendaSettings = (type: "agenda" | "agenda_now" | "agenda_next", label: string): CardDefinition => ({
    label,
    allowInSubpage: true,
    hideLabel: true,
    cardMetadata: AGENDA_METADATA,
    defaultConfig: () => cardContractDefaultConfig(type),
    onSelect: (button: object) => { Object.assign(button, cardContractDefaultConfig(type)); },
    renderSettings(panel, button, _slot, helpers) {
      const { input } = helpers.renderCardEntityField(panel, button, helpers, AGENDA_METADATA);
      helpers.requireEntityDomain(input, ["calendar"], "Choose a calendar entity (calendar.*).");
    },
  });
  registry.register("agenda", {
    ...agendaSettings("agenda", "Agenda"),
    renderPreview(_button, helpers) {
      const { rowSpan, colSpan } = cardSizeDefinition(helpers.cardSize);
      const large = rowSpan >= 2 && colSpan >= 2;
      return {
        buttonClass: "sp-agenda-card",
        iconHtml: large ? '<span class="sp-agenda"><strong>Today</strong>' +
          '<span class="sp-agenda-events"><span>All day</span><span>School holidays</span>' +
          '<span>09:30</span><span>Dentist</span><span>16:00</span><span>Football practice</span></span>' +
          '<span class="sp-agenda-overflow">+2 more</span></span>' :
          '<span class="sp-agenda">Resize to Large</span>',
        labelHtml: "",
        labelEditable: false,
      };
    },
  });

  const compact = (type: "agenda_now" | "agenda_next", label: string, icon: string,
                   title: string, range: string, timing: string): CardDefinition => ({
    ...agendaSettings(type, label),
    renderPreview(_button, helpers) {
      const { rowSpan, colSpan } = cardSizeDefinition(helpers.cardSize);
      const caption = '<span class="sp-btn-label">' + title + '</span>';
      const detail = rowSpan > 1
        ? '<span class="sp-card-sublabel">' + range + '</span><span class="sp-card-sublabel">' + timing + '</span>'
        : '<span class="sp-card-sublabel">' + range + ' · ' + timing + '</span>';
      return {
        iconHtml: '<span class="sp-btn-icon mdi mdi-' + icon + '" aria-hidden="true"></span>',
        labelHtml: rowSpan > 1 || colSpan > 1
          ? '<span class="sp-btn-label-row sp-card-label-stack">' + caption + detail + '</span>'
          : caption,
        labelEditable: false,
      };
    },
  });
  registry.register("agenda_now", compact("agenda_now", "Now", "material-symbol-calendar-check", "Dentist", "09:30 - 10:30", "32 min left"));
  registry.register("agenda_next", compact("agenda_next", "Next", "material-symbol-event-upcoming", "Football practice", "16:00 - 17:00", "In 23 min"));
}
