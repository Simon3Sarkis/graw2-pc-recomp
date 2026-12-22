# The GPU's time per shader pair, from a run with vulkan_gpu_timestamp_per_draw and a frame trace.
# Usage: python tools/deck/gpu_draws.py <run name> [rows]
# "Own" time: an interval's end less the latest end before it, so work that overlaps is counted once.
import collections, re, sys
rows = int(sys.argv[2]) if len(sys.argv) > 2 else 25
frames = []
for line in open(f'work/runs/{sys.argv[1]}.log', encoding='utf-8', errors='replace'):
    if 'GPU timestamp trace: frame=' in line:
        frames.append((line.split('trace: ')[1].strip(), []))
    m = re.search(r'\[(\d+)\] (\S+) start=(-?\d+) end=(-?\d+) dur=\S+ vs=(\w+) ps=(\w+) verts=(\d+)', line)
    if m and frames:
        frames[-1][1].append((m[2], int(m[3]), int(m[4]), m[5], m[6], int(m[7])))
for title, intervals in frames:
    own, count, verts, last = collections.Counter(), collections.Counter(), collections.Counter(), 0
    for kind, start, end, vs, ps, n in intervals:
        k = (kind, vs[-16:], ps[-16:])
        own[k] += max(0, end - max(start, last)); count[k] += 1; verts[k] += n
        last = max(last, end)
    print(title, f'own total {sum(own.values())} us')
    for k, us in own.most_common(rows):
        print(f'  {us:6d} us {count[k]:5d}x {verts[k]:8d} verts  {k[0]:18s} vs {k[1]} ps {k[2]}')
