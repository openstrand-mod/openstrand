#!/usr/bin/env python3
"""Read-only acceptance for the game's native garage storage (build 13300582).

The garage store export 0x2d6eea0 takes a VehicleEntity and drives the parking manager [image+0x7bf5798]. The game's
own accessors resolve the state without calling it: GetVehicleOnParkingLift 0x2d6dbb0 reads manager +0x460;
GetStoringVehicleToParking 0x2d6db60 checks manager +0xc0 bit 0 and reads manager +0x470; both turn an actor into its
body as *(actor+0x68) - 0x20 (GameActor::EntityWeak -> Entity). The store export also reads the state byte +0xc8. The
terminal store/retrieve pad route is not established, so this tool is the read-only exact manager/vehicle proof: it
never calls a game function and never writes game memory.

    garage_accept.py --dry                         the map, the accessors, the source pins and a fake-memory self-check
    garage_accept.py pins [--mod DIR] [--exe DS.EXE]   the garage pin bytes, and with --exe every byte at its RVA
    garage_accept.py capture PID BASE OUT.json     the exact manager state and the bounded vehicle census
    garage_accept.py compare BEFORE.json AFTER.json [--expect same|stored|retrieved] [--slot lift|storing]

capture writes JSON; compare exits 0 for a pass, 1 for different, 2 for unknown/unavailable (a harness must never read
2 as a pass). The exact-vehicle comparison follows the mod's `vehicleextra::compareGarageVehicle`: an Unknown or a
missing manager is never Same. Known nonzero GUIDs can identify a vehicle across processes. A live GameActor id
identifies it only in captures with the same process ID and creation time. A zero GUID has been observed on the
garage truck and online bike.

The census reads the vehicle manager [image+0x7bfecc0] -> unit t at +0x28+8t -> actor count +0x40 / array +0x48, bounded
to 512 actors per unit and the three vehicle types; per actor: id +0x8, live +0x20, LOD +0x24, entity weak +0x68,
GUID +0x188, flags +0x198. Offsets are game_offsets.md "Smaller vehicle items and MULE trucks" and
subsystem-vehicles.md 2.1-2.3. Read-only; no game launch.
"""
from contextlib import contextmanager, nullcontext
import json
import os
from pathlib import Path
import re
import struct
import sys

IMAGE_BASE = 0x140000000
PIN_RE = re.compile(r'\{"([^"]+)",\s*(\w+),\s*\{([^}]*)\}\s*[,}]', re.S)   # an entry can go on with other builds' bytes
RVA_RE = re.compile(r'\b([A-Za-z_][A-Za-z0-9_]*)\s*=\s*(0x[0-9a-fA-F]+)')
MANAGER_SLOT = 0x7bf5798
STATUS, STATE = 0xc0, 0xc8
LIFT_ACTOR, STORING_ACTOR = 0x460, 0x470
STATUS_STORING = 1
VEHICLE_MANAGER_SLOT = 0x7bfecc0
VEHICLE_UNITS = 0x28
UNIT_COUNT, UNIT_ACTORS = 0x40, 0x48
MAX_ACTORS = 512
ENTITY_WEAK_BIAS = 0x20
ACTOR_ID, ACTOR_LIVE, ACTOR_LOD, ACTOR_ENTITY = 0x8, 0x20, 0x24, 0x68
ACTOR_GUID, ACTOR_FLAGS = 0x188, 0x198
ENTITY_ACTOR_ID = 0x314
KIND_VTABLES = {
    0x3e25db8: (1, 'bike'), 0x3e26070: (1, 'bike'),
    0x3e26790: (2, 'truck'), 0x3e26a48: (2, 'truck'),
    0x3e274d8: (3, 'car'), 0x3e27790: (3, 'car'),
}
FIXTURE = dict(
    baseline='ep3-28h',
    established=['tools/dskit/kit/vehicles_smoke.py', 'tools/dskit/kit/vehicles2_smoke.py',
                 'tools/dskit/kit/parked_smoke.py'],
    garage_truck=dict(waypoints=[['1061.5', '423.5'], ['1061.5', '417.5'], ['1055.2', '418.5']],
                      enter='tap:7C; wait:300; tap:F:250', vtable_rva='0x3e26790'),
    terminal_route='not established in the current kit: no store/retrieve pad is claimed',
)
ACCESSORS = {
    'store_export': dict(rva=0x2d6eea0, pin='garage_store_export',
                         reads='manager [0x7bf5798], status +0xc0, state +0xc8; takes a VehicleEntity, not called here'),
    'get_vehicle_on_lift': dict(rva=0x2d6dbb0, pin='garage_get_vehicle_on_lift',
                                reads='manager +0x460 -> actor +0x68 - 0x20'),
    'get_storing_vehicle': dict(rva=0x2d6db60, pin='garage_get_storing_vehicle',
                                reads='manager +0xc0 bit 0 and +0x470 -> actor +0x68 - 0x20'),
}
MAP = dict(manager_slot=MANAGER_SLOT, status=STATUS, state=STATE, lift_actor=LIFT_ACTOR,
           storing_actor=STORING_ACTOR, status_storing=STATUS_STORING, vehicle_manager_slot=VEHICLE_MANAGER_SLOT,
           entity_weak_bias=ENTITY_WEAK_BIAS, actor_id=ACTOR_ID, actor_entity=ACTOR_ENTITY, actor_guid=ACTOR_GUID,
           actor_flags=ACTOR_FLAGS, entity_actor_id=ENTITY_ACTOR_ID, census=dict(unit_slot=VEHICLE_UNITS,
                                                                                count=UNIT_COUNT, actors=UNIT_ACTORS, max=MAX_ACTORS),
           kinds={hex(k): v[1] for k, v in KIND_VTABLES.items()})


def mod_checkout(arg=None, env=os.environ):
    """The mod checkout whose vehicleextra pins are read: --mod, $DS_MOD, else this kit's checkout."""
    if arg:
        return Path(arg)
    if env.get('DS_MOD'):
        return Path(env['DS_MOD'])
    return Path(__file__).resolve().parents[3]


def pins_from_source(mod):
    """The garage pins (name, rva, bytes with -1 wildcards) straight from mod/vehicleextra.cpp, so there is one byte
    table: GarageExportRva from vehicleextra.h and the two literal-RVA accessor pins. Raises ValueError when a pin
    names an RVA the header does not define."""
    header = (Path(mod) / 'mod/vehicleextra.h').read_text()
    rvas = {name: int(value, 16) for name, value in RVA_RE.findall(header)}
    source = (Path(mod) / 'mod/vehicleextra.cpp').read_text()
    out = []
    for name, var, body in PIN_RE.findall(source):
        if not name.startswith('garage_'):
            continue
        rva = int(var, 16) if re.fullmatch(r'0x[0-9a-fA-F]+', var) else rvas.get(var)
        if rva is None:
            raise ValueError(f'pin {name!r} names {var!r}, which vehicleextra.h does not define')
        values = [int(v, 0) for v in (x.strip() for x in body.split(',')) if v]
        out.append((name, rva, values))
    return out


class Image:
    """A PE image's read-only RVA view: no Windows, no game, no writes."""

    def __init__(self, data, sections, base, path):
        self.data, self.sections, self.base, self.path = data, sections, base, path

    def read(self, rva, n):
        for va, size, raw in self.sections:
            if va <= rva and rva - va + n <= size:
                at = raw + (rva - va)
                return self.data[at:at + n] if at + n <= len(self.data) else None
        return None


def load_image(path):
    """The sections and base of a PE32+ image; raises ValueError with the reason otherwise."""
    data = Path(path).read_bytes()
    if len(data) < 0x40 or data[:2] != b'MZ':
        raise ValueError('not a PE file (no MZ header)')
    pe = struct.unpack_from('<I', data, 0x3c)[0]
    if pe + 24 > len(data) or data[pe:pe + 4] != b'PE\0\0':
        raise ValueError('not a PE file (no PE signature)')
    count = struct.unpack_from('<H', data, pe + 6)[0]
    optional = struct.unpack_from('<H', data, pe + 20)[0]
    magic = struct.unpack_from('<H', data, pe + 24)[0]
    if magic == 0x20b:
        base = struct.unpack_from('<Q', data, pe + 24 + 24)[0]
    elif magic == 0x10b:
        base = struct.unpack_from('<I', data, pe + 24 + 28)[0]
    else:
        raise ValueError('unknown optional-header magic 0x%x' % magic)
    table = pe + 24 + optional
    sections = []
    for i in range(count):
        at = table + i * 40
        if at + 40 > len(data):
            raise ValueError('section table is truncated')
        vsize, va, rsize, raw = struct.unpack_from('<IIII', data, at + 8)
        sections.append((va, max(vsize, rsize), raw))
    return Image(data, sections, base, str(path))


def check_pins(pins, image):
    """One dict per pin: name, rva, ok and where the first differing byte is. -1 is a wildcard."""
    out = []
    for name, rva, want in pins:
        got = image.read(rva, len(want))
        if got is None:
            out.append(dict(name=name, rva=hex(rva), ok=False, detail='not in an image section'))
            continue
        bad = next((i for i, (w, g) in enumerate(zip(want, got)) if w >= 0 and w != g), None)
        if bad is None:
            out.append(dict(name=name, rva=hex(rva), ok=True))
        else:
            out.append(dict(name=name, rva=hex(rva), ok=False,
                            detail='byte +%d is 0x%02x, pin says 0x%02x' % (bad, got[bad], want[bad])))
    return out


class Refused(Exception):
    pass


# ---- pure readers (a reader returns bytes or None for unreadable/out of bounds) ------------------------------------
def _u(reader, addr, size, fmt):
    raw = reader(addr, size)
    return None if raw is None or len(raw) != size else struct.unpack(fmt, raw)[0]


def canonical(p):
    return isinstance(p, int) and p >= 0x10000 and p < 0x800000000000 and p % 8 == 0


def valid_actor_id(i):
    return isinstance(i, int) and 0 < i < 0x1fffff


def kind_of_vtable(rva):
    return KIND_VTABLES.get(rva, (0, 'unknown'))


def blank_vehicle(slot):
    return dict(slot=slot, read='unknown', actor=None, entity=None, actorId=None, kind='unknown', kindValue=0,
                actorVtableRva=None, vtableRva=None, guid=None, flags=None)


def read_vehicle(reader, base, manager, slot_offset):
    out = blank_vehicle('lift' if slot_offset == LIFT_ACTOR else 'storing')
    actor = _u(reader, manager + slot_offset, 8, '<Q')
    if actor is None:
        return out
    if not actor:
        out['read'] = 'empty'
        return out
    out['actor'] = actor
    if not canonical(actor):
        return out
    actor_vtable = _u(reader, actor, 8, '<Q')
    actor_id = _u(reader, actor + ACTOR_ID, 4, '<I')
    if actor_vtable is None or not valid_actor_id(actor_id):
        return out
    actor_rva = actor_vtable - base if actor_vtable >= base else None
    actor_kind, actor_name = kind_of_vtable(actor_rva)
    if not actor_kind:
        return out
    out.update(actorId=actor_id, actorVtableRva=actor_rva, kindValue=actor_kind, kind=actor_name)
    guid = reader(actor + ACTOR_GUID, 16)
    if guid is not None and len(guid) == 16:
        out['guid'] = list(guid)
    flags = _u(reader, actor + ACTOR_FLAGS, 4, '<I')
    if flags is not None:
        out['flags'] = flags
    weak = _u(reader, actor + ACTOR_ENTITY, 8, '<Q')
    if weak is None:
        return out
    if not weak:
        out['read'] = 'actor'
        return out
    if weak < ENTITY_WEAK_BIAS:
        return out
    entity = weak - ENTITY_WEAK_BIAS
    out['entity'] = entity
    if not canonical(entity):
        return out
    vtable = _u(reader, entity, 8, '<Q')
    entity_actor = _u(reader, entity + ENTITY_ACTOR_ID, 4, '<I')
    if vtable is None or entity_actor is None:
        return out
    vtable_rva = vtable - base if vtable >= base else None
    kind_value, kind_name = kind_of_vtable(vtable_rva)
    if not kind_value:
        return out                                   # not a DSVehicle* body: never guessed
    if entity_actor != actor_id:
        return out                                   # exact identity failed
    out.update(read='vehicle', vtableRva=vtable_rva, kindValue=kind_value, kind=kind_name)
    return out


def read_garage(reader, base=IMAGE_BASE):
    """The parking manager state: manager, status/state, lift and storing slots. Unknown when unreadable."""
    out = dict(managerKnown=False, manager=None, statusKnown=False, status=None, stateKnown=False, stateByte=None,
               storingDeclared=False, lift=blank_vehicle('lift'), storing=blank_vehicle('storing'))
    manager = _u(reader, base + MANAGER_SLOT, 8, '<Q')
    if manager is None or not manager or not canonical(manager):
        return out
    out.update(managerKnown=True, manager=manager,
               lift=read_vehicle(reader, base, manager, LIFT_ACTOR),
               storing=read_vehicle(reader, base, manager, STORING_ACTOR))
    status = _u(reader, manager + STATUS, 4, '<I')
    if status is not None:
        out.update(statusKnown=True, status=status, storingDeclared=bool(status & STATUS_STORING))
    state = _u(reader, manager + STATE, 1, '<B')
    if state is not None:
        out.update(stateKnown=True, stateByte=state)
    return out


def read_census(reader, base=IMAGE_BASE):
    """The bounded vehicle actor census, independent of the garage slots; used to name the exact vehicle beside them."""
    manager = _u(reader, base + VEHICLE_MANAGER_SLOT, 8, '<Q')
    if manager is None or not manager or not canonical(manager):
        return dict(known=False, manager=None, actors=[])
    actors = []
    for unit in (1, 2, 3):
        unit_ptr = _u(reader, manager + VEHICLE_UNITS + 8 * unit, 8, '<Q')
        if unit_ptr is None or not unit_ptr or not canonical(unit_ptr):
            continue
        count = _u(reader, unit_ptr + UNIT_COUNT, 4, '<I')
        array = _u(reader, unit_ptr + UNIT_ACTORS, 8, '<Q')
        if count is None or array is None or not array or not canonical(array):
            continue
        for index in range(min(count, MAX_ACTORS)):
            actor = _u(reader, array + 8 * index, 8, '<Q')
            if actor is None or not actor or not canonical(actor):
                continue
            row = dict(unit=unit, actor=actor, actorId=_u(reader, actor + ACTOR_ID, 4, '<I'),
                       live=_u(reader, actor + ACTOR_LIVE, 1, '<B'), lod=_u(reader, actor + ACTOR_LOD, 4, '<I'),
                       entity=None, kind='unknown', kindValue=0, vtableRva=None, guid=None, flags=None)
            actor_vtable = _u(reader, actor, 8, '<Q')
            if actor_vtable is not None and actor_vtable >= base:
                row['kindValue'], row['kind'] = kind_of_vtable(actor_vtable - base)
            guid = reader(actor + ACTOR_GUID, 16)
            if guid is not None and len(guid) == 16:
                row['guid'] = list(guid)
            row['flags'] = _u(reader, actor + ACTOR_FLAGS, 4, '<I')
            weak = _u(reader, actor + ACTOR_ENTITY, 8, '<Q')
            if weak:
                entity = weak - ENTITY_WEAK_BIAS
                row['entity'] = entity
                vtable = _u(reader, entity, 8, '<Q') if canonical(entity) else None
                if vtable is not None and vtable >= base:
                    rva = vtable - base
                    row['vtableRva'] = rva
                    row['kindValue'], row['kind'] = kind_of_vtable(rva)
            actors.append(row)
    return dict(known=True, manager=manager, actors=actors)


# ---- exact comparison (mirrors vehicleextra::compareGarageVehicle) -------------------------------------------------
def compare_vehicle(a, b):
    """'same' | 'different' | 'unknown'. Empty/Empty is same; Empty against a vehicle is different; anything unknown
    is unknown. A known nonzero GUID decides; otherwise the live GameActor id decides (zero GUID is the garage case)."""
    ra, rb = a.get('read'), b.get('read')
    if ra == 'unknown' or rb == 'unknown' or ra is None or rb is None:
        return 'unknown'
    if ra == 'empty' or rb == 'empty':
        return 'same' if ra == rb else 'different'
    if a.get('kindValue') and b.get('kindValue') and a['kindValue'] != b['kindValue']:
        return 'different'
    ga, gb = a.get('guid'), b.get('guid')
    if ga is not None and gb is not None and (any(ga) or any(gb)):
        return 'same' if ga == gb else 'different'
    ia, ib = a.get('actorId'), b.get('actorId')
    if valid_actor_id(ia) and valid_actor_id(ib):
        return 'same' if ia == ib else 'different'
    return 'unknown'


def present(vehicle):
    return bool(vehicle and vehicle.get('read') in ('actor', 'vehicle'))


def pick(garage, slot=None):
    """The vehicle the acceptance names: the requested slot, else the declared storing slot, else the lift, else None."""
    if not garage or not garage.get('managerKnown'):
        return None
    if slot in ('lift', 'storing'):
        return garage.get(slot) if present(garage.get(slot)) else None
    if garage.get('storingDeclared') and present(garage.get('storing')):
        return garage['storing']
    if present(garage.get('lift')):
        return garage['lift']
    return None


def process_identity(doc):
    process = doc.get('process')
    if not isinstance(process, dict):
        return None
    pid, created = process.get('pid'), process.get('created')
    if type(pid) is int and pid > 0 and type(created) is int and created > 0:
        return pid, created
    return None


def compare_capture_vehicle(a, b, before, after):
    ga, gb = a.get('guid'), b.get('guid')
    if ga is not None and gb is not None and (any(ga) or any(gb)):
        return compare_vehicle(a, b), 'guid'
    identity = process_identity(before)
    if identity and identity == process_identity(after):
        return compare_vehicle(a, b), 'actor_id'
    return 'unknown', None


def compare_snapshots(before, after, expect='same', slot=None):
    """The acceptance answer. before/after are capture documents (or their `garage` objects). Returns a dict and exits
    never; the CLI maps the verdict to 0/1/2. Unknown/unavailable is never a pass."""
    gb = before.get('garage', before) if isinstance(before, dict) else None
    ga = after.get('garage', after) if isinstance(after, dict) else None
    out = dict(expect=expect, slot=slot, before=None, after=None, comparison='unknown', verdict='unknown',
               reason='', census_match=False)
    if not gb or not gb.get('managerKnown'):
        out['reason'] = 'the parking manager was not readable before'
        return out
    if not ga or not ga.get('managerKnown'):
        out['reason'] = 'the parking manager was not readable after'
        return out
    # Where the exact vehicle is expected: a stored vehicle comes from the lift, a retrieved one from the storing slot.
    before_slot = slot or ('lift' if expect == 'stored' else 'storing' if expect == 'retrieved' else None)
    after_slot = slot or ('storing' if expect == 'stored' else 'lift' if expect == 'retrieved' else None)
    b, a = pick(gb, before_slot), pick(ga, after_slot)
    out['before'], out['after'] = b, a
    if expect == 'stored':
        if not b:
            out['reason'] = 'no exact vehicle before to store'
            return out
        if not (present(ga.get('storing')) and ga.get('storingDeclared')):
            out['reason'] = 'the storing slot is not occupied and declared after'
            out['verdict'] = 'different'
            return out
        a = ga['storing']; out['after'] = a
        match = 'the exact vehicle is in the declared storing slot'
    elif expect == 'retrieved':
        if not b:
            out['reason'] = 'no exact vehicle before to retrieve'
            return out
        if not present(ga.get('lift')):
            out['reason'] = 'the parking lift is not occupied after'
            out['verdict'] = 'different'
            return out
        a = ga['lift']; out['after'] = a
        match = 'the exact vehicle is on the parking lift'
    else:
        if not b or not a:
            out['reason'] = 'no exact vehicle in one of the captures'
            out['verdict'] = 'different' if (b or a) else 'unknown'
            return out
        match = 'the exact vehicle is present in both captures'
    out['comparison'], out['identity'] = compare_capture_vehicle(b, a, before, after)
    out['verdict'] = out['comparison']
    if out['verdict'] == 'unknown':
        out['reason'] = 'no usable vehicle identity for these captures'
    elif out['verdict'] == 'different':
        out['reason'] = 'the vehicle differs'
    else:
        out['reason'] = match
    if out['verdict'] == 'same':
        bl = (before.get('census') or {}).get('actors') or []
        al = (after.get('census') or {}).get('actors') or []
        # A persistent GUID can keep its identity while the actor ID changes across captures.
        out['census_match'] = (any(x.get('actor') == b.get('actor') and x.get('actorId') == b.get('actorId') for x in bl)
                               and any(x.get('actor') == a.get('actor') and x.get('actorId') == a.get('actorId') for x in al))
        if bl and al and not out['census_match']:
            out['verdict'] = 'unknown'
            out['reason'] = 'the exact vehicle is not in both censuses'
    return out


# ---- --dry: the map, the accessors and a fake-memory self-check ----------------------------------------------------
def self_check():
    """A fake memory laid out exactly as the pinned build: manager, status/state, a truck on the lift and a bodyless
    bike being stored. Returns (ok, detail). Pure, no Windows import."""
    base = IMAGE_BASE
    manager, truck, bike, body = 0x700000, 0x710000, 0x730000, 0x720000
    mem = {}

    def put(addr, data):
        mem[addr] = data

    def u64(v): return struct.pack('<Q', v)
    def u32(v): return struct.pack('<I', v)
    def u8(v): return struct.pack('<B', v)

    put(base + MANAGER_SLOT, u64(manager)); put(manager + STATUS, u32(STATUS_STORING)); put(manager + STATE, u8(0x5a))
    put(manager + LIFT_ACTOR, u64(truck)); put(manager + STORING_ACTOR, u64(bike))
    put(truck, u64(base + 0x3e26a48)); put(truck + ACTOR_ID, u32(0x2000b)); put(truck + ACTOR_ENTITY, u64(body + 0x20))
    put(truck + ACTOR_GUID, bytes(range(16))); put(truck + ACTOR_FLAGS, u32(0x20011100))
    put(body, u64(base + 0x3e26790)); put(body + ENTITY_ACTOR_ID, u32(0x2000b))
    put(bike, u64(base + 0x3e26070)); put(bike + ACTOR_ID, u32(0x1e001)); put(bike + ACTOR_ENTITY, u64(0))
    put(bike + ACTOR_GUID, bytes(range(16, 32)))
    put(base + VEHICLE_MANAGER_SLOT, u64(manager))
    for unit, actors in ((2, [truck]), (3, [bike])):
        unit_ptr = 0x750000 + unit * 0x1000
        put(manager + VEHICLE_UNITS + 8 * unit, u64(unit_ptr)); put(unit_ptr + UNIT_COUNT, u32(len(actors)))
        put(unit_ptr + UNIT_ACTORS, u64(0x760000 + unit * 0x1000))
        for i, actor in enumerate(actors):
            put(0x760000 + unit * 0x1000 + 8 * i, u64(actor))

    def reader(addr, size):
        return mem.get(addr) if mem.get(addr) is not None and len(mem[addr]) == size else None

    garage = read_garage(reader, base)
    census = read_census(reader, base)
    doc = dict(format='garage-accept-1', base=base, garage=garage, census=census)
    checks = dict(manager=garage['managerKnown'], status=garage['status'] == STATUS_STORING and garage['storingDeclared'],
                  lift=garage['lift']['read'] == 'vehicle' and garage['lift']['kind'] == 'truck',
                  storing=garage['storing']['read'] == 'actor' and garage['storing']['kind'] == 'bike',
                  census=len(census['actors']) == 2,
                  compare=compare_vehicle(garage['lift'], garage['lift']) == 'same' and
                          compare_vehicle(garage['lift'], garage['storing']) == 'different')
    return all(checks.values()), dict(checks=checks, captured=doc)


# ---- Windows reader (capture only) ----------------------------------------------------------------------------------
@contextmanager
def win_reader(pid):
    import ctypes
    kernel32 = ctypes.WinDLL('kernel32')
    kernel32.OpenProcess.restype = ctypes.c_void_p
    kernel32.GetProcessTimes.argtypes = [ctypes.c_void_p] + [ctypes.c_void_p] * 4
    kernel32.CloseHandle.argtypes = [ctypes.c_void_p]
    kernel32.ReadProcessMemory.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t,
                                           ctypes.POINTER(ctypes.c_size_t)]
    handle = kernel32.OpenProcess(0x0410, False, pid)   # QUERY_INFORMATION | VM_READ
    if not handle:
        raise Refused('OpenProcess failed')

    def reader(addr, size):
        buf = ctypes.create_string_buffer(size)
        got = ctypes.c_size_t()
        if not kernel32.ReadProcessMemory(handle, ctypes.c_void_p(addr), buf, size, ctypes.byref(got)):
            return None
        return buf.raw if got.value == size else None
    try:
        times = [ctypes.c_uint64() for _ in range(4)]
        created = times[0]
        process = None
        if kernel32.GetProcessTimes(handle, *[ctypes.byref(t) for t in times]) and created.value:
            process = dict(pid=pid, created=created.value)
        # The image is relocated (ASLR): the main module's load address, never the preferred base.
        modules = (ctypes.c_void_p * 1024)()
        needed = ctypes.c_ulong()
        psapi = ctypes.WinDLL('psapi')
        psapi.EnumProcessModulesEx.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_ulong, ctypes.c_void_p,
                                               ctypes.c_ulong]
        if psapi.EnumProcessModulesEx(handle, modules, ctypes.sizeof(modules), ctypes.byref(needed), 3) and modules[0]:
            process = dict(process or dict(pid=pid), base=modules[0])
        yield reader, process
    finally:
        kernel32.CloseHandle(handle)


def _capture(pid, base, out_path, reader=None):
    with (win_reader(pid) if reader is None else nullcontext((reader, None))) as (read, process):
        doc = dict(format='garage-accept-1', base=base, process=process,
                   garage=read_garage(read, base), census=read_census(read, base))
    with open(out_path, 'w') as handle:
        json.dump(doc, handle, indent=1)
        handle.write('\n')
    return doc


def _load(path):
    with open(path) as handle:
        doc = json.load(handle)
    if not isinstance(doc, dict) or doc.get('format') != 'garage-accept-1':
        raise Refused(f'{path}: not a garage-accept-1 capture')
    return doc


def pins_report(mod, exe=None):
    """Source pin table, and (with an image) the exact bytes at each pin. Source-only is not a live verdict."""
    pins = pins_from_source(mod)
    report = dict(checkout=str(mod), exe=None, pins=[dict(name=n, rva=hex(r), bytes=len(b)) for n, r, b in pins],
                  source_ok=bool(pins) and all(any(x >= 0 for x in b) for _, _, b in pins))
    if exe:
        image = load_image(exe)
        report.update(exe=str(exe), base=hex(image.base), checks=check_pins(pins, image))
        report['ok'] = report['source_ok'] and all(c['ok'] for c in report['checks'])
    else:
        report['ok'] = report['source_ok']
        report['reason'] = 'no --exe given: source-only, no bytes checked'
    return report


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    if not argv or argv[0] in ('-h', '--help'):
        print(__doc__)
        return 0
    if argv[0] == '--dry':
        ok, detail = self_check()
        mod = mod_checkout()
        try:
            pin_report = pins_report(mod)
            pin_error = None
        except (OSError, ValueError) as error:
            pin_report, pin_error = None, str(error)
        pin_ok = bool(pin_report and pin_report['source_ok'])
        print(json.dumps(dict(dry=True, native_ui_route='unavailable',
                              note='the terminal store/retrieve pad route is not established; the read-only exact '
                                   'manager/vehicle proof is the acceptance',
                              map=MAP, accessors=ACCESSORS, fixture=FIXTURE, pins=pin_report, pins_error=pin_error,
                              self_check=detail, ok=ok and pin_ok), indent=1))
        return 0 if ok and pin_ok else 1
    if argv[0] == 'pins':
        args = argv[1:]
        mod, exe = mod_checkout(), None
        if '--mod' in args:
            i = args.index('--mod'); mod = mod_checkout(args[i + 1]); del args[i:i + 2]
        if '--exe' in args:
            i = args.index('--exe'); exe = args[i + 1]; del args[i:i + 2]
        if args:
            print('usage: garage_accept.py pins [--mod DIR] [--exe DS.EXE]', file=sys.stderr)
            return 2
        try:
            report = pins_report(mod, exe)
        except (OSError, ValueError) as error:
            print(f'pins: {error}', file=sys.stderr)
            return 1
        print(json.dumps(report, indent=1))
        return 0 if report['ok'] else 1
    if argv[0] == 'capture':
        if len(argv) != 4:
            print('usage: garage_accept.py capture PID BASE OUT.json', file=sys.stderr)
            return 2
        try:
            pid, base = int(argv[1]), int(argv[2], 16)
        except ValueError:
            print('capture: PID and BASE (hex) are numbers', file=sys.stderr)
            return 2
        try:
            doc = _capture(pid, base, argv[3])
        except (OSError, Refused, ImportError) as error:
            print(f'capture: {error}', file=sys.stderr)
            return 1
        print(json.dumps(dict(out=argv[3], managerKnown=doc['garage']['managerKnown'],
                              lift=doc['garage']['lift']['read'], storing=doc['garage']['storing']['read'],
                              census=len(doc['census']['actors'])), indent=1))
        return 0
    if argv[0] == 'compare':
        args = argv[1:]
        expect, slot = 'same', None
        if '--expect' in args:
            i = args.index('--expect'); expect = args[i + 1]; del args[i:i + 2]
        if '--slot' in args:
            i = args.index('--slot'); slot = args[i + 1]; del args[i:i + 2]
        if len(args) != 2 or expect not in ('same', 'stored', 'retrieved') or slot not in (None, 'lift', 'storing'):
            print('usage: garage_accept.py compare BEFORE.json AFTER.json [--expect same|stored|retrieved] '
                  '[--slot lift|storing]', file=sys.stderr)
            return 2
        try:
            result = compare_snapshots(_load(args[0]), _load(args[1]), expect, slot)
        except (OSError, Refused, ValueError) as error:
            print(f'compare: {error}', file=sys.stderr)
            return 1
        print(json.dumps(result, indent=1))
        return 0 if result['verdict'] == 'same' else 2 if result['verdict'] == 'unknown' else 1
    print(f'garage_accept: unknown command {argv[0]!r}; try --help', file=sys.stderr)
    return 2


if __name__ == '__main__':
    raise SystemExit(main())
