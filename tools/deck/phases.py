"""Watts and frame times per script phase of a Deck run: phases.py <name> [...]   (work/runs/<name>.log + .mon.txt)

Phases come from the input script's `log phase: <name>` lines. A monitor sample covers the seconds before its own time
stamp: only samples whose whole span is inside the phase count, and so do frame stats lines (2 s each).
"""
import re
import sys

LOG = re.compile(r'^\[\d+-\d+-\d+ (\d+):(\d+):(\d+\.\d+)\]')
PHASE = re.compile(r'input_script: .*: phase: (\S+)')
STAT = re.compile(r'\[frame stats\] ([\d.]+) fps, avg ([\d.]+) ms, worst ([\d.]+) ms, >33ms (\d+)')
MON = re.compile(r'^t (\d+):(\d+):(\d+\.\d+) cpu (\d+) MHz gpu (\d+)Mhz busy (\d*)% apu ([\d.]+) W temp cpu (\d+)', re.I)
THREAD = re.compile(r'^\s+([\d.]+)% cpu\d+ (\S+)')


def secs(m):
    return int(m[1]) * 3600 + int(m[2]) * 60 + float(m[3])


for name in sys.argv[1:]:
    spans, stats = [], []
    for line in open(f'work/runs/{name}.log', encoding='utf-8', errors='replace'):
        t = LOG.match(line)
        if not t:
            continue
        t = secs(t)
        if m := PHASE.search(line):
            if spans and spans[-1][2] is None:
                spans[-1][2] = t
            if m[1] != 'change':
                spans.append([m[1], t, None])
        elif m := STAT.search(line):
            stats.append((t, float(m[1]), float(m[2]), float(m[3]), int(m[4])))
    mon = []
    for line in open(f'work/runs/{name}.mon.txt', encoding='utf-8', errors='replace'):
        if m := MON.match(line):
            mon.append((secs(m), int(m[4]), int(m[5]), float(m[7]), int(m[8]), {}))
        elif mon and (m := THREAD.match(line)):
            mon[-1][5][m[2]] = mon[-1][5].get(m[2], 0) + float(m[1])
    step = min((b[0] - a[0] for a, b in zip(mon, mon[1:])), default=4)
    print(name)
    for phase, a, b in spans:
        b = b or a
        w = [x for x in mon if x[0] - step >= a and x[0] <= b]
        f = [x for x in stats if x[0] - 2 >= a and x[0] <= b]
        mean = lambda rows, i: sum(r[i] for r in rows) / len(rows) if rows else 0
        threads = {}
        for x in w:
            for k, v in x[5].items():
                threads[k] = threads.get(k, 0) + v / len(w)
        top = ', '.join(f'{k} {v:.0f}%' for k, v in sorted(threads.items(), key=lambda kv: -kv[1])[:6])
        print(f'  {phase:12} {mean(w, 3):5.2f} W  cpu {mean(w, 1):4.0f} MHz  gpu {mean(w, 2):4.0f} MHz  {mean(w, 4):2.0f} C  ({len(w)} samples) | '
              f'{mean(f, 1):5.1f} fps avg {mean(f, 2):5.2f} worst {max((x[3] for x in f), default=0):5.1f} ms, >33 ms {sum(x[4] for x in f)}')
        print(f'               {top}')
