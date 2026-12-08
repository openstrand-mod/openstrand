#!/usr/bin/env python3
"""A framed look at the partner's body, not a pass/fail regression. Usage: partnerview.py TAG SHOT_SECONDS.. -- PARTNER_ARGS..
One copy (s0, Episode 1 baseline, the play setup: partner own, gear, notices) and the stand-in partner 2.5 m beside the
porter with PARTNER_ARGS (e.g. --flag 2 10 30, --down 10 30). The camera is turned onto the partner (a fixed recipe
for this save's start), the porter is kept from sitting down by himself (a small mouse nudge every 12 s, which does
not move the view), and a picture is taken at each SHOT_SECONDS after the partner connected. The pictures and a
contact sheet of the first four (TAG-montage.png) are in the evidence folder; the copy is stopped at the end.
Read the pictures: what does the body do while the partner reports that state?
Optional environment: PARTNERVIEW_SAVE (baseline, default ep1), PARTNERVIEW_GOTO "X Y Z" (puppet.ride goto first),
PARTNERVIEW_TURN (mouse units turned before the shots, default the Episode 1 recipe 4300)."""
import json, os, re, subprocess, sys, time
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS); W = Path(kitenv.W)
LAB = kitenv.LAB; EV = Path(N + '-live')
tag = sys.argv[1]; split = sys.argv.index('--') if '--' in sys.argv else len(sys.argv)
shots_at = sorted(float(x) for x in sys.argv[2:split]); partner_args = sys.argv[split + 1:]
win = lambda p: subprocess.check_output(['wslpath', '-w', str(p)], text=True).strip()
def ds(*a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), '0', tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
                       env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
    return (r.stdout + r.stderr).strip()
M = LAB / 's0/redirect-data/mod/mod.json'; original = M.read_text(); stop = EV / f'partner-{tag}.stop'; log = EV / f'partner-{tag}.log'; launched = False
try:
    SAVE = os.environ.get('PARTNERVIEW_SAVE', 'ep1')
    subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', SAVE], check=True, capture_output=True)
    c = json.loads(original); c.update(partner='own', partner_gear=True, notices=True, game_thread=True, puppet_probe=True)
    tmp = M.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(M)
    ds('launch'); launched = True
    if 'AUTO in game' not in (ds('wait', 'AUTO in game', '240') or ''): raise SystemExit('s0 did not reach the world')
    time.sleep(10)
    if os.environ.get('PARTNERVIEW_GOTO'):
        ds('cmd', 'puppet.ride', 'on'); time.sleep(3); ds('cmd', 'puppet.ride', 'goto', *os.environ['PARTNERVIEW_GOTO'].split()); time.sleep(8)
    stop.unlink(missing_ok=True); last = max(shots_at) if shots_at else 10
    subprocess.Popen([str(W / 'mod/build/coop-partner.exe'), '--slot', '1', '--peer-slot', '0', '--role', 'client', '--session', str(c['session']), '--seconds', str(int(last + 25)),
                      '--stop', win(stop), '--follow', '--offset', '2.5', '0', '0', *partner_args],
                     stdout=log.open('w'), stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, cwd='/mnt/c', start_new_session=True)
    end = time.time() + 60
    while time.time() < end and 'HANDSHAKE' not in (log.read_text(errors='replace') if log.exists() else ''): time.sleep(.5)
    t0 = time.time()
    turn = int(os.environ.get('PARTNERVIEW_TURN', '4300'))
    while turn > 0: ds('pad', f'mouse {min(turn, 1300)} 0 500'); turn -= 1300; time.sleep(1.2)
    nudged = time.time(); names = []
    for i, at in enumerate(shots_at):
        while time.time() - t0 < at:
            if time.time() - nudged > 12: ds('pad', 'mouse 60 0 150', 'mouse -60 0 150'); nudged = time.time()
            time.sleep(.3)
        ds('shot', f'g{i}'); names.append(f'{tag}-g{i}.png'); print(f'shot {i} at {time.time() - t0:.1f} s')
    print('partner log:', ' | '.join(l for l in log.read_text(errors='replace').splitlines() if not l.startswith('STATUS'))[-400:])
    if len(names) >= 4:
        subprocess.run(['python3', '-B', str(TOOLS / 'montage.py'), str(EV / tag), '0', '1', '2', '3'], capture_output=True, timeout=300)
        print('contact sheet:', EV / f'{tag}-montage.png')
    print('alive:', ds('alive'))
finally:
    stop.write_text('stop\n')
    if launched: print('stop:', ds('stop')[-70:])
    tmp = M.with_suffix('.tmp'); tmp.write_text(original); tmp.replace(M)
    subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', 'ep1'], capture_output=True)
