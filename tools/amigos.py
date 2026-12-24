# Felix, Pulga y Pan-Pan desde los cuadros de Misifus, solo con la paleta.
# Run: python3 tools/amigos.py art/plantilla art
import sys, json, glob, os
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paleta import PALETA
P = {n.lower(): tuple(int(h[i:i+2], 16) for i in (0, 2, 4)) for n, h in PALETA}
ROLE = {'9A8E7C':'b','524842':'s','F3ECDF':'w','F2A4A4':'e','34283A':'D','7A6870':'z',
        '86BA68':'g','5C8A5C':'G','E8808E':'n','B8B1BD':'p','FFFDF8':'h','543A42':'O'}
GATOS = {
 # gris azul, sin blanco, ojos verde amarillo
 'felix':  dict(b='azulgris', s='azulgris', w='azulgris', p='acero', e='niebla', n='acero', g='oro', G='ambar',
                O='contorno', D='sombra', blaze=None),
 # gris con hocico, pecho y patas blancas; mancha blanca que sube entre los ojos
 'pulga':  dict(b='azulgris', s='azulgris', w='nata', p='niebla', e='oreja', n='nariz', g='menta', G='hoja',
                O='contorno', D='sombra', blaze='ancha'),
 # esmoquin: negro con hocico, pecho y patas blancas, nariz rosa
 'panpan': dict(b='pizarra', s='pizarra', w='nata', p='niebla', e='acero', n='nariz', g='oro', G='ambar',
                O='noche', D='noche', blaze='ancha'),
}
def cuadro(fr, c):
    a = np.array(fr.convert('RGBA'))
    H, W = a.shape[:2]
    role = np.full((H, W), '', dtype=object)
    for y in range(H):
        for x in range(W):
            if a[y, x, 3]: role[y, x] = ROLE.get('%02X%02X%02X' % tuple(a[y, x, :3]), '?')
    assert not (role == '?').any(), 'color raro'
    out = a.copy()
    for r in 'bswpengGOD':  # el alfa se queda (cuadros que se desvanecen)
        out[role == r, :3] = P[c[r]]
    # mancha blanca entre los ojos, anclada en la nariz
    ny, nx = np.nonzero(role == 'n')
    if c['blaze'] and len(ny):
        cy, cx = ny.min(), nx.mean()
        ys, xs = np.mgrid[0:H, 0:W]
        if c['blaze'] == 'ancha':   # V invertida: angosta arriba, ancha abajo
            m = (ys < cy) & (ys >= cy - 3) & (abs(xs - cx) <= 0.6 + 0.9 * (3 - (cy - ys)) * 0.7)
        else:
            m = (ys < cy) & (ys >= cy - 2) & (abs(xs - cx) <= 0.6)
        m &= np.isin(role, ['b', 's'])
        out[m, :3] = P[c['w']]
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
                out.paste(cuadro(im.crop((i*w, 0, (i+1)*w, im.height)), c), (i*w, 0))
            out.save(os.path.join(dst, f'{g}_{name}.png'))
if __name__ == '__main__': main(sys.argv[1], sys.argv[2])
