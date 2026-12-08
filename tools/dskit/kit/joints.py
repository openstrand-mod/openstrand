"""Native Windows, read-only: an entity's model pose joints (current record). Usage: joints.py PID ENTITY_HEX [INDEX..]
Prints the record index, the joint count and, per joint (all when no index is given), its local rotation (xyzw) and
translation. Layout: model +b8, record index +250, records +170 + 70*k (skeleton +20, joints +30, 30 bytes each)."""
import ctypes, struct, sys
k = ctypes.WinDLL('kernel32', use_last_error=True)
pid = int(sys.argv[1]); ent = int(sys.argv[2], 16); h = k.OpenProcess(0x0410, False, pid)
def rd(a, n):
    b = ctypes.create_string_buffer(n); got = ctypes.c_size_t()
    if not k.ReadProcessMemory(h, ctypes.c_void_p(a), b, n, ctypes.byref(got)): raise OSError(hex(a))
    return b.raw
q = lambda a: struct.unpack('<Q', rd(a, 8))[0]
model = q(ent + 0xb8); idx = struct.unpack('<i', rd(model + 0x250, 4))[0]; rec = model + 0x170 + 0x70 * idx
skel = q(rec + 0x20); joints = q(rec + 0x30); n = struct.unpack('<i', rd(skel + 0x20, 4))[0]
print('record', idx, 'joints', n)
want = [int(x) for x in sys.argv[3:]] or range(n)
for j in want:
    if 0 <= j < n:
        r = struct.unpack('<4f', rd(joints + 0x30 * j, 16)); t = struct.unpack('<3f', rd(joints + 0x30 * j + 0x10, 12))
        print(j, ' '.join(f'{v:.4f}' for v in r), ' '.join(f'{v:.4f}' for v in t))
