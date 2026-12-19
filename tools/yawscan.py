"""Find the player's camera yaw / pitch floats in a running graw2_campaign.exe (PLAN 7.3). Read-only.

yawscan.py LOG [--out DIR] [--watch GUESTADDR ...]  (--watch: 0x400 bytes around the address at each snap)
Waits for LOG (the run's log, as tools/run_script.ps1 names it, or a folder: its newest graw2_campaign_*.log),
reads the guest memory base from its "Guest memory arena mapped" line and the pid from the process that writes it,
then reads the committed guest memory (virtual 4 GB view) each time the log shows "memsnap X" (tests/input/
yaw_scan.txt), keeping only the floats still in the running:
  turn:  A->B changes by d, B->C still, C->D changes, D->E comes back (E ~ B), E->G any; "angle" when C->D ~ d too
  pitch: A..E still, E->F changes by p, F->G back (G ~ E)
Prints the candidates with their seven values (and writes them to DIR/candidates.txt with --out).
Opens the process with PROCESS_VM_READ | PROCESS_QUERY_INFORMATION only; never writes."""
import ctypes, ctypes.wintypes as wt, glob, os, re, sys, time
import numpy as np

a = sys.argv[1:]
out = None
watch = []
while '--watch' in a:
    i = a.index('--watch'); watch.append(int(a[i + 1], 16)); del a[i:i + 2]
if '--out' in a:
    i = a.index('--out'); out = a[i + 1]; del a[i:i + 2]
target = a[0]
t0 = time.time()

def find_log():
    if os.path.isdir(target):
        fs = [f for f in glob.glob(os.path.join(target, 'graw2_campaign_*.log')) if os.path.getmtime(f) >= t0 - 5]
        return max(fs, key=os.path.getmtime) if fs else None
    return target if os.path.exists(target) else None

log = None
while not log:
    log = find_log(); time.sleep(0.5)
print('log', log, flush=True)

class MBI(ctypes.Structure):
    _fields_ = [('BaseAddress', ctypes.c_ulonglong), ('AllocationBase', ctypes.c_ulonglong),
                ('AllocationProtect', wt.DWORD), ('PartitionId', wt.WORD), ('RegionSize', ctypes.c_ulonglong),
                ('State', wt.DWORD), ('Protect', wt.DWORD), ('Type', wt.DWORD)]
k = ctypes.WinDLL('kernel32', use_last_error=True)
k.OpenProcess.restype = wt.HANDLE
k.VirtualQueryEx.argtypes = [wt.HANDLE, ctypes.c_ulonglong, ctypes.POINTER(MBI), ctypes.c_size_t]
k.ReadProcessMemory.argtypes = [wt.HANDLE, ctypes.c_ulonglong, ctypes.c_void_p, ctypes.c_size_t,
                                ctypes.POINTER(ctypes.c_size_t)]
READABLE = {0x02, 0x04, 0x08, 0x20, 0x40, 0x80}

def campaign_pids():
    import subprocess
    r = subprocess.run(['tasklist', '/FI', 'IMAGENAME eq graw2_campaign.exe', '/FO', 'CSV', '/NH'],
                       capture_output=True, text=True).stdout
    return [int(l.split('","')[1]) for l in r.splitlines() if l.startswith('"graw2_campaign')]

base = pid = None
pos = 0
prev = None          # the last snap: {region guest offset: float array}
names = []

def read_snap(h):
    mbi = MBI(); addr = base; regions = {}
    while addr < base + 0x100000000:
        if not k.VirtualQueryEx(h, addr, ctypes.byref(mbi), ctypes.sizeof(mbi)): break
        size = mbi.RegionSize
        if mbi.State == 0x1000 and (mbi.Protect & 0xFF) in READABLE and not (mbi.Protect & 0x100):
            lo = max(addr, base); hi = min(addr + size, base + 0x100000000)
            buf = (ctypes.c_char * (hi - lo))(); got = ctypes.c_size_t()
            if k.ReadProcessMemory(h, lo, buf, hi - lo, ctypes.byref(got)) and got.value == hi - lo:
                regions[lo - base] = np.frombuffer(bytes(buf), dtype='>f4').astype(np.float32)
        addr += size
    return regions

class Cand:
    """Candidates per region: idx (float index) and the values so far (one row per snap)."""
    def __init__(self): self.r = {}   # region -> (idx, [vals...])
    def count(self): return sum(len(i) for i, _ in self.r.values())
    def add_snap(self, snap):
        for ga in list(self.r):
            idx, vals = self.r[ga]; arr = snap.get(ga)
            if arr is None or len(arr) <= (idx.max() if len(idx) else 0): del self.r[ga]; continue
            vals.append(arr[idx].astype(np.float64))
    def keep(self, fn):
        for ga in list(self.r):
            idx, vals = self.r[ga]
            v = np.array(vals)
            with np.errstate(invalid='ignore', over='ignore'):
                m = np.all(np.isfinite(v), axis=0) & fn(v)
            if not m.any(): del self.r[ga]; continue
            self.r[ga] = (idx[m], [x[m] for x in vals])
    def rows(self):
        for ga, (idx, vals) in self.r.items():
            v = np.array(vals)
            for k_, i in enumerate(idx):
                yield ga + 4 * int(i), list(v[:, k_])

turnc = Cand(); pitchc = Cand()
still_mask = {}

def step(name, snap):
    n = len(names) - 1   # B = 1 ... G = 6
    if n == 1:
        for ga, b in snap.items():
            a = prev.get(ga)
            if a is None or len(a) != len(b): continue
            with np.errstate(invalid='ignore', over='ignore'):
                d = np.abs(b - a)
                sel = np.isfinite(d) & (d > 0.02) & (d < 7.0) & (np.abs(a) < 1e5)
                still_mask[ga] = np.isfinite(b) & (np.abs(b - a) < 2e-3) & (np.abs(b) < 1e5)
            idx = np.nonzero(sel)[0]
            if len(idx): turnc.r[ga] = (idx, [a[idx].astype(np.float64), b[idx].astype(np.float64)])
        return
    turnc.add_snap(snap)
    if n == 2: turnc.keep(lambda v: np.abs(v[2] - v[1]) < 1e-4)
    if n == 3: turnc.keep(lambda v: np.abs(v[3] - v[2]) > 0.3 * np.abs(v[1] - v[0]))
    if n == 4: turnc.keep(lambda v: np.abs(v[4] - v[1]) < 0.35 * np.abs(v[1] - v[0]))
    if 2 <= n <= 4:
        for ga in list(still_mask):
            b = snap.get(ga); a = prev.get(ga)
            if b is None or a is None or len(b) != len(still_mask[ga]): del still_mask[ga]; continue
            with np.errstate(invalid='ignore', over='ignore'):
                still_mask[ga] &= (np.abs(b - a) < 2e-3)
    if n == 5:
        for ga, m in still_mask.items():
            b = snap.get(ga); a = prev.get(ga)
            if b is None or a is None or len(b) != len(m): continue
            with np.errstate(invalid='ignore', over='ignore'):
                d = np.abs(b - a); sel = m & (d > 0.02) & (d < 3.0)
            idx = np.nonzero(sel)[0]
            if len(idx): pitchc.r[ga] = (idx, [a[idx].astype(np.float64), b[idx].astype(np.float64)])
        still_mask.clear()
    if n == 6:
        pitchc.add_snap(snap)
        pitchc.keep(lambda v: (v[2] - v[1]) * (v[1] - v[0]) < 0)

while True:
    with open(log, 'r', encoding='utf-8', errors='replace') as f:
        f.seek(pos); chunk = f.read(); pos = f.tell()
    for line in chunk.splitlines():
        m = re.search(r'Guest memory arena mapped: virtual base 0x([0-9A-Fa-f]+)', line)
        if m:
            base = int(m.group(1), 16)
            pids = campaign_pids()
            pid = pids[-1] if pids else None
            print(f'base {base:X} pid {pid}', flush=True)
        m = re.search(r'input_script: .*: memsnap (\w+)', line)
        if m and pid:
            name = m.group(1); t = time.time()
            h = k.OpenProcess(0x410, False, pid)
            snap = read_snap(h); k.CloseHandle(h)
            names.append(name)
            for w in watch:
                for ga, arr in snap.items():
                    if ga <= w < ga + 4 * len(arr):
                        o = (w - ga) // 4; lo = max(0, o - 128); hi = min(len(arr), o + 128)
                        raw = arr[lo:hi].astype('>f4').view('>u4')
                        with open(os.path.join(out or '.', f'watch_{w:08X}_{name}.txt'), 'w') as f:
                            for j in range(0, hi - lo, 4):
                                f.write(f'{ga + 4 * (lo + j):08X} ' + ' '.join(f'{int(x):08X}' for x in raw[j:j + 4]) + '  ' +
                                        ' '.join(f'{float(x):12.5g}' for x in arr[lo + j:lo + j + 4]) + '\n')
            if prev is not None: step(name, snap)
            prev = snap
            mb = sum(r.nbytes for r in snap.values()) / 2**20
            print(f'snap {name}: {len(snap)} regions, {mb:.0f} MB in {time.time() - t:.1f} s; turn {turnc.count()}, '
                  f'pitch {pitchc.count()}, still {sum(int(x.sum()) for x in still_mask.values())}', flush=True)
    if len(names) >= 7 or re.search(r'input_script: .*: quit', chunk):
        break
    time.sleep(0.05)

lines = []
for kind, c in (('turn', turnc), ('pitch', pitchc)):
    rows = sorted(c.rows())
    print(f'{kind} candidates: {len(rows)}')
    for addr, v in rows:
        tag = ''
        if kind == 'turn' and abs((v[3] - v[2]) - (v[1] - v[0])) < 0.35 * abs(v[1] - v[0]): tag = ' angle'
        lines.append(f'{kind} {addr:08X} ' + ' '.join(f'{x:10.4f}' for x in v) + tag)
for row in lines[:200]:
    print(row)
if out:
    os.makedirs(out, exist_ok=True)
    open(os.path.join(out, 'candidates.txt'), 'w').write('\n'.join(lines) + '\n')
