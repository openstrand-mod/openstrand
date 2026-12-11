#!/usr/bin/env python3
"""Read-only paired poses, steering/yaw and local actor identity for the vehfollow smoke.

Usage (Windows Python):
  vehfollow_read.py HOST_PID HOST_ENTITY VISITOR_PID [--follower ID] [--seconds S] [--interval S]
                    [--stop-on-stdin] [--all-online] [--host-online]

Prints one JSON line. Without --seconds: {"host": {...}, "follower": {...}} (plus "online" with --all-online and
"host_online" with --host-online). With --seconds: "ready", then {"samples": [{"t": seconds, "host": {...},
"follower": {...}, ...}]} at about --interval (default 0.1 s); with --stop-on-stdin, a line or EOF on stdin ends the
capture early (--seconds remains the safety cap).

Host is the entity the host drives (pose at Entity::Position +0xc8 and Rotation +0xe0, steering input float at
[entity+0x528]+0x0c, driver/occupancy at +0x63c/+0x4cc/+0x8b0, and exact local GameActor identity at entity+0x314,
entity+0x8a8 and actor+0x8). The follower is the visitor's online vehicle actor whose id starts with "ydrive-"
(parked.h's follower request), with the same pose, steering/yaw, driver state and local GameActor identity checks:
`game_actor_valid` and `actor_id_valid` are false for 0, the game's "no actor" sentinel 0x1fffff, or values above
21 bits; `actor_id_matches` requires both valid and equal; `backref_matches` requires entity+0x8a8 == actor (and on
host, actor+0x68 weak pointer == entity).

Offsets: mod/gamelayout.h and mod/drivenative.h (VehicleManager, GameActorUnit, GameActor, VehicleEntity, Entity).
Read-only: OpenProcess with PROCESS_VM_READ|PROCESS_QUERY_INFORMATION.
"""
import argparse
import json
import math
import os
import struct
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from groupstate import Process

VEHICLE_MANAGER = 0x7bfecc0
VEHICLE_UNITS = 0x28
UNIT_ACTOR_COUNT, UNIT_ACTORS = 0x40, 0x48
ACTOR_GAME_ID = 0x8
ACTOR_LIVE, ACTOR_ENTITY = 0x20, 0x68
ACTOR_FLAGS, ACTOR_ID = 0x198, 0x1b8
ACTOR_USED_BIT = 0x80000000
SOURCE_MASK, SOURCE_ONLINE = 0x1800, 0x1000
WEAK_BIAS = 0x20
ENTITY_POSITION, ENTITY_ROTATION, ENTITY_ACTOR_ID = 0xc8, 0xe0, 0x314
VEHICLE_RIDE_STATE = 0x4cc
VEHICLE_INPUT = 0x528
VEHICLE_HAS_DRIVER = 0x63c
VEHICLE_ACTOR = 0x8a8
VEHICLE_DRIVER_ID = 0x8b0
INPUT_STEER = 0x0c
NO_ACTOR = 0x1fffff
MAX_ACTORS = 512
TRUCK_VTABLE = 0x3e26790
BIKE_VTABLE = 0x3e25db8
CAR_VTABLE = 0x3e274d8
VTABLE_KINDS = {TRUCK_VTABLE: 'truck', BIKE_VTABLE: 'bike', CAR_VTABLE: 'car'}
# EVehicleType (mod/gamelayout.h): SpeedCar=1, Truck=2, Motorbike=3 (VehicleManager::Units + 8 * type).
KINDS = (('truck', 2), ('bike', 3))


def u32(read, address):
    return struct.unpack('<I', read(address, 4))[0]


def i32(read, address):
    return struct.unpack('<i', read(address, 4))[0]


def f32(read, address):
    return struct.unpack('<f', read(address, 4))[0]


def u64(read, address):
    return struct.unpack('<Q', read(address, 8))[0]


def valid_actor_id(actor_id):
    """Exact 21-bit local GameActor id (mod/parked.h validActorId): 1..NoActor-1."""
    return isinstance(actor_id, int) and not isinstance(actor_id, bool) and 0 < actor_id < NO_ACTOR


def yaw_deg(rotation):
    """Heading in degrees about world +z from the forward row (drivefollow::yawOf), in (-180, 180], or None."""
    if not rotation or len(rotation) < 6:
        return None
    fx, fy = rotation[3], rotation[4]
    if not (math.isfinite(fx) and math.isfinite(fy)) or (fx == 0.0 and fy == 0.0):
        return None
    return round(math.degrees(math.atan2(fy, fx)), 3)


def text(read, address):
    """A game string: u32 length at ADDRESS-8, then the bytes."""
    n = u32(read, address - 8)
    if not 0 < n <= 64:
        return ''
    return read(address, n).decode('latin1')


def pose(read, entity):
    position = list(struct.unpack('<3d', read(entity + ENTITY_POSITION, 24)))
    rotation = list(struct.unpack('<9f', read(entity + ENTITY_ROTATION, 36)))
    if not all(math.isfinite(v) for v in position + rotation):
        raise ValueError(f'entity {entity:#x} pose is not finite')
    return dict(pos=position, rot=rotation, yaw_deg=yaw_deg(rotation))


def read_steer_and_driver(read, entity):
    """Best-effort read of steering input and driver/ride state on a vehicle entity; unreadable fields are None."""
    out = dict(steer=None, input_ptr=None, has_driver=None, ride_state=None, driver_id=None, driver_id_valid=False)
    try:
        out['has_driver'] = i32(read, entity + VEHICLE_HAS_DRIVER)
    except (OSError, ValueError, struct.error):
        pass
    try:
        out['ride_state'] = i32(read, entity + VEHICLE_RIDE_STATE)
    except (OSError, ValueError, struct.error):
        pass
    try:
        drv = u32(read, entity + VEHICLE_DRIVER_ID)
        out['driver_id'] = hex(drv)
        out['driver_id_valid'] = valid_actor_id(drv)
    except (OSError, ValueError, struct.error):
        pass
    try:
        in_ptr = u64(read, entity + VEHICLE_INPUT)
        if in_ptr:
            out['input_ptr'] = hex(in_ptr)
            steer = f32(read, in_ptr + INPUT_STEER)
            if math.isfinite(steer) and abs(steer) <= 4.0:
                out['steer'] = round(steer, 4)
    except (OSError, ValueError, struct.error):
        pass
    return out


def read_local_actor_identity(read, entity, actor=None, known_actor_id=None):
    """Exact local GameActor id and backreference checks for a vehicle entity (mod/parked.cpp readCopyPlace rules)."""
    out = dict(game_actor_id=None, game_actor_valid=False, entity_actor_ptr=None,
               actor_id=hex(known_actor_id) if known_actor_id is not None else None,
               actor_id_valid=valid_actor_id(known_actor_id) if known_actor_id is not None else False,
               actor_id_matches=False, backref_matches=False)
    entity_actor_id = None
    try:
        entity_actor_id = u32(read, entity + ENTITY_ACTOR_ID)
        out['game_actor_id'] = hex(entity_actor_id)
        out['game_actor_valid'] = valid_actor_id(entity_actor_id)
    except (OSError, ValueError, struct.error):
        pass
    backref = 0
    try:
        backref = u64(read, entity + VEHICLE_ACTOR)
        if backref:
            out['entity_actor_ptr'] = hex(backref)
    except (OSError, ValueError, struct.error):
        pass
    linked_actor = actor if actor else backref
    actor_id_val = known_actor_id
    if actor_id_val is None and linked_actor:
        try:
            actor_id_val = u32(read, linked_actor + ACTOR_GAME_ID)
            out['actor_id'] = hex(actor_id_val)
            out['actor_id_valid'] = valid_actor_id(actor_id_val)
        except (OSError, ValueError, struct.error):
            pass
    if actor is not None:
        out['backref_matches'] = bool(actor and backref == actor)
    elif backref:
        try:
            weak = u64(read, backref + ACTOR_ENTITY)
            out['backref_matches'] = bool(weak >= WEAK_BIAS and (weak - WEAK_BIAS) == entity)
        except (OSError, ValueError, struct.error):
            pass
    out['actor_id_matches'] = bool(
        out['game_actor_valid'] and out['actor_id_valid'] and entity_actor_id == actor_id_val
    )
    return out


def vehicle_state(read, base, entity):
    """Pose, steering/yaw, driver state and local GameActor identity of one vehicle entity (raises if pose unreadable)."""
    row = pose(read, entity)
    row['entity'] = hex(entity)
    try:
        vt = u64(read, entity) - base
        row['vt'] = hex(vt)
        if vt in VTABLE_KINDS:
            row['kind'] = VTABLE_KINDS[vt]
    except (OSError, ValueError, struct.error):
        pass
    row.update(read_steer_and_driver(read, entity))
    row.update(read_local_actor_identity(read, entity))
    return row


def online_vehicles(read, base):
    """Every live online vehicle actor of the bike and truck units: id, actor, flags, entity, pose, steer and local actor id."""
    manager = u64(read, base + VEHICLE_MANAGER)
    if not manager:
        raise ValueError('the vehicle manager is unavailable')
    out = []
    for kind, index in KINDS:
        try:
            unit = u64(read, manager + VEHICLE_UNITS + 8 * index)
        except (OSError, struct.error):
            continue                      # a copy without that unit: nothing of this kind to read
        if not unit:
            continue
        count = u32(read, unit + UNIT_ACTOR_COUNT)
        actors = u64(read, unit + UNIT_ACTORS)
        if count > MAX_ACTORS:
            raise ValueError(f'{kind} vehicle unit actor count {count} is not a live pool')
        if not actors:
            continue
        for i in range(count):
            actor = u64(read, actors + 8 * i)
            if not actor or not read(actor + ACTOR_LIVE, 1)[0]:
                continue
            flags = u32(read, actor + ACTOR_FLAGS)
            if flags & SOURCE_MASK != SOURCE_ONLINE:
                continue
            row = dict(id='', kind=kind, actor=hex(actor), flags=hex(flags),
                       used=bool(flags & ACTOR_USED_BIT), entity=None)
            try:
                row['id'] = text(read, u64(read, actor + ACTOR_ID))
            except (OSError, ValueError, struct.error):
                continue                      # an unreadable id is not a vehicle the mod made
            actor_id_val = None
            try:
                actor_id_val = u32(read, actor + ACTOR_GAME_ID)
                row['actor_id'] = hex(actor_id_val)
                row['actor_id_valid'] = valid_actor_id(actor_id_val)
            except (OSError, ValueError, struct.error):
                row['actor_id'] = None
                row['actor_id_valid'] = False
            reference = u64(read, actor + ACTOR_ENTITY)
            entity = reference - WEAK_BIAS if reference >= WEAK_BIAS else 0
            if entity:
                row['entity'] = hex(entity)
                try:
                    vt = u64(read, entity) - base
                    row['vt'] = hex(vt)
                    if vt in VTABLE_KINDS:
                        row['kind'] = VTABLE_KINDS[vt]
                    row.update(pose(read, entity))
                    row.update(read_steer_and_driver(read, entity))
                    row.update(read_local_actor_identity(read, entity, actor=actor, known_actor_id=actor_id_val))
                except (OSError, ValueError, struct.error) as error:
                    row['entity_error'] = str(error)[:160]
            out.append(row)
    return out


def follower_of(vehicles, wanted=None, prefix='ydrive-'):
    """The follower row: WANTED by id when it exists, else the first row whose id starts with PREFIX."""
    exact = [v for v in vehicles if wanted and v.get('id') == wanted]
    if exact:
        return exact[0]
    return next((v for v in vehicles if (v.get('id') or '').startswith(prefix)), None)


def sample(host_read, host_base, host_entity, visitor_read, visitor_base, wanted=None,
           include_online=False, include_host_online=False):
    """One paired read: host vehicle state and visitor follower row (plus visitor/host online lists when requested)."""
    row = dict(host=None, follower=None)
    errors = []
    try:
        row['host'] = vehicle_state(host_read, host_base, host_entity)
    except (OSError, ValueError, struct.error) as error:
        errors.append('host: ' + str(error)[:160])
    try:
        visitor_list = online_vehicles(visitor_read, visitor_base)
        row['follower'] = follower_of(visitor_list, wanted)
        if include_online:
            row['online'] = visitor_list
    except (OSError, ValueError, struct.error) as error:
        errors.append('follower: ' + str(error)[:160])
        if include_online:
            row['online'] = []
    if include_host_online:
        try:
            row['host_online'] = online_vehicles(host_read, host_base)
        except (OSError, ValueError, struct.error) as error:
            errors.append('host_online: ' + str(error)[:160])
            row['host_online'] = []
    if errors:
        row['errors'] = errors
    return row


def capture(one, seconds, interval, stop_event=None, clock=time.perf_counter, sleeper=time.sleep):
    """Sample ONE every INTERVAL until SECONDS elapse or STOP_EVENT is set (taking a final sample on early stop)."""
    interval = max(0.01, interval)
    start = clock()
    samples = []
    while True:
        row = one()
        now = clock() - start
        row['t'] = round(now, 4)
        samples.append(row)
        if (stop_event and stop_event.is_set()) or now >= seconds:
            break
        wait = max(0.0, interval - (clock() - start - now))
        if stop_event:
            if stop_event.wait(wait):
                row = one()
                row['t'] = round(clock() - start, 4)
                samples.append(row)
                break
        else:
            sleeper(wait)
    return samples


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('host_pid', type=int)
    parser.add_argument('host_entity', help='the host vehicle entity, hex')
    parser.add_argument('visitor_pid', type=int)
    parser.add_argument('--follower', help='the follower id ("ydrive-<player>"); default: the first ydrive- one')
    parser.add_argument('--seconds', type=float, default=0.0, help='sample for this long (0: one sample)')
    parser.add_argument('--interval', type=float, default=0.1)
    parser.add_argument('--stop-on-stdin', action='store_true',
                        help='end capture early when stdin receives a line or EOF (--seconds remains the cap)')
    parser.add_argument('--all-online', action='store_true',
                        help='include all live online visitor vehicles in each sample (for dismount/handover transition)')
    parser.add_argument('--host-online', action='store_true',
                        help='include all live online host vehicles in each sample (to check host has no parked duplicate)')
    args = parser.parse_args(argv)
    host_entity = int(args.host_entity, 16)
    host, visitor = Process(args.host_pid), Process(args.visitor_pid)
    try:
        one = lambda: sample(host.read, host.base, host_entity, visitor.read, visitor.base, args.follower,
                             include_online=args.all_online, include_host_online=args.host_online)
        if args.seconds <= 0:
            print(json.dumps(one()))
            return
        stop = threading.Event() if args.stop_on_stdin else None
        if stop is not None:
            def watch_stdin():
                try:
                    sys.stdin.readline()
                except Exception:
                    pass
                stop.set()
            threading.Thread(target=watch_stdin, daemon=True).start()
        print('ready', flush=True)
        samples = capture(one, args.seconds, args.interval, stop_event=stop)
        print(json.dumps(dict(samples=samples)))
    finally:
        host.close()
        visitor.close()


if __name__ == '__main__':
    main()
