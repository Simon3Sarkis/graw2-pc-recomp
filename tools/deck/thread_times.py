"""Processor time per frame and thread: python tools/deck/thread_times.py <run name> [...]   (runs/<name>.threads.txt of perf_all.sh,
the frame stats lines of the same seconds, the busiest functions of runs/<name>.perf.txt)"""
import collections
import re
import sys

sec = lambda t: int(t[:2]) * 3600 + int(t[3:5]) * 60 + float(t[6:])
for name in sys.argv[1:]:
    try:
        rows = open(f'work/runs/{name}.threads.txt', encoding='utf-8').read().splitlines()
    except FileNotFoundError:
        print(f'{name}: no threads.txt'); continue
    m = rows and re.match(r'seconds ([\d.]+) from (\S+) to (\S+)', rows[0])
    if not m:
        print(name, rows[:1]); continue
    span, a, b = float(m[1]), sec(m[2]), sec(m[3])
    fps = []
    for line in open(f'work/runs/{name}.log', encoding='utf-8', errors='replace'):
        if s := re.match(r'\[\S+ (\d+:\d+:\d+\.\d+)\].*\[frame stats\] ([\d.]+) fps', line):
            if a + 2 <= sec(s[1]) <= b + 0.5:
                fps.append(float(s[2]))
    if not fps:
        print(name, 'no frame stats in those seconds'); continue
    f = sum(fps) / len(fps)
    print(f'{name}: {f:.1f} FPS, {1000 / f:.1f} ms a frame, {span:.1f} s, {len(fps)} lines of frame stats')
    # The busiest functions of each thread, in percent of that thread.
    top, share, part = collections.defaultdict(list), {}, ''
    try:
        for line in open(f'work/runs/{name}.perf.txt', encoding='utf-8', errors='replace'):
            if line.startswith('== '):
                part = line
            elif part.startswith('== threads') and (q := re.match(r'\s*([\d.]+)%\s+(\d+):', line)):
                share[q[2]] = float(q[1])
            elif part.startswith('== thread,') and (q := re.match(r'\s*([\d.]+)%\s+(\d+):.*?\s{2,}(\S+)\s+\[[.k]\]\s+(.*?)\s*$', line)):
                top[q[2]].append((float(q[1]), q[3], q[4]))
    except FileNotFoundError:
        print('  no perf.txt')
    print('  running ms a frame | of that kernel | waiting for a core | % of a core | thread')
    total = 0
    for row in rows[1:]:
        tid, run, wait, u, k, comm = row.split(' ', 5)
        run, wait, u, k = float(run), float(wait), int(u), int(k)
        total += run
        if run / span / 10 < 1.5:
            continue
        per = lambda ms: ms / span / f
        print(f'  {per(run):8.2f} {100 * k / max(1, u + k):12.0f} % {per(wait):16.2f} {run / span / 10:17.0f}   {comm} ({tid})')
        for p, dso, sym in top.get(tid, [])[:6]:
            print(f'{"":55}{100 * p / share[tid] if share.get(tid) else 0:4.0f} %  {sym[:80]}  [{dso[:24]}]')
    print(f'  all threads {total / span / f:.1f} ms a frame, {total / span / 10:.0f} % of one core')
