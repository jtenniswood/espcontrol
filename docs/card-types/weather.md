---
title: "Home Assistant Weather Cards"
description:
  How to show current Home Assistant weather conditions, today or tomorrow forecasts, and multi-day forecasts on your EspControl panel.
---

# Weather

![Illustrative ESP32-P4-86 device showing current conditions, today, tomorrow and an eight-day weather forecast](/images/weather-device-mockup.webp)

*Illustrative screen with sample data and custom card colours: current conditions, today and tomorrow above an eight-day forecast.*

Show current conditions or daily forecasts from a Home Assistant weather entity. Tap a forecast card for daily high and low temperatures, wind speed, and precipitation chance and amount when available.

## Setting Up a Weather Card

1. Select a card and change its type to **Weather**.
2. Enter a **Weather Entity**, for example `weather.forecast_home`.
3. Choose **Type**:
   - **Air Pressure** — pressure from a weather entity or sensor.
   - **Current Conditions** — the live condition icon and label.
   - **Forecast** — choose **Period**: **Today**, **Tomorrow**, or **Week**. Today and Tomorrow show one day's icon and high/low temperatures; Week shows up to eight days in a row or grid, depending on card size and provider data.
   - **Humidity** — relative humidity from a weather entity or sensor.
   - **Rainfall** — a rain icon, label and measured or predicted rainfall amount.
   - **Temperature** — current temperature from a weather entity or sensor.
   - **Visibility** — visibility from a weather entity, with no source tabs.
   - **Wind** — a direction arrow, direction name, and current wind speed below.
4. Resize the card in the preview, optionally choose **Custom Colours**, then press **Save**.

::: tip Home Assistant actions permission
Enable **Allow the device to perform Home Assistant actions** so the panel can request forecasts. See [Enable Actions](/getting-started/home-assistant-actions).
:::

### Configuration Examples

The examples below use `weather.forecast_home`; replace it with your own entity. Older screenshots show separate forecast types; in the current editor choose **Forecast**, then **Period → Today**, **Tomorrow**, or **Week**. Your panel loads conditions and forecasts from Home Assistant.

<div class="weather-configuration-grid">
  <figure>
    <img src="/images/weather-admin-current.png" alt="Weather editor with Type set to Current Conditions and Weather Entity set to weather.forecast_home" loading="lazy" width="844" height="708">
    <figcaption><strong>Current Conditions</strong></figcaption>
  </figure>
  <figure>
    <img src="/images/weather-admin-today.png" alt="Weather editor with Type set to Today's Forecast and Weather Entity set to weather.forecast_home" loading="lazy" width="844" height="708">
    <figcaption><strong>Today's Forecast</strong></figcaption>
  </figure>
  <figure>
    <img src="/images/weather-admin-tomorrow.png" alt="Weather editor with Type set to Tomorrow's Forecast and Weather Entity set to weather.forecast_home" loading="lazy" width="844" height="708">
    <figcaption><strong>Tomorrow's Forecast</strong></figcaption>
  </figure>
  <figure>
    <img src="/images/weather-admin-daily.png" alt="Weather editor with Type set to Daily Forecast and Weather Entity set to weather.forecast_home" loading="lazy" width="844" height="708">
    <figcaption><strong>Daily Forecast</strong></figcaption>
  </figure>
</div>

<style>
.weather-configuration-grid {
  display: grid;
  grid-template-columns: repeat(2, minmax(0, 1fr));
  gap: 24px;
  margin: 24px 0;
}
.weather-configuration-grid figure { margin: 0; min-width: 0; }
.weather-configuration-grid img { width: 100%; height: auto; border-radius: 12px; }
.weather-configuration-grid figcaption { margin-top: 10px; font-size: 14px; line-height: 1.6; }
@media (max-width: 640px) {
  .weather-configuration-grid { grid-template-columns: 1fr; }
}
</style>

## How It Works on the Panel

A **Current Conditions** card can show **Temperature**, **Feels like**, or **Humidity** below the condition. The reading comes from the same weather entity and appears as `--` if that reading or the entity is unavailable.

Forecasts show whole-degree temperatures using the panel's **Temperature Unit** setting. The cards, the details popup, and the sample temperatures in the setup preview all follow **Forecast Order**. [Change Forecast Order](/settings/system#forecast-order)

Today and Tomorrow always show one day. Week displays a row on wide cards, a grid on larger cards, or a column on tall narrow cards. Enlarge the card to show more days; the count also depends on your provider's data and font sizes.

Forecasts refresh hourly and after reconnecting. **Loading** appears while fetching data. If a refresh fails, the previous forecast keeps the same card layout, with **Last forecast** shown in the details popup; if no data is available for the requested date, the card shows **Forecast unavailable**. Your Home Assistant provider must support daily forecasts.

All forecast modes work on supported panels, including the 4-inch ESP32-S3. The panel supports up to eight weather entities and sixteen forecast cards across the home screen and subpages.

## Wind

Choose **Weather → Wind**, then choose a **Wind Source**:

- **Forecast** — use the weather entity's wind direction, speed and speed unit.
- **Sensor** — pick a **Wind Direction Sensor** and a **Wind Speed Sensor**. Direction can be degrees, compass abbreviations, or full English compass names; speed uses its sensor's `unit_of_measurement`. Each reading updates independently, so a missing speed does not hide a valid direction.

 The arrow points toward the compass direction the wind comes **from** (north is up), and the label names that direction. Speed appears below in the weather entity's wind speed unit, such as **12.5 km/h**. Direction uses eight compass points; degree bearings and compass abbreviations are supported. Missing direction or speed shows **--** for that reading. An unavailable weather entity clears both readings; with separate sensors, only the unavailable reading clears.

Wind updates with the entity and does not need forecast actions permission. It works on the home screen and subpages.
## Rainfall

Choose **Weather → Rainfall**, then choose **Rainfall Source**:

- **Sensor** — select a sensor such as `sensor.rainfall_today`. The card shows its current numeric value; the selected sensor determines the measurement period. Enter an optional **Units** suffix such as `mm` or `in`, or leave it blank to use the sensor's `unit_of_measurement`. This changes the displayed suffix without converting the value. Sensor units can include mm, inches, or a rate unit if you deliberately select a rate sensor. No Home Assistant actions permission is needed.
- **Forecast** — select a weather entity. The card shows today's **predicted precipitation amount**, not measured rain or rain probability, using the provider's precipitation unit. Enable Home Assistant actions permission as for the other forecast cards. Tap the card for forecast details.

Both sources use the same small secondary text and 70% alpha as forecast temperatures, on home cards and subpages. Amounts show up to three decimal places without trailing zeros. Zero remains **0**; missing, invalid or unavailable sensor readings show **--**. Forecast refreshes, missing dates and stale data follow the existing forecast behavior. A provider's precipitation total can include snow or other precipitation, not only rain.

## Temperature, Air Pressure, Humidity and Visibility

Choose **Weather → Temperature**, **Air Pressure** or **Humidity**, then use the **Forecast / Sensor** tabs to select a weather entity or a numeric sensor. **Visibility** uses only a weather entity and has no source tabs.

Like Wind, the **Forecast** source reads the weather provider's current attributes; these cards do not request daily forecasts or need Home Assistant actions permission. The provider must expose the selected reading. Pressure and visibility retain the provider's units (such as hPa or km); weather humidity uses %. Sensors use their `unit_of_measurement`. Temperature retains the source’s °C or °F units and supports readings below zero.

Each card uses the Rainfall layout: an icon, a fixed label, and a smaller reading underneath. They work on the home screen and subpages. Missing, invalid or unavailable readings show **--**, while zero remains visible. Values show up to three decimal places without trailing zeros. These cards do not open forecast details.

## Forecast Details

Tap any forecast card to open up to six days in a **3×2 grid**, showing conditions, high/low temperatures, wind speed, rain chance and rainfall where available. Wind and rainfall retain the provider's units. **Last forecast** marks stale data. Current Conditions cards do not open forecast details.

## Supported Conditions

Standard Home Assistant weather states use matching icons. Current Conditions keeps provider-specific labels, such as **Light Rain**; unknown or unavailable states show a fallback icon and readable label.

::: details Older configurations
**Temperatures Today** and **Temperatures Tomorrow** cards retain their day selection and use the current forecast layout. A separate **Weather Forecast** card loads as **Forecast → Period → Tomorrow**. Existing Today, Tomorrow and Daily Forecast cards retain their period under the grouped Forecast type. The old custom label and large temperature number controls no longer apply.
:::
