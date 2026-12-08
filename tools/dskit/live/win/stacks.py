"""Native Windows: hang diagnosis for OUR game process. Briefly suspends each thread, reads RIP/RSP and the top of
its stack, resumes it, and prints module+offset for RIP and for stack values that point into loaded modules.
Usage: stacks.py PID [MAX_THREADS]"""
import ctypes, ctypes.wintypes as w, struct, sys
k = ctypes.WinDLL('kernel32', use_last_error=True); ps = ctypes.WinDLL('psapi')
pid = int(sys.argv[1]); limit = int(sys.argv[2]) if len(sys.argv) > 2 else 200
proc = k.OpenProcess(0x0400 | 0x0010, False, pid)
mods = (ctypes.c_void_p * 2048)(); need = w.DWORD(); ps.EnumProcessModulesEx(proc, mods, ctypes.sizeof(mods), ctypes.byref(need), 3)
class MI(ctypes.Structure): _fields_ = [('base', ctypes.c_void_p), ('size', w.DWORD), ('entry', ctypes.c_void_p)]
table = []
for m in mods[:need.value // 8]:
    info = MI(); ps.GetModuleInformation(proc, ctypes.c_void_p(m), ctypes.byref(info), ctypes.sizeof(info))
    name = ctypes.create_unicode_buffer(260); ps.GetModuleBaseNameW(proc, ctypes.c_void_p(m), name, 260)
    table.append((info.base, info.base + info.size, name.value))
def where(a):
    for b, e, n in table:
        if b <= a < e: return f'{n}+{a - b:x}'
class TE(ctypes.Structure): _fields_ = [('size', w.DWORD), ('usage', w.DWORD), ('tid', w.DWORD), ('owner', w.DWORD), ('base', w.LONG), ('delta', w.LONG), ('flags', w.DWORD)]
snap = k.CreateToolhelp32Snapshot(0x4, 0); te = TE(); te.size = ctypes.sizeof(TE); tids = []
ok = k.Thread32First(snap, ctypes.byref(te))
while ok:
    if te.owner == pid: tids.append(te.tid)
    ok = k.Thread32Next(snap, ctypes.byref(te))
CONTEXT_SIZE = 1232
for tid in tids[:limit]:
    th = k.OpenThread(0x0002 | 0x0008 | 0x0040, False, tid)   # SUSPEND_RESUME | GET_CONTEXT | QUERY_INFORMATION
    if not th: continue
    buf = ctypes.create_string_buffer(CONTEXT_SIZE + 16); addr = (ctypes.addressof(buf) + 15) & ~15
    ctx = (ctypes.c_char * CONTEXT_SIZE).from_address(addr); struct.pack_into('<I', ctx, 0x30, 0x100003)  # CONTEXT_AMD64 | CONTROL | INTEGER
    k.SuspendThread(th)
    try:
        got = k.GetThreadContext(th, ctypes.c_void_p(addr))
        rip, rsp = struct.unpack_from('<Q', ctx, 0xF8)[0], struct.unpack_from('<Q', ctx, 0x98)[0]
        stack = ctypes.create_string_buffer(0x800); n = ctypes.c_size_t()
        k.ReadProcessMemory(proc, ctypes.c_void_p(rsp), stack, 0x800, ctypes.byref(n))
    finally:
        k.ResumeThread(th); k.CloseHandle(th)
    if not got: continue
    frames = [where(v) for (v,) in struct.iter_unpack('<Q', stack.raw[:n.value])]
    frames = [f for f in frames if f][:14]
    print(f'tid {tid} rip {where(rip) or hex(rip)} | ' + ' < '.join(frames))
