import { configOptionValue } from "../model/config_primitives";
import { isWeatherRadarCard } from "./config_image_options";
import type { DeviceConfig } from "../state/types";
import {
    cardContractOptionSpec,
} from "./config_option_core";

export function createConfigWeatherOptionsFeature(
    deviceProfile: Pick<DeviceConfig, "disabledCardTypes"> & Partial<Pick<DeviceConfig, "imageSlotCapacity">>,
) {
    function weatherForecastCardsSupported(this: any) {
        const disabled: readonly string[] = deviceProfile.disabledCardTypes || [];
        return disabled.indexOf("weather_forecast") === -1;
    }

    function weatherModeOptions(button?: { type?: string; options?: string }) {
        const radarAvailable = deviceProfile.imageSlotCapacity !== 0 &&
            !deviceProfile.disabledCardTypes?.includes("image");
        const options: [string, string][] = [
            ["pressure", "Air Pressure"],
            ["", "Current Conditions"],
            ["forecast", "Forecast"],
            ["humidity", "Humidity"],
            ["radar", "Radar"],
            ["rainfall", "Rainfall"],
            ["temperature", "Temperature"],
            ["visibility", "Visibility"],
            ["wind", "Wind"],
        ];
        return options.filter(([value]) =>
            (value !== "forecast" || weatherForecastCardsSupported()) &&
            (value !== "radar" || radarAvailable || isWeatherRadarCard(button)));
    }

    function weatherModeOptionValues(this: any) {
        const spec: any = cardContractOptionSpec("weather", "weather_mode");
        const values: any = spec && spec.values ? spec.values.slice() : ["", "today", "tomorrow", "daily", "wind", "rainfall", "pressure", "humidity", "visibility", "temperature"];
        return weatherForecastCardsSupported() ? values : values.filter(function (value: any) {
            return value === "" || value === "wind" || value === "rainfall" || weatherMetricMode(value);
        });
    }

    function normalizeWeatherCardMode(this: any, mode?: any) {
        mode = String(mode || "");
        return weatherModeOptionValues().indexOf(mode) >= 0 ? mode : "";
    }

    function weatherCardIsForecastMode(this: any, button?: any) {
        return weatherForecastCardsSupported() &&
            !!button && ["today", "tomorrow", "daily"].indexOf(button.precision) >= 0;
    }

    function weatherCardDefaultForecastLabel(this: any, button?: any) {
        return button.precision === "today" ? "Today" : "Tomorrow";
    }

    function weatherWindUsesSensors(button?: any): boolean {
        return !!button && button.precision === "wind" && configOptionValue(button.options, "wind_source") === "sensors";
    }
    function weatherWindArrowReversed(button?: any): boolean {
        return button?.precision === "wind" && configOptionValue(button.options, "wind_arrow") === "towards";
    }
    function rainfallUsesForecast(button?: any): boolean {
        return weatherForecastCardsSupported() && !!button && button.precision === "rainfall" && configOptionValue(button.options, "rainfall_source") === "forecast";
    }
    function weatherMetricMode(mode?: string): boolean {
        return ["pressure", "humidity", "visibility", "temperature"].includes(mode || "");
    }
    function weatherMetricUsesForecast(button?: any): boolean {
        return !!button && weatherMetricMode(button.precision) &&
            (button.precision === "visibility" || configOptionValue(button.options, button.precision + "_source") === "forecast");
    }
    function normalizeWeatherOptions(options?: any, button?: any): string {
        if (weatherMetricUsesForecast({ ...button, options }) && button.precision !== "visibility")
            return button.precision + "_source=forecast";
        if (button?.precision === "wind") {
            const config = { ...button, options };
            return [
                weatherWindUsesSensors(config) ? "wind_source=sensors" : "",
                weatherWindArrowReversed(config) ? "wind_arrow=towards" : "",
            ].filter(Boolean).join(",");
        }
        return rainfallUsesForecast({ ...button, options }) ? "rainfall_source=forecast" : "";
    }
    return {
        weatherMetricMode,
        weatherMetricUsesForecast,
        weatherWindUsesSensors,
        weatherWindArrowReversed,
        rainfallUsesForecast,
        normalizeWeatherOptions,
        weatherCardDefaultForecastLabel,
        weatherCardIsForecastMode,
        weatherForecastCardsSupported,
        weatherModeOptions,
        weatherModeOptionValues,
        normalizeWeatherCardMode,
    };
}

export type ConfigWeatherOptionsFeature = ReturnType<typeof createConfigWeatherOptionsFeature>;
