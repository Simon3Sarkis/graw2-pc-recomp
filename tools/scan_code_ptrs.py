"""List code addresses built with lis/addi in code that are not registered functions
and look like function starts. scan_code_ptrs.py <bin> <init.cpp>   (GRAW2_IMAGE picks the image)

A small register tracker runs over each .pdata function in address order: `lis rD` sets rD's high half,
`addi rX,rD,lo` with a tracked rD gives an address. Writes to a register forget it; a call (`bl`) forgets
the volatile registers (r0, r3-r12) but keeps r14-r31, because big table-building functions hoist the
`lis` of callee-saved registers far ahead of their `addi` (GRAW 2 campaign 0x822D3xxx-0x822D6xxx: across
calls, hundreds of instructions apart). Branches don't reset it (the tables are built in straight code);
a register written on another path only costs a false candidate, which pick_missed.py then filters."""
import re, struct, sys
data = open(sys.argv[1], "rb").read()
from image import CODE_LO, CODE_HI, BASE, PDATA, PDATA_COUNT
known = set(int(m, 16) for m in re.findall(r'\{ 0x([0-9A-F]{8}), (?:sub_|rexcrt_|__imp__)', open(sys.argv[2]).read()))
def w(a): return struct.unpack_from('>I', data, a - BASE)[0]

# Instructions that write the register in bits 21-25 (rD) or 16-20 (rA).
STORES = {36, 37, 38, 39, 44, 45, 47, 52, 53, 54, 55, 62}   # stw stwu stb stbu sth sthu stmw stfs stfsu stfd stfdu std
RA_DEST = {20, 21, 23, 24, 25, 26, 27, 28, 29, 30}           # rlwimi rlwinm rlwnm ori oris xori xoris andi. andis. rld*
X_RA_DEST = {28, 60, 124, 284, 316, 412, 444, 476, 24, 536, 792, 824, 26, 58, 954, 922, 986, 27, 539, 794, 413}
#            and andc nor eqv xor orc or nand slw srw sraw srawi cntlzw cntlzd extsb extsh extsw sld srd srad sradi

def written(x):
    op = x >> 26; rd = (x >> 21) & 31; ra = (x >> 16) & 31
    if op in STORES or op in (16, 17, 18, 19, 10, 11, 0): return ()
    if op in RA_DEST: return (ra,)
    if op == 31:
        xo = (x >> 1) & 0x3FF
        if xo in X_RA_DEST: return (ra,)
        if xo in (151, 183, 215, 247, 407, 439, 662, 918, 149, 181, 663, 695, 727, 759, 983, 0, 32, 144, 467):
            return ()  # X-form stores, cmp/cmpl, mtcrf, mtspr
        if xo in (55, 119, 311, 375, 567, 631):  # load with update: rD and rA
            return (rd, ra)
        return (rd,)
    if op in (33, 35, 41, 43, 49, 51, 59, 63, 4): return (rd, ra) if op in (33, 35, 41, 43) else ()
    return (rd,)

ranges = []
for i in range(PDATA_COUNT):
    b, info = struct.unpack_from('>II', data, PDATA - BASE + i * 8)
    if b: ranges.append((b, b + ((info >> 8) & 0x3FFFFF) * 4))
ranges.sort()

found = {}
for lo_pc, hi_pc in ranges:
    hi_of = {}
    for pc in range(lo_pc, min(hi_pc, CODE_HI), 4):
        x = w(pc); op = x >> 26
        if op == 15 and not (x >> 16) & 31:  # lis rD,imm
            hi_of[(x >> 21) & 31] = (x & 0xFFFF) << 16
            continue
        if op == 14 and (x >> 16) & 31 in hi_of:  # addi rX,rD,imm
            lo = x & 0xFFFF; lo -= 0x10000 if lo & 0x8000 else 0
            t = (hi_of[(x >> 16) & 31] + lo) & 0xFFFFFFFF
            # Byte-offset jump tables build their base label the same way (lis/addi r12, add r12,r12,r0,
            # mtctr r12): a label inside a function, not a function start.
            jt = any(w(pc + 4 * j) & 0xFC1FFFFF == 0x7C0903A6 for j in range(1, 4) if pc + 4 * j < CODE_HI)
            if CODE_LO <= t < CODE_HI and t % 4 == 0 and t not in known and not jt:
                found.setdefault(t, pc)
        if op == 18 and x & 1:  # bl: volatile registers are gone
            for r in (0, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12): hi_of.pop(r, None)
            continue
        if op == 19 and x & 1:  # bclrl / bcctrl
            for r in (0, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12): hi_of.pop(r, None)
            continue
        for r in written(x): hi_of.pop(r, None)

for t in sorted(found):
    first, prev = w(t), w(t - 4)
    if first >> 24 == 0x82 or first >> 26 == 0: continue  # jump table / data, not code
    boundary = prev in (0x4E800020, 0x4E800420, 0, 0x48000004) or prev >> 26 == 18
    if boundary: print(f"{t:08X} ref={found[t]:08X} first_ins={first:08X}")
