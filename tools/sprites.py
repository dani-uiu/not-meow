# Turns the approved art in art/ into src/sprites.c, so the program carries its
# own pictures and needs no files next to it. Run: python3 tools/sprites.py
import json, os
from PIL import Image
from paleta import SET as PALETA   # every opaque colour must come from the palette
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = os.path.join(ROOT, 'art')
meta = json.load(open(os.path.join(ART, 'meta.json')))
WHO = ['misifus', 'triki', 'dami', 'luna', 'higgs', 'molly', 'felix', 'pulga', 'panpan']   # new cats go at the end: saves keep the number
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
# Where the left ear's tip is on each picture (the topmost pixel of the left half,
# the light edge above the ear): accessories follow it. -1 where there is none.
def ear(im):
    a = im.convert('RGBA').getchannel('A'); w, h = im.size
    for y in range(h):
        for x in range(w // 2):
            if a.getpixel((x, y)): return x, y
    return -1, -1
def add(name, strip, w, h, n, ms, ay, find_ear=True):
    frames = [strip.crop((k * w, 0, k * w + w, h)) for k in range(n)]
    offs = [encode(f) for f in frames]
    ears = [ear(f) if find_ear else (-1, -1) for f in frames]
    sets.append((name, w, h, n, ay if ay is not None else h, ms, offs, ears))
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
    im = Image.open(os.path.join(ART, f'icon_{ic}.png')); add(f'icon_{ic}', im, im.width, im.height, 1, [0], None, False)
# The shop: accessories (made by tools/accesorios.py --art) and beds, back and front.
acc = json.load(open(os.path.join(ART, 'accesorios.json')))
for a in acc['acc']:
    im = Image.open(os.path.join(ART, f'acc_{a["key"]}.png')); add(f'acc_{a["key"]}', im, im.width, im.height, 1, [0], None, False)
for b in acc['beds']:
    for part in ('atras', 'frente'):
        f = os.path.join(ART, f'cama_{b["key"]}_{part}.png')
        im = Image.open(f) if os.path.exists(f) else Image.new('RGBA', (1, 1))
        add(f'cama_{b["key"]}_{part}', im, im.width, im.height, 1, [0], None, False)
assert len(pal) <= 256, len(pal)
out = ['// Made by tools/sprites.py from the pictures in art/. Do not edit by hand.', '#include "sprites.h"', '']
out.append(f'static const u32 pal[{len(pal)}] = {{' + ','.join(f'0x{c:08X}u' for c in pal) + '};')
out.append(f'static const u8 rle[{len(data)}] = {{')
for k in range(0, len(data), 40): out.append(','.join(str(b) for b in data[k:k + 40]) + ',')
out.append('};')
for name, w, h, n, ay, ms, offs, ears in sets:
    out.append(f'static const unsigned short ms_{name}[] = {{{",".join(map(str, ms))}}};')
    out.append(f'static const unsigned off_{name}[] = {{{",".join(map(str, offs))}}};')
    out.append(f'static const signed char ear_{name}[] = {{{",".join(f"{x},{y}" for x, y in ears)}}};')
out.append(f'static const SprSet all[{len(sets)}] = {{')
for name, w, h, n, ay, ms, offs, ears in sets:
    out.append(f'    {{ {w}, {h}, {ay}, {n}, ms_{name}, off_{name}, ear_{name} }}, // {name}')
out.append('};')
base_acc = len(WHO) * (len(ANIM) + len(EMO)) + len(ICON)
out.append('static const SprAcc accs[] = {')
for i, a in enumerate(acc['acc']):
    out.append(f'    {{ &all[{base_acc + i}], {a["dx"]}, {a["dy"]}, {1 if a["lying"] else 0} }}, // {a["key"]}')
out.append('};')
base_bed = base_acc + len(acc['acc'])
out.append('static const SprBed beds[] = {')
for i, b in enumerate(acc['beds']):
    front = f'&all[{base_bed + 2 * i + 1}]' if 'fx' in b else '0'
    out.append(f'    {{ &all[{base_bed + 2 * i}], {b["bx"]}, {b["by"]}, {front}, {b.get("fx", 0)}, {b.get("fy", 0)} }}, // {b["key"]}')
out.append('};')
out.append('const SprAcc *spr_acc(int id) { return id >= 0 && id < ACC_N ? &accs[id] : 0; }')
out.append('const SprBed *spr_bed(int id) { return id >= 0 && id < BED_N ? &beds[id] : 0; }')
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
}
void spr_draw_dressed(Canvas *c, const SprSet *s, int frame, int x, int y, bool flip, int acc, bool seated) {
    spr_draw(c, s, frame, x, y, flip);
    const SprAcc *a = spr_acc(acc);
    if (!a || !s->ear) return;
    int f = frame % s->n, ex = s->ear[2 * f], ey = s->ear[2 * f + 1];
    if (ex < 0 || (!seated && !a->lying)) return;
    int ax = ex + a->dx, ay = ey + a->dy;
    if (flip) ax = s->w - ax - a->pic->w;
    spr_draw(c, a->pic, 0, x + ax, y + ay, flip);
}''')
open(os.path.join(ROOT, 'src', 'sprites.c'), 'w').write('\n'.join(out) + '\n')
assert len(acc['acc']) == 9 and len(acc['beds']) == 3, 'ACC_N y BED_N en sprites.h'
print(len(sets), 'sets,', len(pal), 'colours,', len(data), 'bytes')
