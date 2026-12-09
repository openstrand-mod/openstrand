"""Native Windows: a game's looks state from process memory, and (lab only) setting the porter's looks for a live check.

Usage:
  looks_read.py PID porter                 the porter's outfit bytes, exos index, body variant (what the mod sends)
  looks_read.py PID body ADDR_HEX          the suit colour shader variable and the variation components of a body entity
                                           (a copy of another player: `gear 9` prints its address, decimal)
  looks_read.py PID set KEY=N [KEY=N..]    write the porter's bytes (read-modify-write, one byte each); keys: suit cap exos
                                           lens0 lens1 frame0 frame1 variant. A lab test of the SENDER side: the game is not told.
Offsets: mod/looks.h (inventory +4bdc..+4be1, exos at porter +a60+3a50, streaming variant +74); the shader variable table is
art parts data (+180) -> +f0 object, count +50, entries at +58 of 0x28 bytes (key +0, hash +8, value float[count] +c,\ncount +1c) whose key's low half is the variable's hash 0x2967e719 (0x284cda0 and 0x22bdcc0 write the same entry). Read-only except `set`."""
import ctypes
import json
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from progress_read import Proc, porter_entity  # noqa: E402

INV, STREAM, EXOS = 0x54c8, 0x54f8, 0xa60 + 0x3a50
OUTFIT = 0x4bdc
NAMES = ('lens0', 'lens1', 'frame0', 'frame1', 'cap', 'suit')
HASH = 0x2967e719


def porter_state(p):
    ent = porter_entity(p, p.base)
    if not ent:
        return None
    inv, sc = p.q(ent + INV), p.q(ent + STREAM)
    raw = p.rd(inv + OUTFIT, 6)
    out = {'porter': hex(ent), 'inventory': hex(inv), 'exos': (p.rd(ent + EXOS, 1) or b'\xff')[0],
           'variant': (p.rd(sc + 0x74, 1) or b'\xff')[0]}
    out.update({n: raw[i] for i, n in enumerate(NAMES)} if len(raw) == 6 else {})
    return out


def body_state(p, body):
    vt = p.q(body)
    art = p.q(body + 0x180)
    holder = p.q(art + 0xf0) if art else 0
    out = {'body': hex(body), 'vtable_rva': hex(vt - p.base) if vt else None, 'art': hex(art), 'holder': hex(holder), 'colour_entries': []}
    if holder:
        count, arr = p.i32(holder + 0x50), p.q(holder + 0x58)
        out['table_count'] = count
        if arr and 0 <= count <= 4096:
            raw = p.rd(arr, count * 0x28)
            for i in range(len(raw) // 0x28):
                row = raw[i * 0x28:(i + 1) * 0x28]
                key = struct.unpack_from('<Q', row, 0)[0]
                if key & 0xffffffff == HASH:
                    # entry: +0 key, +8 hash, +c float[count] (0x22bdcc0 copies the value there), +1c count
                    out['colour_entries'].append({'key': hex(key), 'value': round(struct.unpack_from('<f', row, 0xc)[0], 3), 'count': row[0x1c],
                                                  'floats': [round(f, 3) for f in struct.unpack_from('<4f', row, 0xc)]})
    n, comps = p.u32(body + 0x90), p.q(body + 0x98)
    res = []
    if comps and n <= 512:
        raw = p.rd(comps, n * 8)
        for i in range(len(raw) // 8):
            c = struct.unpack_from('<Q', raw, i * 8)[0]
            if c and p.q(c + 0x48) == body:
                res.append(hex(p.q(c + 0x30)))
    out['components'] = n
    out['component_resources'] = res
    return out


def write_byte(pid, address, value):
    k = ctypes.WinDLL('kernel32', use_last_error=True)
    k.OpenProcess.restype = ctypes.c_void_p
    k.WriteProcessMemory.argtypes = (ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t))
    h = k.OpenProcess(0x0038 | 0x0400, False, pid)
    if not h:
        return False
    buf, got = ctypes.create_string_buffer(bytes([value])), ctypes.c_size_t()
    ok = k.WriteProcessMemory(ctypes.c_void_p(h), ctypes.c_void_p(address), buf, 1, ctypes.byref(got))
    k.CloseHandle(ctypes.c_void_p(h))
    return bool(ok) and got.value == 1


def main(argv):
    if len(argv) < 3:
        print(__doc__.strip())
        return 2
    pid, mode = int(argv[1]), argv[2]
    p = Proc(pid)
    try:
        if mode == 'porter':
            print(json.dumps(porter_state(p)))
        elif mode == 'body':
            print(json.dumps(body_state(p, int(argv[3], 16))))
        elif mode == 'heads':   # the depth-one children of a body with the name hash of each component's resource (mod/looks.cpp headsOf)
            body = int(argv[3], 16)
            rows, child, n = [], p.q(body + 0x78), 0
            while child and n < 64:
                comps = []
                cnt, arr = p.u32(child + 0x90), p.q(child + 0x98)
                for i in range(min(cnt, 64) if arr else 0):
                    c = p.q(arr + 8 * i)
                    res = p.q(c + 0x30) if c else 0
                    text = p.q(res + 0x20) if res else 0
                    h = p.u32(text - 0xc) if text else 0
                    if h:
                        comps.append(hex(h))
                rows.append({'child': hex(child), 'flags': hex(p.q(child + 0x88)), 'tags': comps})
                child, n = p.q(child + 0x80), n + 1
            print(json.dumps(rows))
        elif mode == 'set':
            ent = porter_entity(p, p.base)
            inv = p.q(ent + INV) if ent else 0
            if not inv:
                print(json.dumps({'error': 'no porter'}))
                return 1
            done = {}
            for kv in argv[3:]:
                key, val = kv.split('=')
                val = int(val)
                if key == 'exos':
                    done[key] = write_byte(pid, ent + EXOS, val)
                elif key == 'variant':   # the streaming control's body variant: 0 is the porter suit (a short lab test of the sender's flag)
                    done[key] = write_byte(pid, p.q(ent + STREAM) + 0x74, val)
                elif key in NAMES:
                    done[key] = write_byte(pid, inv + OUTFIT + NAMES.index(key), val)
                else:
                    done[key] = 'unknown key'
            print(json.dumps({'written': done, 'now': porter_state(p)}))
        else:
            print(__doc__.strip())
            return 2
    finally:
        p.close()
    return 0


if __name__ == '__main__':
    raise SystemExit(main(sys.argv))
