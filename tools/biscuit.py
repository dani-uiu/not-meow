# Biscuit: blanco de pelo semilargo, mancha color arena solo del lado izquierdo (derecho del gato), ojos azules,
# cola esponjada clara. Desde los cuadros de Misifus, solo con la paleta.
# Run: python3 tools/biscuit.py art/plantilla art
import sys, json, glob, os
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paleta import PALETA
from siameses import ROLE, dilate, disc_open, small_out
P = {n.lower(): tuple(int(h[i:i+2], 16) for i in (0, 2, 4)) for n, h in PALETA}
C = dict(b='nata', s='nata', w='blanco', p='hueso', e='oreja', n='nariz', g='cielo', G='mar',
         mask='arena', edge='tabby', soft='hueso', tail='hueso', tails='papel')
def cuadro(fr, sentado):
    a = np.array(fr.convert('RGBA'))
    H, W = a.shape[:2]
    role = np.full((H, W), '', dtype=object)
    for y in range(H):
        for x in range(W):
            if a[y, x, 3]: role[y, x] = ROLE.get('%02X%02X%02X' % tuple(a[y, x, :3]), '?')
    assert not (role == '?').any(), 'color raro'
    fur = np.isin(role, ['b', 's', 'w', 'p', 'e'])
    if not fur.any(): return fr
    solid = np.isin(role, ['b', 's', 'w', 'p', 'e', 'O', 'D', 'g', 'G', 'n']) | ((role == 'h') & (a[:, :, 3] == a[:, :, 3].max()))
    ys, xs = np.mgrid[0:H, 0:W]
    out = a.copy()
    def put(m, name): out[m, :3] = P[name]
    for r in 'bswpengG': put(role == r, C[r])
    ny, nx = np.nonzero(role == 'n')
    if len(ny):
        cy, cx = ny.min(), nx.mean()
        f2 = fur & (role != 'e')
        O = role == 'O'
        left, right = xs < cx, xs > cx
        # Lado izquierdo de quien mira (derecho del gato): mancha desde la oreja,
        # por la frente hasta casi el centro, y alrededor del ojo. El otro ojo queda en blanco.
        lim = np.where(ys <= cy - 8, cx - 1.5, np.where(ys <= cy - 2, cx - 2.5, cx - 4.5))
        patch = f2 & left & (xs <= lim) & (ys >= cy - 10) & (ys <= cy - 1)
        # la mejilla de afuera, más clarita
        cheek = f2 & left & (xs <= cx - 7.5) & (ys >= cy) & (ys <= cy + 1)
        # orejas: la izquierda color arena con orilla oscura; la derecha clara con orilla arena
        ear = dilate(role == 'e', 2) & f2 & (ys < cy - 6)
        earL, earR = ear & left, ear & right & ~patch
        put(patch | earL, C['mask'])
        put(earL & dilate(O, 1), C['edge'])
        put(earR, C['soft'])
        put(earR & dilate(O, 1), C['mask'])
        # orilla de arriba de la mancha, junto al centro: un poco más oscura (la manchita de la foto)
        put(f2 & (ys == cy - 10) & (xs == int(cx - 1.5)), C['edge'])
        put(f2 & (ys == cy - 9) & (xs == int(cx - 0.5)), C['mask'])
        # rayita detrás del ojo derecho, en la orilla de la cabeza
        put(f2 & right & (xs >= cx + 9) & dilate(O, 1) & (ys >= cy - 6) & (ys <= cy - 4), C['mask'])
        # transición suave
        mk = patch | earL
        put((dilate(mk, 1) & f2 & ~mk & ~earR & (ys <= cy - 1) & ~((ys == cy - 9) & (xs == int(cx - 0.5)))) | cheek, C['soft'])
        # melena del pecho: picos suaves bajo la barbilla (pelo semilargo)
        for k in (-3, 0, 3):
            for dy, dx in ((4, k - 1), (4, k + 1), (5, k)):
                m = (ys == cy + dy) & (abs(xs - (cx + dx)) < 0.5) & np.isin(role, ['b', 's', 'w'])
                put(m, C['soft'])
    # cola: lo delgado lejos de la cara
    torso = disc_open(solid, 3)
    face = np.zeros((H, W), bool)
    if len(ny): face = ((xs - nx.mean()) / 8) ** 2 + ((ys - ny.mean() + 2) / 6) ** 2 <= 1
    thin = solid & ~torso & ~dilate(face, 1)
    if len(ny): thin &= ~(ys < ny.mean() - 3)
    bot = np.nonzero(solid.any(1))[0].max()
    thin &= ~(ys >= bot - 2)
    thin = small_out(thin & fur & (role != 'w'), 5)
    put(thin & (role != 's'), C['tail'])
    put(thin & (role == 's'), C['tails'])
    return Image.fromarray(esponjar(out, thin, fur, role, a))

def d4(m):
    o = m.copy(); o[1:] |= m[:-1]; o[:-1] |= m[1:]; o[:, 1:] |= m[:, :-1]; o[:, :-1] |= m[:, 1:]; return o
def d8(m):
    o = d4(m); o[1:, 1:] |= m[:-1, :-1]; o[:-1, :-1] |= m[1:, 1:]; o[1:, :-1] |= m[:-1, 1:]; o[:-1, 1:] |= m[1:, :-1]; return o

def esponjar(out, tail, fur, role, a):
    # Cola esponjada: el contorno de afuera de la cola se vuelve pelo y el contorno
    # sale un pixel; el halo se rehace alrededor.
    if not tail.any(): return out
    A = int(a[:, :, 3].max())
    solid = a[:, :, 3] == A
    body = solid & ~tail & ~(role == 'O') & ~(role == 'h')
    ring = d4(tail) & (role == 'O') & ~d8(body)
    if not ring.any(): return out
    o = out.copy()
    o[ring, :3] = P[C['tail']]
    new_solid = solid | ring
    H, W = solid.shape
    edge = d4(ring) & ~solid
    # no salirse del cuadro
    edge[0, :] = edge[-1, :] = False; edge[:, 0] = edge[:, -1] = False
    o[edge] = P['contorno'] + (A,)
    new_solid |= edge
    halo_old = (a[:, :, 3] > 0) & (a[:, :, 3] < A) & np.all(a[:, :, :3] == P['blanco'], 2)
    halo = d4(new_solid) & ~new_solid
    o[halo_old & ~halo & ~new_solid] = 0
    hz = halo & ~(o[:, :, 3] > 0)
    o[hz] = P['blanco'] + (round(A * 170 / 255),)
    return o
def main(src, dst):
    meta = json.load(open(os.path.join(src, 'meta.json') if os.path.exists(os.path.join(src, 'meta.json')) else os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'art', 'meta.json')))
    os.makedirs(dst, exist_ok=True)
    for f in sorted(glob.glob(os.path.join(src, 'misifus_*.png'))):
        name = os.path.basename(f)[8:-4]
        im = Image.open(f).convert('RGBA')
        key = 'misifus_' + name
        w = meta[key]['w'] if key in meta else im.width
        out = Image.new('RGBA', im.size)
        sentado = name.startswith('sentado') or name in ('reposo', 'sorpresa')
        for i in range(im.width // w):
            out.paste(cuadro(im.crop((i*w, 0, (i+1)*w, im.height)), sentado), (i*w, 0))
        out.save(os.path.join(dst, f'biscuit_{name}.png'))
if __name__ == '__main__': main(sys.argv[1], sys.argv[2])
