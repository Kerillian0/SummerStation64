#!/usr/bin/env python3
"""Makes LexendSS64-Bold.ttf: Lexend Bold with the letters it lacks taken from Firple Bold.

The menu's second font (Look > Theme > Font). Lexend has the Latin letters
(Spanish ones too) but not the menu's arrows (◀▶▲▼), the circled button
letters (Ⓐ Ⓑ ...) or Japanese; those come from Firple-Bold.ttf, scaled to
Lexend's size. Lexend's line height is kept, so text fits the same boxes as
Firple's at the same size.

    PYTHONPATH=<fontTools>/Lib python3 make_lexend_ss64.py

Needs fontTools (MIT, https://github.com/fonttools/fonttools); only to make
the font, never at build time: LexendSS64-Bold.ttf is kept in the repo.

Both fonts are under the SIL Open Font License 1.1 (lexend/OFL.txt, and
https://github.com/negset/Firple's LICENSE). The licence reserves the names
"RevReading Lexend", "Firple" and "Plex": this changed font is called
"Lexend SS64" and keeps every author's copyright.
"""
import os
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer
from fontTools.pens.recordingPen import DecomposingRecordingPen
from fontTools.pens.transformPen import TransformPen
from fontTools.pens.ttGlyphPen import TTGlyphPen

HERE = os.path.dirname(os.path.abspath(__file__))
LEXEND = os.path.join(HERE, 'lexend', 'Lexend-wght.ttf')
FIRPLE = os.path.join(HERE, 'Firple-Bold.ttf')
OUT = os.path.join(HERE, 'LexendSS64-Bold.ttf')
CHARSETS = ['charset.txt', 'charset-latin.txt', 'charset-title.txt', 'charset-small.txt']
FAMILY = 'Lexend SS64'


def wanted():
    chars = set()
    for name in CHARSETS:
        chars |= set(open(os.path.join(HERE, name), encoding='utf8').read())
    return sorted(c for c in chars if c not in '\r\n')


def main():
    font = instancer.instantiateVariableFont(TTFont(LEXEND), {'wght': 700})
    donor = TTFont(FIRPLE)
    cmap = font.getBestCmap()
    donor_cmap = donor.getBestCmap()
    donor_glyphs = donor.getGlyphSet()
    k = font['head'].unitsPerEm / donor['head'].unitsPerEm

    glyf, hmtx = font['glyf'], font['hmtx']
    added = {}
    for ch in wanted():
        cp = ord(ch)
        if cp in cmap or cp not in donor_cmap:
            continue
        source = donor_cmap[cp]
        name = 'ss64.' + source
        if name not in added:
            recording = DecomposingRecordingPen(donor_glyphs)
            donor_glyphs[source].draw(recording)
            pen = TTGlyphPen(None)
            recording.replay(TransformPen(pen, (k, 0, 0, k, 0, 0)))
            glyf[name] = pen.glyph()
            glyf[name].recalcBounds(glyf)
            advance, _ = donor['hmtx'][source]
            hmtx[name] = (round(advance * k), glyf[name].xMin if hasattr(glyf[name], 'xMin') else 0)
            added[name] = True
        for table in font['cmap'].tables:
            if table.isUnicode() and (cp <= 0xFFFF or table.format == 12):
                table.cmap[cp] = name
    order = glyf.glyphOrder      # glyf adds each new glyph to the order itself
    font.setGlyphOrder(order)
    font['maxp'].numGlyphs = len(order)

    names = font['name']
    lexend_copyright = names.getDebugName(0)
    firple_copyright = donor['name'].getDebugName(0)
    for rec in list(names.names):
        if rec.nameID in (1, 3, 4, 6, 16, 17, 21, 22, 25):
            names.removeNames(nameID=rec.nameID)
    names.setName(lexend_copyright + '; ' + firple_copyright, 0, 3, 1, 0x409)
    names.setName(FAMILY, 1, 3, 1, 0x409)
    names.setName('Bold', 2, 3, 1, 0x409)
    names.setName(FAMILY + ' Bold; made by SummerStation64 from Lexend and Firple', 3, 3, 1, 0x409)
    names.setName(FAMILY + ' Bold', 4, 3, 1, 0x409)
    names.setName('LexendSS64-Bold', 6, 3, 1, 0x409)
    names.setName('This Font Software is licensed under the SIL Open Font License, Version 1.1.', 13, 3, 1, 0x409)
    names.setName('https://openfontlicense.org', 14, 3, 1, 0x409)

    font.save(OUT)
    print(f'{os.path.basename(OUT)}: {len(added)} glyphs from Firple, {len(order)} in all, {os.path.getsize(OUT)} bytes')


if __name__ == '__main__':
    main()
