"""Native Windows, read-only: the modules loaded in one process, one per line: NAME BASE SIZE (hex).
Usage: modmap.py PID   Used to turn a crash address into module+offset."""
import ctypes, ctypes.wintypes as w, sys
k = ctypes.WinDLL('kernel32', use_last_error=True); ps = ctypes.WinDLL('psapi')
class MI(ctypes.Structure): _fields_ = [('base', ctypes.c_void_p), ('size', w.DWORD), ('entry', ctypes.c_void_p)]
h = k.OpenProcess(0x0410, False, int(sys.argv[1]))
if not h: raise SystemExit('cannot open process')
mods = (ctypes.c_void_p * 4096)(); need = w.DWORD(); ps.EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(need), 3)
for m in mods[:min(need.value // 8, 4096)]:
    info = MI(); ps.GetModuleInformation(h, ctypes.c_void_p(m), ctypes.byref(info), ctypes.sizeof(info))
    name = ctypes.create_unicode_buffer(260); ps.GetModuleBaseNameW(h, ctypes.c_void_p(m), name, 260)
    print(name.value, hex(info.base or 0), hex(info.size))
