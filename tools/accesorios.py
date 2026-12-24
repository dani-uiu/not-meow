# The shop's accessories and beds, drawn here as text so they are easy to change.
#   python3 tools/accesorios.py --art        writes art/acc_*.png, art/cama_*.png and art/accesorios.json
#   python3 tools/accesorios.py --hoja OUT   the sheet for judging them, on the cats and Luna, sitting and lying
#   python3 tools/accesorios.py --prueba DIR one picture per accessory with many poses of Misifus and Luna
#
# Each accessory has a kind, which says where on the head it goes (tools/marcas.py
# finds the head on every picture): head (on top, centred, sinking `sink` rows),
# ear_l / ear_r (from that ear's tip, plus dx, dy), eyes (centred, its row `row`
# on the eye row) or neck (centred, dy rows from the neck row). `lie` is its own
# drawing for the lying poses when the sitting one does not fit there; 'no' hides
# it lying. luna='no' leaves it off Luna (she keeps her bandana).
import json, os, sys
from PIL import Image, ImageDraw, ImageFont
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paleta import RGB
from marcas import marks, place
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = os.path.join(ROOT, 'art')

K = {'k': 'contorno', 'n': 'noche', 'p': 'pizarra', 's': 'sombra', 'a': 'acento', 'd': 'peligro', 'w': 'blanco',
     'o': 'oro', 'b': 'ambar', 'm': 'mar', 'c': 'cielo', 'r': 'naranja', 'l': 'ladrillo', 'u': 'nata', 'e': 'oreja',
     'z': 'nariz', 'y': 'leonado', 'h': 'canela', 'q': 'corteza', 'g': 'arena', 'v': 'vainilla', 'x': 'hueso',
     'f': 'menta', 'j': 'hoja', 't': 'papel', 'i': 'niebla', 'G': 'acero', 'A': 'azulgris', 'C': 'crema', 'D': 'durazno'}

def sprite(rows):
    w = max(len(r) for r in rows); im = Image.new('RGBA', (w, len(rows)), (0, 0, 0, 0))
    for y, r in enumerate(rows):
        for x, ch in enumerate(r):
            if ch in K: im.putpixel((x, y), RGB[K[ch]] + (255,))
    return im

ACC = [
    dict(key='mono', es='Moño', en='Bow', price=60, kind='ear_l', dx=-2, dy=0, art=[
        'kk.....kk',
        'kwak.kaak',
        'kaaakaadk',
        'kadk.kddk',
        'kk.....kk']),
    dict(key='flor', es='Flor', en='Flower', price=50, kind='ear_r', dx=-3, dy=0, art=[
        '.kkk.',
        'kezek',
        'kzozk',
        'kezek',
        '.kkk.']),
    dict(key='gorrito', es='Gorrito', en='Beanie', price=90, kind='head', sink=4, art=[
        '.......kk.......',
        '......kuuk......',
        '.....kkuukk.....',
        '...kkmmmmmmkk...',
        '..kmmccmmccmmk..',
        '.kmmmmmmmmmmmmk.',
        'kmmccmmccmmccmmk',
        'kcccccccccccccck',
        'kkkkkkkkkkkkkkkk']),
    dict(key='copa', es='Sombrero de copa', en='Top hat', price=160, kind='head', sink=2, art=[
        '..kkkkkkkk..',
        '..kppppppk..',
        '..kppppppk..',
        '..kppppppk..',
        '..kaaaaaak..',
        'kkkppppppkkk',
        'kppppppppppk',
        'kkkkkkkkkkkk']),
    dict(key='fiesta', es='Gorro de fiesta', en='Party hat', price=80, kind='head', sink=2, art=[
        '....w....',
        '...kwk...',
        '...kmk...',
        '..kmmok..',
        '..kommk..',
        '.kmmoomk.',
        '.kommmok.',
        'kmmoommmk',
        'kkkkkkkkk']),
    dict(key='boina', es='Boina', en='Beret', price=110, kind='head', sink=2, art=[
        '......kk.....',
        '...kkkaakkk..',
        '.kkaaaaaaaak.',
        'kaaaaaaaaaaak',
        'kdddddddddddk',
        '.kkkkkkkkkkk.']),
    dict(key='lentes', es='Lentes', en='Glasses', price=120, kind='eyes', row=3, art=[
        'oooooo..oooooo',
        'o....o..o....o',
        'o....oooo....o',
        'o....o..o....o',
        'o....o..o....o',
        'oooooo..oooooo']),
    dict(key='sol', es='Lentes de sol', en='Sunglasses', price=140, kind='eyes', row=2, art=[
        'aaaaaaaaaaaaaa',
        'annnnaaaannnna',
        'anwnna..anwnna',
        'annnna..annnna',
        '.aaaa....aaaa.']),
    dict(key='collar', es='Collar', en='Collar', price=70, kind='neck', dy=0, lie_dy=0, luna='no', art=[
        'kkkkkkkkkkkkkk',
        'kaaaaaaaaaaaak',
        'kdddkooookdddk',
        '.kkkkowobkkkk.',
        '....kobbbk....',
        '.....kkkk.....'], lie=[
        '.kook.',
        'kowobk',
        'kobbbk',
        '.kkkk.']),
    dict(key='bufanda', es='Bufanda', en='Scarf', price=100, kind='neck', dy=-1, lie_dy=-1, luna='no', art=[
        '.kkkkkkkkkkkkkkkk.',
        'kmmcmmcmmcmmcmmcmk',
        'kmmmmmmmmmmmmmmmmk',
        '.kkkkkkkkkkkkmmmk.',
        '.............kcmk.',
        '.............kmmk.',
        '.............kcmk.',
        '.............kkkk.'], lie=[
        '.kkkkkkkkkkkkkkkk.',
        'kmmcmmcmmcmmcmmcmk',
        '.kkkkkkkkkkkkkkkk.']),
    dict(key='corbatin', es='Corbatín', en='Bow tie', price=80, kind='neck', dy=0, lie_dy=0, luna='no', art=[
        'kk...kk',
        'kak.kak',
        'kaakaak',
        'kak.kak',
        'kk...kk']),
    dict(key='medalla', es='Medalla', en='Medal', price=0, streak=7, kind='neck', dy=0, lie_dy=0, luna='no', art=[
        'kk......kk',
        'kmk....kmk',
        '.kmk..kmk.',
        '..kmkkmk..',
        '...kook...',
        '..kowobk..',
        '..kobbbk..',
        '...kkkk...'], lie=[
        '.kook.',
        'kowobk',
        'kobbbk',
        '.kkkk.']),
    dict(key='birrete', es='Birrete', en='Graduation cap', price=0, streak=30, kind='head', sink=3, art=[
        '.........kk.........',
        '......kkknnkkk......',
        '...kkknnnnnnnnkkk...',
        'kkknnnnnnnnnnnnnnkkk',
        '...kkkppppppppkkkko.',
        '.....kpppppppppk.o..',
        '......kkkkkkkkk..o..',
        '................kok.',
        '................kbk.']),
    dict(key='mago', es='Sombrero de mago', en='Wizard hat', price=0, streak=60, kind='head', sink=2, art=[
        '......k......',
        '.....kmk.....',
        '.....kmk.....',
        '....kmmok....',
        '....kmmmk....',
        '...kmommmk...',
        '...kmmmmmk...',
        '..kmmmmmomk..',
        '..kmmmmmmmk..',
        'kkkkkkkkkkkkk',
        'kmmmmmmmmmmmk',
        'kkkkkkkkkkkkk']),
    dict(key='corona', es='Corona', en='Crown', price=0, streak=100, kind='head', sink=2, art=[
        'k.....k.....k',
        'kok..kok..kok',
        'koookoookoook',
        'kooaoomoooaok',
        'kbbbbbbbbbbbk',
        'kkkkkkkkkkkkk']),
]

# Beds: a back drawn behind the lying cat and a front over it. Row 0 is the window's
# top edge; x from the left of the cat's picture.
def bed_box():
    back = ['..' + 'k' * 40 + '..', '.k' + 'h' * 40 + 'k.'] + ['k' + 'h' * 42 + 'k'] * 6
    front = ['k' * 44, 'k' + 'y' * 42 + 'k', 'k' + 'y' * 17 + 'h' * 8 + 'y' * 17 + 'k', 'k' + 'y' * 42 + 'k', 'k' + 'y' * 42 + 'k', 'k' * 44]
    return sprite(back), (1, -6), sprite(front), (1, 1)
def bed_cushion():
    back = ['...' + 'k' * 40 + '...', '.kk' + 'a' * 40 + 'kk.', 'k' + 'a' * 44 + 'k', 'k' + 'a' * 44 + 'k',
            'k' + 'a' * 44 + 'k', 'kd' + 'a' * 42 + 'dk', '.kd' + 'd' * 40 + 'dk.', '..' + 'k' * 42 + '..']
    return sprite(back), (0, -2), None, None
def bed_basket():
    back = ['k' + 'q' * 42 + 'k'] * 5
    weave = ['k' + ''.join('g' if (x // 3 + y // 2) % 2 else 'y' for x in range(42)) + 'k' for y in range(5)]
    front = ['k' * 44, 'k' + 'y' * 42 + 'k', 'k' + 'h' * 42 + 'k'] + weave + ['.' + 'k' * 42 + '.']
    return sprite(back), (1, -4), sprite(front), (1, 1)
def bed_blanket():
    rows = ['..' + 'k' * 42 + '..', '.k' + 'C' * 42 + 'k.']
    for y in range(4): rows.append('k' + ''.join('D' if (x + y) % 6 < 3 else 'C' for x in range(44)) + 'k')
    rows += ['.k' + 'D' * 42 + 'k.', '..' + 'k' * 42 + '..']
    return sprite(rows), (0, -2), None, None

BEDS = [
    dict(key='caja', es='Caja', en='Box', price=200, make=bed_box),
    dict(key='cojin', es='Cojín', en='Cushion', price=260, make=bed_cushion),
    dict(key='canasta', es='Canasta', en='Basket', price=320, make=bed_basket),
    dict(key='cobija', es='Cobijita', en='Blanket', price=240, make=bed_blanket),
]

# ---- the cats' pictures ---------------------------------------------------------------------
WHO = ['misifus', 'triki', 'dami', 'luna', 'higgs', 'molly', 'felix', 'pulga', 'panpan', 'biscuit']
EMO = ['neutral', 'molesto', 'contento', 'sueno', 'sorpresa']
SEATED = {'reposo', 'sorpresa'}
meta = json.load(open(os.path.join(ART, 'meta.json')))

def sit_pic(who, emo):
    f = f'{who}_sentado_{emo}.png' if who != 'luna' else f'luna_sentada_{emo}.png'
    return Image.open(os.path.join(ART, f)).convert('RGBA')
def anim_frames(who, anim):
    key = f'{who}_{anim}' if not (who == 'luna' and anim == 'sorpresa') else 'luna_menear'
    m = meta[key]; im = Image.open(os.path.join(ART, key + '.png')).convert('RGBA')
    return [im.crop((k * m['w'], 0, k * m['w'] + m['w'], m['h'])) for k in range(m['n'])], m['ay']
def pose_pic(who, kind, k=0):
    """kind: 'sit_<emotion>' (the sitting pictures of the app) or an animation."""
    if kind.startswith('sit_'): return sit_pic(who, kind[4:]), None
    fr, ay = anim_frames(who, kind)
    return fr[min(k, len(fr) - 1)], ay

MARKS = {}
def marks_for(who, kind, k=0):
    # The eight cats share their shapes, so their marks are Misifus's; Luna has her own.
    base = 'luna' if who == 'luna' else 'misifus'
    if kind.startswith('sit_'): k = 0
    else: k = min(k, len(anim_frames(base, kind)[0]) - 1)
    key = (base, kind, k)
    if key not in MARKS:
        im, _ = pose_pic(base, kind, k)
        MARKS[key] = marks(im, base == 'luna', kind.startswith('sit_') or kind in SEATED)
    return MARKS[key]

PAD = 10      # room around a picture for hats that go above it
def dressed(im, m, a):
    out = Image.new('RGBA', (im.width + 2 * PAD, im.height + 2 * PAD), (0, 0, 0, 0))
    out.alpha_composite(im, (PAD, PAD))
    if a is None or m is None or (m['dog'] and a.get('luna') == 'no'): return out
    rows = a['art']
    if not m['seated']:
        if a.get('lie') == 'no': return out
        if a.get('lie'): rows = a['lie']
    pic = sprite(rows)
    if m['alpha'] < 255: pic.putalpha(pic.getchannel('A').point(lambda v: v * m['alpha'] // 255))
    x, y = place(a, m, pic.width, pic.height)
    out.alpha_composite(pic, (PAD + x, PAD + y))
    return out

def on_bed(im, ay, bed):
    back, bp, front, fp = bed['make']()
    out = Image.new('RGBA', (im.width + 2 * PAD, im.height + 2 * PAD), (0, 0, 0, 0))
    out.alpha_composite(back, (PAD + bp[0], PAD + ay + bp[1]))
    out.alpha_composite(im, (PAD, PAD))
    if front: out.alpha_composite(front, (PAD + fp[0], PAD + ay + fp[1]))
    return out

# ---- writing the art for tools/sprites.py ----------------------------------------------------
def art():
    out = {'acc': [], 'beds': []}
    for a in ACC:
        sprite(a['art']).save(os.path.join(ART, f'acc_{a["key"]}.png'))
        if isinstance(a.get('lie'), list): sprite(a['lie']).save(os.path.join(ART, f'acc_{a["key"]}_acostado.png'))
        e = {k: a.get(k, d) for k, d in [('key', ''), ('es', ''), ('en', ''), ('price', 0), ('streak', 0), ('kind', ''),
                                          ('sink', 2), ('dx', 0), ('dy', 0), ('row', 2)]}
        e['lie_dy'] = a.get('lie_dy', e['dy'])
        e['lie'] = 'no' if a.get('lie') == 'no' else 'own' if a.get('lie') else 'same'
        e['luna'] = a.get('luna') != 'no'
        out['acc'].append(e)
    for b in BEDS:
        back, bp, front, fp = b['make']()
        back.save(os.path.join(ART, f'cama_{b["key"]}_atras.png'))
        e = {'key': b['key'], 'es': b['es'], 'en': b['en'], 'price': b['price'], 'bx': bp[0], 'by': bp[1]}
        if front:
            front.save(os.path.join(ART, f'cama_{b["key"]}_frente.png')); e.update(fx=fp[0], fy=fp[1])
        out['beds'].append(e)
    json.dump(out, open(os.path.join(ART, 'accesorios.json'), 'w'), indent=1, ensure_ascii=False)
    print(len(out['acc']), 'accessories,', len(out['beds']), 'beds')

# ---- pictures for judging them ---------------------------------------------------------------
POSES = [('sit_neutral', 0), ('sit_molesto', 0), ('sit_contento', 0), ('sit_sueno', 0), ('sit_sorpresa', 0), ('reposo', 0), ('reposo', 9),
         ('sorpresa', 2), ('sorpresa', 4), ('llegar', 5), ('llegar', 7), ('echado', 0), ('echado', 2), ('molesto', 3),
         ('dormido', 0), ('irse', 0), ('irse', 4)]

def big(pic, S): return pic.resize((pic.width * S, pic.height * S), Image.NEAREST)

def prueba(outdir):
    os.makedirs(outdir, exist_ok=True)
    S = 4
    for a in ACC:
        cw, ch = (60 + 2 * PAD) * S, (76 + 2 * PAD) * S
        sheet = Image.new('RGB', (9 * cw, 4 * ch), RGB['papel'])
        for i, (kind, k) in enumerate(POSES * 2):
            who = 'misifus' if i < len(POSES) else 'luna'
            im, _ = pose_pic(who, kind, k)
            p = big(dressed(im, marks_for(who, kind, k), a), S)
            sheet.paste(p, ((i % 9) * cw, (i // 9) * ch), p)
        sheet.save(os.path.join(outdir, f'{a["key"]}.png'))

def hoja(out):
    S = 3
    font = ImageFont.truetype(os.path.join(ROOT, 'extension', 'letra.ttf'), 16)
    small = ImageFont.truetype(os.path.join(ROOT, 'extension', 'letra.ttf'), 12)
    ink, muted = RGB['contorno'], RGB['ciruela']
    poses = [('sit_neutral', 0), ('sit_contento', 0), ('echado', 0), ('dormido', 0)]
    sitw, liew = (34 + PAD) * S, (60 + PAD) * S
    rowh = (44 + 2 * PAD) * S
    W = 190 + 2 * (2 * sitw + 2 * liew) + 9 * sitw + 40
    H = 60 + len(ACC) * rowh + 50 + len(BEDS) * (54 + 2 * PAD) * S
    sheet = Image.new('RGB', (W, H), RGB['papel'])
    d = ImageDraw.Draw(sheet)
    d.text((16, 14), 'Not Meow 0.3 · accesorios puestos (borrador 2)', font=font, fill=ink)
    d.text((190, 36), 'Misifus sentado y acostado', font=small, fill=muted)
    d.text((190 + 2 * sitw + 2 * liew, 36), 'Luna', font=small, fill=muted)
    d.text((190 + 2 * (2 * sitw + 2 * liew), 36), 'Los nueve', font=small, fill=muted)
    y = 56
    for a in ACC:
        d.text((16, y + 20), a['es'], font=font, fill=ink)
        tag = f'racha de {a["streak"]} días' if a.get('streak') else f'{a["price"]} croquetas'
        d.text((16, y + 40), tag, font=small, fill=RGB['acento'] if a.get('streak') else muted)
        note = []
        if isinstance(a.get('lie'), list): note.append('otra versión acostado')
        if a.get('luna') == 'no': note.append('Luna: su paliacate')
        for i, t in enumerate(note): d.text((16, y + 56 + 14 * i), t, font=small, fill=muted)
        x = 190
        for who in ['misifus', 'luna']:
            for kind, k in poses:
                im, _ = pose_pic(who, kind, k)
                p = big(dressed(im, marks_for(who, kind, k), a), S)
                sit = kind.startswith('sit_')
                sheet.paste(p, (x, y + (rowh - p.height) // 2 if sit else y), p)
                x += sitw if sit else liew
        for who in WHO:
            p = big(dressed(sit_pic(who, 'neutral'), marks_for(who, 'sit_neutral'), a), S)
            sheet.paste(p, (x, y + (rowh - p.height) // 2), p); x += sitw
        y += rowh
    d.text((16, y + 14), 'Camitas', font=font, fill=ink); y += 40
    for b in BEDS:
        d.text((16, y + 30), b['es'], font=font, fill=ink)
        d.text((16, y + 50), f'{b["price"]} croquetas', font=small, fill=muted)
        x = 190
        for who, anim in [('misifus', 'echado'), ('misifus', 'dormido'), ('triki', 'molesto'), ('panpan', 'echado'), ('luna', 'echado')]:
            fr, ay = anim_frames(who, anim)
            p = big(on_bed(fr[0 if anim != 'molesto' else 3], ay, b), S)
            sheet.paste(p, (x, y + (34 - ay) * S), p); x += p.width + 8
        y += (54 + 2 * PAD) * S
    sheet.save(out)
    print(out, sheet.size)

if __name__ == '__main__':
    if sys.argv[1:2] == ['--art']: art()
    elif sys.argv[1:2] == ['--prueba']: prueba(sys.argv[2])
    elif sys.argv[1:2] == ['--hoja']: hoja(sys.argv[2])
    else: print(__doc__)
