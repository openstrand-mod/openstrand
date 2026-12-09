#!/usr/bin/env python3
"""Read-only samples of a human story boss (Cliff or Higgs) and the local porter, for the shared boss copy checks.

Usage: bossmirror_read.py PID cliff|higgs [SECONDS [INTERVAL]]
Prints one JSON object: `samples`, a list of {t, boss: {...}, porter: [x, y, z]} taken every INTERVAL s (0.5) for SECONDS s
(default one sample). Layout: mod/boss_layout.h (Cliff flags +0x1f8 bit 14 Occupied, state +0x1f4, life +0x160 of
*(+0xb8)+0x20; Higgs flags +0x150 bit 0x20, phase +0x154, life +0x158); the entity is the actor's weak pointer (+0x68) minus
0x20, its place at +0xc8 (game axes, z up); actor +0x88 bit 0 hidden, bit 1 asleep. Decoders take a reader so they can be
exercised without Windows.
"""
import argparse
import json
import math
import os
import struct
import sys
import time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from groupstate import Process, pointer, unpack, porter
from group_features_read import boss_actors

KINDS = {
    'cliff': dict(unit=0x3e2a8b0, actor=0x3e2c958, flags=0x1f8, occupied=1 << 14, life=0x160, state=0x1f4, phase=0x1fc),
    'higgs': dict(unit=0x3e2b878, actor=0x3e2b738, flags=0x150, occupied=0x20, life=0x158, phase=0x154),
}


def sample_boss(read, base, kind):
    """The boss actors of KIND now (usually one): flags word, Occupied, hidden/asleep, life, place, entity flags."""
    k = KINDS[kind]
    out = []
    for actor in boss_actors(read, base, k['unit'], k['actor']):
        weak = pointer(read, actor + 0x68)
        entity = weak - 0x20 if weak >= 0x10000 else 0
        row = dict(actor=hex(actor), entity=hex(entity))
        flags = unpack(read, actor + k['flags'], '<I')[0]
        f88 = unpack(read, actor + 0x88, '<I')[0]
        row.update(flags=hex(flags), occupied=bool(flags & k['occupied']), hidden=bool(f88 & 1), asleep=bool(f88 & 2),
                   life=unpack(read, actor + k['life'], '<f')[0])
        if kind == 'cliff':
            row['state'] = unpack(read, actor + k['state'], '<I')[0]
            row['phase'] = unpack(read, actor + k['phase'], '<I')[0]
            row['full'] = unpack(read, pointer(read, actor + 0xb8) + 0x20, '<f')[0]
            row['no_damage_bit'] = bool(flags & (1 << 12))
        else:
            row['phase'] = unpack(read, actor + k['phase'], '<B')[0]
        if entity:
            pos = unpack(read, entity + 0xc8, '<3d')
            row['at'] = [round(v, 3) for v in pos]
            row['entity_flags'] = hex(unpack(read, entity + 0x88, '<I')[0])
            row['immune'] = bool(unpack(read, entity + 0x88, '<I')[0] & (1 << 8))
        out.append(row)
    return out


def sample_porter(read, base):
    entity = porter(read, base)
    return [round(v, 3) for v in unpack(read, entity + 0xc8, '<3d')]


def run(read, base, kind, seconds=0.0, interval=0.5, clock=time.monotonic, sleep=time.sleep):
    t0 = clock()
    samples = []
    while True:
        row = dict(t=round(clock() - t0, 2))
        try: row['boss'] = sample_boss(read, base, kind)
        except (OSError, ValueError, struct.error) as error: row['boss_error'] = str(error)
        try: row['porter'] = sample_porter(read, base)
        except (OSError, ValueError, struct.error) as error: row['porter_error'] = str(error)
        samples.append(row)
        if clock() - t0 + interval > seconds:
            break
        sleep(interval)
    return dict(kind=kind, samples=samples)


def drift(samples, index=0):
    """The largest distance of any sample's boss place from the first's, and the path length (metres)."""
    places = [s['boss'][index]['at'] for s in samples if s.get('boss') and len(s['boss']) > index and 'at' in s['boss'][index]]
    if not places:
        return None
    first = places[0]
    far = max(math.dist(first, p) for p in places)
    path = sum(math.dist(a, b) for a, b in zip(places, places[1:]))
    return dict(max_from_first=round(far, 3), path=round(path, 3), samples=len(places))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('pid', type=int)
    parser.add_argument('kind', choices=sorted(KINDS))
    parser.add_argument('seconds', nargs='?', type=float, default=0.0)
    parser.add_argument('interval', nargs='?', type=float, default=0.5)
    args = parser.parse_args()
    process = Process(args.pid)
    try:
        result = run(process.read, process.base, args.kind, args.seconds, args.interval)
        result['drift'] = drift(result['samples'])
        print(json.dumps(result))
    finally:
        process.close()


if __name__ == '__main__':
    main()
