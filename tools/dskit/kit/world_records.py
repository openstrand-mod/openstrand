"""Native Windows, on a test copy only: the game's construction records, read from its memory.
Usage: world_records.py PID     one JSON line: {"records":[[id, type, owner, state, online id, has body, has collision, has marker], ...]}
Offsets: the mod's game_offsets.md, "Keeping structures out of the world"."""
import ctypes, json, struct, sys
k = ctypes.WinDLL('kernel32'); psapi = ctypes.WinDLL('psapi'); k.OpenProcess.restype = ctypes.c_void_p
h = k.OpenProcess(0x0410, False, int(sys.argv[1]))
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
M = q(B + 0x7bf4960); out = []
if M:
    count = u(M + 0x56a258); L = q(M + 0x56a260)
    for i in range(min(count, 3140)):
        o = q(L + 8 * i)
        if not o: continue
        raw = rd(o, 0x4b0)
        if len(raw) < 0x4b0: continue
        s = struct.unpack_from('<Q', raw, 0xb8)[0]; text = ''
        if s:
            size = u(s - 8)
            if 0 < size <= 64: text = rd(s, size).decode('ascii', 'replace')
        out.append([struct.unpack_from('<I', raw, 0x30)[0], raw[0x34], raw[0xb2], raw[0x36], text, any(raw[0x88:0x90]), any(raw[0x368:0x370]), any(raw[0x4a8:0x4b0])])
print(json.dumps({'records': out}))
