#!/usr/bin/env python3
"""Read-only paired poses for the vehfollow smoke: the host's driven vehicle and the visitor's real follower.

Usage (Windows Python):
  vehfollow_read.py HOST_PID HOST_ENTITY VISITOR_PID [--follower ID] [--seconds S] [--interval S]

Prints one JSON line. Without --seconds: {"host": {...}, "follower": {...}}. With --seconds: "ready", then
{"samples": [{"t": seconds, "host": {...}, "follower": {...}}]} at about --interval (default 0.1 s). Host is the
entity the host drives (pose at Entity::Position +0xc8 and Rotation +0xe0). The follower is the visitor's online
vehicle actor whose id starts with "ydrive-" (parked.h's follower request), with its entity, its place, and the
entity's GameActor id +0x314: `game_actor_valid` is false when it reads the game's "no actor" value 0x1fffff (the
F3 display-vehicle blocker), which is reported for acceptance evidence, never used for boarding.

Offsets: mod/gamelayout.h (VehicleManager, GameActorUnit, GameActor, Entity). Read-only: OpenProcess with
PROCESS_VM_READ|PROCESS_QUERY_INFORMATION.
"""
import argparse
import json
import math
import os
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from groupstate import Process

VEHICLE_MANAGER = 0x7bfecc0
VEHICLE_UNITS = 0x28
UNIT_ACTOR_COUNT, UNIT_ACTORS = 0x40, 0x48
ACTOR_LIVE, ACTOR_ENTITY = 0x20, 0x68
ACTOR_FLAGS, ACTOR_ID = 0x198, 0x1b8
SOURCE_MASK, SOURCE_ONLINE = 0x1800, 0x1000
WEAK_BIAS = 0x20
ENTITY_POSITION, ENTITY_ROTATION, ENTITY_ACTOR_ID = 0xc8, 0xe0, 0x314
NO_ACTOR = 0x1fffff
MAX_ACTORS = 512
KINDS = (('bike', 2), ('truck', 3))


def u32(read, address):
    return struct.unpack('<I', read(address, 4))[0]


def u64(read, address):
    return struct.unpack('<Q', read(address, 8))[0]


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
    return dict(pos=position, rot=rotation)


def online_vehicles(read, base):
    """Every live online vehicle actor of the bike and truck units: id, actor, flags, entity and its pose/GameActor id."""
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
            row = dict(id='', kind=kind, actor=hex(actor), flags=hex(flags), entity=None)
            try:
                row['id'] = text(read, u64(read, actor + ACTOR_ID))
            except (OSError, ValueError, struct.error):
                continue                      # an unreadable id is not a vehicle the mod made
            reference = u64(read, actor + ACTOR_ENTITY)
            entity = reference - WEAK_BIAS if reference >= WEAK_BIAS else 0
            if entity:
                row['entity'] = hex(entity)
                try:
                    row['vt'] = hex(u64(read, entity) - base)
                    row.update(pose(read, entity))
                    actor_id = u32(read, entity + ENTITY_ACTOR_ID)
                    row.update(game_actor_id=hex(actor_id), game_actor_valid=actor_id != NO_ACTOR)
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


def sample(host_read, host_base, host_entity, visitor_read, visitor_base, wanted=None):
    """One paired read: the host vehicle's pose and the visitor's follower row (None/errors are recorded, not raised)."""
    row = dict(host=None, follower=None)
    errors = []
    try:
        row['host'] = pose(host_read, host_entity)
    except (OSError, ValueError, struct.error) as error:
        errors.append('host: ' + str(error)[:160])
    try:
        row['follower'] = follower_of(online_vehicles(visitor_read, visitor_base), wanted)
    except (OSError, ValueError, struct.error) as error:
        errors.append('follower: ' + str(error)[:160])
    if errors:
        row['errors'] = errors
    return row


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('host_pid', type=int)
    parser.add_argument('host_entity', help='the host vehicle entity, hex')
    parser.add_argument('visitor_pid', type=int)
    parser.add_argument('--follower', help='the follower id ("ydrive-<player>"); default: the first ydrive- one')
    parser.add_argument('--seconds', type=float, default=0.0, help='sample for this long (0: one sample)')
    parser.add_argument('--interval', type=float, default=0.1)
    args = parser.parse_args(argv)
    host_entity = int(args.host_entity, 16)
    host, visitor = Process(args.host_pid), Process(args.visitor_pid)
    try:
        one = lambda: sample(host.read, host.base, host_entity, visitor.read, visitor.base, args.follower)
        if args.seconds <= 0:
            print(json.dumps(one()))
            return
        interval = max(0.01, args.interval)
        print('ready', flush=True)
        start = time.perf_counter()
        samples = []
        while True:
            row = one()
            now = time.perf_counter() - start
            row['t'] = round(now, 4)
            samples.append(row)
            if now >= args.seconds:
                break
            time.sleep(max(0.0, interval - (time.perf_counter() - start - now)))
        print(json.dumps(dict(samples=samples)))
    finally:
        host.close()
        visitor.close()


if __name__ == '__main__':
    main()
