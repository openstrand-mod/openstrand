"""Native Windows, read-only: dump an entity's MorphemeAnimationManager variable slots.
Usage: anim.py PID ENTITY_HEX [header]   (prints index, slot qwords and value as float/byte)"""
import ctypes, ctypes.wintypes as w, struct, sys
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
k = ctypes.WinDLL('kernel32', use_last_error=True); ps = ctypes.WinDLL('psapi')
pid = int(sys.argv[1]); ent = int(sys.argv[2], 16); h = k.OpenProcess(0x0400 | 0x0010, False, pid)
def rd(a, n):
    b = ctypes.create_string_buffer(n); got = ctypes.c_size_t()
    if not k.ReadProcessMemory(h, ctypes.c_void_p(a), b, n, ctypes.byref(got)): raise OSError(hex(a))
    return b.raw
q = lambda a: struct.unpack('<Q', rd(a, 8))[0]
mods = (ctypes.c_void_p * 1024)(); need = w.DWORD(); ps.EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(need), 3)
base = imagemap.loaded(pid, mods[0])
count = struct.unpack('<I', rd(ent + 0x90, 4))[0]; arr = q(ent + 0x98)
mgr = next(c for c in (q(arr + 8 * i) for i in range(count)) if q(c) == base + 0x3d09910)
print('manager', hex(mgr))
if len(sys.argv) > 3:
    for o in range(0, 0x100, 8): print(f'+{o:02x} {q(mgr + o):016x}')
    sys.exit()
hdr = rd(mgr + 0x50, 0x18); vars_ = q(mgr + 0x58)
n = struct.unpack_from('<I', hdr, 0)[0]
n = n if 0 < n < 4096 else 256
blob = rd(vars_, 48 * n)
names = {}
for i in range(n):
    s = blob[48 * i:48 * i + 48]; p = struct.unpack_from('<Q', s, 0)[0]
    if p not in names:
        try: names[p] = rd(p, 48).split(b'\0', 1)[0].decode('latin1')
        except OSError: names[p] = '?'
    print(i, names[p], struct.unpack_from('<i', s, 8)[0], f'{struct.unpack_from("<f", s, 0x20)[0]:.4f}', s[0x20])
