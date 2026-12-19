"""Arm the SDK's guest write watch on the campaign camera's pitch angle while a run goes on (PLAN 7.3). Read-only.

armwatch.py LOGDIR WATCHFILE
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
base = pid = None; pos = 0; snaps = {}
while True:
    with open(log, 'r', encoding='utf-8', errors='replace') as f:
        f.seek(pos); chunk = f.read(); pos = f.tell()
    for line in chunk.splitlines():
        m = re.search(r'Guest memory arena mapped: virtual base 0x([0-9A-Fa-f]+)', line)
        if m:
            base = int(m.group(1), 16); pid = campaign_pid(); print(f'base {base:X} pid {pid}', flush=True)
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
                print('candidates', ' '.join(f'{x:08X}' for x in found[:20]), flush=True)
                if found:
                    with open(watchfile, 'w') as f: f.write(f'{found[0]:08X}:4\n')
                    print(f'armed {found[0]:08X}', flush=True)
                sys.exit(0)
    time.sleep(0.2)
