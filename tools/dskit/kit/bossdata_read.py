#!/usr/bin/env python3
"""Read-only: what a titan or whale catcher's body needs from its arena (live sf4: a titan or whale territory kept in its
arena and fought far away crashed the game in DSCatcherTitanDamageComponent's MsgDsNotify, a null per-difficulty
resource, and in DSStrandObjectControllerComponent's MsgEntityUpdate, *(*(comp+0xd8)+0x28) null). JSON on stdout.

Usage (Windows Python, -I): bossdata_read.py PID [--missions] [RESOURCE_HEX ...]
  RESOURCE_HEX: unit resources to read besides those of the listed whale/titan territories (the mod's catcherkeep line
  names them: `resource 0x...`), so the kept ones are read after the arena is gone too.

Per unit resource R (mod/game_offsets.md "Catcher fights anywhere"): vtable, references (+0x18 low 22 bits), the body
data link R+0x38 (a streaming reference: ref -> handle h; h+0 entry, h+8 flags >> 52, bit 7 of that byte = loaded; the
body = *(entry+0x20) when loaded, as 0x1dde990 resolves it), the body's class, references and its first 0x100 bytes as
qwords, each classed (null, image, object CLASS, readable, unreadable). Per live catcher actor whose body holds those
components: the titan damage component (+0x30 resource, +0x48 owner, +0x880 state, +0x8e0) and the whale controller
(+0xd8 X, X+0x28), each pointer classed the same way. --missions also scans private memory (at most 60 s) for
DSMissionSceneResource objects (vtable image+0x3ebe9e8; Scene LargeSceneUUIDRef +0x20, SceneActivationFact +0x30,
SceneUnloadingFact +0x38; static 2026-11-23): each one's qwords +0x20..+0x40 classed and the two facts' first 0x40
bytes (which mission scene is the titan's or whale's arena, and what kind of object its fact is). Nothing here writes to
the game.
"""
import json
import os
import struct
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from groupstate import Process, pointer, unpack, count
from group_play_read import type_name

CATCHER_MANAGER, ACTOR_MANAGER = 0x7bee060, 0x7bbb8c0
IMAGE_SPAN = 0x10000000
ERRORS = (OSError, ValueError, struct.error, OverflowError)
TITAN, WHALE = 'DSCatcherTitanDamageComponent', 'DSStrandObjectControllerComponent'


def classify(read, base, value):
    """A qword as a pointer: null, image RVA, an object with a class, readable memory, or unreadable (game-free with a
    fake READ)."""
    if not value: return 'null'
    if base <= value < base + IMAGE_SPAN: return f'image {value - base:#x}'
    try:
        first = pointer(read, value)
    except ERRORS:
        return 'unreadable'
    if base <= first < base + IMAGE_SPAN:
        name = type_name(read, base, first)
        return f'object {name}' if name else f'object vtable {first - base:#x}'
    return 'readable'


def survey(read, base, address, size=0x100):
    """The block's qwords as {offset: [hex, class]} (zero qwords left out)."""
    out = {}
    for off in range(0, size, 8):
        try: v = pointer(read, address + off)
        except ERRORS: out[hex(off)] = ['unreadable', None]; break
        if v: out[hex(off)] = [hex(v), classify(read, base, v)]
    return out


def refs(read, obj):
    return unpack(read, obj + 0x18, '<I')[0] & 0x3fffff


def body_link(read, base, resource):
    """R+0x38 resolved as 0x1dde990 does."""
    out = dict(ref=hex(resource + 0x38))
    h = pointer(read, resource + 0x38); out['handle'] = hex(h)
    if not h: return out
    entry, word = pointer(read, h), pointer(read, h + 8)
    flags = word >> 52 & 0xff
    out.update(entry=hex(entry), flags=hex(flags), loaded=bool(flags & 0x80))
    if entry and flags & 0x80:
        body = pointer(read, entry + 0x20); out['body'] = hex(body)
        if body:
            out.update(body_class=classify(read, base, body), body_refs=refs(read, body), body_qwords=survey(read, base, body))
    return out


def resource_row(read, base, resource):
    row = dict(resource=hex(resource))
    try:
        row.update(cls=classify(read, base, resource), refs=refs(read, resource), body=body_link(read, base, resource))
    except ERRORS as error:
        row['error'] = str(error)
    return row


def territories(read, base):
    """Listed whale (2) and titan (3) territories: (address, type, resource)."""
    C = pointer(read, base + CATCHER_MANAGER)
    if not C: return []
    n = count(read, C + 0x308, 512); array = pointer(read, C + 0x310); out = []
    for i in range(n):
        t = pointer(read, array + 8 * i)
        r = pointer(read, t + 0x70) if t else 0
        kind = unpack(read, r + 0x58, '<B')[0] if r else None
        if kind in (2, 3): out.append((t, kind, r))
    return out


def component_rows(read, base):
    """The titan damage components and whale controllers of live actors' bodies."""
    M = pointer(read, base + ACTOR_MANAGER)
    if not M: return []
    rows = []; units = count(read, M + 0x440, 256); array = pointer(read, M + 0x448)
    for i in range(units):
        unit = pointer(read, array + 8 * i)
        if not unit: continue
        total = min(unpack(read, unit + 0x40, '<I')[0], 8192); slots = pointer(read, unit + 0x48)
        if total > 16: continue   # bosses come from units of one actor (the titan's and whale's are pools of 1)
        for j in range(total):
            actor = pointer(read, slots + 8 * j)
            if not actor or not unpack(read, actor + 0x20, '<B')[0]: continue
            weak = pointer(read, actor + 0x68)
            if weak < 0x20 or weak & 7: continue
            entity = weak - 0x20
            try:
                n = min(unpack(read, entity + 0x90, '<I')[0], 512); comps = pointer(read, entity + 0x98)
                for k in range(n):
                    c = pointer(read, comps + 8 * k)
                    name = type_name(read, base, pointer(read, c)) if c else None
                    if name == TITAN:
                        rows.append(dict(kind='titan', actor=hex(actor), entity=hex(entity), component=hex(c),
                                         resource=classify(read, base, pointer(read, c + 0x30)), owner_ok=pointer(read, c + 0x48) == entity,
                                         state=classify(read, base, pointer(read, c + 0x880)), f8e0=unpack(read, c + 0x8e0, '<f')[0],
                                         resource_qwords=survey(read, base, pointer(read, c + 0x30)) if pointer(read, c + 0x30) else None))
                    elif name == WHALE:
                        x = pointer(read, c + 0xd8)
                        rows.append(dict(kind='whale', actor=hex(actor), entity=hex(entity), component=hex(c),
                                         d8=classify(read, base, x), d8_28=classify(read, base, pointer(read, x + 0x28)) if x else None,
                                         d8_qwords=survey(read, base, x) if x else None))
            except ERRORS as error:
                rows.append(dict(actor=hex(actor), error=str(error)))
    return rows


MISSION_SCENE = 0x3ebe9e8


def uuid_hex(read, address):
    return read(address, 16).hex()


ZERO = '00' * 16


def matches(read, scene, uuids, size=0x200):
    """Where one of UUIDS (hex) stands in the Scene object at SCENE: at an 8-aligned offset ('0x98'), or as the object
    UUID (+0x8) of an object one of its qwords points to ('0x80->+0x8'). The zero UUID never matches (bd3: a mission record
    with a zero scene UUID matched every empty field)."""
    uuids = {u for u in uuids if u and u != ZERO}
    try: raw = read(scene, size)
    except ERRORS: return {}
    out = {}
    for u in uuids:
        b = bytes.fromhex(u); i = raw.find(b)
        while i >= 0:
            if i % 8 == 0: out.setdefault(u, []).append(hex(i))
            i = raw.find(b, i + 1)
    for off in range(0, size - 7, 8):
        p = struct.unpack_from('<Q', raw, off)[0]
        if not p or p & 7: continue
        try: u = read(p + 8, 16).hex()
        except ERRORS: continue
        if u in uuids: out.setdefault(u, []).append(f'{off:#x}->+0x8')
    return out


def missions(read, base, regions, budget=100.0, most=400, chunk=1 << 24):
    """DSMissionSceneResource objects in REGIONS ((address, size) pairs), found by their vtable at an 8-aligned address."""
    import time
    want = struct.pack('<Q', base + MISSION_SCENE); out = []; t0 = time.monotonic(); done = True
    for address, size in regions:
        if time.monotonic() - t0 > budget: done = False; break
        for off in range(0, size, chunk):
            try: raw = read(address + off, min(chunk, size - off))
            except ERRORS: continue
            i = raw.find(want)
            while i >= 0 and len(out) < most:
                if i % 8 == 0:
                    obj = address + off + i; row = dict(object=hex(obj))
                    try:
                        row['scene_uuid'] = uuid_hex(read, obj + 0x20)
                        row['qwords'] = survey(read, base, obj + 0x20, 0x20)
                        for name, at in (('activation_fact', 0x30), ('unloading_fact', 0x38)):
                            f = pointer(read, obj + at)
                            if f: row[name] = dict(at=hex(f), cls=classify(read, base, f), uuid=uuid_hex(read, f + 8), qwords=survey(read, base, f, 0x40))
                    except ERRORS as error: row['error'] = str(error)
                    out.append(row)
                i = raw.find(want, i + 1)
    return dict(found=out, complete=done, seconds=round(time.monotonic() - t0, 1))


def read_all(read, base, extra=()):
    out = dict(territories=[], resources=[], components=[])
    seen = set()
    try:
        for t, kind, r in territories(read, base):
            out['territories'].append(dict(territory=hex(t), type={2: 'whale', 3: 'titan'}[kind], resource=hex(r),
                                           scene_record=classify(read, base, pointer(read, t + 0x1e0))))
            seen.add(r)
    except ERRORS as error:
        out['territories_error'] = str(error)
    for r in list(seen) + [x for x in extra if x not in seen]:
        out['resources'].append(resource_row(read, base, r))
    try: out['components'] = component_rows(read, base)
    except ERRORS as error: out['components_error'] = str(error)
    return out


def main(argv):
    if len(argv) < 1 or not argv[0].isdigit():
        raise SystemExit(__doc__)
    scan = '--missions' in argv[1:]
    extra = [int(a, 16) for a in argv[1:] if a != '--missions']
    if scan:
        from bossprobe_read import ScanProcess
        process = ScanProcess(int(argv[0]))
    else:
        process = Process(int(argv[0]))
    try:
        out = read_all(process.read, process.base, extra)
        if scan:
            out['missions'] = m = missions(process.read, process.base, process.regions())
            # Which mission scene each listed whale/titan territory's Scene object names (its scene record T+0x1e0).
            uuids = [r['scene_uuid'] for r in m['found'] if r.get('scene_uuid')]
            for t in out['territories']:
                scene = pointer(process.read, int(t['territory'], 16) + 0x1e0)
                if scene:
                    t['scene'] = hex(scene); t['scene_qwords'] = survey(process.read, process.base, scene, 0x100)
                    t['scene_uuid'] = uuid_hex(process.read, scene + 8)
                    t['mission_matches'] = {u: dict(offsets=o, missions=[r['object'] for r in m['found'] if r.get('scene_uuid') == u])
                                            for u, o in matches(process.read, scene, set(uuids)).items()}
        print(json.dumps(out))
    finally:
        process.close()


if __name__ == '__main__':
    main(sys.argv[1:])
