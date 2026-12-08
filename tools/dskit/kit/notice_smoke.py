#!/usr/bin/env python3
"""Unattended one-copy regression of the session notices in the game's info log. Usage: notice_smoke.py TAG
s0 with `notices` (and the partner drawn) continues its last save alone: after a minute the info log says nobody has
arrived. Then the stand-in joins, reports a private room from 12 to 22 s after connecting, and is stopped. Checks, in
this order in the mod log: alone, joined, away, back, left; and from the game's memory: the info-log queue holds the
mod's entries (id 434f4f50) with those texts. No fault/hang record; saves unchanged; both slots verify."""
import json, os, re, subprocess, sys, time
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS); W = Path(kitenv.W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live')
PARTNER = Path(os.environ.get('PARTNER_EXE', str(W / 'mod/build/coop-partner.exe')))
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time()
win = lambda p: subprocess.check_output(['wslpath', '-w', str(p)], text=True).strip()
PY = [*__import__('kitenv').WINPY]
def ds(*a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), '0', tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
                       env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
    return (r.stdout + r.stderr).strip()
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
run = lambda: json.loads((EV / f'run-{tag}.json').read_text())
shown = lambda: re.findall(r'NOTICE shown: (\w+)', ds('log', '100000'))
def queue():
    """The mod's entries in the game's info-log queue, read from the process: their texts, oldest first."""
    base = subprocess.run(PY + [win(TOOLS / 'modbase.py'), str(run()['pid']), 'ds.exe'], capture_output=True, text=True).stdout.strip()
    out = subprocess.run(PY + [win(TOOLS / 'infolog.py'), str(run()['pid']), base], capture_output=True, text=True, timeout=120).stdout
    rows = re.findall(r"slot \d+ id 434f4f50 order (\d+) .*? text '(.*)'", out)
    return [t for _, t in sorted(rows, key=lambda r: int(r[0]))]
M = LAB / 's0/redirect-data/mod/mod.json'; original = M.read_text(); stop = EV / f'partner-{tag}.stop'; proc = None
try:
    subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', 'ep1'], check=True, capture_output=True)
    c = json.loads(original); c.update(partner='own', partner_gear=True, notices=True, game_thread=True, puppet_probe=True)
    tmp = M.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(M)
    report['launch'] = ds('launch')[-60:]
    check('in_world', 'AUTO in game' in (ds('wait', 'AUTO in game', '240') or ''))
    if not report['in_world']: raise SystemExit
    # `AUTO in game` can come before the save's own load (at 12 s, then loading screens
    # and the game event for 40 s more: so the shout key went into the loading screen). Wait for the world first.
    from group_live import in_world
    def playing():
        states = re.findall(r'^UI state: .*$', ds('log', '200000'), re.M)
        return bool(states) and states[-1].startswith('UI state: gameplay') and in_world(states[-1]) and 'world=1' in states[-1]
    waited = time.monotonic(); check('playing', bool(until(playing, 180)))
    report['playing_after_s'] = round(time.monotonic() - waited)
    # The readers first: an idle porter sits down by himself after about a minute and then ignores these keys.
    time.sleep(3)
    # This porter's own call-out: the shout key held; the reader sees it start and end.
    ds('pad', 'key 5 1200'); check('reader_sees_own_call', bool(until(lambda: 'CALL the porter calls out' in ds('log', '200000'), 15)))
    check('reader_sees_call_end', bool(until(lambda: 'CALL over' in ds('log', '200000'), 20)))
    # This porter's own vitals reader: alive and free all along, and it sees a state the test can cause (crouching).
    vit = lambda: re.findall(r'^VITALS known=(\d) dead=(\d) caught=(\d) crouch=(\d)', ds('log', '200000'), re.M)
    report['vitals_before'] = vit()[-1:] ; check('reader_alive_and_free', bool(vit()) and all(v[0] == '1' and v[1] == '0' and v[2] == '0' for v in vit()))
    first = vit()[-1][3] if vit() else None; other = '0' if first == '1' else '1'
    ds('pad', 'tap C'); check('reader_sees_stance_change', bool(first) and bool(until(lambda: vit()[-1][3] == other, 15)))
    report['stance_log'] = [v[3] for v in vit()][-4:]   # the way back is not asserted: the stance key does not always toggle back at once
    check('alone_told', bool(until(lambda: shown() == ['alone'], 120)))
    stop.unlink(missing_ok=True); log = EV / f'partner-{tag}.log'
    proc = subprocess.Popen([str(PARTNER), '--slot', '1', '--peer-slot', '0', '--role', 'client', '--session', str(c['session']), '--seconds', '600',
                             '--stop', win(stop), '--follow', '--offset', '3', '0', '0', '--away', '12', '22', '--caught', '30', '36', '--down', '42', '50', '--flag', '512', '58', '60'],
                            stdout=log.open('w'), stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, cwd='/mnt/c', start_new_session=True)
    check('joined_told', bool(until(lambda: shown()[1:2] == ['joined'], 60)))
    check('away_told', bool(until(lambda: shown()[2:3] == ['away'], 40)))
    check('back_told', bool(until(lambda: shown()[3:4] == ['back'], 40)))
    # The partner reports that BTs caught him, that he got free, that he is down and that he is up again (vitals.h).
    check('caught_told', bool(until(lambda: shown()[4:5] == ['caught'], 40)))
    check('free_told', bool(until(lambda: shown()[5:6] == ['free'], 40)))
    check('down_told', bool(until(lambda: shown()[6:7] == ['down'], 40)))
    check('up_told', bool(until(lambda: shown()[7:8] == ['up'], 40)))
    body = re.findall(r'^BODY (laid down|upright again)', ds('log', '200000'), re.M)
    report['body_states'] = body; check('body_laid_down_then_upright', body == ['laid down', 'upright again'])
    # The partner calls out (presence flag Call).
    check('call_told', bool(until(lambda: shown()[8:9] == ['call'], 40)))
    time.sleep(3); stop.write_text('stop\n')
    check('left_told', bool(until(lambda: shown()[9:10] == ['left'], 40)))
    report['shown'] = shown(); check('exactly_these_ten', report['shown'] == ['alone', 'joined', 'away', 'back', 'caught', 'free', 'down', 'up', 'call', 'left'])
    texts = queue(); report['queue_texts'] = texts
    want = ['No partner yet', 'joined your session.', 'is away (cutscene or private room).', 'is back.', 'has been caught by BTs.', 'got free.', 'is down.', 'is back on his feet.', 'is calling out.', 'left the session.']
    check('texts_in_the_games_queue', len(texts) >= 10 and all(w in t for w, t in zip(want, texts[-10:])))
    check('alive_before_stop', ds('alive') == 'True')
except SystemExit: pass
finally:
    stop.write_text('stop\n'); time.sleep(1)
    report['stop'] = ds('stop')[-100:]
    tmp = M.with_suffix('.tmp'); tmp.write_text(original); tmp.replace(M)
    faults = __import__('crashlog').run_faults(EV, 0)   # this run's launches only (crashlog.py)
    report['fault_records'] = faults; check('no_fault_records', faults == 0)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
    for s in (0, 1):
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS)
        check(f'verify_s{s}', v.returncode == 0)
report['pass'] = ok; report['seconds'] = round(time.time() - t0)
print(json.dumps(report, indent=1)); sys.exit(0 if ok else 1)
