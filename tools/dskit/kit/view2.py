#!/usr/bin/env python3
"""Visual review of the partner, not a pass/fail regression. Usage: view2.py TAG [BASELINE] [EXTRA_JSON]
Two copies in the play setup (BASELINE ep1 by default; ep3-28h has cargo and vehicles). s0 walks to a spot 5 m in
front of s1's camera, turns to face it and then stands, walks across, sprints back, crouch-walks and jumps; at each
moment a picture of s1's view is saved (TAG-view-N-WHAT.png in the evidence folder; s0's own view once for
comparison). Both copies are stopped at the end; saves and slots are checked as in the regressions.
Read the pictures: is the partner where he should be, dressed, animated like the real porter beside him?"""
import json, math, os, subprocess, sys, time
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live')
tag = sys.argv[1]; base = sys.argv[2] if len(sys.argv) > 2 else 'ep1'; extra = json.loads(sys.argv[3]) if len(sys.argv) > 3 else {}
def ds(slot, *a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), str(slot), tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
                       env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
    return (r.stdout + r.stderr).strip()
def run(slot): return json.loads((EV / (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s1.json')).read_text())
def last(slot):
    logs = list((LAB / f's{slot}/redirect-data/mod').glob(f"presence-{run(slot)['pid']}-*.jsonl"))
    for line in reversed(max(logs, key=lambda p: p.stat().st_mtime).read_text(errors='replace').splitlines()[-20:]) if logs else []:
        try: return json.loads(line)
        except Exception: pass
    return None
def until(pred, secs, step=1.0):
    end = time.time() + secs
    while time.time() < end:
        v = pred()
        if v: return v
        time.sleep(step)
    return None
shots = []
def shot(slot, name):
    ds(slot, 'shot', name); shots.append(str(EV / f'{tag}-{name}.png'))
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]; started = []
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, base], check=True, capture_output=True)
    for m, o, nick in zip(mods, originals, ('Higgs', 'Fragile')):
        c = json.loads(o); c.update(partner='own', partner_gear=True, partner_tag=True, carry_visual=True, nickname=nick, game_thread=True, puppet_probe=True); c.update(extra)
        tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    for s in (0, 1):
        ds(s, 'launch'); started.append(s)
        if 'AUTO in game' not in (ds(s, 'wait', 'AUTO in game', '240') or ''): raise SystemExit(f's{s} did not reach the world')
    if not until(lambda: ((last(0) or {}).get('remote') or {}).get('visible') and ((last(1) or {}).get('remote') or {}).get('visible'), 90): raise SystemExit('the copies do not see each other')
    time.sleep(8)
    me = last(1)['local']; yaw = math.radians(me['yaw_deg'])
    tx, ty = me['x'] + 5 * math.sin(yaw), me['z'] + 5 * math.cos(yaw)
    walk = subprocess.run(['python3', '-B', str(TOOLS / 'walkto.py'), '0', tag, f'{tx:.2f}', f'{ty:.2f}', '0.8', f'{(me["yaw_deg"] + 180) % 360:.0f}'],
                          capture_output=True, text=True, timeout=300)
    print('s1 at', round(me['x'], 2), round(me['z'], 2), 'yaw', round(me['yaw_deg']), '| s0 walked:', walk.stdout.strip()[-110:])
    time.sleep(1.5); shot(1, 'view-1-stand'); shot(0, 'view-1-own-view')
    for n, what, lines, wait in ((2, 'walk', ['key A 1800'], .9), (3, 'sprint', ['key D+SHIFT 1800'], .9), (4, 'crouch', ['tap C', 'wait 600', 'key A 1500'], 1.9),
                                 (5, 'jump', ['tap C', 'wait 600', 'tap SPACE 200'], 1.45), (6, 'after', ['wait 100'], 2.0)):
        ds(0, 'pad', *lines); time.sleep(wait); shot(1, f'view-{n}-{what}'); time.sleep(2.2)
finally:
    for s in (1, 0):
        if s in started: print(f'stop s{s}:', ds(s, 'stop')[-70:])
    for m, o in zip(mods, originals): tmp = m.with_suffix('.tmp'); tmp.write_text(o); tmp.replace(m)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', '5'], capture_output=True, text=True, cwd=DS)
    print('saves unchanged:', '"changes": []' in saves.stdout and saves.returncode == 0)
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, 'ep1'], capture_output=True)
    print('\n'.join(shots))
