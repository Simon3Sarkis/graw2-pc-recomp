"""Generate src/graw2_shader_prep.inc: what GRAW 2 needs to build its shaders before the first frame.

The port keeps a shader store (cache/shaders/shareable: 555307F0.xsh = guest shaders,
555307F0.<fbo|fsi>.vk.xpso = pipeline descriptions). At start the SDK builds every stored pipeline.
A new player starts with an empty store, so each shader and pipeline is built the first time a scene
shows it. This tool reads the stores of test and play sessions and writes a recipe both programs
follow at start (src/graw2_shader_prep.cpp):

- each shader: where its microcode is in the player's own game (one of the program images, or a loose
  file: the campaign's newYetiShadersX360.sdf), the few words the game rewrites at run time (vertex
  fetch instructions, set from each mesh's vertex layout), and the hash the rebuilt microcode must have;
- each pipeline description whose shaders can all be rebuilt (render states and shader hashes).

The front end (default.xex) and the campaign (Yeti_Final_Xenon.xex + AI_X360_F.xex) share title ID
555307F0 and so one store. Each program rebuilds the shaders of its own image(s) and of the loose files,
and adds every pipeline whose shaders are then in the store.

No game files or microcode go into the output: the game reads them from the player's copy and checks
each rebuilt shader against its hash.

Inputs:
  work/xexdump/<program>_*.bin   decrypted program images (rexgluerd dump-xex)
  game/                          the extracted disc
  <stores>...                    folders searched for 555307F0.xsh / 555307F0.*.vk.xpso
Usage: python tools/make_shader_prep.py work/cache [more store folders...]
       python tools/make_shader_prep.py --file-shaders
           rewrite only the last section: every other shader in the game files (containers in the program
           images and the loose .sdf), for the offline shader mode (graw2_prepare_all_shaders)

Stencil variants: the game draws the same shaders and states with a few stencil settings (stencil test on,
3 sets of ops), and which of them a scene asks for depends on play. Every recorded pipeline with the stencil
test on also gets its other stencil sets as a second list (kPrepPipelinesFboVariants; the game adds them
unless graw2_prep_stencil_variants is off). Measured on cold round 4: 26 of its 42 new pipelines.
"""
import glob
import os
import struct
import sys

import numpy as np
import xxhash

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from shader_inventory import containers  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TITLE = '555307F0'
PIPELINE_RECORD = 68  # PipelineStoredDescription: description hash (8) + PipelineDescription (60)
MAX_PATCHED_FRACTION = 0.25  # more rewritten words than this: not the same shader
RAW_MAX_PATCHED_FRACTION = 0.5  # runtime-made shaders: most words must still come from the player's files
# Program images: (program id used in the .inc, dump file prefix, guest base). 0 front end, 1 YETI exe, 2 AI DLL.
IMAGES = [(0, 'default_', 0x82000000), (1, 'Yeti_Final_Xenon_', 0x82000000), (2, 'AI_X360_F_', 0x88000000)]
LOOSE_FILES = ['newYetiShadersX360.sdf']


def file_shader_section(sources, blobs, used_hashes):
    """Every shader container in the program images and loose files that no recorded run used, for the SDK's
    offline pipeline mode (vulkan_offline_pipelines), which gives each stored shader its pipeline libraries
    at start. Same PrepShader rows (no patches: the SDK reads vertex fetch words at the draw)."""
    rows, seen = [], set(used_hashes)
    for si, d in enumerate(blobs):
        for o, t, u in containers(d):
            h = xxhash.xxh3_64_intdigest(u)
            if h in seen:
                continue
            seen.add(h)
            rows.append((h, t, si, o, len(u) // 4))
    rows.sort()
    lines = [f'// Every other shader in the game files ({len(rows)}): graw2_prepare_all_shaders.',
             'constexpr PrepShader kPrepFileShaders[] = {']
    lines += [f'    {{0x{h:016X}ull, {t}, {si}, {o}, {n}, 0, 0}},' for h, t, si, o, n in rows]
    if not rows:
        lines.append('    {0, 0, 0, 0, 0, 0, 0},')
    lines += ['};', f'constexpr size_t kPrepFileShaderCount = {len(rows)};']
    return lines


def load_sources():
    sources, blobs = [], []
    for prog, prefix, base in IMAGES:
        found = glob.glob(os.path.join(ROOT, 'work', 'xexdump', prefix + '*.bin'))
        if not found:
            sys.exit(f'missing work/xexdump/{prefix}*.bin (rexgluerd dump-xex)')
        sources.append((0, prog, base))
        blobs.append(open(found[0], 'rb').read())
    for rel in LOOSE_FILES:
        sources.append((1, rel, 0))
        blobs.append(open(os.path.join(ROOT, 'game', rel), 'rb').read())
    return sources, blobs


def update_file_shaders_only():
    """--file-shaders: rewrite only the kPrepFileShaders section of the existing .inc."""
    import re
    path = os.path.join(ROOT, 'src', 'graw2_shader_prep.inc')
    text = open(path).read()
    m = re.search(r'constexpr PrepShader kPrepShaders\[\] = \{(.*?)\};', text, re.S)
    used = {int(x, 16) for x in re.findall(r'\{0x([0-9A-F]{16})ull', m.group(1))}
    sources, blobs = load_sources()
    section = '\n'.join(file_shader_section(sources, blobs, used)) + '\n'
    text = re.sub(r'// Every other shader in the game files.*?kPrepFileShaderCount = \d+;\n', '', text, flags=re.S)
    with open(path, 'w', newline='\n') as f:
        f.write(text + section)
    print(section.splitlines()[0])


def main():
    stores = sys.argv[1:]
    if not stores:
        sys.exit(__doc__)

    # Stores made with the stencil variants on hold them too: those stay variants (the switch must still mean
    # "recorded pipelines only"), so read the current variant list before anything is overwritten.
    known_variants = set()
    old = os.path.join(ROOT, 'src', 'graw2_shader_prep.inc')
    if os.path.exists(old):
        import re
        m = re.search(r'kPrepPipelinesFboVariants\[\] = \{(.*?)\};', open(old).read(), re.S)
        if m:
            data = bytes(int(x, 16) for x in re.findall(r'0x([0-9A-F]{2})', m.group(1)))
            known_variants = {data[i:i + PIPELINE_RECORD] for i in range(0, len(data) - PIPELINE_RECORD + 1,
                                                                         PIPELINE_RECORD)}

    shaders, xsh_header = {}, None
    pipelines, xpso_headers = {'fbo': {}, 'fsi': {}}, {}
    for src in stores:
        for path in glob.glob(os.path.join(src, '**', f'{TITLE}.xsh'), recursive=True):
            d = open(path, 'rb').read()
            if d[:4] != b'XESH':
                continue
            if xsh_header is None:
                xsh_header = d[:8]
            elif d[:8] != xsh_header:
                print(f'skipped {path}: other shader storage version')
                continue
            q = 8
            while q + 12 <= len(d):
                h, w = struct.unpack('<QI', d[q:q + 12])
                n = w & 0x7FFFFFFF
                if q + 12 + n * 4 > len(d):
                    break
                shaders[h] = (w >> 31, d[q + 12:q + 12 + n * 4])
                q += 12 + n * 4
        for path in glob.glob(os.path.join(src, '**', f'{TITLE}.*.vk.xpso'), recursive=True):
            kind = 'fsi' if '.fsi.' in os.path.basename(path) else 'fbo'
            d = open(path, 'rb').read()
            if d[:4] != b'XEPS':
                continue
            header = xpso_headers.setdefault(kind, d[:12])
            if d[:12] != header:
                print(f'skipped {path}: other pipeline storage version')
                continue
            for i in range(12, len(d) - PIPELINE_RECORD + 1, PIPELINE_RECORD):
                record = d[i:i + PIPELINE_RECORD]
                if kind == 'fbo' and record in known_variants:
                    continue
                pipelines[kind][record[:8]] = record
    if xsh_header is None:
        sys.exit('no shader store found')

    # Sources: (kind 0 image / 1 loose file, program id or game path).
    sources, blobs = load_sources()
    by_shape = {}  # (type, dwords) -> [(source, byte offset, words)]
    for si, d in enumerate(blobs):
        for o, t, u in containers(d):
            by_shape.setdefault((t, len(u) // 4), []).append((si, o, u))

    # Each stored shader: the location with the fewest rewritten words; loose files before images
    # (any program can read a loose file; an image only its own program).
    recipes = {}
    for h, (t, ucode) in shaders.items():
        want = np.frombuffer(ucode, dtype='>u4')
        n = len(want)
        best = None
        for si, o, u in by_shape.get((t, n), []):
            diff = np.nonzero(np.frombuffer(u, dtype='>u4') != want)[0]
            if len(diff) > MAX_PATCHED_FRACTION * n:
                continue
            key = (len(diff), -sources[si][0])
            if best is None or key < best[0]:
                best = (key, si, o, [(int(i), int(want[i])) for i in diff])
        if best is None:
            continue
        _, si, o, patches = best
        rebuilt = bytearray(blobs[si][o:o + n * 4])
        for i, v in patches:
            rebuilt[i * 4:i * 4 + 4] = struct.pack('>I', v)
        assert xxhash.xxh3_64_intdigest(bytes(rebuilt)) == h
        recipes[h] = (t, si, o, n, patches)

    # Shaders the game makes while running (the D3D runtime's clears and resolves, YETI's generated
    # variants): raw microcode in a program image or inside a loose file's shader, no container of their
    # own; some with a few instruction words set at run time. The bulk must come from the player's files.
    for h, (t, ucode) in shaders.items():
        if h in recipes:
            continue
        want = np.frombuffer(ucode, dtype='>u4')
        n = len(want)
        best = None
        for si in range(len(blobs)):
            d = blobs[si]
            words = np.frombuffer(d[:len(d) // 4 * 4], dtype='>u4')
            if len(words) < n:
                continue
            diffs = np.zeros(len(words) - n + 1, dtype=np.int32)
            for k in range(n):
                diffs += words[k:len(words) - n + 1 + k] != want[k]
            i = int(diffs.argmin())
            if diffs[i] <= RAW_MAX_PATCHED_FRACTION * n and (best is None or diffs[i] < best[0]):
                best = (int(diffs[i]), si, i * 4)
        if best is None:
            continue
        _, si, o = best
        have = np.frombuffer(blobs[si][o:o + n * 4], dtype='>u4')
        patches = [(int(i), int(want[i])) for i in np.nonzero(have != want)[0]]
        rebuilt = bytearray(blobs[si][o:o + n * 4])
        for i, v in patches:
            rebuilt[i * 4:i * 4 + 4] = struct.pack('>I', v)
        assert xxhash.xxh3_64_intdigest(bytes(rebuilt)) == h
        recipes[h] = (t, si, o, n, patches)

    out_pipelines = {}
    for kind, records in pipelines.items():
        kept = []
        for record in records.values():
            vs, _, ps, _ = struct.unpack('<QQQQ', record[8:40])
            if vs in recipes and (ps == 0 or ps in recipes):
                kept.append(record)
        out_pipelines[kind] = sorted(kept)

    # Stencil variants of the kept fbo pipelines (see the module doc). Description words: render pass key
    # at 40, state words at 44 and 48 (stencil: word 44 bits 19-31, word 48 bits 0-11).
    st_w0, st_w1 = 0xFFF80000, 0x00000FFF
    kept_bodies = {r[8:] for r in out_pipelines['fbo']}
    configs = sorted({(struct.unpack_from('<I', r, 44)[0] & st_w0, struct.unpack_from('<I', r, 48)[0] & st_w1)
                      for r in out_pipelines['fbo'] if (struct.unpack_from('<I', r, 44)[0] >> 19) & 1})
    variants = {}
    for r in out_pipelines['fbo']:
        w0, w1 = struct.unpack_from('<II', r, 44)
        if not (w0 >> 19) & 1:
            continue
        for a, b in configs:
            body = bytearray(r[8:])
            struct.pack_into('<II', body, 36, (w0 & ~st_w0) | a, (w1 & ~st_w1) | b)
            body = bytes(body)
            if body not in kept_bodies:
                variants[body] = struct.pack('<Q', xxhash.xxh3_64_intdigest(body)) + body
    variants = sorted(variants.values())

    lines = [
        '// Generated by tools/make_shader_prep.py: do not edit. No game data: shader hashes, where each',
        '// shader is in the game, the words the game rewrites at run time, and pipeline descriptions',
        '// (render states). See src/graw2_shader_prep.cpp.',
        f'// {len(recipes)} of {len(shaders)} stored shaders, '
        + ', '.join(f'{k} {len(v)} of {len(pipelines[k])} pipelines' for k, v in out_pipelines.items()),
        f'// + {len(variants)} stencil variants of the fbo pipelines ({len(configs)} stencil sets)',
        '',
        '// kind 0: program image (program: 0 front end, 1 YETI exe, 2 AI DLL; base); kind 1: loose game file.',
        'constexpr PrepSource kPrepSources[] = {',
    ]
    for kind, what, base in sources:
        if kind == 0:
            lines.append(f'    {{0, {what}, 0x{base:08X}u, ""}},')
        else:
            lines.append(f'    {{1, 0, 0, "game:\\\\{what}"}},')
    lines += ['};', '']
    patch_list = []
    lines.append('constexpr PrepShader kPrepShaders[] = {')
    for h, (t, si, o, n, patches) in sorted(recipes.items()):
        lines.append(f'    {{0x{h:016X}ull, {t}, {si}, {o}, {n}, {len(patch_list)}, {len(patches)}}},')
        patch_list += patches
    lines += ['};', '', 'constexpr PrepPatch kPrepPatches[] = {']
    for i in range(0, len(patch_list), 6):
        lines.append('    ' + ' '.join(f'{{{w}, 0x{v:08X}}},' for w, v in patch_list[i:i + 6]))
    if not patch_list:
        lines.append('    {0, 0},')
    lines += ['};', '']

    def byte_array(name, data):
        lines.append(f'constexpr uint8_t {name}[] = {{')
        for i in range(0, len(data), 20):
            lines.append('    ' + ' '.join(f'0x{b:02X},' for b in data[i:i + 20]))
        lines.append('};')

    byte_array('kPrepXshHeader', xsh_header)
    for kind in ('fbo', 'fsi'):
        cap = kind.capitalize()
        byte_array(f'kPrepXpsoHeader{cap}', xpso_headers.get(kind, b'XEPS' + b'\0' * 8))
        byte_array(f'kPrepPipelines{cap}', b''.join(out_pipelines[kind]) or b'\0')
        lines.append(f'constexpr size_t kPrepPipelineCount{cap} = {len(out_pipelines[kind])};')
    byte_array('kPrepPipelinesFboVariants', b''.join(variants) or b'\0')
    lines.append(f'constexpr size_t kPrepPipelineCountFboVariants = {len(variants)};')
    lines += file_shader_section(sources, blobs, recipes.keys())
    out = os.path.join(ROOT, 'src', 'graw2_shader_prep.inc')
    with open(out, 'w', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')
    print(lines[3]); print(lines[4])
    from collections import Counter
    print('by source:', dict(Counter(sources[r[1]][1] for r in recipes.values())))
    missing = [h for h in shaders if h not in recipes]
    print(f'{len(missing)} stored shaders not found in the game files (made by the game while running):',
          ' '.join(f'{h:016X}/{"vp"[shaders[h][0]]}{len(shaders[h][1]) // 4}' for h in missing[:20]))


if __name__ == '__main__':
    if sys.argv[1:] == ['--file-shaders']:
        update_file_shaders_only()
    else:
        main()
