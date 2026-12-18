# The Z of a sleeping cat: keeps the white halo only on the sides of each Z
# pixel, not on the corners, so no gray dots show over dark windows.
# Finds floating Zs (outline-colored shapes surrounded only by halo or nothing).
#   python3 tools/z_halo.py art/*_dormido.png art/*_sueno.png
import sys
from PIL import Image

K = (0x54, 0x3A, 0x42); W = (0xFF, 0xFD, 0xF8)
N8 = [(dx, dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1) if dx or dy]
N4 = [(1, 0), (-1, 0), (0, 1), (0, -1)]

def fix(path):
    im = Image.open(path).convert('RGBA'); p = im.load(); Wd, H = im.size
    col = lambda x, y: p[x, y][:3] if 0 <= x < Wd and 0 <= y < H and p[x, y][3] else None
    seen, changed = set(), 0
    for y in range(H):
        for x in range(Wd):
            if (x, y) in seen or col(x, y) != K: continue
            comp, todo = set(), [(x, y)]
            while todo:
                c = todo.pop()
                if c in comp: continue
                comp.add(c)
                for dx, dy in N8:
                    n = (c[0] + dx, c[1] + dy)
                    if n not in comp and col(*n) == K: todo.append(n)
            seen |= comp
            if len(comp) > 14: continue
            ring = {(a + dx, b + dy) for a, b in comp for dx, dy in N8} - comp
            if any(col(*r) not in (None, W) for r in ring): continue      # touches the cat: not a Z
            side = {(a + dx, b + dy) for a, b in comp for dx, dy in N4}
            for r in ring - side:
                if col(*r) != W: continue
                if any(col(r[0] + dx, r[1] + dy) not in (None, W, K) for dx, dy in N4): continue
                p[r] = (0, 0, 0, 0); changed += 1
    if changed: im.save(path)
    return changed

for f in sys.argv[1:]:
    print(f, fix(f))
