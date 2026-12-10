"""Native Windows: a game's looks state from process memory, and (lab only) setting the porter's looks for a live check.

Usage:
  looks_read.py PID porter                 the porter's outfit bytes, exos index, body variant (what the mod sends)
  looks_read.py PID body ADDR_HEX          the suit colour shader variable and the variation components of a body entity
                                           (a copy of another player: `gear 9` prints its address, decimal)
  looks_read.py PID heads ADDR_HEX         every direct child of a body with its helper, visibility and each component's
                                           resource name/hash and cap/glasses role (read-only head-item acceptance check)
  looks_read.py PID set KEY=N [KEY=N..]    write the porter's bytes (read-modify-write, one byte each); keys: suit cap exos
                                           lens0 lens1 frame0 frame1 variant. A lab test of the SENDER side: the game is not told.
Offsets: mod/looks.h (inventory +4bdc..+4be1, exos at porter +a60+3a50, streaming variant +74); the shader variable table is
art parts data (+180) -> +f0 object, count +50, entries at +58 of 0x28 bytes (key +0, hash +8, value float[count] +c,\ncount +1c) whose key's low half is the variable's hash 0x2967e719 (0x284cda0 and 0x22bdcc0 write the same entry).

The cap/glasses head items are found by the CRC32C the game computes over the accessory component resource's name
(0x190D040, masked to 31 bits; cached at the string's text-0xc, -1 until first asked). The names are cap00..cap02 and
glasses_a..glasses_d. The game's colour handler 0x284CEB0 applies the outfit bytes only to cap00, glasses_a and
glasses_b: a copy named cap01/cap02/glasses_c/d is not one of the components that handler colours (the map 0x283EF40
knows them as other parts). The outfit bytes 0x17 and 0x18 are special (the setters 0x284AA30/0x284ABF0 apply a mesh
resource on the standard item), 0xff is none, and cap 0 means no cap. A live
acceptance run therefore separates the three failures:
  1. sample: `porter` on the sender must show a real cap colour (1..14) and/or glasses lens/frame for A or B, not
     0xff, 0x17 or 0x18;
  2. relay: `body BODY` on the receiver shows the suit-colour entry (hash 0x2967e719) after `LOOKS ... suit colour set`;
  3. render: `heads BODY` on the receiver shows the head-item copy and its role. If it is cap00/glasses_a/glasses_b
     and the mod logs no `LOOKS ... set`, the native call was refused or not made; if it is cap01/cap02/glasses_c/d,
     the sender is wearing a head item the game does not colour, so the run must use cap00/glasses_a/glasses_b.

Offsets and tags: mod/looks.h and mod/game_offsets.md "Suit colour, cap and glasses: where they live (E1)".
Read-only except `set`."""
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
# The accessory component resource names the game hashes (0x190D040) and compares/maps: 0x284CEB0 colours only the
# first three; 0x283EF40 knows all seven (cap00/cap01/cap02 and glasses_a..d). The values are the CRC32C, 31 bits.
TAGS = {0x6322d3ac: 'cap00', 0x114950af: 'cap01', 0x0219a35b: 'cap02',
        0x619bd36c: 'glasses_a', 0x72cb2098: 'glasses_b',
        0x00a0a39b: 'glasses_c', 0x546ac770: 'glasses_d'}
COLOUR_ROLES = {'cap00': 'cap', 'glasses_a': 'glasses_a', 'glasses_b': 'glasses_b'}


def _crc32c_table():
    table = []
    for i in range(256):
        v = i
        for _ in range(8):
            v = (v >> 1) ^ 0x82F63B78 if v & 1 else v >> 1
        table.append(v)
    return tuple(table)


_CRC32C = _crc32c_table()


def crc32c(data, acc=0):
    """The game's crc32 instruction chain: CRC32C (Castagnoli), start `acc`, no inversion."""
    for b in data:
        acc = _CRC32C[(acc ^ b) & 0xff] ^ (acc >> 8)
    return acc & 0xffffffff


def name_hash(cache, data):
    """The game's cached name hash: the cached value unless -1; else CRC32C of the bytes, 31 bits. 0: nothing."""
    if cache != 0xffffffff:
        return cache
    if not data:
        return 0
    return crc32c(data) & 0x7fffffff


def tag_name(hash_):
    """The head-item resource name for a known tag, or None."""
    return TAGS.get(hash_)


def tag_role(hash_):
    """The cap/glasses role the game's colour handler applies to this tag, or None."""
    return COLOUR_ROLES.get(TAGS.get(hash_))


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


def cstring(p, address, limit=64):
    """A bounded printable C string, empty when unreadable."""
    if not address:
        return ''
    raw = p.rd(address, limit)
    text = raw.split(b'\0', 1)[0]
    return ''.join(chr(b) if 32 <= b < 127 else '?' for b in text)


def heads_state(p, body, limit=64):
    """The depth-one children of a body and each component's head-item name and role (mod/looks.cpp headsOf).

    Reads the same fields the mod does, but computes the name hash when the string's cache is still -1: a fresh
    copy has not asked for its hash yet, so a cache-only read reports no tag and hides a working cap/glasses copy.
    """
    rows, child, n = [], p.q(body + 0x78), 0
    while child and n < limit:
        comps = []
        cnt, arr = p.u32(child + 0x90), p.q(child + 0x98)
        for i in range(min(cnt, 64) if arr else 0):
            c = p.q(arr + 8 * i)
            if not c:
                continue
            owner, res = p.q(c + 0x48), p.q(c + 0x30)
            text = p.q(res + 0x20) if res else 0
            cache = p.u32(text - 0xc) if text else 0
            length = p.u32(text - 8) if text else 0
            data = p.rd(text, length) if text and 0 < length <= 256 else b''
            h = name_hash(cache, data)
            comps.append({'component': hex(c), 'owner': hex(owner), 'resource': hex(res),
                          'text': hex(text), 'cache': hex(cache), 'computed': cache == 0xffffffff,
                          'name': cstring(p, text) if text else '',
                          'hash': hex(h) if h else None, 'tag': tag_name(h), 'role': tag_role(h)})
        flags = p.q(child + 0x88)
        mover = p.q(child + 0xb0)
        nameptr = p.q(mover + 0xb0) if mover else 0
        rows.append({'child': hex(child), 'helper': cstring(p, nameptr), 'flags': hex(flags),
                     'visible': bool(flags & 0x2), 'components': cnt, 'component_rows': comps,
                     'tags': [r['hash'] for r in comps if r['hash']],
                     'roles': [r['role'] for r in comps if r['role']]})
        child, n = p.q(child + 0x80), n + 1
    return rows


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
        elif mode == 'heads':
            print(json.dumps(heads_state(p, int(argv[3], 16))))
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
