"""Native Windows, read-only: the game's info log (the message feed): the HUD logic object, its item table (id, icon,
colour, sound, seconds, state mask, text when readable) and the entries now in its queue.
Usage: infolog.py PID BASE [--raw N]   (--raw N dumps the first N items' text resources as qwords)"""
import ctypes, struct, sys
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
sys.stdout.reconfigure(encoding='utf-8', errors='replace')
k = ctypes.WinDLL('kernel32'); pid = int(sys.argv[1]); base = imagemap.loaded(pid, int(sys.argv[2], 16)); h = k.OpenProcess(0x0410, False, pid)
k.ReadProcessMemory.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
def rd(a, n):
    b = ctypes.create_string_buffer(n); g = ctypes.c_size_t()
    if not a or a >= 0x800000000000 or not k.ReadProcessMemory(h, a, b, n, ctypes.byref(g)): return b'\0' * n
    return b.raw
q = lambda a: struct.unpack('<Q', rd(a, 8))[0]; d = lambda a: struct.unpack('<i', rd(a, 4))[0]
def ustr(handle):
    """The native UI string: handle -> {int32 references, int32 -1, int32 length, int32 capacity, UTF-16 text}."""
    if not handle: return ''
    n = struct.unpack('<i', rd(handle + 8, 4))[0]
    if not 0 <= n <= 400: return '?'
    return rd(handle + 0x10, 2 * n).decode('utf-16-le', 'replace')
def text_of(res):
    """Best effort: a UTF-8 or UTF-16 text reachable from a localized text resource."""
    for off in range(0x18, 0x50, 8):
        p = q(res + off); raw = rd(p, 160)
        s8 = raw.split(b'\0')[0]
        if len(s8) >= 6 and all(32 <= c < 127 or c >= 0xc2 for c in s8): return s8.decode('utf-8', 'replace')
        s16 = raw.decode('utf-16-le', 'replace').split('\0')[0]
        if len(s16) >= 6 and all(32 <= ord(c) < 0x3000 for c in s16): return s16
    return ''
owner = q(base + 0x7c00128); hud = q(owner + 0x48) if owner else 0
print(f'owner {owner:x} hud {hud:x} vtable rva {q(hud) - base if hud else 0:#x}')
if not hud: sys.exit()
table = q(hud + 0x20); count = d(table + 0x20); items = q(table + 0x28)
print(f'table {table:x} items {count}')
raw = int(sys.argv[4]) if len(sys.argv) > 4 and sys.argv[3] == '--raw' else 0
for i in range(max(0, min(count, 400))):
    it = q(items + 8 * i); b = rd(it + 0x20, 0x30); ident = struct.unpack_from('<I', b, 0)[0]; res = struct.unpack_from('<Q', b, 8)[0]
    states = sum(1 << j for j in range(16) if b[0x18 + j])
    print(f'{i:3} id {ident:08x} icon {b[0x10]} colour {b[0x11]} sound {b[0x12]} seconds {struct.unpack_from("<f", b, 0x14)[0]:.1f} states {states:04x} flags {b[0x28]}{b[0x29]} text {text_of(res)[:90]!r}')
    if i < raw: print('   res', ' '.join(f'{q(res + o):x}' for o in range(0, 0x60, 8)))
queue = hud + 0x28; n = d(queue + 0xfa0); print('queue count', n)
for i in range(100):
    e = rd(queue + 0x28 * i, 0x28); s = struct.unpack_from('<Q', e, 0)[0]
    if s and struct.unpack_from('<I', e, 8)[0]:
        print(f'  slot {i} id {struct.unpack_from("<I", e, 8)[0]:08x} order {struct.unpack_from("<I", e, 12)[0]} icon {e[0x14]} colour {e[0x15]} sound {e[0x16]} expiry {struct.unpack_from("<f", e, 0x18)[0]:.1f} flags {struct.unpack_from("<I", e, 0x20)[0]:x} states {struct.unpack_from("<I", e, 0x24)[0]:x} text {ustr(s)[:80]!r}')
print('ui clock', struct.unpack('<d', rd(q(base + 0x7be6318) + 0xd0, 8))[0])
