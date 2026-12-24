# Revisión de Misifus y Dami contra sus fotos (Dec 24, 2026).
# Parte de los cuadros actuales de cada uno y usa los roles de los cuadros de Misifus (base) para ubicar
# cara, pecho, patas y cola.
#  Misifus (atigrado café): en las fotos no tiene pecho ni patas blancas; el pecho es atigrado con un collar
#   de rayas y solo la barbilla y la garganta son claras. Rayitas de rímel que salen del rabillo de cada ojo,
#   anillos en las patas y la panza clara cuando está echado.
#  Dami (naranja atigrado): pecho crema con collar de rayas, rímel en los ojos, anillos en las patas
#   y la cola naranja con anillos hasta la punta (no tiene la punta clara).
# Run: python3 tools/revision.py art/plantilla art art
import sys, json, glob, os
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paleta import PALETA
from siameses import ROLE, dilate, disc_open, small_out
P = {n.lower(): tuple(int(h[i:i+2], 16) for i in (0, 2, 4)) for n, h in PALETA}
GATOS = {
    'misifus': dict(b='arena', s='corteza', faint='tabby', throat='hueso', belly='hueso', paw='arena'),
    'dami':    dict(b='durazno', s='ladrillo', faint='crema', chest='vainilla', paw='crema'),
}

def roles(a):
    H, W = a.shape[:2]
    role = np.full((H, W), '', dtype=object)
    for y in range(H):
        for x in range(W):
            if a[y, x, 3]: role[y, x] = ROLE.get('%02X%02X%02X' % tuple(a[y, x, :3]), '?')
    return role

def cuadro(base, cur, who):
    c = GATOS[who]
    a = np.array(base.convert('RGBA')); out = np.array(cur.convert('RGBA')).copy()
    H, W = a.shape[:2]
    role = roles(a)
    fur = np.isin(role, ['b', 's', 'w', 'p', 'e'])
    if not fur.any(): return Image.fromarray(out)
    solid = np.isin(role, ['b', 's', 'w', 'p', 'e', 'O', 'D', 'g', 'G', 'n', 'z']) | ((role == 'h') & (a[:, :, 3] == a[:, :, 3].max()))
    ys, xs = np.mgrid[0:H, 0:W]
    def put(m, name): out[m, :3] = P[name]
    ny, nx = np.nonzero(role == 'n')
    if not len(ny): return Image.fromarray(out)
    cy, cx = ny.min(), nx.mean()
    cols = np.nonzero(solid.any(0))[0]
    lying = cols.max() - cols.min() > 40
    head = (xs <= cx + 12.5) & (xs >= cx - 13.5) & (ys <= cy + 3)
    bot = np.nonzero(solid.any(1))[0].max()
    # cola (lo delgado lejos de la cara)
    torso = disc_open(solid, 3)
    face = ((xs - cx) / 8) ** 2 + ((ys - cy + 2) / 6) ** 2 <= 1
    thin = solid & ~torso & ~dilate(face, 1) & ~(ys < cy - 3) & ~(ys >= bot - 2)
    tail = dilate(small_out(thin & fur & (role != 'w'), 5), 1) & fur
    b = role == 'b'
    w = role == 'w'
    # rímel: rayita que sale del rabillo de cada ojo
    put(head & b & (ys == cy - 2) & (((xs >= cx - 9.5) & (xs <= cx - 6.5)) | ((xs >= cx + 6.5) & (xs <= cx + 9.5))), c['s'])
    body_w = w & ~head & ~tail
    def collar(m):
        # dos collares en V en el pecho, como las rayas del pecho de un atigrado
        for dy in (8, 11):
            v = ((ys == cy + dy) & (abs(xs - cx) >= 1.4) & (abs(xs - cx) <= 3.6)) | ((ys == cy + dy + 1) & (abs(xs - cx) <= 1.0))
            put(m & v, c['faint'])
    paws = body_w & (ys >= bot - 3)
    if who == 'misifus':
        # sin pecho ni patas blancas: atigrado, con la garganta clara justo bajo la barbilla
        put(body_w, c['b'])
        if not lying:
            put(body_w & (((ys == cy + 5) & (abs(xs - cx) <= 2.1)) | ((ys == cy + 6) & (abs(xs - cx) <= 1.1))), c['throat'])
            collar(body_w)
        else:
            # echado: la panza se queda clarita
            put(body_w & (xs > cx + 12.5), c['belly'])
            put(body_w & (xs > cx + 7.5) & (xs <= cx + 12.5) & (ys >= cy + 1), c['throat'])
    else:
        # Dami: collar de rayas crema en el pecho claro
        if not lying:
            collar(body_w & ~paws)
        # cola naranja con anillos hasta la punta
        tb = tail & np.isin(role, ['b', 'w'])
        put(tb, c['b'])
        put(tail & (role == 's'), c['s'])
        if not lying:   # cola esponjada (sorpresa): la punta clara también se vuelve naranja
            light = np.all(out[:, :, :3] == P[c['chest']], 2) & ~head & (abs(xs - cx) > 5.5) & fur
            put(light, c['b'])
    # anillos en las patas delanteras, justo arriba de los dedos
    if not lying:
        ring = fur & ~tail & (ys == bot - 4) & (abs(xs - cx) >= 1.5) & (abs(xs - cx) <= 5.6) & np.isin(role, ['b', 'w'])
        put(ring, c['faint'] if who == 'dami' else 'tabby')
    return Image.fromarray(out)

def main(base_dir, cur_dir, dst):
    meta = json.load(open(os.path.join(base_dir, 'meta.json') if os.path.exists(os.path.join(base_dir, 'meta.json')) else os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'art', 'meta.json')))
    os.makedirs(dst, exist_ok=True)
    for f in sorted(glob.glob(os.path.join(base_dir, 'misifus_*.png'))):
        name = os.path.basename(f)[8:-4]
        base = Image.open(f).convert('RGBA')
        w = meta.get('misifus_' + name, {}).get('w', base.width)
        for who in GATOS:
            cur = Image.open(os.path.join(cur_dir, f'{who}_{name}.png')).convert('RGBA')
            out = Image.new('RGBA', base.size)
            for i in range(base.width // w):
                box = (i * w, 0, (i + 1) * w, base.height)
                out.paste(cuadro(base.crop(box), cur.crop(box), who), (i * w, 0))
            out.save(os.path.join(dst, f'{who}_{name}.png'))
if __name__ == '__main__': main(sys.argv[1], sys.argv[2], sys.argv[3])
