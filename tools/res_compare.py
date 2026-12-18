"""Same-spot comparison of snaps taken at different render scales (internal resolution).

usage: python tools/res_compare.py <ref snap dir (1x)> <test snap dir (Nx)> <out dir> [names...]

For each snap in both folders writes <out>/<name>.png:
  row 1: the 1x picture and the Nx picture scaled down to 1280x720 (whole frame);
  row 2: four crops at the Nx picture's full detail (top-left and bottom-right corners, where edge clamps
         and offsets show; the centre; the bottom middle with the HUD), each next to the same area of the 1x
         picture scaled up (nearest), so a shifted, missing or doubled effect is visible.
Also prints, per snap, the mean difference after scaling Nx down to 1280x720 (play differs between runs,
so this only points at pictures to look at first).
"""
import os
import sys

import numpy as np
from PIL import Image

CROP = (320, 180)  # crop size in 1x pixels


def main():
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    ref_dir, test_dir, out_dir = sys.argv[1:4]
    names = sys.argv[4:] or sorted(n for n in os.listdir(ref_dir) if n.endswith('.png'))
    os.makedirs(out_dir, exist_ok=True)
    for name in names:
        rp, tp = os.path.join(ref_dir, name), os.path.join(test_dir, name)
        if not (os.path.exists(rp) and os.path.exists(tp)):
            continue
        ref = Image.open(rp).convert('RGB')
        test = Image.open(tp).convert('RGB')
        scale = test.width / ref.width
        down = test.resize(ref.size, Image.BOX)
        diff = np.abs(np.asarray(down, np.int16) - np.asarray(ref, np.int16)).mean()
        areas = [(0, 0), (ref.width - CROP[0], ref.height - CROP[1]),
                 ((ref.width - CROP[0]) // 2, (ref.height - CROP[1]) // 2),
                 ((ref.width - CROP[0]) // 2, ref.height - CROP[1])]
        cw, ch = int(CROP[0] * scale), int(CROP[1] * scale)
        # Crops shown at 640x360 each so the sheet stays readable whatever the scale.
        tile = (640, 360)
        sheet = Image.new('RGB', (1280 * 2, 720 + tile[1] * 2), (40, 40, 40))
        sheet.paste(ref, (0, 0))
        sheet.paste(down, (1280, 0))
        for i, (x, y) in enumerate(areas):
            r = ref.crop((x, y, x + CROP[0], y + CROP[1])).resize(tile, Image.NEAREST)
            t = test.crop((int(x * scale), int(y * scale), int(x * scale) + cw, int(y * scale) + ch)).resize(
                tile, Image.LANCZOS)
            ox = (i % 2) * 1280
            oy = 720 + (i // 2) * tile[1]
            sheet.paste(r, (ox, oy))
            sheet.paste(t, (ox + 640, oy))
        sheet.save(os.path.join(out_dir, name))
        print(f'{name:28} {test.width}x{test.height} ({scale:.2f}x)  mean diff {diff:5.1f}')


if __name__ == '__main__':
    main()
