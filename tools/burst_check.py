"""burst_check.py <folder of saved pictures> [first last]: no picture of the bare game among those saved while the game is paused.

The pictures are present_b<number>_<ms> (`set present_capture_burst`). A menu of ours or of the game's dims the picture, so a bright one
in between is a moment without a menu (NOTES 74). Paused = the median of all; a picture that is brighter than that by more than a third counts.
first / last: only these picture numbers. Exit 0 = none, 1 = some, 2 = nothing to judge (fewer than 20 pictures)."""
import glob, os, re, sys
from PIL import Image, ImageStat
folder = sys.argv[1]; lo, hi = (int(sys.argv[2]), int(sys.argv[3])) if len(sys.argv) > 3 else (0, 10 ** 9)
found = []
for f in glob.glob(os.path.join(folder, 'present_b*')):
    n = int(re.search(r'present_b(\d+)_', f)[1])
    if lo <= n <= hi: found.append((n, ImageStat.Stat(Image.open(f).convert('L').resize((320, 180))).mean[0]))
found.sort()
if len(found) < 20: print(f'{len(found)} pictures: nothing to judge'); sys.exit(2)
paused = sorted(b for _, b in found)[len(found) // 2]; bright = [(n, b) for n, b in found if b > paused * 4 / 3]
print(f'{len(found)} pictures, paused {paused:.1f}, brightest {max(b for _, b in found):.1f}; without a menu: {len(bright)}' + ''.join(f' {n}={b:.0f}' for n, b in bright[:12]))
sys.exit(1 if bright else 0)
