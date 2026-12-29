#!/usr/bin/env python3
"""Gera lib/ui/src/font_data.h a partir da JetBrains Mono (OFL): células fixas, 4 bits por pixel."""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent
OUT = ROOT.parent / "lib/ui/src/font_data.h"
# Em ordem crescente (a busca é binária). As faixas precisam bater com drawable() em lib/core/src/text.cpp.
RANGES = [(0x20, 0x7E), (0xA1, 0x17F), (0x2010, 0x2026), (0x2190, 0x2193), (0x2500, 0x259F),
          (0x25CF, 0x25CF), (0x2713, 0x2713), (0x2717, 0x2717), (0x276F, 0x276F)]
# nome, arquivo, largura da célula, altura
FONTS = [("small", "Regular", 7, 15), ("body", "Regular", 8, 17), ("bold", "Bold", 8, 17),
         ("title", "Bold", 10, 21), ("huge", "Bold", 24, 46)]


def main():
    out = ["// Gerado por tools/make_font.py. Não edite.",
           "// Derivado da JetBrains Mono, Copyright 2020 The JetBrains Mono Project Authors, SIL Open Font License 1.1 (tools/fonts/OFL.txt).",
           "#pragma once", "#include <cstdint>", ""]
    for name, weight, w, h in FONTS:
        size = w / 0.6
        font = ImageFont.truetype(str(ROOT / f"fonts/JetBrainsMono-{weight}.ttf"), size)
        missing = bytes(font.getmask("\uffff"))
        ranges = [(0x20, 0x7E)] if name == "huge" else RANGES
        ascent, descent = font.getmetrics()
        top = round((h - (ascent + descent)) / 2)
        cps, data = [], bytearray()
        for lo, hi in ranges:
            for cp in range(lo, hi + 1):
                ch = chr(cp)
                if cp != 0x20 and bytes(font.getmask(ch)) == missing:
                    continue
                img = Image.new("L", (w + (w & 1), h), 0)
                ImageDraw.Draw(img).text((0, top), ch, font=font, fill=255)
                px = img.tobytes()
                data += bytes(((px[i] >> 4) << 4) | (px[i + 1] >> 4) for i in range(0, len(px), 2))
                cps.append(cp)
        out.append(f"static const uint16_t {name}_cps[] = {{{','.join(map(str, cps))}}};")
        out.append(f"static const uint8_t {name}_px[] = {{{','.join(map(str, data))}}};")
        out.append(f"static const Font {name} = {{{w}, {h}, {len(cps)}, {name}_cps, {name}_px}};\n")
        print(name, len(cps), "glifos", len(data), "bytes")
    OUT.write_text("\n".join(out))


if __name__ == "__main__":
    main()
