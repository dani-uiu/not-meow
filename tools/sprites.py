# Turns the approved art in art/ into src/sprites.c, so the program carries its
# own pictures and needs no files next to it. Run: python3 tools/sprites.py
import json, os
from PIL import Image
from paleta import SET as PALETA   # every opaque colour must come from the palette
from marcas import marks          # where a head's parts are, for the accessories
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
# Where each picture's head parts are (tools/marcas.py), for the accessories. The eight
# cats share their shapes, so their marks are Misifus's; Luna has her own. None: none.
SEATED = {'reposo', 'sorpresa'}
def add(name, strip, w, h, n, ms, ay, mark=None):
    frames = [strip.crop((k * w, 0, k * w + w, h)) for k in range(n)]
    offs = [encode(f) for f in frames]
    mk = mark(n) if mark else None
    sets.append((name, w, h, n, ay if ay is not None else h, ms, offs, mk))
def anim_marks(who, a):
    base = 'luna' if who == 'luna' else 'misifus'
    key = f'{base}_{a}' if not (base == 'luna' and a == 'sorpresa') else 'luna_menear'
    m = meta[key]; im = Image.open(os.path.join(ART, key + '.png'))
    fr = [im.crop((k * m['w'], 0, k * m['w'] + m['w'], m['h'])) for k in range(m['n'])]
    return lambda n: [marks(fr[min(k, len(fr) - 1)], base == 'luna', a in SEATED) for k in range(n)]
def sit_marks(who, e):
    f = 'luna_sentada_%s.png' % e if who == 'luna' else 'misifus_sentado_%s.png' % e
    m = marks(Image.open(os.path.join(ART, f)), who == 'luna', True)
    return lambda n: [m] * n
for who in WHO:
    for a in ANIM:
        key = f'{who}_{a}' if not (who == 'luna' and a == 'sorpresa') else 'luna_menear'
        m = meta[key]
        add(key, Image.open(os.path.join(ART, key + '.png')), m['w'], m['h'], m['n'], m['ms'], m['ay'], anim_marks(who, a))
for who in WHO:
    for e in EMO:
        f = f'{who}_sentado_{e}.png' if who != 'luna' else f'luna_sentada_{e}.png'
        im = Image.open(os.path.join(ART, f)); add(f'sit_{who}_{e}', im, im.width, im.height, 1, [0], None, sit_marks(who, e))
for ic in ICON:
    im = Image.open(os.path.join(ART, f'icon_{ic}.png')); add(f'icon_{ic}', im, im.width, im.height, 1, [0], None)
# The shop: accessories (made by tools/accesorios.py --art) and beds, back and front.
acc = json.load(open(os.path.join(ART, 'accesorios.json')))
for a in acc['acc']:
    for suf in ('', '_acostado'):
        f = os.path.join(ART, f'acc_{a["key"]}{suf}.png')
        if os.path.exists(f) and (not suf or a['lie'] == 'own'):
            im = Image.open(f); add(f'acc_{a["key"]}{suf}', im, im.width, im.height, 1, [0], None)
for b in acc['beds']:
    for part in ('atras', 'frente'):
        f = os.path.join(ART, f'cama_{b["key"]}_{part}.png')
        im = Image.open(f) if os.path.exists(f) else Image.new('RGBA', (1, 1))
        add(f'cama_{b["key"]}_{part}', im, im.width, im.height, 1, [0], None)
assert len(pal) <= 256, len(pal)
out = ['// Made by tools/sprites.py from the pictures in art/. Do not edit by hand.', '#include "sprites.h"', '']
out.append(f'static const u32 pal[{len(pal)}] = {{' + ','.join(f'0x{c:08X}u' for c in pal) + '};')
out.append(f'static const u8 rle[{len(data)}] = {{')
for k in range(0, len(data), 40): out.append(','.join(str(b) for b in data[k:k + 40]) + ',')
out.append('};')
def mark_row(m):
    if not m: return '-128,0,0,0,0,0,0,0'
    v = [m['nx2'], m['top'], m['eye'], m['neck'], m['lx'], m['ly'], m['rx'], m['ry']]
    assert all(-127 <= x <= 127 for x in v), v
    return ','.join(map(str, v))
for name, w, h, n, ay, ms, offs, mk in sets:
    out.append(f'static const unsigned short ms_{name}[] = {{{",".join(map(str, ms))}}};')
    out.append(f'static const unsigned off_{name}[] = {{{",".join(map(str, offs))}}};')
    if mk:
        out.append(f'static const signed char mk_{name}[] = {{{",".join(mark_row(m) for m in mk)}}};')
        out.append(f'static const unsigned char al_{name}[] = {{{",".join(str(m["alpha"] if m else 255) for m in mk)}}};')
out.append(f'static const SprSet all[{len(sets)}] = {{')
for name, w, h, n, ay, ms, offs, mk in sets:
    first = next((m for m in (mk or []) if m), None)
    extra = f'mk_{name}, al_{name}, {1 if first and first["dog"] else 0}, {1 if first and first["seated"] else 0}' if mk else '0, 0, 0, 0'
    out.append(f'    {{ {w}, {h}, {ay}, {n}, ms_{name}, off_{name}, {extra} }}, // {name}')
out.append('};')
index = {name: i for i, (name, *_rest) in enumerate(sets)}
KIND = {'head': 'AK_HEAD', 'ear_l': 'AK_EAR_L', 'ear_r': 'AK_EAR_R', 'eyes': 'AK_EYES', 'neck': 'AK_NECK'}
out.append('static const SprAcc accs[] = {')
for a in acc['acc']:
    lie = f'&all[{index["acc_" + a["key"] + "_acostado"]}]' if a['lie'] == 'own' else '0'
    out.append(f'    {{ &all[{index["acc_" + a["key"]]}], {lie}, {KIND[a["kind"]]}, {a["sink"]}, {a["dx"]}, {a["dy"]}, {a["row"]}, {a["lie_dy"]}, '
               f'{1 if a["luna"] else 0}, {1 if a["lie"] == "no" else 0} }}, // {a["key"]}')
out.append('};')
out.append('static const SprBed beds[] = {')
for b in acc['beds']:
    front = f'&all[{index["cama_" + b["key"] + "_frente"]}]' if 'fx' in b else '0'
    out.append(f'    {{ &all[{index["cama_" + b["key"] + "_atras"]}], {b["bx"]}, {b["by"]}, {front}, {b.get("fx", 0)}, {b.get("fy", 0)} }}, // {b["key"]}')
out.append('};')
out.append('const SprAcc *spr_acc(int id) { return id >= 0 && id < ACC_N ? &accs[id] : 0; }')
out.append('const SprBed *spr_bed(int id) { return id >= 0 && id < BED_N ? &beds[id] : 0; }')
out.append(f'const SprSet *spr_anim(int who, int anim) {{ return &all[who * {len(ANIM)} + anim]; }}')
out.append(f'const SprSet *spr_sit(int who, int emo) {{ return &all[{len(WHO) * len(ANIM)} + who * {len(EMO)} + emo]; }}')
out.append(f'const SprSet *spr_icon(int icon) {{ return &all[{len(WHO) * (len(ANIM) + len(EMO))} + icon]; }}')
out.append('''static void draw_a(Canvas *c, const SprSet *s, int frame, int x, int y, bool flip, int alpha) {
    const u8 *p = rle + s->off[frame % s->n];
    int total = s->w * s->h, i = 0;
    while (i < total) {
        int n = p[0]; u32 v = pal[p[1]]; p += 2;
        if (v && alpha < 255) v = ((((v >> 24) * (u32)alpha / 255) & 255) << 24) | (v & 0xFFFFFFu);
        for (int k = 0; k < n; k++, i++) if (v >> 24) {
            int sx = i % s->w, sy = i / s->w;
            blend(c, x + (flip ? s->w - 1 - sx : sx), y + sy, v);
        }
    }
}
void spr_draw(Canvas *c, const SprSet *s, int frame, int x, int y, bool flip) { draw_a(c, s, frame, x, y, flip, 255); }
static int half_floor(int v) { return v >= 0 ? v / 2 : -((1 - v) / 2); }    // like Python's // 2
bool spr_acc_place(const SprSet *s, int frame, int acc, const SprSet **pic, int *ax, int *ay) {
    const SprAcc *a = spr_acc(acc);
    if (!a || !s->mk) return false;
    const signed char *m = s->mk + 8 * (frame % s->n);
    if (m[0] == -128 || (s->dog && !a->luna)) return false;
    const SprSet *p = a->pic;
    if (!s->seated) { if (a->lie_no) return false; if (a->lie) p = a->lie; }
    int nx2 = m[0], top = m[1], eye = m[2], neck = m[3], w = p->w, h = p->h, x, y;
    switch (a->kind) {
    case AK_HEAD: x = half_floor(nx2 + 1 - w); y = top - h + a->sink; break;
    case AK_EAR_L: if (m[4] < 0) return false; x = m[4] + a->dx; y = m[5] + a->dy; break;
    case AK_EAR_R: if (m[6] < 0) return false; x = m[6] + a->dx; y = m[7] + a->dy; break;
    case AK_EYES: x = half_floor(nx2 + 1 - w); y = eye - a->row; break;
    default: x = half_floor(nx2 + 1 - w); y = neck + (s->seated ? a->dy : a->lie_dy); break;
    }
    *pic = p; *ax = x; *ay = y;
    return true;
}
void spr_draw_dressed(Canvas *c, const SprSet *s, int frame, int x, int y, bool flip, int acc) {
    spr_draw(c, s, frame, x, y, flip);
    const SprSet *p; int ax, ay;
    if (!spr_acc_place(s, frame, acc, &p, &ax, &ay)) return;
    if (flip) ax = s->w - ax - p->w;
    draw_a(c, p, 0, x + ax, y + ay, flip, s->al[frame % s->n]);
}''')
open(os.path.join(ROOT, 'src', 'sprites.c'), 'w').write('\n'.join(out) + '\n')
assert len(acc['acc']) == 15 and len(acc['beds']) == 4, 'ACC_N y BED_N en sprites.h'
print(len(sets), 'sets,', len(pal), 'colours,', len(data), 'bytes')
