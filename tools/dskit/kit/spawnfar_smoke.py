#!/usr/bin/env python3
"""One copy: a catcher fight far from every BT area with a kept territory (the mod's `catcherkeep`, `catcherkept`,
`catcherfar`, `catcherfar_drop`; mod docs/debug-menu.md "Open-world spawners", game_offsets.md "Catcher fights
anywhere"). Needs a mod build with them. Usage: spawnfar_smoke.py TAG [--dry|--plan]
(dskit smoke spawnfar TAG). The titan and whale (kept in their replay arenas) are bosses map mode with
BOSSES_SPAWNFAR=1.

s0 on ep3-28h with puppet_probe, game_thread and debug_menu. Every step is soft: recorded in `steps` (and
`soft_failed`), the run goes on; each step takes a picture (`<runtag>-NN-name.png`) and keeps the `SPAWN` lines the mod
logged for it. Parts (SPAWNFAR_PARTS, default none,keep,far):

none   before anything is kept, where the save starts: `catcherkept` (0 kept) and `catcherfar` SPAWNFAR_AHEAD_M (40) m
       east of the porter: refused, asking for a catcherkeep (`ok_refused_without_keep`), no fight.
keep   goto SPAWNFAR_BT (668,252,175: the BT area); `catcherkeep` (any type): the nearest loaded territory kept, one
       reference more on it and on its unit resource (`refs`); `catcherkept`: intact, listed 1, unit loaded.
far    goto SPAWNFAR_AWAY (1145,295,165: Lake Knot's edge, about 430 m from the territory's centre: a read found no
       territory there), SPAWNFAR_SETTLE s (20); `catcherkept`: the finding is whether the kept objects outlived their file
       (`kept_after_leaving`: intact or the reason, listed 0 and the unit gone are expected); spawners_read (no territory,
       which catcher units). Then `catcherfar` SPAWNFAR_AHEAD_M m east of the porter without S: refused (the territory's
       scene record T+0x1e0 is null away from its area; the game's pick crashed on it) and unlisted again; then
       with S = SPAWNFAR_STAND_IN (1: a stand-in record while listed; 0 repeats the refusal) (outside every cleared sphere): the
       territory listed again (`listing it`), the unit made, the fight started at the point (the catcher manager reader:
       group_features_read boss, the catcher nearer the point than the porter), pictures at once and after SPAWNFAR_FIGHT_S
       (12), `catcherkept` during the fight (listed 1, unit loaded); `catcherat_end 101` (send it back, the new cleared
       sphere taken out; none may stay over SPAWNFAR_KEEP_CLEAR_S, 70); until no fight runs (90 s); `catcherfar_drop 1`
       (centre back, unlisted, references given back) and `catcherkept` (0 kept); spawners_read again (no territory left).

Before and after the run and around the fight: the porter's blood, the voidout craters (`voidout 0`) and the cleared
spheres; `world_changes` lists what the run added (the lab copy's own state; s0's saves go back to ep1 at the end).
Pass: in the world, the deployed mod knows the commands, alive, no fault record, saves unchanged, both slots verify. The
findings are the steps."""
import argparse, json, math, os, re, subprocess, sys, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from spawnprobe_smoke import places, summary, read_spawners, POS, wait_play, playable, goto as ride_goto
from spawntest_smoke import spawn_lines, in_sphere, craters, crater_rows

BASELINE = 'ep3-28h'
CONFIG = dict(game_thread=True, puppet_probe=True, debug_menu=True)
PARTS = ('none', 'keep', 'far')
FLOAT = r'-?\d+(?:\.\d+)?(?:e[-+]?\d+)?'


def env_point(name, default=None):
    text = os.environ.get(name, default)
    return None if not text else list(places(f'p={text}')[0][1:])


def settings():
    parts = [p.strip() for p in os.environ.get('SPAWNFAR_PARTS', ','.join(PARTS)).split(',') if p.strip()]
    if not parts or any(p not in PARTS for p in parts):
        raise ValueError(f'SPAWNFAR_PARTS: some of {",".join(PARTS)}')
    if 'far' in parts and 'keep' not in parts:
        raise ValueError('SPAWNFAR_PARTS: far needs keep (a territory is kept at the BT area first)')
    return dict(parts=parts, bt=env_point('SPAWNFAR_BT', '668,252,175'), away=env_point('SPAWNFAR_AWAY', '1145,295,165'),
                ahead_m=float(os.environ.get('SPAWNFAR_AHEAD_M', '40')), type=int(os.environ.get('SPAWNFAR_TYPE', '8')),
                keep_clear_s=int(os.environ.get('SPAWNFAR_KEEP_CLEAR_S', '70')), settle_s=int(os.environ.get('SPAWNFAR_SETTLE', '20')),
                fight_s=int(os.environ.get('SPAWNFAR_FIGHT_S', '12')), stand_in=int(os.environ.get('SPAWNFAR_STAND_IN', '1')))


# -- game-free helpers (tests) ------------------------------------------------------------------------------------------
def ahead(porter, metres):
    """METRES east of PORTER at his height, or None."""
    return [round(porter[0] + metres, 1), round(porter[1], 1), round(porter[2], 1)] if porter else None


def trap_point(porter, metres, ground_z, slack=30.0):
    """METRES east of PORTER, at his height when he stands within SLACK m of GROUND_Z (the ground measured at that place),
    else at GROUND_Z (after a goto out of a replay arena he hung at z 446 and 547 over ground at about 149). (point,
    whether his own height was used), or (None, False)."""
    if not porter: return None, False
    on_ground = ground_z is None or abs(porter[2] - ground_z) <= slack
    return [round(porter[0] + metres, 1), round(porter[1], 1), round(porter[2] if on_ground else ground_z, 1)], on_ground


def keep_refs(text):
    """`SPAWN catcherkeep: kept territory ... references A -> B, resource C -> D`: dict or None."""
    m = re.search(r'^SPAWN catcherkeep: kept territory (\w+) \((\w+), [^\n]*references (\d+) -> (\d+), resource (\d+) -> (\d+)', text, re.M)
    if not m: return None
    g = m.groups()
    return dict(uuid=g[0], type=g[1], territory=[int(g[2]), int(g[3])], resource=[int(g[4]), int(g[5])])


def kept_rows(text):
    """`SPAWN kept UUID (type, T, resource R): intact, references a/b, listed n, unit loaded, free k` (or the reason it
    is not intact): one dict per row, in order."""
    out = []
    for m in re.finditer(r'^SPAWN kept (\w+) \((\w+), (0x[0-9a-f]+), resource (0x[0-9a-f]+)\): ([^\n]*)', text, re.M):
        uuid, kind, t, r, rest = m.groups()
        row = dict(uuid=uuid, type=kind, intact=rest.startswith('intact'))
        if row['intact']:
            q = re.search(r'references (\d+)/(\d+), listed (\d+), unit (not loaded|loaded, free (\d+))', rest)
            if q:
                row.update(references=[int(q.group(1)), int(q.group(2))], listed=int(q.group(3)), unit_loaded=q.group(4) != 'not loaded',
                           unit_free=int(q.group(5)) if q.group(5) else None)
        else:
            row['reason'] = rest
        out.append(row)
    return out


def kept_count(text):
    m = re.findall(r'^SPAWN catcherkept: (\d+) kept', text, re.M)
    return int(m[-1]) if m else None


def far_started(lines):
    return any(l.startswith('SPAWN far catcher fight started') for l in lines)


def plan():
    s = settings()
    steps = []
    if 'none' in s['parts']:
        steps += ['catcherkept (0 kept)', f"catcherfar porter + {s['ahead_m']:g} m east: refused (nothing kept)"]
    if 'keep' in s['parts']:
        steps += [f"goto {s['bt']}", f"catcherkeep {s['type']} (references +1 on the territory and its unit resource)",
                  'catcherkept (intact, listed 1, unit loaded)']
    if 'far' in s['parts']:
        steps += [f"goto {s['away']}; wait {s['settle_s']} s", 'catcherkept (did the kept objects outlive their file?); spawners_read',
                  f"catcherfar porter + {s['ahead_m']:g} m east {s['type']} (no S: refused, the scene record is null, unlisted at once)",
                  f"catcherfar porter + {s['ahead_m']:g} m east {s['type']} {s['stand_in']} (stand-in scene record, listed again, unit made, fight at the point); boss read; pictures",
                  f"wait {s['fight_s']} s; catcherkept (listed 1, unit loaded)",
                  f"catcherat_end 101; until {s['keep_clear_s']} s: spawners_read (no cleared sphere stays); until no fight (90 s)",
                  'catcherfar_drop 1 (centre back, unlisted, references back); catcherkept (0 kept); spawners_read']
    return dict(feature='spawnfar', copies=1, slot=0, baseline=BASELINE, config=CONFIG, settings=s, steps=steps, writes_game=True,
                live_verified=False, soft_steps=True, pictures='<runtag>-NN-name.png per step',
                pass_requires=['in_world', 'mod_has_far', 'alive', 'no_fault_records', 'verify_s0', 'verify_s1'])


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
    def command(*words, wait=4.0, until_text=None):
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
    def where():
        mark = len(log()); ds('cmd', 'puppet.cargo', 'muleat', '1')
        m = until(lambda: POS.search(log()[mark:]), 10, 0.3)
        return [float(v) for v in m.groups()] if m else None
    def goto(name, at):
        done, answers = ride_goto(ds, log, at)
        time.sleep(s['settle_s'])
        landed = where(); near = bool(landed) and math.dist(landed[:2], at[:2]) < 30
        step(f'goto-{name}', asked=at, answers=answers, landed=landed, ok_goto_done=done, ok_landed_near=near)
        return landed if near else None
    def kept(label):
        text = command('catcherkept', wait=4, until_text='SPAWN kept' if label != 'none' else 'SPAWN catcherkept')
        return dict(lines=spawn_lines(text), count=kept_count(text), rows=kept_rows(text))
    def state(label):
        text = command('voidout', '0', wait=3, until_text='VOIDOUT test')
        read = spawners()
        row = dict(blood_now=blood(), craters=craters(text), crater_rows=crater_rows(text),
                   cleared=(read.get('catchers') or {}).get('cleared_spheres') if 'error' not in read else read,
                   fight_active=sum(1 for r in (read.get('catchers') or {}).get('records', []) if r.get('active')) if 'error' not in read else None)
        report.setdefault('state', {})[label] = row
        return row, read
    def spheres_now():
        r = spawners(); return (r.get('catchers') or {}).get('cleared_spheres', []) if 'error' not in r else []
    def quiet(secs=90):
        return bool(until(lambda: (lambda r: 'error' not in r and not any(x.get('active') for x in r['catchers']['records']))(spawners()), secs, 3))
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
        # The deployed mod must know the far commands: catcherkept answers (an older mod: CARGO refused).
        probe = command('catcherkept', wait=6, until_text='SPAWN catcherkept')
        check('mod_has_far', 'SPAWN catcherkept' in probe)
        if not report['mod_has_far']:
            report['mod_answer'] = probe[-300:]; raise SystemExit
        first, _ = state('start')
        T = s['type']
        if 'none' in s['parts']:
            here = where(); point = ahead(here, s['ahead_m'])
            k = kept('none')
            text = command('catcherfar', *(f'{v:g}' for v in point), T, wait=6, until_text='SPAWN catcherfar') if point else ''
            lines = spawn_lines(text)
            step('none-refused', point=point, kept=k, lines=lines, ok_nothing_kept=k['count'] == 0,
                 ok_refused_without_keep=any('catcherfar refused' in l and 'catcherkeep' in l for l in lines), ok_no_fight=not far_started(lines))
        if 'keep' in s['parts']:
            goto('bt', s['bt'])
            text = command('catcherkeep', T, wait=6, until_text='SPAWN catcherkeep')
            refs = keep_refs(text); k = kept('keep')
            step('keep', lines=spawn_lines(text), refs=refs, kept=k,
                 ok_kept=bool(refs), ok_one_more_reference=bool(refs) and refs['territory'][1] == refs['territory'][0] + 1 and refs['resource'][1] == refs['resource'][0] + 1,
                 ok_intact_listed=bool(k['rows']) and k['rows'][0]['intact'] and k['rows'][0].get('listed') == 1 and bool(k['rows'][0].get('unit_loaded')))
        if 'far' in s['parts']:
            landed = goto('away', s['away'])
            k = kept('away'); read = spawners()
            report['kept_after_leaving'] = [r.get('reason', 'intact') for r in k['rows']]
            step('away-kept', kept=k, spawners=summary(read, landed) if 'error' not in read else read,
                 ok_still_kept=bool(k['rows']) and all(r['intact'] for r in k['rows']),
                 ok_file_gone=bool(k['rows']) and all(r.get('listed') == 0 for r in k['rows'] if r['intact']))
            state('far-before')
            here = where() or landed; point = ahead(here, s['ahead_m'])
            if point and in_sphere(point, spheres_now()):
                point = ahead(here, -s['ahead_m'])
            # The kept territory's scene record (T+0x1e0) is null away from its BT area and the game's pick read it
            # (crash at 0x29fb885). Without S the mod must refuse and unlist at once; with S 1 it sets a stand-in record.
            guard = spawn_lines(command('catcherfar', *(f'{v:g}' for v in point), T, wait=8, until_text='SPAWN catcherfar refused')) if point else []
            k = kept('guard')
            step('far-guard', lines=guard, kept=k, ok_refused_null_scene=any('catcherfar refused' in l and 'scene record' in l for l in guard),
                 ok_no_fight=not far_started(guard), ok_unlisted_again=bool(k['rows']) and all(r.get('listed') == 0 for r in k['rows'] if r['intact']))
            text = command('catcherfar', *(f'{v:g}' for v in point), T, s['stand_in'], wait=15, until_text='SPAWN far catcher fight started') if point else ''
            lines = spawn_lines(text); time.sleep(4)
            b = boss(); porter = blood(); at = porter.get('porter_at') if isinstance(porter, dict) else None
            catchers = [dict(id=c.get('id'), kind=c.get('kind'), at=c['at'], to_point=round(math.dist(c['at'], point), 1),
                             to_porter=round(math.dist(c['at'], at), 1) if at else None)
                        for c in ((b.get('catchers') or []) if 'error' not in b else []) if c.get('at')]
            started = far_started(lines)
            step('far-catcherfar', point=point, lines=lines, catchers=catchers, porter=porter, boss_error=b.get('error'),
                 ok_listed_again=any('listing it as its file' in l for l in lines),
                 ok_stand_in=not s['stand_in'] or any('set to a stand-in' in l for l in lines),
                 ok_unit_made=any(re.search(r'its catcher unit loaded, free [1-9]', l) for l in lines),
                 ok_fight_started=started, ok_picked_kept=any('picked territory the kept one' in l for l in lines),
                 ok_catcher_near_point=bool(catchers) and all(c['to_porter'] is None or c['to_point'] < c['to_porter'] for c in catchers))
            if started:
                time.sleep(s['fight_s'])
                k = kept('fight')
                step('far-fight', porter=blood(), kept=k, ok_listed_during=bool(k['rows']) and any(r.get('listed') == 1 for r in k['rows']))
                mark = len(log()); before = spheres_now()
                lines = spawn_lines(command('catcherat_end', 101, wait=6))
                seen = []; end_at = time.time() + s['keep_clear_s']
                while time.time() < end_at:
                    seen.append(len(spheres_now())); time.sleep(5)
                after = spheres_now()
                step('far-end101', lines=lines, counts=seen, took_out=re.findall(r'^SPAWN took out \d+[^\n]*', log()[mark:], re.M),
                     spheres_before=before, spheres_after=after, ok_sent=any('catcher command 1' in l for l in lines),
                     ok_no_sphere_left=len(after) <= len(before), ok_fight_over=quiet())
            text = command('catcherfar_drop', 1, wait=6, until_text='SPAWN catcherfar_drop')
            lines = spawn_lines(text); k = kept('drop'); read = spawners()
            step('far-drop', lines=lines, kept=k, spawners=summary(read, here) if 'error' not in read else read,
                 ok_not_refused=not any('catcherfar_drop refused' in l for l in lines),
                 ok_centre_back=not started or any('centre put back' in l and 'DIFFERS' not in l for l in lines),
                 ok_unlisted=not started or any('listed now 0' in l for l in lines),
                 ok_nothing_kept=k['count'] == 0)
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
