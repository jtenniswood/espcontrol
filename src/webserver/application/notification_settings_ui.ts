import type { AppState } from "../state/types";
import type { UiRuntimeState } from "./state";

export function syncNotificationSettingsUi(state: AppState, runtime: UiRuntimeState): void {
    const els = runtime.els;
    const timeout = state.notificationTimeout;
    const fit = state.notificationImageFit;
    const timed = timeout !== null && timeout > 0;
    if (els.notificationSettingsCard) els.notificationSettingsCard.hidden = timeout === null && fit === null;
    els.notificationDismissField?.classList.toggle("sp-hidden", timeout === null);
    els.notificationDelayField?.classList.toggle("sp-hidden", !timed);
    els.notificationImageFitField?.classList.toggle("sp-hidden", fit === null);
    if (els.setNotificationDismiss) els.setNotificationDismiss.value = timed ? "delay" : "manual";
    if (timed && els.setNotificationDelay) els.setNotificationDelay.value = String(timeout);
    if (fit !== null && els.setNotificationImageFit) els.setNotificationImageFit.value = fit;
}
