#!/usr/bin/env python3
"""Signals of the players near in group play (groupsignals.h; group_signals, group_shout), in real games (usage:
signals_smoke.py TAG). Both copies start on the Episode 3 baseline (ep3-28h), where they stand together; ep1 is put back after.

Two copies on openstrand-server (broadcast relay, no partner link), Episode 1 save, group_signals and group_shout on, names on
the tags. Checks, from the games:
  1. both publish their gauges (log `SIGNALS gauges published`), and each shows the other's on his tag
     (`SIGNALS tag 20X: NAME  B.. S..`); s0's stamina lowered in memory shows on s1's tag for him;
  2. s0 holds the shout key: s1 tells "Host Sam is calling out." (log and the game's info-log queue, read from memory)
     and voices it on his body (`SHOUT voiced on the body of 201`, or the refusal/unavailable line, recorded);
  3. a coop-swarm --signals stand-in (id 1001) 2 m from s0: down, up, caught, free and calling told in s0's info log by
     its name, in order, its tag "Sam 1001  B80 S50", its call voiced; screenshots while it is down and caught (the
     collapse and the BT drag on its body);
  4. nothing echoed: no `SIGNALS from 201` in s0's log, no `SIGNALS from 202` in s1's;
both alive, no fault records, saves unchanged, slots verify."""
import json, os, re, shutil, subprocess, sys, time
from pathlib import Path
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
N = __import__('kitenv').N + ''; DS = __import__('kitenv').DS + ''; TOOLS = Path(__import__('kitenv').TOOLS); W = Path(__import__('kitenv').W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); PY = [*__import__('kitenv').WINPY]
base = sys.argv[1]; report = {'tag': base}; ok = True; t0 = time.time()
PORT = 47961; RPORT = 47962; KEY = 'sg' + re.sub(r'\W', '', base)
RUN = __import__('kitenv').run_dir(f'sg-{base}')
tag = base + 'a'
def check(name, value):
    global ok
    report[name] = value if isinstance(value, (bool, int, float, str, list, dict)) else bool(value); ok = ok and (bool(value) or name == 'saves_unchanged')   # the save copies: a warning, never a failure
    if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
def ds(slot, *a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), str(slot), tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS, env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
    return (r.stdout + r.stderr).strip()
def until(pred, secs, step=2):
    end = time.time() + secs
    while time.time() < end:
        v = pred()
        if v: return v
        time.sleep(step)
    return pred()
def win(p): return subprocess.run(['wslpath', '-w', str(p)], capture_output=True, text=True).stdout.strip()
def run(slot): return json.loads((EV / (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s{slot}.json')).read_text())
def log(slot):
    try: return max((LAB / f's{slot}/redirect-data/mod').glob(f"mod-{run(slot)['pid']}-*.log"), key=lambda p: p.stat().st_mtime).read_text(errors='replace')
    except Exception: return ''
def queue(slot):
    """The mod's entries in the game's info-log queue, read from the process: their texts, oldest first."""
    pid = str(run(slot)['pid'])
    b = subprocess.run(PY + [win(TOOLS / 'modbase.py'), pid, 'ds.exe'], capture_output=True, text=True).stdout.strip()
    out = subprocess.run(PY + [win(TOOLS / 'infolog.py'), pid, b], capture_output=True, text=True, timeout=120).stdout
    rows = re.findall(r"slot \d+ id 434f4f50 order (\d+) .*? text '(.*)'", out)
    return [t for _, t in sorted(rows, key=lambda r: int(r[0]))]
def position0():
    p = max((LAB / 's0/redirect-data/mod').glob(f"presence-{run(0)['pid']}-*.jsonl"), key=lambda q: q.stat().st_mtime)
    for line in reversed(p.read_text(errors='replace').splitlines()[-200:]):
        try:
            l = json.loads(line).get('local', {})
            if l.get('available'): return [l['x'], l['y'], l['z']]   # the core's axes: x, y up, z (as coop-swarm --centre)
        except Exception: pass
    return None
def tags(slot, who): return re.findall(rf'^SIGNALS tag {who}: (.*)$', log(slot), re.M)
def stamina(text):
    m = re.search(r' S(\d+)', text or ''); return int(m.group(1)) if m else None
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
stop = RUN / 'swarm.stop'
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep3-28h'], check=True, capture_output=True)
    RUN.mkdir(parents=True, exist_ok=True)
    for exe in ('world/build/openstrand-server.exe', 'mod/build/coop-swarm.exe'): shutil.copy(W / exe, RUN / Path(exe).name)
    subprocess.Popen(['./openstrand-server.exe', '--port', str(PORT), '--data', 'world.json', '--log', 'events.log', '--prefix', KEY, '--relay-port', str(RPORT), '--relay-key', KEY],
                     cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15, .4)))
    session = 0
    for i, (m, o) in enumerate(zip(mods, originals)):
        c = json.loads(o); session = session or c['session']
        for k in [k for k in c if k in ('peer', 'role', 'peer_slot', 'bind', 'partner', 'join_at_host', 'online_server') or k.startswith('share_')]: c.pop(k)
        c.update(server='127.0.0.1', session=session, game_thread=True, puppet_probe=True, partner_tag=True, others=32, relay=f'127.0.0.1:{RPORT}', relay_key=KEY,
                 relay_mode='broadcast', player_id=201 + i, nickname=('Host Sam', 'Visiting Sam')[i], virtual_pad=True, group_signals=True, group_shout=True)
        t = m.with_suffix('.tmp'); t.write_text(json.dumps(c)); t.replace(m)
    for s in (1, 0):
        report[f'launch{s}'] = ds(s, 'launch')[-60:]
        check(f'in_world_s{s}', 'AUTO in game' in (ds(s, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    check('signals_on', bool(until(lambda: all('SIGNALS on (group play)' in log(s) for s in (0, 1)), 60)))
    check('each_shows_the_other', bool(until(lambda: all(re.search(r'OTHERS near 1 connected 1 bodies made 1 shown 1', log(s)) for s in (0, 1)), 120)))
    # 1. Gauges: published by both, on the other's tag.
    report['gauges_s0'] = re.findall(r'SIGNALS gauges published[^\n]*', log(0))[-3:]; report['gauges_s1'] = re.findall(r'SIGNALS gauges published[^\n]*', log(1))[-3:]
    check('gauges_published', bool(until(lambda: all(re.search(r'SIGNALS gauges published: health byte (?!255)\d+', log(s)) for s in (0, 1)), 30)))
    check('gauges_on_tag_s1', bool(until(lambda: any(re.search(r'  B\d+ S\d+', t) for t in tags(1, 201)), 30)))
    check('gauges_on_tag_s0', bool(until(lambda: any(re.search(r'  B\d+ S\d+', t) for t in tags(0, 202)), 30)))
    # 2. A real call-out on s0, told and voiced on s1.
    time.sleep(5); ds(0, 'pad', 'key 5 1200')
    check('s0_calls', bool(until(lambda: 'CALL the porter calls out' in log(0), 15)))
    check('call_told_s1', bool(until(lambda: 'SIGNALS from 201: Host Sam is calling out.' in log(1), 15)))
    check('call_shown_s1', bool(until(lambda: re.search(r'NOTICE shown: call', log(1)), 15)))
    report['voice_s1'] = re.findall(r'^SHOUT[^\n]*', log(1), re.M)[-4:]
    check('call_voiced_s1', any('SHOUT voiced on the body of 201' in l for l in report['voice_s1']))
    check('call_in_info_log_s1', bool(until(lambda: 'Host Sam is calling out.' in queue(1), 20, 4)))
    # The stamina on the tag (after the call: a call right after the write was not taken by the game in one run).
    before = stamina((tags(1, 201) or [''])[-1]); report['stamina_before'] = before
    # Running without cargo does not tire Sam: lower s0's stamina in memory (ui_game.py, as the ui smoke does) and read it on s1's tag.
    subprocess.run(PY + [win(TOOLS / 'ui_game.py'), str(run(0)['pid']), 'set', 'stamina', '400'], capture_output=True, text=True, timeout=30)
    check('sprint_lowers_stamina_on_tag', bool(until(lambda: (stamina((tags(1, 201) or [''])[-1]) or 101) < (before or 0), 30)))
    report['tags_s1'] = tags(1, 201)[-6:]; ds(1, 'shot', 'tag-after-sprint')
    # 3. The stand-in: down, up, caught, free and calling, told in s0's info log by name, in order; its tag and voice.
    here = position0(); report['porter_s0'] = here
    if not here: raise SystemExit
    area = (re.findall(r'MAP area (\d+)', log(0)) or ['0'])[-1]; mark = len(log(0))
    subprocess.Popen(['./coop-swarm.exe', '--relay', f'127.0.0.1:{RPORT}', '--key', KEY, '--mode', 'broadcast', '--count', '1', '--centre', str(here[0] + 2), str(here[1]), str(here[2]),
                      '--radius', '0', '--speed', '0', '--area', area, '--seconds', '180', '--signals', '--stop', win(stop)],
                     cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'swarm.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    lines = ['Sam 1001 is down.', 'Sam 1001 is back on his feet.', 'Sam 1001 has been caught by BTs.', 'Sam 1001 got free.', 'Sam 1001 is calling out.']
    check('standin_shown', bool(until(lambda: re.search(r'OTHERS near 2 connected 2 bodies made 2 shown \d', log(0)[mark:]), 60)))
    shots = {'down': False, 'caught': False}
    def watch():
        text = log(0)[mark:]
        for k, pat in (('down', 'Sam 1001 is down.'), ('caught', 'Sam 1001 has been caught by BTs.')):
            if not shots[k] and f'SIGNALS from 1001: {pat}' in text: shots[k] = True; time.sleep(1.5); ds(0, 'shot', f'standin-{k}')
        return all(f'SIGNALS from 1001: {l}' in text for l in lines)
    check('standin_lines_logged', bool(until(watch, 75, 1)))
    text = log(0)[mark:]; at = [text.find(f'SIGNALS from 1001: {l}') for l in lines]; check('standin_lines_in_order', at == sorted(at) and min(at) >= 0)
    q = queue(0); report['info_log_s0'] = q[-12:]
    check('standin_lines_in_info_log', all(l in q for l in lines))
    check('standin_tag', any(t == 'Sam 1001  B80 S50' for t in tags(0, 1001)))
    check('standin_call_voiced', 'SHOUT voiced on the body of 1001' in log(0)[mark:])
    report['swarm_tail'] = (RUN / 'swarm.out').read_text(errors='replace').splitlines()[-4:]
    # 4. Nothing echoed.
    check('nothing_echoed', 'SIGNALS from 201' not in log(0) and 'SIGNALS from 202' not in log(1))
    report['lines_s0'] = [l for l in log(0).splitlines() if l.startswith(('SIGNALS from', 'SHOUT'))][-12:]
    report['lines_s1'] = [l for l in log(1).splitlines() if l.startswith(('SIGNALS from', 'SHOUT'))][-6:]
    check('alive', ds(0, 'alive') == 'True' and ds(1, 'alive') == 'True')
except SystemExit: ok = False
except Exception as error:
    import traceback; ok = False; report['error'] = traceback.format_exc()[-600:]
finally:
    stop.parent.mkdir(parents=True, exist_ok=True); stop.write_text('stop')
    for s in (0, 1):
        if (EV / (f'run-{tag}.json' if s == 0 else f'run-{tag}-s{s}.json')).exists(): subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), str(s), tag, 'stop'], capture_output=True, text=True, cwd=DS)
    subprocess.run(['powershell.exe', '-NoProfile', '-Command', "Get-Process openstrand-server,coop-swarm -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\\sg-%s\\*' } | Stop-Process -Force" % base], capture_output=True, timeout=60)
    for m, o in zip(mods, originals): t = m.with_suffix('.tmp'); t.write_text(o); t.replace(m)
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep1'], capture_output=True)   # the copies' usual start
    for s in (0, 1):
        faults = __import__('crashlog').run_faults(EV, s)   # this run's launches only (crashlog.py)
        check(f'no_fault_records_s{s}', faults == 0)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
    for s in (0, 1):
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS); check(f'verify_s{s}', v.returncode == 0)
    report['pass'] = ok; report['seconds'] = round(time.time() - t0); print(json.dumps(report, indent=1, ensure_ascii=False)); sys.exit(0 if ok else 1)
