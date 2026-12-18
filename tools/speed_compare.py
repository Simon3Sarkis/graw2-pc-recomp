"""Game speed at different frame rates: how far the picture moved between snaps of tests/input/speed_m00.txt.

usage: python tools/speed_compare.py <run> [<run>...]   (snap folders work/snaps/<run>)

Timed stick moves turn the camera; if the game moves a fixed amount per frame, the turn grows with the frame
rate. Per pair of snaps it prints the horizontal / vertical shift (pixels at 1280x720) of the upper picture
(rows 60-330, the HUD's top bar and the soldier left out), found by phase correlation.
"""
import sys

import numpy as np
from PIL import Image

PAIRS = [('s00', 's01_right'), ('s01_right', 's02_right'), ('s02_right', 's03_back'), ('s03_back', 's04_up'),
         ('s04_up', 's05_level')]


def load(run, name):
    im = Image.open(f'work/snaps/{run}/{name}.png').convert('L')
    a = np.asarray(im, dtype=np.float64)[60:330, :]
    a = a - a.mean()
    win = np.outer(np.hanning(a.shape[0]), np.hanning(a.shape[1]))
    return a * win


def shift(a, b):
    f = np.fft.fft2(a) * np.conj(np.fft.fft2(b))
    r = np.fft.ifft2(f / (np.abs(f) + 1e-9)).real
    y, x = np.unravel_index(np.argmax(r), r.shape)
    if y > r.shape[0] // 2: y -= r.shape[0]
    if x > r.shape[1] // 2: x -= r.shape[1]
    return int(x), int(y), float(r.max())


for run in sys.argv[1:]:
    cols = []
    for p, q in PAIRS:
        x, y, peak = shift(load(run, p), load(run, q))
        cols.append(f'{q}: dx {x:+4d} dy {y:+4d} ({peak:.2f})')
    print(run, ' | '.join(cols))
