"""Find CRT setjmp/longjmp candidates in a dumped XEX image by their f14-f31 save/restore, plus whether the
.pdata covers them. find_crt.py <dump .bin> (load address taken from the file name)"""
import re, struct, sys

path = sys.argv[1]
base = int(re.search(r"_([0-9A-Fa-f]{8})_[0-9A-Fa-f]{8}\.bin$", path).group(1), 16)
d = open(path, "rb").read()
words = struct.unpack(f">{len(d) // 4}I", d[: len(d) // 4 * 4])

def scan(op, label):
    # op: primary opcode (54 stfd, 50 lfd). Look for f14 then f15..f31 with the same base register in 40 words.
    for i, w in enumerate(words):
        if w >> 26 == op and (w >> 21) & 31 == 14:
            ra = (w >> 16) & 31
            seen = {14}
            for w2 in words[i + 1 : i + 40]:
                if w2 >> 26 == op and (w2 >> 16) & 31 == ra:
                    seen.add((w2 >> 21) & 31)
            if len(seen) >= 18:
                print(f"{label}: f14-f31 via r{ra} at 0x{base + 4 * i:08X}")

scan(54, "save (setjmp-like)")
scan(50, "restore (longjmp-like)")

# setjmp start: the hook check (lis r4 / lwz r0 / cmpwi r0,0 / mtctr r0 / bnectr) right before mflr/mfcr/stfd f14,0(r3);
# end: the first blr after it. longjmp: the .pdata function holding the lfd f14,0(r7).
pd = None
pe = struct.unpack_from("<I", d, 0x3C)[0]
n = struct.unpack_from("<H", d, pe + 6)[0]; opt = struct.unpack_from("<H", d, pe + 20)[0]
for i in range(n):
    o = pe + 24 + opt + 40 * i
    if d[o:o + 8].split(b"\0")[0] == b".pdata":
        vs, va = struct.unpack_from("<II", d, o + 8); pd = (va, vs)
funcs = []
for i in range(pd[1] // 8):
    b, info = struct.unpack_from(">II", d, pd[0] + 8 * i)
    funcs.append((b, ((info >> 8) & 0x3FFFFF) * 4))
for i, w in enumerate(words):
    if w == 0xD9C30000 and words[i - 7] >> 16 == 0x3C80 and words[i - 3] == 0x4C820420:
        s = i - 7
        e = next(j for j in range(i, i + 400) if words[j] == 0x4E800020)
        cov = [f for f in funcs if f[0] <= base + 4 * s < f[0] + f[1]]
        print(f"setjmp 0x{base + 4 * s:08X} size 0x{4 * (e + 1 - s):X} pdata={'yes' if cov else 'no'}")
    if w == 0xC9C70000:
        cov = [f for f in funcs if f[0] <= base + 4 * i < f[0] + f[1]]
        if cov:
            print(f"longjmp 0x{cov[0][0]:08X} size 0x{cov[0][1]:X} (pdata)")
