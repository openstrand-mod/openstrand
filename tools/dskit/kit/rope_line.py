"""Native Windows, on a disposable copy only: a climbing rope's line as the game keeps it, read from its memory.
Usage: rope_line.py PID ONLINE_ID DX DY DZ
One JSON line for the construction object whose online id is ONLINE_ID (the same list as world_records.py): `found` and
`offset` when its first 0x800 bytes hold the unit direction DX, DY, DZ (within 1e-3; the game keeps it at +0x540, the
mod's game offsets notes, "A climbing rope's line"), its place (+0x40), rope entity (+0x538), rope flags (+0x568) and state
(+0x36); `floats`: the match, or every unit vector found (at most 8) so a wrong line still shows what is there."""
import ctypes, json, math, struct, sys
if len(sys.argv) != 6 or sys.argv[1] in ('-h', '--help'): print(__doc__); sys.exit(0 if sys.argv[1:] in (['--help'], ['-h']) else 2)
k = ctypes.WinDLL('kernel32'); psapi = ctypes.WinDLL('psapi'); k.OpenProcess.restype = ctypes.c_void_p
h = k.OpenProcess(0x0410, False, int(sys.argv[1])); want = sys.argv[2]; line = [float(v) for v in sys.argv[3:6]]
def rd(a, n):
    b = ctypes.create_string_buffer(n); g = ctypes.c_size_t()
    return b.raw[:g.value] if k.ReadProcessMemory(ctypes.c_void_p(h), ctypes.c_void_p(a), b, n, ctypes.byref(g)) else b''
def q(a):
    r = rd(a, 8); return struct.unpack('<Q', r)[0] if len(r) == 8 else 0
def u(a):
    r = rd(a, 4); return struct.unpack('<I', r)[0] if len(r) == 4 else 0
mods = (ctypes.c_void_p * 1)(); n = ctypes.c_ulong(); psapi.EnumProcessModules(ctypes.c_void_p(h), mods, 8, ctypes.byref(n))
sys.path.insert(0, __import__('os').path.dirname(__import__('os').path.abspath(__file__))); import imagemap   # Epic copy: RVAs through the build map
B = imagemap.loaded(int(sys.argv[1]), mods[0])
M = q(B + 0x7bf4960); out = {'found': False, 'offset': None, 'floats': [], 'object': False}
if M:
    count = u(M + 0x56a258); L = q(M + 0x56a260)
    for i in range(min(count, 3140)):
        o = q(L + 8 * i)
        if not o: continue
        s = q(o + 0xb8); text = ''
        if s:
            size = u(s - 8)
            if 0 < size <= 64: text = rd(s, size).decode('ascii', 'replace')
        if text != want: continue
        raw = rd(o, 0x800); out['object'] = True
        out['position'] = list(struct.unpack_from('<3d', raw, 0x40)); out['entity'] = hex(struct.unpack_from('<Q', raw, 0x538)[0]); out['flags568'] = raw[0x568]; out['state'] = raw[0x36]
        for off in [0x540] + list(range(0, len(raw) - 11, 4)):   # where the game keeps it first: (1, 0, 0) is also a rotation row
            f = struct.unpack_from('<3f', raw, off)
            if all(math.isfinite(x) and abs(x - y) < 1e-3 for x, y in zip(f, line)):
                out.update(found=True, offset=off, floats=list(f)); break
        if not out['found']:
            for off in range(0, len(raw) - 15, 4):
                f = struct.unpack_from('<4f', raw, off)
                if all(math.isfinite(x) for x in f) and abs(f[1] ** 2 + f[2] ** 2 + f[3] ** 2 - 1) < 1e-3 and len(out['floats']) < 8:
                    out['floats'].append([off + 4] + list(f[1:]))
        break
print(json.dumps(out))
