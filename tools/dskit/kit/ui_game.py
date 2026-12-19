"""Native Windows, on a test copy only: the porter's real gauges and the game's common dialogue.
Usage: ui_game.py PID                     one JSON line: stamina, blood, battery (value, maximum), dialogue (up, body, rows)
       ui_game.py PID telop               one JSON line: the game's caption queue, oldest first (ending, text: the first
                                          line; lines: every line, at most 8, 8-byte handles assumed; ASCII text only)
       ui_game.py PID set NAME VALUE      writes stamina, blood or battery (a test lowers one to see it kept or not)
Offsets: the mod's game_offsets.md, "Blood, stamina and battery" and "Common dialogue"."""
import ctypes, json, struct, sys
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
k = ctypes.WinDLL('kernel32'); psapi = ctypes.WinDLL('psapi'); k.OpenProcess.restype = ctypes.c_void_p
pid = int(sys.argv[1]); h = k.OpenProcess(0x0438, False, pid)
def rd(a, n):
    b = ctypes.create_string_buffer(n); g = ctypes.c_size_t()
    return b.raw[:g.value] if k.ReadProcessMemory(ctypes.c_void_p(h), ctypes.c_void_p(a), b, n, ctypes.byref(g)) else b''
def q(a): return struct.unpack('<Q', rd(a, 8))[0]
def f(a): return round(struct.unpack('<f', rd(a, 4))[0], 2)
mods = (ctypes.c_void_p * 1)(); n = ctypes.c_ulong(); psapi.EnumProcessModules(ctypes.c_void_p(h), mods, 8, ctypes.byref(n)); B = imagemap.loaded(pid, mods[0])
m = q(B + 0x7bc7568); count = struct.unpack('<i', rd(m + 0x38, 4))[0]; L = q(m + 0x40); P = None
for i in range(count):
    p = q(L + 8 * i)
    if struct.unpack('<I', rd(p + 0x88, 4))[0] == 0: P = p
E = q(P + 0x70); S = q(E + 0x54e0); D = q(E + 0x54c8)
PLACES = dict(stamina=(S + 0x110, S + 0x104), blood=(S + 0xc0, S + 0xc4), battery=(D + 0x4810, D + 0x4814))
def counted(raw):
    """The text of a counted UI string (the mod's uiprobe.h uiString: refcount, hash, length, then UTF-16 from +0x10);
    None when the bytes are not one."""
    if len(raw) < 0x12: return None
    n = struct.unpack_from('<I', raw, 8)[0]; end = 0x10 + 2 * n
    if not 0 < n < 1000 or len(raw) < end + 2 or raw[end:end + 2] != b'\0\0': return None
    t = raw[0x10:end].decode('utf-16-le', 'ignore')
    return t if '\0' not in t else None
def text(handle):
    # A counted string first. Else every even offset is tried, plain text before a longer run of other letters: that can
    # still take the bytes next to a short label ("Go") for it.
    raw = rd(handle, 2048); exact = counted(raw)
    if exact is not None: return exact
    best = (False, 0, '')
    for at in range(4, 40, 2):
        t = raw[at:].decode('utf-16-le', 'ignore').split('\0')[0]
        if t and all(c == '\n' or (' ' <= c < '\ud800') for c in t):
            best = max(best, (all(c == '\n' or ' ' <= c < 'ɐ' or '‐' <= c <= '‧' for c in t), len(t), t))
    return best[2]
if len(sys.argv) > 2 and sys.argv[2] == 'set':
    v = struct.pack('<f', float(sys.argv[4])); w = ctypes.c_size_t()
    sys.exit(0 if k.WriteProcessMemory(ctypes.c_void_p(h), ctypes.c_void_p(PLACES[sys.argv[3]][0]), v, 4, ctypes.byref(w)) else 1)
owner = q(B + 0x7c00128)
if len(sys.argv) > 2 and sys.argv[2] == 'telop':
    def ascii_text(handle):
        raw = rd(handle, 1024); best = ''
        for at in range(4, 40, 2):
            t = raw[at:].decode('utf-16-le', 'ignore').split('\0')[0]
            if len(t) > len(best) and all(' ' <= c < '\x7f' for c in t): best = t
        return best
    queue = q(owner + 0xa0); n = struct.unpack('<i', rd(queue + 0x38, 4))[0]; first = q(queue + 0x40); out = []
    def every_line(e, lines):
        # Lines count at +0x18 (game_offsets.md, "Common telop"); the array's entries read as handles like the first.
        out = []
        try:
            for j in range(max(0, min(struct.unpack('<i', rd(e + 0x18, 4))[0], 8))): out.append(ascii_text(q(lines + 8 * j)))
        except Exception: pass   # a layout that is not this one: the lines read so far
        return out
    for i in range(min(n, 16)):
        e = first + i * 0x140; lines = q(e + 0x20); out.append(dict(ending=rd(e + 0x130, 1)[0] != 0, text=ascii_text(q(lines)) if lines else '',
                                                                 lines=every_line(e, lines) if lines else []))
    print(json.dumps(out)); sys.exit(0)
dlg = q(owner + 0x2c0); up = rd(dlg + 0x20, 1)[0] != 0
print(json.dumps(dict({n: [f(a), f(b)] for n, (a, b) in PLACES.items()}, up=up, body=text(q(dlg + 0x58)), rows=[text(q(dlg + 0x40 + 8 * i)) for i in range(3)])))
