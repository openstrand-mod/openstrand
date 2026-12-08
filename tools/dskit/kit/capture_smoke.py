#!/usr/bin/env python3
"""A real BT capture between two copies (a test tool). Usage: capture_smoke.py TAG
bt_smoke's setup (Episode 3 baseline, share_enemies, shared rain, both porters at the BT area by 668,252, s0 makes
rain), then s0's porter walks to the gazers with scripted input and no test commands until the game catches him
(up to 7 minutes; a catch came after 4 to 5). Checks: s0's game reads caught; s1 shows the caught notice and starts
the catcher fight too; s0 dies in the fight (a real voidout) and s1 adds his crater; after s0's lost fight the
partner's still-running fight does not start a new one in s0 (the quiet period, mod/bts.h). Screenshots of s1 while
caught. Restores mod.json files and ep1 baselines.

Option `--cargo` (or CAPTURE_CARGO=1; `dskit smoke capture TAG --cargo`): what a real voidout
does to a carried ledger case. The run starts its own smoke server (cargo=on) and signs both games in to it (case_ledger on), as
caseledger_smoke does; before the walk into the gazers s0 makes one Resins crate (`puppet.cargo create`), picks it up with the
E recipe and the ledger shows it on porter s0. After the voidout and the respawn, and 60 s and 180 s later, the report's
`voidout_cargo` holds, as observations only: s0's record by index (`puppet.cargo rec I`), both games' CASES lines since the capture,
the server's Resins cases, and the Resins records of each game. Asserted besides the base checks: the ledger never lists two
cases of the crate, and no game shows a second copy. The case ledger exists only in group play (the mod refuses `partner` and
every `share_*` key in a config without `peer`), so --cargo runs the capture in group play: group_enemies, group_voidouts, notices,
nickname, game_thread, puppet_probe, case_ledger. The checks that only hold on the partner path (connected notice, rain reaching
the other game, the caught notice and the shared fight in s1, the crater message, no fight echo) are observations under
`voidout_cargo.base`. Without the option nothing here changes. `--dry` prints the plan."""
import json, os, re, subprocess, sys, time
from pathlib import Path
CARGO = '--cargo' in sys.argv[1:] or os.environ.get('CAPTURE_CARGO') == '1'
DRY = '--dry' in sys.argv[1:] or '--plan' in sys.argv[1:]
sys.argv[1:] = [a for a in sys.argv[1:] if a not in ('--cargo', '--dry', '--plan')]
if DRY or len(sys.argv) < 2:
    print(json.dumps(dict(smoke='capture', tag=sys.argv[1] if len(sys.argv) > 1 else None, cargo=CARGO, live_verified=False,
        base='bt_smoke setup, walk to the gazers by 668,252, catch, shared fight, voidout, crater, no fight echo',
        cargo_steps=['own smoke server (cargo=on), games signed in, case_ledger on', 's0 puppet.cargo create 125983117, E pickup, ledger shows porter s0',
                     'snapshots at the respawn, +60 s, +180 s: rec INDEX, CASES lines, server cases, Resins records per game'] if CARGO else [],
        report_key='voidout_cargo' if CARGO else None), indent=1))
    sys.exit(0 if DRY else 'usage: capture_smoke.py TAG [--cargo]')
N = __import__('kitenv').N+''
DS = __import__('kitenv').DS+''
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); TOOLS = Path(__import__('kitenv').TOOLS)
PY = list(__import__('kitenv').WINPY)
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time()
def win(p): return subprocess.run(['wslpath', '-w', str(p)], capture_output=True, text=True).stdout.strip()
def ds(slot, *a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), str(slot), tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
                       env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
    return (r.stdout + r.stderr).strip()
def log(slot): return ds(slot, 'log', '100000')
def until(pred, secs, step=1.5):
    end = time.time() + secs
    while time.time() < end:
        v = pred()
        if v: return v
        time.sleep(step)
    return None
ok = True
def check(name, value):
    global ok
    report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')   # real saves: a warning, never a failure
    if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
run = lambda slot: json.loads((EV / (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s1.json')).read_text())
def bt(slot):
    return subprocess.run(PY + [win(TOOLS / 'bt.py'), str(run(slot)['pid'])], capture_output=True, text=True, errors='replace', timeout=90).stdout
def uuids(slot):
    m = re.search(r'^gazer uuids (.*)$', bt(slot), re.M); return set(m.group(1).split()) if m else set()
def life(slot):
    m = re.search(r'catcher record 0 type \d+ active 1 life ([\d.]+)', bt(slot)); return float(m.group(1)) if m else None
def spheres(slot):
    m = re.search(r'cleared spheres (\d+)', bt(slot)); return int(m.group(1)) if m else -1
def both_at(p): return (lambda: (lambda a, b: a is not None and b is not None and abs(a - p) < 0.6 and abs(b - p) < 0.6)(life(0), life(1)))
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
# --- the --cargo option: a carried ledger case through the voidout (observations; see the header) -------------------------
RESINS = 0x0782598d   # 125983117, caseledger_smoke's crate
PICKUP = ['tap C', 'wait 1500', 'tap C', 'wait 2500', 'tap E 200', 'wait 3000']
PORTER_AT = (668.0, 252.0, 175.0)   # where both porters stand at the BT area (the ride goto above)
live = None; cargo = {'snapshots': {}}
def base_check(name, value):
    """A base check that only holds on the partner path: required without --cargo, an observation (cargo['base']) with it."""
    if CARGO: cargo.setdefault('base', {})[name] = bool(value)
    else: check(name, value)
def cargo_up():
    """The smoke server (cargo=on) and a Live to write the standard signed-in configs; nothing is launched by it."""
    global live
    from group_live import Live
    live = Live('capture', tag, 48070, keys=[])
    live.start_server(('--policy-set', 'cargo=on'))
def cargo_active(): live.runtime.active.update({0: tag, 1: tag})
def clog(slot): return live.log(slot)
def case_lines(slot, start=0): return re.findall(r'^CASES [^\n]*', clog(slot)[start:], re.M)
def area():
    m = re.findall(r'MAP area (\d+)', clog(0)); return int(m[-1]) if m else 200   # caseledger's value when the log has none
def ledger(slot=0, at=None):
    """The server's cases of the crate's item anywhere near the place (3000 m): as the wire has them."""
    at = at or PORTER_AT
    try: feed = live.http('GET', '/coop/cases?area=%d&r=3000&x=%g&z=%g' % (area(), at[0], at[1]), token=live.tokens[slot], header='X-Coop-Token')
    except Exception as error: return {'error': str(error)[-160:], 'cases': []}
    return {'cases': [c for c in feed.get('cases', []) if c.get('hash') == RESINS]}
def live_cases(feed): return [c for c in feed['cases'] if c.get('where') in ('ground', 'porter', 'vehicle', 'cart')]
def resins_records(slot, secs=15):
    """Every Resins record in a game's `puppet.cargo list 0`: [(index, state, (x, y, z))]."""
    mark = len(clog(slot)); ds(slot, 'cmd', 'puppet.cargo', 'list', '0')
    line = until(lambda: re.search(r'^CARGO list \d+ records[^\n]*', clog(slot)[mark:], re.M), secs, .5)
    out = []
    for m in re.finditer(r'i=(\d+) slot=\w+ h=0x\w+ s=0x(\w+) item=0x(\w+) at=([-\d.e+]+),([-\d.e+]+),([-\d.e+]+)', line.group(0) if line else ''):
        if int(m[3], 16) == RESINS: out.append((int(m[1]), int(m[2], 16), tuple(float(m[k]) for k in (4, 5, 6))))
    return out if line else None
def rec_line(slot, index, secs=10):
    mark = len(clog(slot)); ds(slot, 'cmd', 'puppet.cargo', 'rec', str(index))
    line = until(lambda: re.search(r'^CARGO rec %d [^\n]*' % index, clog(slot)[mark:], re.M), secs, .5)
    if not line: return {}
    text = line.group(0); out = {'line': text[:400]}
    out.update({k: v for k, v in re.findall(r'(\w+)=(\S+)', text)})   # loc, carrier, state, position, life ... as the line names them
    return out
def carried_resins(slot):
    try: return {int(k): v for k, v in live.runtime.reader(slot, 'groupstate.py', 'carry').items()}.get(RESINS, 0)
    except Exception: return None
def account(slot):
    try: return live.runtime.reader(slot, 'group_play_read.py', 'status', f"{live.runtime.run(slot)['created']:x}")['status'].get('group_cases', {}).get('account', '')
    except Exception: return ''
def put(slot, x, y, heading): ds(slot, 'cmd', 'puppet.ride', 'place', '%.2f' % x, '%.2f' % y, '%g' % PORTER_AT[2], '%g' % heading)
def cargo_pickup():
    """s0 makes one crate behind him and picks it up with the game's E; the ledger must show it on porter s0."""
    base = {s: resins_records(s) for s in (0, 1)}; cargo['records_before'] = {s: base[s] for s in base}
    cargo['carried_before'] = carried_resins(0); cargo['marks'] = [len(clog(0)), len(clog(1))]
    put(0, *PORTER_AT[:2], 180); time.sleep(5)
    ds(0, 'cmd', 'puppet.cargo', 'create', str(RESINS))
    check('cargo_crate_made', bool(until(lambda: 'CARGO create id=' in clog(0)[cargo['marks'][0]:], 20)))
    spot = (PORTER_AT[0] + 2, PORTER_AT[1]); time.sleep(6)
    now = resins_records(0) or []; known = {r[0] for r in base[0] or []}
    fresh = [r for r in now if r[0] not in known] or [r for r in now if abs(r[2][0] - spot[0]) < 8 and abs(r[2][1] - spot[1]) < 8]
    cargo['record_index'] = fresh[0][0] if fresh else None; cargo['crate_records_s0'] = fresh
    check('cargo_record_found', len(fresh) == 1)
    for _ in range(3):
        if not fresh: break
        at = fresh[0][2]; put(0, at[0] - 0.9, at[1], 0); time.sleep(3); ds(0, 'pad', *PICKUP)
        if until(lambda: (carried_resins(0) or 0) > (cargo['carried_before'] or 0), 8, 2): break
    check('cargo_s0_carries', (carried_resins(0) or 0) > (cargo['carried_before'] or 0))
    feed = until(lambda: (lambda f: f if any(c.get('where') == 'porter' for c in live_cases(f)) else None)(ledger()), 30, 2) or ledger()
    cargo['ledger_after_pickup'] = feed; mine = account(0); cargo['account_s0'] = mine
    held = [c for c in live_cases(feed) if c.get('where') == 'porter']
    check('cargo_ledger_porter_s0', len(live_cases(feed)) == 1 and len(held) == 1 and bool(mine) and held[0].get('holder') == mine)
    cargo['record_after_pickup'] = rec_line(0, cargo['record_index']) if cargo['record_index'] is not None else {}
def snapshot(label):
    """What the voidout did to the case, as it is now (observations; no judgement of what the game does)."""
    snap = {'seconds': round(time.time() - t0)}
    try: snap['rec_s0'] = rec_line(0, cargo['record_index']) if cargo.get('record_index') is not None else None
    except Exception as e: snap['rec_s0'] = 'error: ' + str(e)[-120:]
    feed = ledger(); snap['server_cases'] = feed; snap['server_live_count'] = len(live_cases(feed))
    for s in (0, 1):
        try: snap[f'resins_records_s{s}'] = resins_records(s)
        except Exception as e: snap[f'resins_records_s{s}'] = 'error: ' + str(e)[-120:]
        snap[f'cases_lines_s{s}'] = case_lines(s, cargo['marks'][s])[-60:]
        snap[f'carried_resins_s{s}'] = carried_resins(s)
    # s1's copies of the server's place: the records of the hash within 8 m of where the ledger puts the case
    near = []
    for c in live_cases(feed):
        if c.get('where') == 'ground' and isinstance(snap['resins_records_s1'], list):
            near += [r for r in snap['resins_records_s1'] if abs(r[2][0] - float(c.get('x', 1e9))) < 8 and abs(r[2][1] - float(c.get('z', 1e9))) < 8]
    snap['s1_copies_near_server_place'] = len(near)
    cargo['snapshots'][label] = snap
    return snap
def cargo_judge():
    """The only assertions: never two live cases of the crate in the ledger, never a second copy in a game."""
    snaps = cargo['snapshots'].values()
    check('cargo_ledger_never_two_cases', all(sn['server_live_count'] <= 1 for sn in snaps))
    def copies(sn, s):
        r = sn.get(f'resins_records_s{s}'); b = cargo['records_before'].get(s)
        return None if not isinstance(r, list) or b is None else len(r) - len(b)
    check('cargo_no_game_shows_two_copies', all((copies(sn, s) is None or copies(sn, s) <= 1) for sn in snaps for s in (0, 1)))
    cargo['copies_over_base'] = {k: {s: copies(sn, s) for s in (0, 1)} for k, sn in cargo['snapshots'].items()}
def cargo_down():
    for child, exe in live.runtime.helpers:
        if child.poll() is None:
            path = subprocess.check_output(['wslpath', '-w', str(exe)], text=True).strip().replace("'", "''")
            script = f"Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object {{ $_.Path -eq '{path}' }} | Stop-Process -Force -ErrorAction Stop"
            report['server_stopped'] = subprocess.run(['powershell.exe', '-NoProfile', '-Command', script], capture_output=True, timeout=60).returncode == 0
        live.runtime._delete_trace(exe.parent / 'calls.log')
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    def configure(c, nick, ledger_on=False):
        if ledger_on:   # group play (no peer): the mod refuses partner and every share_* key there; the group keys stand in
            c.update(notices=True, nickname=nick, game_thread=True, puppet_probe=True, group_enemies=True, group_voidouts=True, case_ledger=True)
        else:
            c.update(partner='own', partner_gear=True, notices=True, nickname=nick, game_thread=True, puppet_probe=True, share_enemies=True, share_environment='rain')
    if CARGO:
        cargo_up()   # the smoke server first: the standard config names its port, relay and tokens
        live.write_configs(lambda c, slot: configure(c, ('Higgs', 'Fragile')[slot], True))
    else:
        for m, o, nick in zip(mods, originals, ('Higgs', 'Fragile')):
            c = json.loads(o); configure(c, nick)
            tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    for s in (1, 0):
        report[f'launch{s}'] = ds(s, 'launch')[-60:]
        check(f'in_world_s{s}', 'AUTO in game' in (ds(s, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    base_check('connected', bool(until(lambda: 'NOTICE shown: joined' in log(0) and 'NOTICE shown: joined' in log(1), 60)))
    time.sleep(8)
    if CARGO:
        cargo_active()
        check('cargo_ledger_on', bool(until(lambda: all('CASES on:' in clog(s) and 'CASES hello answered: status 200' in clog(s) for s in (0, 1)), 90)))
    for s, at in ((0, ('668', '252', '175')), (1, ('674', '258', '175'))):
        ds(s, 'cmd', 'puppet.ride', 'on'); time.sleep(3); ds(s, 'cmd', 'puppet.ride', 'goto', *at)
    time.sleep(20); ds(0, 'cmd', 'puppet.cargo', 'rain', '900')
    if CARGO: cargo_pickup()   # the crate is made and carried before the walk
    base_check('rain_reaches_partner', bool(until(lambda: 'WEATHER none -> rain' in log(1), 90)))
    check('area_active_in_both', bool(until(lambda: 'active areas 0' not in bt(0) and 'active areas 0' not in bt(1), 60)))
    caught = lambda: re.search(r'VITALS known=1 dead=0 caught=1', log(0))
    end = time.time() + 420; walks = []; visited = set(); got = None
    ds(0, 'keys', 'tap:43', 'wait:300', 'tap:43')
    while time.time() < end and not got:
        g = [tuple(map(float, m.groups())) for m in re.finditer(r'gazer \w+ lod 2 at (-?[\d.]+),(-?[\d.]+),(-?[\d.]+)', bt(0))]
        g = [p for p in g if (round(p[0]), round(p[1])) not in visited]
        if not g: visited.clear(); time.sleep(5); continue
        p = g[0]; visited.add((round(p[0]), round(p[1])))
        w = subprocess.Popen(['python3', '-B', str(TOOLS / 'walkto.py'), '0', tag, str(p[0]), str(p[1]), '0.8'], stdout=subprocess.DEVNULL)
        stop = time.time() + 200
        while w.poll() is None and time.time() < stop and not got: got = caught(); time.sleep(1)
        if w.poll() is None: w.kill()
        walks.append([round(p[0]), round(p[1])])
        for _ in range(8):
            if got: break
            got = caught(); time.sleep(1.5)
    report['walks'] = walks; report['caught_after_s'] = round(time.time() - t0)
    check('caught_in_s0', bool(got))
    if not got: raise SystemExit
    ds(1, 'shot', f'{tag}-caught-s1')
    base_check('caught_notice_in_s1', bool(until(lambda: 'NOTICE shown: caught' in log(1), 30)))
    check('fight_in_s0', bool(until(lambda: re.search(r'catcher record 0 type \d+ active 1', bt(0)), 90)))
    base_check('fight_in_s1', bool(until(lambda: 'it starts here too' in log(1), 30)))
    ds(1, 'shot', f'{tag}-fight-s1')
    if until(lambda: 'dead=1' in log(0), 150):
        report['died_s0'] = True
        base_check('crater_in_s1', bool(until(lambda: "VOIDOUT the partner's crater added here" in log(1), 60)))
        if CARGO:
            # the respawn: a later `dead=0` after the death line (observed, up to 3 min); then the snapshots 0, 60 and 180 s on
            respawn = until(lambda: re.search(r'VITALS known=1 dead=0', log(0).split('dead=1', 1)[-1]), 180, 3)
            report['respawn_seen'] = bool(respawn); t1 = time.time()
            snapshot('respawn'); time.sleep(max(0, 60 - (time.time() - t1))); snapshot('after_60s')
            after = log(0).split('dead=1', 1)[-1]
            base_check('no_fight_echo_after_death', 'it starts here too' not in after)
            time.sleep(max(0, 180 - (time.time() - t1))); snapshot('after_180s'); cargo_judge()
        else:
            time.sleep(60); after = log(0).split('dead=1', 1)[-1]
            base_check('no_fight_echo_after_death', 'it starts here too' not in after)
    else: report['died_s0'] = False   # he got away: the capture itself still counts
    check('alive', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
except SystemExit: pass
finally:
    for s in (1, 0): report[f'stop{s}'] = ds(s, 'stop')[-100:]
    if CARGO and live is not None:
        report['voidout_cargo'] = cargo
        try: cargo_down()
        except Exception as e: report['server_stop_error'] = str(e)[-160:]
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
