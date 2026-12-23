"""Gera os quatro glifos originais da Adam. Só para regeneração, com fontTools."""
from pathlib import Path
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen

font = FontBuilder(1000, isTTF=True)
glyphs = {".notdef": TTGlyphPen(None).glyph()}
codes = {}
points = [(60, 295), (720, 295), (480, 55), (560, -25), (940, 350),
          (560, 725), (480, 645), (720, 405), (60, 405)]
for code in (8594, 8593, 8592, 8595):
    pen = TTGlyphPen(None)
    pen.moveTo(points[0])
    for point in points[1:]:
        pen.lineTo(point)
    pen.closePath()
    codes[code] = name = f"uni{code:04X}"
    glyphs[name] = pen.glyph()
    points = [(850-y, x-150) for x, y in points]
font.setupGlyphOrder(list(glyphs))
font.setupCharacterMap(codes)
font.setupGlyf(glyphs)
font.setupHorizontalMetrics({n: (1000, 60) for n in glyphs})
font.setupHorizontalHeader(ascent=900, descent=-200)
font.setupNameTable({"familyName": "Adam Arrows", "styleName": "Regular"})
font.setupOS2()
font.setupPost()
font.save(Path(__file__).with_name("Arrows.ttf"))
