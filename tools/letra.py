# Makes extension/letra.ttf from the app's own pixel font (src/font.c), so the
# extension's words look like the app's. One pixel is 100 units and the em is
# 1000, so at font-size 20px each pixel is 2px, at 30px it is 3px.
# Needs fontTools:  python3 tools/letra.py
import re, sys, os
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen

root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
src = open(os.path.join(root, 'src', 'font.c'), encoding='utf8').read()
table = src[src.index('glyph[95] = {'):src.index('};')]
glyph = re.findall(r'"([.#/]*)"', table)
assert len(glyph) == 95, len(glyph)

# accented letters: base letter plus a mark, as find() in font.c does
acc = re.findall(r"\{0x([0-9A-F]+),'(.)',\"([.#/]+)\"\}", src)
special = re.findall(r'if \(cp == 0x([0-9A-F]+)\) return \(G\)\{ "([.#/]+)"', src)

def width(r): return max(len(x) for x in r.split('/'))

def pixels(rows, dx=0, dy=0):
    out = []
    for y, line in enumerate(rows.split('/')):
        for x, ch in enumerate(line):
            if ch == '#': out.append((x + dx, y + dy))
    return out

glyphs = {}           # codepoint -> (pixels, width)
for i, r in enumerate(glyph): glyphs[32 + i] = (pixels(r), width(r))
for cp, r in special: glyphs[int(cp, 16)] = (pixels(r), width(r))
for cp, base, mark in acc:
    b = glyph[ord(base) - 32]
    up = base < 'a'
    dx = 1 if width(b) == 4 and width(mark) < 4 else 0
    glyphs[int(cp, 16)] = (pixels(b) + pixels(mark, dx, -2 if up else 0), width(b))

P = 100
def draw(px):
    pen = TTGlyphPen(None)
    rows = {}
    for x, y in px: rows.setdefault(y, set()).add(x)
    for y, xs in rows.items():
        xs = sorted(xs); start = prev = xs[0]
        runs = []
        for x in xs[1:] + [None]:
            if x is not None and x == prev + 1: prev = x; continue
            runs.append((start, prev)); 
            if x is not None: start = prev = x
        for a, b in runs:
            x0, x1 = a * P, (b + 1) * P
            top, bot = (7 - y) * P, (6 - y) * P          # row 0 is the top of the capitals, row 7 sits under the baseline
            pen.moveTo((x0, bot)); pen.lineTo((x0, top)); pen.lineTo((x1, top)); pen.lineTo((x1, bot)); pen.closePath()
    return pen.glyph()

names = {cp: ('space' if cp == 32 else 'uni%04X' % cp) for cp in glyphs}
order = ['.notdef'] + [names[cp] for cp in sorted(glyphs)]
fb = FontBuilder(1000, isTTF=True)
fb.setupGlyphOrder(order)
fb.setupCharacterMap({cp: names[cp] for cp in glyphs})
q = glyphs[ord('?')]
gl = {'.notdef': draw(q[0])}
metrics = {'.notdef': ((q[1] + 1) * P, 0)}
for cp, (px, w) in glyphs.items():
    gl[names[cp]] = draw(px)
    metrics[names[cp]] = ((w + 1) * P, 0)
fb.setupGlyf(gl)
fb.setupHorizontalMetrics(metrics)
fb.setupHorizontalHeader(ascent=1000, descent=-300)
fb.setupNameTable({'familyName': 'Not Meow Pixel', 'styleName': 'Regular'})
fb.setupOS2(sTypoAscender=1000, sTypoDescender=-300, sTypoLineGap=0, usWinAscent=1000, usWinDescent=300, sCapHeight=700, sxHeight=500)
fb.setupPost()
out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(root, 'extension', 'letra.ttf')
fb.save(out)
print(out, len(glyphs), 'glyphs')
