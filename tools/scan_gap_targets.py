"""Branch targets outside every .pdata function: `b`/`bl` (relative) targets that no .pdata entry covers and
that are not registered functions yet, starting right after a boundary (zero word, blr, bctr or b).
These are the small no-.pdata stubs (tail-call wrappers) the analyzer reports as "Unresolved b target".
scan_gap_targets.py <bin> <init.cpp>   (GRAW2_IMAGE picks the image) -> TOML [functions] lines on stdout."""
import bisect, re, struct, sys
from image import BASE, CODE_LO, CODE_HI, PDATA, PDATA_COUNT
data = open(sys.argv[1], 'rb').read()
known = set(int(m, 16) for m in re.findall(r'\{ 0x([0-9A-F]{8}), (?:sub_|rexcrt_|__imp__)', open(sys.argv[2]).read()))
def w(a): return struct.unpack_from('>I', data, a - BASE)[0]
ranges = []
for i in range(PDATA_COUNT):
    b, info = struct.unpack_from('>II', data, PDATA - BASE + i * 8)
    if b: ranges.append((b, b + ((info >> 8) & 0x3FFFFF) * 4))
ranges.sort(); starts = [r[0] for r in ranges]
def in_pdata(a):
    i = bisect.bisect_right(starts, a) - 1
    return i >= 0 and ranges[i][0] <= a < ranges[i][1]
found = {}
for pc in range(CODE_LO, CODE_HI, 4):
    x = w(pc)
    if x >> 26 != 18 or x & 2: continue
    off = x & 0x03FFFFFC
    if off & 0x02000000: off -= 0x04000000
    t = (pc + off) & 0xFFFFFFFF
    if not (CODE_LO <= t < CODE_HI) or t in known or in_pdata(t): continue
    # A branch from close by is a loop inside a hand-written no-.pdata routine (strchr at 0x824B5580), or `b .`.
    if abs(t - pc) < 0x400: continue
    prev = w(t - 4)
    if prev in (0, 0x4E800020, 0x4E800420) or (prev >> 26 == 18 and not prev & 1):
        found.setdefault(t, pc)
for t in sorted(found):
    print(f"0x{t:08X} = {{}}  # no .pdata, branch target from 0x{found[t]:08X}")
