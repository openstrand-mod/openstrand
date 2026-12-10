#!/usr/bin/env python3
"""Read-only mission event timers and order states of a running game (build 13300582).

Usage (Windows Python): ordertimers_read.py PID [--mission HEX] [--all-orders]

Prints one JSON document:
  timers:  the game's DSMissionEventTimer manager (mission system +0x50): the entry count, the number of
           entries whose vtable is not one of this build's two timer classes, and every readable timer with
           its id, mission, state, limit, elapsed, asked-for change and display method.
  orders:  the static order table (mission system +0x108): every entry with a native mission id, its state,
           result, flags, display number and category; --mission keeps just that id (the smoke's use),
           --all-orders keeps every entry (otherwise only the requested id is printed).

Offsets: mod/ordertimers.h (timer manager, timer fields and the two vtables) and mod/orders.h /
mod/gamelayout.h (DSMissionSystem slot, the 0xa0-byte order records). Read-only: OpenProcess with
PROCESS_VM_READ|PROCESS_QUERY_INFORMATION; no write is ever made. The decoders take a reader so their
failure cases can be tested without Windows.
"""
import argparse
import json
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from groupstate import Process, count, pointer, unpack

# mod/gamelayout.h DSMissionSystem::Slot; mod/ordertimers.h Timers, TimersCount, TimersList.
MISSION_SYSTEM = 0x7c0aff8
TIMERS = 0x50
TIMERS_COUNT, TIMERS_LIST = 0x00, 0x08
# mod/ordertimers.h TRes, TId, TState, TMission, TLimit, TElapsed, TAsk, ResDisplay.
T_RES, T_ID, T_STATE, T_MISSION, T_LIMIT, T_ELAPSED, T_ASK = 0x10, 0x1c, 0x20, 0x28, 0x30, 0x38, 0x58
RES_DISPLAY = 0x24
# mod/ordertimers.h Vtable, VtableMode1: image-relative.
VTABLES = {0x3eb8520: 'normal', 0x3eb85b0: 'control-mode-1'}
# mod/ordertimers.h State: Idle=-1, Running=0, Paused=1, StandBy=2, Ended=3.
TIMER_STATES = {-1: 'Idle', 0: 'Running', 1: 'Paused', 2: 'StandBy', 3: 'Ended'}
# mod/orders.h RecordBytes/TableMax and the record fields; mod/gamelayout.h DSMissionSystem.
ORDERS_TABLE, ORDER_RECORD, TABLE_MAX = 0x108, 0xa0, 8192
ORDER_RESOURCE, ORDER_RESULT, ORDER_STATE, ORDER_FLAGS, ORDER_ID = 0x00, 0x2a, 0x2c, 0x30, 0x38
RESOURCE_DISPLAY, RESOURCE_CATEGORY = 0x40, 0x46
ORDER_STATES = {1: 'Available', 2: 'Ready', 4: 'Progress', 8: 'Failed', 16: 'Success', 32: 'Cancel',
                64: 'NotAvailable', 128: 'Returned', 256: 'Used', 512: 'Missing', 1024: 'Consign',
                2048: 'CompleteAutomation'}
MAX_TIMERS = 512
MOST_MISSION = (1 << 32) - 1
MOST_ID = (1 << 20) - 1


def pointer_like(value):
    """mod::ordertimers::pointerLike for the optional pointers (ask, resource)."""
    return 0x10000 <= int(value) < 0x800000000000


def timer_wire_key(mission, timer_id):
    """mod::ordertimers::keyOf: mission << 20 | id, or 0 when the server cannot carry it."""
    if not (0 <= timer_id <= MOST_ID) or not (0 <= mission <= MOST_MISSION):
        return 0
    return (int(mission) << 20) | int(timer_id)


def read_timers(read, base):
    """The timer manager of a process: ok, why, count, unsupported, unreadable and the timer rows."""
    out = dict(ok=False, why='', mission_system='0x0', manager='0x0', count=0, unsupported=0, unreadable=0, timers=[])
    try:
        system = pointer(read, base + MISSION_SYSTEM)
    except (OSError, ValueError, struct.error):
        system = 0
    if not system:
        out['why'] = 'no mission system'
        return out
    out['mission_system'] = hex(system)
    try:
        manager = pointer(read, system + TIMERS)
    except (OSError, ValueError, struct.error):
        manager = 0
    if not manager:
        out['why'] = 'no timer manager'
        return out
    out['manager'] = hex(manager)
    try:
        n = count(read, manager + TIMERS_COUNT, MAX_TIMERS)
        rows = pointer(read, manager + TIMERS_LIST)
    except (OSError, ValueError, struct.error):
        out['why'] = 'timer list unreadable'
        return out
    if n and not rows:
        out['why'] = 'timer list unreadable'
        return out
    out['ok'], out['count'] = True, n
    for i in range(n):
        try:
            address = pointer(read, rows + 8 * i)
        except (OSError, ValueError, struct.error):
            out['unreadable'] += 1
            continue
        if not address:
            continue
        try:
            vtable = pointer(read, address)
        except (OSError, ValueError, struct.error):
            out['unreadable'] += 1
            continue
        vtable_rva = vtable - base if vtable >= base else vtable
        row = dict(address=hex(address), vtable=hex(vtable_rva), kind=VTABLES.get(vtable_rva),
                   supported=vtable_rva in VTABLES)
        if not row['supported']:
            out['unsupported'] += 1
        try:
            row['id'] = unpack(read, address + T_ID, '<i')[0]
            row['state'] = unpack(read, address + T_STATE, '<i')[0]
            row['mission'] = unpack(read, address + T_MISSION, '<Q')[0]
            row['limit'] = unpack(read, address + T_LIMIT, '<f')[0]
            row['elapsed'] = unpack(read, address + T_ELAPSED, '<d')[0]
            row['state_name'] = TIMER_STATES.get(row['state'], str(row['state']))
            row['wire_key'] = timer_wire_key(row['mission'], row['id'])
            ask = pointer(read, address + T_ASK)
            row['ask'] = unpack(read, ask, '<B')[0] if pointer_like(ask) else 0
            resource = pointer(read, address + T_RES)
            display = unpack(read, resource + RES_DISPLAY, '<B')[0] if pointer_like(resource) else 0
            row['display'] = display if display <= 2 else 0   # mod::ordertimers::read clamps an unknown display to 0
        except (OSError, ValueError, struct.error):
            out['unreadable'] += 1
            row['unreadable'] = True
        out['timers'].append(row)
    return out


def read_orders(read, base, missions=None, all_orders=False):
    """The static order table: ok, why, total, entries {HEX: {id,state,result,flags,display,category}}.

    MISSIONS: the native ids to keep (None keeps none unless ALL_ORDERS). A record whose id is 0 is empty."""
    out = dict(ok=False, why='', total=0, entries={})
    try:
        system = pointer(read, base + MISSION_SYSTEM)
    except (OSError, ValueError, struct.error):
        system = 0
    if not system:
        out['why'] = 'no mission system'
        return out
    try:
        array = pointer(read, system + ORDERS_TABLE)
        n = count(read, array, TABLE_MAX)
        data = pointer(read, array + 8)
    except (OSError, ValueError, struct.error):
        out['why'] = 'order table unreadable'
        return out
    if n and not data:
        out['why'] = 'order table unreadable'
        return out
    out['ok'], out['total'] = True, n
    if not n:
        return out
    try:
        blob = read(data, n * ORDER_RECORD)
    except (OSError, ValueError, struct.error):
        out['ok'], out['why'] = False, 'order records unreadable'
        return out
    if len(blob) != n * ORDER_RECORD:
        out['ok'], out['why'] = False, 'order records unreadable'
        return out
    wanted = set(missions or ())
    for i in range(n):
        at = i * ORDER_RECORD
        mission = struct.unpack_from('<Q', blob, at + ORDER_ID)[0]
        if not mission:
            continue
        if not all_orders and mission not in wanted:
            continue
        row = dict(id=mission, id_hex=format(mission, 'X'),
                   state=struct.unpack_from('<H', blob, at + ORDER_STATE)[0],
                   result=blob[at + ORDER_RESULT],
                   flags=struct.unpack_from('<I', blob, at + ORDER_FLAGS)[0],
                   display=None, category=None)
        row['state_name'] = ORDER_STATES.get(row['state'], str(row['state']))
        resource = struct.unpack_from('<Q', blob, at + ORDER_RESOURCE)[0]
        if resource:
            try:
                row['display'] = unpack(read, resource + RESOURCE_DISPLAY, '<I')[0]
                row['category'] = unpack(read, resource + RESOURCE_CATEGORY, '<B')[0]
            except (OSError, ValueError, struct.error):
                pass
        out['entries'][row['id_hex']] = row
    return out


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('pid', type=int)
    parser.add_argument('--mission', help='also read this native order id (hex, e.g. 10E)')
    parser.add_argument('--all-orders', action='store_true', help='print every order record with a native id')
    args = parser.parse_args(argv)
    mission = int(args.mission, 16) if args.mission else None
    process = Process(args.pid)
    try:
        payload = dict(format=1, pid=args.pid, base=hex(process.base))
        payload['timers'] = read_timers(process.read, process.base)
        payload['orders'] = read_orders(process.read, process.base, [mission] if mission is not None else None,
                                        args.all_orders)
        print(json.dumps(payload))
    finally:
        process.close()


if __name__ == '__main__':
    main()
