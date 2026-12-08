"""Game-free checks of kit/probe_census.py (unit census across places and Boss Battle replays): its options, the census
readers (JSON per line, split over lines, words), the registration, the dry plan, and the whole route against the fake
game of test_showcase_keep (room, replay, census, the title's Load Game, the world stops), with the mutants that must
fail: a replay that never starts, a way out that lands in the wrong save, no relaunch left."""
import json, os, subprocess, sys, tempfile, unittest
from pathlib import Path

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT)); sys.path.insert(0, str(Path(__file__).resolve().parent))
import atexit as _atexit, json as _json, shutil as _shutil, tempfile as _tf  # noqa: E402
_HOME = _tf.mkdtemp(prefix='dskit-test-'); _atexit.register(_shutil.rmtree, _HOME, True)   # settings of the tests: state in a temp folder
CFG = os.path.join(_HOME, 'dskit.json'); open(CFG, 'w').write(_json.dumps(dict(state=os.path.join(_HOME, 'state'))))
os.environ['DSKIT_CONFIG'] = CFG
import probe_census as census
import showcase_keep as keep
from probekit import Stop
from test_showcase_keep import Game, FakeProbe, live, REPLAY

SCENE = '0123456789abcdef0123456789abcdef'
TERR = 'fedcba9876543210fedcba9876543210'


def census_json(where, code=None):
    units = [dict(**{'class': 'Mule'}, uuid='aa' * 16, location='ds/entities/npc/mule/pe_mule', muleType=0, pool=8, entityCap=8, reinforceMax=4, live=3),
             dict(**{'class': 'Gazer'}, uuid='bb' * 16, location='ds/entities/bt/gazer', muleType=-1, pool=256, entityCap=10, reinforceMax=-1, live=12 if where == 'bt' else 0)]
    if code: units.append(dict(**{'class': 'Catcher'}, uuid='cc' * 16, location=f'ds/boss/replay_{code}', muleType=-1, pool=1, entityCap=1, reinforceMax=-1, live=1))
    return dict(units=units, catcher=dict(records=[], territories=[dict(uuid=TERR, type='quad', scene=SCENE)] if where in ('bt', 'battle') else []))


class CensusGame(Game):
    """The showcase fake plus the census's commands: any replay code (FAIL: codes that never start), `unitcensus json`
    (a JSON line; DIE: the code whose census the porter does not survive), `arenascene`, `rain`, gotos that land."""
    def __init__(self, fail=(), die=None, split=False, **switch):
        super().__init__(**switch); self.fail, self.die_on, self.split = set(fail), die, split
        self.censuses, self.at, self.code, self.launches, self.next_where = [], None, None, 0, 'facility'

    def cargo(self, file, *words):
        verb = words[0]
        if file == 'puppet.ride' and verb == 'goto':
            self.sent.append('goto ' + ' '.join(words[1:4])); self.where = 'open'; self.at = tuple(float(v) for v in words[1:4]); self.write('RIDE goto done'); return
        if verb == 'muleat' and self.where == 'open':
            self.sent.append('muleat ' + words[1]); x, y, z = self.at
            self.write(f'MULEPOS test: {3 if words[1] == "12" else 0} MULEs, porter at {x:g},{y:g},{z - 15:g}'); return
        if verb == 'replaycode':
            self.sent.append('replaycode ' + words[1])
            code = str(int(words[1]) % 256 + 256)
            if self.where == 'room' and code not in self.fail:
                self.battle, self.code, self.where = 'code', code, 'battle'; self.write(REPLAY.format(1, 1, 0))
            return
        if verb == 'unitcensus':
            self.sent.append('unitcensus ' + ' '.join(words[1:]))
            where = 'battle' if self.where in ('battle', 'pause') else 'bt' if self.at and self.at[:2] == (668, 252) else self.where
            self.censuses.append(self.code if where == 'battle' else where)
            text = json.dumps(census_json(where, self.code if where == 'battle' else None))
            if self.split: self.write(*[f'UNITCENSUS json {i + 1}/3: {text[i * len(text) // 3:(i + 1) * len(text) // 3]}' for i in range(3)])
            else: self.write('UNITCENSUS json ' + text)
            if where == 'battle' and self.code == self.die_on: self.where = 'dying'; self.dying_reads = 0; self.battle = None
            return
        if verb == 'arenascene':
            self.sent.append('arenascene ' + words[1]); self.write(f'ARENASCENE {words[1]}: 1 registered scene(s) with UUID {words[1]}'); return
        if verb == 'humanscene':
            self.sent.append('humanscene ' + words[1])
            self.write(f'HUMANSCENE {words[1]}: unit 0x77000 resource 0x1c0ffee00 Location ds/entities/{words[1]}/body', f'HUMANLOAD {words[1]}: weapon Location ds/weapons/{words[1]}_gun',
                       'humanload done'); return
        if verb == 'rain':
            self.sent.append('rain ' + words[1]); self.write(f'WEATHER test: rain for {words[1]} s at 668,252 placed'); return
        return super().cargo(file, *words)


class CensusProbe(FakeProbe):
    """FakeProbe with probekit's command/skip, a report with steps, the process reads and the relaunch's ds verbs."""
    def __init__(self, game, selected):
        super().__init__(game); self.tag, self.name, self.selected, self.step = 't', 'census', list(selected), None
        self.report = dict(steps=[]); self.run_tag = 't-census'; self.stopped_tags = []
    def ds(self, *args, timeout=600):
        self.lines.append(' '.join(map(str, args)))
        if args[0] == 'stop': self.stopped_tags.append(self.run_tag); self.game.where = 'stopped'; return 'stopped'
        if args[0] == 'launch': self.game.launches += 1; self.game.where = self.game.next_where; self.game.battle = None; return '{"pid": 1}'
        if args[0] == 'wait': return 'AUTO in game'
        return ''
    def record(self, what, command, lines, verdict, kind='read-only', stop=None, **extra):
        rec = dict(step=self.step, what=what, command=command, lines=lines, verdict=verdict, **extra)
        self.report['steps'].append(rec); self.records.append(rec)
        if stop and verdict not in ('ok', 'skipped'): raise Stop(f'{verdict} after: {what}')
        return rec
    def skip(self, what, why): return self.record(what, None, [], 'skipped', why=why)
    def command(self, what, file, verb, expect, bad=None, capture=None, secs=15, kind='read-only', stop=None, settle=1.0, judge=None, **extra):
        import re
        mark = len(self.game.text); self.game.ds(0, 'cmd', file, *map(str, verb)); new = self.game.text[mark:]
        lines = [l for l in new.splitlines() if re.search(capture or expect, l)]
        verdict = 'unexpected' if bad and re.search(bad, new, re.M) else 'ok' if re.search(expect, new, re.M) else 'no line'
        return self.record(what, f'cmd {file} ' + ' '.join(map(str, verb)), lines, verdict, kind, stop, **extra), new
    def reader(self, script, *args):
        self.lines.append(f'reader {script} ' + ' '.join(args))
        if script == 'bt.py': return 'registered areas 3\nactive areas 1\nlive gazers 12\ncatcher manager 1 territories streamed 2 records 0 cleared spheres 0\n'
        if script == 'spawners_read.py':
            return json.dumps(dict(units=[dict(index=0, **{'class': 'Mule'}, pool=8, live=3, free=5, default_unit=True, reinforce_max=4, reinforce_used=0)],
                                   catchers=dict(territories=[], records=[], cleared_spheres=[])))
        return super().reader(script, *args)


def run(selected, env=None, **switch):
    game = CensusGame(**switch); p = CensusProbe(game, selected)
    s = live(game).__dict__['_showkeep_scope']   # the showcase fake's route namespace, on this game
    p._showkeep_scope = s; s['runtime'] = keep._Runtime(p)
    census.O = census.options(dict(env or {}, CENSUS_CODES=(env or {}).get('CENSUS_CODES', '287,290')))
    census.time = game.clock; census.savebase = lambda probe, base: setattr(game, 'next_where', 'facility' if base == census.ROOM_BASELINE else 'world') or True
    stopped = None
    try:
        for name, kind, summary, function in census.STEPS:
            if name in p.selected: p.step = name; function(p)
    except Stop as e: stopped = str(e)
    json.dumps(p.report)   # all of it fits the JSON report
    return game, p, stopped


class Pure(unittest.TestCase):
    def test_codes_and_stops(self):
        self.assertEqual(census.code_list('287-298'), [str(c) for c in range(287, 299)])
        self.assertEqual(census.code_list('31-33,289,42'), ['287', '288', '289', '298'])
        for bad in ('1', '300-290', '286', '', '320'): self.assertRaises(ValueError, census.code_list, bad)
        self.assertEqual(census.stop_names('all'), ['replays', 'open', 'camp', 'demens', 'bt'])
        self.assertEqual(census.stop_names('2,1,5'), ['replays', 'open', 'bt'])
        self.assertEqual(census.stop_names('camp'), ['camp'])
        for bad in ('6', 'arena', ','): self.assertRaises(ValueError, census.stop_names, bad)

    def test_options_refuse_bad_values(self):
        self.assertEqual(census.options({})['codes'][:4], ['290', '292', '287', '288']); self.assertEqual(len(census.options({})['codes']), 12)
        self.assertEqual(census.options({})['command'], ['unitcensus', 'json', 'lines=2000'])
        self.assertEqual(census.options({'CENSUS_CODES': '33,36,34'})['codes'], ['290', '292', '289']); self.assertIsNone(census.options({})['demens_at'])
        self.assertEqual(census.options({'CENSUS_DEMENS_AT': '1,2,3'})['demens_at'], (1.0, 2.0, 3.0))
        for bad in ({'CENSUS_BT_SCENE': 'xyz'}, {'CENSUS_DEMENS_AT': '1 2'}, {'CENSUS_SECS': '0'}, {'CENSUS_CAPTURE': '('}, {'CENSUS_RELAUNCHES': '11'}):
            self.assertRaises((ValueError, Exception), census.options, bad)

    def test_json_per_line_split_and_words(self):
        doc = census_json('bt'); text = json.dumps(doc)
        one = census.parse_census(['UNITCENSUS json ' + text]); self.assertEqual(one['parse'], 'json'); self.assertEqual(one['objects'], [doc])
        split = census.parse_census([f'UNITCENSUS json {i + 1}/3: {text[i * len(text) // 3:(i + 1) * len(text) // 3]}' for i in range(3)])
        self.assertEqual(split['parse'], 'json joined'); self.assertEqual(split['objects'], [doc])
        s = census.summarise(one)
        self.assertEqual(s['units'], 2); self.assertEqual(s['classes'], {'Gazer': {'units': 1, 'live': 12}, 'Mule': {'units': 1, 'live': 3}})
        self.assertEqual(s['mule_types'], ['0']); self.assertEqual(s['location_count'], 2); self.assertEqual(s['territories'], 1); self.assertEqual(s['scene_uuids'], [SCENE])
        words = census.parse_census(['UNITCENSUS unit 0 class Mule MuleType 2 Location ds/entities/npc/mule/pe_demens live 4'])
        self.assertEqual(words['parse'], 'none')
        w = census.summarise(words, ['UNITCENSUS unit 0 class Mule MuleType 2 Location ds/entities/npc/mule/pe_demens live 4'])
        self.assertEqual((w['classes'], w['mule_types'], w['locations']), ({'Mule': {'units': 1, 'live': 0}}, ['2'], ['ds/entities/npc/mule/pe_demens']))
        self.assertEqual(census.summarise(census.parse_census([]))['units'], 0)

    def test_registered_for_dskit_with_its_baselines_and_time(self):
        import re
        dskit = (KIT / 'dskit').read_text()
        self.assertIn('census', re.search(r'^PROBES="([^"]*)"', dskit, re.M).group(1).split())
        self.assertIn('[ "$name" = census ] && limit=6600', dskit)
        self.assertEqual(census.baseline(['open']), 'ep3-28h'); self.assertEqual(census.baseline(['replays', 'open']).split(), ['full', '--only', 'autosave6,manualsave0'])
        self.assertEqual(census.minutes(list(census.RUN_ORDER), census.code_list('287-298')), 70)


class Dry(unittest.TestCase):
    def dry(self, *args, **env):
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / 'mod').mkdir(); (Path(d) / 'mod' / 'config.cpp').write_text('')
            e = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'CENSUS_')) and k not in ('W', 'T', 'EV')}
            e.update(DSKIT_SESSION='s', DS_MOD=d, **env)
            r = subprocess.run([sys.executable, '-B', str(KIT / 'probe_census.py'), 'x', '--dry', *args], cwd=KIT, env=e, capture_output=True, text=True, timeout=60)
            self.assertEqual([p for p in (Path(_HOME) / 'state' / 'runs').rglob('*') if p.is_file()], [])   # nothing written
            return r

    def in_order(self, out, order):   # each one after the one before it
        at = -1
        for w in order:
            at = out.find(w, at + 1); self.assertNotEqual(at, -1, f'{w!r} not after the ones before it')

    def test_default_plan(self):
        r = self.dry(); self.assertEqual(r.returncode, 0, r.stderr + r.stdout); out = r.stdout
        self.assertIn('savebase.py s0 full --only autosave6,manualsave0', out); self.assertIn('expected about 70 min', out)
        self.assertNotIn('group_boss_replays', out); self.assertIn('"puppet_probe": true', out)
        self.assertEqual(out.count('cmd puppet.cargo unitcensus json'), 12 + 3)   # twelve replays, open, camp, BT (no Demens camp known)
        self.assertEqual(out.count('spawners_read.py <pid of s0> --json'), 15)
        self.in_order(out, ['replaylog 1', 'replay 0', 'bosslife 1', 'replaycode 287', 'unitcensus json', 'Load Game, autosave6', 'replaycode 288',
                            'replaycode 298', 'Load Game, manualsave0', 'goto 1145 295 165', 'muleat 1', 'unitcensus json', 'goto 1370 216 150', 'muleat 12',
                            'unitcensus json', 'Homo Demens camp: dry', 'goto 668 252 175', 'rain 900', 'active areas', 'unitcensus json', 'x-census stop'])

    def test_stops_and_codes_from_the_environment(self):
        r = self.dry(CENSUS_STOPS='open,camp'); self.assertEqual(r.returncode, 0, r.stderr); out = r.stdout
        self.assertIn('savebase.py s0 ep3-28h', out); self.assertNotIn('replaycode', out); self.assertNotIn('group_bosses', out); self.assertNotIn('rain 900', out)
        r = self.dry(CENSUS_STOPS='5', CENSUS_CODES='33,42'); self.assertEqual(r.returncode, 0, r.stderr); out = r.stdout
        self.assertEqual(out.count('cmd puppet.cargo replaycode '), 2); self.assertIn('the copy is stopped at the end', out); self.assertNotIn('Load Game, manualsave0', out)
        r = self.dry('--steps', 'bt', CENSUS_BT_SCENE=SCENE); self.assertEqual(r.returncode, 0, r.stderr); self.assertNotIn('replaycode', r.stdout)
        r = self.dry(CENSUS_ONLY_HUMANS='1', CENSUS_STOPS='bt'); self.assertEqual(r.returncode, 0, r.stderr); out = r.stdout
        self.assertEqual(out.count('cmd puppet.cargo replaycode '), 2); self.assertNotIn('rain 900', out); self.assertIn('expected about 16 min', out)
        self.in_order(out, ['replaycode 290', 'humanscene higgs', 'unitcensus json lines=2000', 'replaycode 292', 'humanscene soldier',
                            'humanscene cliff', 'unitcensus json lines=2000', 'Load Game, manualsave0', 'goto 1145 295 165', 'unitcensus json lines=2000'])

    def test_only_cliff_plan(self):
        r = self.dry(CENSUS_ONLY_CLIFF='1', CENSUS_STOPS='open,bt', CENSUS_CODES='287'); self.assertEqual(r.returncode, 0, r.stderr); out = r.stdout
        self.assertEqual(out.count('cmd puppet.cargo replaycode '), 1); self.assertIn('replaycode 292', out); self.assertIn('codes 292;', out)
        self.assertEqual(out.count('cmd puppet.cargo humanscene '), 3); self.assertNotIn('humanscene higgs', out)
        self.assertNotIn('goto 1145 295 165', out); self.assertNotIn('rain 900', out); self.assertIn('the copy is stopped at the end', out)
        self.assertIn('savebase.py s0 full --only autosave6,manualsave0', out); self.assertIn('expected about 9 min', out)
        self.in_order(out, ['replaycode 292', 'humanscene soldier', 'humanscene cliff', 'unitcensus json lines=2000', 'x-census stop'])
        self.assertEqual(self.dry(CENSUS_ONLY_CLIFF='1', CENSUS_ONLY_HUMANS='1').returncode, 2)   # one at a time
        for bad in (dict(CENSUS_CODES='12'), dict(CENSUS_STOPS='7'), dict(CENSUS_BT_SCENE='abc')):
            self.assertEqual(self.dry(**bad).returncode, 2, bad)


class Route(unittest.TestCase):
    def tearDown(self):
        import time
        census.time = time; keep.time = time; census.savebase = SAVEBASE

    def test_replays_then_every_world_stop(self):
        game, p, stopped = run(list(census.RUN_ORDER))
        self.assertIsNone(stopped)
        self.assertEqual(game.censuses, ['290', '287', 'open', 'open', 'bt'])   # Higgs first; the camp is open ground to the fake
        self.assertEqual(game.loads, ['autosave6', 'manualsave0']); self.assertEqual(game.launches, 0)
        c, s = p.report['census'], p.report['summary']
        self.assertEqual(sorted(c['replays']), ['287', '290'])
        for code in ('287', '290'):
            self.assertTrue(s['replays'][code]['in_play']); self.assertIn('Catcher', s['replays'][code]['classes'])
            self.assertIn(f'ds/boss/replay_{code}', s['replays'][code]['locations']); self.assertEqual(c['replays'][code]['census']['parse'], 'json')
            self.assertTrue(c['replays'][code]['left']['ok']); self.assertEqual(s['replays'][code]['process']['classes']['Mule']['live'], 3)
        self.assertEqual(c['replays']['287']['left']['save'], 'manualsave0'); self.assertEqual(c['replays']['290']['left']['save'], 'autosave6')
        self.assertEqual(c['replays']['287']['arenascene'][SCENE]['matches'], 1)
        h = c['replays']['290']['humanscene']   # Higgs: humanscene at once, before the census, every line kept
        self.assertEqual((h['kind'], h['verdict'], len(h['lines'])), ('higgs', 'ok', 3)); self.assertNotIn('humanscene', c['replays']['287'])
        self.assertEqual(game.sent.index('humanscene higgs') + 1, game.sent.index('unitcensus json lines=2000'))
        self.assertIsNotNone(c['open']['census']['answer_s']); self.assertIn('answer_s', s['open'])
        self.assertEqual(s['replays']['290']['humanscene']['lines'], 3)
        self.assertEqual(s['open']['classes']['Mule']['live'], 3); self.assertEqual(c['camp']['mules'], 3)
        self.assertIn('no Homo Demens camp', s['demens']['skipped'])
        self.assertEqual(c['bt']['area']['active'], 1); self.assertEqual(c['bt']['scene_source'], 'the census territory rows')
        self.assertEqual(c['bt']['arenascene'][SCENE]['verdict'], 'ok'); self.assertEqual(s['bt']['scene_uuids'], [SCENE])
        self.assertLess(game.sent.index('rain 900'), max(i for i, x in enumerate(game.sent) if x == 'unitcensus json lines=2000'))

    def test_a_census_split_over_lines_and_the_bt_scene_given(self):
        other = 'ab' * 16
        game, p, stopped = run(['bt'], dict(CENSUS_BT_SCENE=other), split=True)
        self.assertIsNone(stopped); c = p.report['census']['bt']
        self.assertEqual(c['census']['parse'], 'json joined'); self.assertEqual(list(c['arenascene']), [other]); self.assertEqual(c['scene_source'], 'CENSUS_BT_SCENE')

    def test_killed_after_the_census_leaves_through_the_game_over_load(self):
        game, p, stopped = run(['replays', 'open'], die='287')   # 287 runs last (after 290): its Game Over loads the world save
        self.assertIsNone(stopped); self.assertEqual(game.loads, ['autosave6', 'manualsave0']); self.assertEqual(game.censuses, ['290', '287', 'open'])
        self.assertTrue(p.report['census']['replays']['287']['left']['game_over']); self.assertEqual(game.launches, 0)

    def test_mutant_a_replay_that_never_starts_is_recorded_and_the_copy_launched_again(self):
        game, p, stopped = run(['replays', 'open'], dict(CENSUS_CODES='287,288,289'), fail={'288'})
        self.assertIsNone(stopped); self.assertEqual(game.censuses, ['287', '289', 'open'])
        self.assertIn('replaycode 288', game.sent); self.assertIn('replaycode 32', game.sent)
        self.assertEqual(p.report['summary']['replays']['288'], dict(started=False, in_play=False))
        (row,) = p.report['relaunches']; self.assertEqual((row['baseline'], row['tag'], row['in_world']), (census.ROOM_BASELINE, 't-census-r1', True))
        self.assertEqual(p.stopped_tags, ['t-census']); self.assertEqual(p.run_tag, 't-census-r1')
        self.assertEqual(sum(1 for x in game.sent if x == 'replay 0'), 2)   # the watcher again after the relaunch

    def test_mutant_the_last_replay_never_starts_the_world_comes_from_a_relaunch_on_ep3(self):
        game, p, stopped = run(['replays', 'open'], fail={'287'})
        self.assertIsNone(stopped); self.assertEqual(game.censuses, ['290', 'open'])
        self.assertEqual(p.report['relaunches'][0]['baseline'], 'ep3-28h')

    def test_mutant_a_way_out_that_lands_in_the_wrong_save_relaunches(self):
        real = keep._target
        keep._target = lambda s, save, near, radius=60.0: real(s, keep.WORLD_SAVE, near, radius)   # the wrong row: the world save
        try: game, p, stopped = run(['replays'], dict(CENSUS_CODES='287,288,289'))
        finally: keep._target = real
        self.assertIsNone(stopped); self.assertEqual(game.censuses, ['287', '288', '289'])
        self.assertFalse(p.report['census']['replays']['287']['left']['ok'])
        self.assertEqual(len(p.report['relaunches']), 2)

    def test_only_humans_runs_higgs_then_the_soldiers_then_open_ground(self):
        census.O = census.options({'CENSUS_ONLY_HUMANS': '1', 'CENSUS_CODES': '287-298'})
        self.assertEqual(census.O['codes'], ['290', '292'])
        game, p, stopped = run(['replays', 'open'], dict(CENSUS_CODES='292,290'))
        self.assertIsNone(stopped); self.assertEqual(game.censuses, ['290', '292', 'open'])
        self.assertEqual([x for x in game.sent if x.startswith('humanscene')], ['humanscene higgs', 'humanscene soldier', 'humanscene cliff', 'humanscene plane'])
        r = p.report['census']['replays']['292']
        self.assertEqual(r['humanscene']['kind'], 'soldier')   # the first read, as before
        self.assertEqual({k: (v['kind'], v['verdict'], len(v['lines'])) for k, v in r['humanscenes'].items()},
                         {'soldier': ('soldier', 'ok', 3), 'cliff': ('cliff', 'ok', 3), 'plane': ('plane', 'ok', 3)})
        self.assertEqual(list(p.report['census']['replays']['290']['humanscenes']), ['higgs'])
        self.assertEqual(sorted(p.report['summary']['replays']['292']['humanscenes']), ['cliff', 'plane', 'soldier'])

    def test_only_cliff_runs_replay_292_with_the_cliff_read_right_after_the_soldiers(self):
        census.O = census.options({'CENSUS_ONLY_CLIFF': '1', 'CENSUS_CODES': '287-298'})
        self.assertEqual((census.O['codes'], census.O['only_cliff'], census.O['only_humans']), (['292'], True, False))
        game, p, stopped = run(['replays'], dict(CENSUS_ONLY_CLIFF='1'))
        self.assertIsNone(stopped); self.assertEqual(game.censuses, ['292']); self.assertNotIn('replaycode 290', game.sent)
        sent = [x for x in game.sent if x.startswith(('humanscene', 'unitcensus'))]
        self.assertEqual(sent, ['humanscene soldier', 'humanscene cliff', 'humanscene plane', 'unitcensus json lines=2000'])   # Cliff right after the soldiers, before the census
        cliff = p.report['census']['replays']['292']['humanscenes']['cliff']
        self.assertEqual((cliff['verdict'], cliff['lines'][0][:16]), ('ok', 'HUMANSCENE cliff'))
        self.assertEqual(p.report['summary']['replays']['292']['humanscenes']['cliff']['lines'], 3)
        self.assertEqual(game.loads, []); self.assertEqual(game.launches, 0)   # the last replay: no way out, the copy stops

    def test_mutant_no_relaunch_left_stops_the_run(self):
        game, p, stopped = run(['replays', 'open'], dict(CENSUS_CODES='287,288', CENSUS_RELAUNCHES='0'), fail={'287'})
        self.assertIn('no relaunch left', stopped); self.assertEqual(game.censuses, [])


SAVEBASE = census.savebase

if __name__ == '__main__':
    unittest.main()
