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
                   title: string, time: string): CardDefinition => ({
    ...agendaSettings(type, label),
    renderPreview() {
      return {
        iconHtml: '<span class="sp-btn-icon mdi mdi-' + icon + '" aria-hidden="true"></span>',
        labelHtml: '<span class="sp-btn-label-row sp-card-label-stack"><span class="sp-btn-label">' + label +
          '</span><span class="sp-card-sublabel">' + title +
          '</span><span class="sp-card-sublabel">' + time + '</span></span>',
        labelEditable: false,
      };
    },
  });
  registry.register("agenda_now", compact("agenda_now", "Now", "clock-outline", "Dentist", "09:30-10:00"));
  registry.register("agenda_next", compact("agenda_next", "Next", "progress-clock", "Football practice", "16:00-17:00"));
}
