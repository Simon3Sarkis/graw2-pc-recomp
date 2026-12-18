"""Where GRAW 2's GPU shaders come from: scan the game's files for Xbox 360 shader containers and match the
shaders the port has stored (cache/shaders/shareable/555307F0.xsh) against them.

usage: python tools/shader_inventory.py [--cache work/cache] [--big] [--list out.txt]
  --big   also scan Yeti.big (2.2 GB, ~1 min)

Prints, per source file kind, how many shader containers it holds, and for the cache: how many stored shaders
are found byte for byte in a file, found with a few words different (vertex fetch words the game rewrites at
run time), or not found anywhere (made at run time, e.g. by the front end's HLSL compiler).
Nothing from the game is written out; --list writes hashes, sizes and file names only.
"""
import glob
import os
import re
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAME = os.path.join(ROOT, 'game')
TITLE = '555307F0'


def containers(d, base=0):
    """(offset, 0 vertex / 1 pixel, microcode bytes) for each shader container in a blob."""
    out = []
    for m in re.finditer(rb'\x10\x2a\x11[\x00\x01]', d):
        c = m.start()
        if c + 28 > len(d):
            continue
        flags, vsize, psize, _, _, _, so = struct.unpack('>7I', d[c:c + 28])
        if not (0x24 <= so < vsize < 0x100000) or c + vsize + psize > len(d) or c + so + 8 > len(d):
            continue
        po, size = struct.unpack('>2I', d[c + so:c + so + 8])
        if size == 0 or size % 4 or po + size > psize:
            continue
        o = c + vsize + po
        out.append((base + o, 0 if flags & 1 else 1, d[o:o + size]))
    return out


def scan_big(path, chunk=64 << 20, overlap=1 << 20):
    out = []
    with open(path, 'rb') as f:
        pos = 0
        while True:
            f.seek(pos)
            d = f.read(chunk + overlap)
            if not d:
                break
            for o, t, u in containers(d, pos):
                if o - pos < chunk:  # the overlap belongs to the next chunk
                    out.append((o, t, u))
            pos += chunk
            if len(d) <= chunk:
                break
    return out


def read_xsh(path):
    d = open(path, 'rb').read()
    out = {}
    if d[:4] != b'XESH':
        return out
    q = 8
    while q + 12 <= len(d):
        h, w = struct.unpack('<QI', d[q:q + 12])
        n = w & 0x7FFFFFFF
        if q + 12 + n * 4 > len(d):
            break
        out[h] = (w >> 31, d[q + 12:q + 12 + n * 4])
        q += 12 + n * 4
    return out


def main():
    args = sys.argv[1:]
    cache = os.path.join(ROOT, 'work', 'cache')
    if '--cache' in args:
        cache = args[args.index('--cache') + 1]
    listing = args[args.index('--list') + 1] if '--list' in args else None

    sources = []  # (label, kind, [(off, type, ucode)])
    for p in sorted(glob.glob(os.path.join(ROOT, 'work', 'xexdump', '*.bin'))):
        sources.append((os.path.basename(p), 'program image', containers(open(p, 'rb').read())))
    for p in sorted(glob.glob(os.path.join(GAME, '**', '*'), recursive=True)):
        if not os.path.isfile(p) or p.lower().endswith(('.xex', '.big', '.bik', '.xwb', '.ss4', '.ttf')):
            continue
        if os.path.getsize(p) > 512 << 20:
            continue
        found = containers(open(p, 'rb').read())
        if found:
            sources.append((os.path.relpath(p, GAME), os.path.splitext(p)[1].lower() or 'file', found))
    if '--big' in args:
        sources.append(('Yeti.big', '.big', scan_big(os.path.join(GAME, 'Yeti.big'))))

    by_kind, exact, by_shape = {}, {}, {}
    for label, kind, found in sources:
        k = by_kind.setdefault(kind, [0, 0, set()])
        k[0] += 1
        k[1] += len(found)
        for o, t, u in found:
            k[2].add(u)
            exact.setdefault(u, (label, o))
            by_shape.setdefault((t, len(u)), []).append(u)
    print('Shader containers in the game files:')
    for kind, (files, n, uniq) in sorted(by_kind.items(), key=lambda x: -x[1][1]):
        print(f'  {kind:16s} {files:5d} files {n:7d} containers {len(uniq):6d} distinct')
    allu = set(exact)
    print(f'  all              {len(allu)} distinct shaders '
          f'({sum(1 for u in allu if by_shape and True)} total)')

    xsh = os.path.join(cache, 'shaders', 'shareable', f'{TITLE}.xsh')
    stored = read_xsh(xsh) if os.path.exists(xsh) else {}
    rows, counts = [], {'exact': 0, 'patched': 0, 'none': 0}
    for h, (t, u) in stored.items():
        if u in exact:
            where, how = exact[u][0], 'exact'
        else:
            where, how = '', 'none'
            for c in by_shape.get((t, len(u)), []):
                diff = sum(1 for i in range(0, len(u), 4) if u[i:i + 4] != c[i:i + 4])
                if diff <= max(2, len(u) // 16):
                    how, where = 'patched', exact[c][0]
                    break
        counts[how] += 1
        rows.append((how, 'vs' if t == 0 else 'ps', len(u) // 4, f'{h:016X}', where))
    print(f'\nStored shaders ({xsh}): {len(stored)}')
    for k, v in counts.items():
        print(f'  {k:8s} {v}')
    from collections import Counter
    for (how, where), n in Counter((r[0], r[4]) for r in rows).most_common(12):
        print(f'    {how:8s} {n:5d}  {where}')
    if listing:
        with open(listing, 'w') as f:
            for r in sorted(rows):
                f.write('\t'.join(map(str, r)) + '\n')


if __name__ == '__main__':
    main()
