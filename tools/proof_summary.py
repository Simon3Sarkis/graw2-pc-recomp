"""Summarize shader-proof runs: pipeline builds while playing and slow frames, per log.
proof_summary.py LOG [LOG ...]   (a front-end log's campaign log, <name>_graw2_campaign.log, is read too)
Counts every '[first use]' line by kind, the prep line, the pipelines built at start, and from
'[frame stats]' lines the worst frame and the frames over 33 ms (loading screens included).
Offline shader mode (vulkan_offline_pipelines): 'libs' = shader libraries made while playing (pre-rasterization
and fragment shader), 'fo' = fragment output libraries (no shader, ~0.01 ms); start = libraries prepared."""
import os, re, sys

KINDS = [('frame held back', 'held'), ('pipeline created on the GPU thread', 'gpu-thread'),
         ('shader translation took', 'translate'), ('placeholder pipeline', 'placeholder'),
         ('background pipeline took', 'background')]
rows = []
for path in sys.argv[1:]:
    logs = [path]
    extra = path[:-4] + '_graw2_campaign.log'
    if os.path.exists(extra):
        logs.append(extra)
    for lp in logs:
        if not os.path.exists(lp):
            rows.append((os.path.basename(lp), None)); continue
        c = {k: 0 for _, k in KINDS}; prep = ''; created = ''; worst = 0.0; over = 0; stats = 0
        c['libs'] = c['fo'] = 0
        for line in open(lp, encoding='utf-8', errors='replace'):
            if 'library made while playing' in line:
                c['fo' if 'fragment output library' in line else 'libs'] += 1
            m = re.search(r'\[offline\] Prepared (\d+) pipeline libraries .* in (\d+) ms', line)
            if m:
                created = f'{m.group(1)} libs in {m.group(2)} ms'
            for pat, k in KINDS:
                if '[first use] ' + pat in line:
                    c[k] += 1
            if 'shader preparation:' in line:
                prep = re.sub(r'.*shader preparation: ', '', line.strip())[:70]
            m = re.search(r"Created (\d+) graphics pipelines from Vulkan storage.* in (\d+) ms", line)
            if m:
                created = f'{m.group(1)} in {m.group(2)} ms'
            m = re.search(r'\[frame stats\].*worst ([\d.]+) ms, >33ms (\d+)', line)
            if m:
                stats += 1; worst = max(worst, float(m.group(1))); over += int(m.group(2))
        rows.append((os.path.basename(lp), (c, prep, created, worst, over, stats)))
print(f"{'run':34} {'held':>5} {'gpu':>5} {'xlate':>5} {'bg':>4} {'libs':>4} {'fo':>3}  {'start pipelines':24} "
      f"{'worst ms':>8} {'>33ms':>6}")
tot = {k: 0 for k in [k for _, k in KINDS] + ['libs', 'fo']}
for name, r in rows:
    if r is None:
        print(f'{name:34} (no log)'); continue
    c, prep, created, worst, over, stats = r
    for k in tot:
        tot[k] += c[k]
    print(f"{name:34} {c['held']:5} {c['gpu-thread']:5} {c['translate']:5} {c['background']:4} {c['libs']:4} "
          f"{c['fo']:3}  {created:24} {worst:8.1f} {over:6}")
print(f"{'total':34} {tot['held']:5} {tot['gpu-thread']:5} {tot['translate']:5} {tot['background']:4} {tot['libs']:4} "
      f"{tot['fo']:3}")
# Other games running at each run's start (proof_cold.ps1 writes <run>.others.txt).
for name, _ in rows:
    base = re.sub(r'(_graw2_campaign)?\.log$', '', name)
    f = os.path.join('work', 'runs', base + '.others.txt')
    if os.path.exists(f) and not name.endswith('_graw2_campaign.log'):
        others = '; '.join(l.split(' ')[0] for l in open(f, encoding='utf-8-sig').read().split('\n') if l.strip())
        print(f'{base:34} other games: {others}')
