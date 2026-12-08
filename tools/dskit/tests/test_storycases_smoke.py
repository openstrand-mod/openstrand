"""Offline coverage for the storycases smoke (two or three players split the four cases of main order 10): the missions.py
readers, the decisions of every stage with their negative cases, the cutscene driver, the settings, the registration, and the
whole scenario against a fake world of copies (the terminal, the cases, the rows and the feature faked) with mutants it must fail."""
import ast
import json
import math
import os
from pathlib import Path
import subprocess
import sys
import types
import unittest

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import atexit as _atexit, json as _json, shutil as _shutil, tempfile as _tf  # noqa: E402
_HOME = _tf.mkdtemp(prefix='dskit-test-'); _atexit.register(_shutil.rmtree, _HOME, True)   # settings of the tests: state in a temp folder
CFG = os.path.join(_HOME, 'dskit.json'); open(CFG, 'w').write(_json.dumps(dict(state=os.path.join(_HOME, 'state'))))
os.environ['DSKIT_CONFIG'] = CFG
import feature_smoke  # noqa: E402

SMOKE = KIT / 'storycases_smoke.py'
SOURCE = SMOKE.read_text()


def helpers(order=1):
    """The smoke's game-free head (everything before `PLAYERS, BASELINE = read_options()`), run on its own; ORDER selects the
    main order's constants as `--order` does (each call has its own copy of the module's globals)."""
    tree = ast.parse(SOURCE)
    stop = next(i for i, n in enumerate(tree.body) if isinstance(n, ast.Assign) and 'PLAYERS' in ast.unparse(n.targets[0]))
    scope = {'__name__': 'storycases_head'}
    exec(compile(ast.Module(tree.body[1:stop], []), str(SMOKE), 'exec'), scope)
    scope['use_order'](order)
    return types.SimpleNamespace(**{k: v for k, v in scope.items() if not k.startswith('__')})


H = helpers()
H5 = helpers(5)   # main order id 60 (order 5): six cases, completion judged by its own row


def offline_env(**extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'STORYCASES_', 'DSKIT_')) and k not in ('W', 'T', 'EV')}
    env.update(DSKIT_CONFIG=CFG, **extra)
    return env


def run(*args, **extra):
    return subprocess.run([sys.executable, '-B', str(SMOKE), *args], env=offline_env(**extra), capture_output=True, text=True, timeout=20)


def text(orders=(), cargo=(), units=(), readable=True, mission=0xa):
    """missions.py's output as the native reader prints it. orders: (id, state, mask, instance); cargo: (unit, live);
    units: (unit, state)."""
    out = ['mission system 1234']
    for oid, state, mask, inst in orders:
        out.append(f' +108 id {oid:x} state {state} mask {mask:x} flags 0 instance {"yes" if inst else "no"} no 1 detail 0')
    out.append('array +108: 3 entries, states {}')
    out.append('cargo manager 5678 records %d' % len(cargo))
    for i, (unit, live, *where) in enumerate(cargo):   # (unit, live[, (x, y, z)]): a case lying somewhere (default far from every goal)
        out.append(f' cargo {i} mission {mission:x} flags204 0 point 0 live {live} kind 7 unit {unit} at %s,%s,%s' % tuple(where[0] if where else (10.5, 20.5, 30.0)))
    for unit, state in units:
        out.append(f' unit key {mission | unit << 48:x} (mission {mission:x} unit {unit}) state {state} raw 00')
    if readable:
        out.append('unit table 99: capacity 1024, rows in use 4')
    return '\r\n'.join(out) + '\r\n'


PROGRESS = [(0xa, 'Progress', 0, True), (0x14, 'Available', 0, False)]
DONE = [(0xa, 'Success', 4, False), (0x14, 'Progress', 0, True)]
START = dict(orders=PROGRESS, cargo=[(0, 2), (1, 2), (2, 2), (3, 2)], units=[(0, 0), (1, 0), (2, 0), (3, 0)])


def snap(**kw):
    return H.parse_snapshot(text(**dict(START, **kw)))


AT1 = (-128.9, -330.06, 131.2)   # a case lying at order 1's destination (0.8 m from the goal)


class Readers(unittest.TestCase):
    def test_parse_orders_units_and_cargo_of_missions_py(self):
        s = snap(cargo=[(0, 2), (3, 1)], units=[(0, 2), (1, 0), (2, 0), (3, 0)])
        self.assertTrue(s['ok'])
        self.assertEqual(H.unit_rows(s), {0: 2, 1: 0, 2: 0, 3: 0})
        self.assertEqual((H.delivered_units(s), H.open_units(s)), ([0], [1, 2, 3]))
        self.assertEqual((H.cargo_units(s), H.carried_units(s)), ([0, 3], [0]))
        self.assertEqual(s['cargo'][10][1]['at'], (10.5, 20.5, 30.0))
        self.assertEqual(H.order_view(s, 10)['states'], ['Progress'])
        self.assertTrue(H.still_progress(s))

    def test_a_missing_part_is_unreadable_and_every_decision_refuses_it(self):
        s = H.parse_snapshot(text(**dict(START, readable=False)))
        self.assertFalse(s['ok'])
        for d in (H.decide_ready(s), H.decide_pre_partial(s, [0, 1], []), H.decide_pre_complete(s, [0, 1]), H.decide_completed(s), H.decide_far(s, [], [], {0})):
            self.assertFalse(d['ok'], d)
        self.assertFalse(H.decide_rows(s, [], [0, 1])['rows'])
        self.assertFalse(H.parse_snapshot('')['ok'])

    def test_completed_order_is_result_4_with_the_next_order_under_way(self):
        done = snap(orders=DONE)
        self.assertTrue(H.decide_completed(done)['ok'])
        self.assertFalse(H.still_progress(done))
        self.assertFalse(H.decide_completed(snap())['ok'])
        self.assertFalse(H.decide_completed(snap(orders=[(0xa, 'Success', 4, False), (0x14, 'Available', 0, False)]))['ok'])   # next not started
        self.assertFalse(H.decide_completed(snap(orders=[(0xa, 'Progress', 0, True), (0x14, 'Progress', 0, True)]))['ok'])   # no result 4

    def test_layers_and_lines(self):
        self.assertEqual([H.layer_count(f'UI state: gameplay layers=3/{n}') for n in (0, 1, 5)], [0, 1, 5])
        self.assertIsNone(H.layer_count('UI state: gameplay'))
        self.assertIsNone(H.layer_count(None))
        self.assertEqual(H.error_lines('ORDER test: cargo of unit 2 of a removed (1)\nGROUPORDER unit 2 of a marked delivered\n'
                                       'GROUPORDER error: no session\nSTORYCASE exception in claim\nERROR boom\nUI state: crash x\n'),
                         ['GROUPORDER error: no session', 'STORYCASE exception in claim', 'ERROR boom'])
        self.assertEqual(H.feature_lines('x\nGROUPORDER a\nSTORYCASES b\nORDER c\n'), ['GROUPORDER a', 'STORYCASES b'])


class Settings(unittest.TestCase):
    def test_host_rules_become_server_arguments(self):
        self.assertEqual(H.rule_args(''), ())
        self.assertEqual(H.rule_args('story_cases=on, story_last_case=always'), ('--policy-set', 'story_cases=on', '--policy-set', 'story_last_case=always'))
        for bad in ('rankings=on', 'story_cases', 'story_cases=on;x'):
            with self.assertRaises(ValueError): H.rule_args(bad)

    def test_players_option_is_taken_out_of_the_command_line(self):
        self.assertEqual(H.take_players(['tag', '--dry'], {}), (2, ['tag', '--dry']))
        self.assertEqual(H.take_players(['tag', '--players', '3', '--warm'], {}), (3, ['tag', '--warm']))
        self.assertEqual(H.take_players(['--players=3'], {}), (3, []))
        self.assertEqual(H.take_players(['t'], {'STORYCASES_PLAYERS': '3'})[0], 3)
        for bad in (['--players', '4'], ['--players'], ['--players=1']):
            with self.assertRaises(ValueError):
                H.take_players(bad, {})

    def test_split_and_settings(self):
        self.assertEqual(H.split_units(2), {0: (0, 1), 1: (2, 3)})
        self.assertEqual(sorted(u for us in H.split_units(3).values() for u in us), [0, 1, 2, 3])
        S = H.settings({}, 2)
        self.assertEqual((S['hold_cmd'], S['hold_wait'], S['sync_s'], S['skip_s'], S['stuck_s']), ('', 25.0, 40.0, 300.0, 90.0))
        self.assertEqual(H.settings({'STORYCASES_HOLD': 'storyhold'})['hold_cmd'], 'storyhold')
        for bad in ({'STORYCASES_HOLD': 'Bad Verb'}, {'STORYCASES_SYNC_S': '1'}, {'STORYCASES_STUCK_S': '5'}, {'STORYCASES_SKIP_S': '9999'}):
            with self.assertRaises(ValueError):
                H.settings(bad)


class Decisions(unittest.TestCase):
    def test_start_needs_four_open_rows_all_carried_and_the_order_under_way(self):
        self.assertTrue(H.decide_ready(snap())['ok'])
        self.assertFalse(H.decide_ready(snap(cargo=[(0, 2), (1, 2), (2, 2)]))['ok'])
        self.assertFalse(H.decide_ready(snap(units=[(0, 2), (1, 0), (2, 0), (3, 0)]))['ok'])
        self.assertFalse(H.decide_ready(snap(units=[(0, 0), (1, 0), (2, 0)]))['ok'])
        self.assertFalse(H.decide_ready(snap(orders=DONE))['ok'])
        self.assertFalse(H.decide_ready(snap(cargo=[(0, 1), (1, 2), (2, 2), (3, 2)]))['ok'])   # one case lies in the world, not carried

    def test_holds_pass_skip_and_fail(self):
        split = H.split_units(2)
        both = lambda a, b: {0: snap(cargo=[(u, 2) for u in a]), 1: snap(cargo=[(u, 2) for u in b])}
        self.assertEqual(H.decide_holds(both([0, 1], [2, 3]), split)['verdict'], 'pass')
        self.assertEqual(H.decide_holds(both([0, 1, 2, 3], [0, 1, 2, 3]), split)['verdict'], 'skip')
        self.assertEqual(H.decide_holds(both([0, 1], [0, 1, 2, 3]), split)['verdict'], 'fail')   # only one game converged
        self.assertEqual(H.decide_holds(both([0, 1], [3]), split)['verdict'], 'fail')            # a case of s1's lost
        self.assertEqual(H.decide_holds(both([0, 1, 2], [2, 3]), split)['verdict'], 'fail')      # the other's copy not gone
        gone = {0: snap(cargo=[(0, 2), (1, 2)], units=[(0, 2), (1, 0), (2, 0), (3, 0)]), 1: snap(cargo=[(2, 2), (3, 2)])}
        self.assertEqual(H.decide_holds(gone, split)['verdict'], 'fail')                         # a hold never delivers
        three = H.split_units(3)
        self.assertEqual(H.decide_holds({0: snap(cargo=[(0, 2), (1, 2)]), 1: snap(cargo=[(2, 2)]), 2: snap(cargo=[(3, 2)])}, three)['verdict'], 'pass')

    def test_a_regained_case_may_lie_at_the_destination_and_nothing_else_may(self):
        s = snap(cargo=[(0, 2), (1, 2), (2, 1)])
        for r in s['cargo'][10]:
            if r['live'] == 1: r['at'] = (-128.0, -330.0, 131.2)   # within order 1's tolerance of the goal (live ea1)
        self.assertFalse(H.decide_rows(s, (), (0, 1), (0, 1, 2))['cases'])
        self.assertTrue(H.decide_rows(s, (), (0, 1), (0, 1, 2), may_lie=(2,))['cases'])
        self.assertFalse(H.decide_rows(s, (), (0, 1), (0, 1, 2), may_lie=(3,))['cases'])
        self.assertFalse(H.decide_rows(s, (), (0, 1), (0, 1, 2), arrived=(2, 3), may_lie=(2,))['cases'])   # 3 must lie there

    def test_a_partial_confirm_needs_exactly_its_own_cases_carried_and_something_left(self):
        mine = snap(cargo=[(0, 2), (1, 2)])
        self.assertTrue(H.decide_pre_partial(mine, [0, 1], [])['ok'])
        self.assertFalse(H.decide_pre_partial(snap(), [0, 1], [])['ok'])                         # carries all four: more than its half
        self.assertFalse(H.decide_pre_partial(snap(cargo=[(0, 2)]), [0, 1], [])['ok'])           # a case missing
        self.assertFalse(H.decide_pre_partial(mine, [0, 1], [2])['ok'])                          # rows say nothing handed in yet
        self.assertFalse(H.decide_pre_partial(snap(cargo=[(0, 2), (1, 2)], orders=DONE), [0, 1], [])['ok'])
        last = snap(cargo=[(2, 2), (3, 2)], units=[(0, 2), (1, 2), (2, 0), (3, 0)])
        self.assertFalse(H.decide_pre_partial(last, [2, 3], [0, 1])['ok'])                       # this would complete the order
        # the terminal takes the cases lying beside it too: a partial only when something else stays open
        lying = snap(cargo=[(2, 2), (0, 1, AT1), (1, 1, AT1)], units=[(0, 0), (1, 0), (2, 0), (3, 0)])
        self.assertTrue(H.decide_pre_partial(lying, [2], [])['ok'])                              # 3 stays open
        self.assertFalse(H.decide_pre_partial(snap(cargo=[(2, 2), (0, 1, AT1), (1, 1, AT1), (3, 1, AT1)]), [2], [])['ok'])   # all four would be taken

    def test_a_friend_s_hand_in_never_writes_a_row_and_arrives_as_a_case_at_the_goal(self):
        arrived = snap(cargo=[(2, 2), (3, 2), (0, 1, AT1), (1, 1, AT1)])
        d = H.decide_rows(arrived, [], [2, 3], arrived=[0, 1])
        self.assertEqual((d['rows'], d['cases'], d['progress']), (True, True, True), d)
        self.assertFalse(H.decide_rows(snap(cargo=[(2, 2), (3, 2), (0, 1, AT1), (1, 1, AT1)], units=[(0, 2), (1, 2), (2, 0), (3, 0)]), [], [2, 3], arrived=[0, 1])['rows'])   # a row written
        self.assertFalse(H.decide_rows(snap(cargo=[(2, 2), (3, 2), (0, 1), (1, 1)]), [], [2, 3], arrived=[0, 1])['cases'])           # made away from the goal
        self.assertFalse(H.decide_rows(snap(cargo=[(2, 2), (3, 2), (0, 1, AT1)]), [], [2, 3], arrived=[0, 1])['cases'])               # one missing
        self.assertFalse(H.decide_rows(snap(cargo=[(2, 2), (3, 2), (0, 1, AT1), (1, 1, AT1), (1, 1, AT1)]), [], [2, 3], arrived=[0, 1])['cases'])   # two copies
        self.assertFalse(H.decide_rows(snap(cargo=[(2, 2), (0, 1, AT1), (1, 1, AT1)]), [], [2, 3], arrived=[0, 1])['cases'])         # a carried case taken away
        self.assertFalse(H.decide_rows(arrived, [], [2, 3], arrived=[0])['cases'])                                                  # a case nobody handed in
        self.assertEqual(H.lying_units(arrived), [0, 1]); self.assertEqual(H.copies(snap(cargo=[(1, 1, AT1), (1, 1, AT1)])), [1])
        self.assertFalse(H.decide_rows(snap(cargo=[(2, 2), (3, 2), (0, 1, AT1), (1, 1, AT1)], orders=DONE), [], [2, 3], arrived=[0, 1])['progress'])
        far = H.decide_far(snap(cargo=[(2, 2), (3, 2)]), [], [2, 3], {0, 1}); self.assertTrue(far['ok'], far)
        self.assertFalse(H.decide_far(snap(cargo=[(2, 2), (3, 2), (0, 1, AT1)]), [], [2, 3], {0, 1})['ok'])   # arrived while far away
        self.assertFalse(H.decide_far(snap(cargo=[(2, 2)]), [], [2, 3], {0, 1})['ok'])                     # a carried case taken away
        self.assertFalse(H.decide_far(snap(cargo=[(2, 2), (3, 2)], units=[(0, 2), (1, 0), (2, 0), (3, 0)]), [], [2, 3], {0, 1})['ok'])   # a row written

    def test_order_completed_early_fails_the_partial_stage(self):
        d = H.decide_rows(snap(orders=DONE, cargo=[(2, 2), (3, 2)]), [], [2, 3])
        self.assertFalse(d['progress'])
        # order 20 under way alone is as good as completed; so is a result 4 on a row that still says Progress
        self.assertFalse(H.decide_rows(snap(orders=[(0xa, 'Progress', 0, True), (0x14, 'Progress', 0, True)], cargo=[(2, 2), (3, 2)]), [], [2, 3])['progress'])
        self.assertFalse(H.decide_rows(snap(orders=[(0xa, 'Progress', 4, True), (0x14, 'Available', 0, False)], cargo=[(2, 2), (3, 2)]), [], [2, 3])['progress'])

    def test_complete_confirm_needs_every_open_row_carried_or_lying_at_the_goal(self):
        s = snap(cargo=[(2, 2), (3, 2)], units=[(0, 2), (1, 2), (2, 0), (3, 0)])
        self.assertTrue(H.decide_pre_complete(s, [2, 3])['ok'])
        self.assertFalse(H.decide_pre_complete(snap(cargo=[(2, 2), (3, 1)], units=[(0, 2), (1, 2), (2, 0), (3, 0)]), [2, 3])['ok'])   # one on the ground away from it
        self.assertFalse(H.decide_pre_complete(snap(cargo=[(2, 2), (3, 2)], units=[(0, 2), (1, 0), (2, 0), (3, 0)]), [2, 3])['ok'])   # an open row nobody brought
        # a friend's cases lie at the terminal: carried + lying covers every open row, nothing is picked up
        d = H.decide_pre_complete(snap(cargo=[(2, 2), (3, 2), (0, 1, AT1), (1, 1, AT1)]), [2, 3]); self.assertTrue(d['ok'], d)
        self.assertTrue(H.decide_pre_complete(snap(cargo=[(0, 1, AT1), (1, 1, AT1), (2, 1, AT1), (3, 1, AT1)]), [])['ok'])    # `last`: carries nothing
        self.assertFalse(H.decide_pre_complete(snap(cargo=[(2, 2), (3, 2), (0, 1, AT1), (1, 1, AT1)]), [])['ok'])            # carries units it should not
        self.assertFalse(H.decide_pre_complete(snap(cargo=[(2, 2), (3, 2), (0, 1, AT1)]), [2, 3])['ok'])                       # unit 1 neither carried nor lying
        self.assertFalse(H.decide_pre_complete(snap(units=[(0, 2), (1, 2), (2, 2), (3, 2)], cargo=[]), [])['ok'])             # nothing open

class FakeIO:
    """One UI per copy in the order's terminal flow, a clock that only moves when the scenario waits."""
    def __init__(self, world, slot_count):
        self.w = world; self.t = 0.0

    clock = lambda self: self.t
    def sleep(self, s): self.t += s; self.w.tick(self.t)
    def shown(self): return self.w.shown

    def g(self, slot): return self.w.games[slot]

    def pad(self, slot, lines, timeout=60):
        g = self.g(slot); self.t += 1
        for line in lines:
            g.press(line)
        return 'PAD script finished'

    def cmd(self, slot, *words):
        if not self.g(slot).up: raise RuntimeError(f'ds s{slot} cmd failed: {words[0]} still pending; mod not ticking?')   # live s19i
        self.w.log.append((slot, words)); self.g(slot).command(words)

    def ui(self, slot): self.t += .3; return self.g(slot).ui()

    def wait_state(self, slot, pred, timeout):
        self.t += 1; line = self.ui(slot); return line if pred(line) else None

    def wait_layers(self, slot, want, timeout):
        self.t += 1; line = self.ui(slot); return line if H.layer_count(line) == want else None

    def snapshot(self, slot): self.t += 1; self.w.tick(self.t); return self.g(slot).text()

    def settle_world(self, slot): self.g(slot).press('tap ESC')
    def alive(self, slots=None): return all(g.up for g in self.w.games if slots is None or g.slot in slots)
    def stop(self, slot): return self.w.stop(slot, self.t)
    def faults(self): return self.w.faults
    def log(self, slot): return self.w.lines.get(slot, '')
    def picture(self, slot, name): self.w.pictures.append((slot, name))
    def skip(self, name, why): self.w.skips.append(name)
    def set_rule(self, key, value): self.w.set_rule(key, value, self.t)


STANCE = (-128.13, -330.06, 131.2)


class Game:
    """One copy: cases (unit -> 1 world / 2 porter), unit rows, the two orders, the terminal's screens."""
    def __init__(self, world, slot):
        self.w, self.slot = world, slot
        n = world.n_units
        self.cargo = {u: 2 for u in range(n)}; self.rows = {u: 0 for u in range(n)}; self.at = {}
        self.order10, self.mask, self.order20 = 'Progress', 0, False
        self.up = True; self.pos = world.start_at; self.mode = 'world'; self.partial = False; self.tutorial = False; self.clicks = 0; self.confirms = 0
        self.pending, self.dup = set(), set()   # units a friend handed in whose case has not arrived yet; units with a second record
        self.area, self.ready_at = world.start_at, 0.0   # the placed porter's surroundings load (streaming) when he is placed far away

    def open(self): return [u for u, s in self.rows.items() if s != 2]

    def ui(self):
        if self.mode == 'world': return 'UI state: gameplay flags=none layers=0/0'
        if self.mode == 'cutscene': return 'UI state: cutscene flags=Cutscene layers=0/0'
        if self.mode == 'results': return 'UI state: menu flags=TerminalOperation+Cutscene+Result page=0:ui_device_menu_view layers=7/0'
        n = {'box': 1, 'popup': 5}.get(self.mode, 0)
        return f'UI state: gameplay flags=TerminalOperation layers=2/{n}'

    def command(self, words):
        if words[:2] == ('puppet.ride', 'place'):
            self.pos = tuple(float(x) for x in words[2:5])
            if sum((a - b) ** 2 for a, b in zip(self.pos, self.area)) > 200.0 ** 2:   # far from the loaded area: F does nothing until it is streamed
                self.area, self.ready_at = self.pos, self.w.now() + self.w.stream_s
        elif words[:2] in (('puppet.cargo', 'unitlose'), ('puppet.cargo', self.w.hold_verb)) and int(words[2]) // 10 != self.w.mission:
            self.w.bad_commands.append(words)   # a number that is not mission * 10 + unit: the mod would act on another order
        elif words[:2] == ('puppet.cargo', 'unitlose'):
            if self.cargo.pop(int(words[2]) % 10, None) == 2: self.w.released[int(words[2]) % 10] = self.w.t   # a carried case lost: its hold is released
        elif words[:2] == ('puppet.cargo', self.w.hold_verb):
            self.w.claims[(self.slot, int(words[2]) % 10)] = True
            if len(self.w.claims) >= self.w.n_units and self.w.feature:
                self.w.apply_holds()

    def near_goal(self, r): return sum((a - b) ** 2 for a, b in zip(self.pos, self.w.goal)) <= r * r

    def near_stance(self): return self.w.now() >= self.ready_at and all(abs(a - b) < .5 for a, b in zip(self.pos, self.w.stance))

    def press(self, line):
        w = line.split()
        if line == 'tap ESC' and self.mode in ('list', 'popup', 'terminal0', 'terminal1', 'box', 'after'): self.mode = 'world'
        elif line == 'key F 2000':
            self.w.f_presses += 1
            if self.mode == 'world' and self.near_stance() and not any(o.near_stance() for o in self.w.games if o is not self):
                self.mode, self.partial = 'terminal0', False
        elif line == 'key LMB 300' and self.mode == 'results' and not self.w.results_stuck: self.mode = 'world'
        elif line == 'tap ENTER':
            if self.mode == 'terminal0': self.mode = 'terminal1'
            elif self.mode == 'terminal1': self.mode = 'list' if self.tutorial or self.w.late_box else 'box'
            elif self.mode == 'box': self.mode, self.tutorial = 'list', True
            elif self.mode == 'list' and self.w.late_box and not self.tutorial: self.mode = 'box'
            elif self.mode == 'list': self.mode = 'popup'
            elif self.mode == 'popup' and not self.w.broken_partial: self.mode, self.partial = 'list', True
        elif line == 'key ENTER 1500' and self.mode == 'list':   # a late box swallows the confirm (live s10t) and a held key does not close it
            if self.w.late_box and not self.tutorial: self.mode = 'box'
            else: self.confirm()
        elif line == 'key E 600':
            self.w.e_presses += 1
            for u, live in list(self.cargo.items()):
                if live == 1 and all(abs(a - b) < 1.5 for a, b in zip(self.pos, self.at.get(u, (999, 999, 999)))):
                    self.cargo[u] = 2; self.w.picked(self, u)
        elif w[:1] == ['point'] and self.mode == 'cutscene' and not self.w.stuck:
            self.clicks += 1
            if self.clicks >= 2: self.mode = 'results' if self.w.results else 'world'

    def at_terminal(self):
        return [u for u, live in self.cargo.items() if live == 2 or (live == 1 and u in self.at and sum((a - b) ** 2 for a, b in zip(self.at[u], self.w.goal)) <= 10.0 ** 2)
                or (self.w.takes_ground and live == 1 and u == self.w.lost and self.rows[u] != 2)]   # the terminal takes what lies beside it too

    def confirm(self):
        self.confirms += 1
        carried = self.at_terminal()
        self.hand(carried)
        whole = all(self.rows[u] == 2 for u in self.rows)
        if (self.partial or (self.w.min_all and not whole)) and not self.w.early:
            self.mode = 'results' if self.w.results else 'after'   # Results screens (lost cargo returned), or the list stays up until Esc
        else:   # Complete Order (or the early mutant): the order is done, cutscenes follow
            self.order10, self.mask, self.order20 = 'Success', 4, self.w.mission == 10   # order 5's next order is Available all along
            if self.w.next_marks_done: self.order10, self.mask, self.order20 = 'Progress', 0, True   # mutant: the next order under way, this one not finished
            self.mode, self.clicks = 'cutscene', 0
        self.w.share(self, carried)

    def hand(self, units):
        for u in units:
            self.rows[u] = 2; self.cargo.pop(u, None); self.pending.discard(u); self.dup.discard(u)

    def text(self):
        state = 'Available' if self.w.mission != 10 and self.order10 == 'Success' else self.order10   # order 5 finished: `Available mask 4` (live)
        orders = [(self.w.mission, state, self.mask, self.order10 == 'Progress'), (self.w.next, 'Progress' if self.order20 else 'Available', 0, self.order20)]
        cargo = [(u, live) for u, live in sorted(self.cargo.items())]
        cargo += [(u, self.cargo[u]) for u in sorted(self.dup) if u in self.cargo]
        closed = self.order10 == 'Success' and self.mode not in ('cutscene',)   # a finished order drops its unit rows (live ea2, optra)
        out = text(orders=orders, cargo=cargo, units=[] if closed else sorted(self.rows.items()), mission=self.w.mission)
        for u, at in self.at.items():   # the positions of the cases lying in the world
            out = out.replace(f'live 1 kind 7 unit {u} at 10.5,20.5,30.0', 'live 1 kind 7 unit %d at %.1f,%.1f,%.1f' % ((u,) + at))
        return out


class World:
    def __init__(self, players=2, feature=True, hold_verb='storyhold', early=False, remake=True, stuck=False, broken_partial=False, share=True,
                 results=True, results_stuck=False, scattered=False, late_box=False, take_away=False, over_deliver=False,
                 eager=False, recover=True, by_request=False, lease=120, takeover=15, takes_ground=False, order=1, stance=None, stream_s=0.0,
                 next_marks_done=False, writes_rows=False, nothing=False, far_case=False, two_copies=False, arrive_far=False):
        self.writes_rows, self.nothing, self.far_case, self.two_copies, self.arrive_far = writes_rows, nothing, far_case, two_copies, arrive_far   # mutants of the arrival
        self.order, self.mission, self.next = order, {1: 10, 5: 60}[order], {1: 20, 5: 70}[order]
        self.min_all = order == 5   # the terminal takes it only whole: fewer cases are a Partial Delivery by themselves
        self.n_units = {1: 4, 5: 6}[order]; self.lost = {1: 2, 5: 3}[order]
        self.stance = stance or STANCE   # where the terminal opens (order 5: one of the stances the search tries, or none that opens)
        self.stream_s, self.bad_commands, self.now = stream_s, [], (lambda: self.t)
        self.start_at = (-128.1, -325.5, 131.2) if order == 1 else (305.44, 1158.08, 162.2)   # order 1: off the stance; order 5: at the waystation, 1.2 km from the destination
        self.goal = (-128.13, -330.06, 131.2) if order == 1 else (-441.22, 264.47, 136.53)
        self.next_marks_done = next_marks_done
        self.takes_ground = takes_ground
        self.late_box = late_box
        self.take_away, self.over_deliver, self.eager, self.recover, self.by_request = take_away, over_deliver, eager, recover, by_request
        self.lease, self.takeover, self.gone, self.released, self.t = lease, takeover, {}, {}, 0.0
        self.games = [Game(self, s) for s in range(players)]
        self.feature, self.hold_verb, self.early, self.remake, self.stuck = feature, hold_verb, early, remake, stuck
        self.broken_partial, self.shared = broken_partial, share
        self.claims, self.log, self.lines, self.pictures, self.skips = {}, [], {}, [], []
        self.shown, self.faults = True, True
        self.results, self.results_stuck, self.f_presses, self.e_presses = results, results_stuck, 0, 0
        self.split = (H5 if order == 5 else H).split_units(players, 'scattered' if scattered else 'autosave1')
        self.scattered = scattered
        if scattered:
            for g in self.games:
                g.cargo = {0: 2, 1: 2, 2: 1, 3: 1}; g.at = {u: H.SCATTER_AT[u] for u in (2, 3)}

    def picked(self, game, unit):
        """The feature: a case picked up in one game goes from the others' worlds (the carrier holds it)."""
        if self.feature:
            for g in self.games:
                if g is not game and g.cargo.get(unit) == 1: g.cargo.pop(unit, None)

    def holder(self, game, unit):
        """Another running game carries the unit: it holds it."""
        return any(o is not game and o.up and o.cargo.get(unit) == 2 for o in self.games)

    def stop(self, slot, t):
        g = self.games[slot]; g.up = False
        for u, live in g.cargo.items():
            if live == 2: self.gone[u] = t   # its hold is not renewed from now on
        return True

    def tick(self, t):
        """Time passes: a friend's hand-in arrives, one case per step, while the porter is within 30 m of the destination (the case lies
        within 1.2 m of the goal, the log line is written); a released hold is remade after the take-over wait; a gone holder's case
        comes back after the lease and the take-over wait."""
        self.t = t
        if not self.feature: return
        for g in self.games:
            if g.up and g.pending and not self.nothing and (self.arrive_far or g.near_goal(30.0)):
                u = min(g.pending); g.pending.discard(u)
                dx = 20.0 if self.far_case else 0.3 * (u + 1)
                g.cargo[u] = 1; g.at[u] = (self.goal[0] + dx, self.goal[1], self.goal[2])
                if self.two_copies: g.dup.add(u)
                self.lines[g.slot] = self.lines.get(g.slot, '') + f'STORYCASES unit {u} of order {self.mission} handed in by another player\nSTORYCASES unit {u} of order {self.mission} remade\n'
        if not self.remake: return
        for g in self.games:   # a released hold: nobody claims it within the take-over wait, so every game that lacks the case remakes it
            for u in g.open():
                if g.up and len(g.open()) > 1 and u in self.released and u not in g.cargo and not self.holder(g, u) and t >= self.released[u] + self.takeover:
                    self.make(g, u)
        for g in self.games:
            for u in g.open():
                if self.recover and g.up and u not in g.cargo and u not in g.pending and u in self.gone and not self.holder(g, u) \
                        and t >= self.gone[u] + self.lease + self.takeover:
                    self.make(g, u)

    def make(self, g, u):
        g.cargo[u] = 1; g.at[u] = (5.0, 6.0, 7.0)

    def last_case(self, g):
        """The game has exactly one open row without any record while another game holds it: it waits for the holder and says so once
        (the eager mutant makes the case at once, against the hold)."""
        missing = [u for u in g.open() if u not in g.cargo and u not in g.pending]
        if len(missing) != 1: return
        u = missing[0]
        if self.eager and self.holder(g, u): self.make(g, u)
        elif self.holder(g, u) and f'bring unit {u}' not in self.lines.get(g.slot, ''):
            self.lines[g.slot] = self.lines.get(g.slot, '') + f'STORYCASE unit {u}: waiting for another player to bring unit {u}\n'

    def apply_holds(self):
        for g in self.games:
            for u in range(self.n_units):
                if u not in self.split[g.slot]: g.cargo.pop(u, None)

    def share(self, source, units):
        """The feature: a unit handed in becomes a case at the other games' destination (pending until the porter is near); no row of
        another game is written and nothing it carries is taken away; the order itself is never touched."""
        if not (self.feature and self.shared): return
        for g in self.games:
            if g is source or not g.up: continue
            for u in units:
                if self.writes_rows:   # mutant: the old design, the unit is marked delivered in the receiver's rows (never its last open row)
                    if g.open() != [u]: g.rows[u] = 2; g.cargo.pop(u, None)
                elif g.rows[u] != 2 and u not in g.cargo:
                    g.pending.add(u)
            if self.over_deliver:   # mutant: one more row than the hand-in
                extra = [u for u in g.open() if u not in units]
                if extra: g.rows[extra[-1]] = 2; g.cargo.pop(extra[-1], None)
            if self.take_away:   # mutant: a carried case of a unit nobody handed in is taken away
                mine = [u for u, live in sorted(g.cargo.items()) if live == 2 and u not in units and g.rows[u] != 2]
                if mine: g.cargo.pop(mine[0])
            if self.by_request:   # mutant: the order is completed for the other player
                g.order10, g.mask, g.order20 = 'Success', 4, True
            self.last_case(g)
        self.last_case(source)   # the hand-in's own game: its last row may now wait for another holder


def scenario(world, players=2, baseline='autosave1', story='split', **settings):
    Hx = H5 if world.order == 5 else H
    report, failures = {}, []

    def check(name, value):
        report[name] = bool(value)
        if not value: failures.append(name)
        return bool(value)

    def require(name, value):
        if not check(name, value): raise RuntimeError(name)
        return value
    S = Hx.settings({'STORYCASES_HOLD': 'storyhold', **{'STORYCASES_' + k.upper(): str(v) for k, v in settings.items()}}, players, baseline, story)
    world.split = Hx.split_units(players, 'scattered' if world.scattered else baseline, story)
    io = FakeIO(world, players); world.now = lambda: io.t
    return Hx.Scenario(io, check, require, report, S), report, failures


def play(sc):
    """The stages in order; (the stage that raised, its message) or (None, None)."""
    for name, stage in sc.stages():
        try:
            stage()
        except RuntimeError as error:
            return name, str(error)
    return None, None


class Scenarios(unittest.TestCase):
    def test_two_players_pass_every_stage(self):
        w = World(); sc, report, failures = scenario(w)
        self.assertEqual(play(sc), (None, None))
        self.assertEqual(failures, [])
        self.assertEqual(sc.report['values']['holds']['mode'], 'feature')
        self.assertEqual([g.confirms for g in w.games], [2, 1])   # s0: the partial and the last case; s1: Complete Order
        g0, g1 = w.games
        self.assertEqual((g0.order10, g0.mask, g0.order20, g1.order10, g1.mask, g1.order20), ('Success', 4, True) * 2)
        self.assertEqual((g0.rows, g1.rows), ({u: 2 for u in range(4)},) * 2)
        self.assertEqual(sc.report['values']['last']['s0']['judged'], 'open [2, 3], carried [], lying [2, 3]')   # his friend's cases lie at his terminal: no pick-up
        self.assertTrue(w.pictures)
        self.assertEqual(w.skips, [])

    def test_a_late_tutorial_box_fails_neither_the_partial_menu_nor_the_final_confirm(self):
        for players, story in ((2, 'split'), (3, 'split'), (3, 'early'), (3, 'idle')):
            w = World(players, late_box=True); sc, report, failures = scenario(w, players, story=story)
            self.assertEqual(play(sc), (None, None), story); self.assertEqual(failures, [])
            self.assertTrue(all(g.order10 == 'Success' and g.order20 for g in w.games if g.up))
            for g in w.games:   # no confirm too many: one hand-in each, and the last case for all but the last player
                self.assertLessEqual(g.confirms, 2)

    def test_three_players_split_two_one_one_and_all_finish(self):
        w = World(3); sc, report, failures = scenario(w, 3)
        self.assertEqual(play(sc), (None, None)); self.assertEqual(failures, [])
        self.assertTrue(all(g.order10 == 'Success' and g.mask == 4 and g.order20 for g in w.games))

    def test_no_hold_yet_skips_the_stage_and_splits_by_hand(self):
        w = World(feature=False); sc, report, failures = scenario(w, hold_wait=5)
        stage, error = play(sc)
        self.assertEqual(sc.report['values']['holds']['mode'], 'emulated')
        self.assertEqual(w.skips, ['holds'])
        self.assertEqual(sorted((c[0], c[1][2]) for c in w.log if c[1][:2] == ('puppet.cargo', 'unitlose')),
                         [(0, 102), (0, 103), (1, 100), (1, 101)])
        # without the feature nothing arrives: the partial stage says so (no case of the handed units in the other game)
        self.assertEqual(stage, 'complete')   # the partial stage fails by its check, the run goes on to where it cannot
        self.assertIn('arrival_cases_s1_after_s0', failures)
        self.assertEqual((stage, error), ('complete', 'all_cases_at_the_terminal_s1'))

    def test_a_half_made_hold_fails_the_stage(self):
        w = World(); sc, report, failures = scenario(w)
        sc.see()
        w.games[0].cargo.pop(2); w.games[0].cargo.pop(3)   # s0 converged by itself, s1 never lets go of his copies of 0 and 1
        w.feature = False
        self.assertEqual(play_from(sc, 'holds'), ('holds', 'holds_split'))
        self.assertIn('holds_split', failures)

    def test_order_completed_early_fails_the_partial_stage(self):
        w = World(early=True); sc, report, failures = scenario(w)
        stage, error = play(sc)
        self.assertEqual(stage, 'partial')
        self.assertTrue(any(f.startswith('order_still_progress') for f in failures), failures)

    def test_a_confirm_without_the_partial_choice_is_never_pressed(self):
        w = World(broken_partial=True); sc, report, failures = scenario(w)
        stage, error = play(sc)
        self.assertEqual((stage, error), ('partial', 'partial_chosen_partial_s0'))
        self.assertEqual([g.confirms for g in w.games], [0, 0])

    def test_a_porter_with_too_many_cases_is_never_confirmed(self):
        w = World(); sc, report, failures = scenario(w)
        sc.see(); sc.holds()
        w.games[0].cargo[2] = 2   # s0 carries a case that is not his half
        stage, error = play_from(sc, 'partial')
        self.assertEqual((stage, error), ('partial', 'ready_to_confirm_partial_s0'))
        self.assertEqual(w.games[0].confirms, 0)

    def test_a_build_that_makes_nothing_at_the_goal_fails(self):
        w = World(nothing=True); sc, report, failures = scenario(w)
        self.assertEqual(play(sc), ('complete', 'all_cases_at_the_terminal_s1'))   # the friend's cases never arrive: the last player cannot finish
        self.assertIn('arrival_cases_s1_after_s0', failures)
        self.assertEqual([g.confirms for g in w.games], [1, 0])

    def test_mutants_of_the_arrival_fail(self):
        for mutant, names in (('writes_rows', ('arrival_rows_s1_after_s0', 'handed_units_not_delivered_s1_after_s0')),   # the old design: rows written
                              ('far_case', ('arrival_cases_s1_after_s0',)),                                             # a case made away from the goal
                              ('two_copies', ('arrival_cases_s1_after_s0',)),                                           # two records of one unit
                              ('take_away', ('arrival_cases_s1_after_s0',)),                                            # a carried case taken away
                              ('over_deliver', ('arrival_rows_s1_after_s0',))):
            w = World(**{mutant: True}); sc, report, failures = scenario(w)
            play(sc)
            for name in names:
                self.assertIn(name, failures, mutant)
        w = World(by_request=True); sc, report, failures = scenario(w)
        self.assertEqual(play(sc)[0], 'partial')   # an order completed for another player

    def test_the_last_player_picks_nothing_up_and_the_cases_arrive_one_per_step(self):
        w = World(); sc, report, failures = scenario(w)
        self.assertEqual(play(sc), (None, None)); self.assertEqual(failures, [])
        self.assertEqual(w.e_presses, 0)                                     # nothing was picked up anywhere
        v = sc.report['values']
        self.assertEqual(v['last']['s0']['judged'], 'open [2, 3], carried [], lying [2, 3]')
        self.assertEqual(v['complete']['arrivals_s1'], dict(missing=[], lying=[0, 1], carried=[2, 3]))
        self.assertIn('STORYCASES unit 0 of order 10 handed in by another player', w.lines[1])
        # the cases lie within 1.4 m of the goal

    def test_a_porter_that_carries_a_unit_before_the_last_hand_in_is_refused(self):
        w = World(); sc, report, failures = scenario(w)
        play_until(sc, 'last')
        w.games[0].cargo[2] = 2
        self.assertEqual(play_from(sc, 'last'), ('last', 'nothing_carried_before_last_s0'))
        self.assertEqual(w.games[0].confirms, 1)

    def test_a_stuck_cutscene_times_out_and_fails_the_complete_stage(self):
        w = World(stuck=True); sc, report, failures = scenario(w, stuck_s=20)
        stage, error = play(sc)
        self.assertEqual((stage, error), ('complete', 'cutscenes_skipped_s1'))
        self.assertEqual(sc.report['values']['complete']['cutscenes_s1']['kind'], 'stuck')

    def test_a_crash_or_an_error_line_fails_the_clean_stage(self):
        w = World(); sc, report, failures = scenario(w)
        self.assertEqual(play(sc), (None, None))
        w.faults = False
        sc.clean(); self.assertIn('no_crash_records', failures)
        w.faults = True; failures.clear()
        w.lines[1] = 'GROUPORDER exception in claim\n'
        sc.clean(); self.assertEqual(failures, ['no_error_lines'])


class Stories(unittest.TestCase):
    """--scenario early and idle (three players, ep1 autosave1): the decisions, the options and the whole scenario on the fake."""
    OPEN3 = dict(units=[(0, 0), (1, 0), (2, 0), (3, 2)], orders=PROGRESS)

    def test_the_early_confirm_is_judged_by_its_own_decision(self):
        mine = snap(cargo=[(3, 2)])
        d = H.decide_pre_early(mine, [3]); self.assertTrue(d['ok'], d)
        self.assertFalse(H.decide_pre_complete(mine, [3])['ok'])                          # the own-rows check would refuse exactly this hand-in
        self.assertFalse(H.decide_pre_early(snap(cargo=[(2, 2), (3, 2)]), [3])['ok'])     # carries more than his own
        self.assertFalse(H.decide_pre_early(snap(cargo=[]), [3])['ok'])                   # carries nothing
        self.assertFalse(H.decide_pre_early(snap(cargo=[(3, 1)]), [3])['ok'])             # on the ground
        self.assertFalse(H.decide_pre_early(snap(cargo=[(3, 2)], units=[(0, 2), (1, 2), (2, 2), (3, 0)]), [3])['ok'])   # nothing else open: a plain complete
        self.assertFalse(H.decide_pre_early(snap(cargo=[(3, 2)], units=[(0, 0), (1, 0), (2, 0), (3, 2)]), [3])['ok'])   # his unit is no open row
        self.assertFalse(H.decide_pre_early(snap(cargo=[(3, 2)], orders=DONE), [3])['ok'])
        self.assertFalse(H.decide_pre_early(H.parse_snapshot(text(**dict(START, readable=False))), [3])['ok'])

    def test_rows_cases_waiting_and_case_back_decisions(self):
        s0 = snap(cargo=[(0, 2), (1, 2)], **self.OPEN3)
        d = H.decide_rows(s0, [3], [0, 1]); self.assertEqual((d['rows'], d['cases'], d['progress']), (True, True, True))
        self.assertFalse(H.decide_rows(snap(cargo=[(0, 2)], **self.OPEN3), [3], [0, 1])['cases'])                  # a unit taken away
        self.assertFalse(H.decide_rows(snap(cargo=[(0, 2), (1, 2), (2, 1)], **self.OPEN3), [3], [0, 1])['cases'])  # a case nobody needs
        self.assertFalse(H.decide_rows(snap(cargo=[(0, 2), (1, 2)], units=[(0, 0), (1, 0), (2, 2), (3, 2)], orders=PROGRESS), [3], [0, 1])['rows'])   # one row more
        self.assertFalse(H.decide_rows(snap(cargo=[(0, 2), (1, 2)], units=[(0, 0), (1, 0), (2, 0), (3, 0)], orders=PROGRESS), [3], [0, 1])['rows'])   # one less
        self.assertFalse(H.decide_rows(snap(cargo=[(0, 2), (1, 2)], units=self.OPEN3['units'], orders=DONE), [3], [0, 1])['progress'])
        # the terminal's stored record of a delivered unit (at 0,0,0) is no case
        stored = H.parse_snapshot(text(orders=PROGRESS, units=[(0, 0), (1, 0), (2, 0), (3, 2)]).replace('unit 3 at 10.5,20.5,30.0', 'unit 3 at 0,0,0'))
        self.assertEqual(H.case_units(stored), [])
        wait = dict(units=[(0, 2), (1, 2), (2, 2), (3, 0)], orders=PROGRESS)
        self.assertTrue(H.decide_waiting(snap(cargo=[], **wait), 3, [0, 1, 2])['ok'])
        for live in (1, 2):   # a case of the unit in any record while another player holds it
            self.assertFalse(H.decide_waiting(snap(cargo=[(3, live)], **wait), 3, [0, 1, 2])['ok'])
        self.assertFalse(H.decide_waiting(snap(cargo=[], units=[(0, 2), (1, 2), (2, 0), (3, 0)], orders=PROGRESS), 3, [0, 1, 2])['ok'])
        self.assertFalse(H.decide_waiting(snap(cargo=[], units=wait['units'], orders=DONE), 3, [0, 1, 2])['ok'])
        self.assertFalse(H.decide_case_back(snap(cargo=[], **wait), 3, [0, 1, 2])['ok'])
        for live in (1, 2):
            self.assertTrue(H.decide_case_back(snap(cargo=[(3, live)], **wait), 3, [0, 1, 2])['ok'])
        self.assertFalse(H.decide_case_back(snap(cargo=[(2, 1)], **wait), 3, [0, 1, 2])['ok'])                    # a case of another unit

    def test_options_settings_and_plan(self):
        self.assertEqual(H.take_scenario(['x', '--scenario', 'early'], {}), ('early', ['x']))
        self.assertEqual(H.take_scenario(['--scenario=idle'], {}), ('idle', []))
        self.assertEqual(H.take_scenario([], {'STORYCASES_SCENARIO': 'idle'})[0], 'idle')
        self.assertEqual(H.take_scenario([], {})[0], 'split')
        for bad in (['--scenario', 'late'], ['--scenario']):
            with self.assertRaises(ValueError): H.take_scenario(bad, {})
        for story in ('early', 'idle'):
            with self.assertRaises(ValueError): H.settings({}, 3, 'scattered', story)
            with self.assertRaises(ValueError): H.settings({}, 2, 'scattered', story)
            self.assertEqual(H.settings({}, 2, 'autosave1', story)['scenario'], story)
        S = H.settings({}, 3, 'autosave1', 'idle')
        self.assertEqual((S['idle_s'], S['leave_s']), (40.0, 200.0))
        S = H.settings({'STORYCASES_IDLE_S': '60', 'STORYCASES_LEAVE_S': '300'}, 3, 'autosave1', 'idle')
        self.assertEqual((S['idle_s'], S['leave_s']), (60.0, 300.0))
        with self.assertRaises(ValueError): H.settings({'STORYCASES_LEAVE_S': '1'}, 3, 'autosave1', 'idle')
        plan = json.loads(run('x', '--players', '3', '--scenario', 'early', '--dry').stdout)
        self.assertEqual((plan['stages'], plan['story_scenario'], plan['split']), (list(H.SCENARIO_STAGES['early']), 'early', {'s0': [0, 1], 's1': [2], 's2': [3]}))
        plan = json.loads(run('x', '--dry', '--players', '3', STORYCASES_SCENARIO='idle').stdout)
        self.assertEqual((plan['stages'], plan['baseline']), (list(H.SCENARIO_STAGES['idle']), 'ep1 --only autosave1'))
        self.assertNotIn('story_scenario', json.loads(run('x', '--dry').stdout))   # the default plan is as before
        self.assertEqual(json.loads(run('x', '--dry').stdout)['stages'], list(H.STAGES))
        self.assertEqual(run('x', '--scenario', 'early', '--dry').returncode, 0)    # two players are allowed now
        self.assertEqual(run('x', '--scenario', 'early', '--baseline', 'scattered', '--dry').returncode, 1)
        for story in ('early', 'idle'):
            plan = json.loads(run('x', '--scenario', story, '--dry').stdout)
            self.assertEqual((plan['players'], plan['stages'], plan['split']), (2, list(H.SCENARIO_STAGES_2[story]), {'s0': [0, 1], 's1': [2, 3]} if story == 'early' else {'s0': [0, 1, 2], 's1': [3]}))
            self.assertEqual(json.loads(run('x', '--scenario', story, '--players', '3', '--dry').stdout)['stages'], list(H.SCENARIO_STAGES[story]))
        self.assertEqual(run('x', '--scenario', 'nope', '--dry').returncode, 1)

    def test_early_passes_on_a_fake_that_follows_the_rules(self):
        w = World(3); sc, report, failures = scenario(w, 3, story='early')
        self.assertEqual(play(sc), (None, None)); self.assertEqual(failures, [])
        g0, g1, g2 = w.games
        self.assertEqual([g.confirms for g in w.games], [1, 2, 1])   # s0 complete; s1 the partial and its last case; s2 first, alone
        self.assertTrue(all(g.order10 == 'Success' and g.mask == 4 and g.order20 for g in w.games))
        v = sc.report['values']
        # after s2's early hand-in: no row of s0 or s1 written, nothing taken away, a case of 3 lies at their destination
        rows = {f's{s}': v['early'][f'arrival_s{s}_early_rows'] for s in (0, 1)}
        self.assertTrue(all(rows[k]['rows'] and rows[k]['cases'] for k in rows), rows)
        self.assertIn('delivered [] (expected [])', rows['s0']['why']); self.assertIn('lying at the goal [3]', rows['s0']['why'])
        self.assertIn('carried [0, 1]', rows['s0']['why']); self.assertIn('carried [2]', rows['s1']['why'])
        part = v['early_partial']['arrival_s0_early_partial_rows']   # s1's partial of 2 (and the lying 3): arrives at s0 beside the 3
        self.assertIn('carried [0, 1]', part['why']); self.assertIn('lying at the goal [2, 3]', part['why']); self.assertIn('delivered [] ', part['why'])
        self.assertIn('lying at the goal []', v['early_partial']['own_early_partial_rows']['why'])   # s1 took the arrived 3 along with its 2
        self.assertIn('before_confirm_early_s2', v['early'])
        self.assertIn('open [0, 1, 2, 3], carries exactly [3]', v['early']['before_confirm_early_s2']['judged'])
        self.assertEqual(v['early_last']['unit_left_s1'], [])   # s1 carries nothing and picks nothing up
        self.assertEqual(v['early_last']['s1']['judged'], 'open [0, 1], carried [], lying [0, 1]')   # its friends' cases lie at its terminal
        self.assertEqual(w.e_presses, 0)
        self.assertEqual(w.skips, [])

    def test_idle_passes_and_the_holder_s_end_is_expected(self):
        w = World(3); sc, report, failures = scenario(w, 3, story='idle')
        self.assertEqual(play(sc), (None, None)); self.assertEqual(failures, [])
        self.assertEqual([g.up for g in w.games], [True, True, False])
        self.assertTrue(all(g.order10 == 'Success' and g.mask == 4 and g.order20 for g in w.games[:2]))
        self.assertFalse(w.games[2].order20)   # the holder never finished
        v = sc.report['values']
        self.assertGreaterEqual(v['idle']['looks'], 5); self.assertGreaterEqual(v['idle']['seconds'], 40)
        self.assertIn('no case of it', v['idle']['look_s0'])
        self.assertTrue(report['waiting_logged_s0'] and report['waiting_logged_s1'] and report['holder_still_carries_s2'])
        self.assertGreaterEqual(v['leave']['seconds_to_cases'], 135)   # lease 120 s and the 15 s take-over wait
        self.assertLessEqual(v['leave']['seconds_to_cases'], 200)
        self.assertEqual(v['clean']['expected_stops'], ['s2'])
        self.assertTrue(report['alive'] and report['stopped_games_gone'] and report['no_crash_records'])

    def test_idle_waits_exactly_as_long_as_it_says(self):
        w = World(3); sc, report, failures = scenario(w, 3, story='idle', idle_s=100)
        self.assertEqual(play_until(sc, 'leave'), (None, None))
        self.assertGreaterEqual(sc.report['values']['idle']['seconds'], 100)

    def test_early_mutants_fail(self):
        for mutant, error in (('take_away', 'arrival_cases_s0_early_rows'), ('over_deliver', 'arrival_rows_s0_early_rows'), ('by_request', 'order_still_progress_s0_early_rows')):
            w = World(3, **{mutant: True}); sc, report, failures = scenario(w, 3, story='early')
            self.assertEqual(play(sc), ('early', error), mutant)
            self.assertIn(error, failures)

    def test_an_early_confirm_with_more_than_its_own_is_never_pressed(self):
        w = World(3); sc, report, failures = scenario(w, 3, story='early')
        sc.see(); sc.holds()
        w.games[2].cargo[0] = 2   # s2 carries a case that is not his
        self.assertEqual(play_from(sc, 'early'), ('early', 'ready_to_confirm_early_s2'))
        self.assertEqual(w.games[2].confirms, 0)

    def test_idle_mutants_fail(self):
        for mutant, stage, error in (('eager', 'idle', 'waiting_no_case_s0'),          # a case appears while the holder is there
                                     ('recover', 'leave', 'case_back_s0'),              # no case after the holder's end
                                     ('by_request', 'partial', 'order_still_progress_s1_after_s0'),   # an order completed for another player
                                     ('take_away', 'partial', 'ready_to_confirm_partial_s1'),         # a carrier loses his case
                                     ('over_deliver', 'partial', 'ready_to_confirm_partial_s1')):     # more rows than handed in
            w = World(3, recover=False) if mutant == 'recover' else World(3, **{mutant: True})
            sc, report, failures = scenario(w, 3, story='idle')
            self.assertEqual(play(sc), (stage, error), mutant)

    def test_a_game_that_never_stops_fails_the_leave_stage_and_a_dead_other_fails_clean(self):
        w = World(3); sc, report, failures = scenario(w, 3, story='idle', leave_s=30)
        w.stop = lambda slot, t: True   # the stop reports success but the game goes on holding the case
        self.assertEqual(play(sc), ('leave', 'case_back_s0'))
        w = World(3); sc, report, failures = scenario(w, 3, story='idle')
        self.assertEqual(play(sc), (None, None))
        w.games[0].up = False
        sc.clean(); self.assertIn('alive', failures)


class PairStories(unittest.TestCase):
    """--scenario early|idle with --players 2: s1 loses its case of 2 first, then plays the part s2 plays with three."""
    def test_early_pair_passes_with_the_rows_worked_out(self):
        w = World(2); sc, report, failures = scenario(w, 2, story='early')
        self.assertEqual(play(sc), (None, None)); self.assertEqual(failures, [])
        g0, g1 = w.games
        self.assertEqual([g.confirms for g in w.games], [1, 1])   # s1 completes first alone; s0 completes with the rest
        self.assertTrue(all(g.order10 == 'Success' and g.mask == 4 and g.order20 for g in w.games))
        v = sc.report['values']
        self.assertIn('cases [0, 1, 2]', v['release']['s0']['why']); self.assertIn('carried [0, 1]', v['release']['s0']['why'])
        self.assertEqual(v['release']['s1']['carried'], [3])
        self.assertIn('open [0, 1, 2, 3], carries exactly [3]', v['early']['before_confirm_early_s1']['judged'])
        rows = v['early']['arrival_s0_early_rows']
        self.assertTrue(rows['rows'] and rows['cases'] and rows['progress'], rows)
        self.assertIn('delivered [] (expected [])', rows['why']); self.assertIn('carried [0, 1]', rows['why'])
        self.assertIn('lying at the goal [3]', rows['why']); self.assertIn('cases [0, 1, 2, 3]', rows['why'])   # the regained 2 stays an open row's case
        self.assertTrue(any('unit key' in l and 'unit 3' in l and 'state 2' in l for l in v['early']['rows_after_confirm_early_s1']))
        self.assertTrue(sc.report['values']['early_last']['pickup_try_0_s0'])   # the regained 2 was picked up
        self.assertEqual(w.skips, [])

    def test_early_pair_the_terminal_also_takes_the_remade_case_lying_beside_it(self):
        w = World(2, takes_ground=True); sc, report, failures = scenario(w, 2, story='early')   # live s14e
        self.assertEqual(play(sc), (None, None)); self.assertEqual(failures, [])
        v = sc.report['values']
        self.assertEqual(v['early']['handed_by_s1'], [2, 3])
        self.assertIn('lying at the goal [3]', v['early']['arrival_s0_early_rows']['why'])   # s0's regained 2 is a record: no second case of it arrives
        w = World(2, takes_ground=True, over_deliver=True); sc, report, failures = scenario(w, 2, story='early')
        self.assertEqual(play(sc)[0], 'early')   # more than s1 handed in still fails

    def test_early_pair_confirm_is_never_pressed_with_the_lost_case_still_carried(self):
        w = World(2); sc, report, failures = scenario(w, 2, story='early')
        sc.see(); sc.holds()
        w.games[1].command = lambda words: None   # unitlose does nothing: s1 carries 2 and 3
        self.assertEqual(play_from(sc, 'release'), ('release', 'holder_carries_only_3_s1'))
        self.assertEqual(w.games[1].confirms, 0)

    def test_early_pair_mutants_fail(self):
        for mutant, error in (('take_away', 'arrival_cases_s0_early_rows'), ('over_deliver', 'arrival_rows_s0_early_rows'), ('by_request', 'order_still_progress_s0_early_rows')):
            w = World(2, **{mutant: True}); sc, report, failures = scenario(w, 2, story='early')
            self.assertEqual(play(sc), ('early', error), mutant)

    def test_early_pair_no_regained_case_fails_the_release(self):
        w = World(2, remake=False); sc, report, failures = scenario(w, 2, story='early')
        self.assertEqual(play(sc), ('release', 'released_case_regained_s0'))

    def test_idle_pair_passes_with_one_open_unit_held_by_the_other(self):
        w = World(2); sc, report, failures = scenario(w, 2, story='idle')
        self.assertEqual(play(sc), (None, None)); self.assertEqual(failures, [])
        self.assertEqual([g.up for g in w.games], [True, False])
        g0, g1 = w.games
        self.assertTrue(g0.order10 == 'Success' and g0.mask == 4 and g0.order20); self.assertFalse(g1.order20)
        v = sc.report['values']
        self.assertEqual(sc.split, {0: (0, 1, 2), 1: (3,)})
        self.assertIn('no case of it', v['idle']['look_s0']); self.assertGreaterEqual(v['idle']['seconds'], 40)
        self.assertEqual(g0.rows, {u: 2 for u in range(4)})
        self.assertTrue(report['waiting_logged_s0'] and report['holder_still_carries_s1'])
        self.assertGreaterEqual(v['leave']['seconds_to_cases'], 135); self.assertLessEqual(v['leave']['seconds_to_cases'], 200)
        self.assertEqual(v['clean']['expected_stops'], ['s1'])
        self.assertIn('delivered [0, 1, 2] (expected [0, 1, 2])', sc.report['values']['partial']['own_after_s0']['why'])
        self.assertEqual(w.e_presses, 1)   # only the unit whose holder left is picked up (live 1 in the world)

    def test_idle_pair_mutants_fail(self):
        for mutant, stage, error in (('eager', 'idle', 'waiting_no_case_s0'), ('recover', 'leave', 'case_back_s0'),
                                     ('take_away', 'leave', 'case_back_s0'),   # the holder lost its case: nobody has it, nobody remakes it
                                     ('by_request', 'partial', 'order_still_progress_s1_after_s0')):
            w = World(2, recover=False) if mutant == 'recover' else World(2, **{mutant: True})
            sc, report, failures = scenario(w, 2, story='idle')
            self.assertEqual(play(sc), (stage, error), mutant)
        for mutant, name in (('over_deliver', 'arrival_rows_s1_after_s0'),):   # recorded failures
            w = World(2, **{mutant: True}); sc, report, failures = scenario(w, 2, story='idle')
            play(sc); self.assertIn(name, failures, mutant)

    def test_a_case_that_cannot_be_picked_up_fails_the_last_stage(self):
        w = World(2); sc, report, failures = scenario(w, 2, story='idle')
        stage, _ = play_until(sc, 'last')
        self.assertIsNone(stage)
        w.games[0].at[3] = (400.0, 400.0, 0.0)   # the returned case lies where the porter is not placed
        orig = w.games[0].command
        w.games[0].command = lambda words: None if words[:2] == ('puppet.ride', 'place') and words[2] != '-128.13' else orig(words)
        self.assertEqual(play_from(sc, 'last'), ('last', 'last_case_picked_up_s0'))

    def test_late_tutorial_box_and_the_stopped_game_in_the_ending(self):
        for story in ('early', 'idle'):
            w = World(2, late_box=True); sc, report, failures = scenario(w, 2, story=story)
            self.assertEqual(play(sc), (None, None), story); self.assertEqual(failures, [])


def play_until(sc, stop):
    for name, stage in sc.stages():
        if name == stop: return None, None
        try: stage()
        except RuntimeError as error: return name, str(error)
    return None, None


def play_from(sc, start):
    names = [n for n, _ in sc.stages()]
    for name, stage in sc.stages()[names.index(start):]:
        try: stage()
        except RuntimeError as error: return name, str(error)
    return None, None


ORDER5 = H5.ORDER_TABLE[5]
CANDIDATES = H5.stance_candidates(ORDER5['goal'])
FOUND_AT = 12   # the fake terminal opens from this one of the stances the search tries


def world5(players=2, at=FOUND_AT, stream_s=6.0, **kw):
    c = tuple(float(x) for x in CANDIDATES[at])
    return World(players, order=5, stance=c[:3], stream_s=stream_s, **kw)


def text5(orders=(), cargo=(), units=(), **kw):
    return H5.parse_snapshot(text(orders=orders, cargo=cargo, units=units, mission=0x3c, **kw))


P5 = [(0x3c, 'Progress', 0, True), (0x46, 'Available', 0, False)]
DONE5 = [(0x3c, 'Available', 4, False), (0x46, 'Available', 0, False)]   # as seen live for order 4: `state Available mask 4`
START5 = dict(orders=P5, cargo=[(u, 2) for u in range(6)], units=[(u, 0) for u in range(6)])


class Order5(unittest.TestCase):
    """--order 5 (mission id 60, six cases, destination terminal stance searched, completion judged by the order's own row)."""
    def test_nobody_finishes_order_5_early_alone(self):
        for players in (2, 3):
            with self.assertRaises(ValueError): H5.settings({}, players, 'autosave1', 'early')
        H.settings({}, 3, 'autosave1', 'early')   # order 1 keeps it

    def test_the_table_and_the_selection(self):
        self.assertEqual((H5.ORDER_NO, H5.ORDER, H5.NEXT, H5.UNITS, H5.COMPLETION), (5, 60, 70, (0, 1, 2, 3, 4, 5), 'mask'))
        self.assertEqual((H.ORDER_NO, H.ORDER, H.NEXT, H.UNITS, H.COMPLETION), (1, 10, 20, (0, 1, 2, 3), 'next'))   # the default is untouched
        self.assertEqual(H5.baseline_args('autosave1'), ('story-11-order5-taken',))
        self.assertEqual(H.baseline_args('autosave1'), ('ep1', '--only', 'autosave1'))
        self.assertEqual(H.baseline_args('scattered'), ('ep1', '--only', 'quicksave1'))
        self.assertIsNone(H5.STANCE); self.assertEqual(H.STANCE, ('-128.13', '-330.06', '131.2', '266'))
        self.assertEqual(H5.take_order(['x', '--order', '5'], {}), (5, ['x']))
        self.assertEqual(H5.take_order(['--order=1'], {'STORYCASES_ORDER': '5'}), (1, []))
        self.assertEqual(H5.take_order([], {'STORYCASES_ORDER': '5'}), (5, []))
        self.assertEqual(H5.take_order([], {})[0], 1)
        for bad in (['--order', '7'], ['--order'], ['--order=x'], ['--order', '10']):
            with self.assertRaises(ValueError): H5.take_order(bad, {})
        with self.assertRaises(ValueError): H5.use_order(2)

    def test_splits_of_six_cases(self):
        self.assertEqual(H5.split_units(2), {0: (0, 1, 2), 1: (3, 4, 5)})
        self.assertEqual(H5.split_units(3), {0: (0, 1), 1: (2, 3), 2: (4, 5)})
        for players in (2, 3):
            self.assertEqual(sorted(u for us in H5.split_units(players).values() for u in us), [0, 1, 2, 3, 4, 5], players)
        self.assertEqual(H.split_units(2), {0: (0, 1), 1: (2, 3)})   # order 1's splits are as before
        self.assertEqual(H.split_units(3, 'autosave1', 'early'), {0: (0, 1), 1: (2,), 2: (3,)})
        self.assertEqual(H.split_units(2, 'autosave1', 'idle'), {0: (0, 1, 2), 1: (3,)})

    def test_settings_and_plan(self):
        with self.assertRaises(ValueError): H5.settings({}, 2, 'scattered', 'split')
        for story in ('early', 'idle'):   # the terminal takes order 5 only whole (Min 6): nobody completes early alone, nobody waits for a last unit
            with self.assertRaises(ValueError): H5.settings({}, 3, 'autosave1', story)
        self.assertEqual(H5.settings({}, 3, 'autosave1', 'split')['order'], 5)
        self.assertEqual(run('x', '--order', '5', '--scenario', 'early', '--dry').returncode, 1)
        self.assertNotIn('order', H.settings({}, 2))   # the default run's settings (written into its report) are as before
        self.assertEqual(H5.scenario_stages('split', 2), ('see', 'stance', 'holds', 'partial', 'complete', 'last', 'clean'))
        self.assertEqual(H.scenario_stages('split', 2), H.STAGES)
        plan = json.loads(run('x', '--order', '5', '--dry').stdout)
        self.assertEqual((plan['baseline'], plan['story_order'], plan['mission'], plan['units'], plan['split']),
                         ('story-11-order5-taken', 5, 60, 6, {'s0': [0, 1, 2], 's1': [3, 4, 5]}))
        self.assertEqual(plan['stages'], ['see', 'stance', 'holds', 'partial', 'complete', 'last', 'clean'])
        self.assertIn('-441.22', plan['stance'])
        plan = json.loads(run('x', '--dry', '--players', '3', STORYCASES_ORDER='5').stdout)
        self.assertEqual(plan['split'], {'s0': [0, 1], 's1': [2, 3], 's2': [4, 5]})
        for key in ('story_order', 'mission', 'units', 'stance'):
            self.assertNotIn(key, json.loads(run('x', '--dry').stdout))
        self.assertEqual(run('x', '--order', '5', '--baseline', 'scattered', '--dry').returncode, 1)
        self.assertEqual(run('x', '--order', '3', '--dry').returncode, 1)

    def test_stance_candidates_are_findterms_both_sides_towards_and_away(self):
        self.assertEqual(len(CANDIDATES), 48); self.assertEqual(len(set(CANDIDATES)), 48)
        gx, gy = float(ORDER5['goal'][0]), float(ORDER5['goal'][1])
        radii = sorted({round(math.hypot(float(x) - gx, float(y) - gy), 1) for x, y, z, h in CANDIDATES})
        self.assertEqual(radii, [1.4, 1.9, 2.2])
        self.assertTrue(all(z == ORDER5['goal'][2] for x, y, z, h in CANDIDATES))
        for (x, y, z, h), (x2, y2, z2, h2) in zip(CANDIDATES[0::2], CANDIDATES[1::2]):   # the same point, facing the goal and away
            self.assertEqual((x, y), (x2, y2)); self.assertEqual((int(h2) - int(h)) % 360, 180)
            want = math.degrees(math.atan2(gx - float(x), gy - float(y))) % 360
            self.assertLess(min(abs(int(h) - want), 360 - abs(int(h) - want)), 1.0)
        xs = {float(c[0]) > gx for c in CANDIDATES}; ys = {float(c[1]) > gy for c in CANDIDATES}
        self.assertEqual((xs, ys), ({True, False}, {True, False}))   # all sides of the goal
        self.assertEqual(H5.off_stance(('1.0', '2.0', '3.0', '9')), ('1.00', '6.50', '3.00', '0'))
        # findterm's own example: the stance that opened order 5's first terminal was 0.99, 0.99 from its goal, facing 225
        near = H5.stance_candidates(('304.45', '1157.09', '162.2'))
        self.assertIn(('305.44', '1158.08', '162.20', '225'), near)

    def test_readers_and_decisions_on_order_5_text(self):
        s = text5(**START5)
        self.assertTrue(s['ok']); self.assertEqual(sorted(s['units'][60]), [0, 1, 2, 3, 4, 5]); self.assertEqual(sorted(s['orders']), [60, 70])
        self.assertTrue(H5.decide_ready(s)['ok'])
        self.assertFalse(H5.decide_ready(text5(**dict(START5, cargo=[(u, 2) for u in range(5)])))['ok'])
        self.assertFalse(H5.decide_ready(text5(**dict(START5, units=[(u, 0) for u in range(4)])))['ok'])   # order 1's four rows are not enough
        self.assertEqual(H5.raw_rows(text(mission=0x3c, **START5))[:2], H5.raw_rows(text(mission=0x3c, **START5))[:2])
        self.assertEqual(len(H5.raw_rows(text(mission=0x3c, **START5))), 6 + 6 + 2)   # six unit rows, six cargo records, both order rows
        self.assertEqual(H.raw_rows(text(mission=0x3c, **START5)), [])   # order 1's reader does not pick up order 5's rows
        mine = text5(**dict(START5, cargo=[(3, 2), (4, 2), (5, 2)], units=[(0, 2), (1, 2), (2, 2), (3, 0), (4, 0), (5, 0)]))
        self.assertTrue(H5.decide_pre_complete(mine, [3, 4, 5])['ok'])
        self.assertTrue(H5.decide_pre_partial(text5(**dict(START5, cargo=[(0, 2), (1, 2), (2, 2)])), [0, 1, 2], [])['ok'])
        self.assertFalse(H5.decide_pre_partial(text5(**dict(START5, cargo=[(0, 2), (1, 2)])), [0, 1, 2], [])['ok'])
        self.assertTrue(H5.still_progress(s))

    def test_completion_is_judged_by_the_orders_own_row_not_by_the_next_order(self):
        closed = [(u, 2) for u in range(6)]
        d = H5.decide_completed(text5(orders=DONE5, cargo=[], units=closed)); self.assertTrue(d['ok'], d)
        # the next order is Available already: it says nothing. Under way, it does not finish this one
        self.assertFalse(H5.decide_completed(text5(orders=[(0x3c, 'Progress', 0, True), (0x46, 'Progress', 0, True)], cargo=[], units=closed))['ok'])
        self.assertFalse(H5.decide_completed(text5(orders=P5, cargo=[], units=closed))['ok'])                                # no result 4
        early = text5(orders=DONE5, cargo=[], units=[(0, 0), (1, 0), (2, 0), (3, 0), (4, 2), (5, 2)])   # an early Complete Order: its own rows closed, others open
        self.assertFalse(H5.decide_completed(early)['ok']); self.assertTrue(H5.decide_completed(early, [4, 5])['ok'])
        self.assertFalse(H5.decide_completed(early, [3, 4, 5])['ok'])                                        # a row it should have closed is open
        self.assertFalse(H5.decide_completed(text5(orders=DONE5, cargo=[(5, 2)], units=closed[:5] + [(5, 0)]))['ok'])         # result 4 but a row still open
        self.assertFalse(H5.decide_completed(text5(orders=[(0x3c, 'Progress', 0, True), (0x46, 'Available', 0, False)], units=closed))['ok'])
        self.assertFalse(H5.decide_completed(H5.parse_snapshot(text(orders=DONE5, units=closed, mission=0x3c, readable=False)))['ok'])
        # still true for order 1: the next order under way is the sign there, a mask alone with the next order not started is not
        self.assertFalse(H.decide_completed(snap(orders=[(0xa, 'Success', 4, False), (0x14, 'Available', 0, False)]))['ok'])
        self.assertFalse(H5.still_progress(text5(orders=DONE5, units=closed)))

    def run5(self, w, players=2, story='split', **kw):
        sc, report, failures = scenario(w, players, story=story, **kw)
        return sc, report, failures, play(sc)

    def test_two_players_split_three_and_three_and_finish(self):
        w = world5(); sc, report, failures, result = self.run5(w)
        self.assertEqual(result, (None, None)); self.assertEqual(failures, []); self.assertEqual(w.bad_commands, []); self.assertEqual(w.skips, [])
        v = report['values']
        self.assertEqual(v['stance']['found'], list(CANDIDATES[FOUND_AT])); self.assertEqual(len(v['stance']['tried']), FOUND_AT + 1)
        self.assertEqual(v['holds']['mode'], 'feature')
        g0, g1 = w.games
        self.assertEqual([g.confirms for g in w.games], [2, 1])   # s0: the partial of 0,1,2 and its last case; s1: Complete Order with 3,4,5
        self.assertEqual((g0.order10, g0.mask, g1.order10, g1.mask), ('Success', 4) * 2)
        self.assertEqual((g0.rows, g1.rows), ({u: 2 for u in range(6)},) * 2)
        self.assertEqual(v['last']['s0']['judged'], 'open [3, 4, 5], carried [], lying [3, 4, 5]')   # s1's six cases' half lies at s0's terminal: nothing picked up
        self.assertIn('result 4 on order 60', v['complete']['completed_s1']['judged'])
        # every terminal was opened from the found stance, every command named mission 60
        places = [c[1][2:6] for c in w.log if c[1][:2] == ('puppet.ride', 'place') and c[0] == 1 and c[1][2:5] == tuple(CANDIDATES[FOUND_AT][:3])]
        self.assertTrue(places)
        self.assertEqual(sorted((c[0], c[1][2]) for c in w.log if c[1][:2] == ('puppet.cargo', 'storyhold')), [(0, 600), (0, 601), (0, 602), (1, 603), (1, 604), (1, 605)])   # mission 60 * 10 + unit

    def test_the_stage_finds_the_stance_before_anything_else_and_the_porters_stay_put_in_see(self):
        w = world5(); sc, report, failures = scenario(w)
        sc.see()
        self.assertEqual([c for c in w.log if c[1][:2] == ('puppet.ride', 'place')], [])   # the stance is not known yet: nobody is placed at a guess
        self.assertEqual(sc.known_stance(), None)
        sc.stance()
        self.assertEqual(sc.known_stance(), tuple(CANDIDATES[FOUND_AT])); self.assertEqual(sc.off_stance(), H5.off_stance(CANDIDATES[FOUND_AT]))
        first = next(c for c in w.log if c[1][:2] == ('puppet.ride', 'place'))
        self.assertEqual((first[0], first[1][2:]), (0, CANDIDATES[0]))   # s0 searches, from the first candidate
        self.assertTrue(report['stance_found']); self.assertEqual(w.games[0].mode, 'world')   # and left the list again
        self.assertEqual(report and sc.report['values']['stance']['tried'][-1]['opened'], True)
        self.assertEqual([t['opened'] for t in sc.report['values']['stance']['tried']][:-1], [False] * FOUND_AT)

    def test_a_stance_that_never_opens_fails_the_stage_and_nothing_is_confirmed(self):
        w = world5(); w.stance = (0.0, 0.0, 0.0)   # none of the 48 opens it
        sc, report, failures, result = self.run5(w)
        self.assertEqual(result, ('stance', 'stance_found'))
        self.assertEqual(len(sc.report['values']['stance']['tried']), 48); self.assertIsNone(sc.report['values']['stance']['found'])
        self.assertEqual([g.confirms for g in w.games], [0, 0]); self.assertIsNone(sc.known_stance())
        self.assertNotIn('holds', sc.report['values'])   # never went on with a guess
        # a stage that needs the stance refuses to run without one (a warm resume without the earlier report)
        sc2, report2, failures2 = scenario(world5())
        sc2.see()
        with self.assertRaises(RuntimeError): sc2.partial()
        self.assertIn('terminal_stance_known', failures2)
        # and takes it from the kept values of an earlier run
        sc3, report3, failures3 = scenario(world5())
        report3['values'] = {'stance': {'found': list(CANDIDATES[FOUND_AT])}}
        self.assertEqual(sc3.known_stance(), tuple(CANDIDATES[FOUND_AT]))

    def test_the_porter_placed_far_away_gets_time_to_load_but_only_the_tables_wait(self):
        for at, stream, ok in ((0, 6.0, True), (0, 7.9, True), (0, 30.0, False), (5, 30.0, True)):
            w = world5(at=at, stream_s=stream); sc, report, failures, result = self.run5(w)
            self.assertEqual(result == (None, None), ok, (at, stream, result))
        self.assertEqual(H5.PLACE_WAIT, 8.0); self.assertEqual(H.PLACE_WAIT, 1.5)

    def test_no_hold_yet_splits_by_hand_with_mission_60_numbers(self):
        w = world5(feature=False); sc, report, failures = scenario(w, hold_wait=5)
        stage, error = play(sc)
        self.assertEqual(sc.report['values']['holds']['mode'], 'emulated'); self.assertEqual(w.skips, ['holds'])
        self.assertEqual(sorted((c[0], int(c[1][2])) for c in w.log if c[1][:2] == ('puppet.cargo', 'unitlose')),
                         [(0, 603), (0, 604), (0, 605), (1, 600), (1, 601), (1, 602)])
        self.assertEqual(w.bad_commands, [])
        self.assertEqual(stage, 'complete')   # nothing is shared without the feature: the partial stage's check fails, the run goes on

    def test_three_players_split_two_two_two_and_all_finish(self):
        w = world5(3); sc, report, failures, result = self.run5(w, 3)
        self.assertEqual(result, (None, None)); self.assertEqual(failures, []); self.assertEqual(w.bad_commands, [])
        self.assertEqual({k: v['verdict']['held'] for k, v in [('holds', report['values']['holds'])]}['holds'], {'s0': [0, 1], 's1': [2, 3], 's2': [4, 5]})
        self.assertTrue(all(g.order10 == 'Success' and g.mask == 4 for g in w.games))
        self.assertEqual([g.confirms for g in w.games], [2, 2, 1])   # s0, s1: a partial and the last case; s2: Complete Order
        p = report['values']['partial']
        self.assertEqual((p['handed_s0'], p['handed_s1']), ([0, 1], [0, 1, 2, 3]))   # s1's terminal also took the arrived 0,1
        self.assertEqual([sorted(g.rows.items()) for g in w.games], [[(u, 2) for u in range(6)]] * 3)   # every game closed its own rows in the end (the finished order then shows none)

    def test_a_partial_for_each_non_final_player_and_a_hand_in_that_is_not_one_is_never_pressed(self):
        w = world5(3); sc, report, failures = scenario(w, 3)
        sc.see(); sc.stance(); sc.holds()
        w.games[1].cargo[5] = 2   # s1 carries a case that is not his share (6 cases: 2,3 are his)
        self.assertEqual(play_from(sc, 'partial'), ('partial', 'ready_to_confirm_partial_s1'))
        self.assertEqual([g.confirms for g in w.games], [1, 0, 0])   # s0's partial was made; s1 was refused before its confirm

    def test_a_partial_of_order_5_needs_no_menu(self):
        w = world5(broken_partial=True); sc, report, failures, result = self.run5(w)   # the popup is never used on an order that must be whole
        self.assertEqual(result, (None, None)); self.assertEqual(failures, [])

    def test_the_next_order_under_way_does_not_complete_it(self):
        w = world5(next_marks_done=True); sc, report, failures, result = self.run5(w)
        self.assertEqual(result, ('complete', 'order_completed_s1'))   # the old judgement (next order under way) would have passed it
        self.assertEqual(w.games[1].order20, True); self.assertEqual(w.games[1].mask, 0)

    def test_order_completed_early_and_nothing_arriving_fail_as_on_order_1(self):
        w = world5(early=True); sc, report, failures, result = self.run5(w)
        self.assertEqual(result[0], 'partial')
        w = world5(nothing=True); sc, report, failures, result = self.run5(w)
        self.assertEqual(result, ('complete', 'all_cases_at_the_terminal_s1'))

    def test_the_last_players_with_nothing_on_the_back_complete_from_the_lying_cases(self):
        w = world5(); sc, report, failures, result = self.run5(w)
        self.assertEqual(result, (None, None)); self.assertEqual(w.e_presses, 0)
        d = H5.decide_pre_complete(text5(orders=P5, cargo=[(u, 1, (-441.5, 264.47, 136.53)) for u in (3, 4, 5)], units=[(u, 2) for u in range(3)] + [(u, 0) for u in (3, 4, 5)]), [])
        self.assertTrue(d['ok'], d)
        d = H5.decide_pre_complete(text5(orders=P5, cargo=[(u, 1, (-441.5, 264.47, 136.53)) for u in (3, 4)], units=[(u, 2) for u in range(3)] + [(u, 0) for u in (3, 4, 5)]), [])
        self.assertFalse(d['ok'])   # 5 is neither carried nor lying
        far = [(3, 1, (-441.5, 270.0, 136.53)), (4, 1), (5, 1)]   # 5.5 m and farther: beyond the 2 m tolerance of order 5's goal
        self.assertEqual(H5.lying_units(text5(orders=P5, cargo=far, units=[(u, 0) for u in range(6)])), [])

    def test_a_porter_far_away_has_no_arrived_case_until_he_is_near(self):
        w = world5(); sc, report, failures, result = self.run5(w)
        self.assertEqual(result, (None, None))
        v = report['values']['partial']
        self.assertIn('nothing arrived yet', v['far_s1_after_s0'])   # the porter stood at the waystation when s0 handed in
        self.assertEqual(v['arrival_s1_after_s0']['cases'], True)
        self.assertIn('lying at the goal [0, 1, 2]', v['arrival_s1_after_s0']['why'])
        self.assertIn('STORYCASES unit 2 of order 60 handed in by another player', w.lines[1])
        w = world5(arrive_far=True); sc, report, failures, result = self.run5(w)
        self.assertEqual(result, ('partial', 'nothing_arrives_far_s1_after_s0'))   # a build that makes the case although the porter is 1.2 km away
        w = world5(); sc, report, failures = scenario(w)
        sc.see(); sc.stance(); sc.holds()
        self.assertTrue(sc.far); self.assertEqual([c for c in w.log if c[0] == 1 and c[1][:2] == ('puppet.ride', 'place')], [])   # s1 was never moved

    def test_three_players_arrivals_for_the_hand_in_of_the_middle_one_too(self):
        w = world5(3); sc, report, failures, result = self.run5(w, 3)
        self.assertEqual(result, (None, None))
        v = report['values']['partial']
        self.assertEqual(v['handed_s1'], [0, 1, 2, 3])   # the terminal also took the arrived 0,1
        self.assertTrue(v['arrival_s2_after_s1']['cases'] and v['arrival_s2_after_s0']['cases'])

class Screens(unittest.TestCase):
    def test_results_screens_are_cleared_and_the_rows_read_before_and_after(self):
        w = World(); sc, report, failures = scenario(w)
        self.assertEqual(play(sc), (None, None)); self.assertEqual(failures, [])
        v = sc.report['values']['partial']
        self.assertTrue(any('unit key' in l and 'unit 0' in l and 'state 2' in l for l in v['rows_after_confirm_partial_s0']))
        self.assertTrue(v['rows_in_gameplay_partial_s0'] and v['rows_final_s0']['s1'])
        self.assertTrue(v['arrival_s1_after_s0']['cases'])
        self.assertIn('kinds', v['screens_s0']); self.assertIn('results', v['screens_s0']['kinds'])
        self.assertIn('rows_in_gameplay_complete_s1', sc.report['values']['complete'])

    def test_results_that_never_clear_fail_the_stage_with_the_rows_kept(self):
        w = World(results_stuck=True); sc, report, failures = scenario(w, stuck_s=20)
        self.assertEqual(play(sc), ('partial', 'screens_cleared_s0'))
        self.assertTrue(sc.report['values']['partial']['rows_after_confirm_partial_s0'])

    def test_the_other_porter_is_moved_off_the_stance_and_the_open_is_retried(self):
        w = World(); sc, report, failures = scenario(w)
        sc.see(); sc.holds()
        w.games[1].pos = STANCE   # the other porter's body stands on the terminal
        self.assertEqual(play_from(sc, 'partial'), (None, None))
        w = World(); sc, report, failures = scenario(w)
        sc.see(); sc.holds()
        w.games[1].pos = STANCE; w.games[1].command = lambda words: None   # he cannot be moved: three tries, then the stage fails
        self.assertEqual(play_from(sc, 'partial'), ('partial', 'terminal_open_partial_s0'))
        self.assertEqual(w.f_presses, 3)
        self.assertEqual(len(sc.report['values']['partial']['terminal_ui_partial_s0']), 3)


class Scattered(unittest.TestCase):
    def rows(self, **kw):
        return snap(cargo=[(0, 2), (1, 2), (2, 1), (3, 1)], **kw)

    def test_the_scattered_start_and_the_pickup_verdict(self):
        self.assertTrue(H.decide_ready_scattered(self.rows())['ok'])
        self.assertFalse(H.decide_ready_scattered(snap())['ok'])
        self.assertFalse(H.decide_ready_scattered(snap(cargo=[(0, 2), (1, 2), (2, 1)]))['ok'])
        s0 = snap(cargo=[(0, 2), (1, 2), (2, 2)]); s1 = snap(cargo=[(0, 2), (1, 2), (3, 2)])
        self.assertTrue(H.decide_scattered({0: s0, 1: s1})['ok'])
        self.assertFalse(H.decide_scattered({0: snap(cargo=[(0, 2), (1, 2), (2, 2), (3, 1)]), 1: s1})['ok'])   # s1's case still in s0's world
        self.assertFalse(H.decide_scattered({0: s0, 1: snap(cargo=[(0, 2), (1, 2), (2, 1), (3, 2)])})['ok'])   # s0's still in s1's world
        self.assertFalse(H.decide_scattered({0: snap(cargo=[(0, 2), (1, 2), (2, 1)]), 1: s1})['ok'])            # the carrier lost his own
        self.assertEqual(H.split_units(2, 'scattered'), {0: (0, 1, 2), 1: (3,)})

    def test_options(self):
        self.assertEqual(H.take_baseline(['x', '--baseline', 'scattered'], {}), ('scattered', ['x']))
        self.assertEqual(H.take_baseline(['--baseline=autosave1'], {}), ('autosave1', []))
        self.assertEqual(H.take_baseline([], {'STORYCASES_BASELINE': 'scattered'})[0], 'scattered')
        for bad in (['--baseline', 'x'], ['--baseline']):
            with self.assertRaises(ValueError): H.take_baseline(bad, {})
        with self.assertRaises(ValueError): H.settings({}, 3, 'scattered')
        self.assertEqual(H.baseline_args('scattered'), ('ep1', '--only', 'quicksave1'))
        r = run('x', '--baseline', 'scattered', '--dry'); plan = json.loads(r.stdout)
        self.assertEqual((plan['baseline'], plan['scenario']), ('ep1 --only quicksave1', 'scattered'))
        self.assertEqual(run('x', '--baseline', 'scattered', '--players', '3', '--dry').returncode, 1)

    def test_scattered_passes_every_stage(self):
        w = World(scattered=True); sc, report, failures = scenario(w, baseline='scattered')
        self.assertEqual(play(sc), (None, None)); self.assertEqual(failures, [])
        self.assertIn('each carrier keeps his case', sc.report['values']['holds']['scattered']['judged'])
        self.assertTrue(all(g.order10 == 'Success' and g.mask == 4 for g in w.games))

    def test_a_copy_that_does_not_go_fails_the_scattered_stage(self):
        w = World(scattered=True, feature=False); sc, report, failures = scenario(w, baseline='scattered', sync_s=10)
        self.assertEqual(play(sc), ('holds', 'scattered_holds'))
        self.assertIn('still has a case', sc.report['values']['holds']['scattered']['judged'])

    def test_the_raw_rows_are_the_orders_lines_as_printed(self):
        rows = H.raw_rows(text(**START))
        self.assertTrue(any(l.startswith('+108 id a state Progress') for l in rows))
        self.assertEqual(sum(l.startswith('cargo') for l in rows), 4)
        self.assertEqual(sum(l.startswith('unit key') for l in rows), 4)


class Driver(unittest.TestCase):
    class IO:
        def __init__(self, states): self.states, self.t, self.pads = list(states), 0.0, []
        def clock(self): return self.t
        def sleep(self, s): self.t += s
        def ui(self, slot):
            self.t += .1; return self.states[0] if len(self.states) == 1 else self.states.pop(0)
        def pad(self, slot, lines, timeout=60): self.pads.append(lines)

    CUT = 'UI state: cutscene flags=Cutscene layers=0/0'
    CALM = 'UI state: gameplay flags=none layers=0/0'

    def test_skips_cutscenes_until_calm_for_a_few_seconds(self):
        io = self.IO([self.CUT] * 3 + [self.CALM])
        r = H.drive_to_calm(io, 1, 300, 90, 5)
        self.assertTrue(r['ok']); self.assertEqual(r['kinds'], ['cutscene', 'calm']); self.assertEqual(len(io.pads), 3)

    def test_a_cutscene_that_never_ends_is_stuck_not_forever(self):
        io = self.IO([self.CUT]); r = H.drive_to_calm(io, 1, 300, 30, 5)
        self.assertFalse(r['ok']); self.assertEqual(r['kind'], 'stuck'); self.assertLess(io.t, 60)

    def test_no_calm_in_time_times_out(self):
        io = self.IO(['UI state: loading', 'UI state: cutscene Cutscene a', 'UI state: loading b']); r = H.drive_to_calm(io, 1, 20, 90, 5)
        self.assertEqual(r['kind'], 'timeout')

    def test_an_unrecognised_state_is_never_clicked(self):
        io = self.IO(['UI state: gameplay flags=TerminalOperation layers=0/0']); r = H.drive_to_calm(io, 1, 300, 30, 5)
        self.assertEqual((r['ok'], r['kind'], io.pads), (False, 'stuck', []))


class Registration(unittest.TestCase):
    def test_plan_and_help_need_nothing_and_name_the_players_option(self):
        r = run('x', '--dry'); self.assertEqual(r.returncode, 0, r.stderr)
        plan = json.loads(r.stdout)
        self.assertEqual((plan['feature'], plan['players'], plan['baseline'], plan['stages']),
                         ('storycases', 2, 'ep1 --only autosave1', ['see', 'holds', 'partial', 'complete', 'last', 'clean']))
        self.assertTrue({'share_story_cases', 'group_orders'} <= set(plan['config_keys']))
        three = json.loads(run('--players', '3', '--plan').stdout)
        self.assertEqual((three['players'], three['split']), (3, {'s0': [0, 1], 's1': [2], 's2': [3]}))
        self.assertIn('--players', run('--help').stdout)
        self.assertEqual(run('x', '--players', '4', '--dry').returncode, 1)
        self.assertEqual(run('x', '--dry', STORYCASES_PLAYERS='3').returncode, 0)

    def test_dskit_registers_it_as_a_feature_and_warm_smoke(self):
        import re
        table = (KIT / 'dskit').read_text()
        self.assertIn('[storycases]="storycases_smoke.py 9sc"', table)
        for var in ('FEATURE_SMOKES', 'WARM_SMOKES'):
            self.assertIn(' storycases ', re.search(var + r'="([^"]*)"', table).group(1))
        self.assertEqual(table.count('9sc"'), 1)
        for name in ('GROUP_BATCH', 'RECORD_SHOTS'):
            self.assertIn('storycases', getattr(feature_smoke, name))
        self.assertEqual(feature_smoke.BASELINES['storycases'], 'ep1 --only autosave1')
        r = subprocess.run([str(KIT / 'dskit'), 'smoke', 'storycases', 'x', '--dry'], env=offline_env(), capture_output=True, text=True, timeout=20)
        self.assertEqual(r.returncode, 0, r.stderr)

    def test_the_scenario_never_presses_a_confirm_before_it_judges_and_pictures_are_not_judged(self):
        tree = ast.parse(SOURCE)
        terminal = next(n for n in ast.walk(tree) if isinstance(n, ast.FunctionDef) and n.name == 'terminal')
        order = [ast.unparse(n) for n in ast.walk(terminal) if isinstance(n, ast.Call)]
        judge = next(i for i, c in enumerate(order) if 'ready_to_confirm' in c)
        confirm = next(i for i, c in enumerate(order) if 'CONFIRM' in c)
        self.assertLess(judge, confirm)
        for node in ast.walk(tree):
            if isinstance(node, ast.Call) and getattr(node.func, 'id', '') in ('check', 'judge'):
                self.assertNotIn('shot', ast.unparse(node))


# -- the option scenarios (order 5, two players): the rules of shared story cargo worked out from mod/storycases.cpp ------------------------
ALL6 = list(range(6))
TAKE_AT = tuple(float(x) for x in H5.TAKE_STANCE[:3])


class TakeGame(Game):
    """A copy that can also take order 5 at the waystation terminal: F opens it near TAKE_STANCE; the menu's ENTER taps, then two ENTER holds take the order."""
    def __init__(self, world, slot):
        super().__init__(world, slot)
        self.known, self.holds_taken, self.taken_at = set(range(world.n_units)), 0, None
        if world.untaken:
            self.cargo, self.rows, self.order10, self.known = {}, {}, 'Available', set()

    def press(self, line):
        if line == 'key F 2000' and self.mode == 'world' and self.w.untaken and self.order10 == 'Available' and all(abs(a - b) < 1.0 for a, b in zip(self.pos, TAKE_AT)):
            self.mode, self.holds_taken, self.enters = 'take', 0, 0
            return
        if self.mode == 'take':
            if line == 'key ENTER 1500':
                self.holds_taken += 1
                if self.holds_taken >= 2 and self.enters >= 13: self.w.on_take(self)   # the list, two orders, Accept, Confirm and six cases first
            elif line == 'tap ENTER': self.enters += 1
            elif line == 'tap ESC': self.mode = 'world'
            return
        super().press(line)


class RuleWorld(World):
    """Order 5 with two players and the story rules as the mod applies them (mod/storycases.cpp line numbers in the comments). The knobs are
    mutants: ignore_rules (a build that reads every server rule as `players`), doubles (a case is made twice), loses (nothing absent is ever
    restored; a taker's removal takes the holder's cases too), nothing (no case ever arrives: a player left stuck), no_notice (no info notice).
    story_finish=together (cpp:300-335, :495-497): the games of the participants (a game stopped less than the 120 s lease ago still counts) are
    ready when their porter is within 60 m of the destination; when all are, at least two, every game latches the meeting (the info 'Everyone is
    here') and makes every open unit without a record at its own destination, one per step, also those a friend carries; before that the game waits
    (the info 'R of N'); one participant behaves as `each`. Mutants: eager_together (cases are made at the terminal while the others are away),
    no_make (the meeting never makes a case), takes_away (the meeting takes a friend's carried case off the porter), no_latch (walking away
    un-makes), no_regain (nothing comes back after a player left), completes_others (a hand-in completes the others' orders); regain_far: a
    regained case lies at the leaver's place, 1.2 km away, not at the terminal."""
    def __init__(self, rules=None, own=True, untaken=False, ignore_rules=False, doubles=False, loses=False, nothing=False, no_notice=False,
                 players=2, eager_together=False, no_make=False, takes_away=False, no_latch=False, no_regain=False, completes_others=False, regain_far=False, **kw):
        self.untaken = untaken
        super().__init__(players, order=5, stance=tuple(float(x) for x in CANDIDATES[FOUND_AT][:3]), stream_s=3.0, **kw)
        self.games = [TakeGame(self, s) for s in range(players)]
        self.eager_together, self.no_make, self.takes_away, self.no_latch, self.no_regain = eager_together, no_make, takes_away, no_latch, no_regain
        self.completes_others, self.regain_far = completes_others, regain_far
        self.left_at, self.latched, self.told_count, self.together_made = {}, set(), {}, set()
        self.rules = {'story_cases': 'players', 'story_last_case': 'players', 'story_delivered_cargo': 'players', 'story_take_cases': 'players', 'story_finish': 'players', **(rules or {})}
        self.own, self.ignore_rules, self.doubles, self.loses, self.nothing, self.no_notice = own, ignore_rules, doubles, loses, nothing, no_notice
        self.later, self.missing, self.told, self.holders = [], {}, set(), {}

    def rule(self, key):
        return 'players' if self.ignore_rules else self.rules[key]

    def sharing(self):   # cpp:49-52: the server's on/off wins over the player's own setting
        r = self.rule('story_cases')
        return self.own if r == 'players' else r == 'on'

    def set_rule(self, key, value, t):   # the owner's call: the mod reads it within 10 s (storycases.h PolicyReadMs)
        self.later.append((t + 6.0, key, value))

    def say(self, g, text):
        self.lines[g.slot] = self.lines.get(g.slot, '') + text + '\n'

    def holder(self, game, unit):   # the first holder keeps the server's hold while he carries it (a stopped game's lease runs 120 s); the others' holds are refused
        h = self.holders.get(unit)
        return h is not None and h != game.slot and (self.games[h].up or self.t < self.left_at.get(h, -1e18) + self.lease)

    def stop(self, slot, t):
        self.left_at[slot] = t
        return super().stop(slot, t)

    def on_take(self, g):
        g.mode, g.clicks, g.order10 = 'cutscene', 0, 'Progress'
        g.cargo, g.rows, g.known, g.taken_at = {u: 2 for u in range(6)}, {u: 0 for u in range(6)}, set(range(6)), self.t

    def make(self, g, u, at=None):
        g.cargo[u] = 1; g.at[u] = at or g.pos; g.known.add(u)
        if self.doubles: g.dup.add(u)
        self.say(g, f'STORYCASES unit {u} of order 60 remade')

    def freed_at(self, u):   # a stopped holder's hold lapses after the lease, then the take-over wait (storycases.h)
        h = self.holders.get(u)
        return self.left_at[h] + self.lease + self.takeover if h in self.left_at else 0.0

    def share(self, source, units):   # cpp:365-374 (carried duplicates of a unit another player handed in), cpp:256-267 (arrivals)
        if not self.sharing(): return
        remove = self.rule('story_delivered_cargo') in ('players', 'remove')
        for g in self.games:
            if g is source or not g.up: continue
            for u in units:
                if g.rows[u] == 2: continue
                self.say(g, f'STORYCASES unit {u} of order 60 handed in by another player')
                if g.cargo.get(u) == 2 and remove:
                    g.cargo.pop(u); g.pending.add(u)
                elif u not in g.cargo:
                    g.pending.add(u)
            if self.completes_others and g.order10 == 'Progress': g.order10, g.mask = 'Success', 4

    def meeting(self, g, t):
        """cpp:300-335: (waiting, latched) for this game's order: the participants are the games still under way and not gone longer than the lease."""
        parts = [x for x in self.games if x.order10 == 'Progress' and (x.up or t < self.left_at.get(x.slot, -1e18) + self.lease)]
        n = len(parts) if g in parts else 1
        r = sum(1 for x in parts if x.near_goal(60.0))
        if g.order10 != 'Progress': self.latched.discard(g.slot); return False, False
        met = n >= 2 and r == n
        if met and (g.slot not in self.latched):
            self.latched.add(g.slot)
            if not self.no_notice: self.say(g, 'NOTICE shown: strand')   # 'Everyone is here: hand in now.'
            if self.takes_away:
                mine = [u for u, live in sorted(g.cargo.items()) if live == 2 and g.rows.get(u) != 2]
                if mine: g.cargo.pop(mine[0])
        if not met and self.no_latch and g.slot in self.latched:
            self.latched.discard(g.slot)
            for u in [u for (s, u) in sorted(self.together_made) if s == g.slot]: g.cargo.pop(u, None)
            self.together_made = {(s, u) for (s, u) in self.together_made if s != g.slot}
        waiting = n >= 2 and g.slot not in self.latched and not self.eager_together
        if n >= 2 and g.slot not in self.latched and g.near_goal(60.0) and r < n and self.told_count.get(g.slot) != (r, n):
            self.told_count[g.slot] = (r, n)
            if not self.no_notice: self.say(g, 'NOTICE shown: strand')   # 'R of N players are at the destination. Waiting for the others.'
        return waiting, g.slot in self.latched and not self.no_make

    def tick(self, t):
        self.t = t
        for item in [x for x in self.later if x[0] <= t]:
            self.later.remove(item); self.rules[item[1]] = item[2]
        sharing = self.sharing()
        for u in range(6):
            h = self.holders.get(u)
            if h is not None and self.games[h].cargo.get(u) != 2: del self.holders[u]
            if u not in self.holders:
                for g in self.games:
                    if g.up and g.cargo.get(u) == 2: self.holders[u] = g.slot; break
        for g in self.games:
            if not g.up: continue
            if sharing:   # cpp:353-361: a hold of the other player is logged once
                for u in range(6):
                    if self.holder(g, u) and g.rows.get(u) == 0 and (g.slot, u) not in self.told:
                        self.told.add((g.slot, u)); self.say(g, f'STORYCASES unit {u} of order 60 held')
            # a taker's fresh copies of units another player holds are removed (cpp:320-351), with the info notice (cpp:484-490)
            if sharing and self.rule('story_take_cases') == 'share' and g.taken_at is not None and t - g.taken_at <= 60.0:
                held = [u for u in g.open() if g.cargo.get(u) == 2 and self.holder(g, u)]
                if held and len(g.open()) > 1:
                    for u in held:
                        g.cargo.pop(u)
                        if self.loses: self.games[0].cargo.pop(u, None)
                    if not self.no_notice: self.say(g, 'NOTICE shown: strand')
            made = False
            waiting, together = self.meeting(g, t) if sharing and self.rule('story_finish') == 'together' else (False, False)
            for u in sorted(g.known):
                if g.rows.get(u, 2) == 2 or u in g.cargo: self.missing.pop((g.slot, u), None); continue
                since = self.missing.setdefault((g.slot, u), t)
                destination = u in g.pending or (sharing and self.rule('story_last_case') == 'always' and g.near_goal(60.0) and not waiting) or together
                if destination:   # cpp:426-455: made at the destination within 60 m, one per step
                    if g.near_goal(60.0) and not self.nothing and not made:
                        if together and u not in g.pending: self.together_made.add((g.slot, u))
                        g.pending.discard(u); made = True
                        self.make(g, u, (self.goal[0] + 0.3 * (u + 1), self.goal[1], self.goal[2]))
                elif not sharing:   # cpp:457-467: with sharing off every absent case is restored
                    if not self.loses: self.make(g, u)
                elif not self.holder(g, u) and t >= max(since + 15.0, self.freed_at(u)) and not self.no_regain:   # away while another player carries it; after its release the take-over wait
                    self.make(g, u, (305.0 + u, 1158.0, 162.2) if self.regain_far else None)


def option(world, name, players=2, **env):
    """The scenario `name` (order 5, two players; three for `together`) over a RuleWorld: no hold command (the split is made by hand where a stage
    needs it; together sends it and the fake holds)."""
    report, failures = {}, []

    def check(n, value):
        report[n] = bool(value)
        if not value: failures.append(n)
        return bool(value)

    def require(n, value):
        if not check(n, value): raise RuntimeError(n)
        return value
    S = H5.settings({k: str(v) for k, v in env.items()}, players, 'autosave1', name)
    world.split = H5.split_units(players, 'autosave1', name)
    io = FakeIO(world, players); world.now = lambda: io.t
    return H5.Scenario(io, check, require, report, S), report, failures


def t5(cargo=(), units=(), orders=P5):
    return H5.parse_snapshot(text(orders=orders, cargo=cargo, units=units, mission=0x3c))


AT5 = (-441.0, 264.5, 136.5)    # lying at order 5's destination
OPEN6 = [(u, 0) for u in range(6)]


def lying(*units):
    return [(u, 1, AT5) for u in units]


def carrying(*units):
    return [(u, 2) for u in units]


class OptionJudges(unittest.TestCase):
    def test_a_friend_s_hand_in_by_the_rule_remove_keep_or_off(self):
        d = H5.decide_after_friend
        # remove (the default): the carried duplicates of the handed units are gone; they arrive at the destination only when the porter is near
        self.assertTrue(d(t5(units=OPEN6), ALL6, [0, 1, 2], 'remove', False)['ok'])
        self.assertTrue(d(t5(cargo=lying(*ALL6), units=OPEN6), ALL6, [0, 1, 2], 'remove', True)['ok'])
        self.assertFalse(d(t5(cargo=carrying(0, 1, 2), units=OPEN6), ALL6, [0, 1, 2], 'remove', False)['ok'])                  # the duplicates were not removed
        self.assertFalse(d(t5(cargo=lying(*ALL6), units=OPEN6), ALL6, [0, 1, 2], 'remove', False)['ok'])                       # arrived far from the destination's 60 m
        self.assertFalse(d(t5(cargo=lying(0, 1, 2, 3, 4), units=OPEN6), ALL6, [0, 1, 2], 'remove', True)['ok'])                # a case lost
        self.assertFalse(d(t5(cargo=lying(*ALL6) + [(1, 1, AT5)], units=OPEN6), ALL6, [0, 1, 2], 'remove', True)['ok'])         # a case doubled
        self.assertFalse(d(t5(cargo=lying(*ALL6), units=[(0, 2)] + OPEN6[1:]), ALL6, [0, 1, 2], 'remove', True)['ok'])          # a row written
        self.assertFalse(d(t5(cargo=lying(*ALL6), units=OPEN6, orders=DONE5), ALL6, [0, 1, 2], 'remove', True)['ok'])          # the order completed for him
        # keep: every carried copy stays, no second copy is made for it
        self.assertTrue(d(t5(cargo=carrying(*ALL6), units=OPEN6), ALL6, ALL6, 'keep', False)['ok'])
        self.assertTrue(d(t5(cargo=carrying(*ALL6), units=OPEN6), ALL6, ALL6, 'keep', True)['ok'])
        self.assertTrue(d(t5(cargo=carrying(0, 1, 2) + lying(3, 4, 5), units=OPEN6), ALL6, [0, 1, 2], 'keep', True)['ok'])      # only the units without a copy arrive
        self.assertFalse(d(t5(cargo=lying(*ALL6), units=OPEN6), ALL6, ALL6, 'keep', True)['ok'])                                 # a build ignoring `keep`: removed and remade
        self.assertFalse(d(t5(cargo=carrying(*ALL6) + lying(2), units=OPEN6), ALL6, ALL6, 'keep', True)['ok'])                  # a second copy of a carried unit
        self.assertFalse(d(t5(units=OPEN6), ALL6, ALL6, 'keep', False)['ok'])                                                    # the carried copies are gone
        # off: nothing at all happens, near or far
        self.assertTrue(d(t5(cargo=carrying(*ALL6), units=OPEN6), ALL6, ALL6, 'off', True)['ok'])
        self.assertFalse(d(t5(cargo=carrying(*ALL6) + lying(0), units=OPEN6), ALL6, ALL6, 'off', True)['ok'])                    # something was made
        self.assertFalse(d(t5(cargo=carrying(0, 1, 2), units=OPEN6), ALL6, ALL6, 'off', True)['ok'])                             # something was removed
        self.assertFalse(d(H5.parse_snapshot(text(orders=P5, cargo=carrying(*ALL6), units=OPEN6, mission=0x3c, readable=False)), ALL6, ALL6, 'off', True)['ok'])

    def test_the_duplicate_setup_and_the_restored_cases(self):
        self.assertTrue(H5.decide_duplicates(t5(cargo=carrying(*ALL6), units=OPEN6))['ok'])
        self.assertFalse(H5.decide_duplicates(t5(cargo=carrying(0, 1, 2, 3, 4), units=OPEN6))['ok'])                           # not a duplicate of every unit
        self.assertFalse(H5.decide_duplicates(t5(cargo=carrying(*ALL6) + [(2, 1, (1.0, 2.0, 3.0))], units=OPEN6))['ok'])         # a second record
        self.assertFalse(H5.decide_duplicates(t5(cargo=carrying(*ALL6), units=[(0, 2)] + OPEN6[1:]))['ok'])
        r = H5.decide_restored
        mine = [0, 1, 2]
        far = [(u, 1, (1.0, 2.0, 3.0)) for u in (3, 4, 5)]
        self.assertTrue(r(t5(cargo=carrying(0, 1, 2) + far, units=OPEN6), mine)['ok'])
        self.assertFalse(r(t5(cargo=carrying(0, 1, 2) + far[:2], units=OPEN6), mine)['ok'])                                      # a case lost
        self.assertFalse(r(t5(cargo=carrying(0, 1, 2) + far + [(4, 1, (4.0, 5.0, 6.0))], units=OPEN6), mine)['ok'])              # a case doubled
        self.assertFalse(r(t5(cargo=carrying(0, 1) + far + [(2, 1, (1.0, 1.0, 1.0))], units=OPEN6), mine)['ok'])                # his own carried case was put down
        self.assertFalse(r(t5(cargo=carrying(0, 1, 2) + far, units=[(5, 2)] + OPEN6[:5]), mine)['ok'])

    def test_taking_an_order_by_story_take_cases_share(self):
        none = t5(units=OPEN6)
        first = t5(cargo=carrying(*ALL6), units=OPEN6)
        self.assertTrue(H5.decide_untaken(t5(orders=[(0x3c, 'Available', 0, False), (0x46, 'Available', 0, False)]))['ok'])
        self.assertFalse(H5.decide_untaken(first)['ok'])
        self.assertTrue(H5.decide_taken_all(first)['ok'])
        self.assertFalse(H5.decide_taken_all(t5(cargo=carrying(0, 1, 2), units=OPEN6))['ok'])
        self.assertTrue(H5.decide_taken_after(first, none)['ok'])
        self.assertFalse(H5.decide_taken_after(first, first)['ok'])                                                              # a build ignoring the rule: he keeps all six
        self.assertFalse(H5.decide_taken_after(first, t5(cargo=carrying(0, 1), units=OPEN6))['ok'])                              # only some removed
        self.assertFalse(H5.decide_taken_after(first, t5(cargo=lying(3), units=OPEN6))['ok'])                                     # a case remade for him while the other holds it
        self.assertFalse(H5.decide_taken_after(t5(cargo=carrying(0, 1, 2), units=OPEN6), none)['ok'])                             # the holder's cases were lost too
        self.assertFalse(H5.decide_taken_after(first, t5(units=[]))['ok'])                                                       # the order is not under way for him
        self.assertFalse(H5.decide_taken_after(first, t5(units=OPEN6, orders=[(0x3c, 'Available', 0, False), (0x46, 'Available', 0, False)]))['ok'])

    def test_log_readers(self):
        log = 'GROUPORDER on\nSTORYCASES unit 3 of order 60 held\nSTORYCASES unit 4 of order 60 held\nSTORYCASES unit 3 of order 10 held\nNOTICE shown: strand\nNOTICE shown: join\nNOTICE shown: strand\n'
        self.assertEqual(H5.story_lines(log), ['STORYCASES unit 3 of order 60 held', 'STORYCASES unit 4 of order 60 held', 'STORYCASES unit 3 of order 10 held'])
        self.assertEqual(H5.held_units(log), [3, 4]); self.assertEqual(H5.notice_count(log), 2)
        self.assertEqual(H5.story_lines('GROUPORDER on\nstory\n'), [])


class OptionSettings(unittest.TestCase):
    def test_rules_of_each_scenario_and_their_conflicts(self):
        self.assertEqual(H5.rule_args('story_take_cases=share'), ('--policy-set', 'story_take_cases=share'))
        self.assertEqual({n: H5.scenario_rules(n) for n in H5.OPTION_STAGES},
                         {'always': 'story_last_case=always', 'dupremove': '', 'keep': 'story_delivered_cargo=keep', 'ruleoff': 'story_cases=off',
                          'rulechange': 'story_cases=off', 'take': 'story_take_cases=share'})
        self.assertEqual(H5.scenario_rules('always', 'story_delivered_cargo=keep'), 'story_last_case=always,story_delivered_cargo=keep')
        self.assertEqual(H5.scenario_rules('always', 'story_last_case=always'), 'story_last_case=always')
        for name, bad in (('always', 'story_last_case=delivered'), ('ruleoff', 'story_cases=on'), ('take', 'story_take_cases=keep')):
            with self.assertRaises(ValueError): H5.scenario_rules(name, bad)
        with self.assertRaises(ValueError): H5.settings({'STORYCASES_RULES': 'story_last_case=delivered'}, 2, 'autosave1', 'always')
        self.assertEqual(H5.settings({}, 2, 'autosave1', 'take')['rules'], 'story_take_cases=share')
        self.assertNotIn('rules', H5.settings({}, 2, 'autosave1', 'split'))   # the old scenarios' settings (the report's) are as before

    def test_the_options_need_order_5_and_two_players(self):
        for name in H5.OPTION_STAGES:
            self.assertEqual(H5.settings({}, 2, 'autosave1', name)['scenario'], name)
            with self.assertRaises(ValueError): H.settings({}, 2, 'autosave1', name)                                       # order 1: both porters stand at the terminal
            with self.assertRaises(ValueError): H5.settings({}, 3, 'autosave1', name)
            with self.assertRaises(ValueError): H5.settings({}, 2, 'scattered', name)
            self.assertEqual(run('x', '--scenario', name, '--dry').returncode, 1)
            self.assertEqual(run('x', '--order', '5', '--scenario', name, '--players', '3', '--dry').returncode, 1)

    def test_stage_lists_baselines_splits_and_the_plan_of_each(self):
        self.assertEqual(H5.take_scenario(['x', '--scenario', 'rulechange'], {}), ('rulechange', ['x']))
        self.assertEqual(H5.baseline_args('autosave1', scenario='take'), ('story-10-order4-done',))
        self.assertEqual(H5.baseline_args('autosave1', scenario='always'), ('story-11-order5-taken',))
        want = {'always': (['see', 'stance', 'always_holds', 'complete', 'left', 'last', 'clean'], {'s0': [0, 1, 2], 's1': [3, 4, 5]}, ['story_last_case=always'], 'remove'),
                'keep': (['see', 'stance', 'duplicates', 'complete', 'left', 'kept_last', 'clean'], {'s0': ALL6, 's1': ALL6}, ['story_delivered_cargo=keep'], 'keep'),
                'dupremove': (['see', 'stance', 'duplicates', 'complete', 'left', 'last', 'clean'], {'s0': ALL6, 's1': ALL6}, [], 'remove'),
                'ruleoff': (['see', 'stance', 'duplicates', 'complete', 'left', 'kept_last', 'clean'], {'s0': ALL6, 's1': ALL6}, ['story_cases=off'], 'off'),
                'rulechange': (['see', 'stance', 'rule_off', 'rule_on', 'holds', 'rule_off_again', 'clean'], {'s0': [0, 1, 2], 's1': [3, 4, 5]}, ['story_cases=off'], None),
                'take': (['take_see', 'take_first', 'take_second', 'clean'], {'s0': ALL6, 's1': []}, ['story_take_cases=share'], None)}
        for name, (stages, split, rules, duplicate) in want.items():
            plan = json.loads(run('x', '--order', '5', '--scenario', name, '--dry').stdout)
            self.assertEqual((plan['stages'], plan['split'], plan['server_rules'], plan.get('duplicate_rule'), plan['own_setting'], plan['story_scenario']), (stages, split, rules, duplicate, 'on', name), name)
            self.assertEqual(plan['baseline'], 'story-10-order4-done' if name == 'take' else 'story-11-order5-taken')
            self.assertEqual(H5.scenario_stages(name, 2), tuple(stages))
        plan = json.loads(run('x', '--order', '5', '--scenario', 'rulechange', '--dry').stdout)
        self.assertIn('POST owner/policy', plan['rule_changes'])
        plan = json.loads(run('x', '--order', '5', '--scenario', 'take', '--dry').stdout)
        self.assertIn('TAKE_ORDER_PAD', plan['unverified'])
        plan = json.loads(run('x', '--order', '5', '--scenario', 'ruleoff', '--dry', STORYCASES_OWN='off').stdout)
        self.assertEqual(plan['own_setting'], 'off')
        plan = json.loads(run('x', '--order', '5', '--scenario', 'always', '--dry', STORYCASES_RULES='story_delivered_cargo=keep').stdout)
        self.assertEqual(plan['server_rules'], ['story_last_case=always', 'story_delivered_cargo=keep'])
        self.assertEqual(run('x', '--order', '5', '--scenario', 'always', '--dry', STORYCASES_RULES='story_last_case=delivered').returncode, 1)
        for key in ('server_rules', 'duplicate_rule', 'own_setting'):   # the old scenarios' plans are as before
            self.assertNotIn(key, json.loads(run('x', '--dry').stdout))
            self.assertNotIn(key, json.loads(run('x', '--order', '5', '--dry').stdout))
        self.assertEqual(json.loads(run('x', '--order', '5', '--dry').stdout)['baseline'], 'story-11-order5-taken')
        self.assertEqual(H5.split_units(2, 'autosave1', 'ruleoff'), {0: tuple(ALL6), 1: tuple(ALL6)})

    def test_the_take_steps_are_one_function(self):
        tree = ast.parse(SOURCE)
        users = [f.name for f in ast.walk(tree) if isinstance(f, ast.FunctionDef) and 'TAKE_ORDER_PAD' in ast.unparse(f)]
        self.assertEqual(sorted(users), ['option_plan', 'take_order_pad'])

    def test_the_live_part_changes_the_rule_through_the_owner_call_and_cleans_the_key_up(self):
        for needle in ("'owner/policy'", "'--owner'", 'atexit.register(shutil.rmtree, OWNER_DIR', "'keygen'"):
            self.assertIn(needle, SOURCE)
        self.assertIn("SCENARIO in OPTION_STAGES and live.warm", SOURCE)   # a warm session cannot carry another run's server rules


class OptionScenarios(unittest.TestCase):
    def run_option(self, name, w, **env):
        sc, report, failures = option(w, name, **env)
        return sc, report, failures, play(sc)

    def places(self, w, slot):
        return [c[1][2:5] for c in w.log if c[0] == slot and c[1][:2] == ('puppet.ride', 'place')]

    # -- always
    def test_always_makes_the_missing_cases_for_the_player_at_his_terminal_and_the_other_is_not_stuck(self):
        w = RuleWorld({'story_last_case': 'always'}); sc, report, failures, result = self.run_option('always', w)
        self.assertEqual(result, (None, None)); self.assertEqual(failures, []); self.assertEqual(w.bad_commands, []); self.assertEqual(w.skips, [])
        v = sc.report['values']
        g0, g1 = w.games
        self.assertEqual([g.confirms for g in w.games], [1, 1])   # nobody handed in anything else: s1 completes alone, then s0 completes with the arrived cases
        self.assertEqual((g0.mask, g1.mask), (4, 4)); self.assertEqual((g0.rows, g1.rows), ({u: 2 for u in ALL6},) * 2)
        self.assertEqual(v['stance']['found'], list(CANDIDATES[FOUND_AT]))
        # the stance was searched with s1, s0 was never placed before the hand-in (he stays 1.2 km away, outside the 60 m)
        self.assertTrue(self.places(w, 1)); first0 = next(i for i, c in enumerate(w.log) if c[0] == 0 and c[1][:2] == ('puppet.ride', 'place'))
        self.assertTrue(all(c[0] == 1 for c in w.log[:first0] if c[1][:2] == ('puppet.ride', 'place')))
        self.assertEqual(sum(1 for c in w.log[:first0] if c[1][:2] == ('puppet.cargo', 'unitlose')), 6)   # the split by hand: s0 loses 3,4,5, s1 loses 0,1,2
        self.assertIn('carried [3, 4, 5]', v['always_holds']['after_loss']['s1']); self.assertIn('lying at the goal [0, 1, 2]', v['always_holds']['after_loss']['s1'])
        self.assertIn('lying at the goal [] (expected [])', v['always_holds']['after_loss']['s0'])
        self.assertIn('carried [0, 1, 2]', v['always_holds']['after_loss']['s0'])
        # what s0 is left with: his rows open, his duplicates gone while far, all six at the destination when near, none doubled, he can finish
        self.assertEqual(v['left']['handed'], ALL6); self.assertEqual(v['left']['before'], [0, 1, 2])
        self.assertIn('carried [] (expected [])', v['left']['far']); self.assertIn('cases [] (expected [])', v['left']['far'])
        self.assertIn('lying at the goal [0, 1, 2, 3, 4, 5]', v['left']['near'])
        self.assertIn('open [0, 1, 2, 3, 4, 5], carried [], lying [0, 1, 2, 3, 4, 5]', v['left']['can_finish'])
        self.assertTrue(report['not_stuck_s0'])

    def test_always_mutants_fail(self):
        for label, kw, stage in (('a build that ignores the rule', dict(ignore_rules=True), 'always_holds'),
                                 ('a case made twice', dict(doubles=True), 'always_holds'),
                                 ('a player left stuck: no case ever arrives for him', dict(nothing=True), 'always_holds')):
            w = RuleWorld({'story_last_case': 'always'}, **kw); sc, report, failures, result = self.run_option('always', w)
            self.assertEqual(result[0], stage, label)
        # the stuck player is caught where he would be stuck, not before: the always cases come (arrival is separate from the destination branch)
        w = RuleWorld({'story_last_case': 'always'}); sc, report, failures = option(w, 'always')
        for name, stage in sc.stages():
            if name == 'left': break
            stage()
        w.nothing = True
        self.assertEqual(play_from(sc, 'left'), ('left', 'left_near_s0'))
        self.assertNotIn('not_stuck_s0', report)

    def test_always_with_the_far_player_near_the_destination_breaks_the_premise_and_is_caught(self):
        w = RuleWorld({'story_last_case': 'always'}); sc, report, failures = option(w, 'always')
        sc.see(); sc.stance()
        w.games[0].pos = tuple(w.goal)   # s0 stands at the destination too: he would make s1's cases as well
        self.assertEqual(play_from(sc, 'always_holds'), ('always_holds', 'far_player_has_only_his_own_cases_s0'))

    # -- the duplicates
    def test_keep_keeps_the_carried_duplicates_and_makes_no_second_copy(self):
        w = RuleWorld({'story_delivered_cargo': 'keep'}); sc, report, failures, result = self.run_option('keep', w)
        self.assertEqual(result, (None, None)); self.assertEqual(failures, [])
        v = sc.report['values']
        self.assertIn('carried [0, 1, 2, 3, 4, 5]', v['duplicates']['look_s0']); self.assertIn('carried [0, 1, 2, 3, 4, 5]', v['duplicates']['look_s1'])
        self.assertEqual(v['left']['rule'], 'keep'); self.assertIn('carried [0, 1, 2, 3, 4, 5] (expected [0, 1, 2, 3, 4, 5])', v['left']['far'])
        self.assertIn('lying at the goal [] (expected [])', v['left']['near'])   # no second copy at the destination
        self.assertEqual([g.confirms for g in w.games], [1, 1]); self.assertEqual((w.games[0].mask, w.games[1].mask), (4, 4))
        self.assertEqual(w.e_presses, 0)   # nothing was picked up: he completes with what he carried

    def test_keep_mutants_fail(self):
        w = RuleWorld({'story_delivered_cargo': 'keep'}, ignore_rules=True); sc, report, failures, result = self.run_option('keep', w)
        self.assertEqual(result, ('left', 'left_far_s0'))      # a build that ignores keep removes his duplicates
        w = RuleWorld({'story_delivered_cargo': 'keep'}, doubles=True); w.nothing = False
        sc, report, failures = option(w, 'keep')
        sc.see(); sc.stance(); sc.duplicates(); sc.complete()
        w.games[0].dup.add(2); w.games[0].cargo[2] = 2   # a second record of the carried unit: a build that makes a copy for it
        self.assertEqual(play_from(sc, 'left'), ('left', 'left_far_s0'))

    def test_the_setup_must_really_carry_a_duplicate(self):
        w = RuleWorld({'story_delivered_cargo': 'keep'}); sc, report, failures = option(w, 'keep')
        sc.see(); sc.stance()
        w.games[1].cargo.pop(4)   # the hold logic took a copy away: not a duplicate of every unit any more
        self.assertEqual(play_from(sc, 'duplicates'), ('duplicates', 'both_carry_all_six_s1'))

    def test_the_default_rule_removes_the_duplicates_and_all_six_arrive(self):
        w = RuleWorld(); sc, report, failures, result = self.run_option('dupremove', w)
        self.assertEqual(result, (None, None)); self.assertEqual(failures, [])
        v = sc.report['values']
        self.assertIn('carried [] (expected [])', v['left']['far']); self.assertIn('lying at the goal [0, 1, 2, 3, 4, 5]', v['left']['near'])
        self.assertEqual([g.confirms for g in w.games], [1, 1]); self.assertEqual(w.e_presses, 0)
        # the rule `keep` ignored the other way round: a build that keeps although the default says remove
        w = RuleWorld({'story_delivered_cargo': 'keep'}); sc, report, failures, result = self.run_option('dupremove', w)
        self.assertEqual(result, ('left', 'left_far_s0'))
        w = RuleWorld(nothing=True); sc, report, failures, result = self.run_option('dupremove', w)
        self.assertEqual(result, ('left', 'left_near_s0'))   # removed but never arriving: stuck
        w = RuleWorld(doubles=True); sc, report, failures, result = self.run_option('dupremove', w)
        self.assertEqual(result[0], 'left')                   # a case made twice

    # -- the rule off
    def test_the_rule_off_leaves_every_game_as_without_the_feature(self):
        w = RuleWorld({'story_cases': 'off'}); sc, report, failures, result = self.run_option('ruleoff', w)
        self.assertEqual(result, (None, None)); self.assertEqual(failures, [])
        v = sc.report['values']
        self.assertEqual(v['duplicates']['story_lines'], {'s0': [], 's1': []}); self.assertEqual(v['left']['story_lines'], {'s0': [], 's1': []})
        self.assertEqual(w.lines, {}); self.assertEqual([g.confirms for g in w.games], [1, 1])
        # the players' own setting stays on (the default): the rule alone switches it off
        self.assertEqual(sc.S['rules'], 'story_cases=off')

    def test_the_rule_off_mutants_fail(self):
        w = RuleWorld({'story_cases': 'off'}, ignore_rules=True); sc, report, failures, result = self.run_option('ruleoff', w)
        self.assertEqual(result, ('duplicates', 'no_feature_line_with_the_rule_off'))        # a build that ignores the rule holds, logs
        w = RuleWorld({'story_cases': 'off'}); sc, report, failures = option(w, 'ruleoff')
        sc.see(); sc.stance(); sc.duplicates(); sc.complete()
        w.rules['story_cases'] = 'on'; w.games[0].cargo.pop(0); w.games[0].pending.add(0)   # the friend's hand-in made a case anyway
        self.assertEqual(play_from(sc, 'left'), ('left', 'left_far_s0'))

    # -- the rule changed during play
    def test_the_rule_changes_off_on_off_and_no_case_is_lost_or_doubled(self):
        w = RuleWorld({'story_cases': 'off'}); sc, report, failures, result = self.run_option('rulechange', w)
        self.assertEqual(result, (None, None)); self.assertEqual(failures, [])
        v = sc.report['values']
        self.assertEqual(v['rule_off']['story_lines'], {'s0': [], 's1': []})
        self.assertEqual(sorted(u for us in v['rule_on']['held'].values() for u in us), ALL6)   # holds started after `on`
        self.assertEqual([x['story_cases'] for x in v['rule_on']['rule_set'] + v['rule_off_again']['rule_set']], ['on', 'off'])
        self.assertIn('cases [0, 1, 2, 3, 4, 5]', v['rule_off_again']['restored']['s0']); self.assertIn('cases [0, 1, 2, 3, 4, 5]', v['rule_off_again']['restored']['s1'])
        self.assertEqual(v['rule_off_again']['lines']['before'], v['rule_off_again']['lines']['after'])   # nothing new after `off`
        self.assertEqual([sorted(g.cargo) for g in w.games], [ALL6, ALL6])
        self.assertEqual([sorted(u for u, live in g.cargo.items() if live == 2) for g in w.games], [[0, 1, 2], [3, 4, 5]])
        self.assertEqual(w.bad_commands, [])

    def test_the_rule_change_mutants_fail(self):
        for label, kw, stage, why in (('a build ignoring the rule: holds before `on`', dict(ignore_rules=True), 'rule_off', 'rule_off_no_feature_line'),
                                      ('a case lost by the change', dict(loses=True), 'rule_off_again', 'absent_cases_restored_s0'),
                                      ('a case doubled by the change', dict(doubles=True), 'rule_off_again', 'absent_cases_restored_s0')):
            w = RuleWorld({'story_cases': 'off'}, **kw); sc, report, failures, result = self.run_option('rulechange', w)
            self.assertEqual(result, (stage, why), label)
        w = RuleWorld({'story_cases': 'off'}); sc, report, failures = option(w, 'rulechange')
        sc.see(); sc.stance(); sc.rule_off()
        w.rules['story_cases'] = 'off'; w.later = []   # the owner's call never reaches the server: holds never start
        w.set_rule = lambda key, value, t: None
        self.assertEqual(play_from(sc, 'rule_on'), ('rule_on', 'holds_start_after_on'))

    # -- take
    def test_story_take_cases_share_the_second_taker_ends_without_the_held_cases(self):
        w = RuleWorld({'story_take_cases': 'share'}, untaken=True); sc, report, failures, result = self.run_option('take', w)
        self.assertEqual(result, (None, None)); self.assertEqual(failures, []); self.assertEqual(w.bad_commands, [])
        v = sc.report['values']
        g0, g1 = w.games
        self.assertEqual((sorted(g0.cargo), sorted(g1.cargo)), (ALL6, []))
        self.assertEqual((g0.order10, g1.order10), ('Progress', 'Progress'))
        self.assertIn('every unit is carried once', v['take_second']['judged'])
        self.assertEqual((v['take_second']['notices_before'], v['take_second']['notices_after']), (0, 1))
        self.assertIn(TAKE_AT, [tuple(float(x) for x in p) for p in self.places(w, 0)])
        self.assertIn(TAKE_AT, [tuple(float(x) for x in p) for p in self.places(w, 1)])
        # s0 took first and s1 waited 4.5 m off the terminal while he did
        first_take = next(i for i, c in enumerate(w.log) if c[0] == 0 and c[1][:2] == ('puppet.ride', 'place') and tuple(float(x) for x in c[1][2:5]) == TAKE_AT)
        self.assertTrue(any(c[0] == 1 and c[1][:2] == ('puppet.ride', 'place') for c in w.log[:first_take]))

    def test_the_take_mutants_fail(self):
        for label, kw, why in (('a build that ignores the rule keeps all six for him', dict(ignore_rules=True), 'second_taker_has_none_of_the_held_cases'),
                               ('a case lost: the holder lost his too', dict(loses=True), 'second_taker_has_none_of_the_held_cases')):
            w = RuleWorld({'story_take_cases': 'share'}, untaken=True, **kw); sc, report, failures, result = self.run_option('take', w)
            self.assertEqual(result, ('take_second', why), label)
        w = RuleWorld({'story_take_cases': 'share'}, untaken=True, no_notice=True); sc, report, failures, result = self.run_option('take', w)
        self.assertEqual(result, (None, None)); self.assertEqual(failures, ['info_notice_shown_s1'])   # a check, not a stop: the words cannot be read

    def test_the_take_is_never_guessed_when_the_steps_do_not_work(self):
        w = RuleWorld({'story_take_cases': 'share'}, untaken=True); sc, report, failures = option(w, 'take')
        w.on_take = lambda g: None   # the five ENTER holds never take the order: the terminal stays up, the stage fails and nothing is judged as taken
        self.assertEqual(play(sc), ('take_first', 'take_screens_cleared_s0'))
        self.assertEqual(w.games[0].order10, 'Available')
        w = RuleWorld({'story_take_cases': 'share'}); sc, report, failures = option(w, 'take')   # the baseline has the order taken already (story-11): not the one needed
        self.assertEqual(play(sc), ('take_see', 'order_not_taken_yet_s0'))
        self.assertFalse([c for c in w.log if c[1][:2] == ('puppet.ride', 'place')])   # stopped before any placement or key
        w = RuleWorld({'story_take_cases': 'share'}, untaken=True); sc, report, failures = option(w, 'take')
        w.games[0].press = lambda line: None   # nothing opens: no key of the recipe is sent into a closed terminal
        self.assertEqual(play(sc), ('take_first', 'take_terminal_open_s0'))
        self.assertFalse([c for c in w.log if c[1][:1] == ('tap',)])


class TogetherJudges(unittest.TestCase):
    """story_finish=together: the decisions (pure), each with the build it must catch."""
    def test_apart_means_exactly_the_own_cases_and_nothing_made(self):
        d = H5.decide_apart
        self.assertTrue(d(t5(cargo=carrying(0, 1, 2), units=OPEN6), (0, 1, 2))['ok'])
        self.assertFalse(d(t5(cargo=carrying(0, 1, 2) + lying(3), units=OPEN6), (0, 1, 2))['ok'])                       # a case made while waiting
        self.assertFalse(d(t5(cargo=carrying(0, 1, 2) + [(3, 1, (1.0, 2.0, 3.0))], units=OPEN6), (0, 1, 2))['ok'])      # a case anywhere else too
        self.assertFalse(d(t5(cargo=carrying(0, 1), units=OPEN6), (0, 1, 2))['ok'])                                      # one of his own gone
        self.assertFalse(d(t5(cargo=carrying(0, 1, 2), units=OPEN6, orders=DONE5), (0, 1, 2))['ok'])                     # completed
        self.assertFalse(d(t5(cargo=carrying(0, 1, 2), units=[(0, 2)] + OPEN6[1:]), (0, 1, 2))['ok'])                    # a row written

    def test_met_means_every_other_case_at_the_terminal_and_his_own_still_carried(self):
        d = H5.decide_met
        ok = t5(cargo=carrying(0, 1, 2) + lying(3, 4, 5), units=OPEN6)
        self.assertTrue(d(ok, (0, 1, 2))['ok'])
        none = d(t5(cargo=carrying(0, 1, 2), units=OPEN6), (0, 1, 2))
        self.assertEqual((none['ok'], none['kept'], none['made']), (False, True, False))                                 # nothing made after everyone arrived
        less = d(t5(cargo=carrying(0, 1, 2) + lying(3, 4), units=OPEN6), (0, 1, 2))
        self.assertEqual((less['kept'], less['made']), (True, False))
        taken = d(t5(cargo=carrying(0, 1) + lying(2, 3, 4, 5), units=OPEN6), (0, 1, 2))
        self.assertEqual((taken['kept'], taken['made']), (False, False))                                                  # a carried case taken away (and made at the terminal: not an arrival)
        self.assertFalse(d(t5(cargo=carrying(0, 1, 2) + lying(3, 4, 5) + lying(4), units=OPEN6), (0, 1, 2))['ok'])       # a double
        self.assertFalse(d(t5(cargo=carrying(0, 1, 2) + [(u, 1, (305.0, 1158.0, 162.2)) for u in (3, 4, 5)], units=OPEN6), (0, 1, 2))['ok'])   # made far from the terminal
        self.assertFalse(d(t5(cargo=carrying(0, 1, 2) + lying(3, 4, 5), units=OPEN6, orders=DONE5), (0, 1, 2))['ok'])    # completed for him
        self.assertFalse(d(t5(cargo=carrying(0, 1, 2) + lying(3, 4, 5), units=[(3, 2)] + OPEN6[:3] + OPEN6[4:]), (0, 1, 2))['ok'])
        self.assertTrue(d(t5(cargo=carrying(0, 1) + lying(2, 3, 4, 5), units=OPEN6), (0, 1))['ok'])                       # three players: 2/2/2

    def test_settings_stages_rules_and_plan(self):
        self.assertEqual(H5.settings({}, 2, 'autosave1', 'together')['rules'], 'story_finish=together')
        self.assertEqual(H5.settings({}, 3, 'autosave1', 'together')['rules'], 'story_finish=together')
        self.assertEqual(H5.settings({}, 2, 'autosave1', 'together_leave')['rules'], 'story_finish=together')
        self.assertEqual(H5.settings({'STORYCASES_RULES': 'story_last_case=always'}, 2, 'autosave1', 'together')['rules'], 'story_finish=together,story_last_case=always')
        self.assertEqual(H5.rule_args('story_finish=together'), ('--policy-set', 'story_finish=together'))
        for bad in ('story_finish=each', 'story_finish=players'):
            with self.assertRaises(ValueError): H5.settings({'STORYCASES_RULES': bad}, 2, 'autosave1', 'together')   # the scenario's own rule cannot be changed
        with self.assertRaises(ValueError): H5.rule_args('story_finish=host_')
        with self.assertRaises(ValueError): H.settings({}, 2, 'autosave1', 'together')                                 # order 1: both stand at the terminal
        with self.assertRaises(ValueError): H5.settings({}, 3, 'autosave1', 'together_leave')
        with self.assertRaises(ValueError): H5.settings({}, 2, 'scattered', 'together')
        self.assertEqual(H5.scenario_stages('together', 2), ('see', 'stance', 'holds', 'alone', 'meet', 'away', 'together_complete', 'clean'))
        self.assertEqual(H5.scenario_stages('together', 3), ('see', 'stance', 'holds', 'alone', 'halfway', 'meet', 'away', 'together_complete', 'clean'))
        self.assertEqual(H5.scenario_stages('together_leave', 2), ('see', 'stance', 'holds', 'alone', 'gone', 'finish', 'clean'))
        self.assertEqual(H5.split_units(2, 'autosave1', 'together'), {0: (0, 1, 2), 1: (3, 4, 5)})
        self.assertEqual(H5.split_units(3, 'autosave1', 'together'), {0: (0, 1), 1: (2, 3), 2: (4, 5)})
        for players, stages in ((2, ['see', 'stance', 'holds', 'alone', 'meet', 'away', 'together_complete', 'clean']),
                                (3, ['see', 'stance', 'holds', 'alone', 'halfway', 'meet', 'away', 'together_complete', 'clean'])):
            plan = json.loads(run('x', '--order', '5', '--scenario', 'together', '--players', str(players), '--dry').stdout)
            self.assertEqual((plan['stages'], plan['server_rules'], plan['players'], plan['baseline'], plan['story_scenario']),
                             (stages, ['story_finish=together'], players, 'story-11-order5-taken', 'together'))
        plan = json.loads(run('x', '--order', '5', '--scenario', 'together_leave', '--dry').stdout)
        self.assertEqual((plan['stages'], plan['split']), (['see', 'stance', 'holds', 'alone', 'gone', 'finish', 'clean'], {'s0': [0, 1, 2], 's1': [3, 4, 5]}))
        self.assertEqual(run('x', '--order', '5', '--scenario', 'together_leave', '--players', '3', '--dry').returncode, 1)
        self.assertEqual(run('x', '--scenario', 'together', '--dry').returncode, 1)
        self.assertEqual(run('x', '--order', '5', '--scenario', 'together', '--dry', STORYCASES_RULES='story_finish=each').returncode, 1)
        self.assertIn("SCENARIO in TOGETHER_STAGES and live.warm", SOURCE)   # a warm session carries another run's server rules
        for key in ('server_rules', 'duplicate_rule', 'own_setting'):   # the old scenarios' plans are as before
            self.assertNotIn(key, json.loads(run('x', '--order', '5', '--dry').stdout))

    def test_the_options_scenarios_are_unchanged(self):
        self.assertEqual(sorted(H5.OPTION_STAGES), ['always', 'dupremove', 'keep', 'rulechange', 'ruleoff', 'take'])
        self.assertEqual(H5.OPTION_STAGES['always'], ('see', 'stance', 'always_holds', 'complete', 'left', 'last', 'clean'))
        self.assertEqual(H5.scenario_stages('always', 2), H5.OPTION_STAGES['always'])
        self.assertEqual(H.scenario_stages('split', 2), H.STAGES)


class TogetherScenarios(unittest.TestCase):
    def run_together(self, name, w, players=2, **env):
        sc, report, failures = option(w, name, players=players, STORYCASES_HOLD='storyhold', **env)
        return sc, report, failures, play(sc)

    def placed(self, w, slot):
        return [i for i, c in enumerate(w.log) if c[0] == slot and c[1][:2] == ('puppet.ride', 'place')]

    def assert_passes(self, players):
        w = RuleWorld({'story_finish': 'together'}, players=players)
        sc, report, failures, result = self.run_together('together', w, players)
        self.assertEqual(result, (None, None)); self.assertEqual(failures, []); self.assertEqual(w.bad_commands, []); self.assertEqual(w.skips, [])
        v = sc.report['values']
        self.assertEqual([g.confirms for g in w.games], [1] * players)   # each hands in once, nobody twice
        self.assertEqual([g.mask for g in w.games], [4] * players); self.assertEqual([g.rows for g in w.games], [{u: 2 for u in ALL6}] * players)
        # the stance was searched with s1 only; nobody else was placed before the waiting was over
        t = 1
        first_other = min(i for s in range(players) if s != t for i in self.placed(w, s))
        self.assertEqual(self.placed(w, t)[0] < first_other, True)
        self.assertEqual(v['stance']['found'], list(CANDIDATES[FOUND_AT]))
        self.assertGreaterEqual(v['alone']['look_looks'], 4)         # 40 s of looks, every game each time
        for s in range(players): self.assertIn('lying at the goal [] (expected [])', v['alone'][f'look_s{s}'])
        self.assertGreaterEqual(v['alone']['notices'][f's{t}'], 1)
        # everyone is within the 60 m: every game has the other cases lying at its terminal, carried ones stay
        split = H5.split_units(players, 'autosave1', 'together')
        for s in range(players):
            others = [u for u in ALL6 if u not in split[s]]
            self.assertIn(f'carried {list(split[s])} (expected {list(split[s])})', v['meet']['made'][f's{s}'])
            self.assertIn(f'lying at the goal {others} (expected {others})', v['meet']['made'][f's{s}'])
            self.assertGreater(v['meet']['notices_after'][s], v['meet']['notices_before'][s])
        # one case per step: the count of lying cases grew without jumping past one per look and game
        series = [p['s0'] for p in v['meet']['lying_over_time']]
        self.assertEqual(series, sorted(series))
        # the walk away and back changed nothing
        spots = [w.log[i][1][2:5] for i in self.placed(w, t)]
        away = spots.index(tuple(H5.WAYSTATION[:3]))
        self.assertEqual(spots[away + 1], tuple(H5.off_stance(sc.term)[:3]))               # he walked to the waystation, then came back off the stance
        self.assertEqual(w.e_presses, 0)                                                  # nothing was picked up
        return w, sc

    def test_two_players_pass_every_stage(self):
        w, sc = self.assert_passes(2)
        self.assertEqual([e for e in sc.report['values']['alone']['notices']], ['s0', 's1'])

    def test_three_players_pass_every_stage_and_two_of_three_makes_nothing(self):
        w, sc = self.assert_passes(3)
        v = sc.report['values']
        self.assertIn('halfway', [n for n, _ in sc.stages()])
        self.assertGreaterEqual(v['halfway']['look_looks'], 2)
        self.assertGreaterEqual(v['halfway']['notices']['s0'], 1)   # 2 of 3
        # with two of three at their destinations the third game was far: s2 was placed only for `meet`
        self.assertLess(self.placed(w, 0)[0], self.placed(w, 2)[0])

    def test_the_far_players_are_never_placed_before_the_waiting_is_over(self):
        for players in (2, 3):
            w = RuleWorld({'story_finish': 'together'}, players=players)
            sc, report, failures = option(w, 'together', players=players, STORYCASES_HOLD='storyhold')
            for name, stage in sc.stages():
                if name in ('halfway', 'meet'): break
                stage()
            self.assertEqual([self.placed(w, s) for s in range(players) if s != 1], [[]] * (players - 1))   # only s1 was ever placed
            self.assertTrue(all(not g.near_goal(60.0) for g in w.games if g.slot != 1))

    # -- mutants of the build (each fails where it should)
    def test_a_build_that_ignores_the_rule_makes_nothing_after_everyone_arrived(self):
        w = RuleWorld({'story_finish': 'together'}, ignore_rules=True)
        sc, report, failures, result = self.run_together('together', w)
        self.assertEqual(result, ('meet', 'every_missing_case_made_at_his_terminal_s0'))

    def test_cases_made_at_the_terminal_while_waiting_fail_the_waiting(self):
        for players in (2, 3):
            # the correct build with the always rule waits (cpp:495) and passes; a build that makes them while the group waits fails where it waits
            w = RuleWorld({'story_finish': 'together', 'story_last_case': 'always'}, players=players)
            sc, report, failures, result = self.run_together('together', w, players, STORYCASES_RULES='story_last_case=always')
            self.assertEqual(result, (None, None), players)
            w = RuleWorld({'story_finish': 'together', 'story_last_case': 'always'}, players=players)
            sc, report, failures = option(w, 'together', players=players, STORYCASES_HOLD='storyhold', STORYCASES_RULES='story_last_case=always')
            for name, stage in sc.stages():
                if name == 'alone': break
                stage()
            w.eager_together = True   # the mutant switches on after the stance and the holds (the always rule would make them there already)
            self.assertEqual(play_from(sc, 'alone'), ('alone', 'nothing_made_while_waiting_s1'), players)
            self.assertEqual(w.skips, [])

    def test_two_of_three_must_not_be_enough(self):
        w = RuleWorld({'story_finish': 'together'}, players=3)
        sc, report, failures = option(w, 'together', players=3, STORYCASES_HOLD='storyhold')
        orig = w.meeting
        w.meeting = lambda g, t: (False, g.slot in w.latched or sum(1 for x in w.games if x.near_goal(60.0)) >= 2)   # a build that latches at two of three
        sc2 = sc
        self.assertEqual(play(sc2), ('halfway', 'nothing_made_with_two_of_three_s0'))

    def test_nothing_made_after_everyone_arrived_fails(self):
        w = RuleWorld({'story_finish': 'together'}, no_make=True)
        sc, report, failures, result = self.run_together('together', w)
        self.assertEqual(result, ('meet', 'every_missing_case_made_at_his_terminal_s0'))
        w = RuleWorld({'story_finish': 'together'}, nothing=True)
        sc, report, failures, result = self.run_together('together', w)
        self.assertEqual(result, ('meet', 'every_missing_case_made_at_his_terminal_s0'))

    def test_a_friend_s_carried_case_taken_away_fails(self):
        w = RuleWorld({'story_finish': 'together'}, takes_away=True)
        sc, report, failures, result = self.run_together('together', w)
        self.assertEqual(result, ('meet', 'friends_carried_cases_stay_s0'))

    def test_cases_made_twice_fail(self):
        w = RuleWorld({'story_finish': 'together'}, doubles=True)
        sc, report, failures, result = self.run_together('together', w)
        self.assertEqual(result, ('meet', 'every_missing_case_made_at_his_terminal_s0'))

    def test_un_making_after_walking_away_fails(self):
        w = RuleWorld({'story_finish': 'together'}, no_latch=True)
        sc, report, failures, result = self.run_together('together', w)
        self.assertEqual(result[0], 'away'); self.assertIn('nothing_unmade_after_walking_away', result[1])

    def test_a_hand_in_that_completes_the_others_fails(self):
        w = RuleWorld({'story_finish': 'together'}, completes_others=True)
        sc, report, failures, result = self.run_together('together', w)
        self.assertEqual(result, ('together_complete', 'not_completed_by_another_s1_after_s0'))

    def test_no_info_notice_is_a_check_not_a_stop(self):
        w = RuleWorld({'story_finish': 'together'}, no_notice=True)
        sc, report, failures, result = self.run_together('together', w)
        self.assertEqual(result, (None, None))
        self.assertEqual(sorted(failures), ['everyone_here_info_s0', 'everyone_here_info_s1', 'waiting_info_shown_s1'])

    def test_the_terminal_is_never_confirmed_before_it_is_judged(self):
        w = RuleWorld({'story_finish': 'together'}); sc, report, failures = option(w, 'together', STORYCASES_HOLD='storyhold')
        for name, stage in sc.stages():
            if name == 'together_complete': break
            stage()
        w.nothing = True; w.games[0].cargo.pop(4)   # a case of the friend vanished and is not made again: s0's terminal would not take the whole order
        w.games[0].at.pop(4, None)
        self.assertEqual(play_from(sc, 'together_complete'), ('together_complete', 'cases_at_the_terminal_s0'))
        self.assertEqual([g.confirms for g in w.games], [0, 0])

    # -- together_leave
    def test_the_stayer_gets_his_cases_after_the_lease_and_finishes_alone(self):
        w = RuleWorld({'story_finish': 'together'}); sc, report, failures, result = self.run_together('together_leave', w)
        self.assertEqual(result, (None, None)); self.assertEqual(failures, []); self.assertEqual(w.bad_commands, [])
        v = sc.report['values']
        g0, g1 = w.games
        self.assertFalse(g1.up); self.assertEqual((g0.confirms, g0.mask, g0.rows), (1, 4, {u: 2 for u in ALL6}))
        self.assertEqual(g1.confirms, 0)
        self.assertGreaterEqual(v['gone']['seconds_to_cases'], 120.0)      # not before the lease ran out
        self.assertLessEqual(v['gone']['seconds_to_cases'], 200.0)
        self.assertEqual(sc.stopped, {1})
        # s0 was the terminal player: placed first, nothing else placed (s1 never moved before his game was stopped)
        self.assertEqual(self.placed(w, 1), [])
        self.assertEqual(w.e_presses, 0)   # the regained cases lay at the terminal: nothing to pick up

    def test_a_regained_case_far_from_the_terminal_is_picked_up_where_it_lies(self):
        w = RuleWorld({'story_finish': 'together'}, regain_far=True); sc, report, failures, result = self.run_together('together_leave', w)
        self.assertEqual(result, (None, None)); self.assertEqual(failures, [])
        self.assertGreaterEqual(w.e_presses, 1)
        self.assertGreaterEqual(len(self.placed(w, 0)), 4)
        self.assertEqual((w.games[0].confirms, w.games[0].mask), (1, 4))

    def test_a_player_left_stuck_after_the_other_left_fails(self):
        w = RuleWorld({'story_finish': 'together'}, no_regain=True)
        sc, report, failures, result = self.run_together('together_leave', w, STORYCASES_LEAVE_S=200)
        self.assertEqual(result, ('gone', 'missing_cases_back_after_the_lease'))
        w = RuleWorld({'story_finish': 'together'}, no_regain=True)
        sc, report, failures, result = self.run_together('together_leave', w, STORYCASES_LEAVE_S=100)   # a shorter wait than the lease fails too
        self.assertEqual(result, ('gone', 'missing_cases_back_after_the_lease'))

    def test_cases_made_while_the_stayer_waits_fail_in_the_leave_scenario_too(self):
        w = RuleWorld({'story_finish': 'together', 'story_last_case': 'always'})
        sc, report, failures = option(w, 'together_leave', STORYCASES_HOLD='storyhold', STORYCASES_RULES='story_last_case=always')
        for name, stage in sc.stages():
            if name == 'alone': break
            stage()
        w.eager_together = True
        self.assertEqual(play_from(sc, 'alone'), ('alone', 'nothing_made_while_waiting_s0'))

    def test_a_game_that_never_stops_fails_the_gone_stage(self):
        w = RuleWorld({'story_finish': 'together'}); sc, report, failures = option(w, 'together_leave', STORYCASES_HOLD='storyhold')
        w.stop = lambda slot, t: False
        self.assertEqual(play(sc), ('gone', 'stopped_s1'))


# -- story_early_finish: --scenario ask|ask_timeout|all|allow (order 1) ----------------------------------------------------------
class EarlyGame(Game):
    """A copy with the hand-in gate of mod/earlyfinish.cpp: a Complete confirm that leaves cases out is answered Back (mode `menu`: the terminal's
    menu, where the next ENTER opens the page again: live ak1), every press is a confirm of its own, F10 held 1 s agrees to the question another game has open."""
    def __init__(self, world, slot):
        super().__init__(world, slot)

    def command(self, words):
        if words[:1] == ('puppet.handin',):
            if words[1:3] == ('trace', 'on'): self.w.trace.add(self.slot)
            return
        super().command(words)

    def ui(self):
        if self.mode == 'stuck': return 'UI state: menu flags=TerminalOperation+Cutscene page=0:ui_device_menu_view layers=14/1'   # a dialog nobody can close
        if self.mode == 'menu': return 'UI state: menu flags=TerminalOperation+Cutscene page=0:ui_device_menu_view phase=2 layers=14/0 world=1'
        if self.mode == 'list': return 'UI state: menu flags=TerminalOperation+HandcuffDevice+Cutscene page=0:ui_device_menu_view phase=2 layers=12/0 world=1'
        return super().ui()

    def press(self, line):
        if line.startswith('key F10'):
            self.w.vote(self, int(line.split()[2]))
        elif self.mode == 'menu':
            if line in ('tap ENTER', 'key ENTER 1500'): self.mode = 'list'
            elif line == 'tap ESC': self.mode = 'world'
        elif self.mode != 'stuck':
            super().press(line)

    def confirm(self):
        carried = self.at_terminal()
        verdict = self.w.gate(self, carried)
        self.w.trace_confirm(self, carried, verdict)
        if verdict == 'back':
            self.mode = 'stuck' if self.w.trap else 'menu'
            if self.w.records:   # mutant: held back, and handed in all the same
                self.confirms += 1; self.hand(carried); self.w.share(self, carried)
            return
        super().confirm()


class EarlyWorld(World):
    """Order 1 with the early-finish rule (earlyfinish.cpp line numbers): participants are the other games under way; a Complete confirm whose page
    leaves an open row out (not carried, not lying here, not handed in by a friend: cpp:15-39) is early; alone or whole it passes (:108-115);
    allow passes (:96); all holds it back (:120-125); ask holds it back and opens a question for 60 s (:137, :282), which every participant answers
    by holding F10 1 s (:232) after the question reached him (2 s); all answered: a permission for 120 s (:297-301) that the next early confirm uses.
    Mutants: no_gate (nothing is held), records (held back but handed in), trap (the menu cannot be left after Back), takes_other (the question takes
    a carried case off the others), one_vote (one answer is enough), ask_never_passes (the agreed confirm is held again), allow_as_ask (rule allow asks),
    all_as_ask (rule all asks), all_lets_second (rule all lets the second confirm pass), partial_held (a partial is held back too), holds_whole (a
    complete with nothing missing is held too), completes_on_timeout (the timeout completes the others' orders)."""
    def __init__(self, rule='ask', players=2, no_gate=False, records=False, trap=False, takes_other=False, one_vote=False, ask_never_passes=False,
                 allow_as_ask=False, all_as_ask=False, all_lets_second=False, partial_held=False, holds_whole=False, completes_on_timeout=False, **kw):
        super().__init__(players, **kw)
        self.games = [EarlyGame(self, s) for s in range(players)]
        self.rule, self.trace, self.asks, self.tokens, self.seconds = rule, set(), {}, {}, {}
        self.no_gate, self.records, self.trap, self.takes_other, self.one_vote, self.ask_never_passes = no_gate, records, trap, takes_other, one_vote, ask_never_passes
        self.allow_as_ask, self.all_as_ask, self.all_lets_second, self.partial_held, self.holds_whole = allow_as_ask, all_as_ask, all_lets_second, partial_held, holds_whole
        self.completes_on_timeout = completes_on_timeout

    def say(self, g, text):
        self.lines[g.slot] = self.lines.get(g.slot, '') + text + '\n'

    def notice(self, g): self.say(g, 'NOTICE shown: strand')

    def participants(self, g):
        return [o for o in self.games if o is not g and o.up and o.order10 == 'Progress']

    def trace_confirm(self, g, carried, verdict):
        if g.slot not in self.trace: return
        units = ','.join(f'{u}:{1 if u in carried else 0}' for u in sorted(g.rows))
        self.say(g, f'HANDIN consume state=1 input=unknown commands=1, verdict={verdict} terminal=5 groups=1 [order={self.mission:x} choice={1 if g.partial else 0} units={units},]')
        if verdict == 'back': self.say(g, 'HANDIN consume state=1 input=unknown commands=b, verdict=pass terminal=5 groups=1 [order=a choice=0 units=,]')   # the Back itself
        else: self.say(g, 'HANDIN result H+0x22=2')

    def gate(self, g, carried):
        m, rule, now = self.mission, self.rule, self.now()
        if self.no_gate: return 'pass'
        if rule == 'allow' and not self.allow_as_ask: return 'pass'
        if g.partial: return 'back' if self.partial_held else 'pass'
        missing = [u for u in g.open() if u not in carried and u not in g.pending]
        others = self.participants(g)
        if (not missing and not self.holds_whole) or not others: return 'pass'
        n = f'{len(missing)} case' + ('' if len(missing) == 1 else 's')
        if rule == 'all' and not self.all_as_ask:
            self.seconds[g.slot] = self.seconds.get(g.slot, 0) + 1
            self.say(g, f'EARLYFINISH order {m} held back, {n} missing'); self.notice(g)
            return 'pass' if self.all_lets_second and self.seconds[g.slot] > 1 else 'back'
        token = self.tokens.get(g.slot)
        if token and now < token['until'] and set(missing) <= token['units'] and not self.ask_never_passes:
            self.tokens.pop(g.slot)
            self.say(g, f'EARLYFINISH order {m} finished with the group\'s agreement'); return 'pass'
        if g.slot not in self.asks:
            self.asks[g.slot] = dict(started=now, units=set(missing), votes=set())
            self.say(g, f'EARLYFINISH order {m} asked, {n} missing'); self.notice(g)
            if self.takes_other:
                for o in others:
                    mine = [u for u, live in sorted(o.cargo.items()) if live == 2]
                    if mine: o.cargo.pop(mine[0])
        return 'back'

    def vote(self, g, ms):
        """F10 held ms: counts only while another game's question is open and has reached this one."""
        now = self.now()
        if ms < 1000 or not g.up or g.mode != 'world': return
        for slot, ask in list(self.asks.items()):
            if slot == g.slot or not now >= ask['started'] + 2 or now >= ask['started'] + 60: continue
            ask['votes'].add(g.slot)
            self.say(g, f'EARLYFINISH order {self.mission} agreed to player {slot + 1}')
            asker = self.games[slot]
            need = len(self.participants(asker)); have = len(ask['votes'] & {o.slot for o in self.participants(asker)})
            if have >= need or (self.one_vote and have >= 1):
                self.say(asker, f'EARLYFINISH order {self.mission} agreed by {have} of {need}'); self.notice(asker)
                if have >= need:
                    self.tokens[slot] = dict(until=now + 120, units=ask['units']); self.asks.pop(slot)
            return

    def tick(self, t):
        super().tick(t)
        for slot, ask in list(self.asks.items()):
            if t >= ask['started'] + 60:
                self.asks.pop(slot); self.say(self.games[slot], f'EARLYFINISH order {self.mission} not agreed in time'); self.notice(self.games[slot])
                if self.completes_on_timeout:
                    for o in self.participants(self.games[slot]): o.order10, o.mask, o.order20 = 'Success', 4, True


def early_scenario(world, name, players=2, **env):
    return scenario(world, players, story=name, **env)


E_START = dict(orders=PROGRESS, cargo=[(2, 2), (3, 2)], units=[(0, 0), (1, 0), (2, 0), (3, 0)])


def confirm_line(verdict, order=0xa, choice=0, units='2:1,3:1,', state=1, commands='1,'):
    return f'HANDIN consume state={state} input=unknown commands={commands} verdict={verdict} terminal=5 groups=1 [order={order:x} choice={choice} units={units}]'


class EarlyJudges(unittest.TestCase):
    def test_the_traced_confirms_are_read_from_the_log_and_only_a_confirm_counts(self):
        log = '\n'.join(['HANDIN page open terminal=5 groups=1 [order=a choice=0 units=2:1,3:1,]',
                         confirm_line('pass', commands='3,'),            # a menu key
                         confirm_line('back'),                           # the held confirm
                         confirm_line('pass', commands='b,'),            # the Back the gate wrote
                         confirm_line('pass', state=2, commands='2,', choice=1, units='0:1,'),   # state 2 confirms with command 2
                         confirm_line('pass', state=2, commands='1,'),   # state 2 with command 1 is no confirm
                         'HANDIN result H+0x22=2'])
        lines = H.handin_confirms(log)
        self.assertEqual([(l['state'], l['verdict']) for l in lines], [(1, 'back'), (2, 'pass')])
        self.assertEqual(lines[0]['groups'], [dict(order=10, choice=0, units={2: 1, 3: 1})])
        self.assertEqual(lines[1]['groups'][0]['choice'], 1)
        self.assertEqual(H.handin_confirms('x\nHANDIN consume garbage\n'), [])
        self.assertEqual(H.handin_confirms(None), [])

    def test_the_gate_log_judge_wants_the_order_the_choice_and_the_verdict(self):
        back, ok = H.handin_confirms(confirm_line('back')), H.handin_confirms(confirm_line('pass'))
        self.assertTrue(H.decide_gate_log(back, 'back')['ok']); self.assertTrue(H.decide_gate_log(ok, 'pass')['ok'])
        self.assertFalse(H.decide_gate_log(ok, 'back')['ok'])                          # it went through where it was to be held
        self.assertFalse(H.decide_gate_log(back, 'pass')['ok'])
        self.assertFalse(H.decide_gate_log([], 'back')['ok'])                           # no trace at all
        self.assertFalse(H.decide_gate_log(back, 'back', choice=1)['ok'])               # a partial was not asked for
        self.assertFalse(H.decide_gate_log(H.handin_confirms(confirm_line('back', order=0x14)), 'back')['ok'])   # another order
        both = H.handin_confirms(confirm_line('back') + '\n' + confirm_line('pass'))
        self.assertFalse(H.decide_gate_log(both, 'back')['ok'])                         # one of them passed

    def test_the_lines_of_earlyfinish(self):
        log = 'EARLYFINISH order 10 asked, 2 cases missing\nEARLYFINISH order 20 asked, 9 cases missing\nEARLYFINISH order 10 held back, 1 case missing\n'
        self.assertEqual(H.early_texts(log), ['asked, 2 cases missing', 'held back, 1 case missing'])
        self.assertTrue(H.decide_early_text(log, 'asked', 2)['ok']); self.assertTrue(H.decide_early_text(log, 'held back', 1)['ok'])
        self.assertFalse(H.decide_early_text(log, 'asked', 3)['ok']); self.assertFalse(H.decide_early_text(log, 'not agreed in time')['ok'])
        self.assertFalse(H.decide_early_text('', 'asked')['ok'])
        self.assertTrue(H.decide_voted('EARLYFINISH order 10 agreed to player 2\n')['ok'])
        self.assertFalse(H.decide_voted('EARLYFINISH order 20 agreed to player 2\n')['ok']); self.assertFalse(H.decide_voted('')['ok'])
        self.assertTrue(H.decide_agreement('EARLYFINISH order 10 agreed by 2 of 2\n', 2)['ok'])
        self.assertFalse(H.decide_agreement('EARLYFINISH order 10 agreed by 1 of 2\n', 2)['ok'])
        self.assertFalse(H.decide_agreement('EARLYFINISH order 10 agreed by 1 of 1\n', 2)['ok'])

    def test_not_finished_nothing_handed_menu_and_unchanged(self):
        held = snap(**E_START)
        self.assertTrue(H.decide_not_finished(held)['ok'])
        self.assertFalse(H.decide_not_finished(snap(cargo=[], units=[(0, 0), (1, 0), (2, 2), (3, 2)], orders=DONE))['ok'])           # finished without agreement
        self.assertFalse(H.decide_not_finished(snap(cargo=[(2, 2), (3, 2)], units=E_START['units'], orders=[(0xa, 'Progress', 0, True), (0x14, 'Progress', 0, True)]))['ok'])   # the next order under way
        self.assertFalse(H.decide_not_finished(H.parse_snapshot(text(**dict(E_START, readable=False))))['ok'])
        self.assertTrue(H.decide_nothing_handed(held, [2, 3], [])['ok'])
        self.assertFalse(H.decide_nothing_handed(snap(cargo=[], units=[(0, 0), (1, 0), (2, 2), (3, 2)], orders=PROGRESS), [2, 3], [])['ok'])   # recorded although held back
        self.assertFalse(H.decide_nothing_handed(snap(cargo=[(3, 2)], units=E_START['units'], orders=PROGRESS), [2, 3], [])['ok'])           # a case left the porter
        self.assertFalse(H.decide_nothing_handed(snap(cargo=[(2, 2), (3, 2)], units=[(0, 0), (1, 0), (2, 0)], orders=PROGRESS), [2, 3], [])['ok'])   # a row gone
        self.assertTrue(H.decide_nothing_handed(snap(cargo=[(0, 2)], units=[(0, 0), (1, 0), (2, 2), (3, 2)], orders=PROGRESS), [0], [2, 3])['ok'])   # earlier partials stay
        menu = 'UI state: menu flags=TerminalOperation page=0:ui_device_menu_view layers=14/0'
        self.assertTrue(H.decide_menu(menu)['ok'])
        for bad in ('', 'UI state: gameplay flags=none layers=0/0', 'UI state: gameplay flags=TerminalOperation layers=2/1',
                    'UI state: menu flags=TerminalOperation+Cutscene+Result layers=7/0', 'UI state: cutscene flags=TerminalOperation+Cutscene layers=0/0'):
            self.assertFalse(H.decide_menu(bad)['ok'], bad)
        self.assertTrue(H.decide_unchanged(snap(cargo=[(0, 2), (1, 2)], orders=PROGRESS, units=E_START['units']), [], [0, 1])['ok'])
        self.assertFalse(H.decide_unchanged(snap(cargo=[(0, 2)], orders=PROGRESS, units=E_START['units']), [], [0, 1])['ok'])                 # a case taken
        self.assertFalse(H.decide_unchanged(snap(cargo=[(0, 2), (1, 2), (2, 1, AT1)], orders=PROGRESS, units=E_START['units']), [], [0, 1])['ok'])   # a friend's case lies at the terminal
        self.assertFalse(H.decide_unchanged(snap(cargo=[(0, 2), (1, 2)], orders=PROGRESS, units=[(0, 0), (1, 0), (2, 2), (3, 0)]), [], [0, 1])['ok'])   # a row written
        self.assertFalse(H.decide_unchanged(snap(cargo=[(0, 2), (1, 2)], orders=DONE, units=E_START['units']), [], [0, 1])['ok'])


class EarlySettings(unittest.TestCase):
    NAMES = ('ask', 'ask_timeout', 'all', 'allow')

    def test_rules_stages_players_and_refusals(self):
        self.assertEqual(H.rule_args('story_early_finish=ask'), ('--policy-set', 'story_early_finish=ask'))
        with self.assertRaises(ValueError): H.rule_args('story_early_finish')
        for name, rule in (('ask', 'ask'), ('ask_timeout', 'ask'), ('all', 'all'), ('allow', 'allow')):
            S = H.settings({}, 2, 'autosave1', name)
            self.assertEqual(S['rules'], f'story_early_finish={rule}'); self.assertEqual(H.scenario_stages(name, 2), H.EARLY_STAGES[name])
            self.assertEqual(S['ask_wait_s'], 65.0)
            with self.assertRaises(ValueError): H.settings({'STORYCASES_RULES': f'story_early_finish={"all" if rule != "all" else "ask"}'}, 2, 'autosave1', name)   # the scenario's own rule
            self.assertEqual(H.settings({'STORYCASES_RULES': 'story_last_case=always'}, 2, 'autosave1', name)['rules'], f'story_early_finish={rule},story_last_case=always')
            with self.assertRaises(ValueError): H.settings({}, 2, 'scattered', name)
            with self.assertRaises(ValueError): H5.settings({}, 2, 'autosave1', name)      # order 5 needs all six: nobody finishes early
        for name in ('ask', 'all', 'allow'): self.assertEqual(H.settings({}, 3, 'autosave1', name)['players'], 3)
        with self.assertRaises(ValueError): H.settings({}, 3, 'autosave1', 'ask_timeout')   # one stays, one leaves
        with self.assertRaises(ValueError): H.settings({'STORYCASES_ASK_WAIT_S': '60'}, 2, 'autosave1', 'ask_timeout')   # the question lasts 60 s: wait longer
        self.assertEqual(H.settings({'STORYCASES_ASK_WAIT_S': '90', 'STORYCASES_ASK_SHOW_S': '8', 'STORYCASES_VERDICT_S': '20'}, 2, 'autosave1', 'ask')['ask_show_s'], 8.0)
        self.assertEqual(H.take_scenario(['x', '--scenario', 'ask_timeout'], {}), ('ask_timeout', ['x']))
        self.assertEqual(H.split_units(2, 'autosave1', 'ask'), {0: (0, 1), 1: (2, 3)})
        self.assertEqual(H.split_units(3, 'autosave1', 'all'), {0: (0, 1), 1: (2,), 2: (3,)})

    def test_plans_and_the_old_plans_unchanged(self):
        for name in self.NAMES:
            plan = json.loads(run('x', '--scenario', name, '--dry').stdout)
            self.assertEqual((plan['stages'], plan['server_rules'], plan['split'], plan['story_scenario']), (list(H.EARLY_STAGES[name]), [f'story_early_finish={"ask" if name == "ask_timeout" else name}'], {'s0': [0, 1], 's1': [2, 3]}, name))
            self.assertIn('puppet.handin trace on', plan['unverified']); self.assertEqual(plan['waits']['ask_wait_s'], 65.0)
        plan = json.loads(run('x', '--scenario', 'ask', '--players', '3', '--dry').stdout)
        self.assertEqual(plan['split'], {'s0': [0, 1], 's1': [2], 's2': [3]})
        self.assertEqual(run('x', '--scenario', 'ask_timeout', '--players', '3', '--dry').returncode, 1)
        self.assertEqual(run('x', '--scenario', 'ask', '--order', '5', '--dry').returncode, 1)
        self.assertEqual(run('x', '--scenario', 'ask', '--dry', STORYCASES_RULES='story_early_finish=all').returncode, 1)
        for key in ('server_rules', 'unverified', 'waits'):
            self.assertNotIn(key, json.loads(run('x', '--dry').stdout))
            self.assertNotIn(key, json.loads(run('x', '--scenario', 'early', '--dry').stdout))
        self.assertEqual(H.scenario_stages('early', 2), H.SCENARIO_STAGES_2['early'])
        self.assertEqual(H.scenario_stages('split', 2), H.STAGES)
        self.assertEqual(sorted(H.OPTION_STAGES), ['always', 'dupremove', 'keep', 'rulechange', 'ruleoff', 'take'])

    def test_warm_sessions_are_refused_and_the_rule_goes_to_the_server(self):
        self.assertIn("SCENARIO in EARLY_STAGES and live.warm", SOURCE)
        self.assertIn("or SCENARIO in EARLY_STAGES else os.environ.get('STORYCASES_RULES'", SOURCE)
        self.assertIn("io.cmd(slot, 'puppet.handin', 'trace', 'on')", SOURCE)
        self.assertIn("VOTE = ['key F10 1200'", SOURCE)


class EarlyScenarios(unittest.TestCase):
    def play(self, name, players=2, world=None, **kw):
        w = world or EarlyWorld({'ask_timeout': 'ask'}.get(name, name), players, **kw)
        sc, report, failures = early_scenario(w, name, players)
        return w, sc, report, failures, play(sc)

    def assert_finished(self, w, slots):
        for s in slots: self.assertTrue(w.games[s].order10 == 'Success' and w.games[s].mask == 4 and w.games[s].order20, s)

    # -- ask
    def test_ask_two_players_held_agreed_and_finished(self):
        w, sc, report, failures, result = self.play('ask')
        self.assertEqual(result, (None, None)); self.assertEqual(failures, []); self.assertEqual(w.skips, [])
        self.assert_finished(w, (0, 1))
        v = sc.report['values']
        self.assertEqual([g.confirms for g in w.games], [1, 1])                       # the held confirm is no hand-in; s1 passed once, s0 once
        self.assertIn('rows untouched, still carrying [2, 3]', v['ask_held']['held_ask_s1']['handed'])
        self.assertIn('TerminalOperation', v['ask_held']['held_ask_s1']['ui'])
        self.assertIn('asked, 2 cases missing', v['ask_held']['asked'])
        self.assertIn('agreed by 1 of 1', v['ask_vote']['agreement']); self.assertIn('agreed to player 2', v['ask_vote']['voted_s0'])
        self.assertLess(v['ask_vote']['seconds_since_the_question'], 60)
        self.assertIn('2 cases', w.lines[1]); self.assertIn('finished with the group', w.lines[1])
        self.assertEqual(sc.done[1], {2, 3})
        self.assertTrue(all(report[k] for k in ('gate_said_back_s1_ask', 'gate_said_pass_s1', 'question_logged_s1', 'gate_said_pass_s0_last')), report)
        self.assertIn(('storycases-ask-proposal-s0'), [n for _, n in w.pictures])
        self.assertEqual(w.e_presses, 0)

    def test_ask_three_players_need_both_answers(self):
        w, sc, report, failures, result = self.play('ask', 3)
        self.assertEqual(result, (None, None)); self.assertEqual(failures, []); self.assert_finished(w, (0, 1, 2))
        v = sc.report['values']
        self.assertIn('agreed by 2 of 2', v['ask_vote']['agreement']); self.assertIn('asked, 3 cases missing', v['ask_held']['asked'])
        self.assertTrue(report['part_of_the_group_is_no_agreement_s2'])
        self.assertEqual(sc.done[2], {3})

    def test_ask_mutants_fail_at_the_judge_that_names_them(self):
        for kw, stage, name in ((dict(no_gate=True), 'ask_held', 'no_early_finish_without_agreement_s1_ask'),            # an early finish through without agreement
                                (dict(records=True), 'ask_held', 'held_back_nothing_handed_in_s1_ask'),                   # recorded although held back
                                (dict(trap=True), 'ask_held', 'back_at_the_terminal_menu_s1_ask'),                        # a player trapped
                                (dict(takes_other=True), 'ask_vote', 'other_cases_untouched_s0_agreed'),                  # the other player's cases taken
                                (dict(ask_never_passes=True), 'ask_finish', 'cutscenes_skipped_s1')):           # an agreed finish still held back
            w, sc, report, failures, result = self.play('ask', **kw)
            self.assertEqual(result, (stage, name), kw)
            self.assertIn(name, failures)
        w, sc, report, failures, result = self.play('ask', 3, one_vote=True)
        self.assertEqual(result, ('ask_vote', 'part_of_the_group_is_no_agreement_s2'))

    def test_a_question_nobody_sees_fails_and_a_slow_run_does_not_pass_on_a_stale_question(self):
        w = EarlyWorld('ask'); sc, report, failures = early_scenario(w, 'ask')
        sc.S['ask_show_s'] = 0.0
        self.assertEqual(play(sc), (None, None))   # F10 right after the confirm still counts: the fake needs 2 s and the scenario's own reads already took longer
        w = EarlyWorld('ask'); sc, report, failures = early_scenario(w, 'ask')
        w.vote = lambda g, ms: None                # no question ever reaches him
        self.assertEqual(play(sc), ('ask_vote', 'proposal_reached_and_agreed_s0'))
        w = EarlyWorld('ask'); sc, report, failures = early_scenario(w, 'ask')
        sc.S['ask_show_s'] = 70.0                  # he answers after the question ended
        self.assertEqual(play(sc), ('ask_vote', 'proposal_reached_and_agreed_s0'))

    def test_the_held_confirm_is_judged_before_and_the_agreed_one_too(self):
        w = EarlyWorld('ask'); sc, report, failures = early_scenario(w, 'ask')
        sc.see(); sc.holds(); w.games[1].cargo[0] = 2                      # he carries one case too many: not what the stage means
        with self.assertRaises(RuntimeError) as c: sc.ask_held()
        self.assertEqual(str(c.exception), 'ready_to_confirm_early_s1'); self.assertEqual(w.games[1].confirms, 0)
        self.assertEqual([l for l in w.lines.get(1, '').splitlines() if 'consume' in l], [])

    # -- ask_timeout
    def test_ask_timeout_nobody_answers_the_partial_passes_and_the_stayer_finishes_alone(self):
        w, sc, report, failures, result = self.play('ask_timeout')
        self.assertEqual(result, (None, None)); self.assertEqual(failures, []); self.assertEqual(w.skips, [])
        v = sc.report['values']
        self.assertGreaterEqual(v['ask_unanswered']['seconds_since_the_question'], 65); self.assertGreaterEqual(v['ask_unanswered']['looks'], 8)
        self.assertIn('not agreed in time', v['ask_unanswered']['timeout_logged'])
        self.assertEqual(w.games[0].confirms, 0); self.assertFalse(w.games[0].order20)         # s0 never finished, nobody finished it
        self.assertEqual([g.up for g in w.games], [False, True]); self.assert_finished(w, (1,))
        self.assertGreaterEqual(v['ask_left']['seconds_to_cases'], 135); self.assertEqual(v['ask_left']['open_units'], [0, 1])
        self.assertIn('partial', ' '.join(k for k in v['ask_partial'])); self.assertTrue(report['gate_said_pass_s1_partial'])
        self.assertTrue(report['gate_said_pass_s1']); self.assertEqual(v['clean']['expected_stops'], ['s0'])

    def test_ask_timeout_mutants_fail(self):
        for kw, stage, name in ((dict(no_gate=True), 'ask_held', 'no_early_finish_without_agreement_s1_ask'),
                                (dict(partial_held=True), 'ask_partial', 'partial_delivered_his_own_s1'),                # a player who cannot make a partial delivery
                                (dict(trap=True), 'ask_held', 'back_at_the_terminal_menu_s1_ask'),
                                (dict(completes_on_timeout=True), 'ask_unanswered', 'other_cases_untouched_s0_unanswered')):
            w, sc, report, failures, result = self.play('ask_timeout', **kw)
            self.assertEqual(result, (stage, name), kw)

    def test_ask_timeout_a_player_never_stopped_and_a_stayer_without_cases_fail(self):
        w = EarlyWorld('ask'); sc, report, failures = early_scenario(w, 'ask_timeout'); w.stop = lambda slot, t: False
        self.assertEqual(play(sc), ('ask_left', 'stopped_s0'))
        w = EarlyWorld('ask', recover=False); sc, report, failures = early_scenario(w, 'ask_timeout')
        self.assertEqual(play(sc), ('ask_left', 'cases_back_after_the_lease'))

    # -- all
    def test_all_two_and_three_players(self):
        for players in (2, 3):
            w, sc, report, failures, result = self.play('all', players)
            self.assertEqual(result, (None, None), players); self.assertEqual(failures, []); self.assert_finished(w, range(players))
            v = sc.report['values']
            self.assertIn('held back, %d cases missing' % (4 - len(sc.split[players - 1])), v['all_held']['held_logged'])
            self.assertFalse(any('asked' in l for l in w.lines[players - 1].splitlines() if 'EARLYFINISH' in l))
            self.assertIn('rows untouched', v['all_again']['held_all_again_s%d' % (players - 1)]['handed'])
            self.assertEqual(w.asks, {}); self.assertEqual(w.tokens, {})
            self.assertTrue(report['gate_said_pass_s%d_partial' % (players - 1)])
        self.assertEqual([g.confirms for g in w.games], [1, 2, 2])   # three players: s0 completes; s1 and s2 each a partial and a last hand-in

    def test_all_mutants_fail(self):
        for kw, stage, name in ((dict(no_gate=True), 'all_held', 'no_early_finish_without_agreement_s1_all'),
                                (dict(all_as_ask=True), 'all_held', 'no_question_under_all_s1'),                          # rule all behaving as ask
                                (dict(all_lets_second=True), 'all_again', 'no_early_finish_without_agreement_s1_all_again'),
                                (dict(records=True), 'all_held', 'held_back_nothing_handed_in_s1_all'),
                                (dict(trap=True), 'all_held', 'back_at_the_terminal_menu_s1_all'),
                                (dict(partial_held=True), 'all_partial', 'partial_delivered_his_own_s1'),
                                (dict(holds_whole=True), 'all_last', 'cutscenes_skipped_s0')):
            w, sc, report, failures, result = self.play('all', **kw)
            self.assertEqual(result, (stage, name), kw)

    # -- allow
    def test_allow_passes_at_once_and_asks_nobody(self):
        for players in (2, 3):
            w, sc, report, failures, result = self.play('allow', players)
            self.assertEqual(result, (None, None), players); self.assertEqual(failures, []); self.assert_finished(w, range(players))
            self.assertFalse(any('EARLYFINISH' in t for t in w.lines.values()))
        w, sc, report, failures, result = self.play('allow', allow_as_ask=True)                  # rule allow behaving as ask
        self.assertEqual(result, ('allow_early', 'allow_is_never_held_back_s1'))

    def test_the_trace_is_switched_on_in_every_game_first(self):
        w, sc, report, failures, result = self.play('ask', 3)
        first = [i for i, c in enumerate(w.log) if c[1][:1] == ('puppet.handin',)]
        self.assertEqual([w.log[i][0] for i in first], [0, 1, 2]); self.assertEqual({w.log[i][1] for i in first}, {('puppet.handin', 'trace', 'on')})
        self.assertEqual(w.trace, {0, 1, 2})
        self.assertEqual(w.bad_commands, [])

    def test_a_missing_trace_is_a_check_not_a_stop(self):
        w = EarlyWorld('ask'); sc, report, failures = early_scenario(w, 'ask')
        w.trace_confirm = lambda g, carried, verdict: None            # the log has no HANDIN lines
        self.assertEqual(play(sc), (None, None))
        self.assertIn('gate_said_back_s1_ask', failures); self.assertIn('gate_said_pass_s1', failures)


if __name__ == '__main__':
    unittest.main()
