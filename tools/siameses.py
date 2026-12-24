# Hace a Higgs (siamés punta roja) y Molly (siamés foca) desde los cuadros de Misifus.
# Run: python3 tools/siameses.py art/plantilla art
import sys, json, glob, os
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paleta import PALETA
P = {n.lower(): tuple(int(h[i:i+2], 16) for i in (0, 2, 4)) for n, h in PALETA}
ROLE = {'9A8E7C':'b','524842':'s','F3ECDF':'w','F2A4A4':'e','34283A':'D','7A6870':'z',
        '86BA68':'g','5C8A5C':'G','E8808E':'n','B8B1BD':'p','FFFDF8':'h','543A42':'O'}
GATOS = {
 'higgs': dict(b='nata', s='papel', w='blanco', p='hueso', e='oreja', n='nariz', g='cielo', G='mar',
               pt='durazno', ps='naranja', pp='crema', mid='vainilla', pe='durazno', midw='nata'),
 'molly': dict(b='hueso', s='niebla', w='papel', p='niebla', e='canela', n='sombra', g='cielo', G='mar',
               pt='corteza', ps='sombra', pp='corteza', mid='tabby', pe='corteza', midw='arena', rasgos='noche'),
}
def dilate(m, r=1):
    o = m.copy()
    for _ in range(r):
        n = o.copy()
        n[1:] |= o[:-1]; n[:-1] |= o[1:]; n[:, 1:] |= o[:, :-1]; n[:, :-1] |= o[:, 1:]
        o = n
    return o
def small_out(m, k):
    H, W = m.shape; seen = np.zeros_like(m); out = m.copy()
    for y in range(H):
        for x in range(W):
            if m[y, x] and not seen[y, x]:
                st = [(y, x)]; comp = []; seen[y, x] = True
                while st:
                    cy, cx = st.pop(); comp.append((cy, cx))
                    for dy, dx in ((1,0),(-1,0),(0,1),(0,-1)):
                        ny, nx = cy+dy, cx+dx
                        if 0 <= ny < H and 0 <= nx < W and m[ny, nx] and not seen[ny, nx]:
                            seen[ny, nx] = True; st.append((ny, nx))
                if len(comp) < k:
                    for cy, cx in comp: out[cy, cx] = False
    return out
def erode(m, r=1): return ~dilate(~m, r)
def disc_open(m, r):
    # apertura con disco de radio r (aprox. euclídea)
    H, W = m.shape
    ys, xs = np.mgrid[-r:r+1, -r:r+1]; k = (xs**2 + ys**2) <= r*r + 0.5
    off = [(dy, dx) for dy, dx in zip(ys[k], xs[k])]
    pad = np.pad(m, r)
    er = np.ones_like(m)
    for dy, dx in off: er &= pad[r+dy:r+dy+H, r+dx:r+dx+W]
    padE = np.pad(er, r); op = np.zeros_like(m)
    for dy, dx in off: op |= padE[r+dy:r+dy+H, r+dx:r+dx+W]
    return op
def cuadro(fr, c, sentado):
    a = np.array(fr.convert('RGBA'))
    H, W = a.shape[:2]
    role = np.full((H, W), '', dtype=object)
    for y in range(H):
        for x in range(W):
            if a[y, x, 3]: role[y, x] = ROLE.get('%02X%02X%02X' % tuple(a[y, x, :3]), '?')
    assert not (role == '?').any(), 'color raro'
    fur = np.isin(role, ['b', 's', 'w', 'p', 'e'])
    solid = np.isin(role, ['b', 's', 'w', 'p', 'e', 'O', 'D', 'g', 'G', 'n', 'z']) | ((role == 'h') & (a[:, :, 3] == a[:, :, 3].max()))
    solid &= role != 'z'
    if not fur.any(): return fr
    # cara: ancla en la nariz (o en los ojos)
    ny, nx = np.nonzero(role == 'n')
    eyes = np.isin(role, ['g', 'G'])
    face = np.zeros((H, W), bool)
    ys, xs = np.mgrid[0:H, 0:W]
    if len(ny):
        cy, cx = ny.mean() - 1.5, nx.mean()
        face = ((xs - cx) / 6.6) ** 2 + ((ys - cy) / 4.3) ** 2 <= 1
    # orejas: pelaje cerca del rosa de la oreja
    ear = dilate(role == 'e', 2) & fur
    if len(ny): ear &= ys < ny.mean() - 3
    # cola y patas: lo delgado que la apertura no cubre
    torso = disc_open(solid, 3)
    thin = solid & ~torso & ~dilate(face, 1)
    if len(ny): thin &= ~(ys < ny.mean() - 3)          # nada de la cabeza alta
    thin = small_out(thin & fur & (role != 'w'), 5)
    # patas: filas de abajo del cuerpo
    bot = np.nonzero(solid.any(1))[0].max()
    paws = (role == 'w') & (ys >= bot - 3) | (role == 'p')
    if len(ny) and not sentado: paws &= abs(xs - nx.mean()) <= 9
    if sentado: paws |= fur & (ys >= bot - 4) & ~dilate(np.isin(role, ['s']), 0) & (role != 'b') | (fur & (ys >= bot - 2))
    pts = (face | ear | thin | paws) & fur
    # transición de un pixel alrededor de las puntas
    mid = dilate(pts, 1) & fur & ~pts
    out = a.copy()
    def put(mask, name):
        out[mask, :3] = P[name]
    for r, k in (('b', 'b'), ('s', 's'), ('w', 'w'), ('p', 'p'), ('e', 'e'), ('n', 'n'), ('g', 'g'), ('G', 'G')):
        put(role == r, c[k])
    put(mid & np.isin(role, ['b', 's', 'p']), c['mid'])
    put(mid & (role == 'w'), c['midw'])
    put(pts & (role == 'b'), c['pt'])
    put(pts & (role == 's'), c['ps'])
    put(pts & (role == 'w'), c['pp'])
    put(pts & (role == 'p'), c['ps'])
    put(role == 'e', c['e'])
    if 'rasgos' in c: put(face & np.isin(role, ['O', 'D']) & erode(solid, 1), c['rasgos'])
    return Image.fromarray(out)
def main(src, dst):
    meta = json.load(open(os.path.join(src, 'meta.json') if os.path.exists(os.path.join(src, 'meta.json')) else os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'art', 'meta.json')))
    os.makedirs(dst, exist_ok=True)
    for f in sorted(glob.glob(os.path.join(src, 'misifus_*.png'))):
        name = os.path.basename(f)[8:-4]
        im = Image.open(f).convert('RGBA')
        key = 'misifus_' + name
        w = meta[key]['w'] if key in meta else im.width
        n = im.width // w
        for g, c in GATOS.items():
            out = Image.new('RGBA', im.size)
            for i in range(n):
                fr = im.crop((i*w, 0, (i+1)*w, im.height))
                sentado = name.startswith('sentado') or name in ('reposo', 'sorpresa')
                out.paste(cuadro(fr, c, sentado), (i*w, 0))
            out.save(os.path.join(dst, f'{g}_{name}.png'))
if __name__ == '__main__': main(sys.argv[1], sys.argv[2])
