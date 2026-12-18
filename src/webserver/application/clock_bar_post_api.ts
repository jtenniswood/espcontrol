import type { EntityStateFeature } from "./entity_state";
import type { ApplicationApiFeature } from "./api";
export interface ClockBarPostApiFeature {
    postClockBrightnessDay(value?: any): void;
    postClockBrightnessNight(value?: any): void;
    postClockScreensaver(on?: any): any;
    postClockWallpaper(on?: any): any;
    postClockWallpaperDimming(value?: any): void;
    postClockDate(on?: any): any;
    postClockBar(on?: any): void;
    postClockBarTemperatureEntities(value?: any): any;
    postClockBarTime(on?: any): void;
    postClockBarNightMode(on?: any): void;
    postNetworkStatusIcon(on?: any): void;
    postBatteryStatus(on?: any): void;
    voiceServicesPostUrls(on?: any): any;
    postVoiceServices(on?: any): void;
    postAlarmDelayAudio(on?: any): void;
    postAlarmDelayTts(on?: any): void;
    postAlarmDelayEntryAnnouncement(value?: any): void;
    postAlarmDelayExitAnnouncement(value?: any): void;
    postAlarmDelayBeepVolume(value?: any): void;
    postAlarmDelayFinalCountdown(value?: any): void;
    postClockBarTemperaturePrecision(value: number): void;
    postTemperatureDegreeSymbol(on?: any): void;
    postSubpageChevron(on?: any): void;
}

export function createClockBarPostApiFeature(
    entityState: Pick<EntityStateFeature, "entityName" | "entityObjectIds" | "entityPostUrls">,
    requestApi: Pick<ApplicationApiFeature, "post" | "postOptional" | "postTextWithObjectIds" | "postNumberWithObjectIds" | "postSwitchWithObjectIds">,
): ClockBarPostApiFeature {
    const { entityName, entityObjectIds, entityPostUrls } = entityState;
    const { post, postOptional, postTextWithObjectIds, postNumberWithObjectIds, postSwitchWithObjectIds } = requestApi;
    // ── Clock Bar Post API ────────────────────────────────────────────────
    function postClockBrightnessDay(this: any, value?: any) {
        postNumberWithObjectIds(entityName("screen_saver_daytime_clock_brightness"), entityObjectIds("screen_saver_daytime_clock_brightness"), value);
    }
    function postClockBrightnessNight(this: any, value?: any) {
        postNumberWithObjectIds(entityName("screen_saver_nighttime_clock_brightness"), entityObjectIds("screen_saver_nighttime_clock_brightness"), value);
    }
    function postClockScreensaver(this: any, on?: any) {
        return postSwitchWithObjectIds(entityName("screen_saver_clock"), entityObjectIds("screen_saver_clock"), on);
    }
    function postClockWallpaperDimming(value?: any) {
        postNumberWithObjectIds(entityName("screen_saver_wallpaper_dimming"), entityObjectIds("screen_saver_wallpaper_dimming"), value);
    }
    function postClockWallpaper(on?: any) {
        return postSwitchWithObjectIds(entityName("screen_saver_show_wallpaper"), entityObjectIds("screen_saver_show_wallpaper"), on);
    }
    function postClockDate(on?: any) {
        return postSwitchWithObjectIds(entityName("screen_saver_show_date"), entityObjectIds("screen_saver_show_date"), on);
    }
    var CLOCK_BAR_UNAVAILABLE: any = "Clock bar setting is not available on this firmware. Update the device firmware, then reload this page.";
    function postClockBar(this: any, on?: any) {
        postSwitchWithObjectIds(entityName("screen_clock_bar"), entityObjectIds("screen_clock_bar"), on, CLOCK_BAR_UNAVAILABLE);
    }
    function postClockBarTemperatureEntities(this: any, value?: any) {
        var name: any = entityName("clock_bar_temperature_entities");
        var objectIds: any = entityObjectIds("clock_bar_temperature_entities");
        return postOptional(entityPostUrls("text", name, objectIds, "set?value=" + encodeURIComponent(value)));
    }
    var CLOCK_BAR_TIME_UNAVAILABLE: any = "Clock bar time setting is not available on this firmware. Update the device firmware, then reload this page.";
    function postClockBarTime(this: any, on?: any) {
        postSwitchWithObjectIds(entityName("screen_clock_bar_time"), entityObjectIds("screen_clock_bar_time"), on, CLOCK_BAR_TIME_UNAVAILABLE);
    }
    var CLOCK_BAR_NIGHT_MODE_UNAVAILABLE: any = "Clock bar night mode icon setting is not available on this firmware. Update the device firmware, then reload this page.";
    function postClockBarNightMode(this: any, on?: any) {
        postSwitchWithObjectIds(entityName("screen_clock_bar_night_mode"), entityObjectIds("screen_clock_bar_night_mode"), on, CLOCK_BAR_NIGHT_MODE_UNAVAILABLE);
    }
    var NETWORK_STATUS_ICON_UNAVAILABLE: any = "Network status icon setting is not available on this firmware. Update the device firmware, then reload this page.";
    function postNetworkStatusIcon(this: any, on?: any) {
        postSwitchWithObjectIds(entityName("screen_network_status_icon"), entityObjectIds("screen_network_status_icon"), on, NETWORK_STATUS_ICON_UNAVAILABLE);
    }
    var BATTERY_STATUS_UNAVAILABLE: any = "Battery status setting is not available on this firmware. Update the device firmware, then reload this page.";
    function postBatteryStatus(this: any, on?: any) {
        postSwitchWithObjectIds(entityName("screen_battery_status"), entityObjectIds("screen_battery_status"), on, BATTERY_STATUS_UNAVAILABLE);
    }
    var VOICE_SERVICES_UNAVAILABLE: any = "Voice services setting is not available on this firmware. Update the device firmware, then reload this page.";
    function voiceServicesPostUrls(this: any, on?: any) {
        return entityPostUrls("switch", entityName("voice_services"), entityObjectIds("voice_services"), on ? "turn_on" : "turn_off");
    }
    function postVoiceServices(this: any, on?: any) {
        post(voiceServicesPostUrls(on), null, VOICE_SERVICES_UNAVAILABLE);
    }
    function postAlarmDelayAudio(this: any, on?: any) {
        postSwitchWithObjectIds(entityName("alarm_delay_audio"), entityObjectIds("alarm_delay_audio"), on);
    }
    function postAlarmDelayTts(this: any, on?: any) {
        postSwitchWithObjectIds(entityName("alarm_delay_tts"), entityObjectIds("alarm_delay_tts"), on);
    }
    function postAlarmDelayEntryAnnouncement(this: any, value?: any) {
        postTextWithObjectIds(entityName("alarm_delay_entry_announcement"), entityObjectIds("alarm_delay_entry_announcement"), value);
    }
    function postAlarmDelayExitAnnouncement(this: any, value?: any) {
        postTextWithObjectIds(entityName("alarm_delay_exit_announcement"), entityObjectIds("alarm_delay_exit_announcement"), value);
    }
    function postAlarmDelayBeepVolume(this: any, value?: any) {
        postNumberWithObjectIds(entityName("alarm_delay_beep_volume"), entityObjectIds("alarm_delay_beep_volume"), value);
    }
    function postAlarmDelayFinalCountdown(this: any, value?: any) {
        postNumberWithObjectIds(entityName("alarm_delay_final_countdown"), entityObjectIds("alarm_delay_final_countdown"), value);
    }
    function postClockBarTemperaturePrecision(value: number) {
        postNumberWithObjectIds(entityName("clock_bar_temperature_precision"), entityObjectIds("clock_bar_temperature_precision"), value,
            "Temperature precision is not available on this firmware. Update the device firmware, then reload this page.");
    }
    var TEMPERATURE_DEGREE_SYMBOL_UNAVAILABLE: any = "Temperature degree symbol setting is not available on this firmware. Update the device firmware, then reload this page.";
    function postTemperatureDegreeSymbol(this: any, on?: any) {
        postSwitchWithObjectIds(entityName("screen_temperature_degree_symbol"), entityObjectIds("screen_temperature_degree_symbol"), on, TEMPERATURE_DEGREE_SYMBOL_UNAVAILABLE);
    }
    var SUBPAGE_CHEVRON_UNAVAILABLE: any = "Subpage chevron setting is not available on this firmware. Update the device firmware, then reload this page.";
    function postSubpageChevron(this: any, on?: any) {
        postSwitchWithObjectIds(entityName("screen_subpage_chevron"), entityObjectIds("screen_subpage_chevron"), on, SUBPAGE_CHEVRON_UNAVAILABLE);
    }
    return {
        postClockBrightnessDay,
        postClockBrightnessNight,
        postClockScreensaver,
        postClockWallpaper,
        postClockWallpaperDimming,
        postClockDate,
        postClockBar,
        postClockBarTemperatureEntities,
        postClockBarTime,
        postClockBarNightMode,
        postNetworkStatusIcon,
        postBatteryStatus,
        voiceServicesPostUrls,
        postVoiceServices,
        postAlarmDelayAudio,
        postAlarmDelayTts,
        postAlarmDelayEntryAnnouncement,
        postAlarmDelayExitAnnouncement,
        postAlarmDelayBeepVolume,
        postAlarmDelayFinalCountdown,
        postClockBarTemperaturePrecision,
        postTemperatureDegreeSymbol,
        postSubpageChevron,
    };
}

export async function loadEditableClockBarPreview(request: typeof fetch): Promise<unknown> {
    const response = await request("/api/v1/clock-bar/preview", { credentials: "include", cache: "no-store" });
    if (response.status === 404) return undefined;
    if (response.status === 204) return null;
    if (!response.ok) throw new Error("Could not read the live clock bar.");
    return response.json();
}

/** Undefined confirms unsupported firmware; failed discovery throws so backups cannot mistake it for a legacy layout. */
export async function loadEditableClockBarLayout(
    request: typeof fetch,
    wait: (milliseconds: number) => Promise<void> = milliseconds => new Promise(resolve => setTimeout(resolve, milliseconds)),
): Promise<unknown> {
    for (let attempt = 0; attempt < 4; attempt++) {
        const capabilities = await request("/api/v1/capabilities", { credentials: "include", cache: "no-store" });
        if (capabilities.status === 503 && attempt < 3) { await wait(2000); continue; }
        if (capabilities.status === 404) return undefined;
        if (!capabilities.ok) throw new Error("Could not discover clock bar support.");
        const support = await capabilities.json();
        if (!support || typeof support !== "object" || Array.isArray(support)) throw new Error("Invalid clock bar capabilities.");
        if (support.clock_bar?.version !== 1) return undefined;
        const response = await request("/api/v1/clock-bar", { credentials: "include", cache: "no-store" });
        if (response.status === 503 && attempt < 3) { await wait(2000); continue; }
        if (!response.ok) throw new Error("Could not read the clock bar layout.");
        return response.json();
    }
    throw new Error("Could not discover clock bar support.");
}
