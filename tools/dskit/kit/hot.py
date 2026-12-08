"""Native Windows: where OUR game's window thread spends its time. Samples the window thread's RIP (brief suspend)
COUNT times over SECONDS and prints the share per module (and top offsets in the mod modules).
Usage: hot.py PID [COUNT] [SECONDS]"""
import ctypes, ctypes.wintypes as w, sys, time, collections
k = ctypes.WinDLL('kernel32', use_last_error=True); ps = ctypes.WinDLL('psapi'); u = ctypes.WinDLL('user32')
pid = int(sys.argv[1]); count = int(sys.argv[2]) if len(sys.argv) > 2 else 400; secs = float(sys.argv[3]) if len(sys.argv) > 3 else 4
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
        if b <= a < e: return n, a - b
    return '?', a
EnumProc = ctypes.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM); tid = [0]
def cb(h, _):
    p = w.DWORD(); t = u.GetWindowThreadProcessId(h, ctypes.byref(p))
    if p.value == pid and u.IsWindowVisible(h): tid[0] = t; return False
    return True
u.EnumWindows(EnumProc(cb), 0)
th = k.OpenThread(0x0002 | 0x0008 | 0x0040, False, tid[0])
class CTX(ctypes.Structure): _fields_ = [('pad', ctypes.c_byte * 0x30), ('flags', w.DWORD), ('rest', ctypes.c_byte * (1232 - 0x34))]
buf = ctypes.create_string_buffer(1232 + 16); addr = (ctypes.addressof(buf) + 15) & ~15; ctx = CTX.from_address(addr)
hits = collections.Counter(); offs = collections.Counter(); n = 0
for i in range(count):
    ctx.flags = 0x100001
    if k.SuspendThread(th) != 0xFFFFFFFF:
        ok = k.GetThreadContext(th, ctypes.c_void_p(addr)); k.ResumeThread(th)
        if ok:
            rip = ctypes.c_uint64.from_address(addr + 0xF8).value; m, o = where(rip); hits[m] += 1; n += 1
            if m.lower() not in ('ntdll.dll', 'win32u.dll', 'kernelbase.dll'): offs[(m, o & ~0xff)] += 1
    time.sleep(secs / count)
print('thread', tid[0], 'samples', n)
for m, c in hits.most_common(10): print(f'{100*c/max(n,1):5.1f}% {m}')
for (m, o), c in offs.most_common(12): print(f'{100*c/max(n,1):5.1f}% {m}+{o:x}')
