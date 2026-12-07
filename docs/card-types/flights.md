---
title: "Flightradar24 Flights Cards"
description:
  How to show aircraft flying near your home on your EspControl panel using the Flightradar24 integration for Home Assistant.
---

# Flights

A Flights card shows the number of aircraft currently in your monitored area, or the number that just entered or exited it. The card uses a sensor from the [Flightradar24 integration](https://github.com/AlexandrErohin/home-assistant-flightradar24) for Home Assistant.

## Setting Up a Flights Card

1. Install the **Flightradar24** integration from HACS and set up the area you want to watch.
2. Add a **Flights** card and choose **Area view**.
3. Set **Flights Sensor** to the corresponding Home Assistant entity. Use the actual entity ID shown in Home Assistant if it differs from the suggestion.
4. **Title** starts with the selected view name in the panel’s language. Enter your own title or clear and save it to use the sensor’s name from Home Assistant.
5. Choose an **Icon**, or leave it on **Auto** to use the icon for the selected view.

| Area view | Flightradar24 sensor |
| --- | --- |
| Current in area | `sensor.flightradar24_current_in_area` |
| Entered area | `sensor.flightradar24_entered_area` |
| Exited area | `sensor.flightradar24_exited_area` |
| Radar | `sensor.espcontrol_flight_radar` (template sensor, see below) |

Entered and exited counts show flights reported on the latest integration refresh. Existing cards using a Home Assistant template sensor can keep using it as their count source.

## Radar View

The **Radar** view draws the aircraft around your home instead of a count. Home is the dot in the centre and north is up. Each aircraft is a small plane, or a helicopter, pointing the way it is flying, with a fading line behind it showing where it has been. Every aircraft gets its own colour and keeps it while it stays on the radar. Between Home Assistant updates the panel keeps moving each aircraft along its heading, so the radar stays animated. The number of aircraft and the title stay on the card.

Tap the radar to open a list of the flights, nearest first. Each row uses the aircraft's radar colour and shows its route (for example **London › Madrid**), then its callsign, distance, altitude and speed. An arrow on the right shows whether it is climbing or descending; level flights have no arrow.

The Flightradar24 sensor stores far more detail per flight than the panel can receive, so the radar reads a small template sensor instead. It sends the nearest 15 flights with only their position, heading, speed, altitude, climb rate, route (origin and destination city, or the airport code when the city is unknown) and whether it is a helicopter.

### Add the Radar Template Sensor

Add this to your Home Assistant `configuration.yaml` (or your templates file), then restart Home Assistant or reload **Template entities** from **Developer Tools > YAML**:

```yaml
template:
  - sensor:
      - name: "EspControl Flight Radar"
        unique_id: espcontrol_flight_radar
        availability: "{{ has_value('sensor.flightradar24_current_in_area') }}"
        state: "{{ state_attr('sensor.flightradar24_current_in_area', 'flights') | default([], true) | count }}"
        attributes:
          radar: >-
            {%- set flights = state_attr('sensor.flightradar24_current_in_area', 'flights') or [] %}
            {%- set lat0 = state_attr('zone.home', 'latitude') | float(0) %}
            {%- set lon0 = state_attr('zone.home', 'longitude') | float(0) %}
            {%- set km_per_lon = 111.32 * cos(lat0 * pi / 180) %}
            {%- set ns = namespace(rows=[]) %}
            {%- set heli_codes = ['EC20', 'EC25', 'EC30', 'EC35', 'EC45', 'EC55', 'EC75', 'AS32', 'AS50', 'AS55',
                 'AS65', 'A109', 'A119', 'A139', 'A169', 'A189', 'B06', 'B105', 'B407', 'B412', 'B429', 'R22',
                 'R44', 'R66', 'S76', 'S92', 'H60', 'BK17', 'MD52', 'MD60', 'EH10', 'NH90', 'H160'] %}
            {%- for f in flights | selectattr('latitude', 'number') | selectattr('longitude', 'number')
                 | selectattr('distance', 'number') | sort(attribute='distance') %}
              {%- if loop.index <= 15 %}
                {%- set id = (f.callsign or f.flight_number or f.aircraft_registration or '') | string %}
                {%- set ns.rows = ns.rows + [[
                  id | replace('|', '') | replace(';', ''),
                  ((f.longitude - lon0) * km_per_lon) | round(2),
                  ((f.latitude - lat0) * 110.57) | round(2),
                  f.heading | int(0),
                  f.ground_speed | int(0),
                  f.altitude | int(0),
                  (f.airport_origin_city or f.airport_origin_code_iata or '') | string | replace('|', '') | replace(';', ''),
                  (f.airport_destination_city or f.airport_destination_code_iata or '') | string | replace('|', '') | replace(';', ''),
                  f.vertical_speed | int(0),
                  'h' if (f.aircraft_code or '') | upper in heli_codes
                    or ((f.aircraft_model or '') | lower) is search('helicopter|copter|robinson|sikorsky|agusta')
                    else ''] | join('|')] %}
              {%- endif %}
            {%- endfor %}
            {{- ns.rows | join(';') }}
```

The radar is centred on your Home Assistant home location (`zone.home`). If you set a different centre in the Flightradar24 integration, replace the two `zone.home` lines with your latitude and longitude, for example `{%- set lat0 = 51.47 %}`.

Check the sensor in **Developer Tools > States**: the state is the number of flights, and the `radar` attribute looks like `BAW123|1.39|11.06|270|450|35000|London|Madrid|-1200;...`.

### Set Up the Radar Card

1. Add a **Flights** card and set **Area view** to **Radar**.
2. Set **Flights Sensor** to `sensor.espcontrol_flight_radar`.
3. Leave **Radar Range** on **Automatic** to fit every flight inside the outer ring, or pick a fixed distance. The inner ring is half the range.

The radar looks best on a card that is 2×2 or larger. On a 3×3 screen it can also fill the whole screen: choose **Extra Large (3x3)** from the card's size menu.

Aircraft are drawn as helicopters when their Flightradar24 type code is in the template's `heli_codes` list, or their model name mentions a helicopter maker. Add any missing type code to that list.
