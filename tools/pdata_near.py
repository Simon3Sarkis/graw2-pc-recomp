"""List .pdata entries near an address: pdata_near.py <addr> [n]  (GRAW2_IMAGE picks the image)"""
import struct, sys
sys.path.insert(0, __import__('os').path.dirname(__file__))
from image import BASE, BIN, PDATA, PDATA_COUNT
d = open(BIN, 'rb').read()
a = int(sys.argv[1], 16); n = int(sys.argv[2]) if len(sys.argv) > 2 else 4
e = [struct.unpack_from('>II', d, PDATA - BASE + 8 * i) for i in range(PDATA_COUNT)]
e.sort()
idx = max(0, next((i for i, x in enumerate(e) if x[0] > a), len(e)) - n)
for b, info in e[idx: idx + 2 * n]:
    size = ((info >> 8) & 0x3FFFFF) * 4
    print(f"{b:08X}-{b + size:08X} size 0x{size:X} prolog {info & 0xFF} flags {info >> 30}")
