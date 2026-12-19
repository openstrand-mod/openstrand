"""Native Windows, read-only: every DSAnimatingSkinnedMeshInstance in a copy (cargo case meshes: the game's own and
the ones the mod draws on the partner). An instance has its interface vtable (ds.exe+0x3dd92d0) at +0x168.
Prints address, position (+b0), model (+10), render object (+48), collision instance (+50; 0 on the mod's cases),
the two id arrays (+90, +a0), +13c, +158, bytes +15c..+167, +188, +1da. With --dump ADDR.. prints 0x1e0 bytes of each
as qwords side by side (differences marked). Usage: meshscan.py PID BASE [--near X Y R] [--dump ADDR ADDR..]"""
import ctypes, ctypes.wintypes as w, struct, sys
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
k = ctypes.WinDLL('kernel32', use_last_error=True); pid = int(sys.argv[1]); base = imagemap.loaded(pid, int(sys.argv[2], 16))
h = k.OpenProcess(0x0410, False, pid)
class MBI(ctypes.Structure):
    _fields_ = [('BaseAddress', ctypes.c_void_p), ('AllocationBase', ctypes.c_void_p), ('AllocationProtect', w.DWORD), ('PartitionId', w.WORD),
                ('RegionSize', ctypes.c_size_t), ('State', w.DWORD), ('Protect', w.DWORD), ('Type', w.DWORD)]
k.VirtualQueryEx.argtypes = [w.HANDLE, ctypes.c_void_p, ctypes.POINTER(MBI), ctypes.c_size_t]; k.VirtualQueryEx.restype = ctypes.c_size_t
k.ReadProcessMemory.argtypes = [w.HANDLE, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
def rd(a, n):
    b = ctypes.create_string_buffer(n); g = ctypes.c_size_t()
    if not a or a >= 0x800000000000 or not k.ReadProcessMemory(h, a, b, n, ctypes.byref(g)): return b'\0' * n
    return b.raw
args = sys.argv[3:]
if args and args[0] == '--dump':
    blobs = [rd(int(a, 16), 0x1e0) for a in args[1:]]
    for o in range(0, 0x1e0, 8):
        vals = [struct.unpack_from('<Q', b, o)[0] for b in blobs]
        print(f'+{o:03x} ' + ' '.join(f'{v:016x}' for v in vals) + ('' if len(set(vals)) == 1 else '  <<'))
    sys.exit()
near = (float(args[1]), float(args[2]), float(args[3])) if args and args[0] == '--near' else None
needle = struct.pack('<Q', base + 0x3dd92d0); found = []; a = 0x10000; m = MBI()
while a < 0x7fffffff0000 and k.VirtualQueryEx(h, a, ctypes.byref(m), ctypes.sizeof(m)):
    size = m.RegionSize
    if m.State == 0x1000 and m.Protect == 0x04 and m.Type == 0x20000 and size <= 0x40000000:   # committed, RW, private
        blob = rd(a, size); i = blob.find(needle)
        while i >= 0:
            if i % 8 == 0 and i >= 0x168: found.append(a + i - 0x168)
            i = blob.find(needle, i + 8)
    a += size
for o in found:
    b = rd(o, 0x1e0); q = lambda off: struct.unpack_from('<Q', b, off)[0]; d = lambda off: struct.unpack_from('<I', b, off)[0]
    pos = struct.unpack_from('<3d', b, 0xb0)
    if near and ((pos[0] - near[0]) ** 2 + (pos[1] - near[1]) ** 2) ** .5 > near[2]: continue
    print(f'{o:x} pos {pos[0]:.2f},{pos[1]:.2f},{pos[2]:.2f} model {q(0x10):x} render {q(0x48):x} coll {q(0x50):x} ids90 {d(0x90)} idsa0 {d(0xa0)} '
          f'13c {d(0x13c):x} 158 {d(0x158)} flags {b[0x15c:0x168].hex()} 188 {q(0x188):x} 1da {b[0x1da]}')
print(len(found), 'instances')
