#!/usr/bin/env python3
"""Build the shared panel and browser icon font with stable EspControl codepoints."""

import argparse
import re
import tempfile
from pathlib import Path
from urllib.request import urlretrieve

from fontTools.fontBuilder import FontBuilder
from fontTools.misc.roundTools import otRound
from fontTools.pens.transformPen import TransformPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

from build import ASSET_ICON_FONT, ICONS_JSON, ROOT, load_json, web_mdi_icon_codepoints


GOOGLE_REVISION = "10ecc14790612ca8fd164e3f4ffe9c16fc50d5b7"
GOOGLE_SOURCE = (
    f"https://raw.githubusercontent.com/google/material-design-icons/{GOOGLE_REVISION}"
    "/variablefont/MaterialSymbolsOutlined%5BFILL%2CGRAD%2Copsz%2Cwght%5D"
)
ASSETS = ROOT / "common" / "assets"
AXES = {"FILL": 0, "wght": 400, "GRAD": 0, "opsz": 24}
# Keep the existing EspControl font metrics so the installed layouts keep
# their icon size and baseline on both the panel and web.
UNITS_PER_EM = 512
ASCENT = 448
DESCENT = -64
FILLED_SYMBOLS = {
    0xF5000: "play_arrow",
    0xF5001: "pause",
    0xF5002: "skip_previous",
    0xF5003: "skip_next",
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


def generate(source, output):
    slots = icon_slots()
    mapping = load_json(ASSETS / "material_symbols.json")
    google_codepoints = {
        name: int(codepoint, 16)
        for name, codepoint in (line.split() for line in (source / "symbols.codepoints").read_text().splitlines())
    }
    symbols = {}
    for name, symbol in mapping.items():
        slot = slots[name]
        if slot in symbols or slot in FILLED_SYMBOLS:
            raise ValueError(f"Multiple Material Symbols mapped to U+{slot:X}")
        symbols[slot] = symbol

    missing = set(slots.values()) - symbols.keys() - FILLED_SYMBOLS.keys()
    if missing:
        codepoints = ", ".join(f"U+{codepoint:X}" for codepoint in sorted(missing))
        raise ValueError(f"No Material Symbol mapped for {codepoints}")

    variable_font = TTFont(source / "symbols.ttf")
    google = instantiateVariableFont(variable_font, AXES)
    filled = instantiateVariableFont(variable_font, {**AXES, "FILL": 1}, inplace=True)
    google_cmap = google.getBestCmap()
    google_glyphs = google.getGlyphSet()
    filled_glyphs = filled.getGlyphSet()
    scale = UNITS_PER_EM / google["head"].unitsPerEm

    glyphs = {".notdef": TTGlyphPen(None).glyph()}
    metrics = {".notdef": (UNITS_PER_EM, 0)}
    cmap = {}
    for codepoint, symbol_name in sorted((symbols | FILLED_SYMBOLS).items()):
        primary, has_badge, badge_name = symbol_name.partition("+")
        primary_name, has_variant, variant = primary.partition(":")
        if (has_variant and variant not in {"filled", "down"}) or (has_badge and not badge_name):
            raise ValueError(f"Invalid Material Symbols mapping for U+{codepoint:X}: {symbol_name}")
        use_fill = codepoint in FILLED_SYMBOLS or variant == "filled"
        glyph_set = filled_glyphs if use_fill else google_glyphs
        symbol = glyph_set[google_cmap[google_codepoints[primary_name]]]
        pen = TTGlyphPen(glyph_set)
        # Leave a gap between the primary symbol and its lower-right status badge.
        size = 0.72 if badge_name else 1
        scale_primary = scale * size
        if variant == "down":
            transform = (-scale_primary, 0, 0, -scale_primary,
                         UNITS_PER_EM * size, ASCENT)
        else:
            transform = (scale_primary, 0, 0, scale_primary,
                         0, ASCENT - UNITS_PER_EM * size)
        symbol.draw(TransformPen(pen, transform))
        if badge_name:
            badge = google_glyphs[google_cmap[google_codepoints[badge_name]]]
            badge_scale = scale * 0.37
            badge.draw(TransformPen(pen, (badge_scale, 0, 0, badge_scale,
                                         UNITS_PER_EM * 0.63, DESCENT)))
        glyph = pen.glyph()
        glyph.recalcBounds(None)
        name = f"icon{codepoint:X}"
        glyphs[name] = glyph
        metrics[name] = (UNITS_PER_EM if badge_name else otRound(symbol.width * scale), glyph.xMin)
        cmap[codepoint] = name

    family = "EspControl Icons"
    font = FontBuilder(UNITS_PER_EM, isTTF=True)
    font.setupGlyphOrder(list(glyphs))
    font.setupCharacterMap(cmap)
    font.setupGlyf(glyphs)
    font.setupHorizontalMetrics(metrics)
    font.setupHorizontalHeader(ascent=ASCENT, descent=DESCENT)
    font.setupNameTable({
        "familyName": family,
        "styleName": "Regular",
        "fullName": family,
        "psName": "EspControlIcons",
        "uniqueFontIdentifier": "EspControlIcons",
        "copyright": "Material Symbols by Google LLC.",
        "licenseDescription": "Apache License, Version 2.0",
        "licenseInfoURL": "https://www.apache.org/licenses/LICENSE-2.0",
    })
    font.setupOS2(
        sTypoAscender=ASCENT,
        sTypoDescender=DESCENT,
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
    print(f"{len(cmap)} Material Symbols")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source-dir", type=Path, help="Use a previously downloaded symbols.ttf and symbols.codepoints")
    parser.add_argument("--check", action="store_true", help="Verify the checked-in asset is current")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as directory:
        scratch = Path(directory)
        source = args.source_dir or scratch
        if args.source_dir is None:
            for extension in ("ttf", "codepoints"):
                urlretrieve(f"{GOOGLE_SOURCE}.{extension}", source / f"symbols.{extension}")
        output = scratch / ASSET_ICON_FONT.name
        generate(source, output)
        if args.check:
            if output.read_bytes() != ASSET_ICON_FONT.read_bytes():
                parser.exit(1, "Icon font is out of date. Run scripts/generate_icon_font.py.\n")
        else:
            ASSET_ICON_FONT.write_bytes(output.read_bytes())


if __name__ == "__main__":
    main()
