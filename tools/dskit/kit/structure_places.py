"""Native Windows, on a test copy only: where the structures stand, from the table the mod's travel reads (mod/structures.h).
Usage: structure_places.py PID     one JSON line: {"places":[[id, x, y, z], ...]}"""
import ctypes, json, os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
MANAGER, TABLE_END, STRIDE, RECORDS = 0x7bf4960, 0x5699c8 + 0x710, 0x710, 640


def places(raw):
    """The records of the raw table: an id and a finite place; an empty record has neither."""
    out = []
    for at in range(0, len(raw) - STRIDE + 1, STRIDE):
        first, second = struct.unpack_from('<Q', raw, at)[0], struct.unpack_from('<Q', raw, at + 16)[0]
        ident = struct.unpack_from('<I', raw, at + 0x18)[0]
        if not first or second != first + 0x10 or not ident: continue   # not a constructed record (mod/travel.cpp structures)
        out.append([ident, *(round(v, 2) for v in struct.unpack_from('<3d', raw, at + 0x28))])
    return out


def clear_spot(around, found, clearance=75.0, step=30.0, rings=10):
    """The point nearest to AROUND (x, y, z) with no structure within CLEARANCE m across, on a grid of STEP m; None if none."""
    tries = [(around[0] + i * step, around[1] + j * step) for i in range(-rings, rings + 1) for j in range(-rings, rings + 1)]
    for x, y in sorted(tries, key=lambda p: (p[0] - around[0]) ** 2 + (p[1] - around[1]) ** 2):
        if all((x - r[1]) ** 2 + (y - r[2]) ** 2 >= clearance ** 2 for r in found): return x, y, around[2]
    return None


if __name__ == '__main__':
    k = ctypes.WinDLL('kernel32'); psapi = ctypes.WinDLL('psapi'); k.OpenProcess.restype = ctypes.c_void_p
    pid = int(sys.argv[1]); h = ctypes.c_void_p(k.OpenProcess(0x0410, False, pid))
    def rd(a, n):
        b = ctypes.create_string_buffer(n); g = ctypes.c_size_t()
        return b.raw[:g.value] if k.ReadProcessMemory(h, ctypes.c_void_p(a), b, n, ctypes.byref(g)) else b''
    mods = (ctypes.c_void_p * 1)(); n = ctypes.c_ulong(); psapi.EnumProcessModules(h, mods, 8, ctypes.byref(n))
    slot = rd(imagemap.loaded(pid, mods[0]) + MANAGER, 8); manager = struct.unpack('<Q', slot)[0] if len(slot) == 8 else 0
    raw = rd(manager + TABLE_END - RECORDS * STRIDE, RECORDS * STRIDE) if manager else b''
    print(json.dumps({'places': places(raw)}) if raw else json.dumps({'error': 'the structure table is not readable'}))
