#!/usr/bin/env python3
"""Unattended driver for one disposable Death Stranding copy.
launch: existing launch gates (baseline, probes, enforce network) + COOP_THREAD_TRACE=1 + COOP_VIRTUAL_PAD=1 (DS_NO_PAD=1: without, for a player's own config) + COOP_BACKGROUND_FPS (DS_BACKGROUND_FPS, default 2; 0 = off)
+ COOP_MUTE_AUDIO=1 + COOP_EXIT_TRACE=1 (DS_TEST_QUIET=0 leaves them off).
Input only through the mod's stamp-guarded pad.script; stop only by recorded process identity.
Usage: ds.py SLOT TAG launch|enter|pad LINE...|wait REGEX SECS|log [N]|shot NAME|crowd N|alive|stop [--defer-verification]"""
import json, os, re, subprocess, sys, time
import smokelib
from pathlib import Path
import os as _o; DS = _o.environ.get('DS_LAB', __import__('kitenv').DS+'')
sys.path.insert(0, DS)
N = Path(__import__('kitenv').N+'')
EV = Path(str(N) + '-live'); TOOLS = Path(__import__('kitenv').TOOLS); LAB = __import__('kitenv').LAB
slot, tag, cmd, args = int(sys.argv[1]), sys.argv[2], sys.argv[3], sys.argv[4:]
import epiccopy   # DS_EPIC_SLOT: the Epic Games Store copy stands in for this copy (epiccopy.py)
import xboxcopy   # DS_XBOX_SLOT: the Xbox app's copy stands in for this copy (xboxcopy.py)
EPIC = epiccopy.is_epic(slot)
XBOX = xboxcopy.is_xbox(slot)
inst = epiccopy.folder(slot)
# pairs: s0/s1, s2/s3; DS_PEERS=0,1 names the other copies of a larger run (trio.py: s0 s1 s2)
peers = [LAB / f's{p}' for p in os.environ['DS_PEERS'].split(',') if p] if os.environ.get('DS_PEERS') else [LAB / f's{slot ^ 1}']
run_file = EV / (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s{slot}.json')
win = smokelib.win
def run(): return json.loads(run_file.read_text())
def stamp(): r = run(); return f"{r['pid']}-{r['created']:016x}"
def modlog(): return inst / 'redirect-data' / 'mod' / f'mod-{stamp()}.log'
_tails = {}
def tail():
    """The incremental reader of this copy's current mod log (smokelib.LogTail: only appended bytes are read per call)."""
    p = modlog()
    if p not in _tails: _tails[p] = smokelib.LogTail(p)
    return _tails[p]
def text():
    try: return tail().take()
    except OSError: return ''
def liveness(exact=False):
    """True/False as Windows answered for the recorded game; None if Windows could not be asked (WSL interop failing,
    each way retried). exact: first by pid + creation time + image through the Windows helper (tasklist only knows
    pid and image name; the helper also tells an exited process whose object is still held open from a live one)."""
    import winproc
    from redirect_support import Bridge
    asks = [lambda: (Bridge().status(run_file) or {}).get('alive'),
            lambda: winproc.running(run()['pid'], run().get('image', 'ds.exe').replace('\\', '/').split('/')[-1])]
    for ask in (asks if exact else asks[::-1]):
        v = ask()
        if v is not None: return v
    return None
def alive(): return liveness() is not False   # loops end only when Windows said the game is gone
def command(name, body):
    target = inst / 'redirect-data' / 'mod' / name
    deadline = time.time() + 10
    while target.exists() and time.time() < deadline: time.sleep(.1)
    if target.exists(): raise SystemExit(f'{name} still pending; mod not ticking?')
    tmp = target.with_suffix('.tmp'); tmp.write_text(body); tmp.replace(target)
ALIVE_EVERY = 5.0   # Windows is asked (tasklist, ~0.11 s) this often, not on every 0.5 s pass
def wait(pattern, secs, start=0):
    deadline = time.time() + secs; rx = re.compile(pattern); asked = 0.0; scanned = False
    while time.time() < deadline:
        try: t = tail(); full = t.read()
        except OSError: t, full = None, ''
        if t is None or t.changed or not scanned:   # nothing appended since the last scan: the same answer
            m = rx.search(full[start:]); scanned = True
            if t is not None: t.changed = False
            if m: return m.group(0)
        if time.time() - asked >= ALIVE_EVERY:
            asked = time.time()
            if not alive(): raise SystemExit('game exited')
        time.sleep(.5)
    return None
def pad(lines): command('pad.script', f'pad {stamp()}\n' + ''.join(l + '\n' for l in lines))
def keys(steps):
    # Scripted input (kitinput.py): no window focus, nothing through the desktop. DS_REAL_KEYS=1 forces SendInput.
    import kitinput
    lines = None if os.environ.get('DS_REAL_KEYS') == '1' else kitinput.scripted(steps)
    if lines is not None:
        if not lines: return 'ok'
        start = len(text()); pad(lines)
        return 'ok' if wait('PAD script finished', kitinput.duration_ms(lines) / 1000 + 15, start) else 'ABORT: pad script did not finish'
    r = subprocess.run([*__import__('kitenv').WINPY, win(TOOLS / 'keys.py'), str(run()['pid']), *steps], capture_output=True, text=True, timeout=120)
    return (r.stdout + r.stderr).strip()
def region(box):
    r = subprocess.run([*__import__('kitenv').WINPY, win(TOOLS / 'shot.py'), str(run()['pid']), '-', box], capture_output=True, text=True, timeout=60)
    try: return tuple(int(v) for v in r.stdout.strip().split(','))
    except ValueError: return (0, 0, 0)
def shot(name):
    out = EV / f'{tag}-{name}.png'
    # A covered copy needs PrintWindow (a screen copy shows whatever is on top); DS_SHOT_SCREEN=1 forces the screen copy.
    env = dict(os.environ, SHOT_PRINTWINDOW='0' if os.environ.get('DS_SHOT_SCREEN') == '1' else '1', WSLENV='SHOT_PRINTWINDOW')
    r = subprocess.run([*__import__('kitenv').WINPY, win(TOOLS / 'shot.py'), str(run()['pid']), win(out), '2'], capture_output=True, text=True, timeout=60, env=env)
    print(r.stdout.strip() or r.stderr[-300:], out)
if cmd == 'launch':
    if run_file.exists(): raise SystemExit(f"tag '{tag}' was used before in this evidence folder ({run_file.name}): pick a new tag")
    if os.environ.get('DSKIT_FAST') == '1':   # fast timers (fast.py): the mod reads mod.json once, at launch
        import fast
        problems = fast.preflight(__import__('kitenv').W, [inst / 'redirect-data' / 'mod' / 'mod.dll'])
        if problems: raise SystemExit('fast timers: ' + '; '.join(problems))
        fast.switch_on(inst / 'redirect-data' / 'mod' / 'mod.json')
    import addconfig   # DSKIT_ADD_CONFIG, DSKIT_PLAYER: features run together in a smoke that was written for one of them
    added, kept = addconfig.apply(inst / 'redirect-data' / 'mod' / 'mod.json', folder=EV)
    if added or kept: print('mod.json: added ' + json.dumps(added) + ', the smoke\'s own kept ' + json.dumps(kept), file=sys.stderr)
    if EPIC:   # the Epic copy: started through DS_EPIC_START with a kit copy's isolation, no kit gates (epiccopy.py)
        r = epiccopy.launch(slot, run_file, dict(kv.split('=', 1) for kv in os.environ.get('DS_EXTRA_ENV', '').split(',') if kv))
        print(json.dumps({k: r[k] for k in ('pid', 'created', 'run_file')})); sys.exit(0)
    if XBOX:   # the Xbox app's copy: a start ticket with a kit copy's isolation, started through the shell (xboxcopy.py)
        r = xboxcopy.launch(slot, run_file)
        print(json.dumps({k: r[k] for k in ('pid', 'created', 'run_file')})); sys.exit(0)
    import launch_instance
    from common import load_profile
    original = launch_instance.redirect_env
    launch_instance.redirect_env = lambda profile, instance: dict(original(profile, instance), COOP_THREAD_TRACE='1', **({} if os.environ.get('DS_NO_PAD') == '1' else dict(COOP_VIRTUAL_PAD='1')), COOP_BACKGROUND_FPS=os.environ.get('DS_BACKGROUND_FPS', '2'), **__import__('redirect_support').quiet_env(), **dict(kv.split('=',1) for kv in os.environ.get('DS_EXTRA_ENV','').split(',') if kv))
    r = launch_instance.launch(load_profile(), inst, peers, N.parent / (N.name + '-save-before.json'), run_file)
    print(json.dumps({k: r[k] for k in ('pid', 'created', 'run_file')}))
elif cmd == 'enter':
    # Press A every 3 s until the porter's pose is readable (title, menus, offline notice, Continue, load).
    deadline = time.time() + float(args[0] if args else 420)
    while time.time() < deadline:
        if 'POSE available' in text(): print('in gameplay'); break
        if not alive(): raise SystemExit('game exited')
        pad(['press A 150', 'wait 2800']); time.sleep(3.2)
    else: print('timeout; last log:', text()[-800:])
elif cmd == 'keys': print(keys(args))
elif cmd == 'kenter':
    # Screen-driven: Enter on the title menu once, then Enter whenever the cyan OK button of a notice shows.
    # Done when the porter's pose is readable and no notice has shown for 20 s.
    deadline = time.time() + 420; menu_sent = False; quiet = None
    while time.time() < deadline:
        if not alive(): raise SystemExit('game exited')
        keys(['focus'])   # the probe reads the screen, so this copy must be on top
        r, g, b = region('0.445,0.67,0.555,0.71')
        if r < 40 and g > 120 and b > 160:
            print('notice -> Enter', keys(['focus', 'tap:ENTER']), flush=True); quiet = None; time.sleep(3); continue
        t = text()
        if t.rstrip().endswith('reason=manager null'):
            # Still on the title menu: Enter again every 10 s (an early press is ignored while it fades in).
            if not menu_sent or time.time() - menu_sent > 10:
                time.sleep(0 if menu_sent else 8); print('menu -> Enter', keys(['focus', 'tap:ENTER']), flush=True); menu_sent = time.time()
            time.sleep(1.5); continue
        if 'POSE available' in t and t.rstrip().splitlines()[-1].startswith('POSE available'):
            quiet = quiet or time.time()
            if time.time() - quiet > 45: print('in gameplay'); break
        time.sleep(1.5)
    shot('entered')
elif cmd == 'pad': pad(args)
elif cmd == 'wait': print(wait(args[0], float(args[1])))
elif cmd == 'log': print('\n'.join(text().splitlines()[-int(args[0] if args else 30):]))
elif cmd == 'shot': shot(args[0])
elif cmd == 'crowd': command('puppet.double', f'crowd {args[0]} {stamp()}\n')   # the mod's lab crowd: N more Sams around the porter
elif cmd == 'cmd': command(args[0], ' '.join(args[1:]+[stamp()]) + '\n')   # cmd FILE VERB [ARG..]
elif cmd == 'alive':   # True only when Windows confirmed the recorded game runs; 'unknown' fails a == 'True' check too
    v = liveness(exact=True); print('unknown: Windows could not be asked' if v is None else v)
elif cmd == 'stop':
    # Keep the text of any dialog the game shows (a crash report) before it is stopped.
    try:
        d = subprocess.run([*__import__('kitenv').WINPY, win(TOOLS / 'dialog.py'), str(run()['pid'])], capture_output=True, text=True, timeout=30).stdout.strip()
        if d: (EV / f'{tag}-s{slot}-dialog.txt').write_text(d + '\n'); print('DIALOG saved', EV / f'{tag}-s{slot}-dialog.txt')
    except Exception as e: print('dialog check failed:', e)
    if EPIC: print(json.dumps(epiccopy.stop(run_file))[:600]); sys.exit(0)
    if XBOX: r = xboxcopy.stop(run_file); print(json.dumps(r)[:600]); sys.exit(0 if r.get('ok') else 1)
    from stop_instance import stop
    from common import load_profile
    # --defer-verification: the grouped ending stops every copy at once and verifies them once afterwards.
    defer = '--defer-verification' in args
    print(json.dumps(stop(load_profile(), run_file, verify=not defer, compare_saves=not defer))[:600])
