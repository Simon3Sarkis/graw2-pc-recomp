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
log = open(f'work/runs/{run}.log', encoding='utf-8', errors='replace').read()
merged = [int(x) for x in re.findall(r'merged (\d+) scenes', log)]; failed = [int(x) for x in re.findall(r', failed (\d+)', log)]
print(f"  merged scenes {max(merged, default=0)}, failed {max(failed, default=0)}; states {dict((s, log.count('state=' + s + ' at=')) for s in set(re.findall(r'state=([a-z ]+) at=', log)))}")
for l in re.findall(r'\[band registers\].*', log)[:60]: print('   ', l[:200])
if None in still or main is None: v = 'NO RESULT: pictures missing'
elif not merged or not max(merged): v = 'NO RESULT: nothing was merged'
elif any(still): v = 'NO RESULT: the picture moves by itself'
elif main == 0: v = 'PASSED: the same to the pixel'
elif whole == 0: v = 'DIFFERS FROM STOCK, BUT NOT FROM STOCK WITH THE SAME ARITHMETIC: look at the strip (GRAW NOTES 74)'
else: v = 'DIFFERS: merging draws something else'
print('  ' + v)
