"""Offline coverage for the cutvote smoke (two players skip a story cutscene together under the server rule `cutscene_skip`): the
readers of the mod's log lines, every stage's decision with its negative cases (the skip went through while blocked, the count missing,
only one game leaving, different ids, a stuck scene, the hold not working, another player affected), the settings and registration, and
the whole scenario against a fake pair of games (terminal, Results screens, a chain of cutscenes and the planner's rules) with mutants
it must fail."""
import ast
import heapq
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import types
import unittest
import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)

KIT = Path(__file__).resolve().parents[1] / 'kit'
REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(KIT))
import feature_smoke  # noqa: E402

SMOKE = KIT / 'cutvote_smoke.py'
SOURCE = SMOKE.read_text()


def helpers():
    """The smoke's game-free head (everything before `CHOSEN_RULE = read_options()`), run on its own."""
    tree = ast.parse(SOURCE)
    stop = next(i for i, n in enumerate(tree.body) if isinstance(n, ast.Assign) and ast.unparse(n.targets[0]) == 'CHOSEN_RULE')
    scope = {'__name__': 'cutvote_head'}
    exec(compile(ast.Module(tree.body[1:stop], []), str(SMOKE), 'exec'), scope)
    return types.SimpleNamespace(**{k: v for k, v in scope.items() if not k.startswith('__')})


H = helpers()


def offline_env(**extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'CUTVOTE_')) and k not in ('W', 'T', 'EV')}
    env.update(extra)
    return env


def run(*args, **extra):
    return subprocess.run([sys.executable, '-B', str(SMOKE), *args], env=offline_env(**extra), capture_output=True, text=True, timeout=20)


def hexid(n):
    return f'{n:016x}'


# -- the lines the mod writes ------------------------------------------------------------------------------------------
SCENE = 'UI state: busy flags=Cutscene page=2:ui_cutscene_view phase=2 layers=3/0 world=1 item=unknown'
SCENE_SP = 'UI state: busy flags=Cutscene+SystemPause page=7:ui_loading_screen_menu_view phase=2 layers=3/0 world=1 item=unknown'
PAUSE = 'UI state: paused flags=Cutscene+SystemPause page=8:ui_demo_pause_menu_view phase=2 layers=3/0 world=1 item=unknown'
PLAY = 'UI state: gameplay flags=- page=unknown phase=2 layers=3/0 world=1 item=unknown'
LOAD = 'UI state: loading flags=Loading+SystemPause page=7:ui_loading_screen_menu_view phase=2 layers=4/0 world=1 item=unknown'
TERM = 'UI state: busy flags=TerminalOperation page=12:ui_HandcuffDevice_view phase=2 layers=3/0 world=1 item=unknown'
ANIM = 'UI state: busy flags=TerminalOperation+Cutscene page=unknown phase=2 layers=3/0 world=1 item=unknown'     # the hand-in animation
PAUSE_ANIM = 'UI state: paused flags=TerminalOperation+Cutscene+SystemPause page=2:ui_demo_pause_menu_view phase=2 layers=3/0 world=1 item=unknown'
RESULT = 'UI state: busy flags=TerminalOperation+Cutscene+Result page=0:ui_device_menu phase=2 layers=3/0 world=1 item=unknown'
ANIM_ID = 2520587383397173930


def ev(slot, t, kind, **kw):
    e = dict(slot=slot, t=t, kind=kind)
    if kind == 'ui':
        e.update(line=kw.get('line', ''), scene=kw.get('scene') or H.scene_kind(kw.get('line', '')))
    elif kind == 'identity':
        e.update(id=kw['id'], source=kw.get('source', 'fallback'), occ=kw.get('occ', 1))
    elif kind == 'state':
        e.update(id=kw['id'], source=kw.get('source', 'fallback'), occ=kw.get('occ', 1), active=kw.get('active', 1), skippable=kw.get('skippable', 1),
                 each=kw.get('each', 0), allow=kw.get('allow', 0), attempts=kw.get('attempts', 0))
    elif kind == 'planner':
        e.update(id=kw['id'], text=kw['text'])
    else:
        e.update(text=kw.get('text', ''))
    return e


def text(orders=(), cargo=(), units=(), readable=True):
    """missions.py's output as the native reader prints it. orders: (id, state, mask, instance); cargo: (unit, live); units: (unit, state)."""
    out = ['mission system 1234']
    for oid, state, mask, inst in orders:
        out.append(f' +108 id {oid:x} state {state} mask {mask:x} flags 0 instance {"yes" if inst else "no"} no 1 detail 0')
    out.append('array +108: 3 entries, states {}')
    out.append('cargo manager 5678 records %d' % len(cargo))
    for i, (unit, live) in enumerate(cargo):
        out.append(f' cargo {i} mission a flags204 0 point 0 live {live} kind 7 unit {unit} at 10.5,20.5,30.0')
    for unit, state in units:
        out.append(f' unit key {0xa | unit << 48:x} (mission a unit {unit}) state {state} raw 00')
    if readable:
        out.append('unit table 99: capacity 1024, rows in use 4')
    return '\r\n'.join(out) + '\r\n'


PROGRESS = [(0xa, 'Progress', 0, True), (0x14, 'Available', 0, False)]
DONE = [(0xa, 'Success', 4, False), (0x14, 'Progress', 0, True)]
START = dict(orders=PROGRESS, cargo=[(0, 2), (1, 2), (2, 2), (3, 2)], units=[(0, 0), (1, 0), (2, 0), (3, 0)])
FINISHED = dict(orders=DONE, cargo=[], units=[(0, 2), (1, 2), (2, 2), (3, 2)])


def snap(**kw):
    return H.parse_snapshot(text(**dict(START, **kw)))


class Readers(unittest.TestCase):
    def test_scene_kinds_from_the_ui_state_line(self):
        for line, want in ((SCENE, 'scene'), (SCENE_SP, 'scene'), (PAUSE, 'pause'), (PLAY, 'other'), (LOAD, 'other'), (TERM, 'other'),
                            (RESULT, 'other'), (ANIM, 'scene'), (PAUSE_ANIM, 'pause'), (None, 'none'), ('', 'none'),
                            ('UI state: busy flags=TerminalOperation+Cutscene page=0:ui_device_menu layers=3/0', 'other'),
                            ('UI state: busy flags=TerminalOperation+Cutscene layers=3/0', 'scene'),
                            ('UI state: busy flags=Cutscene+SystemPause page=2:ui_x layers=3/0', 'pause'),   # a stray pause page by its number
                            ('UI state: loading flags=unknown (mod not ticking: a command is still pending)', 'wait'),
                            ('UI state: busy flags=PrivateRoom+Cutscene page=2:x layers=3/0', 'scene'),
                            ('UI state: busy flags=Cutscene+TerminalOperation page=2:x layers=3/0', 'other'),
                            ('UI state: gameplay flags=- next=Cutscene page=unknown layers=3/0', 'other')):   # `next=` is not the flags
            self.assertEqual(H.scene_kind(line), want, line)

    def test_the_first_real_cutscene_has_no_system_pause_and_no_terminal(self):
        self.assertTrue(H.real_scene(SCENE))
        self.assertFalse(H.real_scene(SCENE_SP))
        self.assertFalse(H.real_scene(PAUSE))
        self.assertFalse(H.real_scene(TERM))
        self.assertFalse(H.real_scene(ANIM))     # the animation is a scene to the mod but not the chain's first
        self.assertFalse(H.real_scene(PLAY))
        self.assertTrue(H.is_results(RESULT))
        self.assertFalse(H.is_results(TERM))

    def test_log_lines_become_events(self):
        e = H.parse_event('CUTVOTE source=story-order-segment-fallback id=4611686018427387905 occurrence=2 active=1 skippable=1 each=0 allow=0 attempts=0')
        self.assertEqual((e['kind'], e['id'], e['occ'], e['active'], e['skippable'], e['each'], e['allow'], e['attempts']), ('state', 4611686018427387905, 2, 1, 1, 0, 0, 0))
        self.assertEqual(e['source'], 'story-order-segment-fallback')
        e = H.parse_event('CUTVOTE identity=movie-resource id=77 occurrence=1')
        self.assertEqual((e['kind'], e['source'], e['id'], e['occ']), ('identity', 'movie-resource', 77, 1))
        e = H.parse_event(f'CUTSCENE {hexid(77)} you voted to skip')
        self.assertEqual((e['kind'], e['id'], e['text']), ('planner', 77, 'you voted to skip'))
        self.assertEqual(H.parse_event(f'CUTSCENE {hexid(77)} skipped by vote: 2 of 2')['text'], 'skipped by vote: 2 of 2')
        self.assertEqual(H.parse_event('CUTSCENE the server is not answering: every player skips for themselves')['kind'], 'cutvote')
        self.assertEqual(H.parse_event('CUTVOTE menu interception unavailable; each player\'s skip applies')['kind'], 'cutvote')
        self.assertEqual(H.parse_event(SCENE)['scene'], 'scene')
        for ignored in ('OTHERS near 1', 'ORDER test', 'PAD script finished', ''):
            self.assertIsNone(H.parse_event(ignored))

    def test_missions_text(self):
        s = snap()
        self.assertTrue(s['ok'])
        self.assertEqual((s['carried'], s['units']), ([0, 1, 2, 3], {0: 0, 1: 0, 2: 0, 3: 0}))
        self.assertEqual(H.order_view(s, 10)['states'], ['Progress'])
        self.assertFalse(H.parse_snapshot(text(**dict(START, readable=False)))['ok'])
        self.assertFalse(H.parse_snapshot('')['ok'])
        # a handed-in case keeps a stored record of state 2 at 0,0,0: not carried
        stored = H.parse_snapshot(text(orders=PROGRESS, cargo=[(0, 2)], units=[(0, 2)]).replace('10.5,20.5,30.0', '0.0,0.0,0.0'))
        self.assertEqual(stored['carried'], [])

    def test_error_and_feature_lines(self):
        log = '\n'.join(['CUTVOTE identity=x id=1 occurrence=1', f'CUTSCENE {hexid(1)} entered (movie, skippable)', 'CUTVOTE menu interception unavailable; each',
                         f'CUTSCENE {hexid(1)} the game did not skip: skip it yourself', 'CUTSCENE the server is not answering: every player skips for themselves',
                         'CUTVOTE exception in step', 'ORDER crash text', 'UI state: crash x'])
        self.assertEqual(len(H.error_lines(log)), 4)
        self.assertEqual(H.error_lines(f'CUTSCENE {hexid(1)} the vote ran out: skip again to skip alone\nCUTSCENE {hexid(1)} left'), [])
        self.assertEqual(len(H.feature_lines(log)), 6)


class Settings(unittest.TestCase):
    def test_rule_option_is_taken_out_of_the_command_line(self):
        self.assertEqual(H.take_rule(['tag', '--dry'], {}), ('all', ['tag', '--dry']))
        self.assertEqual(H.take_rule(['tag', '--rule', 'host'], {}), ('host', ['tag']))
        self.assertEqual(H.take_rule(['--rule=each', 'tag'], {}), ('each', ['tag']))
        self.assertEqual(H.take_rule(['t'], {'CUTVOTE_RULE': 'majority'})[0], 'majority')
        for bad in (['--rule', 'half'], ['--rule'], ['--rule=players'], ['--rule=']):
            with self.assertRaises(ValueError):
                H.take_rule(bad, {})

    def test_defaults_and_limits(self):
        S = H.settings({}, 'all')
        self.assertEqual((S['block_s'], S['agree_s'], S['hold_s'], S['nobody_s'], S['host_slot']), (10.0, 15.0, 10.0, 60.0, 0))
        self.assertEqual(H.settings({'CUTVOTE_BLOCK_S': '20'}, 'all')['block_s'], 20.0)
        for bad in ({'CUTVOTE_BLOCK_S': '1'}, {'CUTVOTE_HOST_SLOT': '2'}, {'CUTVOTE_NOBODY_S': '5'}, {'CUTVOTE_TOTAL_S': '10'}):
            with self.assertRaises(ValueError):
                H.settings(bad, 'all')
        with self.assertRaises(ValueError):
            H.settings({}, 'players')

    def test_roles_and_stages_by_rule(self):
        self.assertEqual([H.roles(r) for r in ('all', 'majority', 'each')], [(0, 1)] * 3)
        self.assertEqual((H.roles('host', 0), H.roles('host', 1)), ((1, 0), (0, 1)))   # the asker is never the host under rule host
        self.assertEqual(H.stages_for('all'), ('see', 'hand_in', 'identity', 'blocked', 'agree', 'hold', 'rest', 'clean'))
        self.assertEqual(H.stages_for('each'), ('see', 'hand_in', 'identity', 'each', 'rest', 'clean'))   # stages 4 and 5 (and 6) skipped

    def test_the_hold_input_is_f10_held_3_and_a_half_seconds_through_pad_script(self):
        self.assertEqual(H.HOLD_PAD[0], 'key F10 3500')
        mod = REPO / 'mod'
        if mod.is_dir():   # confirm in the mod: F10 = 0x79 read through the scripted-key reader, and the pad parser knows F1..F12
            self.assertIn('modKey(0x79)', (mod / 'mod_runtime_cutscene.cpp').read_text())
            self.assertIn("b[0]=='F'", (mod / 'pad.cpp').read_text())


class Decisions(unittest.TestCase):
    def test_start_needs_four_open_rows_all_carried_and_the_order_under_way(self):
        self.assertTrue(H.decide_ready(snap())['ok'])
        self.assertFalse(H.decide_ready(snap(cargo=[(0, 2), (1, 2), (2, 2)]))['ok'])
        self.assertFalse(H.decide_ready(snap(units=[(0, 2), (1, 0), (2, 0), (3, 0)]))['ok'])
        self.assertFalse(H.decide_ready(snap(orders=DONE))['ok'])
        self.assertFalse(H.decide_ready(snap(cargo=[(0, 1), (1, 2), (2, 2), (3, 2)]))['ok'])
        self.assertFalse(H.decide_ready(H.parse_snapshot(text(**dict(START, readable=False))))['ok'])

    def test_the_finished_order_is_result_4_with_order_20_under_way(self):
        self.assertTrue(H.decide_rest(snap(**FINISHED))['ok'])
        self.assertFalse(H.decide_rest(snap())['ok'])
        self.assertFalse(H.decide_rest(snap(orders=[(0xa, 'Success', 4, False), (0x14, 'Available', 0, False)]))['ok'])
        self.assertFalse(H.decide_rest(snap(orders=[(0xa, 'Progress', 0, True), (0x14, 'Progress', 0, True)]))['ok'])
        self.assertFalse(H.decide_rest(H.parse_snapshot(''))['ok'])

    def test_the_server_rule_must_have_reached_the_mod(self):
        state = lambda each: ev(0, 1, 'state', id=5, each=each)
        self.assertTrue(H.decide_rule_state(state(0), 0)['ok'])
        self.assertFalse(H.decide_rule_state(state(1), 0)['ok'])    # still the player's own each: the policy was not read
        self.assertTrue(H.decide_rule_state(state(1), 1)['ok'])
        self.assertFalse(H.decide_rule_state(state(0), 1)['ok'])
        self.assertFalse(H.decide_rule_state(None, 0)['ok'])

    def test_gap_between_the_two_hand_ins(self):
        self.assertTrue(H.decide_gap(10, 25, 30)['ok'])
        self.assertEqual(H.decide_gap(10, 25, 30)['gap'], 15.0)
        self.assertFalse(H.decide_gap(10, 75, 30)['ok'])
        self.assertFalse(H.decide_gap(10, None, 30)['ok'])

    def test_identity_must_be_one_id_and_source_in_both_games(self):
        mk = lambda a, b: {0: a, 1: b}
        same = mk([(1.0, 7, 'fb', 'identity line'), (3.0, 7, 'fb', 'state answer')], [(1.5, 7, 'fb', 'identity line')])
        d = H.decide_identity(same)
        self.assertTrue(d['ok']); self.assertIn('id 7', d['why'])
        self.assertEqual(d['ids']['s0'][0], dict(t=1.0, id=7, source='fb', origin='identity line'))
        self.assertFalse(H.decide_identity(mk([(1, 7, 'fb', 'x')], [(1, 8, 'fb', 'x')]))['ok'])            # different ids
        self.assertFalse(H.decide_identity(mk([(1, 7, 'fb', 'x')], [(1, 7, 'movie', 'x')]))['ok'])         # same id, different source
        self.assertFalse(H.decide_identity(mk([(1, 7, 'fb', 'x')], []))['ok'])                              # one game named nothing
        self.assertFalse(H.decide_identity(mk([(1, 7, 'fb', 'x'), (2, 9, 'fb', 'x')], [(1, 7, 'fb', 'x')]))['ok'])   # an id that changes in a scene
        self.assertIn('different identities', H.decide_identity(mk([(1, 7, 'fb', 'x')], [(1, 8, 'fb', 'x')]))['why'])

    def test_id_reuse_within_the_chain_is_reported(self):
        events = [ev(s, 10 + 20 * n, 'identity', id=i, occ=n + 1) for s in (0, 1) for n, i in enumerate((11, 22, 33, 11))]
        r = H.id_reuse(events)
        self.assertEqual(r['reused'], {'s0': {'11': [1, 4]}, 's1': {'11': [1, 4]}})
        self.assertTrue(r['chain_equal'])
        self.assertEqual([x['id'] for x in r['per_game']['s0']], [11, 22, 33, 11])
        distinct = [ev(0, 1, 'identity', id=1, occ=1), ev(0, 2, 'identity', id=2, occ=2), ev(1, 1, 'identity', id=1, occ=1), ev(1, 2, 'identity', id=3, occ=2)]
        r = H.id_reuse(distinct)
        self.assertEqual((r['reused'], r['chain_equal'], r['first_difference']), ({'s0': {}, 's1': {}}, False, 1))
        self.assertEqual(H.id_reuse([ev(0, 1, 'identity', id=1), ev(1, 1, 'identity', id=1), ev(1, 2, 'identity', id=2, occ=2)])['chain_equal'], False)

    def test_leaving_ignores_the_pause_page_and_a_state_answer(self):
        e = [ev(0, 5, 'ui', line=PAUSE), ev(0, 6, 'ui', line=SCENE), ev(0, 7, 'state', id=5, active=0)]
        self.assertIsNone(H.left_at(e, 0, 4, 5))
        self.assertEqual(H.left_at(e + [ev(0, 8, 'ui', line=LOAD)], 0, 4, 5), 8)
        self.assertEqual(H.left_at([ev(0, 9, 'identity', id=6)], 0, 4, 5), 9)          # the next scene
        self.assertIsNone(H.left_at([ev(0, 9, 'identity', id=5)], 0, 4, 5))            # the same scene again
        self.assertIsNone(H.left_at([ev(1, 8, 'ui', line=LOAD)], 0, 4, 5))             # another game
        self.assertIsNone(H.left_at([ev(0, 3, 'ui', line=LOAD)], 0, 4, 5))             # before the press
        self.assertIsNone(H.left_at([ev(0, 20, 'ui', line=LOAD)], 0, 4, 5, t1=14))     # after the window

    def blocked(self, extra=(), state_first=None, state_second=None, voted=True):
        sid = 5
        e = [ev(0, 12, 'ui', line=PAUSE), ev(0, 14, 'ui', line=SCENE)]
        if voted:
            e.append(ev(0, 13.5, 'planner', id=sid, text='you voted to skip'))
        e += list(extra)
        states = {0: state_first or ev(0, 25, 'state', id=sid, allow=0), 1: state_second or ev(1, 25, 'state', id=sid)}
        return H.decide_blocked(e, 0, 1, sid, 11, 24, states)

    def test_blocked_holds_when_the_scene_stays_the_vote_is_counted_and_the_other_game_is_untouched(self):
        d = self.blocked()
        self.assertTrue(d['blocked']['ok'] and d['counted']['ok'] and d['other_ok']['ok'], d)
        self.assertIn('allow=0', d['blocked']['why'])

    def test_blocked_fails_when_the_skip_went_through_while_blocked(self):
        d = self.blocked(extra=[ev(0, 18, 'ui', line=LOAD)])
        self.assertFalse(d['blocked']['ok']); self.assertIn('went through', d['blocked']['why']); self.assertIn('ended by itself', d['blocked']['why'])
        d = self.blocked(extra=[ev(0, 18, 'ui', line=LOAD), ev(0, 17.5, 'planner', id=5, text='skipped by vote: 1 of 2')])
        self.assertFalse(d['blocked']['ok']); self.assertNotIn('ended by itself', d['blocked']['why'])
        self.assertFalse(self.blocked(extra=[ev(0, 18, 'identity', id=6)])['blocked']['ok'])   # the next scene began
        self.assertFalse(self.blocked(extra=[ev(0, 17.5, 'planner', id=5, text='skipped by vote: 1 of 2')])['blocked']['ok'])   # decided with one vote
        self.assertFalse(self.blocked(state_first=ev(0, 25, 'state', id=5, allow=1))['blocked']['ok'])    # the game would allow its own skip
        self.assertFalse(self.blocked(state_first=ev(0, 25, 'state', id=5, active=0))['blocked']['ok'])
        d = H.decide_blocked([ev(0, 14, 'planner', id=5, text='you voted to skip')], 0, 1, 5, 11, 24, {0: None, 1: ev(1, 25, 'state', id=5)})
        self.assertFalse(d['blocked']['ok']); self.assertIn('no `cutvote state`', d['blocked']['why'])

    def test_blocked_fails_when_the_count_is_missing(self):
        d = self.blocked(voted=False)
        self.assertTrue(d['blocked']['ok']); self.assertFalse(d['counted']['ok']); self.assertIn('not counted', d['counted']['why'])
        wrong = [ev(0, 13, 'planner', id=99, text='you voted to skip')]   # a vote for another scene counts for nothing
        self.assertFalse(self.blocked(voted=False, extra=wrong)['counted']['ok'])
        late = [ev(0, 30, 'planner', id=5, text='you voted to skip')]      # after the window
        self.assertFalse(self.blocked(voted=False, extra=late)['counted']['ok'])
        counted = self.blocked(extra=[ev(1, 15, 'cutvote', text='CUTVOTE HUD Skip the cutscene: 1 of 2 voted, 2 needed')])
        self.assertEqual(len(counted['count_text']), 1)

    def test_blocked_fails_when_the_other_player_is_affected(self):
        self.assertFalse(self.blocked(extra=[ev(1, 18, 'ui', line=LOAD)])['other_ok']['ok'])
        self.assertFalse(self.blocked(extra=[ev(1, 18, 'planner', id=5, text='already decided by the group: skipping')])['other_ok']['ok'])
        self.assertFalse(self.blocked(state_second=ev(1, 25, 'state', id=5, active=0))['other_ok']['ok'])
        self.assertFalse(self.blocked(state_second=ev(1, 25, 'state', id=6))['other_ok']['ok'])
        self.assertTrue(self.blocked()['other_ok']['ok'])

    def test_agree_needs_both_games_out_of_the_scene_in_time(self):
        both = [ev(0, 22, 'ui', line=LOAD), ev(1, 23, 'ui', line=LOAD)]
        d = H.decide_agree(both, 0, 1, 5, 20, 15)
        self.assertTrue(d['ok']); self.assertEqual(d['left'], {'s0': 2, 's1': 3})
        d = H.decide_agree(both[:1], 0, 1, 5, 20, 15)
        self.assertFalse(d['ok']); self.assertIn('only one game left', d['why'])                  # only one game leaving
        self.assertFalse(H.decide_agree([], 0, 1, 5, 20, 15)['ok'])
        self.assertFalse(H.decide_agree([ev(0, 22, 'ui', line=LOAD), ev(1, 40, 'ui', line=LOAD)], 0, 1, 5, 20, 15)['ok'])   # too late
        self.assertFalse(H.decide_agree([ev(0, 5, 'ui', line=LOAD), ev(1, 5, 'ui', line=LOAD)], 0, 1, 5, 20, 15)['ok'])    # before the press

    def hold(self, extra=(), held=True, state=True, faults_ok=True):
        e = list(extra)
        if held:
            e.append(ev(0, 13, 'planner', id=5, text='skip held: skipping alone'))
        return H.decide_hold(e, 0, 1, 5, 10, 10, ev(1, 22, 'state', id=5) if state is True else state, faults_ok)

    def test_hold_leaves_alone_while_the_other_game_stays(self):
        d = self.hold(extra=[ev(0, 15, 'ui', line=LOAD)])
        self.assertTrue(d['first_left']['ok'] and d['second_ok']['ok'] and d['second_unbroken']['ok'], d)

    def test_hold_not_working_is_a_failure(self):
        self.assertFalse(self.hold()['first_left']['ok'])                                              # nobody left
        d = self.hold(extra=[ev(0, 15, 'ui', line=LOAD)], held=False)
        self.assertFalse(d['first_left']['ok']); self.assertIn('never said', d['first_left']['why'])   # it ended another way
        self.assertFalse(self.hold(extra=[ev(0, 25, 'ui', line=LOAD)])['first_left']['ok'])           # too slow

    def test_hold_that_affects_the_other_game_is_a_failure(self):
        base = [ev(0, 15, 'ui', line=LOAD)]
        self.assertFalse(self.hold(extra=base + [ev(1, 16, 'ui', line=LOAD)])['second_ok']['ok'])
        self.assertFalse(self.hold(extra=base + [ev(1, 16, 'planner', id=5, text='skipped by vote: 2 of 2')])['second_ok']['ok'])
        self.assertFalse(self.hold(extra=base, state=ev(1, 22, 'state', id=5, active=0))['second_ok']['ok'])
        self.assertFalse(self.hold(extra=base, state=None)['second_unbroken']['ok'])                  # not answering
        self.assertFalse(self.hold(extra=base, faults_ok=False)['second_unbroken']['ok'])             # a crash record
        later = base + [ev(1, 40, 'ui', line=LOAD)]                                                    # it ended long after: fine
        self.assertTrue(self.hold(extra=later)['second_ok']['ok'])

    def test_each_ends_the_scene_at_once_and_leaves_the_other_game_alone(self):
        self.assertTrue(H.decide_each([ev(0, 12, 'ui', line=LOAD)], 0, 1, 5, 10, 10)['first_left']['ok'])
        d = H.decide_each([], 0, 1, 5, 10, 10)
        self.assertFalse(d['first_left']['ok'])
        d = H.decide_each([ev(0, 12, 'ui', line=LOAD), ev(1, 13, 'ui', line=LOAD)], 0, 1, 5, 10, 10)
        self.assertTrue(d['first_left']['ok']); self.assertFalse(d['other_ok']['ok'])
        d = H.decide_each([ev(0, 12, 'ui', line=LOAD), ev(1, 12.5, 'planner', id=5, text='skipped by vote: 1 of 1')], 0, 1, 5, 10, 10)
        self.assertFalse(d['other_ok']['ok'])

    def test_nobody_can_skip_is_a_still_ui_in_both_scenes_for_a_minute(self):
        self.assertTrue(H.nobody_can_skip(0, 61, ['scene', 'scene'], 60))
        self.assertTrue(H.nobody_can_skip(0, 61, ['pause', 'scene'], 60))
        self.assertFalse(H.nobody_can_skip(0, 59, ['scene', 'scene'], 60))
        self.assertFalse(H.nobody_can_skip(0, 90, ['scene', 'other'], 60))
        self.assertFalse(H.nobody_can_skip(0, 90, [], 60))


# -- the fake pair ------------------------------------------------------------------------------------------------------
CHAIN = (111, 222, 333, 111)       # the scene ids of the chain; the fourth reuses the first's
SCENE_S = 120.0                    # a scene's own length
RULE_AFTER = 12.0                  # when the policy answer reaches the mod


class Stop(Exception):
    """A require that failed: the run ends here (the real one goes to its normal ending)."""


class Game:
    def __init__(self, world, slot):
        self.w, self.slot = world, slot
        self.phase, self.last_ui, self.pending, self.full = 'play', None, [], ''
        self.confirms = self.presses = 0
        self.entered = 0
        self.idx, self.occ, self.until, self.voted, self.after = -1, 0, None, False, None
        self.decided = self.held = False
        self.hold_at = None
        self.order_done = False
        self.refresh()

    def sid(self):
        base = ANIM_ID if self.phase in ('anim', 'animpause') else CHAIN[self.idx]
        return base + (1 if self.w.mutant == 'ids_differ' and self.slot == 1 else 0)

    def hexid(self):
        return hexid(self.sid())

    def in_scene(self):
        return self.phase in ('scene', 'pause', 'anim', 'animpause')

    def ui(self):
        return {'play': PLAY, 'done': PLAY, 'terminal': TERM, 'results': RESULT, 'loading': LOAD, 'scene': SCENE, 'pause': PAUSE,
                'anim': ANIM, 'animpause': PAUSE_ANIM}[self.phase]

    def emit(self, line):
        self.pending.append(line); self.full += line + '\n'

    def refresh(self):
        line = self.ui()
        if line != self.last_ui:
            self.last_ui = line; self.emit(line)

    def text(self):
        return text(**dict(START, **FINISHED)) if self.order_done else text(**START)

    def state_line(self, now):
        each = 1 if self.w.rule == 'each' or now < RULE_AFTER or self.w.mutant == 'rule_not_reached' or (self.w.mutant == 'each_in_scene' and self.in_scene()) else 0
        if not self.in_scene():
            return f'CUTVOTE source=story-order-segment-fallback id=0 occurrence={self.occ} active=0 skippable=0 each={each} allow=1 attempts=0'
        allow = 1 if (self.w.rule == 'each' or self.decided or self.held) else 0
        return f'CUTVOTE source=story-order-segment-fallback id={self.sid()} occurrence={self.occ} active=1 skippable=1 each={each} allow={allow} attempts=0'

    def enter_scene(self, now):
        self.idx += 1
        if self.idx >= len(CHAIN):
            self.phase = 'done'; self.refresh(); return
        self.occ += 1; self.phase = 'scene'; self.until = now + SCENE_S
        self.voted = self.decided = self.held = False
        self.emit(f'CUTVOTE identity=story-order-segment-fallback id={self.sid()} occurrence={self.occ}')
        self.emit(f'CUTSCENE {self.hexid()} entered (acting, skippable)')
        if self.w.mutant == 'error_line' and self.idx == 0:
            self.emit('CUTVOTE menu interception unavailable; each player\'s skip applies')
        self.refresh()

    def leave_scene(self, now):
        if not self.in_scene():
            return
        self.emit(f'CUTSCENE {self.hexid()} left' + (' (skipped by the group)' if self.decided else ''))
        if self.phase in ('anim', 'animpause'):
            self.phase = 'results'          # the animation leads to the Results screens, not to a loading screen
        else:
            self.phase = 'loading'; self.after = 'scene'; self.until = now + 1.5
        self.refresh()

    def cast_vote(self, now):
        w = self.w
        self.voted = True
        if w.mutant != 'no_count':
            self.emit(f'CUTSCENE {self.hexid()} you voted to skip')
        other = w.games[1 - self.slot]
        together = other.in_scene() and other.sid() == self.sid()
        if w.mutant == 'skip_through' or not together or w.rule == 'each':
            self.decided = True; w.schedule(now + 1.0, self.leave_scene); return
        if w.mutant == 'other_affected':
            w.schedule(now + 1.0, other.leave_scene)
        need = other.voted if w.rule in ('all', 'majority') else w.games[w.host].voted
        if w.mutant == 'deadlock':
            need = False
        if need and self.voted:
            self.decided = other.decided = True
            for g in (self, other):
                g.emit(f'CUTSCENE {g.hexid()} skipped by vote: 2 of 2')
            if w.mutant == 'one_leaves':
                w.schedule(now + 1.5, self.leave_scene)
            else:
                w.schedule(now + 1.5, self.leave_scene); w.schedule(now + 1.5, other.leave_scene)

    def press(self, verb, key, ms, now, parts):
        w = self.w
        if verb == 'key' and key == 'F' and self.phase == 'play':
            self.presses += 1
            if self.slot == 1 and w.mutant == 'slow_terminal' and self.presses < 3:
                return
            self.phase = 'terminal'
        elif verb == 'key' and key == 'ENTER' and ms == 1500 and self.phase == 'terminal':
            self.confirms += 1
            if w.mutant == 'swallow_first' and self.confirms == 1:
                return                      # a late tutorial box took the press: the list stays up
            self.order_done = True
            self.phase = 'anim'; self.until = now + 40.0; self.voted = self.decided = self.held = False; self.occ += 1
            self.emit(f'CUTVOTE identity=story-order-segment-fallback id={self.sid()} occurrence={self.occ}')
            self.emit(f'CUTSCENE {self.hexid()} entered (acting, skippable)')
        elif verb == 'key' and key == 'ENTER' and self.phase == 'anim':
            self.phase = 'animpause'        # a stray second press lands in the animation and opens its pause page
        elif verb == 'tap' and key == 'ESC' and self.phase in ('pause', 'animpause'):
            self.phase = 'scene' if self.phase == 'pause' else 'anim'     # ESC is Continue: no vote
        elif self.phase == 'results' and (key in ('LMB', 'ENTER')):
            self.phase = 'loading'; self.after = 'scene'; self.until = now + 2.0
        elif verb == 'point' and parts[1] == '0.855' and self.in_scene() and w.mutant not in ('stuck', 'each_ignored'):
            if w.rule == 'each':
                self.decided = True; w.schedule(now + 0.5, self.leave_scene)
            elif self.phase in ('scene', 'anim'):
                self.phase = 'pause' if self.phase == 'scene' else 'animpause'
        elif verb == 'tap' and key == 'ENTER' and self.phase in ('pause', 'animpause'):
            self.phase = 'scene' if self.phase == 'pause' else 'anim'; self.cast_vote(now)
        elif verb == 'key' and key == 'F10' and self.in_scene() and w.mutant not in ('hold_broken', 'stuck'):
            w.schedule(now + ms / 1000.0, self.hold_done)
        self.refresh()

    def hold_done(self, now):
        if not self.in_scene():
            return
        self.held = True
        self.emit(f'CUTSCENE {self.hexid()} skip held: skipping alone')
        self.w.schedule(now + 1.0, self.leave_scene)
        if self.w.mutant == 'hold_drags':
            other = self.w.games[1 - self.slot]
            other.decided = True
            other.emit(f'CUTSCENE {other.hexid()} already decided by the group: skipping') if other.in_scene() else None
            self.w.schedule(now + 1.0, other.leave_scene)

    def tick(self, now):
        if self.phase == 'loading' and now >= self.until:
            self.enter_scene(now)
        elif self.phase == 'scene' and now >= self.until and self.w.mutant != 'stuck':
            self.leave_scene(now)
        elif self.phase == 'anim' and now >= self.until:
            self.leave_scene(now)
        elif self.phase == 'animpause':
            self.until += 0.1               # a paused animation does not run on
        self.refresh()


class World:
    def __init__(self, rule='all', mutant=None, host=0):
        self.rule, self.mutant, self.host = rule, mutant, host
        self.queue, self.n = [], 0
        self.games = [Game(self, 0), Game(self, 1)]
        self.pictures, self.skips = [], []

    def schedule(self, t, fn):
        self.n += 1
        heapq.heappush(self.queue, (t, self.n, fn))

    def tick(self, now):
        while self.queue and self.queue[0][0] <= now:
            t, _, fn = heapq.heappop(self.queue)
            fn(t)
        for g in self.games:
            g.tick(now)


class FakeIO:
    def __init__(self, world):
        self.w, self.t = world, 0.0
        self.faults_ok = world.mutant != 'faults'

    def clock(self):
        return self.t

    def advance(self, until):
        while self.t < until - 1e-9:
            self.t = round(min(self.t + 0.1, until), 3)
            self.w.tick(self.t)

    def sleep(self, s):
        self.advance(self.t + s)

    def shown(self):
        return True

    def pad(self, slot, lines, timeout=60, wait=True):
        g, offset = self.w.games[slot], 0.0
        for line in lines:
            parts = line.split()
            if parts[0] == 'wait':
                offset += int(parts[1]) / 1000
                continue
            ms = int(parts[-1]) if parts[-1].isdigit() else 200
            key = parts[1] if parts[0] in ('key', 'tap') else parts[-1]
            self.w.schedule(self.t + offset, lambda now, g=g, v=parts[0], k=key, ms=ms, p=parts: g.press(v, k, ms, now, p))
            offset += ms / 1000 + (0.2 if parts[0] in ('tap', 'press', 'click') else 0)
        end = self.t + max(offset, 0.1)
        if not wait:
            return dict(end=end)
        self.advance(end)
        return 'PAD script finished'

    def pad_finished(self, slot, token):
        return self.t >= token['end']

    def cmd(self, slot, *words):
        g = self.w.games[slot]
        if words[:3] == ('puppet.ui', 'cutvote', 'state'):
            g.emit(g.state_line(self.t))
        elif words[:2] == ('puppet.ui', 'state'):
            g.emit(g.ui())

    def ui(self, slot):
        return self.w.games[slot].ui()

    def new_lines(self, slot):
        g = self.w.games[slot]
        out, g.pending = g.pending, []
        return out

    def wait_state(self, slot, pred, timeout):
        end = self.t + timeout
        while True:
            line = self.ui(slot)
            if pred(line):
                return line
            if self.t >= end:
                return None
            self.sleep(0.5)

    def wait_layers(self, slot, want, timeout):
        return self.wait_state(slot, lambda s: H.layer_count(s) == want, timeout)

    def snapshot(self, slot):
        return self.w.games[slot].text()

    def settle_world(self, slot):
        pass

    def picture(self, slot, name):
        self.w.pictures.append((slot, name))

    def faults(self):
        return self.faults_ok

    def alive(self, slots=None):
        return True

    def log(self, slot):
        return self.w.games[slot].full

    def skip(self, name, why):
        self.w.skips.append(name)


def play(rule='all', mutant=None, host=0, env=None, only=None, **replace):
    """Run the scenario's stages on a fake pair: (checks, report, the require that stopped the run or None, world, scenario)."""
    world = World(rule, mutant, host)
    io = FakeIO(world)
    checks, report = {}, {}

    def check(name, value):
        checks[name] = bool(value)
        return bool(value)

    def require(name, value):
        if not check(name, value):
            raise Stop(name)
        return value
    S = H.settings(dict(env or {}, CUTVOTE_HOST_SLOT=str(host)), rule)
    sc = H.Scenario(io, check, require, report, S)
    stopped = None
    try:
        for name, stage in sc.stages():
            if only and name not in only:
                continue
            stage()
    except Stop as e:
        stopped = str(e)
    return checks, report, stopped, world, sc


def failed(checks):
    return sorted(k for k, v in checks.items() if not v)


class Scenarios(unittest.TestCase):
    def test_every_rule_passes_on_a_faithful_fake(self):
        for rule in ('all', 'majority', 'host', 'each'):
            with self.subTest(rule=rule):
                checks, report, stopped, world, sc = play(rule)
                self.assertIsNone(stopped)
                self.assertEqual(failed(checks), [], failed(checks))
                self.assertTrue(all(g.phase == 'done' and g.order_done for g in world.games))
                for name in H.stages_for(rule):
                    self.assertIn(name, report['values'] if name != 'clean' else report['values'])
                self.assertTrue({'rule_reached_s0', 'identity_same_in_both', 'order_completed_s1', 'no_crash_records', 'no_error_lines'} <= set(checks))
                if rule == 'each':
                    self.assertIn('each_press_ended_the_scene', checks)
                    self.assertNotIn('blocked_vote_counted', checks)
                else:
                    self.assertTrue({'blocked_scene_not_ended_in_asker', 'blocked_vote_counted', 'blocked_other_game_unaffected',
                                     'agree_both_left_in_time', 'hold_first_left_alone', 'hold_other_game_stays', 'hold_other_game_unbroken'} <= set(checks))
                    self.assertNotIn('each_press_ended_the_scene', checks)

    def test_the_host_rule_is_asked_by_the_non_host(self):
        checks, report, stopped, world, sc = play('host', host=0)
        self.assertEqual((sc.first, sc.second), (1, 0))
        self.assertEqual(report['values']['blocked']['first'], 1)
        self.assertEqual(failed(checks), [])
        checks, report, stopped, world, sc = play('host', host=1)
        self.assertEqual((sc.first, sc.second), (0, 1))
        self.assertEqual(failed(checks), [])

    def test_the_report_keeps_the_evidence(self):
        checks, report, stopped, world, sc = play('all')
        v = report['values']
        self.assertEqual(v['identity']['judged'][:9], 'both name')
        self.assertEqual(sorted(v['identity']['ids']), ['s0', 's1'])
        self.assertTrue(all(x['origin'] in ('identity line', 'state answer') and 't' in x for ids in v['identity']['ids'].values() for x in ids))
        self.assertEqual(v['blocked']['pictures'], ['cutvote-blocked-s0', 'cutvote-blocked-s1'])
        self.assertTrue({(0, 'cutvote-blocked-s0'), (1, 'cutvote-blocked-s1')} <= set(world.pictures))
        self.assertTrue(v['blocked']['counted']['ok'])
        self.assertTrue(any('you voted to skip' in line for line in v['blocked']['events']))
        self.assertTrue(v['hand_in']['confirm_gap']['ok'] and v['hand_in']['start_gap']['ok'])
        self.assertTrue(v['rest']['seconds'] > 0)
        # the id reuse the one-game test saw: the fourth scene of the fake chain reuses the first's id and the report says so
        reuse = v['clean']['id_reuse']
        self.assertEqual(reuse['reused']['s0'], {'111': [2, 5]})      # occurrence 1 is the hand-in animation
        self.assertTrue(reuse['chain_equal'])
        self.assertTrue(report['timeline'])

    def test_a_swallowed_confirm_is_pressed_again_and_a_stray_pause_is_closed_with_esc(self):
        checks, report, stop, world, sc = play('all', 'swallow_first', only=('see', 'hand_in'))
        self.assertIsNone(stop)
        self.assertEqual(report['values']['hand_in']['confirm_repeats'], {'s0': 1, 's1': 1})
        # a stray extra press in the animation opens its pause page: ESC closes it, never Skip (no vote is cast)
        world = World('all'); io = FakeIO(world); g = world.games[0]
        g.phase = 'anim'; g.until = 999; g.voted = False
        g.press('key', 'ENTER', 1500, 0, ['key', 'ENTER', '1500'])
        self.assertEqual(g.phase, 'animpause')
        g.press('tap', 'ESC', 200, 0, ['tap', 'ESC'])
        self.assertEqual((g.phase, g.voted), ('anim', False))

    def test_the_animation_is_waited_for_not_pressed_and_both_ids_are_recorded(self):
        checks, report, stop, world, sc = play('all', only=('see', 'hand_in'))
        v = report['values']['hand_in']
        self.assertEqual(v['results_screens']['pressed'] > 0, True)
        self.assertEqual(v['results_screens']['esc_closed_pauses'], 0)
        self.assertGreater(v['results_screens']['seconds'], 30)       # the 40 s animation played out untouched
        ids = {s: {x[1] for x in samples} for s, samples in ((k, v['ids_before_chain'][k]) for k in v['ids_before_chain'])}
        self.assertEqual(ids['s0'], {ANIM_ID}); self.assertEqual(ids['s1'], {ANIM_ID})

    def test_a_game_saying_each_1_in_a_scene_fails_the_identity_stage(self):
        self.mutant('all', 'each_in_scene', ['identity_rule_in_force'])
        e = [ev(0, 5, 'state', id=1, each=1)]
        self.assertFalse(H.decide_rule_in_force(e, (0, 1), 'all', 0)['ok'])
        self.assertTrue(H.decide_rule_in_force(e, (0, 1), 'each', 0)['ok'])
        self.assertTrue(H.decide_rule_in_force([ev(0, 5, 'state', id=1, active=0, each=1)], (0, 1), 'all', 0)['ok'])
        self.assertFalse(H.decide_rule_in_force([ev(1, 5, 'cutvote', text="CUTVOTE menu interception unavailable; each player's skip applies")], (0, 1), 'majority', 0)['ok'])
        self.assertTrue(H.decide_rule_in_force([ev(0, 5, 'state', id=1, each=0)], (0, 1), 'all', 0)['ok'])

    def test_blocked_scene_does_not_end_and_the_other_game_is_in_it(self):
        checks, report, stopped, world, sc = play('all', only=('see', 'hand_in', 'identity', 'blocked'))
        self.assertTrue(checks['blocked_scene_not_ended_in_asker'])
        self.assertTrue(all(g.in_scene() for g in world.games))

    def mutant(self, rule, name, failing, stopped=None):
        checks, report, stop, world, sc = play(rule, name)
        self.assertEqual(stop, stopped, (name, stop, failed(checks)))
        for check in failing:
            self.assertIn(check, checks)
            self.assertFalse(checks[check], (name, check, failed(checks)))
        return checks, report, world

    def test_skip_through_while_blocked_fails(self):
        self.mutant('all', 'skip_through', ['blocked_scene_not_ended_in_asker'])
        self.mutant('majority', 'skip_through', ['blocked_scene_not_ended_in_asker'])

    def test_missing_count_fails(self):
        self.mutant('all', 'no_count', ['blocked_vote_counted'])

    def test_another_player_affected_fails(self):
        self.mutant('all', 'other_affected', ['blocked_other_game_unaffected'])

    def test_only_one_game_leaving_after_the_agreement_fails(self):
        self.mutant('all', 'one_leaves', ['agree_both_left_in_time'])

    def test_different_ids_fail_the_identity_stage_and_the_chain(self):
        checks, report, world = self.mutant('all', 'ids_differ', ['identity_same_in_both', 'chain_ids_agree'])
        ids = report['values']['identity']['ids']
        self.assertNotEqual({x['id'] for x in ids['s0']}, {x['id'] for x in ids['s1']})   # every id is reported, not only the verdict

    def test_a_hold_that_does_nothing_fails(self):
        self.mutant('all', 'hold_broken', ['hold_first_left_alone'])

    def test_a_hold_that_takes_the_other_game_along_fails(self):
        self.mutant('all', 'hold_drags', ['hold_other_game_stays'])

    def test_each_that_ignores_the_press_fails(self):
        # the press does nothing, so the rest stage finds nobody able to skip, records it and holds F10 in both (the fake's hold works)
        self.mutant('each', 'each_ignored', ['each_press_ended_the_scene', 'nobody_could_skip_never'])

    def test_a_server_rule_that_never_reached_the_mod_stops_the_run_at_once(self):
        self.mutant('all', 'rule_not_reached', ['rule_reached_s0'], stopped='rule_reached_s0')

    def test_a_late_second_player_fails_the_gap(self):
        self.mutant('all', 'slow_terminal', ['both_confirmed_within_gap'])

    def test_crash_records_and_error_lines_fail_the_ending(self):
        self.mutant('all', 'faults', ['no_crash_records'])
        self.mutant('all', 'error_line', ['no_error_lines', 'identity_rule_in_force'])

    def test_a_stuck_scene_ends_the_run_with_a_named_failure_in_bounded_time(self):
        checks, report, stop, world, sc = play('all', 'stuck')
        self.assertEqual(stop, 'next_scene_both')                     # nothing ends the first scene: no second scene ever comes
        self.assertFalse(checks['agree_both_left_in_time'])
        self.assertLess(sc.io.clock(), 2400 + 200)                    # the run's own budget
        again = play('each', 'stuck')
        self.assertFalse(again[0]['each_press_ended_the_scene'])      # the press does nothing: judged, then the rest stage is stuck too
        self.assertIn(again[2], ('rest_not_stuck_s0', 'rest_not_stuck_s1', 'rest_reached_gameplay'))

    def test_nobody_can_skip_is_recorded_and_the_hold_is_pressed_in_both(self):
        checks, report, stop, world, sc = play('all', 'deadlock', only=('see', 'hand_in', 'identity', 'rest', 'clean'))
        v = report['values']['rest']
        self.assertGreaterEqual(len(v['nobody_could_skip']), 1)
        self.assertEqual(sorted(v['nobody_could_skip'][0]['ui']), ['s0', 's1'])
        self.assertFalse(checks['nobody_could_skip_never'])
        self.assertTrue(all(g.phase == 'done' for g in world.games))   # the held F10 got them out (the fake's hold works alone)

    def test_total_budget_ends_a_run(self):
        checks, report, stop, world, sc = play('each', 'stuck', env=dict(CUTVOTE_TOTAL_S='300', CUTVOTE_STUCK_S='600'))
        self.assertEqual(stop, 'rest_reached_gameplay')
        self.assertLess(sc.io.clock(), 300 + 60)


class Registration(unittest.TestCase):
    def test_dry_plan_lists_the_stages_rule_and_policy_set(self):
        for rule, stages in (('all', H.STAGES), ('majority', H.STAGES), ('host', H.STAGES), ('each', H.STAGES_EACH)):
            r = run('--rule', rule, '--dry')
            self.assertEqual(r.returncode, 0, r.stderr)
            plan = json.loads(r.stdout)
            self.assertEqual((plan['feature'], plan['rule'], plan['policy_set'], plan['stages']), ('cutvote', rule, f'cutscene_skip={rule}', list(stages)))
            self.assertEqual(plan['baseline'], 'ep1 --only autosave1')
            self.assertIn('cutscene_skip', plan['config_keys'])
            self.assertIn('group_orders', plan['config_keys'])
            # share_story_cases is set (to false): it defaults on with the case ledger and group_orders since 2026-12-04, and the
            # ledger keeps each story unit once for the group, so the second game would start with none (zq/zb start_ready_s0).
            self.assertIn('share_story_cases', plan['config_keys'])
            self.assertFalse(plan['live_verified'])
        self.assertEqual(json.loads(run('--plan').stdout)['rule'], 'all')
        self.assertEqual(json.loads(run('--plan', CUTVOTE_RULE='host').stdout)['rule'], 'host')
        self.assertEqual(json.loads(run('tag', '--rule=each', '--dry').stdout)['rule'], 'each')

    def test_bad_rule_is_refused_offline(self):
        for args in (['--rule', 'half', '--dry'], ['--rule'], ['--rule=players', '--plan']):
            r = run(*args)
            self.assertNotEqual(r.returncode, 0)
        self.assertEqual(run('--help').returncode, 0)

    def test_registered_as_a_group_feature_smoke(self):
        table = (KIT / 'dskit').read_text()
        self.assertIn('[cutvote]="cutvote_smoke.py cv"', table)
        self.assertIn(' cutvote ', re.search(r'FEATURE_SMOKES="([^"]*)"', table).group(1))
        self.assertNotIn(' cutvote ', re.search(r'WARM_SMOKES="([^"]*)"', table).group(1))      # it consumes the story: never warm
        self.assertIn('cutvote', feature_smoke.FEATURES)
        self.assertEqual(feature_smoke.FEATURES['cutvote'][0], 'cutscene_skip')
        self.assertIn('cutvote', feature_smoke.GROUP_BATCH)
        self.assertIn('cutvote', feature_smoke.RECORD_SHOTS)
        self.assertEqual(feature_smoke.BASELINES['cutvote'], 'ep1 --only autosave1')
        readme = ''.join(p.read_text() for p in [KIT.parent / 'README.md', *sorted((KIT.parent / 'docs').glob('*.md'))])
        self.assertIn('`cutvote`', readme)

    def test_the_head_takes_its_helpers_from_storydrive_and_never_imports_the_live_smoke(self):
        self.assertIn('import storydrive', SOURCE)
        self.assertNotIn('import storycases_smoke', SOURCE)
        for name in ('storydrive.classify', 'storydrive.action_for', 'storydrive.parse_orders', 'storydrive.CALM'):
            self.assertIn(name, SOURCE)

    def test_no_check_reads_a_picture(self):
        tree = ast.parse(SOURCE)
        for node in ast.walk(tree):
            if isinstance(node, ast.Call) and isinstance(node.func, (ast.Name, ast.Attribute)) and getattr(node.func, 'attr', getattr(node.func, 'id', '')) in ('check', 'require') and node.args:
                self.assertNotIn('shot', ast.unparse(node.args[0]))
        self.assertIn('runtime.cleanup(mods, originals, check)', SOURCE)

    def test_the_live_tail_refuses_a_warm_session_and_keeps_case_sharing_off(self):
        tail = SOURCE[SOURCE.index('CHOSEN_RULE = read_options()'):]
        self.assertIn('live.warm', tail)
        self.assertIn("'--policy-set', f'cutscene_skip={CHOSEN_RULE}'", tail)
        self.assertNotIn('share_story_cases=True', tail)
        self.assertIn('c.update(group_orders=True, share_story_cases=False)', tail)   # each game keeps its own four cases


if __name__ == '__main__':
    unittest.main()
