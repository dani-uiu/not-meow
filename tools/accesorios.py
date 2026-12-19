# Draft sheet of accessories and beds for the shop (v0.3). Draws them on the
# cats as they are, so they can be judged before they go into the app.
#   python3 tools/accesorios.py OUT.png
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

if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else 'accesorios.png')
