# -*- coding: utf-8 -*-
# 用 dbghelp 抓一个进程主线程（最早创建的线程）的调用栈。用法：python stackdump.py <pid> [symdir]
import ctypes, ctypes.wintypes as wt, sys, os, time

k32 = ctypes.WinDLL("kernel32", use_last_error=True)
dbg = ctypes.WinDLL("dbghelp", use_last_error=True)
psapi = ctypes.WinDLL("psapi", use_last_error=True)

PROCESS_ALL_ACCESS = 0x1F0FFF
THREAD_ALL_ACCESS = 0x1F03FF
TH32CS_SNAPTHREAD = 0x4
CONTEXT_FULL = 0x10001F  # AMD64 CONTEXT_FULL = CONTEXT_CONTROL|INTEGER|FLOATING_POINT (0x100001|0x100002|0x100008) -> use 0x10000B? keep FULL
CONTEXT_AMD64_FULL = 0x10000B
IMAGE_FILE_MACHINE_AMD64 = 0x8664

class THREADENTRY32(ctypes.Structure):
    _fields_ = [("dwSize", wt.DWORD), ("cntUsage", wt.DWORD), ("th32ThreadID", wt.DWORD), ("th32OwnerProcessID", wt.DWORD),
                ("tpBasePri", wt.LONG), ("tpDeltaPri", wt.LONG), ("dwFlags", wt.DWORD)]

class FILETIME(ctypes.Structure):
    _fields_ = [("lo", wt.DWORD), ("hi", wt.DWORD)]

class ADDRESS64(ctypes.Structure):
    _fields_ = [("Offset", ctypes.c_uint64), ("Segment", wt.WORD), ("Mode", wt.DWORD)]

class STACKFRAME64(ctypes.Structure):
    _fields_ = [("AddrPC", ADDRESS64), ("AddrReturn", ADDRESS64), ("AddrFrame", ADDRESS64), ("AddrStack", ADDRESS64), ("AddrBStore", ADDRESS64),
                ("FuncTableEntry", ctypes.c_void_p), ("Params", ctypes.c_uint64 * 4), ("Far", wt.BOOL), ("Virtual", wt.BOOL),
                ("Reserved", ctypes.c_uint64 * 3), ("KdHelp", ctypes.c_ubyte * 112)]

class SYMBOL_INFO(ctypes.Structure):
    _fields_ = [("SizeOfStruct", wt.ULONG), ("TypeIndex", wt.ULONG), ("Reserved", ctypes.c_uint64 * 2), ("Index", wt.ULONG), ("Size", wt.ULONG),
                ("ModBase", ctypes.c_uint64), ("Flags", wt.ULONG), ("Value", ctypes.c_uint64), ("Address", ctypes.c_uint64), ("Register", wt.ULONG),
                ("Scope", wt.ULONG), ("Tag", wt.ULONG), ("NameLen", wt.ULONG), ("MaxNameLen", wt.ULONG), ("Name", ctypes.c_char * 1024)]

class IMAGEHLP_LINE64(ctypes.Structure):
    _fields_ = [("SizeOfStruct", wt.DWORD), ("Key", ctypes.c_void_p), ("LineNumber", wt.DWORD), ("FileName", ctypes.c_char_p), ("Address", ctypes.c_uint64)]

CONTEXT_SIZE = 1232

def main():
    pid = int(sys.argv[1])
    symdir = sys.argv[2] if len(sys.argv) > 2 else ""
    k32.OpenProcess.restype = wt.HANDLE
    k32.OpenThread.restype = wt.HANDLE
    k32.CreateToolhelp32Snapshot.restype = wt.HANDLE
    k32.SuspendThread.argtypes = [wt.HANDLE]
    k32.ResumeThread.argtypes = [wt.HANDLE]
    k32.CloseHandle.argtypes = [wt.HANDLE]
    k32.GetThreadTimes.argtypes = [wt.HANDLE, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p]
    psapi.EnumProcessModulesEx.argtypes = [wt.HANDLE, ctypes.c_void_p, wt.DWORD, ctypes.POINTER(wt.DWORD), wt.DWORD]
    psapi.GetModuleInformation.argtypes = [wt.HANDLE, ctypes.c_void_p, ctypes.c_void_p, wt.DWORD]
    psapi.GetModuleBaseNameW.argtypes = [wt.HANDLE, ctypes.c_void_p, ctypes.c_wchar_p, wt.DWORD]
    dbg.SymCleanup.argtypes = [wt.HANDLE]
    dbg.SymSetOptions.argtypes = [wt.DWORD]
    hp = k32.OpenProcess(PROCESS_ALL_ACCESS, False, pid)
    if not hp:
        print("OpenProcess failed", ctypes.get_last_error()); return
    # 枚举线程，取创建最早的当主线程
    snap = k32.CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0)
    te = THREADENTRY32(); te.dwSize = ctypes.sizeof(THREADENTRY32)
    threads = []
    ok = k32.Thread32First(snap, ctypes.byref(te))
    while ok:
        if te.th32OwnerProcessID == pid:
            threads.append(te.th32ThreadID)
        ok = k32.Thread32Next(snap, ctypes.byref(te))
    k32.CloseHandle(snap)
    best = None
    for tid in threads:
        ht = k32.OpenThread(THREAD_ALL_ACCESS, False, tid)
        if not ht: continue
        c, e, kt, ut = FILETIME(), FILETIME(), FILETIME(), FILETIME()
        k32.GetThreadTimes(ht, ctypes.byref(c), ctypes.byref(e), ctypes.byref(kt), ctypes.byref(ut))
        created = (c.hi << 32) | c.lo
        if best is None or created < best[0]:
            best = (created, tid)
        k32.CloseHandle(ht)
    if best is None:
        print("no threads"); return
    tid = best[1]
    print("main thread id", tid, "of", len(threads), "threads")
    dbg.SymSetOptions(0x2 | 0x4 | 0x10)  # UNDNAME | DEFERRED_LOADS | LOAD_LINES
    dbg.SymInitialize.argtypes = [wt.HANDLE, ctypes.c_char_p, wt.BOOL]
    if not dbg.SymInitialize(hp, symdir.encode("mbcs") if symdir else None, True):
        print("SymInitialize failed", ctypes.get_last_error())
    ht = k32.OpenThread(THREAD_ALL_ACCESS, False, tid)
    k32.SuspendThread(ht)
    try:
        raw = (ctypes.c_ubyte * (CONTEXT_SIZE + 64))()
        addr = ctypes.addressof(raw)
        aligned = (addr + 15) & ~15
        ctx = ctypes.cast(aligned, ctypes.POINTER(ctypes.c_ubyte * CONTEXT_SIZE)).contents
        # ContextFlags 在偏移 48
        ctypes.cast(aligned + 48, ctypes.POINTER(wt.DWORD)).contents.value = CONTEXT_AMD64_FULL
        k32.GetThreadContext.argtypes = [wt.HANDLE, ctypes.c_void_p]
        if not k32.GetThreadContext(ht, aligned):
            print("GetThreadContext failed", ctypes.get_last_error()); return
        rip = ctypes.cast(aligned + 248, ctypes.POINTER(ctypes.c_uint64)).contents.value
        rsp = ctypes.cast(aligned + 152, ctypes.POINTER(ctypes.c_uint64)).contents.value
        rbp = ctypes.cast(aligned + 160, ctypes.POINTER(ctypes.c_uint64)).contents.value
        frame = STACKFRAME64()
        frame.AddrPC.Offset = rip; frame.AddrPC.Mode = 3
        frame.AddrFrame.Offset = rbp; frame.AddrFrame.Mode = 3
        frame.AddrStack.Offset = rsp; frame.AddrStack.Mode = 3
        dbg.StackWalk64.argtypes = [wt.DWORD, wt.HANDLE, wt.HANDLE, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p]
        dbg.SymFunctionTableAccess64.restype = ctypes.c_void_p
        dbg.SymGetModuleBase64.restype = ctypes.c_uint64
        dbg.SymGetModuleBase64.argtypes = [wt.HANDLE, ctypes.c_uint64]
        fta = ctypes.cast(dbg.SymFunctionTableAccess64, ctypes.c_void_p)
        gmb = ctypes.cast(dbg.SymGetModuleBase64, ctypes.c_void_p)
        dbg.SymFromAddr.argtypes = [wt.HANDLE, ctypes.c_uint64, ctypes.POINTER(ctypes.c_uint64), ctypes.c_void_p]
        dbg.SymGetLineFromAddr64.argtypes = [wt.HANDLE, ctypes.c_uint64, ctypes.POINTER(wt.DWORD), ctypes.c_void_p]
        # 模块名表
        mods = (ctypes.c_void_p * 1024)(); needed = wt.DWORD()
        psapi.EnumProcessModulesEx(hp, mods, ctypes.sizeof(mods), ctypes.byref(needed), 0x3)
        modtab = []
        class MODINFO(ctypes.Structure):
            _fields_ = [("lpBaseOfDll", ctypes.c_void_p), ("SizeOfImage", wt.DWORD), ("EntryPoint", ctypes.c_void_p)]
        for i in range(needed.value // ctypes.sizeof(ctypes.c_void_p)):
            mi = MODINFO(); psapi.GetModuleInformation(hp, mods[i], ctypes.byref(mi), ctypes.sizeof(mi))
            name = ctypes.create_unicode_buffer(260); psapi.GetModuleBaseNameW(hp, mods[i], name, 260)
            modtab.append((mi.lpBaseOfDll or 0, mi.SizeOfImage, name.value))
        def modof(a):
            for base, size, name in modtab:
                if base <= a < base + size: return name
            return "?"
        for depth in range(64):
            if not dbg.StackWalk64(IMAGE_FILE_MACHINE_AMD64, hp, ht, ctypes.byref(frame), aligned, None, fta, gmb, None):
                break
            pc = frame.AddrPC.Offset
            if pc == 0: break
            sym = SYMBOL_INFO(); sym.SizeOfStruct = 88; sym.MaxNameLen = 1000
            disp = ctypes.c_uint64()
            name = "?"
            if dbg.SymFromAddr(hp, pc, ctypes.byref(disp), ctypes.byref(sym)):
                name = sym.Name.decode("mbcs", "replace") + "+0x%x" % disp.value
            line = IMAGEHLP_LINE64(); line.SizeOfStruct = ctypes.sizeof(IMAGEHLP_LINE64); d2 = wt.DWORD()
            where = ""
            if dbg.SymGetLineFromAddr64(hp, pc, ctypes.byref(d2), ctypes.byref(line)):
                where = "  [%s:%d]" % (os.path.basename(line.FileName.decode("mbcs", "replace")), line.LineNumber)
            sys.stdout.buffer.write(("%02d %s!%s%s\n" % (depth, modof(pc), name, where)).encode("utf-8"))
    finally:
        k32.ResumeThread(ht)
        k32.CloseHandle(ht)
        dbg.SymCleanup(hp)
        k32.CloseHandle(hp)

if __name__ == "__main__":
    main()
