# The Not Meow palette: 32 colours, approved Dec 17, 2026. Every sprite and
# every colour of the interface comes from here.
#   python3 tools/paleta.py           checks that art/ uses only these
#   python3 tools/paleta.py --aplicar moves every colour to its nearest one
#                                     (in OKLab), keeping the transparency
#   python3 tools/paleta.py --gpl     writes art/not-meow.gpl for GIMP/Aseprite
import glob, math, os, sys
PALETA = [
    # Tintas
    ('noche', '1F1A24'),       # gato negro: contorno y rayas; QR
    ('sombra', '34283A'),      # pupila, boca, sombra más honda
    ('contorno', '543A42'),    # contorno de todos los sprites; texto (INK)
    ('ciruela', '7A6870'),     # texto apagado; almohadilla oscura
    # Grises fríos
    ('pizarra', '3D3C4A'),     # gato negro: pelo; Luna oscuro
    ('acero', '5F606C'),       # gris azul oscuro; Luna
    ('azulgris', '8B8E9E'),    # gato azul (ruso); atigrado plateado
    ('niebla', 'B8B1BD'),      # sombra de patas; plateado; lila; barba de Luna
    # Cafés
    ('corteza', '524842'),     # rayas de atigrado café; puntas foca
    ('tabby', '837365'),       # atigrado café oscuro (Triki)
    ('arena', '9A8E7C'),       # atigrado café (Misifus)
    ('canela', '7E5440'),      # chocolate y canela
    ('leonado', 'D2AE8E'),     # leonado; hocico de Luna; patas de gato crema
    # Naranjas y cremas
    ('ladrillo', 'C46C36'),    # rayas de naranja; nariz ladrillo
    ('naranja', 'E69046'),     # naranja (Triki); ojo cobre
    ('durazno', 'EEA862'),     # naranja claro (Dami)
    ('crema', 'F5C993'),       # gato crema; panza naranja
    ('vainilla', 'FCE4C2'),    # crema claro; siamés cuerpo
    # Blancos y papel
    ('hueso', 'E0D5C5'),       # sombra de blanco; bandas, puntos y sombras de la interfaz
    ('papel', 'F3ECDF'),       # PAPER; panza clara
    ('nata', 'FBF6EA'),        # CREAM; gato blanco
    ('blanco', 'FFFDF8'),      # brillo de ojo; campos; halo
    # Rosas y rojos
    ('nariz', 'E8808E'),       # nariz rosa
    ('oreja', 'F2A4A4'),       # oreja por dentro; chapetas
    ('acento', 'DC6250'),      # botón principal; paliacate de Luna
    ('peligro', 'A8433A'),     # botón de peligro
    # Ojos
    ('hoja', '5C8A5C'),        # GOOD; sombra de ojo verde
    ('menta', '86BA68'),       # ojo verde
    ('ambar', 'B39C4E'),       # sombra de ojo amarillo
    ('oro', 'E6D260'),         # ojo amarillo; ícono
    ('mar', '6890CC'),         # ojo azul oscuro; ícono
    ('cielo', 'A8C8EE'),       # ojo azul claro
]
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RGB = {n: tuple(int(h[i:i + 2], 16) for i in (0, 2, 4)) for n, h in PALETA}
SET = set(RGB.values())

def _lin(c):
    c /= 255
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4

def oklab(rgb):
    r, g, b = (_lin(v) for v in rgb)
    l = 0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b
    m = 0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b
    s = 0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b
    l, m, s = (math.copysign(abs(v) ** (1 / 3), v) for v in (l, m, s))
    return (0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s,
            1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
            0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s)

_LAB = {v: oklab(v) for v in SET}
_near = {}
def nearest(rgb):
    if rgb not in _near:
        lab = oklab(rgb)
        _near[rgb] = min(SET, key=lambda v: math.dist(lab, _LAB[v]))
    return _near[rgb]

def remap(im):
    im = im.convert('RGBA')
    px = [(0, 0, 0, 0) if p[3] == 0 else (*nearest(p[:3]), p[3]) for p in im.get_flattened_data()]
    out = im.copy(); out.putdata(px); return out

def files():
    # The tray icons (icon_barra_*) stay in the system's own near-black and
    # near-white: Windows expects that, and the Mac only reads their shape.
    return sorted(f for f in glob.glob(os.path.join(ROOT, 'art', '*.png'))
                  if not os.path.basename(f).startswith('icon_barra_'))

def outside(im):
    return {p[:3] for p in im.convert('RGBA').get_flattened_data() if p[3] and p[:3] not in SET}

if __name__ == '__main__':
    from PIL import Image
    if '--gpl' in sys.argv:
        with open(os.path.join(ROOT, 'art', 'not-meow.gpl'), 'w') as f:
            f.write('GIMP Palette\nName: Not Meow\nColumns: 8\n#\n')
            for n, (r, g, b) in RGB.items(): f.write(f'{r:3d} {g:3d} {b:3d}\t{n}\n')
    elif '--aplicar' in sys.argv:
        for f in files():
            remap(Image.open(f)).save(f)
        print('aplicada a', len(files()), 'imágenes')
    else:
        bad = {os.path.relpath(f, ROOT): len(outside(Image.open(f))) for f in files()}
        bad = {k: v for k, v in bad.items() if v}
        for k, v in bad.items(): print(f'{k}: {v} colores fuera de la paleta')
        sys.exit(1 if bad else 0)
