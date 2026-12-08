#!/usr/bin/env python3
"""One copy, read-only: what an open-world spawner would find at a few places (probe 1 of the mod repository's
research/open-world-spawners.md). Usage: spawnprobe_smoke.py TAG [--dry|--plan]  (dskit smoke spawnprobe TAG)

s0 on the Episode 3 baseline (ep3-28h) with game_thread and puppet_probe. For each place of SPAWNPROBE_AT (default:
the BT area by 668,252; open ground by Lake Knot City at 1145,295; about 107 m west of the MULE camp at 1437,216: at 67 m
was attacked and fainted after the reads) in turn:
  0. (once) until the mod's UI state is the world with nothing over it (`play`): `AUTO in game` can come while the load
     still runs, and a goto then is refused;
  1. `ds cmd puppet.ride goto X Y Z` (the mod's own native teleport since the debug menu's fix; it lands on the
     highest surface under the point, so Z is the ground's height where known), `RIDE goto done` in the log; a refused
     or unanswered goto is retried (three tries, `goto_answers`) once the world is playable again;
  2. SPAWNPROBE_SETTLE s (default 20) to stream in, then where the porter landed (`muleat 1`'s `porter at`);
  3. `spawners_read.py PID --json` and, unless SPAWNPROBE_PATHS=0, `spawners_read.py PID --json --paths` (the heap scan
     for loaded patrol paths, up to SPAWNPROBE_PATHS_TIMEOUT s, default 240), each saved whole beside the report as
     `<runtag>-spawners-<place>.json` / `-paths.json`, with a summary in the report (`places.<place>.summary`).
SPAWNPROBE_AT overrides the places: `X,Y,Z;X,Y,Z` or `name=X,Y,Z;...` (at most eight).
Every per-place step is soft (recorded in `soft_failed`, the run goes on). Pass: in the world, at least one read, alive,
no fault record, saves unchanged, both slots verify. Nothing is written to the game: no spawner command is sent.
The summary per place: territories and which have their catcher unit loaded (and free), the ones whose sphere holds the
place, `catcher_types_spawnable_here`, the catcher and MULE units (pool, live, ReinforceMaxCount and made), the
reinforcement list, fight records and cleared spheres, patrol paths (count, nearest first node), and
`whale_or_titan_loaded` (the research expects false outside the replays)."""
import argparse, json, math, os, re, subprocess, sys, time
from pathlib import Path

BASELINE = 'ep3-28h'
CONFIG = dict(game_thread=True, puppet_probe=True)
DEFAULT_AT = 'bt_area=668,252,175;lake_knot=1145,295,165;mule_camp=1330,216,150'
SETTLE = int(os.environ.get('SPAWNPROBE_SETTLE', '20'))
PATHS = os.environ.get('SPAWNPROBE_PATHS', '1') != '0'
PATHS_TIMEOUT = int(os.environ.get('SPAWNPROBE_PATHS_TIMEOUT', '240'))
READ_TIMEOUT = 90
POS = re.compile(r'MULEPOS test: \d+ MULEs, porter at ([-\d.e]+),([-\d.e]+),([-\d.e]+)')


def places(text=None):
    """SPAWNPROBE_AT: [(name, x, y, z)]; ValueError on anything else."""
    text = DEFAULT_AT if text is None else text
    out = []
    for i, part in enumerate(p.strip() for p in text.split(';') if p.strip()):
        name, _, xyz = part.rpartition('=')
        name = name.strip() or f'at{i + 1}'
        if not re.fullmatch(r'[A-Za-z0-9_]{1,24}', name):
            raise ValueError(f'place name {name!r}: letters, digits, underscore')
        values = [v.strip() for v in xyz.split(',')]
        if len(values) != 3:
            raise ValueError(f'{part!r}: X,Y,Z')
        x, y, z = (float(v) for v in values)
        if not all(math.isfinite(v) and abs(v) <= 100000 for v in (x, y, z)):
            raise ValueError(f'{part!r}: out of range')
        out.append((name, x, y, z))
    if not 1 <= len(out) <= 8 or len({n for n, *_ in out}) != len(out):
        raise ValueError('one to eight places, each name once')
    return out


BLOCKING = ('Loading', 'Cutscene', 'PauseMenu', 'SystemPause', 'Setup', 'TerminalOperation', 'Faint', 'next=')


def playable(state):
    """A `UI state:` line of the world with nothing over it (`AUTO in game` can come while the load still
    runs, `UI state: gameplay ... next=Loading`, and the first goto is refused)."""
    return bool(state) and state.startswith('UI state: gameplay') and 'world=1' in state and not any(b in state for b in BLOCKING)


def wait_play(ds, log, timeout=180, sleep=time.sleep, clock=time.monotonic):
    """Asks the mod's UI state every few seconds until the world is playable; the last state line seen, playable or not."""
    end = clock() + timeout; last = ''
    while True:
        mark = len(log()); ds('cmd', 'puppet.ui', 'state'); sleep(2)
        lines = re.findall(r'^UI state: .*$', log()[mark:], re.M)
        last = lines[-1] if lines else last
        if playable(last) or clock() >= end:
            return last
        sleep(2)


def goto(ds, log, at, tries=3, wait=30, sleep=time.sleep, clock=time.monotonic):
    """`puppet.ride goto X Y Z` until the mod answers `RIDE goto done`; a refused or unanswered try is retried after the
    world is playable again. (done, the answers in order)."""
    answers = []
    for attempt in range(tries):
        if attempt:
            sleep(5); wait_play(ds, log, 90, sleep, clock)
        mark = len(log()); ds('cmd', 'puppet.ride', 'goto', *(f'{v:g}' for v in at))
        end = clock() + wait; answer = None
        while answer is None and clock() < end:
            sleep(1)
            m = re.search(r'^RIDE goto (done|refused|unavailable[^\n]*)', log()[mark:], re.M)
            answer = m.group(1) if m else None
        answers.append(answer or 'no answer')
        if answer == 'done':
            return True, answers
    return False, answers


def distance(a, b):
    return math.dist(a[:3], b[:3]) if a and b else None


def summary(read, at=None):
    """What a spawners_read.py --json result says about one place (game-free; AT None: no distances)."""
    catchers = read.get('catchers') or {}
    territories = catchers.get('territories') or []
    def row(t):
        d = distance(t['centre'], at)
        return dict(uuid=t['uuid'][:12], type=t['type'], centre=t['centre'], radius=t['encounter_radius'],
                    distance=None if d is None else round(d), unit_loaded=t['unit_loaded'], unit_free=t['unit_free'])
    near = sorted((row(t) for t in territories), key=lambda r: (r['distance'] is None, r['distance'] or 0))
    units = read.get('units') or []
    paths = read.get('patrol_paths')
    first = [distance(p['first'], at) for p in paths or [] if p.get('first') and at]
    loaded_types = {t['type'] for t in territories if t['unit_loaded']} | {u.get('catcher_type') for u in units if u['class'].startswith('Catcher')}
    return dict(
        territories=len(territories), loaded=[r for r in near if r['unit_loaded']],
        inside=[r['uuid'] for r in near if None not in (r['radius'], r['distance']) and r['distance'] <= r['radius']],
        nearest=near[:3], spawnable=read.get('catcher_types_spawnable_here'),
        catcher_units=[{k: u.get(k) for k in ('index', 'class', 'pool', 'live', 'free', 'catcher_type')} for u in units if u['class'].startswith('Catcher')],
        mule_units=[{k: u.get(k) for k in ('index', 'pool', 'live', 'free', 'default_unit', 'reinforce_max', 'reinforce_used')}
                    for u in units if u['class'] == 'Mule'],
        reinforce=(read.get('reinforce') or {}).get('count'),
        fight_active=sum(1 for r in catchers.get('records') or [] if r.get('active')),
        cleared=len(catchers.get('cleared_spheres') or []),
        paths=None if paths is None else len(paths),
        nearest_path_m=round(min(first)) if first else None,
        whale_or_titan_loaded=bool(loaded_types & {'whale', 'titan'}))


def plan(text=None):
    at = places(os.environ.get('SPAWNPROBE_AT') if text is None else text)
    steps = []
    for name, x, y, z in at:
        steps += [f'ds cmd puppet.ride goto {x:g} {y:g} {z:g} (up to 3 tries)', f'wait RIDE goto done; {SETTLE} s',
                  'ds cmd puppet.cargo muleat 1', f'spawners_read.py PID --json -> <runtag>-spawners-{name}.json']
        if PATHS:
            steps.append(f'spawners_read.py PID --json --paths (<= {PATHS_TIMEOUT} s) -> <runtag>-spawners-{name}-paths.json')
    steps.insert(0, 'until UI state: gameplay with nothing over it (puppet.ui state)')
    return dict(feature='spawnprobe', copies=1, slot=0, baseline=BASELINE, config=CONFIG, places=[dict(name=n, at=[x, y, z]) for n, x, y, z in at],
                settle_s=SETTLE, paths=PATHS, paths_timeout_s=PATHS_TIMEOUT, steps=steps, writes_game=False, live_verified=False,
                pass_requires=['in_world', 'read_any', 'alive', 'no_fault_records', 'verify_s0', 'verify_s1'])


def read_spawners(py, script, pid, paths=False, timeout=READ_TIMEOUT, run=subprocess.run):
    """spawners_read.py on the game (Windows Python): its JSON, or {'error': ...}."""
    args = [*py, script, str(pid), '--json'] + (['--paths'] if paths else [])
    try:
        r = run(args, capture_output=True, text=True, timeout=timeout)
    except subprocess.TimeoutExpired:
        return dict(error=f'timed out after {timeout} s')
    if r.returncode:
        return dict(error=(r.stderr or r.stdout)[-400:])
    try:
        return json.loads(r.stdout)
    except ValueError:
        return dict(error='not JSON: ' + r.stdout[-200:])


def live(tag):
    import kitenv
    N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS)
    LAB = __import__('kitenv').LAB; EV = Path(N + '-live')
    PY = [*__import__('kitenv').WINPY]
    report = {'tag': tag, 'places': {}, 'soft_failed': []}; t0 = time.time(); ok = True
    script = subprocess.check_output(['wslpath', '-w', str(TOOLS / 'spawners_read.py')], text=True).strip()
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
    def soft(place, name, value):
        report['places'][place][name] = value
        if not value: report['soft_failed'].append(f'{place}.{name}')
        return value
    log = lambda: ds('log', '400000')
    M = LAB / 's0/redirect-data/mod/mod.json'; original = M.read_text()
    try:
        at = places(os.environ.get('SPAWNPROBE_AT'))
        subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', BASELINE], check=True, capture_output=True)
        c = json.loads(original); c.update(CONFIG)
        tmp = M.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(M)
        report['launch'] = ds('launch')[-60:]
        check('in_world', 'AUTO in game' in (ds('wait', 'AUTO in game', '240') or ''))
        if not report['in_world']: raise SystemExit
        pid = json.loads((EV / f'run-{tag}.json').read_text())['pid']
        report['play'] = wait_play(ds, log); report['playable'] = playable(report['play']); reads = 0
        for name, x, y, z in at:
            report['places'][name] = dict(asked=[x, y, z])
            done, report['places'][name]['goto_answers'] = goto(ds, log, (x, y, z))
            soft(name, 'goto_done', done)
            time.sleep(SETTLE)
            mark = len(log()); ds('cmd', 'puppet.cargo', 'muleat', '1')
            m = until(lambda: POS.search(log()[mark:]), 10, 0.3)
            landed = [float(v) for v in m.groups()] if m else None
            report['places'][name]['landed'] = landed
            if soft(name, 'landed_near', bool(landed) and math.dist(landed[:2], (x, y)) < 30):
                report['places'][name]['height_above_asked'] = round(landed[2] - z, 1)
            for paths in (False, True) if PATHS else (False,):
                read = read_spawners(PY, script, pid, paths, PATHS_TIMEOUT if paths else READ_TIMEOUT)
                key = 'read_paths' if paths else 'read'
                if soft(name, key, 'error' not in read):
                    (EV / f'{tag}-spawners-{name}{"-paths" if paths else ""}.json').write_text(json.dumps(read, indent=1))
                    report['places'][name]['summary' + ('_paths' if paths else '')] = summary(read, landed or [x, y, z])
                    reads += 1
                else:
                    report['places'][name][key + '_error'] = read['error']
        check('read_any', reads > 0)
        check('alive', ds('alive') == 'True')
    except SystemExit: pass
    except Exception as e: check('exception', False); report['error'] = repr(e)[-300:]
    finally:
        report['stop'] = ds('stop')[-100:]
        tmp = M.with_suffix('.tmp'); tmp.write_text(original); tmp.replace(M)
        faults = __import__('crashlog').run_faults(EV, 0, t0, missing=0)   # this run's launches only (crashlog.py)
        report['fault_records'] = faults; check('no_fault_records', faults == 0)
        saves = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', N + '-save-before.json', '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')],
                               capture_output=True, text=True, cwd=DS)
        check('saves_unchanged', '"changes": []' in saves.stdout and saves.returncode == 0)
        for s in (0, 1):
            v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS)
            check(f'verify_s{s}', v.returncode == 0)
        subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', 'ep1'], capture_output=True)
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
        p.error(f'SPAWNPROBE_AT: {e}')
    if a.dry:
        print(json.dumps(current, indent=2)); return 0
    if not a.tag or not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9_-]{0,63}', a.tag):
        p.error('TAG (letters, digits, underscore, dash) is required for a live run')
    return live(a.tag)


if __name__ == '__main__':
    sys.exit(main())
