"""What holds the frame rate, per phase of a deck_map run: python tools/deck/limit.py <run name> [...]

The processor side ([frame cpu], the SDK's command thread) and the graphics card ([frame gpu]) of each frame between a
"log phase: <name>" line and the next. A = as shipped on the Deck; B = submits on a thread of their own: takes work off the
command thread only; C = textures through a buffer: adds 2 to 2.6 ms to the graphics card and a little (under 1 ms, seen in dk14_texload) to the command thread. The one
whose change moves the frame time is the limit; read C's figure less what it added to the command thread. A limit in the game's own threads shows as
neither side near 100 %: then see thread_times.py.
"""
import re
import statistics as st
import sys

T = re.compile(r'^\[\S+ (\d+):(\d+):(\d+\.\d+)\]')
FIELD = re.compile(r'(\w+)=(\d+)')
for name in sys.argv[1:]:
    spans, cur = [], None
    for line in open(f'work/runs/{name}.log', encoding='utf-8', errors='replace'):
        if m := re.search(r'input_script: .*: phase: (\S+)', line):
            cur = None if m[1] == 'change' else {'name': m[1], 'cpu': [], 'gpu': [], 'fps': []}
            if cur:
                spans.append(cur)
        elif cur is None:
            continue
        elif '[frame cpu]' in line:
            f = {k: int(v) for k, v in FIELD.findall(line)}
            if all(f[k] < 10**7 for k in ('interval_us', 'swap_us', 'submit_us', 'thread_cpu_us')):  # a wait running over the reading gives a wrapped number
                cur['cpu'].append(f)
        elif '[frame gpu]' in line:
            cur['gpu'].append({k: int(v) for k, v in FIELD.findall(line)})
        elif m := re.search(r'\[frame stats\] ([\d.]+) fps', line):
            cur['fps'].append(float(m[1]))
    print(name)
    print('  phase        FPS   frame ms | graphics card ms, share | command thread ms, share | its submits | waits at the swap | 99 % under | frames')
    means, side = {}, {}
    for s in spans:
        # The first line of frame stats covers time before the phase.
        fps = st.mean(s['fps'][1:]) if len(s['fps']) > 1 else 0
        if len(s['cpu']) < 60 or len(s['gpu']) < 60:
            print(f"  {s['name']:10} {fps:5.1f}   {1000 / fps if fps else 0:6.2f}   ({len(s['cpu'])} frames timed)")
            if fps:
                means.setdefault(s['name'].split('_')[0], []).append(1000 / fps)
            continue
        c = lambda k: st.mean(x[k] for x in s['cpu']) / 1000
        g, t = st.mean(x['busy_us'] for x in s['gpu']) / 1000, c('interval_us')
        p99 = sorted(x['interval_us'] for x in s['cpu'])[int(len(s['cpu']) * 0.99)] / 1000
        print(f"  {s['name']:10} {1000 / t:5.1f}   {t:6.2f}   | {g:6.2f}  {100 * g / t:4.0f} %           | {c('thread_cpu_us'):6.2f}  {100 * c('thread_cpu_us') / t:4.0f} %            |"
              f" {c('submit_us'):6.2f}      | {c('swap_us'):6.2f}            | {p99:6.1f}     | {len(s['cpu'])}")
        means.setdefault(s['name'].split('_')[0], []).append(t)
        side.setdefault(s['name'].split('_')[0], []).append((g, c('thread_cpu_us')))
    A, B, C = (means.get(k, []) for k in 'ABC')
    if A and B and C:
        a = st.mean(A)
        print(f"  A {', '.join(f'{x:.2f}' for x in A)} (spread {max(A) - min(A):.2f}); B less by {a - st.mean(B):.2f}; C more by {st.mean(C) - a:.2f} ms a frame"
              + (f"; without timing {st.mean(means['plain']):.2f}" if 'plain' in means else ''))
        m = lambda k, i: st.mean(x[i] for x in side[k])
        print(f"    B: graphics card {m('B', 0) - m('A', 0):+.2f}, command thread {m('B', 1) - m('A', 1):+.2f} ms; C: graphics card {m('C', 0) - m('A', 0):+.2f}, command thread {m('C', 1) - m('A', 1):+.2f} ms")
    if 'off' in means and 'on' in means:
        o, n = st.mean(means['off']), st.mean(means['on']); m = lambda k, i: st.mean(x[i] for x in side[k])
        print(f"  off {', '.join(f'{x:.2f}' for x in means['off'])}; on {', '.join(f'{x:.2f}' for x in means['on'])} ms a frame: {o - n:+.2f} ms less with merged bands ({1000 / o:.1f} -> {1000 / n:.1f} FPS)")
        print(f"    graphics card {m('off', 0):.2f} -> {m('on', 0):.2f}, command thread {m('off', 1):.2f} -> {m('on', 1):.2f} ms")
        if 'plainoff' in means and 'plainon' in means:
            o, n = st.mean(means['plainoff']), st.mean(means['plainon'])
            print(f"    without timing: {o:.2f} -> {n:.2f} ms ({1000 / o:.1f} -> {1000 / n:.1f} FPS)")
