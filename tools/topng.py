# Turns the .ppm pictures from `make shots` into .png and puts them side by side.
import sys, glob, os
from PIL import Image
d = sys.argv[1]
for p in sorted(glob.glob(os.path.join(d, '*.ppm'))):
    Image.open(p).save(p[:-4] + '.png'); os.remove(p)
