#!/usr/bin/env python3
"""One launcher_ui.py call in a copy's isolation environment, .
Usage: launcherpair.py SLOT OP [JSON|-]   OP start takes {args:[..]} (exe, --dev-direct, --game-dir, --data-dir added).
The launcher is the copy in LAUNCHERPAIR_DIR (a Windows folder as WSL sees it). Control ids by name: "id": "StyleOwn" (launcher/main.cpp of DS_MOD, or ids.json here)."""
import json, os, re, subprocess, sys
from pathlib import Path
KIT = Path(__file__).resolve().parent
sys.path.insert(0, str(KIT)); sys.path.insert(0, str(KIT.parent))
import kitenv
from common import load_profile
from redirect_support import redirect_env
slot, op = int(sys.argv[1]), sys.argv[2]
a = json.loads(sys.stdin.read() if len(sys.argv) > 3 and sys.argv[3] == '-' else sys.argv[3] if len(sys.argv) > 3 else '{}')
win = lambda p: subprocess.check_output(['wslpath', '-w', str(p)], text=True).strip()
D = Path(os.environ['LAUNCHERPAIR_DIR']); inst = kitenv.LAB / f's{slot}'
ids = json.loads((D / 'ids.json').read_text())
one = lambda v: ids[v] if isinstance(v, str) and v in ids else v
if 'id' in a: a['id'] = one(a['id'])
for k in ('texts', 'visible', 'lists', 'combos', 'ids'):
    if k in a: a[k] = [one(v) for v in a[k]]
env = redirect_env(load_profile(), inst)
# what ds.py adds to a copy's own start: the test proxy refuses a game_thread config without the observer hooks
env.update(COOP_THREAD_TRACE='1', COOP_BACKGROUND_FPS='2')
if op == 'start':
    a['exe'] = win(D / 'openstrand.exe')
    a['args'] = ['--dev-direct', '--game-dir', win(inst), '--data-dir', win(inst)] + a.get('args', [])
if op == 'kill': a['exe'] = win(D / 'openstrand.exe')
if os.environ.get('LAUNCHERPAIR_PLAYER') == '1':   # the installed player launcher, as a player starts it: no switches, no copy's environment
    env = {}; exe = win(kitenv.dsconfig.local_appdata() / 'OpenStrand' / 'app' / 'openstrand.exe')
    if op == 'start': a['exe'] = exe; a['args'] = [x for x in a['args'] if x not in ('--dev-direct', '--game-dir', '--data-dir', win(inst))]
    if op == 'kill': a['exe'] = exe
full = dict(os.environ, **env, WSLENV=':'.join(filter(None, [os.environ.get('WSLENV', '')] + list(env))))
r = subprocess.run([*kitenv.WINPY, win(KIT / 'launcher_ui.py'), op], input=json.dumps(a).encode(), capture_output=True, timeout=90, env=full, cwd='/mnt/c')
out = r.stdout.decode('utf-8') or json.dumps(dict(error=r.stderr.decode(errors='replace')[-400:]))
names = {str(v): k for k, v in ids.items()}
try:
    d = json.loads(out)
    for k in ('texts', 'visible', 'lists', 'combos', 'checked'):
        if isinstance(d.get(k), dict): d[k] = {names.get(i, i): v for i, v in d[k].items()}
    out = json.dumps(d, ensure_ascii=False, indent=1 if op in ('popup', 'snapshot') else None)
except ValueError: pass
print(re.sub(r'DSG-[0-9A-Z-]+', 'DSG-<redacted>', out))
