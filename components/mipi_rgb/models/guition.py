from . import RgbDriverChip
from .st7701s import st7701s

st7701s.extend(
    "GUITION-4848S040",
    width=480,
    height=480,
    data_rate="2MHz",
    cs_pin=39,
    de_pin=18,
    hsync_pin=16,
    vsync_pin=17,
    pclk_pin=21,
    pclk_frequency="12MHz",
    pclk_inverted=False,
    pixel_mode="18bit",
    mirror_x=True,
    mirror_y=True,
    data_pins={
        "red": [11, 12, 13, 14, 0],
        "green": [8, 20, 3, 46, 9, 10],
        "blue": [4, 5, 6, 7, 15],
    },
    # Additional configuration for Guition 4848S040, 16 bit bus config
    add_init_sequence=((0xCD, 0x00),),
)

# Guition JC8048F550 / JC8048F543 (ESP32-S31): 5-inch 800x480 IPS panel with a
# plain RGB565 parallel interface and no SPI controller init sequence. Pins and
# timings follow the Guition board definition; the 16-bit data pin list is in
# esp_lcd order (blue LSB first), passed to the panel driver as-is.
guition_rgb = RgbDriverChip(
    "GUITION-JC8048F550",
    initsequence=(),
    width=800,
    height=480,
    color_order="BGR",
    pclk_pin=40,
    de_pin=43,
    hsync_pin=44,
    vsync_pin=45,
    pclk_frequency="20MHz",
    pclk_inverted=True,
    hsync_pulse_width=4,
    hsync_back_porch=8,
    hsync_front_porch=8,
    vsync_pulse_width=4,
    vsync_back_porch=8,
    vsync_front_porch=8,
    data_pins=[36, 37, 38, 39, 46, 7, 35, 51, 50, 49, 48, 4, 5, 0, 1, 6],
)
