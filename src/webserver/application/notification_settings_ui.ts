import { ENTITY_CATALOG } from "../generated/entity_catalog";
import { parseNotificationImageFit, parseNotificationTimeout } from "../model/settings";
import type { ApplicationApiFeature } from "./api";
import type { ControlsFieldsFeature } from "./controls_fields";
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

export function buildNotificationSettingsCard(
    state: AppState,
    runtime: UiRuntimeState,
    fields: Pick<ControlsFieldsFeature, "fieldWithControl" | "makeCollapsibleCard" | "selectField">,
    requestApi: Pick<ApplicationApiFeature, "postNumber" | "postSelect">,
): HTMLElement {
    const { fieldWithControl, makeCollapsibleCard, selectField } = fields;
    const els = runtime.els;
    const body = document.createElement("div");
    const delay = document.createElement("input");
    delay.id = "sp-set-notification-delay";
    delay.className = "sp-input";
    delay.type = "number";
    delay.inputMode = "numeric";
    delay.min = "1";
    delay.max = "3600";
    delay.step = "1";
    delay.value = "5";
    const delayField = fieldWithControl("Duration (seconds)", delay.id, delay);
    function saveTimeout(seconds: number): void {
        state.notificationTimeout = seconds;
        syncNotificationSettingsUi(state, runtime);
        void requestApi.postNumber(ENTITY_CATALOG.entities.notification_timeout.name, seconds);
    }
    const dismiss = selectField("Dismiss notifications", "sp-set-notification-dismiss", [
        { value: "manual", label: "Until dismissed" },
        { value: "delay", label: "After a delay" },
    ], "manual", () => {
        saveTimeout(dismiss.select.value === "delay" ? parseNotificationTimeout(delay.value) || 5 : 0);
    });
    delay.addEventListener("change", () => {
        if (!state.notificationTimeout) return;
        const seconds = parseNotificationTimeout(delay.value);
        if (seconds && delay.validity.valid) saveTimeout(seconds);
        else syncNotificationSettingsUi(state, runtime);
    });

    const imageFit = selectField("Image fit", "sp-set-notification-image-fit", [
        { value: "Fit", label: "Fit (show whole image)" },
        { value: "Fill", label: "Fill (crop to fit)" },
    ], "Fit", () => {
        const fit = parseNotificationImageFit(imageFit.select.value);
        if (fit === null) return;
        state.notificationImageFit = fit;
        void requestApi.postSelect(ENTITY_CATALOG.entities.notification_image_fit.name, fit);
    });
    body.append(dismiss.field, delayField, imageFit.field);
    const card = makeCollapsibleCard("Notifications", body, true);
    els.notificationSettingsCard = card;
    els.notificationDismissField = dismiss.field;
    els.notificationDelayField = delayField;
    els.notificationImageFitField = imageFit.field;
    els.setNotificationDelay = delay;
    els.setNotificationDismiss = dismiss.select;
    els.setNotificationImageFit = imageFit.select;
    syncNotificationSettingsUi(state, runtime);
    return card;
}
