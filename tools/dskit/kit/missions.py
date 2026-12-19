"""Native Windows, read-only: the mission system (image+0x7c0aff8): orders with id, state, instance, display number;
cargo records that belong to an order; the six event-list counts that gate saving. Usage: missions.py PID [all]
[units=ID,ID]   (ids in hex: those orders' unit rows are always printed, beyond the 40 rows `all` shows)"""
import ctypes, ctypes.wintypes as w, struct, sys
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import imagemap   # a store copy: RVAs through its build map
k = ctypes.WinDLL('kernel32'); ps = ctypes.WinDLL('psapi'); pid = int(sys.argv[1]); h = k.OpenProcess(0x0410, False, pid)
def rd(a, n):
    b = ctypes.create_string_buffer(n); g = ctypes.c_size_t()
    return b.raw[:g.value] if a and k.ReadProcessMemory(h, ctypes.c_void_p(a), b, n, ctypes.byref(g)) else b''
def q(a):
    b = rd(a, 8); return struct.unpack('<Q', b)[0] if len(b) == 8 else 0
mods = (ctypes.c_void_p * 1024)(); need = w.DWORD(); ps.EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(need), 3); base = imagemap.loaded(pid, mods[0])
STATE = {1: 'Available', 2: 'Ready', 4: 'Progress', 8: 'Failed', 16: 'Success', 32: 'Cancel', 64: 'NotAvailable', 128: 'Returned', 256: 'Used', 512: 'Missing', 1024: 'Consign', 2048: 'CompleteAutomation'}
S = q(base + 0x7c0aff8); print('mission system %x' % S)
extra = {int(x, 16) for a in sys.argv[2:] if a.startswith('units=') for x in a[6:].split(',') if x}
everything = any(not a.startswith('units=') for a in sys.argv[2:]); import collections
for off in (0x108, 0x110, 0x118):
    A = q(S + off); hd = rd(A, 16)
    if len(hd) < 16: print('array +%x unreadable' % off); continue
    n, = struct.unpack_from('<i', hd, 0); p, = struct.unpack_from('<Q', hd, 8)
    blob = rd(p, min(max(n, 0), 20000) * 0xa0); hist = collections.Counter(); shown = 0
    for i in range(len(blob) // 0xa0):
        e = blob[i * 0xa0:(i + 1) * 0xa0]; mid, = struct.unpack_from('<Q', e, 0x38)
        if not mid: continue
        st, = struct.unpack_from('<H', e, 0x2c); res, inst = struct.unpack_from('<QQ', e, 0); hist[STATE.get(st, st)] += 1
        if st in (1, 16, 64, 256) and not inst and not everything: continue
        r = rd(res, 0x80); no = struct.unpack_from('<I', r, 0x40)[0] if len(r) == 0x80 else -1; det = r[0x46] if len(r) == 0x80 else -1
        print(' +%x id %x state %s mask %x flags %x instance %s no %d detail %d' % (off, mid, STATE.get(st, st), e[0x2a], struct.unpack_from('<I', e, 0x30)[0], 'yes' if inst else 'no', no, det)); shown += 1
    print('array +%x: %d entries, states %s' % (off, n, dict(hist)))
# Cargo records with a mission id: the cargo manager (image+0x7bf4968), record arrays at +0x46d330 (count) / +0x46d338.
C = q(base + 0x7bf4968); cnt = struct.unpack('<i', rd(C + 0x46d330, 4) or b'\0\0\0\0')[0]; arr = q(C + 0x46d338)
print('cargo manager %x records %d' % (C, cnt))
for i in range(min(max(cnt, 0), 2048)):
    rec = q(arr + 8 * i); b = rd(rec, 0x240)
    if len(b) < 0x240: continue
    mid, = struct.unpack_from('<Q', b, 0xb0)
    if mid: print(' cargo %d mission %x flags204 %x point %d live %d kind %d unit %d at %.1f,%.1f,%.1f' % ((i, mid, struct.unpack_from('<I', b, 0x204)[0], struct.unpack_from('<i', b, 0xa0)[0], b[0x21], b[0x20], b[0xdc]) + struct.unpack_from('<ddd', b, 0x38)))
# Unit delivery table: T = *(S+0x18): rows at T+8, capacity u32 at T+0x14, rows 0x38: hash u32 @0, key u64 @8, value @0x10 (state u16 @+8).
T = q(S + 0x18); rows = q(T + 8); cap = struct.unpack('<I', rd(T + 0x14, 4) or b'\0\0\0\0')[0]
tb = rd(rows, min(cap, 20000) * 0x38); used = 0; shown = 0
for i in range(len(tb) // 0x38):
    r = tb[i * 0x38:(i + 1) * 0x38]; hsh, = struct.unpack_from('<I', r, 0)
    if not hsh: continue
    used += 1; key, = struct.unpack_from('<Q', r, 8); st, = struct.unpack_from('<H', r, 0x18)
    if (everything and shown < 40) or (key & 0xffc0ffffffffffff) in (0x372d7, 0x36330, 0x3112a) or (key & 0xffc0ffffffffffff) in extra:
        print(' unit key %x (mission %x unit %d) state %d raw %s' % (key, key & 0xffc0ffffffffffff, key >> 48 & 0x3f, st, r[0x10:0x38].hex())); shown += 1
print('unit table %x: capacity %d, rows in use %d' % (T, cap, used))
# The six event lists that gate saving (mod/delivery.h; game_offsets.md "the save gate"): counts at +0x814f0, 0x10
# apart, read-only. All below 1 means the autosave step and the save processor may run.
try: print('save gate counts ' + ' '.join(str(struct.unpack('<i', rd(S + 0x814f0 + 0x10 * i, 4))[0]) for i in range(6)))
except struct.error: print('save gate unreadable')
