import { preserveCardColorOptions } from "../model/config_primitives";
import { state } from "../state/app_instance";
import {
    configOptionEnabled,
    configOptionValue,
    setConfigOption,
    setConfigOptionValue,
} from "../model/config_primitives";
import { cardContractOptionName } from "../generated/card_contract";
import type { ApplicationLayoutState } from "./application_context";
import type { ConfigMediaOptionsFeature } from "./config_media_options";
import {
    IMAGE_ICON_OPTION,
    IMAGE_LABEL_OPTION,
    IMAGE_MODAL_MODE_OPTION,
    cardBackgroundImage,
    cardContractOptionDefaultValue,
    cardContractOptionSpec,
} from "./config_option_core";
export const WEATHER_RADAR_OPTION = cardContractOptionName("weather_radar");

// Radar uses the same saved card type and runtime as Camera.
export function isWeatherRadarCard(button?: { type?: string; options?: string }): boolean {
    return button?.type === "image" && configOptionEnabled(button.options, WEATHER_RADAR_OPTION);
}

export interface ConfigImageOptionsDependencies {
    readonly layout: ApplicationLayoutState;
    readonly mediaOptions: Pick<ConfigMediaOptionsFeature, "mediaEditorMode">;
    readonly showBanner: (message: string, kind: "error") => void;
}

export function createConfigImageOptionsFeature(dependencies: ConfigImageOptionsDependencies) {
    const layout = dependencies.layout;
    const mediaEditorMode = dependencies.mediaOptions.mediaEditorMode;
    const IMAGE_SLOT_CAPACITY = Math.max(0, Number(layout.config.imageSlotCapacity) || 0);
    const CARD_BACKGROUND_IMAGE_LIMIT = Math.max(0, Number(layout.config.cardBackgroundImageLimit) || layout.numSlots);
    let parseSubpage: ((value: string) => any) | undefined;
    function connectSubpageParser(parser: (value: string) => any) {
        parseSubpage = parser;
    }
    function parseSubpageConfig(value: string) {
        if (!parseSubpage)
            throw new Error("Image options used before the subpage parser was connected");
        return parseSubpage(value);
    }
    // ── Image Card Options ─────────────────────────────────────────────
    function imageModalModeValues(this: any) {
        var spec: any = cardContractOptionSpec("image", IMAGE_MODAL_MODE_OPTION);
        return spec && spec.values ? spec.values.slice() : [];
    }
    function normalizeImageModalMode(this: any, value?: any) {
        value = String(value || "").trim();
        var fallback: any = cardContractOptionDefaultValue("image", IMAGE_MODAL_MODE_OPTION, "fill");
        return imageModalModeValues().indexOf(value) >= 0 ? value : fallback;
    }
    function imageSlotCapacity(this: any) {
        return IMAGE_SLOT_CAPACITY;
    }
    function cardBackgroundImageLimit(this: any) {
        return CARD_BACKGROUND_IMAGE_LIMIT;
    }
    function cardBackgroundImageLimitMessage(this: any) {
        return "Every card position on this display can use a background image.";
    }
    function imageSlotCapacityMessage(this: any) {
        if (IMAGE_SLOT_CAPACITY <= 0)
            return "Image cards are not available on this display.";
        var disabled: readonly string[] = layout.config.disabledCardTypes || [];
        var cameraAvailable: boolean = disabled.indexOf("image") < 0;
        var mediaCoverArtAvailable: boolean = disabled.indexOf("media_cover_art") < 0;
        if (cameraAvailable && !mediaCoverArtAvailable) {
            return "This display supports up to " + IMAGE_SLOT_CAPACITY +
                (IMAGE_SLOT_CAPACITY === 1 ? " Camera or Radar card" : " Camera or Radar cards") +
                " across the main page and subpages.";
        }
        if (!cameraAvailable && mediaCoverArtAvailable) {
            return "This display supports up to " + IMAGE_SLOT_CAPACITY +
                " Media Cover Art card" + (IMAGE_SLOT_CAPACITY === 1 ? "." : "s.");
        }
        return "Image and Media Cover Art cards use shared image slots. You can save up to " +
            IMAGE_SLOT_CAPACITY + " of these cards across the main page and subpages.";
    }
    function isImageCard(this: any, button?: any) {
        return !!button && (button.type === "image" ||
            (button.type === "media" && mediaEditorMode(button.sensor) === "cover_art"));
    }
    function activeGridSlots(this: any, grid?: any) {
        var slots: any = [];
        var seen: any = {};
        (grid || []).forEach(function (this: any, slot?: any) {
            if (slot <= 0 || seen[slot])
                return;
            seen[slot] = true;
            slots.push(slot);
        });
        return slots;
    }
    function imageCardCountInButtons(this: any, buttons?: any, grid?: any) {
        var count: any = 0;
        var slots: any = activeGridSlots(grid);
        if (!slots.length && buttons && buttons.length) {
            for (var fallbackSlot: any = 1; fallbackSlot <= buttons.length; fallbackSlot++) {
                slots.push(fallbackSlot);
            }
        }
        slots.forEach(function (this: any, slot?: any) {
            if (isImageCard(buttons && buttons[slot - 1]))
                count++;
        });
        return count;
    }
    function imageCardCountInSubpage(this: any, sp?: any) {
        return imageCardCountInButtons(sp && sp.buttons, sp && sp.grid);
    }
    function imageCardCountInClipboardEntry(this: any, entry?: any) {
        var count: any = isImageCard(entry) ? 1 : 0;
        if (entry && entry.subpageConfig) {
            count += imageCardCountInSubpage(parseSubpageConfig(entry.subpageConfig));
        }
        return count;
    }
    function imageCardCountInClipboardEntries(this: any, entries?: any) {
        var count: any = 0;
        (entries || []).forEach(function (this: any, entry?: any) {
            count += imageCardCountInClipboardEntry(entry);
        });
        return count;
    }
    function imageCardCountWithCandidate(this: any, candidate?: any) {
        var count: any = 0;
        var matchedCandidate: any = false;
        activeGridSlots(state.grid).forEach(function (this: any, slot?: any) {
            var button: any = state.buttons[slot - 1];
            if (candidate && !candidate.isSub && candidate.slot === slot) {
                button = candidate.button;
                matchedCandidate = true;
            }
            if (isImageCard(button))
                count++;
        });
        for (var homeSlot in state.subpages) {
            var sp: any = state.subpages[homeSlot];
            activeGridSlots(sp && sp.grid).forEach(function (this: any, slot?: any) {
                var button: any = sp && sp.buttons && sp.buttons[slot - 1];
                if (candidate && candidate.isSub &&
                    String(candidate.homeSlot) === String(homeSlot) &&
                    candidate.slot === slot) {
                    button = candidate.button;
                    matchedCandidate = true;
                }
                if (isImageCard(button))
                    count++;
            });
        }
        if (candidate && !matchedCandidate && isImageCard(candidate.button))
            count++;
        return count;
    }
    function canAddImageCards(this: any, extraCount?: any) {
        extraCount = parseInt(extraCount || 0, 10);
        if (!isFinite(extraCount) || extraCount <= 0)
            return true;
        return imageCardCountWithCandidate() + extraCount <= IMAGE_SLOT_CAPACITY;
    }
    function cardBackgroundImageCountWithCandidate(this: any, candidate?: any) {
        var buttons: any = state.buttons;
        var grid: any = state.grid;
        if (candidate && candidate.isSub) {
            var subpage: any = state.subpages && state.subpages[candidate.homeSlot];
            buttons = subpage && subpage.buttons || [];
            grid = subpage && subpage.grid || [];
        }
        var count: any = 0;
        var matchedCandidate: any = false;
        activeGridSlots(grid).forEach(function (this: any, slot?: any) {
            var button: any = buttons && buttons[slot - 1];
            if (candidate && candidate.slot === slot) {
                button = candidate.button;
                matchedCandidate = true;
            }
            if (cardBackgroundImage(button))
                count++;
        });
        if (candidate && !matchedCandidate && cardBackgroundImage(candidate.button))
            count++;
        return count;
    }
    function showImageCardLimitBanner(this: any) {
        dependencies.showBanner(imageSlotCapacityMessage(), "error");
    }
    function showCardBackgroundImageLimitBanner(this: any) {
        dependencies.showBanner(cardBackgroundImageLimitMessage(), "error");
    }
    function imageModalMode(this: any, b?: any) {
        return normalizeImageModalMode(configOptionValue(b && b.options, IMAGE_MODAL_MODE_OPTION));
    }
    function imageLabelEnabled(this: any, b?: any) {
        return !!(b && configOptionEnabled(b.options, IMAGE_LABEL_OPTION));
    }
    function imageIconEnabled(this: any, b?: any) {
        return !!(b && configOptionEnabled(b.options, IMAGE_ICON_OPTION));
    }
    function validImageRefreshTrigger(value: string) {
        return /^(binary_sensor|event)\.[a-z0-9_]+$/.test(value);
    }
    function normalizeImageOptions(this: any, options?: any, entity?: string, draft = false) {
        var out: any = "";
        if (configOptionEnabled(options, IMAGE_LABEL_OPTION)) {
            out = setConfigOption(out, IMAGE_LABEL_OPTION, true);
        }
        if (configOptionEnabled(options, IMAGE_ICON_OPTION)) {
            out = setConfigOption(out, IMAGE_ICON_OPTION, true);
        }
        var modalMode: any = normalizeImageModalMode(configOptionValue(options, IMAGE_MODAL_MODE_OPTION));
        if (modalMode !== cardContractOptionDefaultValue("image", IMAGE_MODAL_MODE_OPTION, "fill")) {
            out = setConfigOptionValue(out, IMAGE_MODAL_MODE_OPTION, modalMode);
        }
        if (!entity || entity.startsWith("camera.")) {
            const mode = configOptionValue(options, "image_modal_refresh_mode");
            const trigger = configOptionValue(options, "image_modal_refresh_trigger");
            if (mode === "periodic") {
                out = setConfigOptionValue(out, "image_modal_refresh_mode", mode);
                const interval = configOptionValue(options, "image_modal_refresh_interval");
                if (interval === "5" || interval === "30")
                    out = setConfigOptionValue(out, "image_modal_refresh_interval", interval);
            } else if (mode === "activity" && (draft || validImageRefreshTrigger(trigger))) {
                out = setConfigOptionValue(out, "image_modal_refresh_mode", mode);
                out = setConfigOptionValue(out, "image_modal_refresh_trigger", trigger);
            }
        }
        if (configOptionEnabled(options, WEATHER_RADAR_OPTION))
            out = setConfigOption(out, WEATHER_RADAR_OPTION, true);
        return preserveCardColorOptions(options, out);
    }
    function setImageLabelEnabled(this: any, b?: any, enabled?: any) {
        if (!b)
            return "";
        b.options = setConfigOption(b.options, IMAGE_LABEL_OPTION, !!enabled);
        b.options = normalizeImageOptions(b.options, b.entity, true);
        return b.options;
    }
    function setImageIconEnabled(this: any, b?: any, enabled?: any) {
        if (!b)
            return "";
        b.options = setConfigOption(b.options, IMAGE_ICON_OPTION, !!enabled);
        b.options = normalizeImageOptions(b.options, b.entity, true);
        return b.options;
    }
    function setImageModalMode(this: any, b?: any, value?: any) {
        if (!b)
            return "";
        var mode: any = normalizeImageModalMode(value);
        b.options = setConfigOptionValue(b.options, IMAGE_MODAL_MODE_OPTION, mode === "fill" ? "" : mode);
        b.options = normalizeImageOptions(b.options, b.entity, true);
        return b.options;
    }
    return {
        connectSubpageParser,
        imageModalModeValues,
        normalizeImageModalMode,
        imageSlotCapacity,
        cardBackgroundImageLimit,
        cardBackgroundImageLimitMessage,
        imageSlotCapacityMessage,
        isImageCard,
        activeGridSlots,
        imageCardCountInButtons,
        imageCardCountInSubpage,
        imageCardCountInClipboardEntry,
        imageCardCountInClipboardEntries,
        imageCardCountWithCandidate,
        cardBackgroundImageCountWithCandidate,
        canAddImageCards,
        showImageCardLimitBanner,
        showCardBackgroundImageLimitBanner,
        imageModalMode,
        imageLabelEnabled,
        imageIconEnabled,
        normalizeImageOptions,
        validImageRefreshTrigger,
        setImageLabelEnabled,
        setImageIconEnabled,
        setImageModalMode,
    };
}

export type ConfigImageOptionsFeature = ReturnType<typeof createConfigImageOptionsFeature>;
