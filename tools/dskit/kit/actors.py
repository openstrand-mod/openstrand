"""Native Windows, read-only: the game's GameActor manager (image+0x7bbb8c0): MULEs, camps, gazers, catchers with
id, LOD, position, entity, locator UUID and state. Usage: actors.py PID [all]"""
import ctypes, ctypes.wintypes as w, struct, sys
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
k = ctypes.WinDLL('kernel32'); ps = ctypes.WinDLL('psapi'); pid = int(sys.argv[1]); h = k.OpenProcess(0x0410, False, pid)
def rd(a, n):
    b = ctypes.create_string_buffer(n); g = ctypes.c_size_t()
    return b.raw[:g.value] if a and k.ReadProcessMemory(h, ctypes.c_void_p(a), b, n, ctypes.byref(g)) else b''
def q(a):
    b = rd(a, 8); return struct.unpack('<Q', b)[0] if len(b) == 8 else 0
def u32(a):
    b = rd(a, 4); return struct.unpack('<I', b)[0] if len(b) == 4 else 0
mods = (ctypes.c_void_p * 1024)(); need = w.DWORD(); ps.EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(need), 3); base = imagemap.loaded(pid, mods[0])
NAMES = {0x3db71b8: 'Mule', 0x3dbe8d0: 'MuleCP', 0x3da58a8: 'Gazer', 0x3daf530: 'Catcher', 0x3da81d8: 'Jellyfish'}
M = q(base + 0x7bbb8c0); n = u32(M + 0x440); units = q(M + 0x448)
print('manager %x units %d' % (M, n))
everything = len(sys.argv) > 2
for i in range(min(n, 256)):
    u = q(units + 8 * i)
    if not u: continue
    vt = q(u) - base; name = NAMES.get(vt)
    first, count, arr = u32(u + 0x30), u32(u + 0x40), q(u + 0x48)
    if not name:
        if everything: print('unit %d vt %x first %d count %d' % (i, vt, first, count))
        continue
    live = 0
    for j in range(min(count, 4096)):
        a = q(arr + 8 * j)
        if not a: continue
        blob = rd(a, 0x1000)
        if len(blob) < 0x1000 or not blob[0x20]: continue
        live += 1
        lod, = struct.unpack_from('<I', blob, 0x24); x, y, z = struct.unpack_from('<ddd', blob, 0x28)
        ent, = struct.unpack_from('<Q', blob, 0x68); loc, = struct.unpack_from('<Q', blob, 0x18)
        uuid = rd(loc + 8, 16).hex() if loc else 'no-locator'
        line = '%s id %x lod %d at %.1f,%.1f,%.1f entity %s uuid %s' % (name, (i << 13) | (first + j), lod, x, y, z, 'yes' if ent else 'no', uuid)
        if name == 'Mule':
            st, fl, st2, fl2 = struct.unpack_from('<II', blob, 0xea0) + struct.unpack_from('<II', blob, 0x11c)
            line += ' state %d flags %x (copy %d %x)' % (st, fl, st2, fl2)
        if name == 'MuleCP':
            line += ' phase %d members %d disabled %d' % (struct.unpack_from('<I', blob, 0x214)[0], struct.unpack_from('<i', blob, 0x4c0)[0], blob[0x58c] >> 1 & 1)
        print(line)
    print('unit %d %s: %d live of %d (first %d)' % (i, name, live, count, first))
