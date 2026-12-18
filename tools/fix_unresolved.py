"""Suggest [functions] entries for a codegen log's unresolved branches (GRAW2_IMAGE picks the image).
fix_unresolved.py <codegen.log>

- "Unresolved b target T": T is a leaf with no .pdata, reached by a tail branch. Its end is the first unconditional
  blr / bctr / b at or past the furthest forward branch inside it (never past the next .pdata start).
- "cannot seal F" with an unresolved conditional branch inside F's .pdata neighbour: F ends in a call that never
  returns (catch funclets rethrow through 0x82295B90-style helpers) and the analyzer ran on into the next .pdata
  function. Pin F to its .pdata size.
Prints TOML lines with a comment each; review before pasting."""
import re, struct, sys, os
sys.path.insert(0, os.path.dirname(__file__))
from image import BASE, BIN, PDATA, PDATA_COUNT

d = open(BIN, "rb").read()
log = open(sys.argv[1], encoding="utf-8", errors="replace").read()
pd = sorted(struct.unpack_from(">II", d, PDATA - BASE + 8 * i) for i in range(PDATA_COUNT))
starts = [b for b, _ in pd]
size = {b: ((i >> 8) & 0x3FFFFF) * 4 for b, i in pd}
w = lambda a: struct.unpack_from(">I", d, a - BASE)[0]

def next_pdata(a):
    return next((s for s in starts if s > a), a + 0x1000)

def leaf_end(t):
    lim = next_pdata(t)
    far = t
    a = t
    while a < lim:
        x = w(a); op = x >> 26
        if op == 16:  # bc
            bd = x & 0xFFFC
            if bd & 0x8000: bd -= 0x10000
            if not x & 2: far = max(far, a + bd)
        elif op == 18:  # b
            li = x & 0x3FFFFFC
            if li & 0x2000000: li -= 0x4000000
            tgt = a + li if not x & 2 else li
            if t <= tgt < lim and not x & 1:
                far = max(far, tgt)
            elif a >= far and not x & 1:
                return a + 4
        elif x in (0x4E800020, 0x4E800420) and a >= far:  # blr / bctr
            return a + 4
        a += 4
    return lim

seen = set()
for t in re.findall(r"Unresolved b target 0x([0-9A-F]+)", log):
    t = int(t, 16)
    if t in seen: continue
    seen.add(t)
    e = leaf_end(t)
    print(f"0x{t:08X} = {{ end = 0x{e:08X} }}  # leaf, no .pdata, tail-branch target")
for f in re.findall(r"0x([0-9A-F]+) \(sub_[0-9A-F]+\) cannot seal", log):
    f = int(f, 16)
    if f in size and f not in seen:
        # Only those that have an unresolved conditional branch past their .pdata end.
        end = f + size[f]
        brs = [int(b, 16) for b in re.findall(r"Unresolved conditional branch to 0x[0-9A-F]+ from 0x([0-9A-F]+)", log)]
        # The seal report lists the open edges under the function ("  0xFROM -> 0xTO").
        blk = re.search(rf"0x{f:08X} \(sub_{f:08X}\) cannot seal[^\n]*\n((?:  0x[0-9A-F]+ -> 0x[0-9A-F]+\n)*)", log)
        if blk:
            brs += [int(b, 16) for b in re.findall(r"  0x([0-9A-F]+) ->", blk.group(1))]
        if any(end <= b < next_pdata(end) + 0x200 for b in brs):
            print(f"0x{f:08X} = {{ size = 0x{size[f]:X} }}  # ends in a call that never returns; keep its .pdata size")
