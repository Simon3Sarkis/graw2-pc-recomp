"""The GPU's time per pass of a campaign frame, from a run with a frame trace (vulkan_gpu_timestamp_trace_frames, best with
vulkan_gpu_timestamp_per_draw). Usage: python tools/deck/gpu_passes.py <run name> [...]   (work/runs/<name>.log)

"Own" time as in gpu_draws.py: an interval's end less the latest end before it, so overlapping work counts once and the parts add
up to the span. Passes are found by the game's resolves (each ends a piece) and by what a piece draws:
  small views   everything before the shadows (reflection, sky, small scaled pictures)
  shadows       two or three shadow maps (mission 1: three every other frame), each drawn and then blurred four times
  band 1-3      the world, 256 / 256 / 208 lines: the depth pass, the light pass, the color pass; the same draws each time
  after         what follows the last band: glow, scaled pictures, the final picture, the HUD
A frame without two or three such shadow maps and three bands (or one, merged) is reported as not understood, never guessed.
"""
import collections
import re
import sys

LINE = re.compile(r'\[(\d+)\] (\S+) start=(-?\d+) end=(-?\d+) dur=\S+ vs=(\w+) ps=(\w+) verts=(\d+)(.*)')
KINDS = {'Main': 'drawing', 'NoPS': 'drawing', 'Depth': 'drawing', 'PassEntry': 'other', 'Copy': 'other'}
MOVING = ('CopyDump', 'CopyResolve', 'CopyResolveFast32', 'CopyResolveFull32', 'ResolveGap', 'RtTransfer', 'TexUpload', 'TexUpCopy', 'SMUpload')


def frames(name):
    out = []
    for line in open(f'work/runs/{name}.log', encoding='utf-8', errors='replace'):
        if 'GPU timestamp trace: frame=' in line:
            out.append((line.split('trace: ')[1].strip(), []))
        elif out and (m := LINE.search(line)):
            out[-1][1].append((m[2], int(m[3]), int(m[4]), m[6], 'UNAVAILABLE' in m[8]))
    return out


def pieces(iv):
    """Cuts at the resolves: a run of resolves ends the piece it follows."""
    out, last, after_resolve = [], 0, True
    for kind, start, end, ps, _ in iv:
        resolve = kind.startswith('CopyResolve')
        if after_resolve and not resolve:
            out.append({'own': collections.Counter(), 'main': 0, 'depth': 0, 'ps': set()})
        after_resolve = resolve
        if not out:
            out.append({'own': collections.Counter(), 'main': 0, 'depth': 0, 'ps': set()})
        p = out[-1]
        p['own'][kind] += max(0, end - max(start, last))
        last = max(last, end)
        p['main'] += kind == 'Main'
        p['depth'] += kind == 'Depth'
        if kind == 'Main':
            p['ps'].add(ps[-8:])
    return out



def label(ps):
    light = [i for i, p in enumerate(ps) if p['main'] == 1 and i and i + 1 < len(ps) and ps[i - 1]['depth'] >= 20 and ps[i + 1]['main'] >= 50]
    if len(light) not in (1, 3):  # one: vulkan_merge_bands has drawn all three at once, called band 1 here
        return None
    names = [''] * len(ps)
    first, last = light[0] - 1, light[-1] + 1
    for n, i in enumerate(light, 1):
        names[i - 1], names[i], names[i + 1] = f'band {n} depth', f'band {n} light', f'band {n} color'
    # Shadows: back from band 1, two or three times (draw, blur, blur, blur, blur).
    s = first
    one = lambda i: ps[i]['main'] == 1 and ps[i]['depth'] == 0
    while s >= 5 and first - s < 15 and all(one(s - j) for j in range(1, 5)) and not one(s - 5):
        s -= 5
        names[s] = 'shadow draws'
        names[s + 1:s + 5] = ['shadow blurs'] * 4
    if first - s < 10:
        return None
    for i in range(s):
        names[i] = 'small views'
    for i in range(last + 1, len(ps)):
        names[i] = 'after'
    return names if all(names) else None


ORDER = ['small views', 'shadow draws', 'shadow blurs'] + [f'band {n} {p}' for n in (1, 2, 3) for p in ('depth', 'light', 'color')] + ['after']


def report(name):
    fs = frames(name)
    print(f'{name}: {len(fs)} traced frames')
    total, good = collections.defaultdict(collections.Counter), 0
    counts = collections.Counter()
    for title, iv in fs:
        lost = sum(i[4] for i in iv)
        ps = pieces(iv)
        names = label(ps)
        own = sum(sum(p['own'].values()) for p in ps)
        print(f'  {title}: own {own / 1000:.2f} ms' + (f', {lost} intervals without a time' if lost else '') + ('' if names else '  NOT UNDERSTOOD, left out'))
        if not names:
            continue
        good += 1
        for n, p in zip(names, ps):
            counts[n] += p['main'] + p['depth']
            for kind, us in p['own'].items():
                total[n]['moving' if kind in MOVING else KINDS.get(kind, 'other')] += us
    if not good:
        return
    ms = lambda us: us / 1000 / good
    whole = sum(sum(c.values()) for c in total.values())
    print(f'  mean of {good} frames, ms        drawing  moving pictures  other    all   share   draws')
    for n in ORDER:
        c = total[n]
        print(f"    {n:14}               {ms(c['drawing']):7.2f} {ms(c['moving']):16.2f} {ms(c['other']):6.2f} {ms(sum(c.values())):6.2f}  {100 * sum(c.values()) / whole:4.0f} %  {counts[n] / good:6.0f}")
    group = lambda pre: sum(sum(total[n].values()) for n in ORDER if n.startswith(pre))
    print(f"    all                          {ms(sum(c['drawing'] for c in total.values())):7.2f} {ms(sum(c['moving'] for c in total.values())):16.2f} "
          f"{ms(sum(c['other'] for c in total.values())):6.2f} {ms(whole):6.2f}")
    print(f"    shadows {ms(group('shadow')):.2f}, bands {ms(group('band')):.2f} (1: {ms(group('band 1')):.2f}, 2: {ms(group('band 2')):.2f}, 3: {ms(group('band 3')):.2f}), "
          f"small views {ms(group('small')):.2f}, after {ms(group('after')):.2f}")


if __name__ == '__main__':
    for run in sys.argv[1:]:
        report(run)
