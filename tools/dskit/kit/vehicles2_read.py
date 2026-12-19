#!/usr/bin/env python3
"""Read-only: a rider's own state and vehicle poses for vehicles2_smoke.py (build 13300582), plus the geometry the
smoke judges them with (pure functions, also imported under WSL and by the kit tests).

Usage (Windows Python, -I):
  vehicles2_read.py PID rider [ENTITY_HEX..]          one JSON line: the local porter and each entity's pose
  vehicles2_read.py PID watch SECONDS [ENTITY_HEX..]  prints 'ready', samples for SECONDS, then one JSON line

Offsets (mod/game_offsets.md "A seated rider and solid vehicles", mod/passenger.h, mod/puppet.cpp):
  porter     groupstate.porter (the local player's entity)
  pose       entity vtable +0 (reported as an RVA, vt), +0xc8 position (3 f64, game axes, z up), +0xe0 rotation (9 f32, rows right, forward, up)
  mover      *(porter+0xb0), vtable image+0x3d6f018 (the player mover); state byte +0x720: 0 free, 1 blending onto
             the hold, 2 held, 3 blending off
  Is_Vehicle the bool record at porter+0x4dc8+12*0x19: bit 4 (0x10) its value, bit 2 (4) dirty, bit 1 (2) a pulse;
             the game's predicate 0x2717c40 is reported too
  pack flags *(porter+0x54c8)+0x4c7c: bit 0 hides the backpack, bit 1 the spare shoes on it (None: not read)
  Vehicle_Type the float at porter+0x470c+12*0x1b (1 truck, 0 bike, 10 floating carrier)
A failed read of the porter is an error (exit 1), never an empty state. An entity that cannot be read is reported
as {"error": ...} so the smoke can tell "vehicle gone" from "porter unknown".
Run with the Windows Python and -I: this folder is put on sys.path here (isolated mode leaves it out: gi9)."""
import json
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

MOVER_CLASS = 0x3d6f018
CONTROLS, FLOATS, STRIDE = 0x4dc8, 0x470c, 12
IS_VEHICLE, VEHICLE_TYPE = 0x19, 0x1b
IS_VEHICLE_VALUE = 0x10
INVENTORY, PACK_FLAGS = 0x54c8, 0x4c7c   # the porter's inventory component and its byte of wishes to hide gear
# Keep-out boxes (passenger.h Box, box()): half right, half forward, height; the margin the mod adds when it moves.
TRUCK_BOX = (1.5, 3.8, 3.3)
BIKE_BOX = (0.45, 1.25, 1.5)
MARGIN = 0.15
CAB_SEAT = (0.43, 0.82, 1.94)   # passenger.h CabSeat: right, forward, up of the truck's origin
BIKE_SEAT = (0.0, -1.17, 0.1)   # passenger.h seat(Motorbike): 0.55 m driver behind + 0.62 m rider behind, 0.1 m up
BIKE_VTABLES = (0x3e25db8, 0x3e26070)   # the two motorbike vtables (garage_accept.KIND_VTABLES)
TRUCK_VTABLES = (0x3e26790, 0x3e26a48)


# --- Memory (Windows side; the decoders take a reader so tests can feed them) ---------------------------------------
def _unpack(read, address, fmt):
    size = struct.calcsize(fmt)
    raw = read(address, size)
    if len(raw) != size:
        raise ValueError(f'short read at {address:#x}: {len(raw)}/{size}')
    return struct.unpack(fmt, raw)


def pose(read, entity):
    position = _unpack(read, entity + 0xc8, '<3d')
    rotation = _unpack(read, entity + 0xe0, '<9f')
    if not all(math.isfinite(v) for v in position + rotation):
        raise ValueError(f'entity {entity:#x} pose not finite')
    return dict(pos=list(position), rot=list(rotation))


def predicate(b):
    """The game's own reading of a bool record byte (0x2717c40)."""
    if b & 2:
        return True
    if b & 4:
        return bool(b & 0x10)
    return bool(b & 8)


def rider(read, base, porter_entity, entities=()):
    me = pose(read, porter_entity)
    mover = _unpack(read, porter_entity + 0xb0, '<Q')[0]
    if not mover:
        raise ValueError('porter has no mover')
    mover_class = _unpack(read, mover, '<Q')[0] - base
    state = _unpack(read, mover + 0x720, '<B')[0]
    raw = _unpack(read, porter_entity + CONTROLS + STRIDE * IS_VEHICLE, '<B')[0]
    vtype = _unpack(read, porter_entity + FLOATS + STRIDE * VEHICLE_TYPE, '<f')[0]
    out = dict(porter=hex(porter_entity), pos=me['pos'], rot=me['rot'], mover=hex(mover),
               mover_is_player_mover=mover_class == MOVER_CLASS, mover_state=state,
               is_vehicle_raw=raw, is_vehicle_bit=bool(raw & IS_VEHICLE_VALUE), is_vehicle=predicate(raw),
               vehicle_type=vtype, entities={})
    try:   # the game's wishes to hide the pack (bit 0) and the spare shoes on it (bit 1): passenger.h PackFlags
        out['pack_flags'] = _unpack(read, _unpack(read, porter_entity + INVENTORY, '<Q')[0] + PACK_FLAGS, '<B')[0]
    except (OSError, ValueError):
        out['pack_flags'] = None
    for e in entities:
        try:
            out['entities'][e] = dict(pose(read, int(e, 16)), vt=_unpack(read, int(e, 16), '<Q')[0] - base)
        except (OSError, ValueError) as error:
            out['entities'][e] = dict(error=str(error))
    return out


def sample(read, porter_entity, mover, entities):
    """One watch sample: porter position, mover state, Is_Vehicle byte, each entity's pose (None when unreadable)."""
    p = _unpack(read, porter_entity + 0xc8, '<3d')
    state = _unpack(read, mover + 0x720, '<B')[0] if mover else -1
    raw = _unpack(read, porter_entity + CONTROLS + STRIDE * IS_VEHICLE, '<B')[0]
    poses = []
    for e in entities:
        try:
            q = pose(read, e)
            poses.append([round(v, 4) for v in q['pos']] + [round(v, 5) for v in q['rot']])
        except (OSError, ValueError):
            poses.append(None)
    return [round(v, 4) for v in p], state, raw, poses


# --- Geometry (pure; the mod's own rules, so the smoke judges by what the mod promises) -----------------------------
def kind_of(vehicle):
    """'truck', 'bike' or None from an entity pose's vtable (the mod's vehicle kind, not the porter's Vehicle_Type)."""
    vt = int((vehicle or {}).get('vt') or 0)
    return 'bike' if vt in BIKE_VTABLES else 'truck' if vt in TRUCK_VTABLES else None


def reload_verdict(here, expected, flat_m=1.0, height_m=2.0):
    """The pause-save reload rule (pure): the porter the loaded checkpoint restores is within FLAT_M across the ground
    and HEIGHT_M up of the place the save captured while he was set down beside the vehicle. A save that captured the
    seat instead is metres away."""
    if not (here and expected and len(here) == 3 and len(expected) == 3):
        return dict(ok=False, flat_m=None, height_m=None)
    flat = math.hypot(here[0] - expected[0], here[1] - expected[1]); up = abs(here[2] - expected[2])
    return dict(ok=flat <= flat_m and up <= height_m, flat_m=round(flat, 3), height_m=round(up, 3))

def as_pose(p):
    """A pose dict, or a watch sample's flat [x, y, z, r0..r8]."""
    if isinstance(p, dict):
        return p
    return dict(pos=list(p[:3]), rot=list(p[3:12]))


def point(vehicle, right, forward, up):
    """vehicle's origin moved along its own axes (passenger.cpp seatPlace)."""
    v = as_pose(vehicle); r = v['rot']
    return [v['pos'][k] + right * r[k] + forward * r[3 + k] + up * r[6 + k] for k in range(3)]


def local(vehicle, p):
    """p in the vehicle's axes: (right, forward, up) of its origin."""
    v = as_pose(vehicle); r = v['rot']
    d = [p[k] - v['pos'][k] for k in range(3)]
    return tuple(sum(d[k] * r[3 * row + k] for k in range(3)) for row in range(3))


def in_box(vehicle, p, box=TRUCK_BOX):
    """passenger.cpp pushOut's inside test: -0.5 m to the box height above the origin, inside both half sizes."""
    r, f, u = local(vehicle, p)
    return -0.5 <= u <= box[2] and abs(r) < box[0] and abs(f) < box[1]


def heading(vehicle):
    """Degrees of the vehicle's forward across the ground, as `puppet.ride place` takes them (0 = +x, 90 = +y)."""
    r = as_pose(vehicle)['rot']
    return math.degrees(math.atan2(r[4], r[3])) % 360


def overlap(a, abox, b, bbox):
    """passenger.cpp separate's ground test: the smallest overlap of two boxes across the ground (0 when apart or
    when their heights differ by more than the taller box)."""
    a, b = as_pose(a), as_pose(b)
    if abs(a['pos'][2] - b['pos'][2]) > max(abox[2], bbox[2]):
        return 0.0
    def flat(t, box):
        axes = []
        for row in (0, 1):
            x, y = t['rot'][3 * row], t['rot'][3 * row + 1]; n = math.hypot(x, y)
            axes.append((x / n, y / n) if n > 1e-6 else ((1.0, 0.0) if row == 0 else (0.0, 1.0)))
        return (t['pos'][0], t['pos'][1]), axes[0], axes[1], box[0], box[1]
    A, B = flat(a, abox), flat(b, bbox)
    d = (A[0][0] - B[0][0], A[0][1] - B[0][1])
    best = float('inf')
    for ax in (A[1], A[2], B[1], B[2]):
        def reach(x): return x[3] * abs(x[1][0] * ax[0] + x[1][1] * ax[1]) + x[4] * abs(x[2][0] * ax[0] + x[2][1] * ax[1])
        o = reach(A) + reach(B) - abs(d[0] * ax[0] + d[1] * ax[1])
        if o <= 0:
            return 0.0
        best = min(best, o)
    return best


def upright(vehicle):
    """The up row's z: 1 upright, 0 on its side."""
    return as_pose(vehicle)['rot'][8]


def longest_run(times, flags):
    """Longest stretch of consecutive true flags, in seconds from its first true sample to the first false one after
    it (to the last sample when it never ended), the number of stretches, and whether every stretch ended."""
    longest, runs, ended, start = 0.0, 0, True, None
    for t, f in zip(times, flags):
        if f and start is None:
            start = t; runs += 1
        elif not f and start is not None:
            longest = max(longest, t - start); start = None
    if start is not None:
        ended = False; longest = max(longest, times[-1] - start)
    return longest, runs, ended


# --- Windows entry --------------------------------------------------------------------------------------------------
def main(argv):
    from groupstate import Process, porter
    if len(argv) < 3 or argv[2] not in ('rider', 'watch'):
        raise SystemExit(__doc__)
    process = Process(int(argv[1]))
    try:
        entity = porter(process.read, process.base)
        if argv[2] == 'rider':
            print(json.dumps(rider(process.read, process.base, entity, argv[3:])))
            return
        seconds = float(argv[3]); hexes = argv[4:]; ids = [int(e, 16) for e in hexes]
        mover = _unpack(process.read, entity + 0xb0, '<Q')[0]
        print('ready', flush=True)
        t0 = time.perf_counter(); samples = []
        while time.perf_counter() - t0 < seconds:
            t = time.perf_counter() - t0
            try:
                p, state, raw, poses = sample(process.read, entity, mover, ids)
                samples.append([round(t, 4), p, state, raw, poses])
            except (OSError, ValueError):
                samples.append([round(t, 4), None, -1, -1, []])
            time.sleep(0.004)
        print(json.dumps(dict(porter=hex(entity), entities=hexes, samples=samples)))
    finally:
        process.close()


if __name__ == '__main__':
    main(sys.argv)
