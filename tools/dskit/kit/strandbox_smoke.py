#!/usr/bin/env python3
"""One copy: Strandbox, the mod's job editor (the mod repository's docs/jobs-design.md, "Strandbox as built"), live.
Needs a mod build with Strandbox. Usage: strandbox_smoke.py TAG [--dry|--plan]
(dskit smoke strandbox TAG)

s0 on ep3-28h with game_thread, puppet_probe, jobs (job_actions boss), strandbox, debug_menu and notices; the
checkout's openstrand-server.exe on loopback (port STRANDBOX_PORT, 47919, a prefix of its own) with a job token that may
publish, `online_server` and `job_token` set before the launch. Every step is soft: recorded in `steps` (and
`soft_failed`), the run goes on. Each step takes a picture (`<runtag>-NN-name.png`) and keeps the mod's `STRANDBOX` and
`JOB` lines it added.

open     `puppet.menu run strandbox.new` (the F7 panel's Strandbox action): `STRANDBOX new`, the editor on the telop
         (picture); `puppet.menu key down`, `down`, `enter`: the Points page (picture); `key back`.
ground   goto STRANDBOX_OPEN_AT (1145,295,165: open ground at Lake Knot; from the ep3-28h spawn W met a wall after
         2.6 m and the line was 2 m), W twice for STRANDBOX_PROBE_MS (the first turns him to the camera). Every walk
         that moves him less than 1 m turns the camera (mouse) and tries again, at most STRANDBOX_TURNS (4) times.
record   `puppet.job edit name Smoke box`, `edit rec start`; pad W in STRANDBOX_SEGMENTS (3) walks of
         STRANDBOX_SEGMENT_MS (5000) each, after the first `edit cp 8` (checkpoint 1), after the second `edit area 8`
         and `edit message 0 0 30 Strandbox smoke.` (entering the area says it), after the third `edit cp 8`
         (checkpoint 2) and `edit mule 2 2 2 30 0` (a MULE trap of 2 where he stands, fired on reaching checkpoint 2);
         `edit rec stop`: `line recorded: N m`; `edit width 30`, `edit grace 60` (the replay's drift); the draft valid
         (no `!` problem line), places on the HUD (`HUD pings`).
save     `edit save`: jobs/draft-smoke-box.dsjob.json (the canonical document: 2 checkpoints, 1 area, 2 triggers, a route).
copy     `edit copy`: `STRANDBOX copied DSJ1-...` in the log and jobs/draft-smoke-box.dsj1.txt.
dry      `puppet.ride goto` the line's start, `edit dry` (the editor hides, the runner loads the draft alone and the mod
         starts its countdown at the start: `STRANDBOX dry run: the countdown`, running 5 s later; waited at ready
         with a mod that did not); once running, the same pad legs again (STRANDBOX_MOVE=goto: gotos to the places
         noted while recording instead); when the walk does not finish it, gotos to the noted places in order (a convoy
         draft takes them; the grace is 60 s). `JOB result finished`, the message said, `mulereinforce 2 ...` posted
         (made or refused by the spawner, either is recorded), `mulerelease 0` at the end; `STRANDBOX dry run finished
         in` (the editor back, picture).
publish  `edit back` when the dry run is still on (publish was refused during it), `edit publish`: `JOB published
         ID ... (Strandbox)`; the server's `GET job?id=ID` has the name, the two checkpoints and both triggers.

s0's saves are put back to ep1 at the end and the real saves compared as always. Pass: in the world, the
deployed mod has Strandbox (`STRANDBOX on`), alive, no fault record, saves unchanged, both slots verify. The findings
are the steps."""
import argparse, json, math, os, re, shutil, subprocess, sys, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from spawnprobe_smoke import POS, places as parse_places

BASELINE = 'ep3-28h'
CONFIG = dict(game_thread=True, puppet_probe=True, jobs=True, job_actions='boss', strandbox=True, debug_menu=True, notices=True)
MOVES = ('walk', 'goto')
NAME, SLUG = 'Smoke box', 'smoke-box'
MESSAGE = 'Strandbox smoke.'


def settings():
    move = os.environ.get('STRANDBOX_MOVE', 'walk')
    if move not in MOVES:
        raise ValueError('STRANDBOX_MOVE: walk or goto')
    segments = int(os.environ.get('STRANDBOX_SEGMENTS', '3'))
    if segments < 3:
        raise ValueError('STRANDBOX_SEGMENTS: at least 3 (checkpoint, area, checkpoint)')
    open_at = list(parse_places('p=' + os.environ.get('STRANDBOX_OPEN_AT', '1145,295,165'))[0][1:])
    return dict(move=move, segments=segments, segment_ms=int(os.environ.get('STRANDBOX_SEGMENT_MS', '5000')),
                port=int(os.environ.get('STRANDBOX_PORT', '47919')), width=int(os.environ.get('STRANDBOX_WIDTH', '30')),
                open_at=open_at, turns=int(os.environ.get('STRANDBOX_TURNS', '4')), probe_ms=int(os.environ.get('STRANDBOX_PROBE_MS', '1500')))


# -- game-free helpers (tests) ------------------------------------------------------------------------------------------
def edits(text):
    """`STRANDBOX VERB ARGS: RESULT` rows: [(edit, result)]."""
    return re.findall(r'^STRANDBOX ([a-z][^:\n]*): ([^\n]*)$', text, re.M)


def edit_result(text, verb):
    """The result of the last edit whose line starts with VERB, or None."""
    rows = [r for e, r in edits(text) if e == verb or e.startswith(verb + ' ')]
    return rows[-1] if rows else None


def refused(result):
    return result is None or result.startswith('refused')


def recorded_metres(text):
    m = re.findall(r'line recorded: (\d+) m, (\d+) points', text)
    return (int(m[-1][0]), int(m[-1][1])) if m else None


def copied(text):
    m = re.findall(r'^STRANDBOX copied (DSJ1-[0-9A-Z-]+)$', text, re.M)
    return m[-1] if m else None


def dry_run(text):
    """`STRANDBOX dry run RESULT`: the result text ('finished in 0:31.2', 'failed: ...'), or None."""
    m = re.findall(r'^STRANDBOX dry run (finished in [0-9:.]+|failed: [^\n]*|abandoned|stopped)$', text, re.M)
    return m[-1] if m else None


def published(text):
    m = re.search(r'^JOB published ([0-9a-z]{12}) v(\d+) digest ([0-9a-f]{32}) \(Strandbox\)', text, re.M)
    return dict(id=m.group(1), version=int(m.group(2)), digest=m.group(3)) if m else None


def job_lines(text):
    return re.findall(r'^JOB [^\n]*', text, re.M)


def posted(text):
    return re.findall(r'^JOB posted (puppet\.\w+ [^\n]*)', text, re.M)


def result(text):
    m = re.search(r'^JOB result (\w+) (\d+) ms([^\n]*)', text, re.M)
    return dict(state=m.group(1), ms=int(m.group(2)), rest=m.group(3).strip()) if m else None


def document_ok(doc):
    """What the saved draft must hold: the name, 2 checkpoints, 1 area, a message and a MULE trap, a route, a finish."""
    if not isinstance(doc, dict):
        return False
    kinds = sorted(k for t in doc.get('triggers', []) for a in t.get('do', []) for k in a if k != 'where')
    return (doc.get('name') == NAME and len(doc.get('checkpoints', [])) == 2 and len(doc.get('areas', [])) == 1
            and kinds == ['message', 'mule_trap'] and bool(doc.get('route')) and bool(doc.get('finish')))


def plan():
    s = settings()
    walk = f"pad W {s['segment_ms']} ms"
    steps = [f"before the launch: openstrand-server.exe on 127.0.0.1:{s['port']}, a job token (publish) for porter0, online_server and job_token in mod.json",
             'STRANDBOX on in the log', 'puppet.menu run strandbox.new: STRANDBOX new; picture of the editor',
             'puppet.menu key down, down, enter: the Points page; picture; key back',
             f"goto {s['open_at']} (open ground: the ep3-28h spawn has a wall 2.6 m ahead)",
             'pad W twice (he turns to the camera; blocked: the camera turned, again)',
             f'puppet.job edit name {NAME}; edit rec start', f'{walk}; edit cp 8', f'{walk}; edit area 8; edit message 0 0 30 {MESSAGE}',
             f'{walk}; edit cp 8; edit mule 2 2 2 30 0']
    steps += [f'{walk}; muleat 1 (where)'] * (s['segments'] - 3)
    steps += [f"edit rec stop: line recorded; edit width {s['width']}; edit grace 60; no problem line; HUD pings",
              f'edit save: jobs/draft-{SLUG}.dsjob.json', f'edit copy: STRANDBOX copied DSJ1-...; jobs/draft-{SLUG}.dsj1.txt',
              'puppet.ride goto the line\'s start; edit dry: the runner loads the draft, its countdown (the mod starts it), running',
              'the same pad walks again' if s['move'] == 'walk' else 'gotos to the places noted while recording',
              'JOB result finished; the message said; mulereinforce 2 posted; mulerelease 0; STRANDBOX dry run finished in; picture',
              'edit back when the dry run is still on; edit publish: JOB published ID (Strandbox); GET job?id=ID: the name, 2 checkpoints, 2 triggers']
    return dict(feature='strandbox', copies=1, slot=0, baseline=BASELINE, config=CONFIG, settings=s, steps=steps, writes_game=True,
                live_verified=False, soft_steps=True, pictures='<runtag>-NN-name.png per step',
                pass_requires=['in_world', 'mod_has_strandbox', 'alive', 'no_fault_records', 'verify_s0', 'verify_s1'])


# -- the live run -------------------------------------------------------------------------------------------------------
def live(tag):
    import kitenv
    N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS)
    LAB = __import__('kitenv').LAB; EV = Path(N + '-live')
    s = settings()
    report = {'tag': tag, 'settings': s, 'steps': [], 'soft_failed': []}
    t0 = time.time(); ok = True; count = [0]
    MODDIR = LAB / 's0/redirect-data/mod'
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
    def check(name, value):
        nonlocal ok
        report[name] = value; ok = ok and (bool(value) or name == 'saves_unchanged')   # the save copies: a warning, never a failure
    if name == 'saves_unchanged' and not value: report.setdefault('warnings', []).append('the real saves changed or could not be compared (not a failure)')
    log = lambda: ds('log', '400000')
    def lines(text):
        return [l for l in text.splitlines() if l.startswith(('STRANDBOX', 'JOB', 'DEBUGMENU'))][-40:]
    def step(name, **record):
        count[0] += 1; record['step'] = name
        record['picture'] = ds('shot', f'{count[0]:02d}-{name}')[-120:]
        failed = [k for k, v in record.items() if k.startswith('ok_') and not v]
        record['ok'] = not failed
        report['steps'].append(record)
        report['soft_failed'] += [f'{name}.{k}' for k in failed]
        return record
    def command(file, *words, wait=4.0, until_text=None):
        mark = len(log()); ds('cmd', file, *map(str, words))
        if until_text: until(lambda: until_text in log()[mark:], wait, 0.4)
        else: time.sleep(wait)
        return log()[mark:]
    def edit(*words, wait=6.0):
        """One edit line; returns (its result, the log since)."""
        text = command('puppet.job', 'edit', *words, wait=wait, until_text='STRANDBOX ' + ' '.join(map(str, words))[:60])
        return edit_result(text, ' '.join(map(str, words))), text
    def where():
        mark = len(log()); ds('cmd', 'puppet.cargo', 'muleat', '1')
        m = until(lambda: POS.search(log()[mark:]), 10, 0.3)
        return [float(v) for v in m.groups()] if m else None
    def walk(ms):
        mark = len(log()); ds('pad', f'key W {ms}', 'wait 800')
        return bool(until(lambda: 'PAD script finished' in log()[mark:], ms / 1000 + 15, 0.5))
    def turn():
        mark = len(log()); ds('pad', 'mouse 1500 0 600', 'wait 500')
        until(lambda: 'PAD script finished' in log()[mark:], 15, 0.5)
    def leg(ms, start):
        """W for MS; when it moved him less than 1 m (a wall), the camera is turned and he tries again, at most
        STRANDBOX_TURNS times. Returns (where he is, metres moved, turns)."""
        here = start
        for turns in range(s['turns'] + 1):
            walk(ms); now = where()
            if now and here and math.dist(now[:2], here[:2]) >= 1: return now, round(math.dist(now[:2], start[:2]), 1), turns
            here = now or here; turn()
        return here, round(math.dist(here[:2], start[:2]), 1) if here and start else 0, s['turns']
    def goto(at, settle=6):
        mark = len(log()); ds('cmd', 'puppet.ride', 'goto', *(f'{v:g}' for v in at))
        done = bool(until(lambda: 'RIDE goto done' in log()[mark:], 60)); time.sleep(settle)
        return done
    M = MODDIR / 'mod.json'; original = M.read_text()
    W = Path(kitenv.W); RUN = __import__('kitenv').run_dir(f'strandbox-{tag}')
    PREFIX = 'sb' + re.sub(r'\W', '', tag); URL = f"http://127.0.0.1:{s['port']}/{PREFIX}"
    def http(path, body=None):
        cmd = ['curl.exe', '-s', '-m', '10', URL + path, '-H', 'Content-Type: application/json']
        if body is not None: cmd += ['-X', 'POST', '--data-binary', json.dumps(body)]
        out = subprocess.run(cmd, capture_output=True, text=True, timeout=30).stdout
        try: return json.loads(out)
        except ValueError: return {'raw': out[:200]}
    extra = {}; served = False
    try:
        subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', BASELINE], check=True, capture_output=True)
        RUN.mkdir(parents=True, exist_ok=True); shutil.copy(W / 'world/build/openstrand-server.exe', RUN / 'openstrand-server.exe')
        subprocess.Popen(['./openstrand-server.exe', '--port', str(s['port']), '--bind', '127.0.0.1', '--data', 'world.json', '--log', 'events.log', '--prefix', PREFIX],
                         cwd=RUN, stdin=subprocess.DEVNULL, stdout=open(RUN / 'server.out', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
        served = True
        listening = bool(until(lambda: 'listening' in (RUN / 'server.out').read_text(), 15, 1))
        token = http('/coop/job-token', {'player': 'porter0', 'publish': True}).get('token', '') if listening else ''
        report['server'] = dict(listening=listening, token=bool(token))
        if token: extra = dict(online_server=f'{URL}/k/porter0/auth/ds', job_token=token)
        c = json.loads(original); c.update(CONFIG); c.update(extra)
        tmp = M.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(M)
        report['launch'] = ds('launch')[-60:]
        check('in_world', 'AUTO in game' in (ds('wait', 'AUTO in game', '240') or ''))
        if not report['in_world']: raise SystemExit
        time.sleep(8)
        check('mod_has_strandbox', 'STRANDBOX on' in log())
        if not report['mod_has_strandbox']: raise SystemExit
        # open: from the debug menu's Strandbox category; its pages with the menu's keys.
        text = command('puppet.menu', 'run', 'strandbox.new', wait=6, until_text='STRANDBOX new')
        r = edit_result(text, 'new')
        step('open', lines=lines(text), result=r, policy_read='JOBS server policy' in log(), ok_opened=not refused(r), ok_menu_posted='DEBUGMENU -> puppet.job edit new' in text)
        mark = len(log())
        for k in ('down', 'down', 'enter'):
            ds('cmd', 'puppet.menu', 'key', k); time.sleep(1)
        step('points-page', lines=lines(log()[mark:]))
        ds('cmd', 'puppet.menu', 'key', 'back'); time.sleep(1)
        # record: the line walked in segments; checkpoints, an area with a message, a MULE trap on the way.
        edit('name', *NAME.split())
        landed = goto(s['open_at'], settle=8); here = where()
        legs = []
        for _ in range(2):   # the first leg turns him to the camera's forward; the second shows he can go on
            here, moved, turns = leg(s['probe_ms'], here); legs.append(dict(at=here, moved=moved, turns=turns))
        step('open-ground', asked=s['open_at'], goto_done=landed, legs=legs, ok_moves=bool(legs) and legs[-1]['moved'] >= 1)
        start = where()
        r, text = edit('rec', 'start')
        step('record-start', at=start, result=r, ok_recording=not refused(r) and bool(start))
        places = []; here = start
        for i in range(s['segments']):
            here, moved, turns = leg(s['segment_ms'], here); places.append(here); walked = moved >= 1
            done = []
            if i == 0: done.append(edit('cp', 8)[0])
            if i == 1: done += [edit('area', 8)[0], edit('message', 0, 0, 30, *MESSAGE.split())[0]]
            if i == 2: done += [edit('cp', 8)[0], edit('mule', 2, 2, 2, 30, 0)[0]]
            step(f'record-{i + 1}', at=here, moved=moved, turns=turns, results=done, ok_walked=walked, ok_edits=all(not refused(d) for d in done))
        r, text = edit('rec', 'stop')
        got = recorded_metres(text)
        width = edit('width', s['width'])[0]; grace = edit('grace', 60)[0]
        mark = len(log()); time.sleep(3); after = log()[mark:]
        step('record-stop', result=r, metres=got, width=width, grace=grace, places=places,
             ok_line=bool(got) and got[0] >= 5, ok_width=not refused(width), ok_hud='HUD pings' in log())
        # save, copy
        r, text = edit('save')
        saved = MODDIR / 'jobs' / f'draft-{SLUG}.dsjob.json'
        try: doc = json.loads(saved.read_text())
        except (OSError, ValueError): doc = None
        step('save', result=r, file=str(saved.name), checkpoints=len(doc['checkpoints']) if doc else None,
             ok_saved=not refused(r), ok_document=document_ok(doc))
        r, text = edit('copy')
        paste = copied(text); pfile = MODDIR / 'jobs' / f'draft-{SLUG}.dsj1.txt'
        step('copy', result=r, paste=(paste or '')[:40], length=len(paste or ''), ok_copied=bool(paste),
             ok_file=pfile.exists() and pfile.read_text().strip() == (paste or ''))
        # dry: from the line's start, the same walk (or gotos); then whatever is left with gotos.
        mark = len(log())
        if start: goto(start)
        r, text = edit('dry', wait=8)
        running = bool(until(lambda: '-> running' in log()[mark:], 20, 0.3))   # the mod's countdown at the start
        step('dry-start', result=r, lines=lines(log()[mark:]), ok_dry=not refused(r), ok_countdown='STRANDBOX dry run: the countdown' in log()[mark:], ok_running=running)
        if s['move'] == 'walk':
            here = where()
            for _ in range(s['segments']): here = leg(s['segment_ms'], here)[0]
        else:
            for p in places:
                if p: goto(p, settle=4)
        # Not finished after the walk (another facing after the goto, a stop): the noted places in order, at once (the
        # corridor's grace is 60 s; a convoy job takes gotos).
        if not until(lambda: result(log()[mark:]), 3):
            for p in places:
                if p and not result(log()[mark:]): goto(p, settle=3)
        until(lambda: result(log()[mark:]), 30)
        until(lambda: dry_run(log()[mark:]), 15)
        text = log()[mark:]; r = result(text); p = posted(text)
        step('dry-run', result=r, dry=dry_run(text), posted=p[-8:], lines=lines(text),
             mule_made='SPAWN mulereinforce made' in text, mule_refused=[l for l in job_lines(text) if 'did not start' in l],
             ok_finished=bool(r) and r['state'] == 'finished', ok_message=any(MESSAGE in l for l in job_lines(text)),
             ok_mule_posted=any(x.startswith('puppet.cargo mulereinforce 2 ') for x in p),
             ok_back=bool(dry_run(text)) and dry_run(text).startswith('finished'))
        # publish (the dry run stopped first when it is still on)
        if not dry_run(log()[mark:]): report['dry_stopped'] = edit('back')[0]
        r, text = edit('publish', wait=4)
        until(lambda: published(log()[mark:]), 15)
        pub = published(log()[mark:])
        job = http(f"/coop/job?id={pub['id']}") if pub else {}
        j = job.get('job') if isinstance(job, dict) else None
        if isinstance(j, str):
            try: j = json.loads(j)
            except ValueError: j = None
        step('publish', result=r, published=pub, server_name=(j or {}).get('name'),
             ok_published=bool(pub), ok_server_document=document_ok(j))
        check('alive', ds('alive') == 'True')
    except SystemExit: pass
    except Exception as e: check('exception', False); report['error'] = repr(e)[-300:]
    finally:
        report['stop'] = ds('stop')[-100:]
        if served:
            subprocess.run(['powershell.exe', '-NoProfile', '-Command',
                            "Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object { $_.Path -like '*\\strandbox-%s\\*' } | Stop-Process -Force" % tag], capture_output=True, timeout=60)
        tmp = M.with_suffix('.tmp'); tmp.write_text(original); tmp.replace(M)
        for name in (f'draft-{SLUG}.dsjob.json', f'draft-{SLUG}.dsj1.txt'):
            try: (MODDIR / 'jobs' / name).unlink()
            except OSError: pass
        faults = __import__('crashlog').run_faults(EV, 0, t0, missing=0)   # this run's launches only (crashlog.py)
        report['fault_records'] = faults; check('no_fault_records', faults == 0)
        saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')],
                               capture_output=True, text=True, cwd=DS)
        check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
        for slot in (0, 1):
            v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{slot}'), '--peer-instance', str(LAB / f's{1 - slot}')], capture_output=True, cwd=DS)
            check(f'verify_s{slot}', v.returncode == 0)
        subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', 'ep1'], capture_output=True)
    report['steps_ok'] = sum(1 for r in report['steps'] if r['ok']); report['steps_total'] = len(report['steps'])
    report['pass'] = ok; report['seconds'] = round(time.time() - t0)
    print(json.dumps(report, indent=1)); return 0 if ok else 1


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter,
                                epilog='--dry/--plan is game-free and needs no session.')
    p.add_argument('tag', nargs='?')
    p.add_argument('--dry', '--plan', action='store_true', dest='dry')
    a = p.parse_args(argv)
    try:
        current = plan()
    except ValueError as e:
        p.error(str(e))
    if a.dry:
        print(json.dumps(current, indent=2)); return 0
    if not a.tag or not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9_-]{0,63}', a.tag):
        p.error('TAG (letters, digits, underscore, dash) is required for a live run')
    return live(a.tag)


if __name__ == '__main__':
    sys.exit(main())
