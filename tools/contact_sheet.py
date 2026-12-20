# One picture of a run's snaps (work/snaps/<run>/*.png|bmp), a grid with each snap's name, for a glitch sweep.
#   python tools/contact_sheet.py <run> [--cols 6] [--width 480] [--only 09,10,11] [--out work/sheets/<run>.png]
import argparse, os, sys
from PIL import Image, ImageDraw
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ap = argparse.ArgumentParser()
ap.add_argument('run'); ap.add_argument('--cols', type=int, default=5); ap.add_argument('--width', type=int, default=400)
ap.add_argument('--only', default=''); ap.add_argument('--out', default='')
a = ap.parse_args()
d = a.run if os.path.isdir(a.run) else os.path.join(ROOT, 'work', 'snaps', a.run)
names = sorted(f for f in os.listdir(d) if f.lower().endswith(('.png', '.bmp')))
# one per snap name (png preferred over bmp)
seen = {}
for f in names:
    b = os.path.splitext(f)[0]
    if b not in seen or f.endswith('.png'): seen[b] = f
keys = sorted(seen)
if a.only: keys = [k for k in keys if any(k.startswith(p) for p in a.only.split(','))]
if not keys: sys.exit('no snaps in ' + d)
ims = []
for k in keys:
    im = Image.open(os.path.join(d, seen[k])).convert('RGB')
    h = round(im.height * a.width / im.width)
    ims.append((k, im.resize((a.width, h))))
h = max(i.height for _, i in ims) + 16
rows = (len(ims) + a.cols - 1) // a.cols
sheet = Image.new('RGB', (a.cols * a.width, rows * h), (40, 40, 40))
dr = ImageDraw.Draw(sheet)
for n, (k, im) in enumerate(ims):
    x, y = (n % a.cols) * a.width, (n // a.cols) * h
    sheet.paste(im, (x, y + 16)); dr.text((x + 4, y + 2), k, fill=(255, 255, 0))
out = a.out or os.path.join(ROOT, 'work', 'sheets', os.path.basename(d.rstrip('/\\')) + '.png')
os.makedirs(os.path.dirname(out), exist_ok=True)
sheet.save(out); print(out, sheet.size)
