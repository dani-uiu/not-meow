# Where the head is on each picture of a cat or of Luna, so accessories can sit on
# it: the face's centre (twice, for half pixels), the top of the head over the
# centre, the eye row, the ear tips, the neck row, the head's half width, whether
# the pose is sitting, and how opaque the picture is (the cat fades as it leaves).
import os, sys
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paleta import RGB
NAME = {v: k for k, v in RGB.items()}
EYES = {'menta', 'hoja', 'oro', 'ambar', 'mar', 'cielo', 'naranja'}

def marks(im, dog=False, seated=True):
    im = im.convert('RGBA'); w, h = im.size
    raw = [[im.getpixel((x, y)) for x in range(w)] for y in range(h)]
    alpha = max((p[3] for row in raw for p in row), default=0)
    if not alpha: return None
    # a fading picture: compare colours as they would be at full strength
    px = [[None if p[3] == 0 else NAME.get(p[:3], '?') for p in row] for row in raw]
    body = lambda x, y: 0 <= x < w and 0 <= y < h and px[y][x] not in (None, 'blanco')
    pts = lambda names: [(x, y) for y in range(h) for x in range(w) if px[y][x] in names]
    if not dog:
        nose = pts({'nariz'})
        if not nose: return None
        ny = min(y for x, y in nose); nx2 = round(sum(x for x, y in nose) * 2 / len(nose))
        eyes = [p for p in pts(EYES) if ny - 6 <= p[1] < ny]
        eye = min(y for x, y in eyes) + 1 if eyes else ny - 3
        neck = ny + 4
    else:
        # Luna: her muzzle (tan) gives the centre; the bandana the neck when it shows
        muzzle = pts({'leonado'})
        if not muzzle: return None
        mt = min(y for x, y in muzzle)
        xs = [x for x, y in muzzle if y <= mt + 1]; nx2 = min(xs) + max(xs)
        eyes = [p for p in pts({'canela'}) if p[1] < mt]
        eye = min(y for x, y in eyes) + 1 if eyes else mt - 4
        band = pts({'acento'})
        neck = min(y for x, y in band) if band else mt + 6
    nx = nx2 // 2
    top = next((y for y in range(h) if body(nx, y)), 0)
    if dog: eye = top + 11     # her squinting eyes sit lower; glasses go where her eyes are when open
    left = next((x for x in range(w) if body(x, eye)), nx); hw = nx - left
    def tip(xs):      # the ears are inside the head's width and not far above its top (a z is not an ear)
        for y in range(max(0, top - 6), eye):
            for x in xs:
                if body(x, y): return x, y
        return -1, -1
    lx, ly = tip(range(max(0, nx - hw), nx))
    rx, ry = tip(range(min(w - 1, nx + hw), nx, -1))
    return dict(nx2=nx2, top=top, eye=eye, neck=neck, lx=lx, ly=ly, rx=rx, ry=ry, hw=hw, seated=seated, dog=dog, alpha=alpha)

# Where an accessory of size (w, h) goes on a picture with these marks. The same
# sums are in spr_draw_dressed (tools/sprites.py writes it).
def place(a, m, w, h):
    k = a['kind']
    if k == 'head': return (m['nx2'] + 1 - w) // 2, m['top'] - h + a.get('sink', 2)
    if k == 'ear_l': return m['lx'] + a.get('dx', 0), m['ly'] + a.get('dy', 0)
    if k == 'ear_r': return m['rx'] + a.get('dx', 0), m['ry'] + a.get('dy', 0)
    if k == 'eyes': return (m['nx2'] + 1 - w) // 2, m['eye'] - a.get('row', 2)
    if k == 'neck': return (m['nx2'] + 1 - w) // 2, m['neck'] + (a.get('dy', 0) if m['seated'] else a.get('lie_dy', a.get('dy', 0)))
    raise ValueError(k)
