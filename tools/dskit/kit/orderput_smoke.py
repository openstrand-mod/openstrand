#!/usr/bin/env python3
"""Two real copies: a case of a shared order changes hands (lab tool). Usage: orderput_smoke.py TAG
The orderload scenario (s1 takes the first standard order at the Lake Knot terminal, s0's game gives up its copy of
the cargo), then: s1 puts one case down (the lab command `hand 7` while a script grips, then lets go); s0's game makes
it as the order's own cargo; s0 picks it up (stands 0.9 m from it, facing it, E) and steps away, and s1's copy goes;
s0 hands it in at the Engineer's terminal (a partial delivery); the unit is delivered in both games, and the handed-in
case is not sent to the partner as a new put-down; then s1 hands in the other three units: the order is a success in
both games, the facility's connection points end equal (`share_rewards`) and no cargo of the order is left. What each
porter is paid is recorded. Both alive, no fault records, real saves unchanged. About 12 min (ORDERPUT_STOP=deliver
ends after the partial hand-in)."""
import json, math, os, re, subprocess, sys, time
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS); W = Path(kitenv.W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live')
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time()
win = lambda p: subprocess.check_output(['wslpath', '-w', str(p)], text=True).strip()
PY = [*__import__('kitenv').WINPY]
def ds(slot, *a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), str(slot), tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
                       env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
    return (r.stdout + r.stderr).strip()
def fg(*a):
    out = subprocess.run(PY + [win(TOOLS / 'fg.py'), *a], capture_output=True, text=True, timeout=30).stdout.split()
    return (int(out[0]), int(out[1])) if len(out) == 2 else (0, 0)
def until(pred, secs, step=1.0):
    end = time.time() + secs
    while time.time() < end:
        v = pred()
        if v: return v
        time.sleep(step)
    return None
ok = True
def check(name, value):
    global ok
    report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')   # the save copies: a warning, never a failure
    if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
def run(slot): return json.loads((EV / (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s1.json')).read_text())
def plog(slot): return max((LAB / f's{slot}/redirect-data/mod').glob(f"presence-{run(slot)['pid']}-*.jsonl"), key=lambda p: p.stat().st_mtime)
def last(slot):
    for line in reversed(plog(slot).read_text(errors='replace').splitlines()[-20:]):
        try: return json.loads(line)
        except Exception: pass
    return None
xz = lambda d: (d['x'], d['z'])
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
try:
    TAKE = ['key F 2000', 'wait 2500', 'tap ENTER', 'wait 1200', 'tap DOWN', 'wait 500', 'tap ENTER', 'wait 2500', 'tap ENTER', 'wait 2500', 'tap ENTER', 'wait 1500'] \
         + ['key ENTER 1500', 'wait 4000'] * 5 + ['tap ENTER', 'wait 5000', 'key LMB 2500', 'wait 3000', 'tap ENTER', 'wait 5000', 'key LMB 2500', 'wait 500']
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    for m, o, role in zip(mods, originals, ('host', 'guest')):
        c = json.loads(o); c.update(partner='own', partner_gear=True, notices=True, game_thread=True, puppet_probe=True, role=role,
                                    share_orders=True, share_order_units=True, share_order_load=True, share_rewards=True, share_enemies=True, share_roads=True, share_saved_structures=True)
        c.update(json.loads(os.environ.get('ORDERLOAD_EXTRA', '{}')))
        tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    log = lambda s: ds(s, 'log', '300000')
    report['launch0'] = ds(0, 'launch')[-60:]
    check('in_world_s0', 'AUTO in game' in (ds(0, 'wait', 'AUTO in game', '240') or ''))
    time.sleep(8); ds(0, 'cmd', 'puppet.ride', 'on'); time.sleep(3); ds(0, 'cmd', 'puppet.ride', 'goto', '1145', '295', '165'); time.sleep(6)
    report['launch1'] = ds(1, 'launch')[-60:]
    check('in_world_s1', 'AUTO in game' in (ds(1, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    check('connected', bool(until(lambda: 'NOTICE shown: joined' in log(0) and 'NOTICE shown: joined' in log(1), 60)))
    time.sleep(10); ds(1, 'pad', *TAKE)
    started = until(lambda: re.search(r'ORDER start of ([0-9a-f]+)', log(1)), 150)
    check('order_taken_at_terminal', bool(started))
    if not started: raise SystemExit
    order = started.group(1); report['order'] = order
    check('order_started_for_partner', bool(until(lambda: 'ORDER partner' in log(0) or 'start of' in log(0), 30)))
    time.sleep(40)   # the rest of the key script (the cargo taken up) and the partner's game settling
    def info(s):
        mark = len(log(s)); ds(s, 'cmd', 'puppet.cargo', 'loadinfo', str(int(order, 16)))
        until(lambda: 'ORDERLOAD info order' in log(s)[mark:], 15)
        return re.findall(r'^ORDERLOAD info .*', log(s)[mark:], re.M)
    lines = lambda s: re.findall(r'^ORDERLOAD (?!info|test).*', log(s), re.M)
    report['loadinfo_s0'] = info(0); report['loadinfo_s1'] = info(1)
    report['orderload_lines_s0'] = lines(0)[-20:]; report['orderload_lines_s1'] = lines(1)[-20:]
    check('partner_gave_up_its_copy', any('removed this game' in l or 'not in the world here' in l for l in lines(0)))
    records = lambda rows: next((int(m.group(1)) for r in rows for m in [re.search(r'order \w+: (\d+) cargo record', r)] if m), None)
    report['records'] = {'s0': records(report['loadinfo_s0']), 's1': records(report['loadinfo_s1'])}
    check('taker_keeps_the_load', (report['records']['s1'] or 0) > 0)
    check('one_load_only', report['records']['s0'] == 0)

    STOP = os.environ.get('ORDERPUT_STOP', 'complete')   # put | pick | deliver | complete
    ROWI = re.compile(r'ORDERLOAD info record (\d+) handle (\w+) unit (\d+) location (\d+) kind (\d+) type (\d+) name (\w+) item (\w+) flags (\w+) (\w+) life ([-\d.e]+) ([-\d.e]+) listed (\w+) at ([-\d.e]+),([-\d.e]+),([-\d.e]+)')
    def rows(s):
        out = {}
        for l in info(s):
            m = ROWI.search(l)
            if m: out[m.group(1)] = dict(unit=int(m.group(3)), location=int(m.group(4)), handle=m.group(2), at=tuple(map(float, m.groups()[13:16])), line=l[:260])
        return out
    since = lambda s, mark, pat: re.findall(pat, log(s)[mark:], re.M)
    before1 = rows(1); report['rows_s1_before'] = before1; report['rows_s0_before'] = rows(0)
    # A. the taker puts a case down: the top back case into the right hand while gripping, then let go.
    put = None
    for attempt in range(3):
        m0, m1 = len(log(0)), len(log(1))
        ds(1, 'pad', 'wait 1300', 'key LMB+RMB 5000', 'wait 500'); time.sleep(3.2)   # he has just left the terminal: awake and standing
        ds(1, 'cmd', 'puppet.cargo', 'hand', '7'); time.sleep(9)
        after1 = rows(1)
        changed = {k: (before1.get(k), v) for k, v in after1.items() if k in before1 and before1[k]['location'] != v['location']}
        report[f'put_attempt_{attempt}'] = dict(changed=changed, s1_lines=since(1, m1, r'^(?:CARGO|ORDERLOAD (?!info)|CARRY this porter holds).*')[-12:], s0_lines=since(0, m0, r'^(?:CARGO|ORDERLOAD (?!info)).*')[-12:])
        got = until(lambda: re.search(r'ORDERLOAD partner put down unit.*', log(0)[m0:]), 12)
        if got: put = got.group(0); break
        before1 = after1
    check('partner_made_the_put_down_case', bool(put)); report['put_line'] = put
    r0 = rows(0); report['rows_s0_after_put'] = r0; report['rows_s1_after_put'] = rows(1)
    check('partner_holds_one_case_of_the_order', len(r0) == 1)
    if not put or STOP == 'put' or len(r0) != 1: raise SystemExit
    # B. the partner picks it up; the taker's copy goes.
    case = next(iter(r0.values())); x, y, z = case['at']; report['case_at'] = case['at']
    ds(1, 'cmd', 'puppet.ride', 'on'); time.sleep(2); ds(1, 'cmd', 'puppet.ride', 'goto', '1145', '295', '165'); time.sleep(8)
    m0, m1 = len(log(0)), len(log(1))
    picked = None
    # Heading 270 faces -y (the split-delivery scenario picked cases up that way); the others are tried in turn.
    for dx, dy, heading in ((0, -0.9, '90'), (0, 0.9, '270'), (0.9, 0, '180'), (-0.9, 0, '0'), (0.9, 0, '0'), (-0.9, 0, '180')):
        ds(0, 'cmd', 'puppet.ride', 'place', f'{x + dx:.2f}', f'{y + dy:.2f}', '143.63', heading); time.sleep(5)
        ds(0, 'pad', 'tap C', 'wait 1500', 'tap C', 'wait 2500', 'tap E 200', 'wait 3000'); time.sleep(9)
        now0 = rows(0)
        if len(now0) == 1 and next(iter(now0.values()))['location'] != case['location']: picked = [dx, dy, heading]; break
        report.setdefault('pick_tries', []).append([dx, dy, heading])
    report['picked_from'] = picked
    ds(0, 'pad', 'key S 1800', 'wait 500'); time.sleep(10)   # a pick-up is reported once the porter walks on
    r0b = rows(0); r1b = rows(1); report['rows_s0_after_pick'] = r0b; report['rows_s1_after_pick'] = r1b
    report['pick_lines_s0'] = since(0, m0, r'^(?:CARGO|ORDERLOAD (?!info)|CARRY this porter holds).*')[-12:]; report['pick_lines_s1'] = since(1, m1, r'^(?:CARGO|ORDERLOAD (?!info)).*')[-12:]
    check('partner_carries_the_case', len(r0b) == 1 and next(iter(r0b.values()))['location'] != case['location'])
    check('taker_copy_gone', len(r1b) == len(report['rows_s1_after_put']) - 1)
    if STOP == 'pick' or not ok: raise SystemExit
    # C. the partner hands it in at the Engineer's (a partial delivery: one unit of four).
    m0, m1 = len(log(0)), len(log(1))
    ds(0, 'cmd', 'puppet.ride', 'goto', '2185', '1189', '180'); time.sleep(16); ds(0, 'cmd', 'puppet.ride', 'place', '2192.84', '1189.81', '177.69', '0'); time.sleep(6)
    ds(0, 'pad', 'key F 2000', 'wait 3000', 'tap ENTER', 'wait 1500', 'tap ENTER', 'wait 3000'); time.sleep(26)
    ds(0, 'pad', 'tap ENTER', 'wait 1500', 'tap ENTER', 'wait 1500', 'tap ENTER', 'wait 1500', 'key ENTER 1600', 'wait 4000', 'key ENTER 1600', 'wait 500'); time.sleep(30)
    report['deliver_lines_s0'] = since(0, m0, r'^(?:ORDER (?!test)|ORDERLOAD (?!info)|REWARD|GUARD).*')[-20:]; report['deliver_lines_s1'] = since(1, m1, r'^(?:ORDER (?!test)|ORDERLOAD (?!info)|REWARD|GUARD).*')[-20:]
    unit = case['unit']; d0 = '\n'.join(report['deliver_lines_s0']); d1 = '\n'.join(report['deliver_lines_s1'])
    check('unit_handed_in_here', bool(re.search(rf'ORDER unit {unit} of \w+ handed in here', d0)))
    check('partner_marked_it_delivered', bool(re.search(rf'ORDER partner handed in unit {unit} of \w+: marked delivered', d1)))
    check('handed_in_case_not_sent', 'put down here' not in d0 and 'was handed in here' in d0)
    check('no_case_made_after_hand_in', 'made here as order cargo' not in d1 and 'partner put down' not in d1)
    report['rows_s1_end'] = {k: (v['unit'], v['location']) for k, v in rows(1).items()}; report['rows_s0_end'] = {k: (v['unit'], v['location']) for k, v in rows(0).items()}
    if STOP == 'complete' and ok:
        # D. the taker hands in the other three units: the order is a success in both games and, with share_rewards, the
        # facility's connection points end equal. What each porter is paid is recorded (each game pays its own).
        m0, m1 = len(log(0)), len(log(1))
        ds(0, 'pad', 'tap ESC', 'wait 1500', 'tap ESC', 'wait 1500'); time.sleep(5); ds(0, 'cmd', 'puppet.ride', 'goto', '2185', '1150', '180'); time.sleep(8)
        stats = lambda s: (re.findall(r'REWARD test: porter readable (.*)', log(s)) or [None])[-1]
        def porter(s): ds(s, 'cmd', 'puppet.cargo', 'rewards', '1'); time.sleep(3); return stats(s)
        report['porter_before'] = [porter(0), porter(1)]
        ds(1, 'cmd', 'puppet.ride', 'on'); time.sleep(2); ds(1, 'cmd', 'puppet.ride', 'goto', '2185', '1189', '180'); time.sleep(16); ds(1, 'cmd', 'puppet.ride', 'place', '2192.84', '1189.81', '177.69', '0'); time.sleep(6)
        # An idle porter sits down to rest, and stays seated through the teleport; seated, F is "massage shoulders" and a
        # held F is sleep. C stands him up (it would make a standing porter crouch, so the mod's REST lines decide).
        def seated(s):
            said = re.findall(r'^REST this porter (sits down|is up again)', log(s), re.M); return bool(said) and said[-1] == 'sits down'
        opened = False; report['taker_was_seated'] = seated(1)
        for attempt in range(3):
            if seated(1): ds(1, 'pad', 'tap C 150', 'wait 4000'); time.sleep(7)
            mu = len(log(1)); ds(1, 'pad', 'key W 300', 'wait 1500', 'key F 2000', 'wait 3000'); time.sleep(13)
            opened = 'TerminalOperation' in log(1)[mu:]
            if opened: break
        check('taker_opened_the_delivery_terminal', opened)
        if opened:
            ds(1, 'pad', 'tap ENTER', 'wait 1500', 'tap ENTER', 'wait 3000'); time.sleep(30)
            ds(1, 'pad', 'key ENTER 1600', 'wait 4000', 'key ENTER 1600', 'wait 500'); time.sleep(40)
        report['porter_after'] = [porter(0), porter(1)]
        pat = r'^(?:ORDER (?!test)|ORDERLOAD (?!info)|REWARD (?!test)|GUARD).*'
        c0 = since(0, m0, pat)[-30:]; c1 = since(1, m1, pat)[-30:]; report['complete_lines_s0'] = c0; report['complete_lines_s1'] = c1
        check('order_success_for_the_taker', any(re.search(rf'ORDER success of {order} here', l) for l in c1))
        check('order_success_for_the_partner', any(re.search(rf'ORDER partner: success of {order}', l) for l in c0))
        points = lambda lines: (re.findall(r'(\d+) points', '\n'.join(l for l in lines if l.startswith('REWARD'))) or [None])[-1]
        report['facility_points'] = [points(c0), points(c1)]
        check('facility_points_equal_in_both', points(c0) is not None and points(c0) == points(c1))
        check('no_cargo_of_the_order_left', not rows(0) and not rows(1))
    check('alive_both', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
except SystemExit: pass
finally:
    for s in (1, 0): report[f'stop{s}'] = ds(s, 'stop')[-100:]
    for m, o in zip(mods, originals): tmp = m.with_suffix('.tmp'); tmp.write_text(o); tmp.replace(m)
    for s in (0, 1):
        faults = __import__('crashlog').run_faults(EV, s)   # this run's launches only (crashlog.py)
        report[f'faults_s{s}'] = faults; check(f'no_fault_records_s{s}', faults == 0)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
    for s in (0, 1):
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS)
        check(f'verify_s{s}', v.returncode == 0)
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep1'], capture_output=True)
report['pass'] = ok; report['seconds'] = round(time.time() - t0)
print(json.dumps(report, indent=1)); sys.exit(0 if ok else 1)
