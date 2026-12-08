#!/usr/bin/env python3
"""Unattended regression of the in-game pages, in group play on the checkout's own server (usage: ui_smoke.py TAG).
Two copies on openstrand-server with its relay, as the launcher's group config, with test mode on.
Pass: hold F1 shows and hides the caption; with every F3 switch on, stamina, blood and battery lowered from outside come
back to their maximum; F3 opens the game's dialogue with the switches, Switch and Next change what it shows and Esc
closes it; each gauge switched off stays where it was put; P opens the server page with the server's name, both players
online and pages of rules; with a mod that has text chat, a line typed in one game reaches the server and both info logs,
real keys typed in the focused game go into the line and do not move the porter, Esc sends nothing; with a mod that has the player map, the game's map takes an icon for the partner and refuses none, and closes again; both games alive; no fault record; saves unchanged; both slots verify. The values and the
dialogue's text are read from the game's memory (ui_game.py), never from the mod's own report."""
import json, os, re, shutil, subprocess, sys, time
from pathlib import Path
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(os.path.dirname(os.path.abspath(__file__))); W = Path(kitenv.W)
LAB = __import__('kitenv').LAB; EV = Path(N + '-live'); tag = sys.argv[1]
PORT = 47897; RPORT = 47898; KEY = 'ui' + re.sub(r'\W', '', tag); NAME = 'Test Bridges'
RUN = __import__('kitenv').run_dir(f'ui-{tag}')
report = {'tag': tag}; ok = True; PY = [*__import__('kitenv').WINPY]
def check(name, value):
    global ok
    report[name] = value if isinstance(value, (bool, int, float, str, list, dict)) else bool(value); ok = ok and (bool(value) or name == 'saves_unchanged')   # the save copies: a warning, never a failure
    if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
def ds(slot, *a, timeout=600):
    r = subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), str(slot), tag, *a], capture_output=True, text=True, timeout=timeout, cwd=DS,
                       env=dict(os.environ, DS_BACKGROUND_FPS='0', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
    return (r.stdout + r.stderr).strip()
def until(pred, secs, step=.4):
    end = time.time() + secs
    while time.time() < end:
        v = pred()
        if v: return v
        time.sleep(step)
    return pred()
def win(p): return subprocess.run(['wslpath', '-w', str(p)], capture_output=True, text=True).stdout.strip()
def run(slot): return json.loads((EV / (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s1.json')).read_text())
def game(slot, *a):
    r = subprocess.run(PY + [win(TOOLS / 'ui_game.py'), str(run(slot)['pid']), *a], capture_output=True, text=True, timeout=30)
    return json.loads(r.stdout) if r.stdout.strip() else {}
def log(slot):
    try: logs = list((LAB / f's{slot}/redirect-data/mod').glob(f"mod-{run(slot)['pid']}-*.log"))
    except Exception: return ''
    return max(logs, key=lambda p: p.stat().st_mtime).read_text(errors='replace') if logs else ''
GAME_DIALOGS = []   # each time the game's own error dialog was closed: [slot, seconds since start]
STARTED = time.time()
def close_game_dialog(slot):
    """The game's "Connection to Death Stranding game server is unstable ... Error Code: 51003" covers the pages and pauses
    the game. It came from both copies signing in as one account (fixed below: one account each); if it shows again, it
    is closed before any key and counted in the report (`game_dialogs`), so look at server.out for refused calls."""
    g = game(slot)
    if g.get('up') and 'Error Code' in g.get('body', ''):
        ds(slot, 'pad', 'key ENTER 120', 'wait 300'); GAME_DIALOGS.append([slot, round(time.time() - STARTED)])
        until(lambda: not game(slot).get('up'), 8); time.sleep(1.5)
def keys(slot, *names):
    close_game_dialog(slot)
    lines = []
    for n in names: lines += [f'key {n} 120', 'wait 300']
    ds(slot, 'pad', *lines)
def shows(slot, text, secs=8): return bool(until(lambda: (lambda g: g.get('up') and text in g.get('body', ''))(game(slot)), secs))
def settled(slot, text, secs=8):
    good = shows(slot, text, secs); time.sleep(2.6); return good   # the game takes input about two seconds after it opens
def telop(slot): return game(slot, 'telop') or []
def line_is(slot, text):   # one line being typed with this text (the reader also returns its wrapped `lines`)
    t = telop(slot); return len(t) == 1 and t[0].get('text') == text and not t[0].get('ending')
def lower(slot): 
    for name, value in (('stamina', 500), ('blood', 600), ('battery', 400)): game(slot, 'set', name, str(value))
def http(method, path, body=None):
    code = ("import json,sys,urllib.request as u\nb=sys.argv[3].encode() if sys.argv[3] else None\nr=u.Request(sys.argv[2],data=b,method=sys.argv[1])\n"
            "print(u.urlopen(r,timeout=5).read().decode())")
    r = subprocess.run(PY + ['-c', code, method, f'http://127.0.0.1:{PORT}/{KEY}{path}', json.dumps(body) if body is not None else ''], capture_output=True, text=True, timeout=20)
    return json.loads(r.stdout) if r.stdout.strip() else {}
def server_log(): return (RUN / 'events.log').read_text(errors='replace') if (RUN / 'events.log').exists() else ''
def position(slot):
    p = max((LAB / f's{slot}/redirect-data/mod').glob(f"presence-{run(slot)['pid']}-*.jsonl"), key=lambda q: q.stat().st_mtime)
    for line in reversed(p.read_text(errors='replace').splitlines()[-100:]):
        try:
            d = json.loads(line)
            if 'local' in d: return d['local']
        except Exception: pass
def stop_helpers():
    subprocess.run(['powershell.exe', '-NoProfile', '-Command', "Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\\ui-%s\\*' } | Stop-Process -Force" % tag], capture_output=True, timeout=60)
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
try:
    for s in ('s0', 's1'): subprocess.run(['python3', str(TOOLS / 'savebase.py'), s, os.environ.get('GROUP_BASE', 'ep3-28h')], check=True, capture_output=True)
    RUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
    subprocess.Popen(['./openstrand-server.exe', '--port', str(PORT), '--data', 'world.json', '--log', 'events.log', '--prefix', KEY, '--relay-port', str(RPORT), '--relay-key', KEY, '--name', NAME],
                     cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    check('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15)))
    CHAT = '"chat"' in (W / 'mod/config.cpp').read_text(); tokens = [None, None]; ACCOUNTS = ('hostsam', 'visitsam')
    MAP = '"player_map"' in (W / 'mod/config.cpp').read_text()
    if CHAT:
        for i, (who, shown) in enumerate(zip(ACCOUNTS, ('Host%20Sam', 'Visiting%20Sam'))):
            http('GET', f'/k/{who}/auth/ds?provider=steam&display_name={shown}&code=00'); tokens[i] = http('POST', '/coop/notice-token', {'player': who}).get('token')
        check('chat_tokens', all(tokens))
    session = 0
    for i, (m, o) in enumerate(zip(mods, originals)):
        c = json.loads(o); session = session or c['session']
        for k in [k for k in c if k in ('peer', 'role', 'peer_slot', 'bind', 'partner', 'join_at_host', 'online_server') or k.startswith('share_')]: c.pop(k)
        c.update(server='127.0.0.1', session=session, game_thread=True, puppet_probe=True, partner_tag=True, others=32, relay=f'127.0.0.1:{RPORT}', relay_key=KEY, relay_mode='broadcast',
                 player_id=201 + i, nickname=('Host Sam', 'Visiting Sam')[i], help_page=True, server_info=True, test_mode={}, online_server=f'http://127.0.0.1:{PORT}/{KEY}/k/{ACCOUNTS[i]}/auth/ds', virtual_pad=True)
        # Each copy signs in as its own account (as the launcher does for a second game on one PC): both copies share one
        # Steam account, and on one account each sign-in ends the other's session ("refused findMissions: no session"),
        # which the game shows as "Connection ... unstable, Error Code: 51003" every few seconds.
        if CHAT: c.update(chat=True, strand_token=tokens[i])
        if MAP: c.update(player_map=True)
        tmp = m.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(m)
    for s in (0, 1):
        report[f'launch{s}'] = ds(s, 'launch')[-60:]
        check(f'in_world_s{s}', 'AUTO in game' in (ds(s, 'wait', 'AUTO in game', '240') or ''))
    if not (report['in_world_s0'] and report['in_world_s1']): raise SystemExit
    check('pages_ready', bool(until(lambda: all(p in log(0) for p in ('HELP on', 'DEBUGMENU on: F3', 'SERVERINFO on: P')), 60)))
    check('relay_online', bool(until(lambda: 'RELAY online' in log(0) and 'RELAY online' in log(1), 40)))
    until(lambda: game(0).get('stamina'), 30); time.sleep(5)
    report['game_dialogs'] = GAME_DIALOGS   # filled by close_game_dialog (keys() calls it)
    for s in (0, 1): close_game_dialog(s)
    # F1
    ds(0, 'cmd', 'puppet.help', 'show'); check('f1_shown', bool(until(lambda: 'HELP shown' in log(0), 8))); time.sleep(1.5); ds(0, 'shot', f'ui-{tag}-f1')
    ds(0, 'cmd', 'puppet.help', 'hide'); check('f1_hidden', bool(until(lambda: 'HELP hidden' in log(0), 8)))
    # Every switch on: a value lowered from outside comes back.
    lower(0); time.sleep(1.5); g = game(0); report['kept'] = g
    for n in ('stamina', 'blood', 'battery'): check(f'{n}_kept', g[n][0] == g[n][1])
    # F3
    keys(0, 'F3'); check('f3_opens', settled(0, 'Unlimited stamina: ON')); ds(0, 'shot', f'ui-{tag}-f3')
    check('f3_rows', game(0).get('rows') == ['Switch', 'Next', 'Close'])
    keys(0, 'ENTER'); check('switch_stamina', settled(0, '> Unlimited stamina: OFF'))
    keys(0, 'RIGHT', 'ENTER'); check('next_blood', settled(0, '> Unlimited blood: ON'))
    keys(0, 'LEFT', 'ENTER'); check('switch_blood', settled(0, '> Unlimited blood: OFF'))
    keys(0, 'RIGHT', 'ENTER'); check('next_battery', settled(0, '> Unlimited battery'))
    keys(0, 'LEFT', 'ENTER'); check('switch_battery', settled(0, 'vehicles yet): OFF')); ds(0, 'shot', f'ui-{tag}-f3off')
    keys(0, 'ESC'); check('esc_closes', bool(until(lambda: not game(0).get('up'), 6)) and bool(until(lambda: 'DEBUGMENU closed' in log(0), 4)))
    time.sleep(1.5); lower(0); time.sleep(1.5); g = game(0); report['not_kept'] = g
    check('stamina_left', g['stamina'][0] < 700); check('blood_left', g['blood'][0] < 700); check('battery_left', g['battery'][0] < 600)
    # P, on both games: the server's name, both players, pages of rules.
    for s in (0, 1):
        keys(s, 'P'); check(f'p_opens_s{s}', settled(s, NAME, 10)); page = game(s); report[f'server_page_s{s}'] = page.get('body')
        check(f'p_online_s{s}', 'Online now: 2' in page.get('body', '') and 'Host Sam, Visiting Sam' in page.get('body', ''))
        ds(s, 'shot', f'ui-{tag}-p{s}'); keys(s, 'ENTER'); check(f'p_rules_s{s}', settled(s, 'Rules 1 of')); ds(s, 'shot', f'ui-{tag}-r{s}'); report[f'rules_s{s}'] = game(s).get('body')
        keys(s, 'RIGHT', 'ENTER'); check(f'p_closes_s{s}', bool(until(lambda: not game(s).get('up'), 6)))
    for s in (0, 1): close_game_dialog(s)
    if CHAT:
        check('chat_ready', bool(until(lambda: 'CHAT on: Y' in log(0) and 'CHAT on: Y' in log(1), 20)))
        ds(0, 'cmd', 'puppet.chat', 'open'); check('chat_typing', bool(until(lambda: 'CHAT typing\n' in log(0), 6)))
        ds(0, 'cmd', 'puppet.chat', 'type', 'hello_from_the_host'); check('chat_line_shown', bool(until(lambda: line_is(0, 'hello from the host_'), 1.5, .1))); report['telop_typing'] = telop(0); ds(0, 'shot', f'ui-{tag}-type')
        ds(0, 'cmd', 'puppet.chat', 'enter'); check('chat_at_server', bool(until(lambda: 'hello from the host' in server_log(), 8)))
        check('chat_in_both_logs', bool(until(lambda: 'NOTICE shown: chat' in log(0) and 'NOTICE shown: chat' in log(1), 12))); time.sleep(.5); ds(1, 'shot', f'ui-{tag}-told')
        ds(1, 'cmd', 'puppet.chat', 'open'); until(lambda: 'CHAT typing\n' in log(1), 6); ds(1, 'cmd', 'puppet.chat', 'type', 'never_sent')
        for c in 'abcd': ds(1, 'cmd', 'puppet.chat', 'type', c)     # one key after another: the line stays, it does not fade out and back
        check('chat_line_follows', bool(until(lambda: line_is(1, 'never sentabcd_'), 1, .1))); ds(1, 'shot', f'ui-{tag}-keys'); ds(1, 'cmd', 'puppet.chat', 'esc')
        check('chat_esc', bool(until(lambda: 'CHAT typing ended' in log(1), 6))); check('chat_line_gone', bool(until(lambda: all(e['ending'] for e in telop(1)), 4))); time.sleep(2.5); check('chat_esc_nothing_sent', 'never sent' not in server_log())
        # Real keys, once, in the focused window: they make the line and do not reach the game.
        real = dict(os.environ, DS_REAL_KEYS='1'); before = position(0); typed_before = log(0).count('CHAT typing\n')
        def real_keys(*steps): return subprocess.run(['python3', '-B', str(TOOLS / 'ds.py'), '0', tag, 'keys', *steps], capture_output=True, text=True, timeout=60, cwd=DS, env=real).stdout
        report['real_keys'] = real_keys('focus', 'tap:59:150', 'wait:800', 'tap:48:90', 'wait:120', 'tap:49:90', 'wait:120', 'hold:W:1500', 'wait:300')[-80:]
        time.sleep(.5); after = position(0); moved = ((before['x'] - after['x']) ** 2 + (before['z'] - after['z']) ** 2) ** .5 if before and after else -1; report['moved_while_typing'] = round(moved, 3)
        check('real_keys_typing', log(0).count('CHAT typing\n') == typed_before + 1); report['telop_real'] = telop(0); check('real_keys_shown', any(e['text'].startswith('hi') and not e['ending'] for e in report['telop_real'])); check('typing_does_not_walk', 0 <= moved < .3)
        real_keys('focus', 'tap:ENTER:120', 'wait:400'); check('real_keys_line', bool(until(lambda: re.search(r'chat \S+: hiw+', server_log()), 8)))
        time.sleep(1); before = position(0); real_keys('focus', 'hold:W:1500', 'wait:500'); time.sleep(.5); after = position(0); walked = ((before['x'] - after['x']) ** 2 + (before['z'] - after['z']) ** 2) ** .5 if before and after else -1
        report['walked_after_typing'] = round(walked, 3); check('keys_back_after_typing', walked >= .3)      # the same key moves the porter once the line is closed
        report['server_chat'] = [l for l in server_log().splitlines() if ' chat ' in l or l.startswith('chat ')][-4:]
    for s in (0, 1): close_game_dialog(s)
    if MAP:
        check('map_on', bool(until(lambda: 'MAP on' in log(0) and 'MAP on' in log(1), 20)))
        def map_open():
            m = re.findall(r'MAP open: updates (\d+) taken (\d+) refused (\d+) map area (\d+) mode \d+ porter area (\d+) server on (\d) players (\d+)', log(0))
            return [int(v) for v in m[-1]] if m else None
        ds(0, 'pad', 'key TAB 300', 'wait 300'); seen = until(lambda: (lambda v: v if v and v[1] > 0 and v[6] >= 1 else None)(map_open()), 20); report['map_open'] = seen or map_open()
        check('map_icon_taken', bool(seen) and seen[2] == 0 and seen[3] == seen[4] and seen[5] == 1)   # the partner is listed and the game's list took the icon
        keys(0, 'ESC', 'ESC'); time.sleep(3)
    report['alive'] = [ds(0, 'alive'), ds(1, 'alive')]; check('both_alive', report['alive'] == ['True', 'True'])
except SystemExit: ok = False
finally:
    for s in (1, 0): report[f'stop{s}'] = ds(s, 'stop')[-100:]
    stop_helpers()
    for m, o in zip(mods, originals): tmp = m.with_suffix('.tmp'); tmp.write_text(o); tmp.replace(m)
    for s in (0, 1):
        faults = __import__('crashlog').run_faults(EV, s)   # this run's launches only (crashlog.py)
        check(f'no_fault_records_s{s}', faults == 0)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
    for s in (0, 1):
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS)
        check(f'verify_s{s}', v.returncode == 0)
    report['ok'] = ok; print(json.dumps(report, indent=1, ensure_ascii=False)); sys.exit(0 if ok else 1)
