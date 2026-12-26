#!/usr/bin/env python3
"""One real copy on a main server, as a player has it. Usage: mainserver_smoke.py TAG
The checkout's openstrand-server is started open to everyone (the rules of deploy/vps/install.sh --open yes, on loopback) and
the checkout's launcher runs with --dev-direct --dev-start --prepare-only --play-online --main-server: it writes mod.json
exactly as its Play online card does. The test adds auto_continue and nothing else: no debug menu, no test mode, no scripted
pad, so every key is a real key press and the game has to be in front (nobody may use the PC meanwhile).
Checks: the launcher turned the player's parts on and the tests' off; the card of the first visits; F6 takes off with the kept draft, P opens the shelf, the job is
named, published, and its link is on the clipboard; F11 lists it, Del reports it and the server's owner reads that, Enter plays it and its trike stays there; alive, no fault record, saves unchanged,
the slot verifies.
MAINSERVER_PARTS=meet instead: both copies come from the launcher as two players with keys of their own (with the lab's lines on, to put one of them 900 m
away); s0 finds the other in F11 under Who is here, goes there, stands beside him, and goes back.
MAINSERVER_PARTS=strangers: the same two, a few steps apart, the first named in Cyrillic and Chinese, the second's mod in German: a ready line of the quick chat
goes from one to the other in his language though nobody can type here; the first silences the second and hears nothing more, reports him and a job, and hears him
again; the server's owner reads both reports; the second's game, back at the title screen, is let in again.
MAINSERVER_PARTS=ready: one player who chose the ready-made save and to meet people (launcher.ini online_save=ready, play_as=people; the file of the release is
ONLINE_SAVE, else beside the launcher): the game stands in the open world with it, F11 opens on who is here, and the launcher's next start has his own story again.
What the run changed in s0 (mod.json, launcher.ini, player.key, playthroughs, the drafts) is put back. Pictures: TAG-NAME.png."""
import json, os, re, shutil, subprocess, sys, threading, time
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS); W = Path(kitenv.W)
sys.path.insert(0, DS)
LAB = kitenv.LAB; EV = Path(N + '-live')
LAUNCHER = W / 'launcher/build/openstrand.exe'
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time()
RUN = kitenv.run_dir(f'mainserver-{tag}')
PORT = 49100
import addconfig, smokelib
win = smokelib.win
ds = smokelib.ds_runner(lambda: tag)
until = smokelib.until_every(1.0)
run = smokelib.run_reader(EV, lambda: tag)
modlog = smokelib.Logs(run)
ok = True
RULES = ['identity=keys', 'open_play=on', 'jobs=everyone', 'job_actions=boss', 'hostile=on', 'hostile_damage=job', 'test_mode=off', 'travel=everyone', 'travel_cases=1000', 'travel_cooldown=15', 'job_events=0', 'ready_world=off']   # deploy/vps/install.sh
PART = os.environ.get('MAINSERVER_PARTS', ''); MEET = PART in ('meet', 'strangers'); SLOTS = (0, 1) if MEET else (0,)
NAMES = ('Анна 蓝', 'Bob')
READY = PART == 'ready'
class Copy:
    def __init__(self, slot):
        self.slot = slot; self.inst = LAB / f's{slot}'; self.jobs = self.inst / 'redirect-data/mod/jobs'; self.mod = self.inst / 'redirect-data/mod/mod.json'
        self.changed = [self.inst / 'launcher.ini', self.inst / 'player.key', self.inst / 'playthroughs', self.jobs, self.inst / 'redirect-data/mod/silenced.txt', self.inst / 'redirect-data/mod/welcome.txt']; self.kept = RUN / f'kept{slot}'; self.original = self.mod.read_text(); self.started = False
COPIES = [Copy(s) for s in SLOTS]


def check(name, value):
    global ok
    report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')   # real saves: a warning, never a failure


def require(name, value):
    check(name, value)
    if not value: raise SystemExit


def keys(*steps, slot=0):
    """Real key presses (keys.py): it stops unless the game is in front."""
    os.environ['DS_REAL_KEYS'] = '1'
    try: return str(ds(slot, 'keys', 'focus', *steps))[-160:]
    finally: os.environ.pop('DS_REAL_KEYS', None)


def said(pattern, seconds, start=0):
    return bool(until(lambda: re.search(pattern, modlog(0)[start:], re.M), seconds))


def draft():
    """A job that can be published and has no name yet: P asks for the name first. The trike in it has to stay where it stands."""
    return dict(format=4, name='New job', objects=[dict(id='o1', asset='trike', at=[1151, 149, 301], yaw=0)], modes=['coop', 'race'], team=dict(min=1, max=8), start=dict(at=[1145, 149, 295], radius=15),
                checkpoints=[dict(id='c1', name='CP 1', at=[1145, 149, 395], radius=10)], stages=[dict(id='s1', objectives=[dict(reach=['c1'], order=True, by='any')])])


def stories(c):
    d = json.loads((c.inst / 'playthroughs/index.json').read_text(encoding='utf-8')); act = d.get('active')
    return act, {p['id']: p for p in d.get('playthroughs', d.get('items', []))}


def ready(c, ident):
    """The ready-made save: in the open world with it, F11 on who is here, and given back at the launcher's next start."""
    active, all_ = stories(c); report['online'] = all_.get(active); check('plays_the_ready_made', all_.get(active, {}).get('online_ready') == '1' and len(all_) == 2)
    cfg = json.loads(c.mod.read_text(encoding='utf-8')); report['play_as'] = cfg.get('play_as'); check('came_for_people', cfg.get('play_as') == 'people' and not cfg.get('joiner_generation'))
    time.sleep(15); ds(0, 'shot', 'ready-world'); check('first_line', said(r'^WELCOME the card of the first visits', 20))
    keys('tap:7A', 'wait:3000'); ds(0, 'shot', 'ready-f11'); keys('tap:1B', 'wait:800'); ds(0, 'shot', 'ready-out')


def given_back(c):
    active, all_ = stories(c); report['after'] = all_.get(active); check('own_story_again', all_.get(active, {}).get('online_ready') != '1')


def launcher(c, *more):
    from common import load_profile
    from redirect_support import redirect_env
    env = redirect_env(load_profile(), c.inst); full = dict(os.environ, **env, WSLENV=':'.join(filter(None, [os.environ.get('WSLENV', '')] + list(env))))
    return subprocess.run([str(LAUNCHER), '--dev-direct', '--game-dir', win(c.inst), '--data-dir', win(c.inst), '--dev-start', '--prepare-only', *more], env=full, cwd='/mnt/c',
                          stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=60).returncode


def prepare(c, ident):
    """The launcher writes this copy's mod.json, exactly as its Play online card does."""
    from common import load_profile
    from redirect_support import redirect_env
    env = redirect_env(load_profile(), c.inst); full = dict(os.environ, **env, WSLENV=':'.join(filter(None, [os.environ.get('WSLENV', '')] + list(env))))
    before = c.mod.stat().st_mtime_ns; name = '' if not c.slot else '_s1'
    p = subprocess.Popen([str(LAUNCHER), '--dev-direct', '--game-dir', win(c.inst), '--data-dir', win(c.inst), '--dev-start', '--prepare-only', '--play-online',
        '--main-server', f'127.0.0.1:{PORT}:public:{ident}'], env=full, cwd='/mnt/c', stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try: report['launcher_exit' + name] = p.wait(timeout=60)
    except subprocess.TimeoutExpired: p.kill(); report['launcher_exit' + name] = 'timeout (an error dialog?)'
    require('launcher_wrote_config' + name, report['launcher_exit' + name] == 0 and c.mod.stat().st_mtime_ns != before)
    d = json.loads(c.mod.read_text(encoding='utf-8'))
    addconfig.remember(d, EV)                                                 # for DSKIT_PLAYER=1: the other smokes with all a player has on
    report['config' + name] = {k: d.get(k) for k in ('jobs', 'strandbox', 'strandbox_key', 'job_finder', 'play_key', 'job_links', 'overlay', 'travel', 'debug_menu', 'test_mode', 'virtual_pad', 'puppet_probe')}
    check('players_parts_on' + name, d.get('jobs') is True and d.get('strandbox') is True and d.get('job_links') is True and d.get('travel') is True and bool(d.get('job_token')))
    check('tests_parts_off' + name, not any(d.get(k) for k in ('debug_menu', 'virtual_pad', 'auto_continue')))
    d['auto_continue'] = True                                                 # the only addition: the save loads by itself
    if MEET: d['puppet_probe'] = True                                         # and here the lab's lines, to put one of the two somewhere else
    if PART == 'strangers' and c.slot: d['language'] = 'de'
    tmp = c.mod.with_suffix('.tmp'); tmp.write_text(json.dumps(d, ensure_ascii=False), encoding='utf-8'); tmp.replace(c.mod)   # escapes are refused: the launcher writes the letters themselves


def trike(name, mark):
    """The job's trike comes and is still the same one eight seconds later: what the server knows of vehicles is no reason to take it away."""
    came = said(r'^JOBVEHICLE o1 stands there as yjob-', 45, mark); time.sleep(8); lines = re.findall(r'^(?:JOBVEHICLE|PARKED removed).*$', modlog(0)[mark:], re.M)
    report[name] = lines[-8:]; check(name, came and sum('o1 trike asked for' in l for l in lines) == 1 and not any(l.startswith('PARKED') or 'taken away' in l for l in lines))


def alone():
    """What one player does: builds, names, publishes, finds and plays a job, with real keys only."""
    require('jobs_allowed', said(r'^JOBS server policy: publish everyone', 60)); time.sleep(8)
    ds(0, 'shot', 'hello'); time.sleep(15); check('welcome_card', said(r'^WELCOME the card of the first visits', 5) and bool(until(lambda: re.match(r'\d+ 1$', (COPIES[0].inst / 'redirect-data/mod/welcome.txt').read_text().strip()) if (COPIES[0].inst / 'redirect-data/mod/welcome.txt').exists() else None, 15))); ds(0, 'shot', 'hello-build'); mark = len(modlog(0)); report['keys_f6'] = keys('tap:75', 'wait:4000')
    require('took_off', said(r'^STRANDBOX flying', 15, mark)); ds(0, 'shot', 'air')
    report['keys_p'] = keys('tap:50', 'wait:1500'); ds(0, 'shot', 'shelf')
    keys('tap:ENTER', 'wait:1000'); require('publish_taken', said(r'^STRANDBOX taken: publish', 10, mark)); require('its_name_is_asked', said(r'^STRANDBOX writing: Name of the job', 10, mark)); ds(0, 'shot', 'name')
    keys(*(f'tap:{ord(x):x}:60' for x in 'RIDGE'), 'wait:400', 'tap:ENTER:60')
    got = until(lambda: re.search(r'^JOB published ([0-9a-z]{12}) v1 .*\(Strandbox\)', modlog(0)[mark:], re.M), 20); require('published', bool(got)); time.sleep(1); ds(0, 'shot', 'published')
    clip = subprocess.run(['powershell.exe', '-NoProfile', '-Command', 'Get-Clipboard'], capture_output=True, text=True, timeout=60).stdout.strip()
    report['clipboard'] = clip[:200]; check('link_on_clipboard', clip.startswith('http') and clip.endswith(got.group(1) + '/ridge'))
    opened = re.findall(r'^(?:SERVERINFO opened|CHAT typing.*|ROUTE recording.*)$', modlog(0)[mark:], re.M); report['opened_behind'] = opened; check('keys_did_only_that', not opened)   # P is also the server's page (live ms2)
    keys('tap:75', 'wait:5000'); check('back_to_sam', said(r'^FLYCAM stopped \(back to Sam\)', 20, mark)); time.sleep(4)
    keys('tap:7A', 'wait:3000'); ds(0, 'shot', 'finder')
    mark = len(modlog(0)); keys('tap:2E', 'wait:800'); ds(0, 'shot', 'report'); keys('tap:RIGHT', 'wait:300', 'tap:ENTER', 'wait:1500'); ds(0, 'shot', 'reported')   # Del, then: it cannot be finished
    check('job_reported', said(r'^FINDER reports \{"job":"%s","why":"broken"\}' % got.group(1), 5, mark) and said(r'^FINDER report: 200', 10, mark)); keys('tap:ESC', 'wait:500')
    told = owner('GET', 'owner/reports'); report['reports'] = told; check('owner_reads_it', any(r.get('job') == got.group(1) and r.get('why') == 'broken' for r in told.get('reports') or []))
    # Then he plays it: Enter on the job, F11 takes him to its start and shows the way, F11 begins.
    check('vehicles_left_are_shared', said(r'^PARKED on', 5))
    mark = len(modlog(0)); keys('tap:7A', 'wait:3000', 'tap:ENTER', 'wait:2000'); check('job_taken', said(r'^JOB loaded ', 20, mark)); time.sleep(3)
    keys('tap:7A', 'wait:1500'); check('its_start', said(r'^JOB state loaded -> ready', 40, mark)); check('way_shown', said(r'^TOUR over', 30, mark)); time.sleep(2)
    keys('tap:7A', 'wait:1500'); check('played', said(r'^JOB state held -> running', 40, mark)); trike('trike_stays', mark); ds(0, 'shot', 'played')
    done = (COPIES[0].inst / 'redirect-data/mod/welcome.txt').read_text().split()[0]; report['welcome'] = done; check('welcome_ticked', int(done) & 9 == 9)   # he looked who is here, and built

def finder(slot, *line):
    mark = len(modlog(slot)); ds(slot, 'cmd', 'puppet.job', 'find', *line)
    got = until(lambda: re.search(r'^FINDER state (.*)$', modlog(slot)[mark:], re.M), 12); return got.group(1) if got else ''


def put(s, *at):
    """There, once whatever the game shows after the load is over or a key has closed it."""
    for i in range(8):
        mark = len(modlog(s)); ds(s, 'cmd', 'puppet.ride', 'goto', *at)
        if until(lambda: re.search(r'^RIDE goto done', modlog(s)[mark:], re.M), 6): return True
        if i in (2, 5): ds(s, 'shot', f'meet-held-s{s}-{i}'); keys('tap:ENTER', 'wait:1200', slot=s)
    return False


def meet():
    """Two strangers on the main server: the first sees the second in F11, goes to him 900 m away, stands beside him, and goes back."""
    time.sleep(12)
    for s in SLOTS: ds(s, 'cmd', 'puppet.ride', 'on'); ds(s, 'shot', f'meet-start-s{s}')
    require('both_can_move', put(0, '1145', '295', '165') and put(1, '1145', '1195', '209')); time.sleep(12)
    marks = [len(modlog(s)) for s in SLOTS]; finder(0, 'press'); shelf = until(lambda: (lambda t: t if 'Who is here, 1 cards' in t and 'Go to them' in t else None)(finder(0, 'state') if 'Who is here' in finder(0, 'state') else finder(0, 'key', 'pgup')), 60)
    report['shelf'] = shelf or finder(0, 'state'); require('sees_the_other', bool(shelf)); check('far_away', bool(re.search(r'Go to them, \d{3} m', report['shelf']))); ds(0, 'shot', 'meet-shelf')
    finder(0, 'key', 'enter'); require('stands_there', said(r'^FINDER he stands there', 25, marks[0])); time.sleep(3)
    for s in SLOTS: ds(s, 'shot', f'meet-there-s{s}')
    report['told'] = [l for l in modlog(1)[marks[1]:].splitlines() if 'NOTICE' in l or 'CHAT' in l][-4:]
    finder(0, 'press'); near = until(lambda: (lambda t: t if 'Who is here' in t and 'Near you' in t else None)(finder(0, 'state') if 'Who is here' in finder(0, 'state') else finder(0, 'key', 'pgup')), 40); report['near'] = near or finder(0, 'state'); check('beside_him', bool(near))
    finder(0, 'key', 'back'); finder(0, 'press'); back = until(lambda: (lambda t: t if 'on Go back' in t else None)(finder(0, 'state') if 'Right now' in finder(0, 'state') and 'on Go back' in finder(0, 'state') else finder(0, 'key', 'right' if 'Right now' in finder(0, 'state') else 'pgup')), 40)
    report['back'] = back or finder(0, 'state'); check('the_way_back_is_there', bool(back)); mark = len(modlog(0)); finder(0, 'key', 'enter'); check('went_back', said(r'^FINDER he stands there', 25, mark)); time.sleep(2); ds(0, 'shot', 'meet-back')


def owner(method, call, body=None):
    """One of the server owner's calls, as the command line on a rented server makes it."""
    p = subprocess.run(['./openstrand-server.exe', 'call', '--key', 'owner.key', '--port', str(PORT), '--prefix', secret, method, call] + ([json.dumps(body)] if body else []), cwd=RUN, capture_output=True, text=True, encoding='utf-8')
    return json.loads(p.stdout) if p.returncode == 0 else {'error': (p.stdout + p.stderr)[-200:]}


def strangers():
    """Two who do not know each other: what one says, what the other does not want to hear, and what the owner is told."""
    time.sleep(12)
    for s in SLOTS: ds(s, 'cmd', 'puppet.ride', 'on')
    require('both_can_move', put(0, '1145', '295', '165') and put(1, '1145', '303', '165')); time.sleep(12)
    since = lambda s, m: modlog(s)[m:]
    def quick(s, digit, name):
        m = [len(modlog(x)) for x in SLOTS]; held = threading.Timer(3.2, lambda: ds(s, 'shot', f'str-{name}-held')); held.start()   # the wheel, while the key is down
        report[f'keys_{name}'] = keys('down:58', 'wait:500', f'tap:{0x30 + digit:x}', 'wait:4500', 'up:58', slot=s); held.join(); time.sleep(6); ds(1 - s, 'shot', f'str-{name}'); return m
    report['arrivals'] = [re.findall(r'^ARRIVALS (.*)$', modlog(s), re.M) for s in SLOTS]; check('arrival_told', 1 <= sum(len(x) for x in report['arrivals']) and max(len(x) for x in report['arrivals']) == 1)   # who is there first hears of the other, once
    m = quick(0, 2, 'quick'); report['sent'] = re.findall(r'^QUICKCHAT.*$', since(0, m[0]), re.M)
    check('ready_line_sent', 'QUICKCHAT sent: Wait for me' in report['sent']); check('ready_line_came', bool(re.search(r'^QUICKCHAT from \S.*: Wait for me', since(1, m[1]), re.M)))
    m = quick(1, 5, 'back'); check('and_back', bool(re.search(r'^QUICKCHAT from .*: Thanks', since(0, m[0]), re.M)))
    # The first silences the second.
    finder(0, 'press'); shelf = until(lambda: (lambda t: t if 'Who is here, 1 cards' in t else None)(finder(0, 'state') if 'Who is here' in finder(0, 'state') else finder(0, 'key', 'pgup')), 60); report['shelf'] = shelf; require('sees_the_other', bool(shelf)); ds(0, 'shot', 'str-shelf')
    finder(0, 'key', 'more'); ds(0, 'shot', 'str-choices'); m0 = len(modlog(0)); report['silenced'] = finder(0, 'key', 'enter'); check('silenced', said(r'^SILENCED \d+ Bob', 5, m0) and 'Silenced' in report['silenced']); ds(0, 'shot', 'str-silenced')
    finder(0, 'key', 'back'); m = quick(1, 3, 'unheard'); check('hears_nothing', not re.search(r'^QUICKCHAT from', since(0, m[0]), re.M)); check('it_was_sent', 'QUICKCHAT sent: Over here' in since(1, m[1]))
    check('kept', 'Bob' in (COPIES[0].inst / 'redirect-data/mod/silenced.txt').read_text(encoding='utf-8'))
    # ... tells the owner, and hears him again.
    finder(0, 'press'); until(lambda: (lambda t: t if 'Who is here' in t else None)(finder(0, 'state') if 'Who is here' in finder(0, 'state') else finder(0, 'key', 'pgup')), 30)
    m0 = len(modlog(0)); finder(0, 'key', 'more'); finder(0, 'key', 'right'); finder(0, 'key', 'enter'); check('report_taken', said(r'^FINDER report: 200', 10, m0)); ds(0, 'shot', 'str-reported')
    finder(0, 'key', 'more'); m0 = len(modlog(0)); finder(0, 'key', 'enter'); check('heard_again', said(r'^SILENCED no longer', 5, m0)); finder(0, 'key', 'back'); m = quick(1, 1, 'again'); check('hears_again', bool(re.search(r'^QUICKCHAT from .*: Ready', since(0, m[0]), re.M)))
    told = owner('GET', 'owner/reports'); report['reports'] = told; r0 = (told.get('reports') or [{}])[0]
    check('owner_reads_it', r0.get('name') == 'Bob' and r0.get('why') == 'words' and r0.get('by') == [NAMES[0]] and 'Over here' in (r0.get('said') or []))
    check('owner_closes_it', owner('POST', 'owner/reports', {'done': r0.get('id', '')}).get('done') is True)


server = None
try:
    for c in COPIES:
        subprocess.run(['python3', str(TOOLS / 'savebase.py'), f's{c.slot}', 'ep3-28h'], check=True, capture_output=True)
        c.kept.mkdir(parents=True, exist_ok=True)
        for p in c.changed:
            if p.exists(): shutil.move(str(p), str(c.kept / p.name))
        if (c.kept / 'launcher.ini').exists(): shutil.copy(c.kept / 'launcher.ini', c.inst / 'launcher.ini')
        if PART == 'strangers':
            ini = c.inst / 'launcher.ini'; text = ini.read_text(encoding='utf-8') if ini.exists() else '[launcher]\n'
            text = re.sub(r'(?m)^name=.*\n?', '', text).replace('[launcher]\n', f'[launcher]\nname={NAMES[c.slot]}\n', 1); ini.write_text(text, encoding='utf-8')
        if READY:
            ini = c.inst / 'launcher.ini'; text = ini.read_text(encoding='utf-8') if ini.exists() else '[launcher]\n'
            ini.write_text(re.sub(r'(?m)^(online_save|play_as)=.*\n?', '', text).replace('[launcher]\n', '[launcher]\nonline_save=ready\nplay_as=people\n', 1), encoding='utf-8')
            if os.environ.get('ONLINE_SAVE'): (c.inst / 'online-save').mkdir(exist_ok=True); shutil.copy(os.environ['ONLINE_SAVE'], c.inst / 'online-save')
        c.jobs.mkdir(parents=True, exist_ok=True); (c.jobs / 'autosave.dsjob.json').write_text(json.dumps(draft()))
    shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
    secret = f'w{100000 + int(time.time()) % 800000}'
    subprocess.run(['./openstrand-server.exe', 'keygen', '--out', 'owner.key'], cwd=RUN, check=True, capture_output=True)
    own = ['--owner', subprocess.run(['./openstrand-server.exe', 'pubkey', '--key', 'owner.key'], cwd=RUN, check=True, capture_output=True, text=True).stdout.strip()]
    server = subprocess.Popen(['./openstrand-server.exe', '--port', str(PORT), '--bind', '127.0.0.1', '--prefix', secret, '--public-prefix', 'public', '--data', 'world.json',
        '--relay-port', str(PORT), '--relay-key', secret, '--name', 'Main', *own, '--log', 'events.log', '--policy', 'public', *[x for r in RULES for x in ('--policy-set', r)]],
        cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
    require('server_listening', bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15)))
    policy = json.loads(subprocess.run(['curl.exe', '-s', f'http://127.0.0.1:{PORT}/public/coop/policy'], capture_output=True, text=True, cwd='/mnt/c').stdout)
    ident = next((v for v in (policy.get('server'), policy.get('server_id')) if isinstance(v, str)), ''); require('server_id', bool(re.fullmatch(r'[0-9a-f]{16}', ident)))
    for c in COPIES: prepare(c, ident)
    os.environ['DS_NO_PAD'] = '1'
    for c in COPIES: report[f'launch{c.slot}'] = ds(c.slot, 'launch')[-100:]; c.started = True
    for c in COPIES: require(f'in_world{c.slot}', 'AUTO in game' in (ds(c.slot, 'wait', 'AUTO in game', '240') or ''))
    if READY: ready(COPIES[0], ident)
    else: (strangers if PART == 'strangers' else meet if MEET else alone)()
    check('alive', all(ds(c.slot, 'alive') == 'True' for c in COPIES))
except SystemExit: ok = False
except Exception as e: ok = False; report['error'] = repr(e)[-600:]
finally:
    for c in COPIES:
        if not c.started: continue
        report[f'lines{c.slot}'] = [x[:200] for x in modlog(c.slot).splitlines() if x.startswith(('JOBVEHICLE', 'PARKED', 'STRANDBOX', 'JOB ', 'JOBS ', 'FINDER', 'OVERLAY', 'FLYCAM', 'TRAVEL', 'QUICKCHAT', 'SILENCED', 'CHAT')) and 'DSJ1-' not in x][-40:]
        report[f'stop{c.slot}'] = ds(c.slot, 'stop')[-100:]
        if READY: time.sleep(3); report['next_start'] = launcher(c); given_back(c); shutil.rmtree(c.inst / 'online-save', ignore_errors=True)
    subprocess.run(['powershell.exe', '-NoProfile', '-Command', "Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\\mainserver-%s\\*' } | Stop-Process -Force" % tag], capture_output=True, timeout=60)
    for c in COPIES:
        tmp = c.mod.with_suffix('.tmp'); tmp.write_text(c.original); tmp.replace(c.mod)
        if c.kept.exists():
            for p in c.changed:
                if p.is_dir(): shutil.rmtree(p)
                elif p.exists(): p.unlink()
                if (c.kept / p.name).exists(): shutil.move(str(c.kept / p.name), str(p))
        if c.started: n = __import__('crashlog').run_faults(EV, c.slot); report[f'faults{c.slot}'] = n; check(f'no_fault_records{c.slot}', n == 0)
    saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], capture_output=True, text=True, cwd=DS)
    check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
    for c in COPIES: check(f'verify{c.slot}', subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(c.inst), '--peer-instance', str(LAB / f's{1 - c.slot}')], capture_output=True, cwd=DS).returncode == 0)
    for c in COPIES: subprocess.run(['python3', str(TOOLS / 'savebase.py'), f's{c.slot}', 'ep1'], capture_output=True)
report['pass'] = ok; report['seconds'] = round(time.time() - t0)
(EV / f'mainserver-{tag}.json').write_text(json.dumps(report, indent=1))
print(json.dumps(report, indent=1)); print('mainserver:', 'PASS' if ok else 'FAIL'); sys.exit(0 if ok else 1)
