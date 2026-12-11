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
  units:   with --mission, the unit delivery table rows of that order (its cases): unit, state and the number of rows
           the game holds (the "at least two cases" a shared story order needs).
  cargo:   with --mission, the cargo manager's records of that order: unit, delivery point, kind, live and position
           (bounded: the first 2048 records, the same bound missions.py uses).

Offsets: mod/ordertimers.h (timer manager, timer fields and the two vtables), mod/orders.h / mod/gamelayout.h
(DSMissionSystem slot, the 0xa0-byte order records, the 0x38-byte unit rows) and mod/cargo.h / game_offsets.md
(the cargo manager and its 0x240-byte records). Read-only: OpenProcess with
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
# mod/orders.h readUnits and missions.py: the unit table at DSMissionSystem+0x18: row pointers at +8, the capacity
# (i32) at +0x14, 0x38-byte rows (hash u32 @0, key u64 @8, state u16 @0x18). The key's low part is the mission and
# bits 48..53 the unit, the same split the mod uses. This is the game's case roster for an order.
UNITS, UNIT_ROWS, UNIT_CAPACITY = 0x18, 0x08, 0x14
UNIT_ROW, UNIT_HASH, UNIT_KEY, UNIT_STATE = 0x38, 0x00, 0x08, 0x18
UNIT_LIMIT = 65536
MISSION_MASK = 0xffc0ffffffffffff
UNIT_STATES = {1: 'NotDelivered', 2: 'Delivered'}
# mod/cargo.h and game_offsets.md: DSBaggage2Manager = *(image+0x7bf4968), i32 record count at +0x46d330, the record
# pointers at +0x46d338, records 0x240 bytes (mission u64 @0xb0, unit u8 @0xdc, delivery point i32 @0xa0, kind u8 @0x20,
# live u8 @0x21, flags u32 @0x204, position 3 doubles @0x38). bounded to the record count missions.py also reads.
CARGO_MANAGER = 0x7bf4968
CARGO_COUNT, CARGO_ARRAY = 0x46d330, 0x46d338
CARGO_RECORD = 0x240
CARGO_MISSION, CARGO_UNIT, CARGO_POINT = 0xb0, 0xdc, 0xa0
CARGO_KIND, CARGO_LIVE, CARGO_FLAGS, CARGO_POS = 0x20, 0x21, 0x204, 0x38
CARGO_LIMIT = 2048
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


def read_units(read, base, mission=None):
    """The mission system's unit delivery table for MISSION (or every row with mission=None): the game's case roster.

    The rows are the game's story units (mod/orders.h Unit): a unit whose state is not Delivered is one the order still
    expects, so two or more rows are the "at least two cases" a shared story order needs. A missing table is not an
    error (an order with no units), an unreadable one is reported by `ok=False` and `why`."""
    out = dict(ok=False, why='', capacity=0, rows=0, unreadable=0, entries=[])
    try:
        system = pointer(read, base + MISSION_SYSTEM)
    except (OSError, ValueError, struct.error):
        system = 0
    if not system:
        out['why'] = 'no mission system'
        return out
    try:
        table = pointer(read, system + UNITS)
        if not table:
            out['ok'] = True
            return out
        rows = pointer(read, table + UNIT_ROWS)
        capacity = unpack(read, table + UNIT_CAPACITY, '<I')[0]
    except (OSError, ValueError, struct.error):
        out['why'] = 'unit table unreadable'
        return out
    if not capacity:
        out['ok'] = True
        return out
    if capacity > UNIT_LIMIT:
        out['why'] = f'invalid unit table capacity {capacity}'
        return out
    if not rows:
        out['why'] = 'unit table unreadable'
        return out
    try:
        blob = read(rows, capacity * UNIT_ROW)
    except (OSError, ValueError, struct.error):
        out['why'] = 'unit table unreadable'
        return out
    if len(blob) != capacity * UNIT_ROW:
        out['why'] = 'unit table unreadable'
        return out
    out['ok'], out['capacity'] = True, capacity
    for i in range(capacity):
        at = i * UNIT_ROW
        if struct.unpack_from('<I', blob, at + UNIT_HASH)[0] == 0:
            continue
        key = struct.unpack_from('<Q', blob, at + UNIT_KEY)[0]
        mid = key & MISSION_MASK
        if mission is not None and mid != int(mission):
            continue
        state = struct.unpack_from('<H', blob, at + UNIT_STATE)[0]
        out['entries'].append(dict(mission=mid, unit=(key >> 48) & 0x3f, state=state,
                                   state_name=UNIT_STATES.get(state, str(state))))
    out['rows'] = len(out['entries'])
    return out


def read_cargo(read, base, mission=None):
    """The cargo manager's records of MISSION (or every mission record with mission=None), read-only and bounded.

    An order's cargo record carries the mission (+0xb0) and its unit (+0xdc); the delivery point (+0xa0) is the point
    the case belongs to. `count` is the manager's record count, `read` how many records this call looked at. A record
    that vanishes between the pointer read and the record read is counted in `unreadable`, never guessed."""
    out = dict(ok=False, why='', count=0, read=0, unreadable=0, truncated=False, entries=[])
    try:
        manager = pointer(read, base + CARGO_MANAGER)
    except (OSError, ValueError, struct.error):
        manager = 0
    if not manager:
        out['why'] = 'no cargo manager'
        return out
    try:
        count = unpack(read, manager + CARGO_COUNT, '<i')[0]
        array = pointer(read, manager + CARGO_ARRAY)
    except (OSError, ValueError, struct.error):
        out['why'] = 'cargo manager unreadable'
        return out
    if not 0 <= count <= CARGO_LIMIT * 1024:
        out['why'] = f'invalid cargo record count {count}'
        return out
    if count and not array:
        out['why'] = 'cargo record array unreadable'
        return out
    out['ok'], out['count'] = True, count
    limit = min(count, CARGO_LIMIT)
    out['read'], out['truncated'] = limit, limit != count
    for i in range(limit):
        try:
            record = pointer(read, array + 8 * i)
        except (OSError, ValueError, struct.error):
            out['unreadable'] += 1
            continue
        if not record:
            continue
        try:
            raw = read(record, CARGO_RECORD)
        except (OSError, ValueError, struct.error):
            out['unreadable'] += 1
            continue
        if len(raw) != CARGO_RECORD:
            out['unreadable'] += 1
            continue
        mid = struct.unpack_from('<Q', raw, CARGO_MISSION)[0]
        if not mid or (mission is not None and mid != int(mission)):
            continue
        try:
            at = list(struct.unpack_from('<3d', raw, CARGO_POS))
        except struct.error:
            at = None
        out['entries'].append(dict(mission=mid, unit=raw[CARGO_UNIT], point=struct.unpack_from('<i', raw, CARGO_POINT)[0],
                                   kind=raw[CARGO_KIND], live=bool(raw[CARGO_LIVE] & 1),
                                   flags=struct.unpack_from('<I', raw, CARGO_FLAGS)[0], at=at))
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
        if mission is not None:
            payload['units'] = read_units(process.read, process.base, mission)
            payload['cargo'] = read_cargo(process.read, process.base, mission)
        print(json.dumps(payload))
    finally:
        process.close()


if __name__ == '__main__':
    main()
