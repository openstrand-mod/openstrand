"""Native Windows, on a test copy only: the game's ziplines and their links, read from its memory.
Usage: zipline_records.py PID     one JSON line: {"ziplines":[[id, type, owner, state, online id, world, [x, y, z], level, [linked ids]], ...]}
A linked id is the other zipline's online id, else its construction id, else "?" (a record this table does not hold).
Offsets: the mod's game_offsets.md, "Ziplines: how the game links them" and "Keeping structures out of the world"."""
import json, os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))   # run with -I: isolated mode leaves this folder off sys.path
from groupstate import Process
process = Process(int(sys.argv[1]))
rd = process.read
base = B = process.base
def q(a): return struct.unpack('<Q', rd(a, 8))[0]
def u(a): return struct.unpack('<I', rd(a, 4))[0]
def text(p):
    return rd(p, 96).split(b'\0')[0].decode('utf-8', 'replace') if p else ''
pid = int(sys.argv[1])
OBJECT_CLASS, RECORD_CLASS = B + 0x3ddcc38, B + 0x3ddcde8
M = q(B + 0x7bf4960); zips = {}
if M:
    count = u(M + 0x56a258); L = q(M + 0x56a260)
    if count > 3140: raise ValueError('invalid construction count')
    for i in range(min(count, 3140)):
        o = q(L + 8 * i)
        if not o or q(o) != OBJECT_CLASS or q(o + 0x18) != RECORD_CLASS: continue
        raw = rd(o, 0x540)
        if len(raw) < 0x540: continue
        s = struct.unpack_from('<Q', raw, 0xb8)[0]; text = ''
        if s:
            size = u(s - 8)
            if 0 < size <= 64: text = rd(s, size).decode('ascii', 'replace')
        cnt, cap, entries = struct.unpack_from('<iiQ', raw, 0x528); links = []
        if 0 <= cnt <= min(cap, 128) and (cnt == 0 or entries):
            data = rd(entries, 24 * cnt) if cnt else b''
            links = [struct.unpack_from('<Q', data, 24 * j)[0] for j in range(len(data) // 24)]
        zips[o + 0x18] = dict(id=struct.unpack_from('<I', raw, 0x30)[0], type=raw[0x34], owner=raw[0xb2], state=raw[0x36], online=text,
                              world=struct.unpack_from('<H', raw, 0x38)[0], at=[round(v, 2) for v in struct.unpack_from('<3d', raw, 0x40)],
                              level=struct.unpack_from('<I', raw, 0x84)[0], links=[t for t in links if t])
def name(r):
    z = zips.get(r); return '?' if z is None else (z['online'] or str(z['id']))
print(json.dumps({'ziplines': [[z['id'], z['type'], z['owner'], z['state'], z['online'], z['world'], z['at'], z['level'], [name(t) for t in z['links']]] for z in zips.values()]}))

process.close()
