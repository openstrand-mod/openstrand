#!/usr/bin/env python3
"""Probe of the shared order load's cargo creator (mod/orderload.h: `share_order_load`; `puppet.cargo loadinfo|loadsave|
loadmake|unitlose`), one copy. Usage: probe_orderload.py TAG [--steps a,b] [--dry] | --list
Part A (steps 1 to 3) of the live checklist of the order load, on the Episode 3 baseline with order
0x372d7 (226007, no. 445, Lake Knot to the Engineer), which the mod's `order` command starts by request (as
share_smoke.py does). The one call that has never run is the game's cargo creator behind `loadmake`: it is sent once,
alone, after the facts it needs were read (`loadinfo`) and only for a case that lies in the world (location 1: the
checklist names `unitlose` on a carried case as a hang suspect, so the probe stops instead).
What the records' kind, name and life values are, and whether the order stays under way with no cargo, is unknown:
recorded as read. Not automated: step 4 (the made case handed in at the Engineer's terminal: it needs the order taken
at the real terminal and a case put down with the cargo menu, for which the kit has no recipe) and part B (two copies)."""
import re
from probekit import Probe, PLAY, FLOAT

M = 226007                                      # 0x372d7
INFO = r'^(ORDERLOAD |ORDER )'
ROW = re.compile(rf'ORDERLOAD info record (\d+) handle 0x([0-9a-f]+) unit (\d+) location (\d+) kind (\d+) type (\d+) name 0x([0-9a-f]+) item 0x([0-9a-f]+) flags 0x([0-9a-f]+) 0x([0-9a-f]+) life ({FLOAT}|\S+) ({FLOAT}|\S+) listed (\d) at (\S+)')
KEYS = ('record', 'handle', 'unit', 'location', 'kind', 'type', 'name', 'item', 'flags', 'flags2', 'life0', 'life1', 'listed', 'at')

def rows(rec): return [dict(zip(KEYS, m.groups())) for l in rec['lines'] for m in [ROW.search(l)] if m]
def info(p, what, judge=None, stop=None, expected=None):
    rec, _ = p.command(what, 'puppet.cargo', ['loadinfo', M], r'ORDERLOAD info order 372d7: ', capture=INFO, settle=1.5, stop=stop, judge=judge, expected=expected)
    rec['records'] = rows(rec); p.flush(); return rec

def before(p):
    info(p, 'loadinfo before the order is started', expected='ORDERLOAD info order 372d7: <n> cargo record(s), state <s>, order flags <f> (recorded)')
def order(p):
    p.command('start order 372d7 by request', 'puppet.cargo', ['order', M], r'ORDER test: request 1 id 372d7 accepted', bad=r'ORDER test: request 1 id 372d7 refused|ORDER test unavailable', capture=INFO, kind='native')
    p.sleep(5)
    def facts(text):
        got = [m.groups() for m in ROW.finditer(text)]
        return 'ok' if got and all(g[5] == '2' and int(g[7], 16) != 0 for g in got) and re.search(r'ORDERLOAD info order 372d7: [1-9]\d* cargo record', text) else 'unexpected'
    rec = info(p, 'loadinfo of the started order', judge=facts, stop=True,
               expected='4 records: handle 0x<unit>0000000372d7, type 2, item != 0, listed 1, location 1; order state 4, flags with 0x4 (kind, name == item, life: recorded)')
    p.state = {'first': {r['unit']: r for r in rec['records']}}
def make(p):
    first = getattr(p, 'state', {}).get('first')
    if not p.dry:
        if first is None:
            rec = info(p, 'loadinfo (the order was started by an earlier step or run)'); first = {r['unit']: r for r in rec['records']}
        if '1' not in first: return p.skip('the creator alone', 'no cargo record of unit 1 of 372d7: run the order step first')
        if first['1']['location'] != '1':
            return p.record('unit 1 lies in the world', None, [], 'unexpected', stop=True, location=first['1']['location'],
                            note='unit 1 is not location 1 (in the world): unitlose on a carried case is the hang suspect of 2026-11-12, nothing sent')
    p.command('remember the case of unit 1', 'puppet.cargo', ['loadsave', M * 100 + 1], r'ORDERLOAD test: case remembered', bad=r'ORDERLOAD test: no such case', capture=INFO, stop=True)
    p.command('remove the cargo of unit 1', 'puppet.cargo', ['unitlose', M * 10 + 1], r'ORDER test: cargo of unit 1 of 372d7 removed \(1\)', bad=r'ORDER test: cargo of unit 1 of 372d7 removed \((?!1\))', capture=INFO, kind='native')
    p.sleep(3)
    info(p, 'loadinfo with unit 1 gone', judge=lambda t: 'unexpected' if re.search(r'ORDERLOAD info record \d+ handle 0x\w+ unit 1 ', t) else 'ok', stop=True, expected='no record of unit 1')
    p.shot('before-make')
    p.command("the game's cargo creator (loadmake 0)", 'puppet.cargo', ['loadmake', 0], r"ORDERLOAD test: unit 1 of 372d7 asked of the game's creator",
              bad=r'ORDERLOAD test: unit 1 of 372d7 refused|ORDERLOAD test: nothing remembered|ORDERLOAD unavailable', capture=INFO, kind='native', settle=3)
    p.sleep(3)
    rec = info(p, 'loadinfo with the made case', judge=lambda t: 'ok' if re.search(r'ORDERLOAD info record \d+ handle 0x\w+ unit 1 ', t) else 'unexpected', stop=True,
               expected='unit 1 is back, 2 m behind the porter, listed 1, same handle, name, item, type, flags and life as before')
    made = next((r for r in rec['records'] if r['unit'] == '1'), None)
    if made and first:
        rec['same_as_original'] = {k: made[k] == first['1'][k] for k in ('handle', 'name', 'item', 'type', 'flags', 'flags2', 'life0', 'life1', 'listed')}; p.flush()
    p.shot('after-make')
    p.command('loadmake again while the unit exists (the game must refuse)', 'puppet.cargo', ['loadmake', 0], r'ORDERLOAD test: unit 1 of 372d7 refused by the game',
              bad=r"ORDERLOAD test: unit 1 of 372d7 asked of the game's creator|ORDERLOAD test: nothing remembered", capture=INFO, kind='native', settle=3)
    info(p, 'loadinfo after the refused second make', judge=lambda t: 'ok' if len(re.findall(r'ORDERLOAD info record \d+ handle 0x\w+ unit 1 ', t)) == 1 else 'unexpected', stop=True, expected='still one record of unit 1')
def empty(p):
    rec = info(p, 'loadinfo before the units are removed')
    if not p.dry:
        carried = [r['unit'] for r in rec['records'] if r['location'] != '1']
        if carried: return p.record('every case lies in the world', None, [], 'unexpected', stop=True, units_not_in_the_world=carried, note='nothing removed (unitlose on a carried case is the hang suspect)')
    for n in range(4):
        p.command(f'remove the cargo of unit {n}', 'puppet.cargo', ['unitlose', M * 10 + n], rf'ORDER test: cargo of unit {n} of 372d7 removed', capture=INFO, kind='native'); p.sleep(3)
    p.sleep(30)
    info(p, 'loadinfo 30 s after all four units lost their cargo', expected='0 cargo records; the order state is unknown (recorded)')
    reader = p.reader('missions.py', 'all')
    if not p.dry:
        p.record('the order and its unit rows read from the process (missions.py)', 'missions.py PID all',
                 [l for l in reader.splitlines() if re.search(r' id 372d7 |mission 372d7 ', l)][:20], 'ok' if ' id 372d7 ' in reader else 'no line')

STEPS = [
    ('before', 'read-only', '`loadinfo 226007` before anything: the reader itself', before),
    ('order', 'native', '`order 226007` (the request share_smoke uses), 5 s, `loadinfo`: 4 records, type 2, item != 0 (checklist A1)', order),
    ('make', 'native', '`loadsave 22600701`, `unitlose 2260071`, `loadmake 0` once: the creator; `loadinfo`; `loadmake 0` again must be refused (A2)', make),
    ('empty', 'native', '`unitlose 2260070..3`, 30 s, `loadinfo`: does the order stay under way without cargo (A3, unknown)', empty),
]
PROBE = Probe('orderload', __doc__, STEPS, 'ep3-28h', dict(PLAY, share_orders=True))
if __name__ == '__main__': raise SystemExit(PROBE.main())
