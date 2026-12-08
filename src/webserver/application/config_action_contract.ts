import { CARD_CONTRACT_OPTION_SELECT_ACTIONS } from "../generated/card_contract";

export const ACTION_CARD_OPTION_SELECT_ACTION = "input_select.select_option";
export const ACTION_CARD_LOCAL_ACTION = "local";
export const ACTION_CARD_STATE_ENTITY_OPTION = "state_entity";
export const ACTION_CARD_STATE_UNIT_OPTION = "state_unit";
export const ACTION_CARD_STATE_PRECISION_OPTION = "state_precision";

export function actionCardSupportsConditionalColours(card: { type: string; sensor: string }): boolean {
    return card.type === "action" && card.sensor !== ACTION_CARD_LOCAL_ACTION &&
        !CARD_CONTRACT_OPTION_SELECT_ACTIONS.some(action => action === card.sensor);
}
