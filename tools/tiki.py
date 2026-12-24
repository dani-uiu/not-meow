# Tiki (antes Triki; su clave interna y sus archivos siguen siendo 'triki' para no romper lo guardado): calicó atigrada con mucho blanco, desde los cuadros de Misifus, solo con la paleta.
# Patrón tomado de sus fotos, sin espejo:
#  - Cara: su lado derecho (izquierdo de quien mira) naranja alrededor del ojo, la mejilla y la oreja;
#    su lado izquierdo atigrado gris café con rayas, y el blanco del hocico sube más bajo ese ojo.
#    Frente atigrada con rayas; raya blanca angosta que sube de la nariz, un poco cargada a la derecha de quien mira.
#  - Cuerpo: hocico, pecho, panza y patas blancas; lomo atigrado con manchas naranjas (hombro de un lado,
#    cadera del otro), y las manchas naranjas también llevan rayas.
#  - Un puntito naranja en los bigotes, junto a la nariz del lado atigrado.
#  - Cola atigrada con anillos, sin naranja.
# Run: python3 tools/tiki.py art/plantilla art
import sys, json, glob, os
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from paleta import PALETA
from siameses import ROLE, dilate, disc_open, small_out
P = {n.lower(): tuple(int(h[i:i+2], 16) for i in (0, 2, 4)) for n, h in PALETA}
C = dict(b='tabby', s='corteza', w='nata', p='niebla', e='oreja', n='nariz', g='oro', G='ambar',
         O='contorno', D='sombra', z='ciruela',
         na='naranja', ns='ladrillo')

def cuadro(fr):
    a = np.array(fr.convert('RGBA'))
    H, W = a.shape[:2]
    role = np.full((H, W), '', dtype=object)
    for y in range(H):
        for x in range(W):
            if a[y, x, 3]: role[y, x] = ROLE.get('%02X%02X%02X' % tuple(a[y, x, :3]), '?')
    assert not (role == '?').any(), 'color raro'
    fur = np.isin(role, ['b', 's', 'w', 'p', 'e'])
    if not fur.any(): return fr
    solid = np.isin(role, ['b', 's', 'w', 'p', 'e', 'O', 'D', 'g', 'G', 'n', 'z']) | ((role == 'h') & (a[:, :, 3] == a[:, :, 3].max()))
    ys, xs = np.mgrid[0:H, 0:W]
    out = a.copy()
    def put(m, name): out[m, :3] = P[name]
    for r in 'bswpengGODz': put(role == r, C[r])
    ny, nx = np.nonzero(role == 'n')
    if not len(ny): return Image.fromarray(out)
    cy, cx = ny.min(), nx.mean()
    bs = np.isin(role, ['b', 's'])        # pelo de color (base y rayas)
    stripe = role == 's'
    def orange(m):
        m = m & bs
        put(m & ~stripe, C['na']); put(m & stripe, C['ns'])
    def white(m): put(m & bs, C['w'])
    cols = np.nonzero(solid.any(0))[0]
    lying = cols.max() - cols.min() > 40
    head = (xs <= cx + 12.5) & (xs >= cx - 13.5) & (ys <= cy + 3)
    left, right = xs < cx, xs > cx

    # ---- cola: lo delgado lejos de la cara, se queda atigrada ----
    torso = disc_open(solid, 3)
    face = ((xs - cx) / 8) ** 2 + ((ys - cy + 2) / 6) ** 2 <= 1
    thin = solid & ~torso & ~dilate(face, 1) & ~(ys < cy - 3)
    bot = np.nonzero(solid.any(1))[0].max()
    thin &= ~(ys >= bot - 2)
    tail = dilate(small_out(thin & fur & (role != 'w'), 5), 1)

    # ---- cara ----
    # lado izquierdo de quien mira: naranja desde la oreja, alrededor del ojo y por la mejilla.
    # Junto al centro el borde baja escalonado, así la frente se queda atigrada con sus rayas.
    lim = np.where(ys <= cy - 9, cx - 8.5, np.where(ys <= cy - 7, cx - 6.5, np.where(ys <= cy - 5, cx - 2.5, cx - 1.0)))
    fo = head & left & (xs <= lim) & (ys >= cy - 13) & (ys <= cy + 1)
    # un mechón atigrado que entra a lo naranja arriba del ojo (en la foto no es naranja liso)
    orange(fo)
    put(fo & (ys == cy - 6) & (xs >= cx - 7.5) & (xs <= cx - 5.5), C['ns'])
    put(fo & (ys == cy - 10) & (xs >= cx - 10.5) & (xs <= cx - 9.5), C['ns'])
    # raya blanca angosta que sube de la nariz, cargada a la derecha de quien mira
    white(head & (ys >= cy - 4) & (ys <= cy - 1) & (abs(xs - (cx + 0.5)) < 0.6))
    white(head & (ys == cy - 1) & (abs(xs - (cx - 0.5)) < 0.6))
    # barbilla blanca: el blanco del hocico baja hasta el pecho
    white(head & (ys >= cy + 2) & (abs(xs - cx) <= 4.6))
    # del lado atigrado el blanco sube más: bajo el ojo y en la mejilla
    white(head & right & (ys >= cy) & (ys <= cy + 1) & (xs <= cx + 6.5))
    white(head & right & (ys == cy - 1) & (xs >= cx + 2.5) & (xs <= cx + 4.5))
    # rayita de rímel detrás del ojo atigrado
    put(head & right & bs & (ys == cy - 2) & (xs >= cx + 6.5) & (xs <= cx + 8.5), C['s'])

    # puntito naranja en los bigotes, abajo a la derecha de la nariz (lado atigrado, derecha de quien mira)
    okp = np.isin(role, ['w', 'b', 's'])
    spot = head & (ys == cy + 1) & (abs(xs - (cx + 1.5)) < 0.6) & okp
    if not spot.any():   # cuando sonríe la comisura ocupa ese pixel: va uno a la derecha
        spot = head & (ys == cy + 1) & (abs(xs - (cx + 2.5)) < 0.6) & okp
    put(spot, 'durazno')

    body = fur & ~head & ~tail & ~(ys < cy - 13)
    if not lying:
        # ---- sentada, de frente ----
        # mancha naranja en el hombro de su lado derecho (izquierda de quien mira), arriba
        sh = ((xs - (cx - 8.5)) / 3.6) ** 2 + ((ys - (cy + 7)) / 2.6) ** 2 <= 1
        sh |= (ys == cy + 4) & (xs >= cx - 9.5) & (xs <= cx - 6.5)
        orange(body & sh)
        # mancha naranja abajo en la cadera de su lado izquierdo (derecha de quien mira)
        hp = ((xs - (cx + 8)) / 2.6) ** 2 + ((ys - (cy + 13)) / 3.2) ** 2 <= 1
        hp &= ~((ys == cy + 10) & (xs >= cx + 9.5))
        orange(body & hp)
        # patas delanteras blancas, y el blanco del pecho baja un poco más de un lado
        white(body & (abs(xs - cx) <= 4.6) & (ys >= cy + 10))
        white(body & (xs >= cx - 6.5) & (xs <= cx - 4.5) & (ys >= cy + 13))
    else:
        # ---- echada, de lado (cabeza a la izquierda) ----
        bm = body & (xs > cx + 12.5)
        if bm.any():
            bys, bxs = np.nonzero(bm)
            x0, x1, y0, y1 = bxs.min(), bxs.max(), bys.min(), bys.max()
            bw, bh = x1 - x0 + 1, y1 - y0 + 1
            fx, fy = (xs - x0) / bw, (ys - y0) / bh
            # mancha naranja en el hombro, justo detrás de la cabeza, arriba en el lomo
            A = ((fx - 0.10) / 0.15) ** 2 + ((fy - 0.22) / 0.34) ** 2 <= 1
            A |= ((fx - 0.20) / 0.07) ** 2 + ((fy - 0.10) / 0.16) ** 2 <= 1
            # y otra en la cadera, más chica; se quedan rayas atigradas entre las dos
            B = ((fx - 0.70) / 0.09) ** 2 + ((fy - 0.20) / 0.26) ** 2 <= 1
            B |= ((fx - 0.63) / 0.05) ** 2 + ((fy - 0.40) / 0.10) ** 2 <= 1
            # orilla dispareja, fija respecto al cuerpo para que no tiemble entre cuadros
            rx, ry = xs - x0, ys - y0
            edgeAB = (A | B) & dilate(~(A | B), 1)
            A &= ~(edgeAB & ((rx * 3 + ry * 5) % 7 == 0))
            B &= ~(edgeAB & ((rx * 5 + ry * 3) % 6 == 0))
            orange(bm & (A | B))
            # panza blanca: banda de abajo con la orilla de arriba ondulada
            col_bot = {}
            for x in range(x0, x1 + 1):
                c = np.nonzero(bm[:, x])[0]
                if len(c): col_bot[x] = c.max()
            for x, yb in col_bot.items():
                f = (x - x0) / bw
                if f > 0.9: continue
                th = 2 + (1 if 0.25 < f < 0.55 else 0) + (1 if 0.35 < f < 0.45 else 0)
                white(bm & (xs == x) & (ys > yb - th))
        # entre la cabeza y el cuerpo el pecho es blanco
        white(fur & (xs > cx + 7.5) & (xs <= cx + 13.5) & (ys >= cy + 1) & (ys <= cy + 4))
    return Image.fromarray(out)

def main(src, dst):
    meta = json.load(open(os.path.join(src, 'meta.json') if os.path.exists(os.path.join(src, 'meta.json')) else os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'art', 'meta.json')))
    os.makedirs(dst, exist_ok=True)
    for f in sorted(glob.glob(os.path.join(src, 'misifus_*.png'))):
        name = os.path.basename(f)[8:-4]
        im = Image.open(f).convert('RGBA')
        key = 'misifus_' + name
        w = meta[key]['w'] if key in meta else im.width
        out = Image.new('RGBA', im.size)
        for i in range(im.width // w):
            out.paste(cuadro(im.crop((i*w, 0, (i+1)*w, im.height))), (i*w, 0))
        out.save(os.path.join(dst, f'{sys.argv[3] if len(sys.argv) > 3 else "triki"}_{name}.png'))
if __name__ == '__main__': main(sys.argv[1], sys.argv[2])
