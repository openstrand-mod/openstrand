#!/usr/bin/env python3
"""Read-only cuff order-hide state of a running game (build 13300582).

Usage (Windows Python): orderhide_read.py PID [--mission HEX] [--all-orders]

Prints one JSON document:
  orders:  the static order table (mission system +0x108) every entry with a native mission id, its state,
           result, flags, the hidden bit (flags bit 19), display number and category. The table layout and the
           resource read are reused from ordertimers_read.py (mod/orders.h, mod/gamelayout.h).
  hideable: the orders the cuff may hide as mod::orderhide::readLocals sees them: under way (state Progress 4) and
           not a main order (category 0 or unknown). Each is the observed display/category key the acceptance smoke
           logs before it touches the order.
  capture: the smoke's small read-only capture: the target order, or the exact reason none can be used (the order
           table is unreadable, no hideable order is under way, or the requested id is absent/not hideable). With no
           live cuff hide/show menu binding established, this is the read-only evidence a run leaves behind.

Hidden bit: mod/orderhide.h HiddenBit=1u<<19; order record flags at +0x30 (mod/orders.h). Read-only: OpenProcess
with PROCESS_VM_READ|PROCESS_QUERY_INFORMATION, no write of any kind. The decoders take a reader so their failure
cases can be tested without Windows.
"""
import argparse
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from groupstate import Process
import ordertimers_read as order_table

HIDDEN_BIT = 1 << 19      # mod::orderhide::HiddenBit
PROGRESS = 4              # mod::orders::Progress
MAIN_CATEGORY = 0         # mod::orders::story(): category 0 is a main order (hidden getter's bit does not follow it)
RESOURCE_DISPLAY, RESOURCE_CATEGORY = order_table.RESOURCE_DISPLAY, order_table.RESOURCE_CATEGORY


def hidden(row):
    """The order's hidden bit: mod::orderhide::readLocals reads the record flags at +0x30 and tests bit 19."""
    return bool(int(row.get('flags') or 0) & HIDDEN_BIT)


def hideable(row):
    """mod::orderhide::readLocals: under way and a category the reader knows that is not a main order.

    A row whose category could not be read is not used (the same `d == details.end()` refusal), never guessed."""
    return row.get('state') == PROGRESS and row.get('category') not in (None, MAIN_CATEGORY)


def observed(row):
    """The exact display/category key of one order, as the smoke logs it before and after a change."""
    return dict(id=row['id'], id_hex=row['id_hex'], display=row.get('display'), category=row.get('category'),
                state=row.get('state'), state_name=row.get('state_name'), result=row.get('result'),
                flags=row.get('flags'), hidden=hidden(row), hideable=hideable(row))


def hideable_rows(orders):
    """Every hideable order of an ordertimers_read.read_orders document, in native id order."""
    return sorted((row for row in (orders.get('entries') or {}).values() if hideable(row)), key=lambda row: row['id'])


def select(orders, mission=None):
    """The target order: MISSION when given (only if hideable), else the first hideable order by id. None otherwise."""
    if mission is not None:
        row = (orders.get('entries') or {}).get(format(int(mission), 'X'))
        return row if row is not None and hideable(row) else None
    rows = hideable_rows(orders)
    return rows[0] if rows else None


def capture(orders, mission=None):
    """The exact target or the exact missing proof, from a read_orders document (never a guessed row)."""
    out = dict(ok=False, kind='', why='', target=None, hideable=[])
    if not orders.get('ok'):
        out.update(kind='order_table_unreadable',
                   why='the game\'s static order table is not readable: ' + (orders.get('why') or 'unknown'))
        return out
    rows = hideable_rows(orders)
    out['hideable'] = [observed(row) for row in rows]
    target = select(orders, mission)
    if target is not None:
        out.update(ok=True, kind='hideable_order', target=observed(target))
        return out
    if mission is not None:
        row = (orders.get('entries') or {}).get(format(int(mission), 'X'))
        if row is None:
            out.update(kind='target_absent',
                       why=f'native order {int(mission):#x} is not in the order table')
        else:
            out.update(kind='target_not_hideable',
                       why=(f'native order {int(mission):#x} is {row.get("state_name")} (state {row.get("state")}, '
                            f'category {row.get("category")}); it must be under way (state 4) and not a main order '
                            f'(category 0)'))
        return out
    out.update(kind='no_hideable_order',
               why='no order under way here has a category the cuff may hide (every Progress order read is a main order '
                   'or its category is unknown)')
    return out


def read_orders(read, base, mission=None, all_orders=False):
    """The static order table through ordertimers_read's decoder, plus the capture.

    By default the document keeps only the requested order and the hideable orders (the rows a capture needs), so a
    poll of a running game stays small; all_orders keeps every record with a native id (the debug view)."""
    complete = order_table.read_orders(read, base, None, all_orders=True)
    orders = complete
    if complete.get('ok') and not all_orders:
        entries = complete.get('entries') or {}
        keep = {row['id_hex'] for row in entries.values() if hideable(row)}
        if mission is not None and format(int(mission), 'X') in entries:
            keep.add(format(int(mission), 'X'))
        orders = dict(complete, entries={key: entries[key] for key in keep})
    return dict(format=1, base=hex(base), hidden_bit=HIDDEN_BIT, orders=orders,
                capture=capture(orders, mission), observed=observed_of(orders, mission))


def observed_of(orders, mission=None):
    """The target's display/category key, or None: what the smoke records before it writes anything."""
    target = select(orders, mission)
    return observed(target) if target is not None else None


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('pid', type=int)
    parser.add_argument('--mission', help='the native order id to select (hex, e.g. 372D7)')
    parser.add_argument('--all-orders', action='store_true',
                        help='keep every order record with a native id (the default keeps the target and hideable rows)')
    args = parser.parse_args(argv)
    mission = int(args.mission, 16) if args.mission else None
    process = Process(args.pid)
    try:
        document = read_orders(process.read, process.base, mission, args.all_orders)
        document.update(pid=args.pid)
        print(json.dumps(document))
    finally:
        process.close()


if __name__ == '__main__':
    main()
