"""Arm the SDK's guest write watch on the campaign camera's pitch angle while a run goes on (PLAN 7.3). Read-only.

armwatch.py LOGDIR WATCHFILE [source | proj]
With "proj": the watch goes on the first matrix shaped as a projection (x 0 0 0 / 0 y 0 0 / 0 0 z +-1 / 0 0 w 0, x / y
or y / x = 16/9; all are listed in work/armwatch_projshape.txt), to find who builds the view's projection (PLAN 7.6).
The camera object comes from the AI hook's log line "graw2: camera object at ..." when there is one.
With "source": the watch goes on the matrix the pitch is worked out from instead. The AI DLL's sub_88222070 copies
0x40 bytes from (the aimed object) + 0x380 to (camera) + 0x1F0, i.e. the pitch's address + 0x120, before it calls the
pitch writer sub_8821F350 (NOTES 33): the other heap copy of those 16 floats is the source; its first float is watched.
Waits for the newest graw2_campaign_*.log in LOGDIR, takes the guest base and the pid as tools/yawscan.py does, and
reads the committed guest memory at the script's "memsnap H" and "memsnap I" (tests/input/pitch_watch.txt: I is after
a 13 degree look up from level; at the first one, 1.6 degrees, the angle and its sine can't be told apart). The camera node's forward vector is at 0x40281F80 in every mission-0 run, so its z gives the
pitch: the heap float that was 0 at H and is -asin(z) at I (to 3e-4; the matrices hold -sin, 0.002 off),
with sin(yaw) / -cos(yaw) 0x120 / 0x124 after it (the camera object's yaw rotation, yawscan4) is the camera's pitch angle (radians, negative =
up; 0x423ABA30 in yawscan4, elsewhere in other runs). Its address goes into WATCHFILE as "ADDR:4" for the run's
--debug_watch_guest_file, so the steps after I (pitch_watch.txt's K..N) log the code that writes it.
Opens the process with PROCESS_VM_READ | PROCESS_QUERY_INFORMATION only; never writes to it."""
import ctypes, ctypes.wintypes as wt, glob, math, os, re, subprocess, sys, time
import numpy as np

logdir, watchfile = sys.argv[1], sys.argv[2]
mode = sys.argv[3] if len(sys.argv) > 3 else ''  # source: the aim matrix's copies; proj: a projection
source = mode in ('source', 'proj')
t0 = time.time()
FORWARD_Z = 0x40281F88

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

def find_log():
    fs = [f for f in glob.glob(os.path.join(logdir, 'graw2_campaign_*.log')) if os.path.getmtime(f) >= t0 - 5]
    return max(fs, key=os.path.getmtime) if fs else None

def campaign_pid():
    r = subprocess.run(['tasklist', '/FI', 'IMAGENAME eq graw2_campaign.exe', '/FO', 'CSV', '/NH'],
                       capture_output=True, text=True).stdout
    p = [int(l.split('","')[1]) for l in r.splitlines() if l.startswith('"graw2_campaign')]
    return p[-1] if p else None

def read_snap(pid, base):
    h = k.OpenProcess(0x410, False, pid)
    mbi = MBI(); addr = base; out = {}
    while addr < base + 0x100000000:
        if not k.VirtualQueryEx(h, addr, ctypes.byref(mbi), ctypes.sizeof(mbi)): break
        size = mbi.RegionSize
        if mbi.State == 0x1000 and (mbi.Protect & 0xFF) in READABLE and not (mbi.Protect & 0x100):
            lo = max(addr, base); hi = min(addr + size, base + 0x100000000)
            buf = (ctypes.c_char * (hi - lo))(); got = ctypes.c_size_t()
            if k.ReadProcessMemory(h, lo, buf, hi - lo, ctypes.byref(got)) and got.value == hi - lo:
                arr = np.frombuffer(bytes(buf), dtype='>f4').astype(np.float32)
                for off in range(0, len(arr), 0x4000):
                    out[lo - base + 4 * off] = arr[off:off + 0x4000]
        addr += size
    k.CloseHandle(h)
    return out

def value_at(snap, ga):
    for start, arr in snap.items():
        if start <= ga < start + 4 * len(arr): return float(arr[(ga - start) // 4])
    return None

log = None
while not log:
    log = find_log(); time.sleep(0.5)
print('log', log, flush=True)
base = pid = None; pos = 0; snaps = {}; logged_cam = 0
while True:
    with open(log, 'r', encoding='utf-8', errors='replace') as f:
        f.seek(pos); chunk = f.read(); pos = f.tell()
    for line in chunk.splitlines():
        m = re.search(r'Guest memory arena mapped: virtual base 0x([0-9A-Fa-f]+)', line)
        if m:
            base = int(m.group(1), 16); pid = campaign_pid(); print(f'base {base:X} pid {pid}', flush=True)
        m = re.search(r'graw2: camera object at ([0-9A-Fa-f]{8})', line)
        if m: logged_cam = int(m.group(1), 16); print(f'camera {logged_cam:08X} (logged)', flush=True)
        m = re.search(r'input_script: .*: memsnap (\w+)', line)
        if m and pid and m.group(1) in ('H', 'I'):
            snaps[m.group(1)] = read_snap(pid, base); print('snap', m.group(1), flush=True)
            if m.group(1) == 'I' and 'H' in snaps:
                z = value_at(snaps['I'], FORWARD_Z); pitch = math.asin(max(-1.0, min(1.0, z)))
                fx, fy = value_at(snaps['I'], FORWARD_Z - 8), value_at(snaps['I'], FORWARD_Z - 4)
                yaw = math.atan2(fy, fx); sy, cy = math.sin(yaw), math.cos(yaw)
                print(f'forward z {z:.5f}: pitch {pitch:.5f}', flush=True)
                found = []
                for ga, b in snaps['I'].items():
                    if 0x82000000 <= ga < 0xA0000000: continue  # the image and its mirror: copies, not the state
                    a = snaps['H'].get(ga)
                    if a is None or len(a) != len(b): continue
                    with np.errstate(invalid='ignore'):
                        idx = np.nonzero((np.abs(a) < 0.02) & (np.abs(b + pitch) < 3e-4))[0]
                    # The camera object (yawscan4: pitch at 0x423ABA30) keeps the yaw as a 2D rotation 0x120 after
                    # the pitch: sin(yaw) at +0x120, -cos(yaw) at +0x124 (no other float matches all three).
                    for i in idx:
                        j = int(i) + 0x48
                        if j + 1 < len(b) and abs(b[j] - sy) < 3e-3 and abs(b[j + 1] + cy) < 3e-3:
                            found.append(ga + 4 * int(i))
                found.sort()
                if logged_cam:  # the AI hook logs the camera object (graw2: camera object at ...): pitch at + 0xD0
                    found = [logged_cam + 0xD0] + [x for x in found if x != logged_cam + 0xD0]
                print('candidates', ' '.join(f'{x:08X}' for x in found[:20]), flush=True)
                target = found[0] if found else None
                if found and source:
                    m = np.array([value_at(snaps['I'], found[0] + 0x120 + 4 * n) for n in range(16)], dtype=np.float32)
                    print('matrix', ' '.join(f'{v:.4f}' for v in m), flush=True)
                    copies = []
                    for ga, b in snaps['I'].items():
                        if 0x82000000 <= ga < 0xA0000000: continue
                        # The source moves a little between frames (pitchwatch4: no exact copy): the same
                        # rotation within 0.03 and position within 1.5, not the camera's own copies.
                        with np.errstate(invalid='ignore'):
                            near = np.nonzero(np.abs(b - m[0]) < 0.03)[0]
                        for i in near:
                            i = int(i); at = ga + 4 * i
                            if at in (found[0] + 0x120, found[0] - 0xCC) or i + 16 > len(b): continue
                            w = b[i:i + 16]
                            with np.errstate(invalid='ignore'):
                                if np.all(np.abs(w[:12] - m[:12]) < 0.03) and np.all(np.abs(w[12:15] - m[12:15]) < 1.5) \
                                        and abs(w[15] - 1.0) < 1e-6:
                                    copies.append(at)
                    copies.sort()
                    print('copies', ' '.join(f'{x:08X}' for x in copies[:20]), flush=True)
                    target = copies[0] if copies else None
                if found:
                    # The camera object around the pitch (for its FOV / aspect, PLAN 7.5) and the aimed object's
                    # matrix: floats as read at I, into armwatch_dump.txt next to WATCHFILE's log.
                    with open(os.path.join('work', 'armwatch_dump.txt'), 'w') as f:
                        for name, at in [('camera', found[0] - 0x400)] + ([('source', target - 0x400)] if source and target else []):
                            f.write(f'== {name} from {at:08X}\n')
                            for n in range(0, 0x600, 16):
                                vals = [value_at(snaps['I'], at + n + 4 * q) for q in range(4)]
                                f.write(f'{at + n:08X} ' + ' '.join('None' if v is None else f'{v:12.5f}' for v in vals) + '\n')
                if found:
                    # Where the projection keeps the camera's field of view (PLAN 7.6: widening camera + 0 changed
                    # nothing in wide1_m00): every float equal to 1 / tan(fov / 2) or that times / over 16/9.
                    fov = value_at(snaps['I'], found[0] - 0xD0)
                    if fov and 0.1 < fov < 3.0:
                        c = 1.0 / math.tan(fov / 2)
                        want = {'cot': c, 'cot*A': c * 16 / 9, 'cot/A': c * 9 / 16, 'tan': 1 / c, 'tan/A': 9 / 16 / c}
                        with open(os.path.join('work', 'armwatch_proj.txt'), 'w') as f:
                            f.write(f'fov {fov:.5f}\n')
                            for ga, b in snaps['I'].items():
                                for name, x in want.items():
                                    with np.errstate(invalid='ignore'):
                                        for i in np.nonzero(np.abs(np.abs(b) - x) < 2e-4)[0]:
                                            i = int(i)
                                            ctx = ' '.join(f'{v:.4f}' for v in b[max(0, i - 4):i + 8])
                                            f.write(f'{ga + 4 * i:08X} {name} {float(b[i]):.5f} | {ctx}\n')
                # Projection-shaped matrices (any field of view): x 0 0 0 / 0 y 0 0 / 0 0 z +-1 / 0 0 w 0, or the
                # same transposed, with x / y or y / x near 16/9 (row vectors and column vectors both).
                with open(os.path.join('work', 'armwatch_projshape.txt'), 'w') as f:
                    for ga, b in snaps['I'].items():
                        if len(b) < 16: continue
                        with np.errstate(invalid='ignore', over='ignore', divide='ignore'):
                            x = b[:-15]; y = b[5:len(b) - 10]
                            r = np.abs(x / y)
                            ok = (((np.abs(r - 16 / 9) < 0.02) | (np.abs(r - 9 / 16) < 0.01)) & (np.abs(x) > 0.2)
                                  & (np.abs(x) < 10) & (b[1:-14] == 0) & (b[2:-13] == 0) & (b[3:-12] == 0)
                                  & (b[4:-11] == 0) & (b[6:-9] == 0) & (b[7:-8] == 0))
                        for i in np.nonzero(ok)[0]:
                            i = int(i); m = b[i:i + 16]
                            if not (m[8] == 0 and m[9] == 0 and m[12] == 0 and m[13] == 0): continue
                            f.write(f'{ga + 4 * i:08X} ' + ' '.join(f'{v:.5f}' for v in m) + '\n')
                # The view's projection as hud2_m00's VS constants c4-c7 show it (NOTES 37): y = cot(fov / 4) and
                # x = y * 9/16, fov = camera + 0 (1.6 -> 2.36522 / 1.33044): every heap float x with y within 16
                # floats of it, nearest first.
                pairs = []
                fov = value_at(snaps['I'], found[0] - 0xD0) if found else None
                if fov and 0.1 < fov < 3.0:
                    py = 1.0 / math.tan(fov / 4); px = py * 9 / 16
                    for ga, b in snaps['I'].items():
                        if ga >= 0x82000000: continue
                        with np.errstate(invalid='ignore'):
                            xs = np.nonzero(np.abs(b - px) < 2e-4)[0]
                            ys = np.nonzero(np.abs(b - py) < 2e-4)[0]
                        if len(xs) == 0 or len(ys) == 0: continue
                        for i in xs:
                            dist = np.min(np.abs(ys - int(i)))
                            if dist <= 16: pairs.append((int(dist), ga + 4 * int(i)))
                    pairs.sort()
                    print(f'projection pair x {px:.5f} y {py:.5f}:', ' '.join(f'{a:08X}(+{d})' for d, a in pairs[:20]), flush=True)
                projs = [a for d, a in pairs]
                for line in open(os.path.join('work', 'armwatch_projshape.txt')):
                    ga = int(line.split()[0], 16)
                    if ga < 0x82000000: projs.append(ga)  # not the image or the physical mirrors
                print('projection-shaped', ' '.join(f'{x:08X}' for x in projs[:20]), flush=True)
                if mode == 'proj':  # watch the first projection-shaped matrix instead (who builds the projection)
                    target = projs[0] if projs else None
                if target:
                    with open(watchfile, 'w') as f: f.write(f'{target:08X}:4\n')
                    print(f'armed {target:08X}', flush=True)
                sys.exit(0)
    time.sleep(0.2)
