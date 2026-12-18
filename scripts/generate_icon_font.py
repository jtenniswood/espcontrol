#!/usr/bin/env python3
"""Build the shared panel and browser icon font with stable EspControl codepoints."""

import argparse
import re
import tempfile
from pathlib import Path

from fontTools.fontBuilder import FontBuilder
from fontTools.pens.recordingPen import DecomposingRecordingPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.pens.transformPen import TransformPen
from fontTools.svgLib.path import SVGPath
from fontTools.ttLib import TTFont

from build import (
    ASSET_ICON_FONT,
    ICONS_JSON,
    MDI_ICON_ALIASES,
    MDI_VERSION,
    ROOT,
    load_json,
    web_mdi_icon_codepoints,
)


ASSETS = ROOT / "common" / "assets"
SOURCE_FONT = ASSETS / "fonts" / f"materialdesignicons-webfont-{MDI_VERSION}.ttf"
WATER_PUMP_OUTLINE = ASSETS / "fonts" / "water-pump.svg"
PLAYBACK_ICONS = {
    0xF5000: "play",
    0xF5001: "pause",
    0xF5002: "skip-previous",
    0xF5003: "skip-next",
}
SOLID_UI_ICONS = {
    # Startup, setup, and firmware progress screens.
    "check", "cog", "ethernet", "home-assistant", "progress-clock", "wifi", "wifi-strength-4",
    # Modal, adjustment, and media controls.
    "close", "minus", "plus",
    "pause", "play", "play-pause", "repeat", "repeat-once", "shuffle",
    "skip-next", "skip-previous", "stop", "volume-high", "volume-off",
}


def icon_slots():
    icons = web_mdi_icon_codepoints(load_json(ICONS_JSON))
    for filename in ("icon_glyphs.yaml", "climate_card_icon_glyphs.yaml", "network_status_glyphs.yaml", "icons.yaml"):
        text = (ASSETS / filename).read_text()
        for codepoint, name in re.findall(
            r'\\U000(F[0-9A-Fa-f]{4})"\s+#\s+mdi-([a-z0-9-]+)',
            text,
        ):
            icons.setdefault(name, codepoint)
        # Include glyphs even when the YAML has no corresponding MDI comment.
        for codepoint in re.findall(r'\\U000(F[0-9A-Fa-f]{4})', text):
            icons.setdefault(codepoint, codepoint)
    return {name: int(codepoint, 16) for name, codepoint in icons.items()}


def generate(output):
    slots = icon_slots()
    source_font = TTFont(SOURCE_FONT)
    source_names = source_font.getBestCmap()
    source_glyphs = source_font.getGlyphSet()
    source_metrics = source_font["hmtx"].metrics
    source_header = source_font["hhea"]
    units_per_em = source_font["head"].unitsPerEm

    aliases = dict(PLAYBACK_ICONS)
    for name, source_name in load_json(MDI_ICON_ALIASES).items():
        slot = slots[name]
        if slot in aliases:
            raise ValueError(f"Multiple Pictogrammers icons mapped to U+{slot:X}")
        aliases[slot] = source_name

    glyphs = {".notdef": TTGlyphPen(None).glyph()}
    metrics = {".notdef": (units_per_em, 0)}
    cmap = {}
    for codepoint in sorted(set(slots.values())):
        pen = TTGlyphPen(None)
        if codepoint == slots["water-pump"]:
            # Keep the circulation pump used by saved Water Pump selections in v2.18.1.
            # The Material Symbols SVG uses a 960-unit square with Y increasing down.
            scale = units_per_em / 960
            transform = (scale, 0, 0, -scale, 0, source_header.descent)
            SVGPath(WATER_PUMP_OUTLINE).draw(TransformPen(pen, transform))
            advance = units_per_em
        else:
            source_name = aliases.get(codepoint, source_names.get(codepoint))
            if source_name not in source_glyphs:
                raise ValueError(f"No Pictogrammers icon for U+{codepoint:X}: {source_name}")
            outlined = f"{source_name}-outline"
            if source_name not in SOLID_UI_ICONS and outlined in source_glyphs:
                source_name = outlined

            outline = DecomposingRecordingPen(source_glyphs)
            source_glyphs[source_name].draw(outline)
            outline.replay(pen)
            advance = source_metrics[source_name][0]
        name = f"icon{codepoint:X}"
        glyph = pen.glyph()
        glyph.recalcBounds(None)
        glyphs[name] = glyph
        # The source font's stored bounds can differ from the outline bounds.
        # Align the side bearing to the new bounds to preserve the drawn origin.
        metrics[name] = (advance, glyph.xMin)
        cmap[codepoint] = name

    family = "EspControl Icons"
    font = FontBuilder(units_per_em, isTTF=True)
    font.setupGlyphOrder(list(glyphs))
    font.setupCharacterMap(cmap)
    font.setupGlyf(glyphs)
    font.setupHorizontalMetrics(metrics)
    font.setupHorizontalHeader(ascent=source_header.ascent, descent=source_header.descent)
    font.setupNameTable({
        "familyName": family,
        "styleName": "Regular",
        "fullName": family,
        "psName": "EspControlIcons",
        "uniqueFontIdentifier": "EspControlIcons",
        "copyright": "Material Design Icons by Pictogrammers. Water Pump artwork from Material Symbols by Google LLC.",
        "licenseDescription": "Apache License, Version 2.0",
        "licenseInfoURL": "https://www.apache.org/licenses/LICENSE-2.0",
    })
    font.setupOS2(
        sTypoAscender=source_header.ascent,
        sTypoDescender=source_header.descent,
        sTypoLineGap=46,
        fsSelection=64,
        usWinAscent=453,
        usWinDescent=66,
    )
    font.setupPost()
    # A fixed timestamp keeps the checked-in font reproducible.
    font.font["head"].created = 3786912000
    font.font["head"].modified = 3786912000
    font.font.recalcTimestamp = False
    font.save(output)
    print(f"{len(cmap)} EspControl icons")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="Verify the checked-in asset is current")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as directory:
        output = Path(directory) / ASSET_ICON_FONT.name
        generate(output)
        if args.check:
            if output.read_bytes() != ASSET_ICON_FONT.read_bytes():
                parser.exit(1, "Icon font is out of date. Run scripts/generate_icon_font.py.\n")
        else:
            ASSET_ICON_FONT.write_bytes(output.read_bytes())


if __name__ == "__main__":
    main()
