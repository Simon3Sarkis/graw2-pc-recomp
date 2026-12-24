"""Pictures of tests/input/bands_m0x.txt against each other, and what the log says about the bands: python tools/bands_diff.py <run>"""
import glob, re, sys
import numpy as np
from PIL import Image
run = sys.argv[1]; P = {}
for f in glob.glob(f'work/snaps/{run}/*.*'):
    n = re.split(r'[\\/]', f)[-1].rsplit('.', 1)[0]
    if re.match(r'(off|on|whole)_', n): P[n] = np.asarray(Image.open(f).convert('RGB')).astype(int)
def diff(a, b, note=''):
    if a not in P or b not in P: print(f'  {a} / {b}: PICTURE MISSING'); return None
    d = np.abs(P[a] - P[b]).max(2); ys, xs = np.nonzero(d)
    where = f', rows {ys.min()}-{ys.max()}, columns {xs.min()}-{xs.max()}; by band ' + ' / '.join(str(int((d[t:b_] > 0).sum())) for t, b_ in ((0, 256), (256, 512), (512, 720))) if len(ys) else ''
    print(f'  {a:8} {b:8} {len(ys):7} pixels differ, at most {d.max():3}, over 4 levels {int((d > 4).sum())}{where}  {note}')
    return len(ys)
print(run)
still = [diff('off_1', 'off_1b', 'nothing may move'), diff('off_1', 'off_2'), diff('off_1', 'off_3'), diff('on_1', 'on_1b'), diff('on_1', 'on_2'), diff('whole_1', 'whole_2')]
main = diff('off_1', 'on_1', '<- merged against stock'); whole = diff('whole_1', 'on_1', '<- merged against stock with the same arithmetic'); diff('off_1', 'whole_1')
log = open(f'work/runs/{run}.log', encoding='utf-8', errors='replace').read().splitlines()
B = re.compile(r'\[bands\] frame=(\d+) bands=(\d+) draws=(\d+) copies=(\d+) clear draw=(\w+) merged=(\w+) flush=(\S+) state=([a-z ]+) at=.*merged (\d+) scenes, skipped (\d+) draws, failed (\d+)')
seen = [(i, m) for i, l in enumerate(log) if (m := B.search(l))]
wrong = []
# How each picture was drawn: between the lines before and after it every frame's scene merged (on) or none (off, whole), nothing failed, and the world was drawn.
for i, l in enumerate(log):
    if not (m := re.search(r'input_script: snap ((?:off|on|whole)_\w+) ->', l)): continue
    before = [x for j, x in seen if j < i][-1:]; after = [x for j, x in seen if j > i][:1]
    if not before or not after: wrong.append(f'{m[1]}: no line about the bands around it'); continue
    x, y = before[0], after[0]; frames, merged, failed = (int(y[k]) - int(x[k]) for k in (1, 9, 11)); on = m[1].startswith('on')
    good = frames > 0 and int(y[2]) == 3 and int(y[3]) > 100 and not failed and x[8] == y[8] == 'none' and (merged == frames and x[6] == y[6] == 'true' if on else merged == 0)
    print(f"  {m[1]:8} {frames} frames around it, {merged} merged, {failed} failed; {y[2]} bands, {y[3]} draws, {y[4]} copies, state {y[8]}, back to the usual targets {y[7]}")
    if not good: wrong.append(f'{m[1]}: not drawn as it should be')
states = {}
for _, m in seen: states[m[8]] = states.get(m[8], 0) + 1
print(f"  all lines: {states}; warnings: {[l[60:220] for l in log if 'vulkan_merge_bands: ' in l and 'first scene' not in l][:5]}")
for l in log:
    if '[band registers]' in l: print('   ', l.split('[band registers] ')[1][:200])
if None in still or main is None or whole is None: v = 'NO RESULT: pictures missing'
elif wrong: v = 'NO RESULT: ' + '; '.join(wrong)
elif any(still): v = 'NO RESULT: the picture moves by itself'
elif main == 0: v = 'PASSED: the same to the pixel in this still scene'
elif whole == 0: v = 'DIFFERS FROM STOCK, BUT NOT FROM STOCK WITH THE SAME ARITHMETIC: look at the strip (GRAW NOTES 74)'
else: v = 'DIFFERS: merging draws something else'
print('  ' + v)
