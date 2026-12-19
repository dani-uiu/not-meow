# The accessories and beds of the shop (v0.3), drawn here as text so they are
# easy to change. Two uses:
#   python3 tools/accesorios.py OUT.png    a sheet with them on the cats, to judge them
#   python3 tools/accesorios.py --art      writes art/acc_*.png, art/cama_*.png and
#                                          art/accesorios.json for tools/sprites.py
# Places are given on the sitting cat (36x40), whose left ear tip (the light edge
# above it) is at (7, 3); in the app they follow that tip on every picture.
import os, sys
from PIL import Image, ImageDraw, ImageFont
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paleta import RGB
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = os.path.join(ROOT, 'art')

K = {'k': 'contorno', 'n': 'noche', 'p': 'pizarra', 's': 'sombra', 'a': 'acento', 'd': 'peligro', 'w': 'blanco',
     'o': 'oro', 'b': 'ambar', 'm': 'mar', 'c': 'cielo', 'r': 'naranja', 'l': 'ladrillo', 'u': 'nata', 'e': 'oreja',
     'z': 'nariz', 'y': 'leonado', 'h': 'canela', 'q': 'corteza', 'g': 'arena', 'v': 'vainilla', 'x': 'hueso',
     'f': 'menta', 'j': 'hoja', 't': 'papel', 'i': 'niebla'}

def sprite(rows):
    w = max(len(r) for r in rows); im = Image.new('RGBA', (w, len(rows)), (0, 0, 0, 0))
    for y, r in enumerate(rows):
        for x, ch in enumerate(r):
            if ch in K: im.putpixel((x, y), RGB[K[ch]] + (255,))
    return im

# Each one: name, streak needed (0: bought with croquetas), where it goes on the sitting cat
# (the lying one is the same head, 3 right and 5 down), and whether it shows lying down.
ACC = [
    ('Moño', 0, (3, 1), True, [
        'kk.....kk',
        'kwak.kaak',
        'kaaakaadk',
        'kadk.kddk',
        'kk.....kk']),
    ('Flor', 0, (21, 1), True, [
        '.kkk.',
        'kezek',
        'kzozk',
        'kezek',
        '.kkk.']),
    ('Gorrito', 0, (9, 1), True, [
        '.....kk.....',
        '....kuuk....',
        '...kkuukk...',
        '..krrrrrrk..',
        '.kllllllllk.',
        'krrrrrrrrrrk',
        'kllllllllllk']),
    ('Lentes', 0, (8, 12), True, [
        'kkkkkk..kkkkkk',
        'k....k..k....k',
        'k....kkkk....k',
        'k....k..k....k',
        'k....k..k....k',
        'kkkkkk..kkkkkk']),
    ('Collar', 0, (8, 20), False, [
        'kkkkkkkkkkkkkk',
        'kaaaaaaaaaaaak',
        'kdddkooookdddk',
        '.kkkkowobkkkk.',
        '....kobbbk....',
        '.....kkkk.....']),
    ('Bufanda', 0, (6, 19), True, [
        '.kkkkkkkkkkkkkkkk.',
        'kmmcmmcmmcmmcmmcmk',
        'kmmmmmmmmmmmmmmmmk',
        '.kkkkkkkkkkkkmmmk.',
        '.............kcmk.',
        '.............kmmk.',
        '.............kcmk.',
        '.............kkkk.']),
    ('Medalla', 7, (11, 20), False, [
        'kk......kk',
        'kmk....kmk',
        '.kmk..kmk.',
        '..kmkkmk..',
        '...kook...',
        '..kowobk..',
        '..kobbbk..',
        '...kkkk...']),
    ('Birrete', 30, (5, 1), True, [
        '.........kk.........',
        '......kkknnkkk......',
        '...kkknnnnnnnnkkk...',
        'kkknnnnnnnnnnnnnnkkk',
        '...kkkppppppppkkkko.',
        '.....kpppppppppk.o..',
        '......kkkkkkkkk..o..',
        '................kok.',
        '................kbk.']),
    ('Corona', 100, (9, 1), True, [
        'k...k...k...k',
        'kok.kok.kok.k',
        'koookoookoook',
        'koaoomoooaook',
        'kbbbbbbbbbbbk',
        'kkkkkkkkkkkkk']),
]

# Beds: drawn behind the lying cat, and a front part drawn over it (None: nothing in front).
def box():
    back = sprite([
        '..kkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkk..',
        '.khhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhk.',
        'khhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhk'] + ['khhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhhk'] * 9)
    front = sprite([
        'kkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkk',
        'kyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyk',
        'kyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyk',
        'kyyyyyyyyyyyyyyyyyyyhhhhhhhhhhhyyyyyyyyyyyyyyyyyyk',
        'kyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyk',
        'kyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyk',
        'kkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkk'])
    return back, (1, 19), front, (1, 27)

def cushion():
    back = sprite([
        '....kkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkk....',
        '..kkaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaakk..',
        '.kaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaak.',
        'kaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaak',
        'kaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaak',
        'kaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaak',
        'kdaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaadk',
        '.kddaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaddk.',
        '..kkddddddddddddddddddddddddddddddddddddddddddkk..',
        '....kkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkkk....'])
    return back, (1, 24), None, None

def basket():
    back = sprite(['k' + 'q' * 48 + 'k'] * 6)
    weave = []
    for y in range(8):
        row = 'k' + ''.join('g' if (x // 3 + y // 2) % 2 else 'y' for x in range(48)) + 'k'
        weave.append(row)
    front = sprite(['k' * 50, 'k' + 'y' * 48 + 'k', 'k' + 'h' * 48 + 'k'] + weave + ['.' + 'k' * 48 + '.'])
    return back, (1, 22), front, (1, 27)

BEDS = [('Caja', box), ('Cojín', cushion), ('Canasta', basket)]

def frame(who, anim, w, h, n=0):
    return Image.open(os.path.join(ART, f'{who}_{anim}.png')).convert('RGBA').crop((n * w, 0, n * w + w, h))

def dress(cat, acc, lying):
    im = cat.copy()
    name, streak, (x, y), shows_lying, rows = acc
    if lying:
        if not shows_lying: return im
        x += 3; y += 5
    s = sprite(rows)
    im.alpha_composite(s, (max(x, 0), max(y, 0)), (max(-x, 0), max(-y, 0)))
    return im

def bed_under(cat, bed):
    back, bp, front, fp = bed()
    im = Image.new('RGBA', cat.size, (0, 0, 0, 0))
    im.alpha_composite(back, bp)
    im.alpha_composite(cat)
    if front: im.alpha_composite(front, fp)
    return im

def main(out):
    S = 4
    bg = RGB['papel'] + (255,)
    font = ImageFont.truetype(os.path.join(ROOT, 'extension', 'letra.ttf'), 16)
    small = ImageFont.truetype(os.path.join(ROOT, 'extension', 'letra.ttf'), 12)
    cell_w, cell_h = 64 * S + 20, 44 * S + 46
    cols = 5
    rows_acc = (len(ACC) + cols - 1) // cols
    W = cols * cell_w + 40
    H = 60 + rows_acc * (cell_h + 10) + 40 + cell_h + 40 + (40 * S + 60)
    sheet = Image.new('RGBA', (W, H), bg)
    d = ImageDraw.Draw(sheet)
    ink = RGB['contorno']; muted = RGB['ciruela']
    d.text((20, 16), 'Not Meow 0.3 · accesorios y camitas (borrador)', font=font, fill=ink)
    sit = frame('misifus', 'reposo', 36, 40)
    lie = frame('misifus', 'echado', 60, 44)
    y0 = 60
    for i, acc in enumerate(ACC):
        cx = 20 + (i % cols) * cell_w; cy = y0 + (i // cols) * (cell_h + 10)
        a = dress(sit, acc, False).resize((36 * S, 40 * S), Image.NEAREST)
        b = dress(lie, acc, True).resize((60 * S, 44 * S), Image.NEAREST)
        sheet.alpha_composite(a, (cx, cy + 16))
        sheet.alpha_composite(b.crop((0, 0, 60 * S, 44 * S)).resize((30 * S, 22 * S), Image.NEAREST), (cx + 36 * S + 6, cy + 16 + 18 * S))
        name, streak = acc[0], acc[1]
        d.text((cx, cy), name, font=font, fill=ink)
        tag = f'racha de {streak} días' if streak else 'con croquetas'
        d.text((cx + 8 + d.textlength(name, font=font), cy + 4), tag, font=small, fill=RGB['acento'] if streak else muted)
    y1 = y0 + rows_acc * (cell_h + 10) + 20
    d.text((20, y1), 'Camitas (sobre la ventana tapada)', font=font, fill=ink)
    for i, (name, bed) in enumerate(BEDS):
        cx = 20 + i * (60 * S + 40)
        im = bed_under(lie, bed).resize((60 * S, 44 * S), Image.NEAREST)
        sheet.alpha_composite(im, (cx, y1 + 30))
        d.text((cx, y1 + 30 + 44 * S + 4), name + ' · con croquetas', font=small, fill=muted)
    y2 = y1 + 30 + 44 * S + 40
    d.text((20, y2), 'En otros gatos', font=font, fill=ink)
    picks = [('triki', 'Moño'), ('panpan', 'Corona'), ('higgs', 'Bufanda'), ('pulga', 'Birrete'), ('dami', 'Lentes'), ('felix', 'Collar'), ('molly', 'Gorrito')]
    byname = {a[0]: a for a in ACC}
    for i, (who, nm) in enumerate(picks):
        im = dress(frame(who, 'reposo', 36, 40), byname[nm], False).resize((36 * S, 40 * S), Image.NEAREST)
        sheet.alpha_composite(im, (20 + i * (36 * S + 16), y2 + 30))
    sheet.convert('RGB').save(out)

EAR = (7, 3)
KEYS = {'Moño': 'mono', 'Flor': 'flor', 'Gorrito': 'gorrito', 'Lentes': 'lentes', 'Collar': 'collar', 'Bufanda': 'bufanda',
        'Medalla': 'medalla', 'Birrete': 'birrete', 'Corona': 'corona', 'Caja': 'caja', 'Cojín': 'cojin', 'Canasta': 'canasta'}

def art():
    import json
    meta = {'acc': [], 'beds': []}
    for name, streak, (x, y), lying, rows in ACC:
        k = KEYS[name]
        sprite(rows).save(os.path.join(ART, f'acc_{k}.png'))
        meta['acc'].append({'key': k, 'dx': x - EAR[0], 'dy': y - EAR[1], 'lying': lying, 'streak': streak})
    for name, bed in BEDS:
        k = KEYS[name]
        back, bp, front, fp = bed()
        back.save(os.path.join(ART, f'cama_{k}_atras.png'))
        e = {'key': k, 'bx': bp[0], 'by': bp[1] - 26}      # the lying cat's window edge is row 26
        if front:
            front.save(os.path.join(ART, f'cama_{k}_frente.png'))
            e.update(fx=fp[0], fy=fp[1] - 26)
        meta['beds'].append(e)
    json.dump(meta, open(os.path.join(ART, 'accesorios.json'), 'w'), indent=1, ensure_ascii=False)
    print(len(meta['acc']), 'accessories,', len(meta['beds']), 'beds')

if __name__ == '__main__':
    if len(sys.argv) > 1 and sys.argv[1] == '--art': art()
    else: main(sys.argv[1] if len(sys.argv) > 1 else 'accesorios.png')
