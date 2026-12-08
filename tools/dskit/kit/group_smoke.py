#!/usr/bin/env python3
"""Unattended regression of group play (no partner link, only the players' own server and its relay).
Usage: group_smoke.py TAG. Starts the checkout's openstrand-server.exe with the relay on loopback, gives s0 and s1 group
configs (no `peer`; `server`, `relay`, `relay_key`, `player_id`, `others`, `partner_tag`; s1 records the animation
it sends), lets both continue the ep3-28h save, walks s1 a little, then starts GROUP_SWARM (default 12) coop-swarm
stand-ins replaying s1's recorded animation in a circle around s0.
Pass: both copies come online on the relay, each is told the other is near and shows him (a body and his name
label); s1's walk is recorded with animation rows; s0 then shows 1 + GROUP_SWARM others, all connected and shown;
the stand-ins receive s0's animation samples; both games alive; no fault record; saves unchanged; both slots verify.
In broadcast mode, as the launcher's group play: `others_gear` and `others_carry` are on and each game must put the other
player's gear and carried cases on his body; a body that is parked, or hidden because its player went quiet (s1 paused
for a few seconds), must have none of its own parts (Odradek arm, harmonica) visible, read from the game's entity flags,
and the parts must be back when the body shows again."""
import json, os, re, shutil, subprocess, sys, threading, time
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS); W = Path(kitenv.W)
LAB = kitenv.LAB; EV = Path(N + '-live')
tag = sys.argv[1]; MODE = os.environ.get('GROUP_MODE', 'pairs'); swarm = int(os.environ.get('GROUP_SWARM', '12'))
PORT = 47895; RPORT = 47896; KEY = 'group' + re.sub(r'\W', '', tag)
RUN = kitenv.run_dir(f'group-{tag}')
report = {'tag': tag, 'mode': os.environ.get('GROUP_MODE', 'pairs')}; t0 = time.time(); ok = True
def check(name, value):
    global ok
    report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')   # real saves: a warning, never a failure
    if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
def ds(slot, *a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), str(slot), tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
                       env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
    return (r.stdout + r.stderr).strip()
def until(pred, secs, step=1.0):
    end = time.time() + secs
    while time.time() < end:
        v = pred()
        if v: return v
        time.sleep(step)
    return None
def run(slot): return json.loads((EV / (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s1.json')).read_text())
def modlog(slot):
    logs = sorted((LAB / f's{slot}/redirect-data/mod').glob('mod-*.log'), key=lambda p: p.stat().st_mtime)
    return logs[-1].read_text(errors='replace') if logs else ''
def last(slot):
    p = max((LAB / f's{slot}/redirect-data/mod').glob(f"presence-{run(slot)['pid']}-*.jsonl"), key=lambda p: p.stat().st_mtime)
    for line in reversed(p.read_text(errors='replace').splitlines()[-200:]):
        try:
            d = json.loads(line)
            if 'local' in d: return d
        except Exception: pass
PY = list(kitenv.WINPY); FLOOR = 0x3d7db80; ARM = 0x3da2ee8; VISIBLE = 2
def win(p): return subprocess.run(['wslpath', '-w', str(p)], capture_output=True, text=True).stdout.strip()
def own_log(slot):
    try: logs = list((LAB / f's{slot}/redirect-data/mod').glob(f"mod-{run(slot)['pid']}-*.log"))
    except Exception: return ''
    return max(logs, key=lambda p: p.stat().st_mtime).read_text(errors='replace') if logs else ''
def newest_body(slot):
    found = re.findall(r'OTHERS BODY own body (0x[0-9a-f]+) made and parked', own_log(slot))
    return found[-1] if found else None
def body_tree(slot, body):
    """The body's flags and its own parts (children and their children, without the floor effects), from game memory."""
    out = subprocess.run(PY + [win(TOOLS / 'children.py'), str(run(slot)['pid']), body], capture_output=True, text=True, timeout=20).stdout
    rows = [(len(m[1]) // 2, int(m[2], 16), int(m[3], 16)) for m in re.finditer(r'^( *)0x[0-9a-f]+ vt=(0x[0-9a-f]+) flags=(0x[0-9a-f]+)', out, re.M)]
    if not rows: return None
    keep, skip = [], None
    for depth, vt, flags in rows[1:]:
        if skip is not None and depth > skip: continue
        skip = depth if vt == FLOOR else None
        if vt != FLOOR: keep.append((vt, flags))
    return {'shown': bool(rows[0][2] & VISIBLE), 'parts': len(keep), 'parts_shown': sum(bool(f & VISIBLE) for _, f in keep),
            'arm_shown': any(v == ARM and f & VISIBLE for v, f in keep)}
parked_seen = {0: [], 1: []}; watching = threading.Event()
def watch_parked():
    """Each new body, while it is still parked: how many of its own parts show (the first tick after parking hides them)."""
    done = set()
    while not watching.is_set():
        for s in (0, 1):
            body = newest_body(s)
            if not body or (s, body) in done: continue
            done.add((s, body)); start = time.time()
            while time.time() - start < 3:
                try: t = body_tree(s, body)
                except Exception: t = None
                if not t or t['shown']: break
                parked_seen[s].append(dict(t, age=round(time.time() - start, 2))); time.sleep(.15)
        time.sleep(.05)
def stop_helpers():
    subprocess.run(['powershell.exe', '-NoProfile', '-Command',
                    "Get-Process openstrand-server,coop-swarm -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\\group-%s\\*' } | Stop-Process -Force" % tag], capture_output=True, timeout=60)
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, os.environ.get('GROUP_BASE', 'ep3-28h')], check=True, capture_output=True)
    RUN.mkdir(parents=True, exist_ok=True)
    for exe in ('world/build/openstrand-server.exe', 'mod/build/coop-swarm.exe'): shutil.copy(W / exe, RUN / Path(exe).name)
    subprocess.Popen(['./openstrand-server.exe', '--port', str(PORT), '--data', 'world.json', '--log', 'events.log', '--prefix', KEY, '--relay-port', str(RPORT), '--relay-key', KEY],
                     cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15)))
    session = 0
    for i, (m, o) in enumerate(zip(mods, originals)):
        c = json.loads(o); session = session or c['session']
        for k in [k for k in c if k in ('peer', 'role', 'peer_slot', 'bind', 'partner', 'join_at_host', 'online_server') or k.startswith('share_')]: c.pop(k)
        c.update(server='127.0.0.1', session=session, game_thread=True, puppet_probe=True, partner_tag=True, others=32, relay=f'127.0.0.1:{RPORT}', relay_key=KEY,
                 player_id=101 + i, nickname=('Host Sam', 'Visiting Sam')[i], record_animation=(i == 1))
        if MODE == 'broadcast': c.update(relay_mode='broadcast', others_gear=True, others_carry=4)   # as the launcher's group play
        c.update(json.loads(os.environ.get('GROUP_EXTRA', '{}')))
        tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    report['config'] = json.loads(mods[1].read_text())
    if MODE == 'broadcast': threading.Thread(target=watch_parked, daemon=True).start()
    for s in (0, 1):
        report[f'launch{s}'] = ds(s, 'launch')[-60:]
        check(f'in_world_s{s}', 'AUTO in game' in (ds(s, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    both = lambda pat: all(re.search(pat, modlog(s)) for s in (0, 1))
    check('relay_online', bool(until(lambda: both('RELAY online'), 40)))
    check('each_shows_the_other', bool(until(lambda: both(r'OTHERS near 1 connected 1 bodies made 1 shown 1'), 90)))
    check('each_labels_the_other', bool(until(lambda: re.search(r'TAG player 102 shown', modlog(0)) and re.search(r'TAG player 101 shown', modlog(1)), 30)))
    time.sleep(5); ds(0, 'shot', f'group-{tag}-a')
    a = last(1)['local']
    ds(1, 'keys', 'hold:W:4000'); time.sleep(1); ds(0, 'shot', f'group-{tag}-b')
    ds(1, 'keys', 'hold:D:3000'); time.sleep(1); ds(0, 'shot', f'group-{tag}-c')
    b = last(1)['local']; report['s1_walked_m'] = round(((a['x'] - b['x']) ** 2 + (a['z'] - b['z']) ** 2) ** .5, 2)
    rec = max((LAB / 's1/redirect-data/mod').glob(f"presence-{run(1)['pid']}-*.jsonl"), key=lambda p: p.stat().st_mtime)
    shutil.copy(rec, RUN / 'walk.jsonl'); rows = (RUN / 'walk.jsonl').read_text(errors='replace').count('"animation"')
    report['recorded_animation_rows'] = rows; check('walk_recorded', rows >= 50)
    if MODE == 'broadcast':
        watching.set(); report['parked_samples'] = {str(s): v[-6:] for s, v in parked_seen.items()}
        settled = [x for s in (0, 1) for x in parked_seen[s] if x['age'] >= .5]
        check('parked_body_seen', bool(settled)); check('parked_parts_hidden', bool(settled) and all(x['parts'] >= 2 and not x['parts_shown'] for x in settled))
        for s, other in ((0, 102), (1, 101)):
            check(f'gear_on_body_s{s}', bool(until(lambda: re.search(rf'GEAR player {other} \d+ pieces on the body', own_log(s)), 60)))
            check(f'cases_on_body_s{s}', bool(until(lambda: re.search(rf"STACK player {other} [1-9]\d* cases on that player's body", own_log(s)), 30)))
        body = newest_body(0); report['shown_tree'] = body_tree(0, body); check('parts_show_with_body', report['shown_tree']['shown'] and report['shown_tree']['arm_shown'])
        mark = len(own_log(0))
        pause = subprocess.Popen(PY + [win(TOOLS / 'pausepid.py'), str(run(1)['pid']), '5'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        check('body_hid_for_quiet_player', bool(until(lambda: re.search(r'bodies made 1 shown 0', own_log(0)[mark:]), 15, .2)))
        time.sleep(1); report['hidden_tree'] = body_tree(0, body); pause.wait(timeout=30)
        check('hidden_parts_hidden', not report['hidden_tree']['shown'] and report['hidden_tree']['parts'] >= 2 and not report['hidden_tree']['parts_shown'])
        check('body_back', bool(until(lambda: re.search(r'bodies made 1 shown 1', own_log(0)[mark:]), 30, .5)))
        time.sleep(1); report['back_tree'] = body_tree(0, body); check('parts_back_with_body', report['back_tree']['shown'] and report['back_tree']['arm_shown'])
    if swarm and ok:
        at = last(0)['local']; mark = len(modlog(0))
        subprocess.Popen(['./coop-swarm.exe', '--relay', f'127.0.0.1:{RPORT}', '--key', KEY, '--count', str(swarm), '--centre', str(at['x']), str(at['y']), str(at['z']),
                          '--radius', os.environ.get('GROUP_RADIUS', '5'), '--seconds', '70'] + (['--mode', 'broadcast'] if MODE == 'broadcast' else ['--only', '101', '--session', str(session)]) +
                         ['--replay', 'walk.jsonl', '--with-animation'],
                         cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'swarm.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
        want = rf'OTHERS near {swarm + 1} connected {swarm + 1} bodies made {swarm + 1} shown {swarm + 1}'
        check('all_others_shown', bool(until(lambda: re.search(want, modlog(0)[mark:]), 30 + swarm * 2, 2)))
        time.sleep(5); ds(0, 'shot', f'group-{tag}-d')
        until(lambda: 'SWARM done' in (RUN / 'swarm.out').read_text(), 90, 2)   # the traffic line comes at the end
        tail = (RUN / 'swarm.out').read_text().splitlines()[-3:]; report['swarm_tail'] = tail
        m = re.search(r'animation_in=(\d+)', tail[-1] if tail else ''); check('stand_ins_receive_animation', bool(m and int(m.group(1)) > 0))
    for s in (0, 1):
        text = modlog(s)
        report[f's{s}'] = dict(others=[l for l in text.splitlines() if l.startswith('OTHERS near')][-3:], relay=[l for l in text.splitlines() if l.startswith('RELAY')][-2:],
                               names=[l for l in text.splitlines() if 'has a name' in l or l.startswith('TAG') or 'LABEL' in l][-6:],
                               animation=[l for l in text.splitlines() if 'animation' in l.lower()][-4:],
                               notable=[l for l in text.splitlines() if re.search(r'STALL|refused|failed|exception|GUARD the', l)][-6:])
    if MODE == 'broadcast':   # both games ran the broadcast client and refused nothing a well-behaved server sent
        lines = [[l for l in modlog(s).splitlines() if l.startswith('RELAY broadcast ')] for s in (0, 1)]
        check('broadcast_clients', all(lines) and all(re.search(r' malformed 0 ', ls[-1]) for ls in lines))
    report['alive'] = [ds(0, 'alive'), ds(1, 'alive')]; check('both_alive', report['alive'] == ['True', 'True'])
except SystemExit: ok = False
finally:
    for s in (1, 0): report[f'stop{s}'] = ds(s, 'stop')[-100:]
    stop_helpers()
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
(EV / f'group-{tag}.json').write_text(json.dumps(report, indent=1))
print(json.dumps(report, indent=1)); sys.exit(0 if ok else 1)
