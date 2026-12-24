#!/usr/bin/env python3
"""The browser extension's pictures and packages.

  python3 tools/extension.py              copies the cats and icons from art/ into extension/
  python3 tools/extension.py --zip OUT    also packs extension/ for Chrome into OUT (a .zip)
  python3 tools/extension.py --firefox DIR   writes the Firefox version into DIR
  python3 tools/extension.py --firefox-zip OUT   packs the Firefox version into OUT, ready for addons.mozilla.org
  python3 tools/extension.py --firefox-propia DIR   the Firefox version signed outside the store
                                             ("unlisted"): the same, plus where it looks for updates

Firefox takes the same files with its own manifest: a background page in place
of Chrome's service worker, its own id, and no Chrome key.

The cats in the extension are the same pictures as in the app: arriving, lying
down and annoyed, and sitting with each face, for every cat.
"""
import json, os, shutil, sys, zipfile
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART, EXT = os.path.join(ROOT, 'art'), os.path.join(ROOT, 'extension')
WHO = ['misifus', 'triki', 'dami', 'luna', 'higgs', 'molly', 'felix', 'pulga', 'panpan', 'biscuit']
ANIMS = ['llegar', 'echado', 'molesto']
FACES = ['contento', 'molesto', 'neutral', 'sorpresa', 'sueno']   # the sitting cat in the little window
ICONS = ['candado', 'listo', 'huella', 'timer']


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
        for e in FACES:
            src = os.path.join(ART, f'{w}_{"sentada" if w == "luna" else "sentado"}_{e}.png')
            name = f'{w}_sentado_{e}'
            shutil.copyfile(src, os.path.join(EXT, 'gatos', name + '.png'))
            im = Image.open(src)
            out[name] = {'w': im.width, 'h': im.height, 'n': 1, 'ms': [0], 'ay': im.height}
    with open(os.path.join(EXT, 'gatos', 'gatos.json'), 'w') as f:
        json.dump(out, f, separators=(',', ':'))
    os.makedirs(os.path.join(EXT, 'iconos'), exist_ok=True)
    small = Image.open(os.path.join(ART, 'icon_app_misifus.png')).convert('RGBA')
    big = Image.open(os.path.join(ART, 'icon_app_misifus_512.png')).convert('RGBA')
    small.save(os.path.join(EXT, 'iconos', 'icono32.png'))
    small.resize((16, 16), Image.NEAREST).save(os.path.join(EXT, 'iconos', 'icono16.png'))
    for s in (48, 128):
        big.resize((s, s), Image.NEAREST).save(os.path.join(EXT, 'iconos', f'icono{s}.png'))
    for i in ICONS:
        shutil.copyfile(os.path.join(ART, f'icon_{i}.png'), os.path.join(EXT, 'iconos', i + '.png'))


FIREFOX_ID = 'not-meow@daniui.dev'      # the same id the app's helper lets in (src/bridge.h)


PROPIA = False


def firefox_manifest():
    m = json.load(open(os.path.join(EXT, 'manifest.json')))
    m.pop('key', None)
    m['background'] = {'scripts': ['comun.js', 'fondo.js']}
    m['browser_specific_settings'] = {'gecko': {
        'id': FIREFOX_ID,
        'strict_min_version': '140.0',
        'data_collection_permissions': {'required': ['none']},
    }}
    if PROPIA:      # signed outside the store ("unlisted"): Firefox looks here for new versions
        m['browser_specific_settings']['gecko']['update_url'] = 'https://notmeow.daniui.dev/extension/updates.json'
    return m


def firefox(out):
    if os.path.exists(out):
        shutil.rmtree(out)
    shutil.copytree(EXT, out)
    with open(os.path.join(out, 'manifest.json'), 'w') as f:
        json.dump(firefox_manifest(), f, indent=2, ensure_ascii=False)
        f.write('\n')


def pack_firefox(out):
    # addons.mozilla.org wants the manifest at the top of the zip, not inside a folder
    with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
        for base, _, files in os.walk(EXT):
            for f in sorted(files):
                p = os.path.join(base, f)
                rel = os.path.relpath(p, EXT)
                if rel == 'manifest.json':
                    z.writestr(rel, json.dumps(firefox_manifest(), indent=2, ensure_ascii=False) + '\n')
                else:
                    z.write(p, rel)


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
    elif len(sys.argv) > 2 and sys.argv[1] == '--firefox':
        firefox(sys.argv[2])
    elif len(sys.argv) > 2 and sys.argv[1] == '--firefox-propia':
        PROPIA = True
        firefox(sys.argv[2])
    elif len(sys.argv) > 2 and sys.argv[1] == '--firefox-zip':
        pack_firefox(sys.argv[2])
