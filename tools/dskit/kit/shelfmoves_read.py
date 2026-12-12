#!/usr/bin/env python3
"""Read-only cargo-menu rows and one exact baggage record (build 13300582).

Usage (Windows Python): shelfmoves_read.py PID RECORD_INDEX [--record-only]
Offsets and native row kinds: mod/game_offsets.md, "Cargo-menu sections and feasibility".
No game functions are called. Failed, changed or short reads raise rather than supplying an empty list.
"""
import argparse
import json
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(globals().get('__file__', os.curdir))))   # isolated Windows Python
from groupstate import Process, count, pointer, unpack

MAX_RECORDS = 0x1e98
MAX_ROWS = MAX_RECORDS + 512


def record_state(read, base, index):
    if not 0 <= index < MAX_RECORDS:
        raise ValueError('cargo record index out of bounds')
    manager = pointer(read, base + 0x7bf4968)
    if pointer(read, manager) != base + 0x3dd9338:
        raise ValueError('baggage manager class differs')
    record = manager + 0x20 + index * 0x240
    if pointer(read, record) != base + 0x3dd8f60:
        raise ValueError('baggage record class differs')
    slot = pointer(read, record + 0x90)
    return dict(index=index, handle=pointer(read, record + 0x18),
                item=unpack(read, record + 0xc8, '<I')[0],
                loc=unpack(read, record + 0x21, '<B')[0],
                carrier=unpack(read, record + 0x80, '<B')[0], slot90=slot,
                slot_carrier=unpack(read, slot, '<B')[0] if slot else None,
                slot_type=unpack(read, slot + 1, '<B')[0] if slot else None)


def stored_exactly(tracked, after):
    """The same native record/handle in a private terminal slot, rather than any disappearing item count."""
    return (all(after.get(k) == tracked.get(k) for k in ('index', 'handle', 'item'))
            and bool(tracked.get('handle')) and after.get('loc') == 2
            and after.get('carrier') in (7, 14) and after.get('slot_carrier') in (7, 14)
            and after.get('slot_type') == 0x13)


def snapshot(read, base, index):

    def pinned(address, vtable):
        if pointer(read, address) != base + vtable:
            raise ValueError('native class differs')

    hub = pointer(read, base + 0x7c00128)
    pinned(hub, 0x3e37280)
    menu = pointer(read, hub + 0x1b0)
    pinned(menu, 0x3e74258)
    manager = pointer(read, base + 0x7bf4968)
    record = manager + 0x20 + index * 0x240

    def identity():
        return record_state(read, base, index)

    def header():
        return (unpack(read, menu + 0x20, '<I')[0], unpack(read, menu + 0x28, '<I')[0],
                unpack(read, menu + 0x30, '<B')[0], count(read, menu + 0x9090, MAX_ROWS),
                pointer(read, menu + 0x9098), unpack(read, menu + 0x90d0, '<I')[0])

    before, target = header(), identity()
    mode, filters, phase, n, array, focused = before
    if not n or not array or focused >= n:
        raise ValueError('native baggage list has no readable focus')

    def row(address):
        raw = read(address, 0x48)
        if len(raw) != 0x48:
            raise ValueError('short native menu row')
        kind, flags = raw[:2]
        out = dict(kind=kind, flags=flags, key=raw[4:0x20].hex(),
                   page=struct.unpack_from('<I', raw, 0x20)[0])
        if kind == 2:
            bag = struct.unpack_from('<Q', raw, 0x30)[0]
            out['target'] = bag == record
            if bag == record:
                out['record'] = target
        elif kind in (4, 7):
            out['group'] = raw[0x30]
        return out

    rows = [dict(row(pointer(read, array + 8 * i)), index=i) for i in range(n)]
    # The unflattened list retains cargo hidden behind a collapsed section or page.
    total = count(read, menu + 0x78, MAX_RECORDS)
    items = pointer(read, menu + 0x80)
    all_items = [row(items + i * 0x48) for i in range(total)]
    matches = [r for r in all_items if r.get('target')]
    selected = [r.get('target', False) for r in all_items if r['flags'] & 0x2b == 0x2b]
    action = None
    action_count = count(read, menu + 0x90a0, 128)
    action_index = unpack(read, menu + 0xc904, '<I')[0]
    if action_index < action_count:
        actions = pointer(read, menu + 0x90a8)
        code, disabled = unpack(read, actions + action_index * 8, '<BB')
        action = dict(code=code, disabled=disabled, index=action_index)
    if (before != header() or target != identity()
            or pointer(read, hub + 0x1b0) != menu):
        raise ValueError('native baggage snapshot changed during read')
    return dict(mode=mode, filters=filters, phase=phase, focused=focused,
                target=target, matches=matches, rows=rows, selected=selected, action=action)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('pid', type=int)
    parser.add_argument('index', type=int)
    parser.add_argument('--record-only', action='store_true')
    args = parser.parse_args()
    process = Process(args.pid)
    try:
        decode = record_state if args.record_only else snapshot
        print(json.dumps(decode(process.read, process.base, args.index)))
    finally:
        process.close()


if __name__ == '__main__':
    main()
