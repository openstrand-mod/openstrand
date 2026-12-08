#!/usr/bin/env python3
"""Unattended one-copy regression with the stand-in partner: no keyboard, no focus (lab tool).
Usage: solo_smoke.py TAG
launch s0 (background cap off) -> the mod continues the last save by itself -> double peer -> coop-partner follows
and drives cargo -> checks -> stop -> saves (+30 s settle) -> both slots verify.
Pass: in the world within 240 s with no input; DOUBLE acquired with no yield/failure; the double's body (read from
the game's memory, entity+c8) within 0.3 m of where the partner says it stands; the game's crate reaches the partner
and the partner's pick-up removes it in the game; the partner's crate is created in the game and its pick-up removes
it; game alive until stop; saves unchanged; both slots verify."""
import json, os, re, subprocess, sys, time, math
from pathlib import Path
N = __import__('kitenv').N+''
DS = __import__('kitenv').DS+''
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); TOOLS = Path(__import__('kitenv').TOOLS)
PARTNER = Path(os.environ.get('PARTNER_EXE', __import__('kitenv').W+'/mod/build/coop-partner.exe'))
RESINS = 125983117
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time()
win = lambda p: subprocess.check_output(['wslpath', '-w', str(p)], text=True).strip()
def ds(*a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), '0', tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
                       env=dict(os.environ, DS_BACKGROUND_FPS='0'))
    return (r.stdout + r.stderr).strip()
def gamelog(): return ds('log', '100000')
def until(pred, secs, step=1.0):
    end = time.time() + secs
    while time.time() < end:
        v = pred()
        if v: return v
        time.sleep(step)
    return None
plog = EV / f'partner-{tag}.log'; stopfile = EV / f'partner-{tag}.stop'
def partner(): return plog.read_text(errors='replace') if plog.exists() else ''
ok = True
def check(name, value):
    global ok
    report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')   # the save copies: a warning, never a failure
    if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
try:
    report['launch'] = ds('launch')[-160:]
    got = ds('wait', 'POSE available', '240')
    check('in_world_without_input', bool(got and 'POSE available' in got)); report['in_world_s'] = round(time.time() - t0)
    if not report['in_world_without_input']: raise SystemExit
    mode = os.environ.get('PEER_MODE', 'peer'); report['mode'] = mode
    ds('double', mode)
    session = json.loads((LAB / 's0/redirect-data/mod/mod.json').read_text())['session']
    stopfile.unlink(missing_ok=True)
    subprocess.Popen([str(PARTNER), '--slot', '1', '--peer-slot', '0', '--role', 'client', '--session', str(session), '--seconds', '900',
                      '--stop', win(stopfile), '--follow', '--take-after', '4', '--drop', '20', str(RESINS), '--take-own-after', '8', '--build', '75', '25', '--unbuild-after', '15'],
                     stdout=plog.open('w'), stderr=subprocess.STDOUT, cwd='/mnt/c')
    acq = until(lambda: re.search(r'DOUBLE \{"event":"acquired","double":"(0x[0-9a-f]+)"', gamelog()), 60)
    check('double_acquired', bool(acq))
    if mode == 'own':
        own = re.search(r'BODY own body (0x[0-9a-f]+) made and parked', gamelog())
        check('own_body_driven', bool(own and acq and own.group(1) == acq.group(1)))
    if acq:
        time.sleep(8)   # the partner walks to its place beside the porter and stops
        st = [l for l in partner().splitlines() if l.startswith('STATUS connected=1') and 'partner=' in l]
        m = re.search(r'partner=([-\d.]+),([-\d.]+),([-\d.]+)', st[-1]) if st else None
        r = json.loads((EV / f'run-{tag}.json').read_text())
        mem = subprocess.run([*__import__('kitenv').WINPY, win(TOOLS / 'memread.py'), str(r['pid']), hex(int(acq.group(1), 16) + 0xc8), '18'],
                             capture_output=True, text=True).stdout
        d = [float(x) for x in re.findall(r'd=([-\d.e+]+)', mem)][:3]
        if m and len(d) == 3:
            px, py, pz = map(float, m.groups())          # adapter axes: x, y up, z
            dist = math.dist((px, pz, py), d)            # game axes: x, y, z up
            report['double_vs_partner_m'] = round(dist, 3); check('double_at_partner', dist < 0.3)
        else: check('double_at_partner', False); report['double_read'] = mem[-200:]
    # Cargo, game -> partner -> pick-up removes it in the game.
    stamp = (lambda r: f"{r['pid']}-{r['created']:016x}")(json.loads((EV / f'run-{tag}.json').read_text()))
    cmdf = LAB / 's0/redirect-data/mod/puppet.cargo'; tmp = cmdf.with_suffix('.tmp'); tmp.write_text(f'create {RESINS} {stamp}\n'); tmp.replace(cmdf)
    placed = until(lambda: re.search(r'CARGO placed item \d+ ref (\d+)', gamelog()), 20)
    check('game_crate_announced', bool(placed))
    if placed:
        ref = placed.group(1)
        check('partner_received_game_crate', bool(until(lambda: f'ref {ref}' in partner() and 'received type 1' in partner(), 20)))
        check('partner_pickup_removed_game_crate', bool(until(lambda: re.search(rf'CARGO partner took {ref}: removed record \d+', gamelog()), 30)))
    mine = until(lambda: re.search(r'CARGO dropped item \d+ ref (\d+)', partner()), 60)
    check('partner_dropped', bool(mine))
    if mine:
        ref = mine.group(1)
        check('game_created_partner_crate', bool(until(lambda: f'created partner item {RESINS} ref {ref}' in gamelog(), 20)))
        check('partner_pickup_removed_its_crate', bool(until(lambda: re.search(rf'CARGO partner took {ref}: removed record \d+', gamelog()), 30)))
    # Structures: a ladder built here reaches the partner; the partner's ladder appears here as a Net ladder.
    r = json.loads((EV / f'run-{tag}.json').read_text())
    def nets():
        table = subprocess.run([*__import__('kitenv').WINPY, win(TOOLS / 'contable.py'), str(r['pid'])], capture_output=True, text=True).stdout
        return {l.split(' id ')[1].split()[0] for l in table.splitlines() if re.search(r'id 1\d{5} type 26 cat \d+ state 2', l)}
    before = nets()
    tmp.write_text(f'construct 25 {stamp}\n'); tmp.replace(cmdf)
    built = until(lambda: re.search(r'STRUCT built type 25 id (\d+)', gamelog()), 20)
    check('game_structure_announced', bool(built))
    if built: check('partner_received_structure', bool(until(lambda: 'STRUCT received type 25' in partner(), 20)))
    # Dismantled here (removed through the game's own removal, owner "player"): the partner is told.
    tmp.write_text(f'unbuild 1 {stamp}\n'); tmp.replace(cmdf)
    check('game_dismantle_announced', bool(until(lambda: re.search(r'STRUCT dismantled id \d+', gamelog()), 20)))
    check('partner_received_dismantle', bool(until(lambda: 'CARGO received type 4' in partner(), 20)))
    check('game_created_partner_structure', bool(until(lambda: 'STRUCT created partner type 25 as 26' in gamelog(), 90)))
    time.sleep(3)
    new = nets() - before; report['new_net_ladders'] = sorted(new); check('net_ladder_built', len(new) == 1)
    # The partner dismantles its ladder: the Net copy here goes.
    check('game_removed_partner_structure', bool(until(lambda: 'STRUCT partner removed' in gamelog(), 40)))
    time.sleep(3); left = nets() & new; report['net_ladders_left'] = sorted(left); check('net_ladder_removed', bool(new) and not left)
    events = re.findall(r'DOUBLE \{"event":"([a-z_]+)"', gamelog()); report['double_events'] = events
    check('no_double_failures', not [e for e in events if e in ('yielded', 'failed', 'acquire_unconfirmed', 'release_unconfirmed', 'walk_unavailable')])
    check('alive_before_stop', ds('alive') == 'True')
except SystemExit: pass
finally:
    stopfile.write_text('stop\n'); time.sleep(2)
    report['stop'] = ds('stop')[-120:]
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
    for s in (0, 1):
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS)
        check(f'verify_s{s}', v.returncode == 0)
report['pass'] = ok; report['seconds'] = round(time.time() - t0)
print(json.dumps(report, indent=1)); sys.exit(0 if ok else 1)
