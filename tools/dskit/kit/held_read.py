"""Native Windows, read-only: an entity's per-hand film props (E5 held items, mod/held.h).

Usage:
  held_read.py PID props BODY_HEX    one JSON object: every direct child of BODY whose entity resource path is a
                                     cutscene prop, with its hand helper, visibility, resource path, world position,
                                     distance from the body and the local offset from the hand helper.

The body of another player is the entity the mod made for him (`puppet.cargo gear 9` prints `GEARBODY player ID body
DEC`). A film prop is an entity whose resource path starts with `ds/entities/cinematics/`; the mod makes one for the item
a player holds from the path/GUID in held.cpp's prop table and hangs it on `MTP_R_Hand_a` / `MTP_L_Hand_a`. Nothing is
written: this is the read-only identity and placement check of an acceptance run.

Layouts (mod/held.h, mod/gear.h, build 13300582): entity +0x78 first child, +0x80 next sibling, +0x88 flags (bit 1
visible), +0xb0 mover, +0xc8 world position (3 doubles); the resource path is entity +0x58 -> handle -> entry, the
entry's String pointer at +0x0, at most 96 printable characters; a helper mover's name is at mover +0xb0 (63 bytes) and
its local matrix at mover +0x60 (16 floats, the translation in the last row). A mover is only reported when its name is
one of the hand helpers.
"""
import ctypes
import ctypes.wintypes as w
import json
import math
import struct
import sys

ENTITY_FIRST_CHILD = 0x78
ENTITY_NEXT_SIBLING = 0x80
ENTITY_FLAGS = 0x88
ENTITY_MOVER = 0xb0
ENTITY_POSITION = 0xc8
RESOURCE_REF = 0x58
ENTRY_STRING = 0x0
MAX_PATH = 96
MAX_SIBLINGS = 64
MAX_HELPER = 63
HELPER_NAME = 0xb0
LOCAL_MATRIX = 0x60
VISIBLE = 1 << 1
HELPER_PREFIXES = ('MTP_R_Hand_', 'MTP_L_Hand_')


def hand_of(helper):
    """The hand a helper name names: right, left, or none (mod::held::handOf)."""
    if len(helper) != 12 or helper[11] < 'a' or helper[11] > 'c':
        return 'none'
    if helper.startswith('MTP_R_Hand_'):
        return 'right'
    if helper.startswith('MTP_L_Hand_'):
        return 'left'
    return 'none'


def is_film_prop(path):
    """Whether an entity resource path is one of the cutscene film props the mod may spawn."""
    return isinstance(path, str) and path.startswith('ds/entities/cinematics/')


def summarise(rows):
    """The JSON object from the per-child rows: props, their names by hand and the counts."""
    props = [r for r in rows if is_film_prop(r.get('path'))]
    right = [r for r in props if r['hand'] == 'right']
    left = [r for r in props if r['hand'] == 'left']
    return dict(props=props, right=right[0] if right else None, left=left[0] if left else None,
                count=len(props), right_count=len(right), left_count=len(left),
                unhanded=sum(1 for r in props if r['hand'] == 'none'))


class Proc:
    def __init__(self, pid):
        self.k = ctypes.WinDLL('kernel32', use_last_error=True)
        self.h = self.k.OpenProcess(0x0410, False, pid)

    def read(self, address, size):
        if not address or not self.h:
            return None
        buf = ctypes.create_string_buffer(size)
        got = ctypes.c_size_t()
        if not self.k.ReadProcessMemory(self.h, ctypes.c_void_p(address), buf, size, ctypes.byref(got)) or got.value != size:
            return None
        return buf.raw

    def u64(self, address):
        raw = self.read(address, 8)
        return None if raw is None else struct.unpack('<Q', raw)[0]

    def cstr(self, address, limit):
        raw = self.read(address, limit + 1)
        if raw is None:
            return ''
        end = raw.find(b'\0')
        if end < 0:
            return ''
        text = raw[:end]
        if not text or any(c < 32 or c > 126 for c in text):
            return ''
        return text.decode('ascii')

    def doubles(self, address, n):
        raw = self.read(address, 8 * n)
        return None if raw is None else list(struct.unpack('<' + 'd' * n, raw))

    def floats(self, address, n):
        raw = self.read(address, 4 * n)
        return None if raw is None else list(struct.unpack('<' + 'f' * n, raw))


def resource_path(p, entity):
    box = p.u64(entity + RESOURCE_REF)
    entry = p.u64(box) if box else None
    text = p.u64(entry + ENTRY_STRING) if entry else None
    return p.cstr(text, MAX_PATH) if text else ''


def vec_distance(a, b):
    return math.sqrt(sum((a[i] - b[i]) ** 2 for i in range(3)))


def row_for(p, entity, body_at):
    flags = p.u64(entity + ENTITY_FLAGS)
    mover = p.u64(entity + ENTITY_MOVER)
    helper, mover_vtable = '', None
    offset = None
    if mover:
        mover_vtable = p.u64(mover)
        text = p.u64(mover + HELPER_NAME)
        helper = p.cstr(text, MAX_HELPER) if text else ''
        matrix = p.floats(mover + LOCAL_MATRIX, 16)
        if matrix is not None and all(math.isfinite(v) for v in matrix):
            offset = math.sqrt(sum(float(v) ** 2 for v in matrix[12:15]))
    at = p.doubles(entity + ENTITY_POSITION, 3)
    return dict(entity=hex(entity), helper=helper, hand=hand_of(helper), visible=flags is not None and bool(flags & VISIBLE),
                path=resource_path(p, entity), offset_m=None if offset is None else round(offset, 4),
                dist_m=None if at is None or body_at is None else round(vec_distance(at, body_at), 4),
                at=None if at is None else [round(v, 3) for v in at],
                mover=None if mover_vtable is None else hex(mover_vtable))


def props(p, body):
    body_at = p.doubles(body + ENTITY_POSITION, 3)
    rows, child, seen = [], p.u64(body + ENTITY_FIRST_CHILD), set()
    while child and len(seen) < MAX_SIBLINGS and child not in seen:
        seen.add(child)
        nxt = p.u64(child + ENTITY_NEXT_SIBLING)
        rows.append(row_for(p, child, body_at))
        child = nxt
    out = summarise(rows)
    out.update(body=hex(body), children=len(rows),
               body_at=None if body_at is None else [round(v, 3) for v in body_at])
    return out


def main(argv):
    if len(argv) != 4 or argv[2] != 'props':
        print(__doc__, file=sys.stderr)
        return 2
    p = Proc(int(argv[1]))
    print(json.dumps(props(p, int(argv[3], 16)), sort_keys=True))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
