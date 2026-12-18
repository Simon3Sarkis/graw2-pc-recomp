"""Layout of one decrypted GRAW 2 code image, read from its `rexgluerd dump-xex` output (tools/sections.py).
Shared by the disassembly and scanner tools. Pick the image with the GRAW2_IMAGE environment variable:
  front (default.xex, the default), rel (GRAW2Xbox 360_Release.xex), yeti (Yeti_Final_Xenon.xex),
  ai (AI_X360_F.xex, the campaign's DLL), auth (Xbox360AuthenticationSystem.xex)."""
import glob, os, re, struct

_DIRS = {"front": "work/xexdump", "rel": "work/xexdump_rel", "yeti": "work/xexdump_yeti",
         "ai": "work/xexdump_ai", "auth": "work/xexdump_auth"}
NAME = os.environ.get("GRAW2_IMAGE", "front")
_root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
_PREFIX = {"front": "default_", "yeti": "Yeti_", "ai": "AI_", "rel": "GRAW2", "auth": ""}
BIN = sorted(glob.glob(os.path.join(_root, _DIRS[NAME], _PREFIX[NAME] + "*.bin")))[0]  # work/xexdump holds several images
BASE = int(re.search(r"_([0-9A-Fa-f]{8})_[0-9A-Fa-f]{8}\.bin$", BIN).group(1), 16)

_d = open(BIN, "rb").read(0x2000)
_pe = struct.unpack_from("<I", _d, 0x3C)[0]
_n = struct.unpack_from("<H", _d, _pe + 6)[0]
_opt = struct.unpack_from("<H", _d, _pe + 20)[0]
SECTIONS = []
for _i in range(_n):
    _o = _pe + 24 + _opt + 40 * _i
    _name = _d[_o:_o + 8].split(b"\0")[0].decode("latin1")
    _vsize, _va = struct.unpack_from("<II", _d, _o + 8)
    _flags = struct.unpack_from("<I", _d, _o + 36)[0]
    SECTIONS.append((_name, BASE + _va, BASE + _va + _vsize, _flags))
_p = [s for s in SECTIONS if s[0] == ".pdata"][0]
PDATA, PDATA_COUNT = _p[1], (_p[2] - _p[1]) // 8
_code = [s for s in SECTIONS if s[3] & 0x20000000]
# Executable sections (.text, and BINK in the Red Storm exes): one range from the first to the last.
CODE_LO, CODE_HI = min(s[1] for s in _code), max(s[2] for s in _code)
