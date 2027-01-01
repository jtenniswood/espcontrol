import { buildGpioRelaySettings, gpioRelayProfileSupported } from "./gpio_relays";
import { buildScreensaverPinSettings } from "./screensaver_pin";
import { resetAwareFetch } from "../api/reset_session";
import { state } from "../state/app_instance";
import { NTP_SERVER_DEFAULTS } from "../state/app_state";
import { WEB_UI_COLORS } from "../state/ui_tokens";
import { createColorSwatches } from "../components/color_swatches";
import {
    normalizeBrightnessMode,
    normalizeLanguage,
    normalizeTemperatureUnit,
    normalizeForecastOrder,
    normalizeForecastLayout,
    VOLUME_INCREMENT_OPTIONS,
    normalizeTimeOfDay,
    normalizeThemeMode,
    normalizeThemeAutoMethod,
} from "../model/settings";
import { syncThemeSettingsUi } from "./theme_settings_ui";
import { syncCardCurveUi } from "./card_curve_ui";
import { normalizeCardCurve } from "../model/settings";
import type { ConfigCodecFeature } from "./config_codec";
import type { UiRuntimeState } from "./state";
import type { CoreFeature } from "./core";
import type { ApplicationLayoutState } from "./application_context";
import { appendLanguageOption, languageOptionsWithFallback } from "./language_state";
import { hasCustomNtpServers, resetNtpServersToDefaults, syncNtpServerUi } from "./ntp_state";
import { syncIdleUi } from "./idle_state";
import { getActiveScreensaverMode } from "./screensaver_state";
import type { EnvironmentStateFeature } from "./environment_state";
import type { ScreenScheduleStateFeature } from "./screen_schedule_state";
import type { ScreensaverTimeoutFeature } from "./screensaver_timeout";
import type { ScreenRotationFeature } from "./screen_rotation_state";
import type { AppearanceFeature } from "./appearance_state";
import type { ClockBarFeature } from "./clock_bar_state";
import type { EntityStateFeature } from "./entity_state";
import type { ControlsShellFeature } from "./controls_shell";
import type { ApplicationApiFeature } from "./api";
import type { AppStatusPreviewFeature } from "./app_status_preview";
import type { ArtworkPostApiFeature } from "./artwork_post_api";
import type { ScreenSchedulePostApiFeature } from "./screen_schedule_post_api";
import type { ClockBarPostApiFeature } from "./clock_bar_post_api";
import type { ControlsFieldsFeature } from "./controls_fields";
import type { SettingsPageHelpersFeature } from "./settings_page_helpers";
import type { SettingsScheduleSectionFeature } from "./settings_schedule_section";
import type { SettingsCoverArtSectionFeature } from "./settings_cover_art_section";
import type { SettingsSystemSectionFeature } from "./settings_system_section";
import type { PreviewRenderFeature } from "./preview_render";

export interface SettingsPageFeature {
    buildSettingsPage(...args: any[]): any;
}

export function createSettingsPageFeature(codec: Pick<ConfigCodecFeature, "bindTextPost">, runtime: UiRuntimeState, core: Pick<CoreFeature, "syncPreviewOrientation">, layout: ApplicationLayoutState, environment: EnvironmentStateFeature, schedule: ScreenScheduleStateFeature, screensaverTimeout: ScreensaverTimeoutFeature, screenRotation: ScreenRotationFeature, appearance: AppearanceFeature, clockBar: ClockBarFeature, entityState: Pick<EntityStateFeature, "entityName" | "entityInput">, shell: Pick<ControlsShellFeature, "createActionButton" | "buildApplyBar">, requestApi: Pick<ApplicationApiFeature, "postText" | "postSelect" | "postNumber" | "postScreensaverMode" | "postScreensaverTimeout" | "postHomeScreenTimeout">, statusPreview: Pick<AppStatusPreviewFeature, "appendTimezoneOption" | "syncInput" | "updateClock" | "updateSunInfo" | "updateTempPreview">, artworkPostApi: Pick<ArtworkPostApiFeature, "postPresenceSensorEntity" | "postClockOverlay" | "postMetadataOverlay">, schedulePostApi: Pick<ScreenSchedulePostApiFeature, "postBrightnessMode" | "postDisplayBacklightBrightness" | "postBrightnessDawnTime" | "postBrightnessDuskTime">, clockBarPostApi: Pick<ClockBarPostApiFeature, "postClockBar" | "postClockBarNightMode" | "postSubpageChevron" | "postBatteryStatus">, fields: Pick<ControlsFieldsFeature, "condField" | "createRangeSlider" | "fieldLabel" | "makeCollapsibleCard" | "segmentControl" | "selectField" | "textInput" | "toggleRow">, helpers: Pick<SettingsPageHelpersFeature, "infoPanel" | "appendSettingsSection" | "createScreensaverThenControls" | "createTimeInput" | "statusBadge" | "syncClockScreensaverControls" | "syncCoverArtScreensaverUi" | "syncMediaPlayerSleepPreventionUi">, scheduleSection: SettingsScheduleSectionFeature, coverArtSection: SettingsCoverArtSectionFeature, systemSection: SettingsSystemSectionFeature, preview: Pick<PreviewRenderFeature, "render">): SettingsPageFeature {
    const { render: renderPreview } = preview;
    const { appendSettingsSection, createScreensaverThenControls, createTimeInput, statusBadge, syncClockScreensaverControls, syncCoverArtScreensaverUi, syncMediaPlayerSleepPreventionUi } = helpers;
    const { buildScreenScheduleSettingsCard } = scheduleSection;
    const { buildCoverArtSettingsCard } = coverArtSection;
    const { buildSystemSettingsCards } = systemSection;
    const { condField, createRangeSlider, fieldLabel, makeCollapsibleCard, segmentControl, selectField, textInput, toggleRow } = fields;
    const { createActionButton, buildApplyBar } = shell;
    const { entityName, entityInput } = entityState;
    const { postText, postSelect, postNumber, postScreensaverMode, postScreensaverTimeout, postHomeScreenTimeout } = requestApi;
    const { bindTextPost } = codec;
    const { appendTimezoneOption, syncInput, updateClock, updateSunInfo, updateTempPreview } = statusPreview;
    const { syncPreviewOrientation } = core;
    const { postPresenceSensorEntity, postClockOverlay } = artworkPostApi;
    const { postBrightnessMode, postDisplayBacklightBrightness, postBrightnessDawnTime, postBrightnessDuskTime } = schedulePostApi;
    const { postClockBar, postClockBarNightMode, postSubpageChevron, postBatteryStatus } = clockBarPostApi;
    const els = runtime.els;
    const { timezoneOptionsWithFallback } = environment;
    const { syncUi: syncScreenScheduleUi } = schedule;
    const { syncUi: syncScreensaverTimeoutUi } = screensaverTimeout;
    const { normalize: normalizeScreenRotation, activeOptions: activeScreenRotationOptions, appendOption: appendScreenRotationOption } = screenRotation;
    const { resetColors: resetAppearanceColors } = appearance;
    const {
        controllerState: clockBarControllerState,
        applyControllerState: applyClockBarControllerState,
        setEnabled: setClockBarEnabled,
        setNightModeEnabled,
        syncUi: syncClockBarUi,
        syncTemperatureUi,
    } = clockBar;
    // ── Settings Page ──────────────────────────────────────────────────────
    function buildSettingsPage(this: any, parent?: any) {
        var page: any = document.createElement("div");
        page.id = "sp-settings";
        page.className = "sp-page";
        var config: any = document.createElement("div");
        config.className = "sp-config fade-in";
        var devicePage: any = document.createElement("div");
        devicePage.id = "sp-device";
        devicePage.className = "sp-page";
        var deviceConfig: any = document.createElement("div");
        deviceConfig.className = "sp-config fade-in";
        var activeColourBody: any = document.createElement("div");
        var cardStyleBody: any = document.createElement("div");
        var themeBody: any = document.createElement("div");
        const subpagesBody = document.createElement("div");
        var onColor = createColorSwatches(state.onColor || WEB_UI_COLORS.primary, function (hex) {
            state.onColor = hex;
            renderPreview();
            postText(entityName("button_on_color"), hex);
        }, "Active colour presets");
        onColor.id = "sp-set-on-color";
        activeColourBody.appendChild(onColor);
        els.setOnColor = onColor;
        const cardCurve = segmentControl(["Small", "Medium", "Large"], normalizeCardCurve(state.cardCurve), (value: string) => {
            state.cardCurve = normalizeCardCurve(value);
            syncCardCurveUi(state, runtime);
            syncPreviewOrientation(true);
            renderPreview();
            postSelect(entityName("screen_card_curve"), state.cardCurve);
        });
        cardCurve.segment.id = "sp-set-card-curve";
        cardCurve.segment.setAttribute("role", "group");
        cardCurve.segment.setAttribute("aria-label", "Card curve");
        cardStyleBody.appendChild(fieldLabel("Card curve"));
        cardStyleBody.appendChild(cardCurve.segment);
        els.setCardCurveButtons = cardCurve.buttons;
        syncCardCurveUi(state, runtime);
        const subpageChevron = toggleRow("Show Subpage Chevron on Panel", "sp-set-subpage-chevron", state.subpageChevronsOn);
        subpagesBody.appendChild(subpageChevron.row);
        els.setSubpageChevronToggle = subpageChevron.input;
        subpageChevron.input.addEventListener("change", () => {
            state.subpageChevronsOn = subpageChevron.input.checked;
            postSubpageChevron(state.subpageChevronsOn);
        });
        var themeModes: any = segmentControl([
            ["Dark", "Dark"], ["Light", "Light"], ["Auto", "Automatic"],
        ], normalizeThemeMode(state.themeMode), function (this: any, mode?: any) {
            state.themeMode = normalizeThemeMode(mode);
            postSelect(entityName("screen_theme_mode"), state.themeMode);
            syncThemeSettingsUi(state, runtime);
            renderPreview();
        }, "sp-segment sp-segment-scroll sp-theme-mode-segment");
        themeModes.segment.id = "sp-set-theme-mode";
        themeBody.appendChild(fieldLabel("Mode"));
        themeBody.appendChild(themeModes.segment);
        els.setThemeModeButtons = themeModes.buttons;
        var themeAutoFields: any = condField();
        var themeAutoMethods: any = segmentControl([
            ["Sunrise / Sunset", "Sunrise & Sunset"], ["Time", "Manual"],
        ], normalizeThemeAutoMethod(state.themeAutoMethod), function (this: any, method?: any) {
            state.themeAutoMethod = normalizeThemeAutoMethod(method);
            postSelect(entityName("screen_theme_auto_method"), state.themeAutoMethod);
            syncThemeSettingsUi(state, runtime);
        });
        themeAutoMethods.segment.id = "sp-set-theme-auto-method";
        themeAutoFields.appendChild(fieldLabel("Automatic theme"));
        themeAutoFields.appendChild(themeAutoMethods.segment);
        els.setThemeAutoMethodButtons = themeAutoMethods.buttons;
        var themeSunInfo: any = document.createElement("div");
        themeSunInfo.className = "sp-sun-info";
        themeSunInfo.id = "sp-theme-sun-info";
        themeAutoFields.appendChild(themeSunInfo);
        els.setThemeSunInfo = themeSunInfo;
        var themeScheduleFields: any = condField();
        var themeLightStart: any = createTimeInput("Light from", "sp-set-theme-light-start", state.themeLightStart, "07:00", function (this: any, value?: any) {
            state.themeLightStart = normalizeTimeOfDay(value, "07:00");
            postText(entityName("screen_theme_light_start"), state.themeLightStart);
        });
        themeScheduleFields.appendChild(themeLightStart.wrap);
        els.setThemeLightStart = themeLightStart.input;
        var themeDarkStart: any = createTimeInput("Dark from", "sp-set-theme-dark-start", state.themeDarkStart, "20:00", function (this: any, value?: any) {
            state.themeDarkStart = normalizeTimeOfDay(value, "20:00");
            postText(entityName("screen_theme_dark_start"), state.themeDarkStart);
        });
        themeScheduleFields.appendChild(themeDarkStart.wrap);
        els.setThemeDarkStart = themeDarkStart.input;
        themeAutoFields.appendChild(themeScheduleFields);
        els.setThemeScheduleFields = themeScheduleFields;
        themeBody.appendChild(themeAutoFields);
        els.setThemeAutoFields = themeAutoFields;
        syncThemeSettingsUi(state, runtime);
        var appearanceResetButton: any = createActionButton("sp-icon-button sp-card-header-action", "", "restore", "Reset colours to defaults");
        appearanceResetButton.title = "Reset colours";
        appearanceResetButton.addEventListener("click", function (this: any, event?: any) {
            event.stopPropagation();
            resetAppearanceColors(true);
        });
        var activeColourCard: any = makeCollapsibleCard("Active Colour", activeColourBody, true, null, appearanceResetButton);
        var cardStyleCard: any = makeCollapsibleCard("Card Style", cardStyleBody, true);
        var themeCard: any = makeCollapsibleCard("Theme", themeBody, true);
        const subpagesCard = makeCollapsibleCard("Subpages", subpagesBody, true);
        var languageBody: any = document.createElement("div");
        var languageField: any = document.createElement("div");
        languageField.className = "sp-field";
        languageField.appendChild(fieldLabel("Language", "sp-set-language"));
        var languageSelect: any = document.createElement("select");
        languageSelect.className = "sp-select";
        languageSelect.id = "sp-set-language";
        state.languageOptions = languageOptionsWithFallback(state.languageOptions, state.language);
        state.languageOptions.forEach(function (this: any, opt?: any) {
            appendLanguageOption(languageSelect, opt);
        });
        languageSelect.value = normalizeLanguage(state.language);
        languageSelect.addEventListener("change", function (this: any) {
            state.language = normalizeLanguage(this.value);
            postSelect(entityName("screen_language"), state.language);
            renderPreview();
        });
        languageField.appendChild(languageSelect);
        languageBody.appendChild(languageField);
        var languageCard: any = makeCollapsibleCard("Language", languageBody, true);
        els.setLanguage = languageSelect;
        var blBody: any = document.createElement("div");
        var brightnessModeSegment: any = segmentControl([
            ["manual", "Manual"],
            ["sunrise_sunset", "Automatic"],
            ["fixed_times", "Timed"],
        ], normalizeBrightnessMode(state.brightnessMode), function (this: any, mode?: any) {
            state.brightnessMode = normalizeBrightnessMode(mode);
            postBrightnessMode(state.brightnessMode);
            syncScreenScheduleUi();
        }, "sp-segment sp-segment-scroll sp-brightness-mode-segment");
        blBody.appendChild(brightnessModeSegment.segment);
        els.setBrightnessModeButtons = brightnessModeSegment.buttons;
        var brightnessManualField: any = condField();
        var manualSlider: any = createRangeSlider("Brightness", state.manualBrightnessVal, function (this: any, value?: any) {
            state.manualBrightnessVal = parseFloat(value) || 100;
            postDisplayBacklightBrightness(state.manualBrightnessVal);
        }, "sp-set-manual-brightness");
        brightnessManualField.appendChild(manualSlider.wrap);
        blBody.appendChild(brightnessManualField);
        els.setManualBrightnessField = brightnessManualField;
        els.setManualBrightness = manualSlider.setValue;
        var brightnessAutomaticFields: any = condField();
        var daySlider: any = createRangeSlider("Daytime Brightness", state.brightnessDayVal, entityName("screen_daytime_brightness"), "sp-set-day-brightness");
        brightnessAutomaticFields.appendChild(daySlider.wrap);
        els.setDayBrightness = daySlider.setValue;
        var nightSlider: any = createRangeSlider("Nighttime Brightness", state.brightnessNightVal, entityName("screen_nighttime_brightness"), "sp-set-night-brightness");
        brightnessAutomaticFields.appendChild(nightSlider.wrap);
        els.setNightBrightness = nightSlider.setValue;
        var brightnessManualTimes: any = condField();
        var dawnTime: any = createTimeInput("Dawn", "sp-set-brightness-dawn-time", state.brightnessDawnTime, "06:00", function (this: any, value?: any) {
            state.brightnessDawnTime = normalizeTimeOfDay(value, "06:00");
            postBrightnessDawnTime(state.brightnessDawnTime);
            syncScreenScheduleUi();
        });
        brightnessManualTimes.appendChild(dawnTime.wrap);
        els.setBrightnessDawnTime = dawnTime.input;
        var duskTime: any = createTimeInput("Dusk", "sp-set-brightness-dusk-time", state.brightnessDuskTime, "18:00", function (this: any, value?: any) {
            state.brightnessDuskTime = normalizeTimeOfDay(value, "18:00");
            postBrightnessDuskTime(state.brightnessDuskTime);
            syncScreenScheduleUi();
        });
        brightnessManualTimes.appendChild(duskTime.wrap);
        els.setBrightnessDuskTime = duskTime.input;
        brightnessAutomaticFields.appendChild(brightnessManualTimes);
        els.setBrightnessManualTimes = brightnessManualTimes;
        var sunInfo: any = document.createElement("div");
        sunInfo.className = "sp-sun-info";
        sunInfo.id = "sp-sun-info";
        brightnessAutomaticFields.appendChild(sunInfo);
        els.sunInfo = sunInfo;
        blBody.appendChild(brightnessAutomaticFields);
        els.setBrightnessAutomaticFields = brightnessAutomaticFields;
        updateSunInfo();
        var backlightCard: any = makeCollapsibleCard("Backlight", blBody, true);
        var scheduleCard: any = buildScreenScheduleSettingsCard();
        var clockBody: any = document.createElement("div");
        var tzField: any = document.createElement("div");
        tzField.className = "sp-field";
        tzField.appendChild(fieldLabel("Timezone", "sp-set-timezone"));
        var tzSelect: any = document.createElement("select");
        tzSelect.className = "sp-select";
        tzSelect.id = "sp-set-timezone";
        state.timezoneOptions = timezoneOptionsWithFallback(state.timezoneOptions, state.timezone);
        tzSelect.addEventListener("change", function (this: any) {
            state.timezone = this.value;
            postSelect(entityName("screen_timezone"), this.value);
            if (normalizeTemperatureUnit(state.temperatureUnit) === "Auto") {
                updateTempPreview();
                renderPreview();
            }
            updateClock();
        });
        tzField.appendChild(tzSelect);
        clockBody.appendChild(tzField);
        els.setTimezone = tzSelect;
        var cfField: any = document.createElement("div");
        cfField.className = "sp-field";
        cfField.appendChild(fieldLabel("Clock Format", "sp-set-clock-format"));
        var cfSelect: any = document.createElement("select");
        cfSelect.className = "sp-select";
        cfSelect.id = "sp-set-clock-format";
        state.clockFormatOptions.forEach(function (this: any, opt?: any) {
            var o: any = document.createElement("option");
            o.value = opt;
            o.textContent = opt === "12h" ? "12-hour" : "24-hour";
            cfSelect.appendChild(o);
        });
        cfSelect.value = state.clockFormat;
        cfSelect.addEventListener("change", function (this: any) {
            postSelect(entityName("screen_clock_format"), this.value);
        });
        cfField.appendChild(cfSelect);
        clockBody.appendChild(cfField);
        els.setClockFormat = cfSelect;
        var ntpField: any = document.createElement("div");
        ntpField.className = "sp-field";
        state.customNtpServers = state.customNtpServers || hasCustomNtpServers();
        var customNtpServers: any = toggleRow("Custom NTP Servers", "sp-set-custom-ntp-servers", state.customNtpServers);
        ntpField.appendChild(customNtpServers.row);
        els.setCustomNtpServersToggle = customNtpServers.input;
        customNtpServers.input.addEventListener("change", function (this: any) {
            state.customNtpServers = this.checked;
            if (!state.customNtpServers) {
                resetNtpServersToDefaults();
                postText(entityName("screen_ntp_server_1"), state.ntpServer1);
                postText(entityName("screen_ntp_server_2"), state.ntpServer2);
                postText(entityName("screen_ntp_server_3"), state.ntpServer3);
            }
            syncNtpServerUi(runtime, syncInput);
        });
        var ntpList: any = document.createElement("div");
        ntpList.className = "sp-field-stack";
        els.setNtpServerFields = ntpList;
        function addNtpServerInput(this: any, id: any, stateKey: "ntpServer1" | "ntpServer2" | "ntpServer3", postName: any, placeholder: any, ariaLabel: any) {
            var input: any = textInput(id, state[stateKey], placeholder);
            input.setAttribute("aria-label", ariaLabel);
            input.addEventListener("blur", function (this: any) {
                var value: any = this.value.trim();
                this.value = value;
                state[stateKey] = value;
                state.customNtpServers = true;
                syncNtpServerUi(runtime, syncInput);
                postText(postName, value);
            });
            input.addEventListener("keydown", function (this: any, e?: any) {
                if (e.key === "Enter")
                    this.blur();
            });
            ntpList.appendChild(input);
            return input;
        }
        els.setNtpServer1 = addNtpServerInput("sp-set-ntp-server-1", "ntpServer1", entityName("screen_ntp_server_1"), NTP_SERVER_DEFAULTS[0], "NTP Server 1");
        els.setNtpServer2 = addNtpServerInput("sp-set-ntp-server-2", "ntpServer2", entityName("screen_ntp_server_2"), NTP_SERVER_DEFAULTS[1], "NTP Server 2");
        els.setNtpServer3 = addNtpServerInput("sp-set-ntp-server-3", "ntpServer3", entityName("screen_ntp_server_3"), NTP_SERVER_DEFAULTS[2], "NTP Server 3");
        ntpField.appendChild(ntpList);
        syncNtpServerUi(runtime, syncInput);
        clockBody.appendChild(ntpField);
        var timeSettingsCard: any = makeCollapsibleCard("Time", clockBody, true);
        // Formatting all GMT offsets is expensive and the panel can replace the
        // fallback list during startup. Only build the choices when Time is open.
        let displayedZones: string[] | undefined;
        function syncTimezoneOptions() {
            if (timeSettingsCard.classList.contains("collapsed")) return;
            if (displayedZones !== state.timezoneOptions) {
                tzSelect.replaceChildren();
                state.timezoneOptions.forEach(opt => appendTimezoneOption(tzSelect, opt));
                displayedZones = state.timezoneOptions;
            }
            tzSelect.value = state.timezone;
        }
        els.syncTimezoneOptions = syncTimezoneOptions;
        timeSettingsCard.querySelector(".card-header").addEventListener("click", syncTimezoneOptions);
        var clockBarBody: any = document.createElement("div");
        var clockBar: any = toggleRow("Show Clock Bar", "sp-set-clock-bar", state.clockBarOn);
        clockBarBody.appendChild(clockBar.row);
        els.setClockBarToggle = clockBar.input;
        clockBar.input.addEventListener("change", function (this: any) {
            setClockBarEnabled(this.checked);
            state._clockBarStateValues = { local: state.clockBarOn };
            syncClockBarUi();
            postClockBar(state.clockBarOn);
        });
        var clockBarNightMode: any = toggleRow("Show Night Mode Icon", "sp-set-clock-bar-night-mode", state.clockBarNightModeOn);
        clockBarBody.appendChild(clockBarNightMode.row);
        els.setClockBarNightModeToggle = clockBarNightMode.input;
        clockBarNightMode.input.addEventListener("change", function (this: any) {
            setNightModeEnabled(this.checked);
            syncClockBarUi();
            postClockBarNightMode(state.clockBarNightModeOn);
        });
        var clockBarBadge: any = statusBadge("Clock bar on");
        els.setClockBarBadge = clockBarBadge;
        syncClockBarUi();
        syncTemperatureUi();
        var clockBarCard: any = makeCollapsibleCard("Clock Bar", clockBarBody, true, clockBarBadge);
        var batteryStatusCard: any = null;
        if (layout.config.features && layout.config.features.battery) {
            var batteryStatusBody: any = document.createElement("div");
            var batteryStatus: any = toggleRow("Enable battery support", "sp-set-battery-status", state.batteryStatusOn);
            batteryStatusBody.appendChild(batteryStatus.row);
            els.setBatteryStatusToggle = batteryStatus.input;
            batteryStatus.input.addEventListener("change", function (this: any) {
                state.batteryStatusOn = this.checked;
                syncClockBarUi();
                postBatteryStatus(state.batteryStatusOn);
            });
            var batteryStatusBadge: any = statusBadge("Battery icon on");
            els.setBatteryStatusBadge = batteryStatusBadge;
            syncClockBarUi();
            batteryStatusCard = makeCollapsibleCard("Battery", batteryStatusBody, true, batteryStatusBadge);
            els.batteryStatusCard = batteryStatusCard;
        }
        var rotationCard: any = null;
        if (layout.config.features && layout.config.features.screenRotation) {
            var rotationBody: any = document.createElement("div");
            var rotField: any = document.createElement("div");
            rotField.className = "sp-field";
            rotField.appendChild(fieldLabel("Rotation", "sp-set-screen-rotation"));
            var rotSelect: any = document.createElement("select");
            rotSelect.className = "sp-select";
            rotSelect.id = "sp-set-screen-rotation";
            activeScreenRotationOptions().forEach(function (this: any, opt?: any) {
                appendScreenRotationOption(rotSelect, opt);
            });
            rotSelect.value = state.screenRotation;
            rotSelect.addEventListener("change", function (this: any) {
                state.screenRotation = normalizeScreenRotation(this.value);
                syncPreviewOrientation();
                renderPreview();
                postSelect(entityName("screen_rotation"), this.value);
            });
            rotField.appendChild(rotSelect);
            rotationBody.appendChild(rotField);
            rotationCard = makeCollapsibleCard("Rotation", rotationBody, true);
            els.setScreenRotation = rotSelect;
        }
        var tempBody: any = document.createElement("div");
        var unitField: any = document.createElement("div");
        unitField.className = "sp-field";
        unitField.appendChild(fieldLabel("Temperature Unit", "sp-set-temperature-unit"));
        var unitSelect: any = document.createElement("select");
        unitSelect.className = "sp-select";
        unitSelect.id = "sp-set-temperature-unit";
        [
            ["Auto", "Auto (from timezone)"],
            ["\u00B0C", "Centigrade (\u00B0C)"],
            ["\u00B0F", "Fahrenheit (\u00B0F)"],
        ].forEach(function (this: any, opt?: any) {
            var o: any = document.createElement("option");
            o.value = opt[0];
            o.textContent = opt[1];
            unitSelect.appendChild(o);
        });
        unitSelect.value = normalizeTemperatureUnit(state.temperatureUnit);
        unitSelect.addEventListener("change", function (this: any) {
            state.temperatureUnit = normalizeTemperatureUnit(this.value);
            postSelect(entityName("screen_temperature_unit"), state.temperatureUnit);
            updateTempPreview();
            renderPreview();
        });
        unitField.appendChild(unitSelect);
        tempBody.appendChild(unitField);
        els.setTemperatureUnit = unitSelect;
        var orderField: any = document.createElement("div");
        orderField.className = "sp-field";
        orderField.appendChild(fieldLabel("Forecast Order", "sp-set-forecast-order"));
        var orderSelect: any = document.createElement("select");
        orderSelect.className = "sp-select";
        orderSelect.id = "sp-set-forecast-order";
        [
            ["High/Low", "High/Low"],
            ["Low/High", "Low/High"],
        ].forEach(function (this: any, opt?: any) {
            var o: any = document.createElement("option");
            o.value = opt[0];
            o.textContent = opt[1];
            orderSelect.appendChild(o);
        });
        orderSelect.value = normalizeForecastOrder(state.forecastOrder);
        orderSelect.addEventListener("change", function (this: any) {
            state.forecastOrder = normalizeForecastOrder(this.value);
            postSelect(entityName("screen_forecast_order"), state.forecastOrder);
            renderPreview();
        });
        orderField.appendChild(orderSelect);
        tempBody.appendChild(orderField);
        els.setForecastOrder = orderSelect;
        const layoutField = document.createElement("div");
        layoutField.className = "sp-field";
        layoutField.appendChild(fieldLabel("Forecast Layout", "sp-set-forecast-layout"));
        const layoutSelect = document.createElement("select");
        layoutSelect.className = "sp-select";
        layoutSelect.id = "sp-set-forecast-layout";
        for (const layout of ["Sliding", "Grid"]) {
            const option = document.createElement("option");
            option.value = layout;
            option.textContent = layout;
            layoutSelect.appendChild(option);
        }
        layoutSelect.value = state.forecastLayout;
        layoutSelect.addEventListener("change", () => {
            state.forecastLayout = normalizeForecastLayout(layoutSelect.value);
            postSelect(entityName("screen_forecast_layout"), state.forecastLayout);
        });
        layoutField.appendChild(layoutSelect);
        tempBody.appendChild(layoutField);
        els.setForecastLayout = layoutSelect;
        syncTemperatureUi();
        var temperatureCard: any = makeCollapsibleCard("Temperature", tempBody, true);
        var ssBody: any = document.createElement("div");
        var ssMode: any = getActiveScreensaverMode();
        ssBody.appendChild(fieldLabel("Mode"));
        var ssModeSegment: any = segmentControl([
            ["disabled", "Disabled"],
            ["timer", "Timer"],
            ["sensor", "Sensor"],
        ], ssMode, function (this: any, mode?: any) {
            setSsMode(mode);
            state.screensaverMode = mode;
            postScreensaverMode(mode);
        }, "sp-segment sp-screensaver-mode");
        var disabledBtn: any = ssModeSegment.buttons.disabled;
        var timerBtn: any = ssModeSegment.buttons.timer;
        var sensorBtn: any = ssModeSegment.buttons.sensor;
        ssBody.appendChild(ssModeSegment.segment);
        var timerPanel: any = document.createElement("div");
        var timeoutControl: any = selectField("Timeout", "sp-set-ss-timeout", [], state.screensaverTimeout, function (this: any) {
            var n: any = parseFloat(this.value);
            if (isFinite(n))
                state.screensaverTimeout = n;
            postScreensaverTimeout(this.value);
        });
        var timeoutSelect: any = timeoutControl.select;
        timerPanel.appendChild(timeoutControl.field);
        var timerClockControls: any = createScreensaverThenControls("sp-set-clock-mode");
        timerPanel.appendChild(timerClockControls.clockField);
        timerPanel.appendChild(timerClockControls.sensorFields);
        els.setScreensaverSensorFields = timerClockControls.sensorFields;
        timerPanel.appendChild(timerClockControls.dimBrightnessField);
        timerPanel.appendChild(timerClockControls.brightnessField);
        els.setClockSelect = timerClockControls.clockSelect;
        els.setClockField = timerClockControls.clockField;
        els.setScreensaverCameraField = timerClockControls.cameraField;
        els.setScreensaverCamera = timerClockControls.cameraInput;
        els.setScreensaverCameraImageModeField = timerClockControls.cameraImageModeField;
        els.setScreensaverCameraImageMode = timerClockControls.cameraImageModeSelect;
        els.setScreensaverCameraDimming = timerClockControls.cameraDimming;
        els.setDimBrightnessField = timerClockControls.dimBrightnessField;
        els.setManualDimBrightnessField = timerClockControls.manualDimBrightnessField;
        els.setAutomaticDimBrightnessField = timerClockControls.automaticDimBrightnessField;
        els.setDimBrightness = timerClockControls.dimBrightness;
        els.setDimBrightnessVal = timerClockControls.dimBrightnessVal;
        els.setDimBrightnessDay = timerClockControls.dimBrightnessDay;
        els.setDimBrightnessDayVal = timerClockControls.dimBrightnessDayVal;
        els.setDimBrightnessNight = timerClockControls.dimBrightnessNight;
        els.setDimBrightnessNightVal = timerClockControls.dimBrightnessNightVal;
        els.setClockBrightnessDay = timerClockControls.clockBrightnessDay;
        els.setClockBrightnessDayVal = timerClockControls.clockBrightnessDayVal;
        els.setClockBrightnessNight = timerClockControls.clockBrightnessNight;
        els.setClockBrightnessNightVal = timerClockControls.clockBrightnessNightVal;
        els.setClockBrightnessField = timerClockControls.brightnessField;
        els.setClockDateToggle = timerClockControls.dateToggle;
        var coverArtCard: any = buildCoverArtSettingsCard();
        ssBody.appendChild(timerPanel);
        els.setSSTimeout = timeoutSelect;
        syncScreensaverTimeoutUi();
        var sensorPanel: any = document.createElement("div");
        var presenceField: any = document.createElement("div");
        presenceField.className = "sp-field";
        presenceField.appendChild(fieldLabel("Presence Entity", "sp-set-presence"));
        var presInp: any = entityInput("sp-set-presence", state.presenceEntity, "Presence sensor entity", ["binary_sensor", "sensor"]);
        presenceField.appendChild(presInp);
        sensorPanel.appendChild(presenceField);
        bindTextPost(presInp, entityName("presence_sensor_entity"), {
            post: postPresenceSensorEntity,
        });
        var sensorClockControls: any = createScreensaverThenControls("sp-set-sensor-clock-mode");
        sensorPanel.appendChild(sensorClockControls.clockField);
        sensorPanel.appendChild(sensorClockControls.sensorFields);
        els.setPresenceScreensaverSensorFields = sensorClockControls.sensorFields;
        sensorPanel.appendChild(sensorClockControls.dimBrightnessField);
        sensorPanel.appendChild(sensorClockControls.brightnessField);
        ssBody.appendChild(sensorPanel);
        var cameraPanel: any = document.createElement("section");
        cameraPanel.id = "sp-set-screensaver-camera-panel";
        cameraPanel.className = "sp-panel sp-camera-settings";
        cameraPanel.setAttribute("aria-label", "Camera screensaver settings");
        var timerCameraFields: any = document.createElement("div");
        timerCameraFields.append(timerClockControls.cameraField, timerClockControls.cameraImageModeField, timerClockControls.cameraDimmingField);
        var sensorCameraFields: any = document.createElement("div");
        sensorCameraFields.append(sensorClockControls.cameraField, sensorClockControls.cameraImageModeField, sensorClockControls.cameraDimmingField);
        cameraPanel.append(timerCameraFields, sensorCameraFields);
        els.setScreensaverCameraPanel = cameraPanel;
        var metadataField: any = document.createElement("div");
        metadataField.className = "sp-field";
        metadataField.appendChild(fieldLabel("Photo Metadata Entity", "sp-set-screensaver-metadata"));
        var metadataInput: any = entityInput("sp-set-screensaver-metadata", state.screensaverMetadataEntity,
            "Optional sensor entity (leave empty to hide)", ["sensor"]);
        metadataField.appendChild(metadataInput);
        bindTextPost(metadataInput, entityName("screen_saver_metadata_entity"), {
            onBlur: function (value: any) { state.screensaverMetadataEntity = value; },
        });
        els.setScreensaverMetadataField = metadataField;
        els.setScreensaverMetadata = metadataInput;
        var clockOverlayToggle: any = toggleRow("Display Clock", "sp-set-ss-clock-overlay", state.clockOverlayOn);
        cameraPanel.appendChild(clockOverlayToggle.row);
        clockOverlayToggle.input.addEventListener("change", function (this: any) {
            state.clockOverlayOn = this.checked;
            syncCoverArtScreensaverUi();
            postClockOverlay(state.clockOverlayOn);
        });
        els.setClockOverlayToggle = clockOverlayToggle.input;
        els.setClockOverlayRow = clockOverlayToggle.row;
        var metadataToggle: any = toggleRow("Display Metadata", "sp-set-ss-metadata-overlay", state.metadataOverlayOn);
        if (layout.config.features?.cameraScreensaver) {
            cameraPanel.appendChild(metadataToggle.row);
            cameraPanel.appendChild(metadataField);
        }
        metadataToggle.input.addEventListener("change", function (this: any) {
            state.metadataOverlayOn = this.checked;
            syncClockScreensaverControls();
            artworkPostApi.postMetadataOverlay(state.metadataOverlayOn);
        });
        els.setMetadataOverlayToggle = metadataToggle.input;
        els.setMetadataOverlayRow = metadataToggle.row;
        els.setPresence = presInp;
        els.setSensorClockSelect = sensorClockControls.clockSelect;
        els.setSensorClockField = sensorClockControls.clockField;
        els.setSensorScreensaverCameraField = sensorClockControls.cameraField;
        els.setSensorScreensaverCamera = sensorClockControls.cameraInput;
        els.setSensorScreensaverCameraImageModeField = sensorClockControls.cameraImageModeField;
        els.setSensorScreensaverCameraImageMode = sensorClockControls.cameraImageModeSelect;
        els.setSensorScreensaverCameraDimming = sensorClockControls.cameraDimming;
        els.setSensorDimBrightnessField = sensorClockControls.dimBrightnessField;
        els.setSensorManualDimBrightnessField = sensorClockControls.manualDimBrightnessField;
        els.setSensorAutomaticDimBrightnessField = sensorClockControls.automaticDimBrightnessField;
        els.setSensorDimBrightness = sensorClockControls.dimBrightness;
        els.setSensorDimBrightnessVal = sensorClockControls.dimBrightnessVal;
        els.setSensorDimBrightnessDay = sensorClockControls.dimBrightnessDay;
        els.setSensorDimBrightnessDayVal = sensorClockControls.dimBrightnessDayVal;
        els.setSensorDimBrightnessNight = sensorClockControls.dimBrightnessNight;
        els.setSensorDimBrightnessNightVal = sensorClockControls.dimBrightnessNightVal;
        els.setSensorClockBrightnessDay = sensorClockControls.clockBrightnessDay;
        els.setSensorClockBrightnessDayVal = sensorClockControls.clockBrightnessDayVal;
        els.setSensorClockBrightnessNight = sensorClockControls.clockBrightnessNight;
        els.setSensorClockBrightnessNightVal = sensorClockControls.clockBrightnessNightVal;
        els.setSensorClockBrightnessField = sensorClockControls.brightnessField;
        els.setSensorClockDateToggle = sensorClockControls.dateToggle;
        syncClockScreensaverControls();
        syncMediaPlayerSleepPreventionUi();
        syncCoverArtScreensaverUi();
        var ssBadge: any = statusBadge("Screensaver on");
        els.setScreensaverBadge = ssBadge;
        function setSsMode(this: any, mode?: any) {
            ssMode = mode;
            disabledBtn.className = mode === "disabled" ? "active" : "";
            timerBtn.className = mode === "timer" ? "active" : "";
            sensorBtn.className = mode === "sensor" ? "active" : "";
            timerPanel.style.display = mode === "timer" ? "" : "none";
            sensorPanel.style.display = mode === "sensor" ? "" : "none";
            timerCameraFields.style.display = mode === "timer" ? "" : "none";
            sensorCameraFields.style.display = mode === "sensor" ? "" : "none";
            if (layout.config.features?.cameraScreensaver)
                (mode === "sensor" ? sensorPanel : timerPanel).appendChild(cameraPanel);
            if (els.setScreensaverBadge) {
                els.setScreensaverBadge.className = "sp-card-badge" + (mode === "disabled" ? " sp-hidden" : "");
            }
        }
        els.setSsMode = setSsMode;
        setSsMode(ssMode);
        const pinBadge = statusBadge("PIN protection on");
        pinBadge.className = "sp-card-badge sp-hidden";
        var screensaverPinCard: any = null;
        const pinSettings = buildScreensaverPinSettings(document, resetAwareFetch, fields, pinBadge, {
            onVisibilityChange: visible => { if (screensaverPinCard) screensaverPinCard.hidden = !visible; },
        });
        els.syncScreensaverPinUi = pinSettings.refresh;
        var screensaverCard: any = makeCollapsibleCard("Screensaver", ssBody, true, ssBadge);
        screensaverPinCard = makeCollapsibleCard("Pin Protection", pinSettings.body, true, pinBadge);
        screensaverPinCard.hidden = pinSettings.body.hidden;
        var idleBody: any = document.createElement("div");
        idleBody.appendChild(fieldLabel("Return Home After"));
        var hsSelect: any = document.createElement("select");
        hsSelect.className = "sp-select";
        hsSelect.id = "sp-set-hs-timeout";
        var hsOptions: any = [
            { label: "Disabled", value: 0 },
            { label: "10 seconds", value: 10 },
            { label: "20 seconds", value: 20 },
            { label: "30 seconds", value: 30 },
            { label: "1 minute", value: 60 },
            { label: "2 minutes", value: 120 },
            { label: "5 minutes", value: 300 },
        ];
        hsOptions.forEach(function (this: any, opt?: any) {
            var o: any = document.createElement("option");
            o.value = opt.value;
            o.textContent = opt.label;
            if (opt.value === state.homeScreenTimeout)
                o.selected = true;
            hsSelect.appendChild(o);
        });
        hsSelect.addEventListener("change", function (this: any) {
            state.homeScreenTimeout = parseFloat(this.value) || 0;
            syncIdleUi(runtime);
            postHomeScreenTimeout(this.value);
        });
        idleBody.appendChild(hsSelect);
        els.setHSTimeout = hsSelect;
        var idleBadge: any = statusBadge("Idle on");
        els.setIdleBadge = idleBadge;
        syncIdleUi(runtime);
        var idleCard: any = makeCollapsibleCard("Idle", idleBody, true, idleBadge);
        var systemSettingsCards: any = buildSystemSettingsCards();
        appendSettingsSection(config, "Appearance", [
            activeColourCard,
            cardStyleCard,
            themeCard,
            subpagesCard,
        ]);
        appendSettingsSection(config, "Display", [
            backlightCard,
            rotationCard,
            idleCard,
            clockBarCard,
        ]);
        appendSettingsSection(config, "Sleep & Schedule", [
            coverArtCard,
            screensaverCard,
            scheduleCard,
            screensaverPinCard,
        ]);
        const volumeIncrement = selectField(
            "Volume Increment", "sp-set-volume-increment",
            VOLUME_INCREMENT_OPTIONS.map(value => [value, value + "%"]),
            state.volumeIncrement ?? "1",
            () => postSelect(entityName("screen_volume_increment"), volumeIncrement.select.value),
        );
        volumeIncrement.select.disabled = state.volumeIncrement === undefined;
        els.setVolumeIncrement = volumeIncrement.select;
        const mediaCard = makeCollapsibleCard("Media", volumeIncrement.field, true);

        appendSettingsSection(deviceConfig, "General", [
            systemSettingsCards.identityCard,
            languageCard,
            timeSettingsCard,
            temperatureCard,
            mediaCard,
        ]);
        appendSettingsSection(deviceConfig, "Services", [
            systemSettingsCards.homeAssistantSettingsCard,
            systemSettingsCards.aiLayoutAccessCard,
        ]);
        appendSettingsSection(deviceConfig, "Device", [
            systemSettingsCards.firmwareCard,
            systemSettingsCards.backupCard,
            batteryStatusCard,
            systemSettingsCards.diagnosticsCard,
            systemSettingsCards.wifiCard,
            systemSettingsCards.resetCard,
        ]);
        if (gpioRelayProfileSupported(layout.deviceId)) {
            const gpioBadge = statusBadge("GPIO relay outputs armed", "Armed");
            gpioBadge.className = "sp-card-badge sp-hidden";
            const gpioSettings = buildGpioRelaySettings(document, resetAwareFetch, fields, helpers, gpioBadge, visible => {
                if (!visible) return;
                const gpioCard = makeCollapsibleCard("GPIO Relays", gpioSettings, true, gpioBadge);
                appendSettingsSection(deviceConfig, "Advanced", [gpioCard]);
            });
        }
        page.appendChild(config);
        page.appendChild(buildApplyBar());
        parent.appendChild(page);
        els.settingsPage = page;
        devicePage.appendChild(deviceConfig);
        devicePage.appendChild(buildApplyBar());
        parent.appendChild(devicePage);
        els.devicePage = devicePage;
    }
    return {
        buildSettingsPage,
    };
}
