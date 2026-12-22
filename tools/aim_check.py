# How far each step of tests/input/camp_mouse_aim.txt turned the camera, from a run's log (NOTES 48).
# Usage: python tools/aim_check.py work/runs/<run>.log [degrees per count]
# The matrix logged last before a marker ("aim <tag>") is compared with the one before the marker ahead of it.
import math, re, sys
per = float(sys.argv[2]) if len(sys.argv) > 2 else 0.022
want = {'right500': (500, 0), 'left500': (-500, 0), 'ones20': (20, 0), 'down300': (0, -300), 'up300': (0, 300),
        'aiming_right500': (500, 0), 'aiming_left500': (-500, 0), 'aiming_right2000': (2000, 0), 'shot': (300, 0),
        'after_stick500': (500, 0)}
last, matrix, worst = None, None, 0.0
for line in open(sys.argv[1], encoding='utf-8', errors='replace'):
    m = re.search(r'aim matrix: (.*)$', line)
    if m:
        matrix = [[float(v) for v in row.split()] for row in m.group(1).split('|')]
        continue
    m = re.search(r'\): aim (\w+)\s*$', line)
    if not m or not matrix: continue
    x, y, z = matrix[1]  # forward
    now = (math.degrees(math.atan2(x, y)), math.degrees(math.asin(max(-1, min(1, z)))))  # right and up are positive
    if last:
        right, up, w = (now[0] - last[0] + 180) % 360 - 180, now[1] - last[1], want.get(m.group(1))
        text = f'  wanted {w[0] * per:8.3f} {w[1] * per:8.3f}' if w else ''
        if w: worst = max(worst, abs(right - w[0] * per), abs(up - w[1] * per))
        print(f'{m.group(1):18} right {right:8.3f}  up {up:8.3f}{text}')
    last = now
print(f'furthest from wanted: {worst:.3f} degrees')
