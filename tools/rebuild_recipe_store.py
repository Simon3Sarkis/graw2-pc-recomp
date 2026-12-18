"""Rebuild a shader store from the current recipe (src/graw2_shader_prep.inc) plus chosen shaders of other stores.

  python tools/rebuild_recipe_store.py <out folder> <hash,hash,...> <store folders...>

Writes <out>/shaders/shareable/555307F0.xsh (the recipe's recorded shaders + the listed ones, microcode taken
from the given stores) and 555307F0.fbo.vk.xpso (the recipe's recorded fbo pipelines and its stencil variants).
Then `make_shader_prep.py <out>` regenerates the recipe with exactly those additions (the variants stay
variants: the generator reads the current list before writing). Used to add the few shaders the game makes
while running that only offline-mode runs record (NOTES 21).
"""
import glob
import os
import re
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TITLE = '555307F0'


def inc_bytes(text, name):
    m = re.search(name + r'\[\] = \{(.*?)\};', text, re.S)
    return bytes(int(x, 16) for x in re.findall(r'0x([0-9A-F]{2})', m.group(1))) if m else b''


def main():
    out, extra, stores = sys.argv[1], sys.argv[2], sys.argv[3:]
    text = open(os.path.join(ROOT, 'src', 'graw2_shader_prep.inc')).read()
    recorded = text.split('kPrepFileShaders')[0]
    want = {int(h, 16) for h in re.findall(r'\{0x([0-9A-F]{16})ull,', recorded.split('kPrepShaders[] = {')[1])}
    want |= {int(h, 16) for h in extra.split(',') if h}
    found, header = {}, None
    for src in stores:
        for path in glob.glob(os.path.join(src, '**', f'{TITLE}.xsh'), recursive=True):
            try:
                d = open(path, 'rb').read()
            except OSError:
                continue
            if d[:4] != b'XESH' or (header and d[:8] != header):
                continue
            header = header or d[:8]
            q = 8
            while q + 12 <= len(d):
                h, w = struct.unpack('<QI', d[q:q + 12])
                n = w & 0x7FFFFFFF
                if h in want and h not in found:
                    found[h] = d[q:q + 12 + n * 4]
                q += 12 + n * 4
    missing = want - set(found)
    print(f'{len(found)} of {len(want)} shaders found' + (f'; missing {[hex(h) for h in missing]}' if missing else ''))
    folder = os.path.join(out, 'shaders', 'shareable')
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, f'{TITLE}.xsh'), 'wb') as f:
        f.write(header + b''.join(found[h] for h in sorted(found)))
    xpso = inc_bytes(text, 'kPrepXpsoHeaderFbo')
    pipelines = inc_bytes(text, 'kPrepPipelinesFbo') + inc_bytes(text, 'kPrepPipelinesFboVariants')
    with open(os.path.join(folder, f'{TITLE}.fbo.vk.xpso'), 'wb') as f:
        f.write(xpso + pipelines)
    print(f'{len(pipelines) // 68} fbo pipeline records')


if __name__ == '__main__':
    main()
