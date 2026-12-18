"""Call stack of the busiest (or a given) thread of a running graw2 / graw2_campaign exe, read-only.

    python tools/host_stack.py [--exe graw2_campaign.exe] [--tid N] [--depth 40]

Suspends the thread for a moment, walks its host stack with dbghelp StackWalk64 (the recompiled guest
functions are host functions with unwind data, so the host stack is the guest call chain) and prints
module!function for each frame (symbols from the exe's / DLLs' PDBs through dbghelp).
"""
import argparse, ctypes, ctypes.wintypes as wt, sys, time

k32 = ctypes.WinDLL('kernel32', use_last_error=True)
dbg = ctypes.WinDLL('dbghelp', use_last_error=True)
TH32CS_SNAPTHREAD, TH32CS_SNAPPROCESS = 0x4, 0x2
CONTEXT_FULL = 0x00100000 | 0x1 | 0x2 | 0x8


class THREADENTRY32(ctypes.Structure):
    _fields_ = [('dwSize', wt.DWORD), ('cntUsage', wt.DWORD), ('th32ThreadID', wt.DWORD),
                ('th32OwnerProcessID', wt.DWORD), ('tpBasePri', wt.LONG), ('tpDeltaPri', wt.LONG),
                ('dwFlags', wt.DWORD)]


class PROCESSENTRY32W(ctypes.Structure):
    _fields_ = [('dwSize', wt.DWORD), ('cntUsage', wt.DWORD), ('th32ProcessID', wt.DWORD),
                ('th32DefaultHeapID', ctypes.c_size_t), ('th32ModuleID', wt.DWORD), ('cntThreads', wt.DWORD),
                ('th32ParentProcessID', wt.DWORD), ('pcPriClassBase', wt.LONG), ('dwFlags', wt.DWORD),
                ('szExeFile', ctypes.c_wchar * 260)]


class M128A(ctypes.Structure):
    _fields_ = [('Low', ctypes.c_uint64), ('High', ctypes.c_int64)]


class CONTEXT(ctypes.Structure):
    _pack_ = 16
    _fields_ = ([(n, ctypes.c_uint64) for n in ('P1Home', 'P2Home', 'P3Home', 'P4Home', 'P5Home', 'P6Home')] +
                [('ContextFlags', wt.DWORD), ('MxCsr', wt.DWORD)] +
                [(n, wt.WORD) for n in ('SegCs', 'SegDs', 'SegEs', 'SegFs', 'SegGs', 'SegSs')] +
                [('EFlags', wt.DWORD)] +
                [(n, ctypes.c_uint64) for n in ('Dr0', 'Dr1', 'Dr2', 'Dr3', 'Dr6', 'Dr7', 'Rax', 'Rcx', 'Rdx',
                                                'Rbx', 'Rsp', 'Rbp', 'Rsi', 'Rdi', 'R8', 'R9', 'R10', 'R11',
                                                'R12', 'R13', 'R14', 'R15', 'Rip')] +
                [('FltSave', ctypes.c_byte * 512), ('VectorRegister', M128A * 26),
                 ('VectorControl', ctypes.c_uint64)] +
                [(n, ctypes.c_uint64) for n in ('DebugControl', 'LastBranchToRip', 'LastBranchFromRip',
                                                'LastExceptionToRip', 'LastExceptionFromRip')])


class ADDRESS64(ctypes.Structure):
    _fields_ = [('Offset', ctypes.c_uint64), ('Segment', wt.WORD), ('Mode', ctypes.c_int)]


class STACKFRAME64(ctypes.Structure):
    _fields_ = [('AddrPC', ADDRESS64), ('AddrReturn', ADDRESS64), ('AddrFrame', ADDRESS64),
                ('AddrStack', ADDRESS64), ('AddrBStore', ADDRESS64), ('FuncTableEntry', ctypes.c_void_p),
                ('Params', ctypes.c_uint64 * 4), ('Far', wt.BOOL), ('Virtual', wt.BOOL),
                ('Reserved', ctypes.c_uint64 * 3), ('KdHelp', ctypes.c_byte * 120)]


class SYMBOL_INFOW(ctypes.Structure):
    _fields_ = [('SizeOfStruct', wt.ULONG), ('TypeIndex', wt.ULONG), ('Reserved', ctypes.c_uint64 * 2),
                ('Index', wt.ULONG), ('Size', wt.ULONG), ('ModBase', ctypes.c_uint64), ('Flags', wt.ULONG),
                ('Value', ctypes.c_uint64), ('Address', ctypes.c_uint64), ('Register', wt.ULONG),
                ('Scope', wt.ULONG), ('Tag', wt.ULONG), ('NameLen', wt.ULONG), ('MaxNameLen', wt.ULONG),
                ('Name', ctypes.c_wchar * 512)]


k32.OpenProcess.restype = wt.HANDLE
k32.OpenThread.restype = wt.HANDLE
k32.CreateToolhelp32Snapshot.restype = wt.HANDLE
dbg.SymFunctionTableAccess64.restype = ctypes.c_void_p
dbg.SymFunctionTableAccess64.argtypes = [wt.HANDLE, ctypes.c_uint64]
dbg.SymGetModuleBase64.restype = ctypes.c_uint64
dbg.SymGetModuleBase64.argtypes = [wt.HANDLE, ctypes.c_uint64]
FTA = ctypes.WINFUNCTYPE(ctypes.c_void_p, wt.HANDLE, ctypes.c_uint64)
GMB = ctypes.WINFUNCTYPE(ctypes.c_uint64, wt.HANDLE, ctypes.c_uint64)
dbg.StackWalk64.argtypes = [wt.DWORD, wt.HANDLE, wt.HANDLE, ctypes.POINTER(STACKFRAME64), ctypes.c_void_p,
                            ctypes.c_void_p, FTA, GMB, ctypes.c_void_p]


def find_pid(name):
    snap = k32.CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)
    e = PROCESSENTRY32W(); e.dwSize = ctypes.sizeof(e)
    ok = k32.Process32FirstW(snap, ctypes.byref(e)); pid = None
    while ok:
        if e.szExeFile.lower() == name.lower(): pid = e.th32ProcessID
        ok = k32.Process32NextW(snap, ctypes.byref(e))
    k32.CloseHandle(snap); return pid


def threads(pid):
    snap = k32.CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0)
    e = THREADENTRY32(); e.dwSize = ctypes.sizeof(e); out = []
    ok = k32.Thread32First(snap, ctypes.byref(e))
    while ok:
        if e.th32OwnerProcessID == pid: out.append(e.th32ThreadID)
        ok = k32.Thread32Next(snap, ctypes.byref(e))
    k32.CloseHandle(snap); return out


def cpu_time(h):
    c, x, kt, ut = (wt.FILETIME() for _ in range(4))
    k32.GetThreadTimes(h, ctypes.byref(c), ctypes.byref(x), ctypes.byref(kt), ctypes.byref(ut))
    return (kt.dwHighDateTime << 32 | kt.dwLowDateTime) + (ut.dwHighDateTime << 32 | ut.dwLowDateTime)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--exe', default='graw2_campaign.exe'); ap.add_argument('--tid', type=int)
    ap.add_argument('--depth', type=int, default=40); ap.add_argument('--all', action='store_true')
    a = ap.parse_args()
    pid = find_pid(a.exe)
    if not pid: sys.exit(f'{a.exe} is not running')
    hp = k32.OpenProcess(0x0410 | 0x0008, False, pid)  # query + vm read + vm operation
    dbg.SymSetOptions(0x2 | 0x10)  # undecorate, load lines off
    if not dbg.SymInitializeW(hp, None, True): sys.exit('SymInitialize failed')
    ths = {t: k32.OpenThread(0x001F03FF, False, t) for t in threads(pid)}
    t0 = {t: cpu_time(h) for t, h in ths.items()}; time.sleep(1.0)
    busy = sorted(((cpu_time(h) - t0[t]) / 1e5, t) for t, h in ths.items())[::-1]
    pick = [a.tid] if a.tid else [t for _, t in busy[:1 if not a.all else 6]]
    fta, gmb = FTA(dbg.SymFunctionTableAccess64), GMB(dbg.SymGetModuleBase64)
    for tid in pick:
        h = ths[tid]
        pct = next(p for p, t in busy if t == tid)
        print(f'thread {tid} ({pct:.0f}% of a core)')
        ctx = CONTEXT(); ctx.ContextFlags = CONTEXT_FULL
        k32.SuspendThread(h)
        try:
            k32.GetThreadContext(h, ctypes.byref(ctx))
            f = STACKFRAME64()
            f.AddrPC.Offset, f.AddrPC.Mode = ctx.Rip, 3
            f.AddrFrame.Offset, f.AddrFrame.Mode = ctx.Rbp, 3
            f.AddrStack.Offset, f.AddrStack.Mode = ctx.Rsp, 3
            frames = []
            for _ in range(a.depth):
                if not dbg.StackWalk64(0x8664, hp, h, ctypes.byref(f), ctypes.byref(ctx), None, fta, gmb, None):
                    break
                frames.append(f.AddrPC.Offset)
        finally:
            k32.ResumeThread(h)
        for pc in frames:
            s = SYMBOL_INFOW(); s.SizeOfStruct = ctypes.sizeof(SYMBOL_INFOW) - 512 * 2; s.MaxNameLen = 511
            disp = ctypes.c_uint64()
            name = s.Name if dbg.SymFromAddrW(hp, ctypes.c_uint64(pc), ctypes.byref(disp), ctypes.byref(s)) else '?'
            print(f'  {pc:016x}  {name}+0x{disp.value:x}')


if __name__ == '__main__':
    main()
