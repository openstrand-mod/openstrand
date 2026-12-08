#!/usr/bin/env python3
"""Probe of the delivery rewards top-up (mod/rewards.h: `share_rewards`; `puppet.cargo rewards 0|1`, `reward_add`), one
copy. Usage: probe_rewards.py TAG [--steps a,b] [--dry] | --list
Steps 1 and 2 of the live checklist in mod/README.md, "Delivery rewards and connection levels", on the Episode 3 baseline with share_orders, share_order_units and share_rewards, the porter standing in
the open by Lake Knot. The reads first (`rewards 0`: every facility; `rewards 1`: the porter's likes and grade totals),
then the candidate call alone: the game's "add connection points" routine through `reward_add`, one point on one
facility below its cap, the crash record read right after; then, as its own step, 9999 points at a time (at most
PROBE_REWARDS_ADDS, default 5) until that facility's level changes, with pictures of what the game shows.
The facility is the first row above its floor and at least 2 below its cap (one the save has delivered to), else the
first row below its cap; PROBE_REWARDS_ROW picks another. Thresholds are not printed and which grade total is which
category is unknown: the numbers are recorded as read, the status-screen comparison is the operator's.
Connection points are saved progress of the disposable copy only; the baseline is put back at the end.
Not automated: step 3 (save, reload, read again) and the two-copy steps 4 to 7."""
import os, re
from probekit import Probe, PLAY, OUTDOORS

REWARD = r'^REWARD '
ROW = re.compile(r'REWARD test: (\d+) facility ([0-9a-f]+) points (-?\d+) level (-?\d+) \(floor (-?\d+), cap (-?\d+)\)')
ADDED = re.compile(r'REWARD test: facility ([0-9a-f]+) points (-?\d+) level (-?\d+) \(floor (-?\d+), cap (-?\d+)\): (-?\d+) (added|not added), now points (-?\d+) level (-?\d+)')

def facilities(p, what):
    rec, new = p.command(what, 'puppet.cargo', ['rewards', 0], r'REWARD test: \d+ facilities', capture=REWARD, settle=2, stop=True,
                         judge=lambda t: 'unexpected' if re.search(r'REWARD test: 0 facilities', t) else 'ok', expected='REWARD test: <n> facilities, n > 0, one row each')
    rows = [dict(zip(('row', 'hash', 'points', 'level', 'floor', 'cap'), (int(g[0]), g[1], *map(int, g[2:])))) for g in ROW.findall(new)]
    rec['facilities'] = rows; p.flush(); return rows
def pick(rows):
    if os.environ.get('PROBE_REWARDS_ROW'): return next((r for r in rows if r['row'] == int(os.environ['PROBE_REWARDS_ROW'])), None)
    return next((r for r in rows if r['points'] > r['floor'] and r['points'] + 2 <= r['cap']), None) or next((r for r in rows if r['points'] < r['cap']), None)

def arming(p):
    p.from_start('the arming line', REWARD, expect=r'REWARD sharing on: add armed', bad=r'REWARD sharing on: add off|REWARD add unavailable', stop=True)
def read(p):
    p.state = {'rows': facilities(p, 'every facility: points, level, floor, cap')}
    p.command("the porter's likes and grade totals", 'puppet.cargo', ['rewards', 1], r'REWARD test: porter ', bad=r'REWARD test: porter unreadable', capture=REWARD, stop=True,
              expected='REWARD test: porter readable likes <a> online <b> experience <five numbers> level <five numbers>')
    p.shot('before')
def add_one(p):
    p.ride('goto', *OUTDOORS)
    st = getattr(p, 'state', {}); rows = st['rows'] if 'rows' in st else facilities(p, 'every facility before the call')
    f = {'row': '<row>', 'hash': '<hash>', 'points': 0, 'level': 0} if p.dry else pick(rows)
    if not f: return p.skip('one point', 'no facility below its cap (or PROBE_REWARDS_ROW names no row)')
    code = '<row*10000+1>' if p.dry else f['row'] * 10000 + 1
    rec, new = p.command(f"one connection point for row {f['row']} (facility {f['hash']})", 'puppet.cargo', ['reward_add', code], r'REWARD test: facility [0-9a-f]+ .*: 1 added, now points ',
                         bad=r'not added|REWARD test: add refused|REWARD test unavailable', capture=REWARD, kind='native', settle=3, facility=f,
                         judge=lambda t: 'ok' if (m := ADDED.search(t)) and int(m.group(8)) == int(m.group(2)) + 1 else 'unexpected',
                         expected='REWARD test: facility <hash> points <p> level <l> (floor f, cap c): 1 added, now points <p+1> level <l>')
    p.sleep(5); p.shot('after-one')
    after = facilities(p, 'every facility after the call')
    if not p.dry:
        now = next((r for r in after if r['hash'] == f['hash']), None)
        others = [r for r in after for o in rows if o['hash'] == r['hash'] and o['hash'] != f['hash'] and (o['points'], o['level']) != (r['points'], r['level'])]
        p.record('only that facility changed, by one point', None, [], 'ok' if now and now['points'] == f['points'] + 1 and not others else 'unexpected', stop=True, before=f, after=now, others_changed=others)
        p.state = dict(p.state if hasattr(p, 'state') else {}, rows=after, row=f['row'])
def level_up(p):
    st = getattr(p, 'state', {}); rows = st['rows'] if 'rows' in st else facilities(p, 'every facility before the adds')
    if p.dry: f = {'row': '<row>', 'hash': '<hash>', 'points': 0, 'level': 0, 'cap': 1}
    else:
        want = getattr(p, 'state', {}).get('row')
        f = next((r for r in rows if r['row'] == want), None) if want is not None else pick(rows)
        if not f or f['points'] >= f['cap']: return p.skip('adds until the level changes', 'no facility below its cap')
    level = f['level']
    for i in range(int(os.environ.get('PROBE_REWARDS_ADDS', '5'))):
        code = '<row*10000+9999>' if p.dry else f['row'] * 10000 + 9999
        rec, new = p.command(f"up to 9999 points for row {f['row']} (add {i + 1})", 'puppet.cargo', ['reward_add', code], r'REWARD test: facility [0-9a-f]+ .*: \d+ added, now points ',
                             bad=r'not added|REWARD test: add refused|REWARD test unavailable', capture=r'^(REWARD |NOTICE )', kind='native', settle=3)
        p.sleep(2); p.shot(f'add{i + 1}')
        m = ADDED.search(new)
        if p.dry or not m: break
        if int(m.group(9)) != level:
            p.sleep(4); p.shot('level-up')
            p.record('the level changed', None, [], 'ok', stop=False, level=[level, int(m.group(9))], points=[f['points'], int(m.group(8))], adds=i + 1); break
        if int(m.group(8)) >= f['cap']:
            p.record('the cap was reached without a level change', None, [], 'unexpected', stop=False, points=int(m.group(8)), cap=f['cap']); break
    facilities(p, 'every facility after the adds')
    p.command("the porter's likes and grade totals after the adds", 'puppet.cargo', ['rewards', 1], r'REWARD test: porter ', capture=REWARD)

STEPS = [
    ('arming', 'read-only', 'expect `REWARD sharing on: add armed`', arming),
    ('read', 'read-only', '`rewards 0` (n facilities, n > 0) and `rewards 1` (porter readable ...), a picture (checklist 1)', read),
    ('add_one', 'native', 'in the open: `reward_add <row*10000+1>` once: `1 added, now points p+1`; `rewards 0` again (checklist 2)', add_one),
    ('level_up', 'native', '`reward_add <row*10000+9999>` until the level changes (at most 5), pictures (checklist 2, second half)', level_up),
]
PROBE = Probe('rewards', __doc__, STEPS, 'ep3-28h', dict(PLAY, share_orders=True, share_order_units=True, share_rewards=True))
if __name__ == '__main__': raise SystemExit(PROBE.main())
