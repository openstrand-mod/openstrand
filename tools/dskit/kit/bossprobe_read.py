#!/usr/bin/env python3
"""Read-only boss probe for a Boss Battle replay (pinned build 13300582): who is in the arena, and which of them is the
boss. JSON on stdout; a failed read of the porter or the actor manager is an error (exit 1), any other failed read is
named in the row it belongs to.

Usage (Windows Python, -I; this folder is put on sys.path here):
  bossprobe_read.py PID actors [NEAR_M]           every live actor of the actor manager, with its entity
  bossprobe_read.py PID scan [RADIUS_M] [BUDGET_S] entities near the porter found by a scan of private memory
                                                   (default 150 m, 60 s), each marked in or out of the actor manager

Offsets (mod/game_offsets.md "Enemies: the game actor manager", "Story bosses in group play", "Boss replays"; the
human-boss candidates of storyboss.h `human`, all unverified on a human boss):
  manager   M = *(image+0x7bbb8c0); i32 units +0x440, unit pointers +0x448
  unit      vtable (MULE 0x3db71b8, camp 0x3dbe8d0, Gazer 0x3da58a8, Catcher 0x3daf530, Jellyfish 0x3da81d8, the rest
            unknown), first index +0x30, u32 actors +0x40, actor pointers +0x48; actor id = (unit << 13) | (first + j)
  actor     live byte +0x20, LOD u32 +0x24 (2 = has an entity), position +0x28 (3 f64), weak entity +0x68 (minus 0x20)
  entity    vtable (class name from slot 0), flags +0x88, parent +0x70, position +0xc8 (3 f64, z up), faction +0x178,
            components u32 +0x90 / pointers +0x98 (class names only), resource behind +0x58
  health    D = *(entity+0xc0); full = *(*(D+0x30)+0x24), damage D+0x68, bonus D+0x6c, D+0x5c as bosslife logs it;
            current = full + bonus - damage (the setter 0x23ec3f0 read backwards), percent = 100 * current / full
  state     G = *(image+0x7bf6e88), the frame word G+8 by name (group_features_read.STATE_BITS); the catcher fights
  bosses    (static 2026-11-23, game_offsets.md "Titan and Higgs health"; `boss_health` in each detailed body row)
            titan: DSCatcherTitanDamageComponent (vtable 0x3dac080, owner +0x48), state S = *(comp+0x880): life S+0x50,
                   full S+0x54, 18 parts S+0x58+12i (+4 life, +8 full), flags S+0x134; the record's +0xf4 percent
            Higgs: DSHiggsGameActor (vtable 0x3e2b738): phase i8 +0x154, life +0x158, phase full lives +0x160/+0x164/
                   +0x168, low-life byte +0x174, int +0x15c; *(image+0x7be7980)+0x204b8 the game's life ratio;
                   DSHiggsDamageComponent (vtable 0x3e291f0): damage queue count +0xb0, state +0x1b0
            Cliff (game_offsets.md "Cliff health"): DSCliffGameActor (vtable 0x3e2c958): life +0x160, MaxLife
                   *(actor+0xb8)+0x20, escapes +0x210; DSCliffDamageComponent (vtable 0x3e2c8e0) dumped
            each damage component's first 0x200 bytes (and the titan's state block, the boss actor) as hex, to verify
  porter    blood S = *(porter+0x54e0): +0xc0 value, +0xc4 maximum (groupstate.blood); `catcher_records`: every active
            record of the catcher manager (type, id, record percent +0xf4) without needing a base component
How to tell the boss: see `boss_candidates` (live actors with a body, ranked: unit not one of the five known kinds,
fewest live actors in its unit, most full health, nearest). Nothing here writes to the game.
"""
import json
import math
import os
import re
import struct
import sys
import time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from groupstate import Process, porter, pointer, unpack, count, blood
from group_features_read import state_names, fights
from group_play_read import type_name, entity_resource

KNOWN_UNITS = {0x3db71b8: 'Mule', 0x3dbe8d0: 'MuleCP', 0x3da58a8: 'Gazer', 0x3daf530: 'Catcher', 0x3da81d8: 'Jellyfish'}
TITAN_DAMAGE, HIGGS_DAMAGE, HIGGS_ACTOR, CATCHER_BASE = 0x3dac080, 0x3e291f0, 0x3e2b738, 0x3daf340
CLIFF_DAMAGE, CLIFF_ACTOR = 0x3e2c8e0, 0x3e2c958
DUMP = 0x200
IMAGE_SPAN = 0x10000000
MOST_UNITS, MOST_ACTORS, MOST_COMPONENTS = 256, 4096, 512
ERRORS = (OSError, ValueError, struct.error, OverflowError)


class Names:
    """Class names by vtable, read once per run (many actors share a class)."""
    def __init__(self, read, base):
        self.read, self.base, self.cache = read, base, {}

    def __call__(self, vtable):
        if vtable not in self.cache:
            self.cache[vtable] = type_name(self.read, self.base, vtable) if self.image(vtable) else None
        return self.cache[vtable]

    def image(self, p):
        return self.base <= p < self.base + IMAGE_SPAN

    def rel(self, p):
        return hex(p - self.base) if self.image(p) else hex(p)


def vec(read, address):
    v = unpack(read, address, '<3d')
    return [round(x, 3) for x in v] if all(math.isfinite(x) and abs(x) < 1e7 for x in v) else None


def f32(read, address):
    v = unpack(read, address, '<f')[0]
    return round(v, 4) if math.isfinite(v) else None


def gap(a, b):
    return round(math.dist(a, b), 2) if a and b else None


def health(read, base, entity, names):
    """The destructibility candidate of an entity (Entity_ExportedSetHealth read backwards)."""
    out = {}
    try:
        d = pointer(read, entity + 0xc0)
        out['d'] = hex(d)
        if not d: return out
        out['d_cls'] = names(pointer(read, d))
        out.update(f5c=f32(read, d + 0x5c), damage=f32(read, d + 0x68), bonus=f32(read, d + 0x6c))
        resource = pointer(read, d + 0x30)
        out['resource'] = hex(resource)
        if resource:
            out['resource_cls'] = names(pointer(read, resource))
            out['full'] = full = f32(read, resource + 0x24)
            if full and full > 0 and None not in (out['damage'], out['bonus']):
                out['current'] = round(full + out['bonus'] - out['damage'], 4)
                out['percent'] = round(100 * out['current'] / full, 3)
    except ERRORS as error:
        out['error'] = str(error)
    return out


def components(read, entity, names, keep=()):
    """Component count and class names; KEEP: vtable RVAs whose component addresses are returned too."""
    n = unpack(read, entity + 0x90, '<I')[0]
    if n > MOST_COMPONENTS: raise ValueError(f'invalid component count {n}')
    array = pointer(read, entity + 0x98); found = {}; kept = {}
    for i in range(n):
        c = pointer(read, array + 8 * i)
        if c:
            vt = pointer(read, c)
            name = names(vt) or names.rel(vt)
            found[name] = found.get(name, 0) + 1
            if vt - names.base in keep: kept.setdefault(vt - names.base, []).append(c)
    return n, sorted(found.items()), kept


def hexdump(read, address, size=DUMP):
    try: return read(address, size).hex()
    except ERRORS as error: return f'unreadable: {error}'


def titan_health(read, comp, entity):
    """The titan's damage component: its state block's life, full life and parts, and the raw bytes to verify them."""
    out = dict(component=hex(comp), owner_ok=pointer(read, comp + 0x48) == entity, dump=hexdump(read, comp))
    try:
        state = pointer(read, comp + 0x880); out['state'] = hex(state)
        if not state: return out
        life, full = unpack(read, state + 0x50, '<2f')
        out.update(life=round(life, 4), full=round(full, 4), percent=round(100 * life / full, 3) if full > 0 else None,
                   flags=hex(unpack(read, state + 0x134, '<I')[0]),
                   parts=[[round(v, 3) for v in unpack(read, state + 0x58 + 12 * i + 4, '<2f')] for i in range(18)],
                   state_dump=hexdump(read, state))
    except ERRORS as error:
        out['error'] = str(error)
    return out


def higgs_health(read, base, actor):
    """Higgs's life on his game actor: phase, life, the phase's full life, and the raw bytes around them."""
    out = dict(actor=hex(actor))
    try:
        phase = unpack(read, actor + 0x154, '<b')[0]
        life = unpack(read, actor + 0x158, '<f')[0]
        fulls = list(unpack(read, actor + 0x160, '<3f'))
        full = fulls[phase] if 0 <= phase < 3 else None
        out.update(phase=phase, life=round(life, 4), phase_full=[round(v, 3) for v in fulls], full=full,
                   percent=round(100 * life / full, 3) if full and full > 0 else None,
                   low_life=unpack(read, actor + 0x174, '<B')[0], counter=unpack(read, actor + 0x15c, '<i')[0],
                   actor_dump=hexdump(read, actor + 0x140, 0x60))
        ui = pointer(read, base + 0x7be7980)
        out['game_ratio'] = f32(read, ui + 0x204b8) if ui else None
    except ERRORS as error:
        out['error'] = str(error)
    return out


def cliff_health(read, actor):
    """Cliff's life on his game actor out of his config's MaxLife, and the raw bytes around it."""
    out = dict(actor=hex(actor))
    try:
        life = unpack(read, actor + 0x160, '<f')[0]
        full = unpack(read, pointer(read, actor + 0xb8) + 0x20, '<f')[0]
        out.update(life=round(life, 4), full=round(full, 4), percent=round(100 * life / full, 3) if full > 0 else None,
                   escapes=unpack(read, actor + 0x210, '<i')[0], actor_dump=hexdump(read, actor + 0x140, 0x60))
    except ERRORS as error:
        out['error'] = str(error)
    return out


def higgs_damage(read, comp):
    out = dict(component=hex(comp), dump=hexdump(read, comp))
    try: out.update(queued=unpack(read, comp + 0xb0, '<i')[0], state=unpack(read, comp + 0x1b0, '<i')[0])
    except ERRORS as error: out['error'] = str(error)
    return out


def catcher_records(read, base):
    """Every active catcher record (type, actor id, the record's life percent), without the base component."""
    manager = pointer(read, base + 0x7bee060)
    records = pointer(read, manager + 0x90); out = []
    for i in range(count(read, manager + 0x88, 64)):
        record = records + 0x110 * i
        if unpack(read, record + 0xf0, '<B')[0]: continue
        out.append(dict(index=i, id=hex(unpack(read, record + 0x20, '<I')[0]), type=unpack(read, record + 0x28, '<B')[0],
                        entity=hex(pointer(read, record) - 0x20), record_life=f32(read, record + 0xf4)))
    return out


def entity_row(read, base, entity, me_at, names, detail=True, actor=None):
    vt = pointer(read, entity)
    row = dict(entity=hex(entity), vtable=names.rel(vt), cls=names(vt))
    try:
        row['at'] = vec(read, entity + 0xc8); row['distance'] = gap(row['at'], me_at)
    except ERRORS as error: row['at_error'] = str(error)
    if not detail: return row
    for key, offset in (('flags', 0x88), ('parent', 0x70), ('faction', 0x178)):
        try: row[key] = names.rel(pointer(read, entity + offset))
        except ERRORS as error: row[key + '_error'] = str(error)
    row['health'] = health(read, base, entity, names)
    try:
        row['component_count'], row['components'], kept = components(read, entity, names, (TITAN_DAMAGE, HIGGS_DAMAGE, CLIFF_DAMAGE))
        bosses = {}
        if kept.get(TITAN_DAMAGE): bosses['titan'] = [titan_health(read, c, entity) for c in kept[TITAN_DAMAGE]]
        if kept.get(HIGGS_DAMAGE): bosses['higgs_damage'] = [higgs_damage(read, c) for c in kept[HIGGS_DAMAGE]]
        if kept.get(CLIFF_DAMAGE): bosses['cliff_damage'] = [dict(component=hex(c), dump=hexdump(read, c)) for c in kept[CLIFF_DAMAGE]]
        if actor and pointer(read, actor) == base + HIGGS_ACTOR: bosses['higgs'] = higgs_health(read, base, actor)
        if actor and pointer(read, actor) == base + CLIFF_ACTOR: bosses['cliff'] = cliff_health(read, actor)
        if bosses: row['boss_health'] = bosses
    except ERRORS as error: row['components_error'] = str(error)
    try:
        resource = entity_resource(read, base, entity)
        row['resource'] = dict(at=hex(resource), cls=names(pointer(read, resource))) if resource else None
    except ERRORS as error: row['resource_error'] = str(error)
    return row


def game_state(read, base):
    g = pointer(read, base + 0x7bf6e88)
    if not g: return dict(error='game-state object missing')
    flags = unpack(read, g + 8, '<Q')[0]
    return dict(flags=hex(flags), states=state_names(flags), boss_battle=bool(flags >> 15 & 1), game_over=bool(flags >> 13 & 1))


def actors(read, base, near=None):
    """Every live actor of the actor manager; entities within NEAR metres (all when None) get the full row."""
    names = Names(read, base)
    me = porter(read, base); me_at = vec(read, me + 0xc8)
    out = dict(base=hex(base), porter=hex(me), porter_at=me_at, porter_health=health(read, base, me, names))
    try: out['porter_blood'] = blood(read, base)
    except ERRORS as error: out['porter_blood'] = dict(error=str(error))
    try: out['catcher_records'] = catcher_records(read, base)
    except ERRORS as error: out['catcher_records'] = dict(error=str(error))
    try: out['state'] = game_state(read, base)
    except ERRORS as error: out['state'] = dict(error=str(error))
    try: out['catchers'] = fights(read, base)
    except ERRORS as error: out['catchers'] = dict(error=str(error))
    manager = pointer(read, base + 0x7bbb8c0)
    if not manager: raise ValueError('actor manager missing')
    n = count(read, manager + 0x440, MOST_UNITS); array = pointer(read, manager + 0x448)
    units, rows = [], []
    for i in range(n):
        unit = pointer(read, array + 8 * i)
        if not unit: continue
        uvt = pointer(read, unit)
        urow = dict(index=i, vtable=names.rel(uvt), known=KNOWN_UNITS.get(uvt - base), cls=names(uvt), live=0, bodies=0)
        units.append(urow)
        try:
            first, total = unpack(read, unit + 0x30, '<I')[0], unpack(read, unit + 0x40, '<I')[0]
            if total > MOST_ACTORS: raise ValueError(f'invalid actor count {total}')
            urow['count'] = total; slots = pointer(read, unit + 0x48)
            for j in range(total):
                actor = pointer(read, slots + 8 * j)
                if not actor or not unpack(read, actor + 0x20, '<B')[0]: continue
                urow['live'] += 1
                avt = pointer(read, actor)
                row = dict(id=hex(i << 13 | (first + j)), unit=i, unit_vtable=urow['vtable'], unit_known=urow['known'],
                           actor=hex(actor), actor_vtable=names.rel(avt), actor_cls=names(avt), lod=unpack(read, actor + 0x24, '<I')[0])
                try: row['actor_at'] = vec(read, actor + 0x28); row['actor_distance'] = gap(row['actor_at'], me_at)
                except ERRORS as error: row['actor_at_error'] = str(error)
                weak = pointer(read, actor + 0x68)
                if weak >= 0x20 and not weak & 7:
                    urow['bodies'] += 1
                    entity = weak - 0x20
                    try:
                        detail = near is None or (row.get('actor_distance') is not None and row['actor_distance'] <= near)
                        row['body'] = entity_row(read, base, entity, me_at, names, detail, actor)
                    except ERRORS as error: row['body'] = dict(entity=hex(entity), error=str(error))
                rows.append(row)
        except ERRORS as error:
            urow['error'] = str(error)
    out.update(units=units, actors=rows, boss_candidates=candidates(rows, units),
               bosses=[dict(id=r['id'], **r['body']['boss_health']) for r in rows if (r.get('body') or {}).get('boss_health')])
    return out


def candidates(rows, units, most=8):
    """Live actors with a body, the likeliest boss first: a unit of an unknown kind, the fewest live actors in its unit,
    the most full health, the nearest. The reasons are listed: the ranking is a reading aid, not an identification."""
    live = {u['index']: u['live'] for u in units}
    found = []
    for row in rows:
        body = row.get('body') or {}
        if 'error' in body or not body: continue
        h = body.get('health') or {}
        why = []
        if not row['unit_known']: why.append('unit of an unknown kind')
        if live.get(row['unit']) == 1: why.append('alone in its unit')
        if h.get('full'): why.append(f"full health {h['full']}")
        found.append(dict(id=row['id'], unit=row['unit'], unit_vtable=row['unit_vtable'], unit_known=row['unit_known'],
                          unit_live=live.get(row['unit']), entity=body['entity'], cls=body.get('cls'), lod=row['lod'],
                          distance=body.get('distance'), full=h.get('full'), percent=h.get('percent'), why=why))
    found.sort(key=lambda c: (c['unit_known'] is not None, c['unit_live'] or 0, -(c['full'] or 0),
                              c['distance'] if c['distance'] is not None else 1e9))
    return found[:most]


def axis_keys(centre, radius):
    """The top two bytes (sign, exponent, four mantissa bits) of every double in centre +- radius: a value there has one
    of these at byte 6 of its 8. Values within radius/128 of zero may be missed (the scan keys on the porter's coordinate
    farther from zero, so only an arena within RADIUS of the map's origin on both axes is affected)."""
    keys, steps = set(), 256
    for k in range(steps + 1):
        keys.add(struct.pack('<d', centre - radius + 2 * radius * k / steps)[6:8])
    return sorted(keys)


def scan(read, base, regions, radius=150., budget=60., most=300, chunk=1 << 24):
    """Entities near the porter that any list may hold: aligned f64 triples within RADIUS of the porter's position
    whose object (at the triple - 0xc8) starts with a vtable in the image that names a class. REGIONS: (address, size)
    of committed private read-write memory. Each hit is marked in_actor_manager / catcher by its address."""
    names = Names(read, base)
    me = porter(read, base); me_at = vec(read, me + 0xc8)
    if not me_at: raise ValueError('porter position unreadable')
    started = time.monotonic()
    axis = 0 if abs(me_at[0]) >= abs(me_at[1]) else 1   # the coordinate farther from zero (see axis_keys)
    pattern = re.compile(b'|'.join(re.escape(k) for k in axis_keys(me_at[axis], radius)))
    lead = 8 * axis + 6   # the key's place in the triple
    seen, hits, scanned, truncated = set(), [], 0, None
    for address, size in regions:
        for offset in range(0, size, chunk):
            if time.monotonic() - started > budget: truncated = 'budget'; break
            n = min(chunk, size - offset)
            try: raw = read(address + offset, n)
            except ERRORS: continue
            scanned += n
            for match in pattern.finditer(raw):
                j = match.start() - lead
                if j < 0 or j % 8 or j + 24 > len(raw): continue
                x, y, z = struct.unpack_from('<3d', raw, j)
                if not (abs(x - me_at[0]) <= radius and abs(y - me_at[1]) <= radius and math.isfinite(z) and abs(z - me_at[2]) <= radius):
                    continue
                entity = address + offset + j - 0xc8
                if entity == me or entity in seen: continue
                seen.add(entity)
                try: vt = pointer(read, entity)
                except ERRORS: vt = 0
                if names.image(vt) and names(vt):
                    hits.append(entity)
                    if len(hits) >= most: truncated = 'most'; break
            if truncated: break
        if truncated: break
    try:
        walk = actors(read, base, near=0)
        bodies = {int(r['body']['entity'], 16): r['id'] for r in walk['actors'] if r.get('body', {}).get('entity')}
    except ERRORS as error:
        walk, bodies = dict(error=str(error)), {}
    catchers = set()
    try:
        manager = pointer(read, base + 0x7bee060); records = pointer(read, manager + 0x90)
        for i in range(count(read, manager + 0x88, 64)):
            weak = pointer(read, records + 0x110 * i)
            if weak >= 0x20: catchers.add(weak - 0x20)
    except ERRORS: pass
    rows = []
    for entity in hits:
        try: row = entity_row(read, base, entity, me_at, names)
        except ERRORS as error: row = dict(entity=hex(entity), error=str(error))
        row['in_actor_manager'] = bodies.get(entity); row['catcher'] = entity in catchers
        rows.append(row)
    rows.sort(key=lambda r: r.get('distance') if r.get('distance') is not None else 1e9)
    classes = {}
    for r in rows: classes[r.get('cls')] = classes.get(r.get('cls'), 0) + 1
    return dict(porter=hex(me), porter_at=me_at, radius=radius, scanned_mb=round(scanned / 2 ** 20, 1),
                seconds=round(time.monotonic() - started, 1), truncated=truncated, classes=sorted(classes.items(), key=str),
                outside_actor_manager=[r['entity'] for r in rows if not r['in_actor_manager'] and not r['catcher']],
                entities=rows)


class ScanProcess(Process):
    def regions(self):
        """Committed private read-write regions (MEM_COMMIT, MEM_PRIVATE, PAGE_READWRITE or EXECUTE_READWRITE)."""
        c = self.c
        class MBI(c.Structure):
            _fields_ = [('base', c.c_uint64), ('alloc', c.c_uint64), ('aprot', c.c_uint32), ('pad', c.c_uint32),
                        ('size', c.c_uint64), ('state', c.c_uint32), ('prot', c.c_uint32), ('type', c.c_uint32), ('pad2', c.c_uint32)]
        self.kernel.VirtualQueryEx.argtypes = [c.c_void_p, c.c_void_p, c.c_void_p, c.c_size_t]
        self.kernel.VirtualQueryEx.restype = c.c_size_t
        address, m = 0x10000, MBI()
        while address < 0x7fffffffffff and self.kernel.VirtualQueryEx(self.handle, address, c.byref(m), c.sizeof(m)):
            if m.state == 0x1000 and m.type == 0x20000 and m.prot in (0x04, 0x40) and m.size < 1 << 32:
                yield m.base, m.size
            address = m.base + m.size


def main():
    if len(sys.argv) < 3 or sys.argv[2] not in ('actors', 'scan'):
        raise SystemExit(__doc__)
    pid, kind, extra = int(sys.argv[1]), sys.argv[2], [float(v) for v in sys.argv[3:]]
    process = ScanProcess(pid)
    try:
        if kind == 'actors':
            value = actors(process.read, process.base, *extra[:1])
        else:
            radius, budget = (extra + [150., 60.][len(extra):])[:2]
            if not 0 < radius <= 2000 or not 0 < budget <= 80: raise SystemExit('scan: radius 0..2000 m, budget 0..80 s')
            value = scan(process.read, process.base, process.regions(), radius, budget)
        print(json.dumps(value))
    finally:
        process.close()


if __name__ == '__main__':
    main()
