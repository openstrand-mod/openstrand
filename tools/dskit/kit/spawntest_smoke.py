#!/usr/bin/env python3
"""One copy: the mod's open-world spawner lab commands, live (probes 3-5 of the mod repository's
research/open-world-spawners.md; the commands: its docs/debug-menu.md "Open-world spawners"). Needs a mod build with
them. Usage: spawntest_smoke.py TAG [--dry|--plan]  (dskit smoke spawntest TAG)

s0 on ep3-28h with puppet_probe, game_thread and debug_menu. Every step is soft: it is recorded in `steps` (and
`soft_failed`) and the run goes on, so one run reports everything. Each step takes a picture (`<runtag>-NN-name.png`)
and the `SPAWN` lines the mod logged for it. Parts (SPAWNTEST_PARTS, default bt,move,off,mules):

bt     goto SPAWNTEST_BT (668,252,175: the BT area); read (spawners_read, `catcherat_end 0`, `voidout 0`); the point:
       SPAWNTEST_CATCHER_AT, else 60 m from where the porter landed toward the centre of the loaded territory that holds
       him; `catcherat X Y Z`: the fight started, the game picked the chosen territory, and the catcher (catcher manager
       reader: group_features_read boss) nearer the point than the porter; SPAWNTEST_FIGHT_S s (12), then
       `catcherat_end 101` (send it back, and the mod takes the new cleared sphere out again): the spheres are read every
       5 s for SPAWNTEST_KEEP_CLEAR_S s (70), none may be left (`ok_no_sphere_left`, the mod's `took out` lines).
move   no goto: a territory is loaded only near a BT area (catcherat_move from Lake Knot found none). From the BT
       area, `catcherat_move` to SPAWNTEST_MOVE_TO, default the territory's centre + its encounter radius + each of
       SPAWNTEST_OUTSIDE_M (20,60,120) m east in turn until the game takes one (at 120 m the game picked nothing:
       its territory check wants catcher spawn points in range; the mod now refuses such a place: `tries`): moved and put
       back (no `READ BACK DIFFERS`), the fight, the catcher near the point; `catcherat_end 1`; where the sphere lies.
off    the same distance west (SPAWNTEST_OFF_AT), outside every cleared sphere: a fight, then `catcherat_end 104` (force
       off, spheres taken out): `command_4_wrote_a_sphere` is whether the mod had one to take out.
mules  goto SPAWNTEST_CAMP (1330,216,150: 107 m west of the camp at 1437,216; at 67 m the porter was attacked);
       `mulereinforce 2` (ids, list growth), `mulereinforce 2 X Y Z` 30 m east (each MULE's place from actors.py against
       the point), `mulerelease 0` (ids out of the list and no longer live; the cleanup jobs use), `mulereinforce 1` + `mulerelease 1`
       (the game's expiry, unreliable: it never expired: gone after SPAWNTEST_EXPIRE_S s, 20, or held;
       the MULE's +0x11c and +0x120 are recorded, `expiry_counts`), and when held, goto SPAWNTEST_AWAY (Lake Knot) and
       the same again.

It first waits until the mod's UI state is the world with nothing over it; a refused goto is retried (spawnprobe's
`goto`, `answers`). Each goto records where the porter landed (`muleat 1`) and `height_above_asked`. Before and after the whole run, and
around every fight: the porter's blood (bossprobe_read actors), the voidout craters (`voidout 0`) and the cleared
spheres; `world_changes` lists the craters and cleared spheres the run added. Those are the lab copy's own state (a
crater or a cleared sphere is saved by the game): s0's saves are put back to ep1 at the end and the real saves
are compared as always (`saves_unchanged`), but the copy's game may have written them meanwhile (`copy_saves_note`).
Pass: in the world, the deployed mod knows the spawner commands, alive, no fault record, saves unchanged, both slots
verify. The findings are the steps."""
import argparse, json, math, os, re, subprocess, sys, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from spawnprobe_smoke import places, summary, read_spawners, POS, wait_play, playable, goto as ride_goto

BASELINE = 'ep3-28h'
CONFIG = dict(game_thread=True, puppet_probe=True, debug_menu=True)
PARTS = ('bt', 'move', 'off', 'mules')
FLOAT = r'-?\d+(?:\.\d+)?(?:e[-+]?\d+)?'
XYZ = rf'({FLOAT}),({FLOAT}),({FLOAT})'


def env_point(name, default=None):
    text = os.environ.get(name, default)
    return None if not text else list(places(f'p={text}')[0][1:])


def settings():
    parts = [p.strip() for p in os.environ.get('SPAWNTEST_PARTS', ','.join(PARTS)).split(',') if p.strip()]
    if not parts or any(p not in PARTS for p in parts):
        raise ValueError(f'SPAWNTEST_PARTS: some of {",".join(PARTS)}')
    return dict(parts=parts, bt=env_point('SPAWNTEST_BT', '668,252,175'), catcher_at=env_point('SPAWNTEST_CATCHER_AT'),
                move_to=env_point('SPAWNTEST_MOVE_TO'), off_at=env_point('SPAWNTEST_OFF_AT'), outside_m=[float(v) for v in os.environ.get('SPAWNTEST_OUTSIDE_M', '20,60,120').split(',') if v.strip()],
                camp=env_point('SPAWNTEST_CAMP', '1330,216,150'), away=env_point('SPAWNTEST_AWAY', '1145,295,165'),
                keep_clear_s=int(os.environ.get('SPAWNTEST_KEEP_CLEAR_S', '70')),
                settle_s=int(os.environ.get('SPAWNTEST_SETTLE', '20')), fight_s=int(os.environ.get('SPAWNTEST_FIGHT_S', '12')),
                expire_s=int(os.environ.get('SPAWNTEST_EXPIRE_S', '20')))


# -- game-free helpers (tests) ------------------------------------------------------------------------------------------
def spawn_lines(text):
    return re.findall(r'^SPAWN [^\n]*', text, re.M)


def catcher_point(read, landed, metres=60.0):
    """60 m from LANDED toward the centre of the loaded territory that holds him (east when he stands at it), or None."""
    holding = [t for t in (read.get('catchers') or {}).get('territories', [])
               if t['unit_loaded'] and t['centre'] and math.dist(t['centre'][:2], landed[:2]) <= (t['encounter_radius'] or 0)]
    if not holding:
        return None
    t = min(holding, key=lambda t: math.dist(t['centre'][:2], landed[:2]))
    dx, dy = t['centre'][0] - landed[0], t['centre'][1] - landed[1]; d = math.hypot(dx, dy)
    ux, uy = (dx / d, dy / d) if d > 1 else (1.0, 0.0)
    return [round(landed[0] + metres * ux, 1), round(landed[1] + metres * uy, 1), round(landed[2], 1)]


def territory_of(read, point):
    """The loaded territory nearest POINT (flat distance), or None."""
    loaded = [t for t in (read.get('catchers') or {}).get('territories', []) if t['unit_loaded'] and t['centre']]
    return min(loaded, key=lambda t: math.dist(t['centre'][:2], point[:2])) if loaded else None


def outside_point(territory, east=True, margin=120.0, z=None):
    """A point on the territory's east (or west) side, MARGIN m outside its encounter radius: outside the BT area and
    outside a cleared sphere at its centre (radius = the encounter radius), while the territory itself is still loaded
    (none is loaded away from a BT area, so catcherat_move cannot reach Lake Knot)."""
    c = territory['centre']; d = (territory['encounter_radius'] or 0) + margin
    return [round(c[0] + (d if east else -d), 1), round(c[1], 1), round(c[2] if z is None else z, 1)]


def in_sphere(point, spheres):
    """Inside a cleared sphere: {x, y, radius, seconds left} (game_offsets.md, corrected)."""
    return any(math.dist(point[:2], s[:2]) <= s[2] for s in spheres)


def made(text):
    """`SPAWN mulereinforce made N MULE(s): ids; reinforcement list A -> B`: (ids as ints, A, B) or None."""
    m = re.search(r'^SPAWN mulereinforce made \d+ MULE\(s\):([^;\n]*); reinforcement list (-?\d+) -> (-?\d+)', text, re.M)
    return ([int(v, 16) for v in m.group(1).split()], int(m.group(2)), int(m.group(3))) if m else None


def moved(text):
    """`SPAWN MULE 0x.. from A to B moved, now C`: {id: dict(to, now, moved)}."""
    out = {}
    for m in re.finditer(rf'^SPAWN MULE (0x[0-9a-f]+) from {XYZ} to {XYZ} (moved, now|NOT moved, at) {XYZ}', text, re.M):
        g = m.groups(); out[int(g[0], 16)] = dict(to=[float(v) for v in g[4:7]], now=[float(v) for v in g[8:11]], moved=g[7] == 'moved, now')
    return out


def mule_actors(text):
    """actors.py's MULE rows: {id: dict(at, locator, lod, state, flags, a11c, a120)} (reinforcements have no locator; the
    expiry of a reinforcement counts while +0x11c is 3..5 or bit 6 of +0x120 is clear: `expiry_counts`)."""
    out = {}
    for m in re.finditer(rf'^Mule id ([0-9a-f]+) lod (\d+) at {XYZ} entity \w+ uuid (\S+)(?: state (\d+) flags ([0-9a-f]+) \(copy (\d+) ([0-9a-f]+)\))?', text, re.M):
        g = m.groups(); row = dict(at=[float(g[2]), float(g[3]), float(g[4])], locator=g[5] != 'no-locator', lod=int(g[1]))
        if g[6] is not None:
            row.update(state=int(g[6]), flags=g[7], a11c=int(g[8]), a120=g[9])
            row['expiry_counts'] = 3 <= row['a11c'] <= 5 or not int(g[9], 16) >> 6 & 1
        out[int(g[0], 16)] = row
    return out


def craters(text):
    m = re.findall(r'^VOIDOUT test: (?:\(unreadable\) )?(\d+) craters', text, re.M)
    return int(m[-1]) if m else None


def crater_rows(text):
    return re.findall(r'^VOIDOUT crater [^\n]*', text, re.M)


def plan():
    s = settings()
    steps = []
    if 'bt' in s['parts']:
        steps += [f"goto {s['bt']}", 'spawners_read --json; catcherat_end 0; voidout 0; blood',
                  f"catcherat {s['catcher_at'] or 'landed + 60 m toward the territory centre'}", 'boss read (catcher at), spawners_read',
                  f"wait {s['fight_s']} s; catcherat_end 101 (no cleared sphere left); until {s['keep_clear_s']} s: spawners_read (cleared spheres)"]
    if 'move' in s['parts']:
        steps += [f"catcherat_move {s['move_to'] or 'the BT territory centre + radius + ' + '/'.join(str(int(m)) for m in s['outside_m']) + ' m east, the first the game takes (no goto: a territory is loaded only near a BT area; the game refuses a place without catcher spawn points in range)'}", 'boss read (catcher at)',
                  'catcherat_end 1; catcherat_end 0 (new cleared sphere: distance to the point and to the territory centre)']
    if 'off' in s['parts']:
        steps += [f"catcherat_move {s['off_at'] or 'the same distances west, outside every cleared sphere, the first the game takes'}", f"catcherat_end 104 (force off, no cleared sphere left); until {s['keep_clear_s']} s: spawners_read"]
    if 'mules' in s['parts']:
        steps += [f"goto {s['camp']}", 'mulereinforce 2', 'mulereinforce 2 X Y Z (30 m east); actors.py', 'mulerelease 0; spawners_read; actors.py',
                  f"mulereinforce 1; mulerelease 1; wait {s['expire_s']} s; spawners_read; actors.py (+0x11c, +0x120)",
                  f"if still listed: goto {s['away']}; wait {s['expire_s']} s; spawners_read; actors.py"]
    return dict(feature='spawntest', copies=1, slot=0, baseline=BASELINE, config=CONFIG, settings=s, steps=steps, writes_game=True,
                live_verified=False, soft_steps=True, pictures='<runtag>-NN-name.png per step',
                pass_requires=['in_world', 'mod_has_spawners', 'alive', 'no_fault_records', 'verify_s0', 'verify_s1'])


# -- the live run -------------------------------------------------------------------------------------------------------
def live(tag):
    import kitenv
    N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS)
    LAB = __import__('kitenv').LAB; EV = Path(N + '-live')
    PY = [*__import__('kitenv').WINPY]
    s = settings()
    report = {'tag': tag, 'settings': s, 'steps': [], 'soft_failed': [], 'world_changes': {},
              'copy_saves_note': 'craters and cleared spheres are saved by the game in the lab copy s0; s0 is put back to ep1 at the end'}
    t0 = time.time(); ok = True; count = [0]
    win = lambda p: subprocess.check_output(['wslpath', '-w', str(TOOLS / p)], text=True).strip()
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
    pid = None
    def windows(script, *args, timeout=90):
        try:
            r = subprocess.run(PY + [win(script), str(pid), *map(str, args)], capture_output=True, text=True, timeout=timeout)
            return r.stdout if r.returncode == 0 else dict(error=(r.stderr or r.stdout)[-300:])
        except subprocess.TimeoutExpired:
            return dict(error=f'timed out after {timeout} s')
    def as_json(out):
        if isinstance(out, dict): return out
        try: return json.loads(out)
        except ValueError: return dict(error='not JSON: ' + out[-200:])
    def spawners(): return read_spawners(PY, win('spawners_read.py'), pid)
    def boss(): return as_json(windows('group_features_read.py', 'boss'))
    def blood():
        r = as_json(windows('bossprobe_read.py', 'actors', '30'))
        return dict(blood=r.get('porter_blood'), porter_at=r.get('porter_at')) if 'error' not in r else r
    def mules():
        out = windows('actors.py'); return out if isinstance(out, dict) else mule_actors(out)
    def command(*words, wait=4.0, until_text=None):
        """A puppet.cargo command; the log lines it added (after WAIT s, or as soon as UNTIL_TEXT shows)."""
        mark = len(log()); ds('cmd', 'puppet.cargo', *map(str, words))
        if until_text: until(lambda: until_text in log()[mark:], wait, 0.5)
        else: time.sleep(wait)
        return log()[mark:]
    def step(name, **record):
        count[0] += 1; record['step'] = name
        record['picture'] = ds('shot', f'{count[0]:02d}-{name}')[-120:]
        failed = [k for k, v in record.items() if k.startswith('ok_') and not v]
        record['ok'] = not failed
        report['steps'].append(record)
        report['soft_failed'] += [f'{name}.{k}' for k in failed]
        return record
    def goto(name, at):
        done, answers = ride_goto(ds, log, at)
        time.sleep(s['settle_s'])
        mark = len(log()); ds('cmd', 'puppet.cargo', 'muleat', '1')
        m = until(lambda: POS.search(log()[mark:]), 10, 0.3)
        landed = [float(v) for v in m.groups()] if m else None
        near = bool(landed) and math.dist(landed[:2], at[:2]) < 30
        step(f'goto-{name}', asked=at, answers=answers, landed=landed, height_above_asked=round(landed[2] - at[2], 1) if landed else None,
             ok_goto_done=done, ok_landed_near=near)
        return landed if near else None
    def state(label):
        """Blood, craters and cleared spheres now (recorded under LABEL)."""
        text = command('voidout', '0', wait=3, until_text='VOIDOUT test')
        read = spawners()
        row = dict(blood_now=blood(), craters=craters(text), crater_rows=crater_rows(text),
                   cleared=(read.get('catchers') or {}).get('cleared_spheres') if 'error' not in read else read,
                   fight_active=sum(1 for r in (read.get('catchers') or {}).get('records', []) if r.get('active')) if 'error' not in read else None)
        report.setdefault('state', {})[label] = row
        return row, read
    def quiet(secs=60):
        """Until no catcher fight runs (the guard would refuse the next request)."""
        return bool(until(lambda: (lambda r: 'error' not in r and not any(x.get('active') for x in r['catchers']['records']))(spawners()), secs, 3))
    def fight(name, verb, point, text=None):
        text = text if text is not None else command(verb, *(f'{v:g}' for v in point), wait=10, until_text='SPAWN catcher fight started')
        lines = spawn_lines(text); time.sleep(4)
        b = boss(); porter = blood()
        catchers = [c for c in (b.get('catchers') or []) if c.get('at')] if 'error' not in b else []
        here = (porter.get('porter_at') if isinstance(porter, dict) else None)
        near = [dict(id=c.get('id'), kind=c.get('kind'), at=c['at'], to_point=round(math.dist(c['at'], point), 1),
                     to_porter=round(math.dist(c['at'], here), 1) if here else None) for c in catchers]
        started = any(l.startswith('SPAWN catcher fight started') for l in lines)
        return step(name, point=point, lines=lines, catchers=near, porter=porter, boss_error=b.get('error'),
                    refused=[l for l in lines if ' refused: ' in l],
                    ok_spawn_lines=bool(lines), ok_fight_started=started,
                    ok_picked_chosen=any('picked territory the chosen one' in l for l in lines),
                    ok_catcher_near_point=bool(near) and all(c['to_porter'] is None or c['to_point'] < c['to_porter'] for c in near))
    def end(name, mode):
        """catcherat_end MODE; with 101/104 the spheres are watched until the mod's keep-clear is over: none may stay."""
        mark = len(log()); before = spheres_now()
        lines = spawn_lines(command('catcherat_end', mode, wait=6))
        record = dict(lines=lines, spheres_before=before, ok_sent=any(f'catcher command {mode % 100}' in l for l in lines))
        if mode >= 100:
            seen = []
            end_at = time.time() + s['keep_clear_s']
            while time.time() < end_at:
                seen.append(len(spheres_now())); time.sleep(5)
            text = log()[mark:]
            record.update(counts=seen, took_out=re.findall(r'^SPAWN took out \d+[^\n]*', text, re.M),
                          keep_clear_over=re.findall(r'^SPAWN keep-clear over[^\n]*', text, re.M), spheres_after=spheres_now())
            record['ok_no_sphere_left'] = len(record['spheres_after']) <= len(before)
        else:
            time.sleep(5)
        after = spawn_lines(command('catcherat_end', 0, wait=3))
        record.update(read_after=after, new_cleared=[l for l in lines + after if 'new cleared sphere' in l])
        return step(name, **record)
    def spheres_now():
        r = spawners(); return (r.get('catchers') or {}).get('cleared_spheres', []) if 'error' not in r else []
    M = LAB / 's0/redirect-data/mod/mod.json'; original = M.read_text()
    try:
        subprocess.run(['python3', str(TOOLS / 'savebase.py'), 's0', BASELINE], check=True, capture_output=True)
        c = json.loads(original); c.update(CONFIG)
        tmp = M.with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(M)
        report['launch'] = ds('launch')[-60:]
        check('in_world', 'AUTO in game' in (ds('wait', 'AUTO in game', '240') or ''))
        if not report['in_world']: raise SystemExit
        pid = json.loads((EV / f'run-{tag}.json').read_text())['pid']
        report['play'] = wait_play(ds, log); report['playable'] = playable(report['play'])
        # The deployed mod must know the commands: a read-only end answers with SPAWN lines (else CARGO refused).
        probe = command('catcherat_end', 0, wait=6, until_text='SPAWN catcherat_end after')
        check('mod_has_spawners', bool(spawn_lines(probe)))
        if not report['mod_has_spawners']:
            report['mod_answer'] = probe[-300:]; raise SystemExit
        first, _ = state('start')
        if 'bt' in s['parts']:
            landed = goto('bt', s['bt'])
            read = spawners(); state('bt-before')
            point = s['catcher_at'] or (catcher_point(read, landed) if landed and 'error' not in read else None)
            step('bt-read', summary=summary(read, landed) if 'error' not in read else read, point=point, ok_point=bool(point))
            if point:
                fight('bt-catcherat', 'catcherat', point)
                time.sleep(s['fight_s']); step('bt-fight', porter=blood())
                end('bt-end101', 101); state('bt-after'); step('bt-quiet', ok_no_fight_left=quiet())
        bt_read = None
        if 'move' in s['parts'] or 'off' in s['parts']:
            if 'bt' not in s['parts']:
                goto('bt', s['bt'])
            bt_read = spawners(); here = blood().get('porter_at') or s['bt']
            territory = territory_of(bt_read, here) if 'error' not in bt_read else None
            step('outside-read', territory=territory, ok_territory=bool(territory))
        def outside(name, east, fixed):
            """catcherat_move at each distance outside the territory in turn until the game takes one (the mod refuses a
            place its territory check refuses: `tries`); the fight's step for that one, or None."""
            tries = []
            for m in ([None] if fixed else s['outside_m']):
                point = fixed or outside_point(territory, east, m, here[2])
                if in_sphere(point, spheres_now()):
                    tries.append(dict(outside_m=m, point=point, answer='inside a cleared sphere: not sent')); continue
                text = command('catcherat_move', *(f'{v:g}' for v in point), wait=10, until_text='SPAWN catcher fight started')
                lines = spawn_lines(text)
                if any(l.startswith('SPAWN catcher fight started') for l in lines):
                    f = fight(name, 'catcherat_move', point, text); f['tries'] = tries; f['outside_m'] = m
                    f['ok_moved'] = any(l.startswith('SPAWN moving territory') for l in f['lines'])
                    f['ok_restored'] = any('centre put back' in l for l in f['lines']) and not any('READ BACK DIFFERS' in l for l in f['lines'])
                    for k in ('ok_moved', 'ok_restored'):
                        if not f[k]: report['soft_failed'].append(f'{name}.{k}'); f['ok'] = False
                    return f
                tries.append(dict(outside_m=m, point=point, answer=next((l for l in lines if ' refused: ' in l or 'no fight' in l), lines[-1:] or 'no answer')))
            step(name, tries=tries, ok_a_distance_taken=False)
            return None
        if 'move' in s['parts'] and territory:
            if outside('move-catcherat', True, s['move_to']):
                time.sleep(s['fight_s'])
                e = end('move-end1', 1); e['ok_cleared_sphere_located'] = bool(e['new_cleared'])
                if not e['ok_cleared_sphere_located']: report['soft_failed'].append('move-end1.ok_cleared_sphere_located'); e['ok'] = False
                state('move-after'); step('move-quiet', ok_no_fight_left=quiet())
        if 'off' in s['parts'] and territory:
            if outside('off-catcherat', False, s['off_at']):
                time.sleep(s['fight_s'])
                e = end('off-end104', 104)
                e['command_4_wrote_a_sphere'] = bool(e.get('took_out'))
                state('off-after'); step('off-quiet', ok_no_fight_left=quiet())
        if 'mules' in s['parts']:
            landed = goto('camp', s['camp'])
            before = spawners(); report['mules_before'] = (before.get('reinforce') if 'error' not in before else before)
            text = command('mulereinforce', 2, wait=8, until_text='SPAWN mulereinforce made')
            got = made(text); ids = got[0] if got else []
            live1 = mules()
            step('mules-2', lines=spawn_lines(text), made=got, actors={hex(i): live1.get(i) for i in ids} if isinstance(live1, dict) and 'error' not in live1 else live1,
                 ok_made=bool(ids), ok_list_grew=bool(got) and got[2] - got[1] == len(ids),
                 ok_no_locator=isinstance(live1, dict) and all(i in live1 and not live1[i]['locator'] for i in ids))
            target = [landed[0] + 30, landed[1], landed[2]] if landed else None
            if target:
                text = command('mulereinforce', 2, *(f'{v:g}' for v in target), wait=10, until_text='SPAWN mulereinforce made')
                got2 = made(text); ids2 = got2[0] if got2 else []; time.sleep(3)
                live2 = mules(); places_ = {i: live2.get(i) for i in ids2} if isinstance(live2, dict) else {}
                gaps = {hex(i): round(math.dist(p['at'], target), 1) for i, p in places_.items() if p}
                step('mules-2-moved', lines=spawn_lines(text), made=got2, moved=moved(text), target=target, gaps_m=gaps,
                     ok_made=bool(ids2), ok_moved=bool(ids2) and all(v['moved'] for v in moved(text).values()) and len(moved(text)) == len(ids2),
                     # Placed: the mod's own read right after the teleport; the actors.py places 3 s later show how far
                     # they walked off on their own (5 m and 43 m).
                     ok_at_target=len(moved(text)) == len(ids2) and all(math.dist(v['now'][:2], v['to'][:2]) < 2 for v in moved(text).values()),
                     walked_off_m=gaps)
                ids += ids2
            text = command('mulerelease', 0, wait=6)
            read = spawners(); listed = [int(v, 16) for v in (read.get('reinforce') or {}).get('ids', [])] if 'error' not in read else None
            live3 = mules()
            step('mules-release0', lines=spawn_lines(text), listed_after=listed, made=[hex(i) for i in ids],
                 ok_released=bool(ids) and all(f'SPAWN MULE {i:#x} released' in text for i in ids),
                 ok_out_of_list=listed is not None and not set(ids) & set(listed),
                 ok_not_live=isinstance(live3, dict) and 'error' not in live3 and not set(ids) & set(live3))
            text = command('mulereinforce', 1, wait=8, until_text='SPAWN mulereinforce made')
            got = made(text); one = got[0] if got else []
            text2 = command('mulerelease', 1, wait=4)
            def expiry(name):
                time.sleep(s['expire_s'])
                read = spawners(); listed = [int(v, 16) for v in (read.get('reinforce') or {}).get('ids', [])] if 'error' not in read else None
                live4 = mules(); rows = {hex(i): live4.get(i) for i in one} if isinstance(live4, dict) and 'error' not in live4 else live4
                held = bool(one) and listed is not None and bool(set(one) & set(listed))
                step(name, lines=spawn_lines(text) + spawn_lines(text2), made=[hex(i) for i in one], listed_after=listed, actors=rows, held=held,
                     ok_made=bool(one), ok_lifetime_set=any('lifetime set' in l for l in spawn_lines(text2)),
                     ok_expired=bool(one) and listed is not None and not held and isinstance(live4, dict) and 'error' not in live4 and not set(one) & set(live4))
                return held, read
            held, read = expiry('mules-expire')
            if held:   # the expiry may count only out of the porter's reach: go away and look again
                goto('away', s['away']); held, read = expiry('mules-expire-away')
            report['mules_after'] = read.get('reinforce') if 'error' not in read else read
        last, _ = state('end')
        report['world_changes'] = dict(
            craters=[first['craters'], last['craters']], crater_rows_added=[r for r in last['crater_rows'] if r not in first['crater_rows']],
            cleared_spheres_added=[x for x in (last['cleared'] or []) if isinstance(first['cleared'], list) and x not in first['cleared']]
            if isinstance(last['cleared'], list) else last['cleared'],
            blood=[first['blood_now'], last['blood_now']])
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
