"""Game-free checks of the story steps (storysteps.py), the dev action driver (devact.py), the actor census driver and comparison
(actorcensus.py, actorcompare.py): a fake clock and fake game, synthetic logs. No game, no Windows."""
import json
import sys
import unittest
import zlib
from pathlib import Path

import testenv  # noqa: F401  (first: the settings the tests run under)

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import actorcensus, actorcompare, devact, objectives, storysteps  # noqa: E402


class Clock:
    def __init__(self):
        self.t = 0.0

    def now(self):
        return self.t

    def sleep(self, s):
        self.t += s


class FakeIO:
    """A fake trio. `facts` is a dict slot -> name -> value or a function (slot, name, clock) -> value; places are recorded."""

    def __init__(self, facts=None, area=0, ui=''):
        self.c, self.facts, self.areas, self.places, self.keys, self.go_calls = Clock(), facts or {}, {0: area, 1: area, 2: area}, [], [], []
        self.ui_text, self.area_ok = ui, True
        self.clock, self.sleep = self.c.now, self.c.sleep

    def place(self, slot, x, y, z, h):
        self.places.append((self.c.t, slot, x, y, z))

    def area(self, slot):
        return self.areas[slot]

    def area_go(self, slot, area, accept, timeout):
        self.go_calls.append((slot, area, accept))
        if self.area_ok:
            self.areas[slot] = area
        return {'ok': self.area_ok, 'outcome': 'arrived' if self.area_ok else 'timed out'}

    def fact(self, slot, name):
        v = self.facts.get((slot, name), self.facts.get(name))
        return v(slot, self.c.t) if callable(v) else v

    def ui(self, slot):
        return self.ui_text(slot, self.c.t) if callable(self.ui_text) else self.ui_text

    def key(self, slot, line):
        self.keys.append((slot, line))


ORDER16 = storysteps.load_recipes()['order16']


def order16_io(fire_at_trigger=True, load_after=12.0, **kw):
    """A world where is_near_107 turns 1 `load_after` s after the first arrival placement and the trigger fires on the first trigger placement."""
    io = FakeIO(**kw)

    def near(slot, t):
        first = next((p[0] for p in io.places if abs(p[2] + 1984.4) < 1), None)
        return 1 if first is not None and t - first >= load_after else 0

    def fired(slot, t):
        return 1 if fire_at_trigger and any(abs(p[2] + 1935) < 1 for p in io.places) else 0
    io.facts.update({'ldfp_00120_start': 1, 'ldfp_00120_success': 1, 'ldfp_00130_demo_finished_Cs02s03300': lambda s, t: 1 if any(abs(p[2] + 1935) < 1 or abs(p[2] + 1928.6) < 1 for p in io.places) else 0,
                     'ldfn_00130_is_near_107': near, 'ldfn_00130_demo_playing_Cs02s03300_trigger_once': fired,
                     'ldfn_00130_demo_playing_Cs02s03300': fired, 'ldfn_00130_spawned_catcher': 1})
    return io


class Recipes(unittest.TestCase):
    def test_every_recipe_step_validates_and_every_fact_is_known(self):
        for name, r in storysteps.load_recipes().items():
            for step in storysteps.expand(r, 0, (1, 2), True):
                self.assertEqual(storysteps.validate(step), [], name)
                for key in ('fact', 'until_fact', 'load_fact'):
                    if key in step:
                        self.assertIn(step[key], objectives.FACTS, name)
                for n in step.get('names', []):
                    self.assertIn(n, objectives.FACTS, name)

    def test_expand_drops_follower_and_skip_steps_when_not_asked(self):
        full = storysteps.expand(ORDER16, 0, (1, 2), True)
        solo = storysteps.expand(ORDER16, 0, (), False)
        self.assertEqual(len(full) - len(solo), 3)
        self.assertFalse(any(s['type'] == 'skip' for s in solo))
        self.assertTrue(all(s['slots'] == [0] for s in solo if s['type'] in ('walk_in_trigger', 'facts')))
        self.assertEqual([s['slots'] for s in full if s['type'] == 'hold'], [[1, 2]])

    def test_validate_refuses_bad_steps(self):
        v = storysteps.validate
        for bad in ('x', {}, {'type': 'nope'}, {'type': 'place'}, {'type': 'place', 'at': [1, 2]}, {'type': 'place', 'at': [1, 2, 'a']},
                    {'type': 'place', 'at': [1, 2, 1e9]}, {'type': 'place', 'at': [1, 2, True]}, {'type': 'area', 'area': -1}, {'type': 'area', 'area': 40000},
                    {'type': 'cutscene_wait', 'phase': 'middle'}, {'type': 'wait_fact', 'fact': 'a b', 'value': 1},
                    {'type': 'wait_fact', 'fact': 'x', 'value': 1, 'timeout': -1}, {'type': 'wait_fact', 'fact': 'x', 'value': 1, 'slots': [9]},
                    {'type': 'wait_fact', 'fact': 'x', 'value': 1, 'slots': []}, {'type': 'facts', 'names': []},
                    {'type': 'walk_in_trigger', 'arrive': [0, 0, 0], 'trigger': [0, 0, 0], 'until_fact': 'x', 'pre': [{'value': 1}]},
                    {'type': 'walk_in_trigger', 'arrive': [0, 0, 0], 'trigger': [0, 0, 0], 'until_fact': 'x', 'alts': [[1]]}):
            self.assertTrue(v(bad), bad)
        self.assertEqual(v({'type': 'place', 'at': [1, 2, 3]}), [])


class WalkIn(unittest.TestCase):
    def run_recipe(self, io, followers=(), skip=False):
        return storysteps.Runner(io, log=lambda *_: None).run(storysteps.expand(ORDER16, 0, followers, skip))

    def test_order16_arrives_waits_for_the_load_then_triggers(self):
        io = order16_io()
        io.ui_text = lambda s, t: 'Cutscene+InGameCutscene' if any(abs(p[2] + 1935) < 1 for p in io.places) else ''
        r = self.run_recipe(io)
        self.assertTrue(r['ok'], r)
        arrivals = [p for p in io.places if abs(p[2] + 1984.4) < 1]
        triggers = [p for p in io.places if abs(p[2] + 1935) < 1]
        self.assertGreater(len(arrivals), 20)                         # placed again and again while the scenes stream in
        self.assertGreaterEqual(triggers[0][0], arrivals[0][0] + 12)    # the trigger only after the load fact
        self.assertEqual(len(triggers), 3)
        self.assertEqual(r['steps'][4]['result']['fired']['index'], 0)

    def test_it_stops_placing_at_the_arrival_once_loaded_and_settled(self):
        io = order16_io(load_after=2.0)
        self.run_recipe(io)
        arrivals = [p[0] for p in io.places if abs(p[2] + 1984.4) < 1]
        self.assertLess(arrivals[-1] - arrivals[0], 10)

    def test_a_world_that_never_loads_fails_at_the_walk_in_step(self):
        io = order16_io(load_after=1e9)
        r = self.run_recipe(io)
        self.assertFalse(r['ok'])
        self.assertEqual(r['steps'][r['failed']]['type'], 'walk_in_trigger')
        self.assertIn('never became', r['steps'][r['failed']]['why'])
        self.assertFalse([p for p in io.places if abs(p[2] + 1935) < 1])   # never walked into the volume before the load

    def test_a_consumed_trigger_or_missing_precondition_is_refused_before_any_move(self):
        io = order16_io()
        io.facts['ldfn_00130_demo_playing_Cs02s03300_trigger_once'] = 1
        r = self.run_recipe(io)
        self.assertFalse(r['ok'])
        self.assertEqual(io.places, [])
        io = order16_io()
        io.facts['ldfp_00120_success'] = 0
        self.assertFalse(self.run_recipe(io)['ok'])
        self.assertEqual(io.places, [])
        io = order16_io()
        io.facts['ldfp_00120_start'] = None     # unreadable
        self.assertFalse(self.run_recipe(io)['ok'])

    def test_a_trigger_that_does_not_fire_tries_the_alternatives_and_then_fails(self):
        io = order16_io(fire_at_trigger=False)
        r = self.run_recipe(io)
        self.assertFalse(r['ok'])
        self.assertIn('3 trigger point', r['steps'][r['failed']]['why'])
        spots = {round(p[2]) for p in io.places}
        self.assertTrue({-1935, -1929, -1922} <= spots)
        io = order16_io()
        io.facts['ldfn_00130_demo_playing_Cs02s03300_trigger_once'] = lambda s, t: 1 if any(abs(p[2] + 1928.6) < 1 for p in io.places) else 0
        io.facts['ldfn_00130_demo_playing_Cs02s03300'] = io.facts['ldfn_00130_demo_playing_Cs02s03300_trigger_once']
        io.ui_text = 'Cutscene'
        r = self.run_recipe(io)
        self.assertTrue(r['ok'], r)
        self.assertEqual(r['steps'][4]['result']['fired']['index'], 1)

    def test_followers_are_held_outside_the_volume_and_skip_holds_f10(self):
        io = order16_io()
        io.ui_text = lambda s, t: 'Cutscene' if t < 400 else ''
        r = self.run_recipe(io, followers=(1, 2), skip=True)
        self.assertTrue(r['ok'], r)
        self.assertEqual(sorted(io.keys), [(0, 'key F10 3500'), (1, 'key F10 3500'), (2, 'key F10 3500')])
        self.assertTrue(any(p[1] == 1 and abs(p[2] + 1960) < 1 for p in io.places))
        self.assertFalse(any(p[1] in (1, 2) and abs(p[2] + 1935) < 1 for p in io.places))   # only the host walks in

    def test_the_run_stops_at_the_first_failed_step(self):
        io = order16_io()
        io.facts['ldfp_00120_start'] = 0
        r = self.run_recipe(io)
        self.assertEqual(r['failed'], 1)
        self.assertEqual(len(r['steps']), 2)


class Steps(unittest.TestCase):
    def test_area_skips_a_game_already_there_and_fails_on_a_timeout(self):
        io = FakeIO(area=5)
        r = storysteps.Runner(io, log=lambda *_: None).run([{'type': 'area', 'area': 5, 'slots': [0, 1]}, {'type': 'area', 'area': 7, 'slots': [0, 1]}])
        self.assertTrue(r['ok'])
        self.assertEqual(io.go_calls, [(0, 7, True), (1, 7, True)])
        io = FakeIO(area=5)
        io.area_ok = False
        r = storysteps.Runner(io, log=lambda *_: None).run([{'type': 'area', 'area': 7, 'slots': [0]}])
        self.assertFalse(r['ok'])
        self.assertIn('timed out', r['steps'][0]['why'])

    def test_wait_fact_needs_every_game_and_times_out(self):
        io = FakeIO(facts={(0, 'f'): 1, (1, 'f'): lambda s, t: 1 if t > 3 else 0})
        run = storysteps.Runner(io, log=lambda *_: None).run
        self.assertTrue(run([{'type': 'wait_fact', 'fact': 'f', 'value': 1, 'slots': [0, 1], 'timeout': 10}])['ok'])
        io = FakeIO(facts={(0, 'f'): 1, (1, 'f'): 0})
        r = storysteps.Runner(io, log=lambda *_: None).run([{'type': 'wait_fact', 'fact': 'f', 'value': 1, 'slots': [0, 1], 'timeout': 5}])
        self.assertFalse(r['ok'])
        self.assertIn('[1]', r['steps'][0]['why'])

    def test_cutscene_wait_follows_the_ui_flag(self):
        io = FakeIO(ui=lambda s, t: 'Cutscene' if 3 < t < 9 else 'Free')
        run = storysteps.Runner(io, log=lambda *_: None).run
        self.assertTrue(run([{'type': 'cutscene_wait', 'phase': 'begin', 'slots': [0], 'timeout': 10},
                             {'type': 'cutscene_wait', 'phase': 'end', 'slots': [0], 'timeout': 10}])['ok'])
        self.assertFalse(run([{'type': 'cutscene_wait', 'phase': 'begin', 'slots': [0], 'timeout': 1}])['ok'])

    def test_walk_in_trigger_checks_its_own_preconditions_and_points(self):
        step = {'type': 'walk_in_trigger', 'slots': [0], 'arrive': [0, 0, 0], 'trigger': [1, 1, 1], 'until_fact': 'u', 'pre': [{'fact': 'p', 'value': 1}], 'hold_seconds': 1}
        io = FakeIO(facts={'p': 0, 'u': 0})
        r = storysteps.Runner(io, log=lambda *_: None).run([step])
        self.assertIn('precondition', r['steps'][0]['why'])
        self.assertEqual(io.places, [])
        self.assertTrue(storysteps.validate({'type': 'place', 'at': [1, 2, 3, 4, 5]}))

    def test_parse_fact_reads_the_objectives_line(self):
        text = '  ldfn_00130_is_near_107  12345678-1234-1234-1234-123456789abc = 1 (int)\n  other  12345678-1234-1234-1234-123456789abc = 7\n'
        self.assertEqual(storysteps.parse_fact(text, 'ldfn_00130_is_near_107'), 1)
        self.assertIsNone(storysteps.parse_fact(text, 'ldfn_00130'))
        self.assertIsNone(storysteps.parse_fact('', 'x'))

    def test_main_usage_and_dry_runs(self):
        out = []
        self.assertEqual(storysteps.main(['t'], out=out.append), 2)
        self.assertEqual(storysteps.main(['t', 'trigger'], out=out.append), 2)
        self.assertEqual(storysteps.main(['t', 'trigger', 'nope'], out=out.append), 2)
        self.assertEqual(storysteps.main(['t', 'show', 'order16', '--followers', '1,2', '--skip'], out=out.append), 0)
        self.assertEqual(sum(1 for l in out if l.startswith('{')), 12)
        self.assertEqual(storysteps.main(['t', 'areas', '99999'], io_factory=lambda t: FakeIO(), out=out.append), 2)
        r = []
        self.assertEqual(storysteps.main(['t', 'areas', '5', '--slots', '0,1'], io_factory=lambda t: FakeIO(area=0), out=r.append), 0)
        self.assertEqual(json.loads(r[0]), {'s0': {'ok': True, 'outcome': 'arrived'}, 's1': {'ok': True, 'outcome': 'arrived'}})


class DevAct(unittest.TestCase):
    def test_valid_words(self):
        for ok in (['state'], ['stop'], ['faint'], ['faint', '1', '2'], ['faint', '1', '2.5', '-3'], ['gameover'], ['gameover', '7'], ['boots', '50'],
                   ['boots', 'log'], ['goto', '1', '2'], ['goto', '1', '2', '3'], ['place', '12']):
            self.assertIsNone(devact.valid(ok), ok)
        for bad in ([], ['nope'], ['goto', '1'], ['goto', 'a', 'b'], ['faint', '1'], ['gameover', '0'], ['gameover', '256'], ['boots', '101'], ['boots'], ['place'], ['place', 'x'],
                    ['state', '1'], ['stop', 'x']):
            self.assertIsNotNone(devact.valid(bad), bad)

    def run_with(self, words, answers):
        log, sent = [''], []
        c = Clock()

        def send(w):
            sent.append(w)
            log[0] += ''.join(a + '\n' for a in answers(c.t))
        r = devact.run('t', 0, words, timeout=30, send=send, read_log=lambda: log[0], sleep=c.sleep, clock=c.now)
        return r, sent

    def test_a_refusal_is_not_ok_and_a_boots_line_is_ok(self):
        r, sent = self.run_with(['faint'], lambda t: ['DEVACT faint refused: not a lab build'])
        self.assertFalse(r['ok'])
        self.assertEqual(sent, [['faint']])
        r, _ = self.run_with(['boots', '50'], lambda t: ['DEVACT boots set to 50% (rate 0.500): life 100 -> 50'])
        self.assertTrue(r['ok'])

    def test_goto_waits_for_the_end_line(self):
        r, _ = self.run_with(['goto', '1', '2'], lambda t: ['DEVACT goto placing at 1,2,0', 'DEVACT goto settled at 1,2,3: watching for a fall 10 s', 'DEVACT goto settled: Sam stood at 1,2,3 for 10 s'])
        self.assertTrue(r['ok'])
        self.assertEqual(len(r['lines']), 3)
        r, _ = self.run_with(['goto', '1', '2'], lambda t: ['DEVACT goto placing at 1,2,0', 'DEVACT goto FAILED: timed out; Sam is put back where he started'])
        self.assertFalse(r['ok'])
        r, _ = self.run_with(['goto', '1', '2'], lambda t: [])
        self.assertEqual(r['outcome'], 'no answer')

    def test_a_goto_with_no_end_line_waits_out_the_timeout(self):
        c = Clock()
        log = ['']
        r = devact.run('t', 0, ['goto', '1', '2'], timeout=30, send=lambda w: log.__setitem__(0, 'DEVACT goto placing at 1,2,0\n'), read_log=lambda: log[0], sleep=c.sleep, clock=c.now)
        self.assertGreaterEqual(c.t, 30)
        self.assertEqual(len(r['lines']), 1)

    def test_the_census_driver_stops_on_a_refusal(self):
        c, log = Clock(), ['']
        text = actorcensus.census_one('t', 0, 'c1', 15, 0, send=lambda w: log.__setitem__(0, 'ACTORCENSUS refused: not a lab build\n'), read_log=lambda: log[0], timeout=30, sleep=c.sleep, clock=c.now)
        self.assertIn('refused', text)
        self.assertLess(c.t, 5)

    def test_bad_words_never_send(self):
        r, sent = self.run_with(['gameover', '999'], lambda t: [])
        self.assertFalse(r['ok'])
        self.assertEqual(sent, [])


def census_log(tag, bots, cargo, drop=None):
    lines = []
    for kind, keys in (('bot', bots), ('cargo', cargo)):
        keys = [k for k in keys if k != drop]
        for i, k in enumerate(keys):
            lines.append(f'ACTORCENSUS item tag={tag} kind={kind} n={i:03d} key={k} cls=X id=0x1 state=0 at=1.00,2.00,3.00 d=5.0')
        crc = actorcompare.keys_crc(keys)
        lines.append(f'ACTORCENSUS summary tag={tag} kind={kind} n={len(keys)} guid=0 held=0 nopos=0 dup=0 crc=0x{crc:08X}')
    lines.append(f'ACTORCENSUS skipped tag={tag} kind=cart why=off (x)')
    lines.append(f'ACTORCENSUS done tag={tag} kinds=5 items={len(bots) + len(cargo)} listed=0 walked=3 cargo_in_use=2')
    return '\n'.join(lines)


class Compare(unittest.TestCase):
    BOTS = ['g:' + '%032X' % i for i in range(5)] + ['p:Bot@10,20,30']
    CARGO = ['c:1:h3', 'c:2@5,5,5', 'c:2@5,5,5']

    def test_crc_matches_zlib_over_sorted_keys_with_a_zero_byte(self):
        self.assertEqual(actorcompare.keys_crc(['b', 'a']), zlib.crc32(b'b\0', zlib.crc32(b'a\0')))
        self.assertEqual(actorcompare.keys_crc([]), 0)

    def test_equal_games_have_equal_crcs_and_full_rate(self):
        logs = {'a': census_log('t', self.BOTS, self.CARGO), 'b': census_log('t', self.BOTS[::-1], self.CARGO), 'c': census_log('t', self.BOTS, self.CARGO)}
        out = []
        self.assertEqual(actorcompare.main(['--min-rate', '1', 'a=a', 'b=b', 'c=c'], read=logs.get, out=out.append), 0)
        text = out[0]
        self.assertIn('bot    a vs b: 6 / 6 items, crc equal, match 6 exact + 0 near = 100.0%', text)
        self.assertIn('bot    b vs c', text)
        self.assertIn('in every game 6', text)
        self.assertIn('cart', text)   # the skipped kind is reported

    def test_a_missing_item_and_a_one_cell_place_shift(self):
        shifted = [k.replace('@10,20,30', '@11,20,30') for k in self.BOTS]
        logs = {'a': census_log('t', self.BOTS, self.CARGO), 'b': census_log('t', shifted, self.CARGO, drop='c:1:h3')}
        out = []
        code = actorcompare.main(['--min-rate', '0.99', '--json', 'a=a', 'b=b'], read=logs.get, out=out.append)
        data = json.loads(out[0])
        bot = next(p for p in data['pairs'] if p['kind'] == 'bot')
        cargo = next(p for p in data['pairs'] if p['kind'] == 'cargo')
        self.assertEqual((bot['exact'], bot['near'], bot['rate'], bot['crc_equal']), (5, 1, 1.0, False))   # CRCs differ, the grid edge is tolerated
        self.assertEqual((cargo['exact'], cargo['only_a_count'], cargo['only_b_count']), (2, 1, 0))
        self.assertEqual(code, 1)                                       # cargo's rate 2/3 is below the minimum
        out = []
        self.assertEqual(actorcompare.main(['--tolerance', '0', '--min-rate', '0.99', '--tag', 't', 'a=a', 'b=b'], read=logs.get, out=out.append), 1)

    def test_keys_of_other_classes_or_two_cells_apart_do_not_match(self):
        self.assertTrue(actorcompare.near('p:A@1,1,1', 'p:A@2,1,0'))
        self.assertFalse(actorcompare.near('p:A@1,1,1', 'p:B@1,1,1'))
        self.assertFalse(actorcompare.near('p:A@1,1,1', 'p:A@3,1,1'))
        self.assertFalse(actorcompare.near('g:AB', 'g:AB'))

    def test_a_damaged_summary_is_noted_and_logs_without_a_census_fail(self):
        good = census_log('t', self.BOTS, self.CARGO)
        bad = good.replace('kind=bot n=6', 'kind=bot n=7')
        out = []
        actorcompare.main(['a=a', 'b=b'], read={'a': good, 'b': bad}.get, out=out.append)
        self.assertIn('summary says n=7', out[0])
        out = []
        self.assertEqual(actorcompare.main(['a=a', 'b=b'], read={'a': good, 'b': 'nothing'}.get, out=out.append), 1)
        self.assertIn('no finished actor census', out[0])
        self.assertEqual(actorcompare.main(['a=a'], read=lambda p: '', out=out.append), 2)
        self.assertEqual(actorcompare.main(['--min-rate', '2', 'a=a', 'b=b'], read=lambda p: '', out=out.append), 2)

    def test_only_the_tagged_and_newest_census_is_used(self):
        text = census_log('old', ['p:A@1,1,1'], []) + '\n' + census_log('new', self.BOTS, self.CARGO)
        self.assertEqual(len(actorcompare.parse(text)['kinds']['bot']['keys']), 6)
        self.assertEqual(len(actorcompare.parse(text, 'old')['kinds']['bot']['keys']), 1)
        self.assertIsNone(actorcompare.parse(text, 'zzz'))
        self.assertIsNone(actorcompare.parse('ACTORCENSUS item tag=a kind=bot n=0 key=p:A@1,1,1'))   # not finished

    def test_the_driver_runs_each_game_and_compares(self):
        seen = []

        def fake(tag, slot, ctag, kinds, radius):
            seen.append((tag, slot, kinds, radius))
            return census_log(ctag, self.BOTS, self.CARGO)
        out = []
        self.assertEqual(actorcensus.main(['trio', '0,1', '--kinds', '5', '--radius', '50', '--min-rate', '1'], census=fake, out=out.append), 0)
        self.assertEqual(seen, [('trioa', 0, 5, 50.0), ('trioa', 1, 5, 50.0)])
        self.assertIn('crc equal', out[0])
        self.assertEqual(actorcensus.main(['trio', '0'], census=fake, out=out.append), 2)
        self.assertEqual(actorcensus.main(['trio', '--kinds', '16'], census=fake, out=out.append), 2)
        self.assertEqual(actorcensus.main(['trio', '0,1'], census=lambda *a: None, out=out.append), 1)
        self.assertEqual(actorcensus.main(['trio', '0,1'], census=lambda *a: 'ACTORCENSUS refused: not a lab build', out=out.append), 1)


if __name__ == '__main__':
    unittest.main()
