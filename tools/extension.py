#!/usr/bin/env python3
"""The browser extension's pictures and packages.

  python3 tools/extension.py              copies the cats and icons from art/ into extension/
  python3 tools/extension.py --zip OUT    also packs extension/ for Chrome into OUT (a .zip)

The cats in the extension are the same pictures as in the app: arriving, lying
down and annoyed, for every cat.
"""
import json, os, shutil, sys, zipfile
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART, EXT = os.path.join(ROOT, 'art'), os.path.join(ROOT, 'extension')
WHO = ['misifus', 'triki', 'dami', 'luna', 'higgs', 'molly']
ANIMS = ['llegar', 'echado', 'molesto']


def pictures():
    meta = json.load(open(os.path.join(ART, 'meta.json')))
    out = {}
    os.makedirs(os.path.join(EXT, 'gatos'), exist_ok=True)
    for w in WHO:
        for a in ANIMS:
            name = f'{w}_{a}'
            shutil.copyfile(os.path.join(ART, name + '.png'), os.path.join(EXT, 'gatos', name + '.png'))
            m = meta[name]
            out[name] = {'w': m['w'], 'h': m['h'], 'n': m['n'], 'ms': m['ms'], 'ay': m['ay']}
    with open(os.path.join(EXT, 'gatos', 'gatos.json'), 'w') as f:
        json.dump(out, f, separators=(',', ':'))
    os.makedirs(os.path.join(EXT, 'iconos'), exist_ok=True)
    small = Image.open(os.path.join(ART, 'icon_app_misifus.png')).convert('RGBA')
    big = Image.open(os.path.join(ART, 'icon_app_misifus_512.png')).convert('RGBA')
    small.save(os.path.join(EXT, 'iconos', 'icono32.png'))
    small.resize((16, 16), Image.NEAREST).save(os.path.join(EXT, 'iconos', 'icono16.png'))
    for s in (48, 128):
        big.resize((s, s), Image.NEAREST).save(os.path.join(EXT, 'iconos', f'icono{s}.png'))


def pack(out):
    with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
        for base, _, files in os.walk(EXT):
            for f in sorted(files):
                p = os.path.join(base, f)
                z.write(p, os.path.join('not-meow-chrome', os.path.relpath(p, EXT)))


if __name__ == '__main__':
    pictures()
    if len(sys.argv) > 2 and sys.argv[1] == '--zip':
        pack(sys.argv[2])
