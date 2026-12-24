# Turns the approved art in art/ into src/sprites.c, so the program carries its
# own pictures and needs no files next to it. Run: python3 tools/sprites.py
import json, os
from PIL import Image
from paleta import SET as PALETA   # every opaque colour must come from the palette
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = os.path.join(ROOT, 'art')
meta = json.load(open(os.path.join(ART, 'meta.json')))
WHO = ['misifus', 'triki', 'dami', 'luna', 'higgs', 'molly', 'felix', 'pulga', 'panpan', 'biscuit']   # new cats go at the end: saves keep the number
ANIM = ['reposo', 'sorpresa', 'llegar', 'echado', 'molesto', 'dormido', 'irse']   # Luna has 'menear' in place of 'sorpresa'
EMO = ['neutral', 'molesto', 'contento', 'sueno', 'sorpresa']
ICON = ['timer', 'listo', 'huella', 'archivo', 'escuela', 'commit', 'testigo', 'candado', 'corazon',
        'app_misifus', 'app_triki', 'app_dami']
pal = [0]; idx = {0: 0}
data = bytearray(); sets = []
def colour(p):
    r, g, b, a = p
    if a == 0: return 0
    assert (r, g, b) in PALETA, f'#{r:02X}{g:02X}{b:02X} no está en la paleta (python3 tools/paleta.py --aplicar)'
    v = (a << 24) | (r << 16) | (g << 8) | b
    if v not in idx:
        idx[v] = len(pal); pal.append(v)
    return idx[v]
def encode(im):
    off = len(data); b = im.convert('RGBA').tobytes(); px = [colour(tuple(b[k:k + 4])) for k in range(0, len(b), 4)]
    i = 0
    while i < len(px):
        j = i
        while j < len(px) and px[j] == px[i] and j - i < 255: j += 1
        data.append(j - i); data.append(px[i]); i = j
    return off
def add(name, strip, w, h, n, ms, ay):
    offs = [encode(strip.crop((k * w, 0, k * w + w, h))) for k in range(n)]
    sets.append((name, w, h, n, ay if ay is not None else h, ms, offs))
for who in WHO:
    for a in ANIM:
        key = f'{who}_{a}' if not (who == 'luna' and a == 'sorpresa') else 'luna_menear'
        m = meta[key]
        add(key, Image.open(os.path.join(ART, key + '.png')), m['w'], m['h'], m['n'], m['ms'], m['ay'])
for who in WHO:
    for e in EMO:
        f = f'{who}_sentado_{e}.png' if who != 'luna' else f'luna_sentada_{e}.png'
        im = Image.open(os.path.join(ART, f)); add(f'sit_{who}_{e}', im, im.width, im.height, 1, [0], None)
for ic in ICON:
    im = Image.open(os.path.join(ART, f'icon_{ic}.png')); add(f'icon_{ic}', im, im.width, im.height, 1, [0], None)
assert len(pal) <= 256, len(pal)
out = ['// Made by tools/sprites.py from the pictures in art/. Do not edit by hand.', '#include "sprites.h"', '']
out.append(f'static const u32 pal[{len(pal)}] = {{' + ','.join(f'0x{c:08X}u' for c in pal) + '};')
out.append(f'static const u8 rle[{len(data)}] = {{')
for k in range(0, len(data), 40): out.append(','.join(str(b) for b in data[k:k + 40]) + ',')
out.append('};')
for name, w, h, n, ay, ms, offs in sets:
    out.append(f'static const unsigned short ms_{name}[] = {{{",".join(map(str, ms))}}};')
    out.append(f'static const unsigned off_{name}[] = {{{",".join(map(str, offs))}}};')
out.append(f'static const SprSet all[{len(sets)}] = {{')
for name, w, h, n, ay, ms, offs in sets:
    out.append(f'    {{ {w}, {h}, {ay}, {n}, ms_{name}, off_{name} }}, // {name}')
out.append('};')
out.append(f'const SprSet *spr_anim(int who, int anim) {{ return &all[who * {len(ANIM)} + anim]; }}')
out.append(f'const SprSet *spr_sit(int who, int emo) {{ return &all[{len(WHO) * len(ANIM)} + who * {len(EMO)} + emo]; }}')
out.append(f'const SprSet *spr_icon(int icon) {{ return &all[{len(WHO) * (len(ANIM) + len(EMO))} + icon]; }}')
out.append('''void spr_draw(Canvas *c, const SprSet *s, int frame, int x, int y, bool flip) {
    const u8 *p = rle + s->off[frame % s->n];
    int total = s->w * s->h, i = 0;
    while (i < total) {
        int n = p[0]; u32 v = pal[p[1]]; p += 2;
        for (int k = 0; k < n; k++, i++) if (v) {
            int sx = i % s->w, sy = i / s->w;
            blend(c, x + (flip ? s->w - 1 - sx : sx), y + sy, v);
        }
    }
}''')
open(os.path.join(ROOT, 'src', 'sprites.c'), 'w').write('\n'.join(out) + '\n')
print(len(sets), 'sets,', len(pal), 'colours,', len(data), 'bytes')
