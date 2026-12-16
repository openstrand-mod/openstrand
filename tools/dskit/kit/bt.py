"""Native Windows, read-only: BT state (gazer manager with areas and gazers, catcher manager with territories, fight
records, life and cleared spheres, hunter manager). Usage: bt.py PID [all]   (all: every live gazer, not 8 near ones)"""
ALL = False
import ctypes, ctypes.wintypes as w, struct, sys
k = ctypes.WinDLL('kernel32'); ps = ctypes.WinDLL('psapi'); pid = int(sys.argv[1]); ALL = sys.argv[2:3] == ['all']; h = k.OpenProcess(0x0410, False, pid)
def rd(a, n):
    b = ctypes.create_string_buffer(n); g = ctypes.c_size_t()
    return b.raw[:g.value] if a and k.ReadProcessMemory(h, ctypes.c_void_p(a), b, n, ctypes.byref(g)) else b''
def q(a):
    b = rd(a, 8); return struct.unpack('<Q', b)[0] if len(b) == 8 else 0
def i32(a):
    b = rd(a, 4); return struct.unpack('<i', b)[0] if len(b) == 4 else 0
mods = (ctypes.c_void_p * 1024)(); need = w.DWORD(); ps.EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(need), 3)
sys.path.insert(0, __import__('os').path.dirname(__import__('os').path.abspath(__file__))); import imagemap   # Epic copy: RVAs through the build map
base = imagemap.loaded(pid, mods[0])
G = q(base + 0x7bebec0); C = q(base + 0x7bee060); H = q(base + 0x7becbd0); M = q(base + 0x7bbb8c0)
tf = rd(G + 0x238, 1); pos = rd(G + 0x118, 24)
print('gazer manager %x timefall %s sampled at %s' % (G, tf[0] if tf else '?', '%.1f,%.1f,%.1f' % struct.unpack('<ddd', pos) if len(pos) == 24 else '?'))
def areas(cnt_off, ptr_off, label):
    n = i32(G + cnt_off); p = q(G + ptr_off); out = []
    for i in range(min(max(n, 0), 256)):
        a = q(p + 8 * i); b = rd(a, 0x2a0)
        if len(b) < 0x2a0: continue
        x, y, z = struct.unpack_from('<ddd', b, 0x20); r, = struct.unpack_from('<f', b, 0x22c)
        out.append('%s at %.0f,%.0f,%.0f r %.0f enabled %d' % (b[0x98:0xa8].hex()[:12], x, y, z, r, b[0x29b]))
    print('%s areas %d' % (label, n)); [print('  ' + o) for o in out[:40]]
areas(0x320, 0x328, 'registered'); areas(0x330, 0x338, 'active')
n = i32(G + 0x78); ids = rd(q(G + 0x80), 4 * min(max(n, 0), 256)); print('live gazers', n)
units = q(M + 0x448); gu = 0
for i in range(min(i32(M + 0x440), 256)):
    u = q(units + 8 * i)
    if u and q(u) - base == 0x3da58a8: gu = u
fb = rd(gu + 0x30, 4); first = struct.unpack('<I', fb)[0] if len(fb) == 4 else 0; arr = q(gu + 0x48); import collections; hist = collections.Counter(); shown = 0; allu = []
for j in range(len(ids) // 4):
    gid, = struct.unpack_from('<I', ids, 4 * j)
    a = q(arr + 8 * ((gid & 0x1fff) - first)); b = rd(a, 0x3b0)
    if len(b) < 0x3b0: continue
    x, y, z = struct.unpack_from('<ddd', b, 0x28); fl, = struct.unpack_from('<I', b, 0x2e4); life, = struct.unpack_from('<f', b, 0x2b0); loc, = struct.unpack_from('<Q', b, 0x18)
    lod = struct.unpack_from('<I', b, 0x24)[0]; hist[(lod, hex(fl))] += 1; allu.append(rd(loc + 8, 16).hex()[:10] if loc else 'none')
    if (shown < 8 and lod == 2) or ALL: shown += 1; print('  gazer %x lod %d at %.0f,%.0f,%.0f flags %x life %.0f uuid %s' % (gid, lod, x, y, z, fl, life, rd(loc + 8, 16).hex()[:12] if loc else '-'))
print('  by (lod, flags):', dict(hist))
print('gazer uuids', ' '.join(sorted(allu)))
nt = i32(C + 0x308); tp = q(C + 0x310); print('catcher manager %x territories streamed %d records %d cleared spheres %d' % (C, nt, i32(C + 0x88), i32(C + 0xa8)))
for i in range(min(max(nt, 0), 64)):
    t = q(tp + 8 * i); b = rd(t, 0x90)
    if len(b) == 0x90: print('  territory %s encounter r %.0f annihilation r %.0f' % (b[8:24].hex()[:12], struct.unpack_from('<f', b, 0x80)[0], struct.unpack_from('<f', b, 0x84)[0]))
sp = rd(q(C + 0xb0), 16 * min(max(i32(C + 0xa8), 0), 64))
for i in range(len(sp) // 16): print('  cleared sphere %.0f,%.0f,%.0f r %.0f' % struct.unpack_from('<ffff', sp, 16 * i))
recs = q(C + 0x90)
for i in range(min(max(i32(C + 0x88), 0), 16)):
    r = rd(recs + 0x110 * i, 0x110)
    if len(r) == 0x110: print('  catcher record %d type %d active %d life %.2f' % (i, r[0x28], 0 if r[0xf0] else 1, struct.unpack_from('<f', r, 0xf4)[0]))
print('hunter manager %x crowd %x' % (H, q(H + 0x140)))
