"""Offline coverage for the bosses smoke's BOSSES_ARENAKEEP_ROUTE=roomexit (the mod's `roomexit`, `arenarestore` in the
world, the far fight with the recreated boss): its plan, the readers of the mod's lines, the order of its commands
against a fake game, how a refusal or a failed stage ends, and that the default route is as it was."""
import ast
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import unittest
import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
SMOKE = KIT / 'bosses_smoke.py'
SOURCE = SMOKE.read_text()
ENV = dict(BOSSES_MAP='1', BOSSES_MAP_CODES='33,42', BOSSES_ARENAKEEP='1', BOSSES_ARENAKEEP_FORCE='1')
STAGES = ['roomexit-room-settled', 'roomexit-request', 'roomexit-world', 'roomexit-fact12-zero', 'roomexit-restore',
          'roomexit-holds', 'roomexit-catcherfar', 'roomexit-observe', 'roomexit-end']
ROOM = 'UI state: busy flags=PrivateRoom+StayPrivateRoom page=unknown world=0'
WORLD = 'UI state: gameplay flags=none page=unknown world=1'
ACCEPTED = 'ROOMEXIT accepted: native listener scheduled state 2; StayPrivateRoom clear requested; world arrival unknown'
REPLAY = 'REPLAY boss replay runs {}, BossBattle 0, AfterBeatBoss 0, GameOver 0, private room {}'
KEPT = ['SPAWN catcherkept: 1 kept', 'SPAWN kept abcd (titan, 0x10, resource 0x20): intact, references 2/2, listed 1, unit loaded, free 1',
        'SPAWN kept body link of abcd: loaded, 0x30 vtable 0x3cfbc38, references 2', 'SPAWN arena held scene 0x40: same object, references 2',
        'SPAWN arena held collection 0x50: same object, references 2', 'SPAWN arena held body 0x60: same object, references 2']
FAR = ['SPAWN catcherfar at 140,20,30 type titan: guards', 'SPAWN catcherfar: released boss, restored unit 0x70, requesting a fresh actor (0x29fafb0)',
       'SPAWN catcherfar recreated boss: actor id 0xe000, actor 0x80, unit live 1',
       'SPAWN far catcher fight started: actor id 0xe000, 1 active record(s), the territory stays at the point until catcherfar_drop']


def dry(**extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'BOSSES_')) and k not in ('W', 'T', 'EV')}
    env['BOSSES_BASELINE_DIR'] = '/nonexistent/save-baselines'   # no save file is read unless a test brings its own
    env.update(extra)
    r = subprocess.run([sys.executable, '-B', str(SMOKE), 'example', '--dry'], env=env, capture_output=True, text=True, timeout=10)
    assert r.returncode == 0, r.stderr
    return json.loads(r.stdout)


class Clock:
    def __init__(self): self.now = 0.0
    def monotonic(self): return self.now
    def sleep(self, seconds): self.now += max(0, seconds)


class Game:
    """What the route talks to: the mod's log, the UI line, the boss reader. Switches make one stage fail."""
    def __init__(self, **switch):
        self.switch = dict(roomexit=[ACCEPTED], settled=True, arrive=True, fact=True, restore=True, body_after=2, far=FAR,
                           alive=True, faults=False, end=True, where='room', end_counts=None)
        self.switch.update(switch)
        self.where = self.switch['where']
        self.text = REPLAY.format(0, 1 if self.where == 'room' else 0) + '\n'
        self.sent, self.pads, self.kept_reads, self.fight, self.steps = [], [], 0, False, []
        self.clock = Clock()

    def write(self, *rows): self.text += ''.join(r + '\n' for r in rows)
    def log(self, slot): return self.text
    def ui(self, slot):
        if self.where == 'room': return ROOM if self.switch['settled'] else ROOM.replace('page=unknown', 'page=3:ui_figure_view')
        return WORLD

    def cargo(self, *words):
        mark = len(self.text); verb = words[0]; self.sent.append(' '.join(map(str, words)))
        s = self.switch
        if verb == 'roomexit':
            answers = s['roomexit']; answer = answers[min(self.sent.count('roomexit') - 1, len(answers) - 1)]
            self.write('ROOMEXIT preflight: busy, replay 0, armed 0, arena listed 0', answer)
            if answer == ACCEPTED and s['arrive']:
                self.where = 'world'
                self.write(REPLAY.format(0 if s['fact'] else 1, 0))
        elif verb == 'arenarestore':
            self.write('SPAWN arenarestore: abcd (titan) scene record 0x40 (set to the held scene), listed 1, unit loaded, free 1' if s['restore'] and self.where == 'world'
                       else 'SPAWN arenarestore refused: arenarestore needs settled open-world gameplay after roomexit')
        elif verb == 'catcherkept':
            self.kept_reads += 1
            rows = list(KEPT)
            if self.kept_reads < s['body_after']: rows[2] = 'SPAWN kept body link of abcd: not loaded'
            self.write(*rows)
        elif verb == 'muleat': self.write('MULEPOS test: 0 MULEs, porter at 100,20,30')
        elif verb == 'catcherfar':
            self.write(*s['far']); self.fight = any('fight started' in l for l in s['far'])
        elif verb == 'catcherat_end' and s['end_counts'] is not None:   # a mod that counts the records first; N active
            self.write(f"SPAWN catcherat_end before: {s['end_counts']} record(s), {s['end_counts']} active, 0 cleared sphere(s)",
                       'SPAWN catcherat_end release refused: the fight made here (catcher 0xe001) has no active record' if not s['end_counts'] else
                       'SPAWN catcherat_end release refused: catcher 0xe001 has no live actor')
            if not s['end_counts']: self.fight = False
        elif verb == 'catcherat_end':
            if self.fight and s['end']: self.fight = False; self.write('SPAWN catcher command 1 (send it back) sent to catcher 0xe000')
            else: self.write('SPAWN catcherat_end refused: no catcher fight made here')
        elif verb == 'catcherfar_drop':
            self.write('SPAWN catcherfar_drop refused: a catcher fight still runs (catcherat_end 1 or 101, then wait for it to end)' if self.fight
                       else 'SPAWN catcherfar_drop: territory 0x10 centre put back to 1,2,3')
        return self.text[mark:]

    def ds(self, slot, verb, *args):
        if verb == 'alive': return 'True' if self.switch['alive'] else 'False'
        if verb == 'cmd': self.cargo(*args[1:]); return ''
        raise AssertionError((verb, args))

    def bosses(self, slots=(0,)):
        return [dict(catchers=[dict(id=1, kind=3, life=80.0 - self.clock.now / 10, at=[140 + self.clock.now, 20, 30])] if self.fight else [])]

    def record(self, out):
        def record(name, **fields):
            failed = [k for k, v in fields.items() if k.startswith('ok_') and not v]
            out['steps'].append(dict(step=name, **fields, ok=not failed)); out['soft_failed'] += [f'{name}.{k}' for k in failed]
            json.dumps(out['steps'][-1])   # every step must fit the JSON report
        return record


def scope(game, **constants):
    tree = ast.parse(SOURCE)
    wanted = ('controllable', 'menu_up', 'room_settled', 'replay_state', 'replay_idle', 'world_settled', 'roomexit_receipt',
              'restore_receipt', 'kept_summary', 'far_receipt', 'observed', 'roomexit_leave', 'roomexit_ground', 'route_stage', 'roomexit_route',
              'save_number', 'loading_now', 'roomload_receipt', 'storyload_receipt', 'ground_verdict', 'porter_place', 'porter_ground',
              'storyload_title', 'storyload_picked', 'storyload_ask', 'storyload_place', 'storyload_route', 'save_time', 'list_ups',
              'bossstate_read', 'bossstate_brief', 'bossstate_boss', 'fight_active', 'bossstate_findings', 'bosshit_receipt',
              'damage_registered', 'far_watch', 'end_before')
    names = ('ROOM_BUSY', 'ROUTE_LOG', 'ROOMEXIT_RETRY', 'BOSSSTATE_END', 'BOSSHIT_END', 'ACTOR_ID')
    clock = game.clock if game else Clock()
    def until(pred, seconds, step=None):
        end = clock.now + seconds
        while True:
            value = pred()
            if value or clock.now >= end: return value
            clock.sleep(step or 1)
    class Runtime:
        active = {0: 'ta'}
        def no_faults(self, slot, launches): return not game.switch['faults']
    s = dict(re=re, time=clock, until=until, NOT_TICKING='not ticking', RESUME='resume', SKIP='skip {}', settle=lambda ms, state: f'wait {ms}',
             ROOMEXIT_SETTLE=[], ROOMEXIT_WAIT=60, ROOMEXIT_TRIES=3, ROOMEXIT_OBSERVE=60, ROOMEXIT_AHEAD_M=40.0)
    if game:
        s.update(ui=game.ui, log=game.log, ds=game.ds, bosses=game.bosses, runtime=Runtime(),
                 pad_done=lambda slot, lines: game.pads.append(lines) or 'PAD script finished',
                 brief=lambda slots=(0,): [dict(catchers=b['catchers']) for b in game.bosses(slots)],
                 picture=lambda slot, name: name, probe_read=lambda kind: {}, probe_brief=lambda row: dict(read=True))
    s.update(constants)
    for node in tree.body:
        if isinstance(node, ast.FunctionDef) and node.name in wanted or \
           isinstance(node, ast.Assign) and any(getattr(t, 'id', '') in names for t in node.targets):
            exec(compile(ast.Module([node], []), 'bosses', 'exec'), s)
    return s


def route(**switch):
    game = Game(**switch)
    s = scope(game)
    out = dict(steps=[], soft_failed=[])
    lines = lambda text: re.findall(r'^SPAWN [^\n]*', text, re.M)
    def command(*words, wait=5, until_text=None): return game.cargo(*words)
    s['roomexit_route'](out, 3, '33', game.where, command, lines, game.record(out), lambda label: None)
    json.dumps(out)
    return game, out


class Plan(unittest.TestCase):
    def test_the_route_is_named_stage_by_stage_in_order(self):
        plan = dry(BOSSES_ARENAKEEP_ROUTE='roomexit', **ENV)
        keep = plan['arenakeep']
        self.assertEqual((plan['codes'], keep['route'], keep['command']), (['33', '42'], 'roomexit', 'arenakeep 1'))
        r = keep['roomexit']
        self.assertEqual([s['step'] for s in r['stages']], STAGES + ['drop'])
        self.assertEqual(r['commands'], ['roomexit', 'arenarestore', 'catcherkept', 'muleat 1', 'catcherfar X Y Z T', 'catcherat_end 101',
                                         'catcherfar_drop 0', 'arenadrop', 'catcherfar_drop 1', 'catcherkept'])
        self.assertEqual((r['observe_s'], r['ahead_m'], r['tries'], r['world_wait_s'], r['settle']), (60, 40, 3, 240, []))
        self.assertEqual(r['pass_requires'], ['arenakeep_roomexit'])
        self.assertFalse(r['live_verified'])
        self.assertIn('ROOMEXIT accepted', r['stages'][1]['what'])
        self.assertIn('log_tail', r['on_failure'])
        custom = dry(BOSSES_ARENAKEEP_ROUTE='roomexit', BOSSES_ROOMEXIT_SETTLE='tap ESC;wait 1500', BOSSES_ROOMEXIT_OBSERVE='90', **ENV)
        self.assertEqual((custom['arenakeep']['roomexit']['settle'], custom['arenakeep']['roomexit']['observe_s']), (['tap ESC', 'wait 1500'], 90))

    def test_the_default_route_is_unchanged(self):
        default, room, load = dry(**ENV), dry(BOSSES_ARENAKEEP_ROUTE='room', **ENV), dry(BOSSES_ARENAKEEP_ROUTE='load', **ENV)
        self.assertEqual(default['arenakeep'], room['arenakeep'])
        self.assertEqual(default['arenakeep']['route'], 'room')
        for plan in (default, load):
            self.assertNotIn('roomexit', plan['arenakeep'])
            self.assertEqual(plan['arenakeep']['steps'][-5:], ['catcherkept', 'bossdata_read', 'arenadrop', 'catcherfar_drop 1', 'catcherkept'])
        part = SOURCE[SOURCE.index('def arena_keep'):SOURCE.index('def spawn_far')]
        # The new route leaves arena_keep at one place, after the destination's first read; everything else is the
        # room/load routes' own code, with the fixed command wait they always had.
        self.assertEqual(part.count('ROOMEXIT'), 2)
        branch = part.index('if ROOMEXIT:   # the mod')
        self.assertLess(part.index("record('destination'"), branch)
        self.assertLess(branch, part.index('time.sleep(30)'))
        self.assertLess(branch, part.index("command('arenarestore', wait=6)"))
        self.assertIn('if until_text is None: time.sleep(wait)', part)
        self.assertNotIn('until_text=', part[part.index('resources = []'):])   # no caller of the old routes waits differently
        self.assertIn("out['arena_drop'] = lines(command('arenadrop'))", part[part.index('finally:'):])
        self.assertIn("if ARENAKEEP_ROUTE not in ('room', 'load', 'roomexit', 'storyload'):", SOURCE)
        self.assertNotIn("command('privateroom'", SOURCE)   # never the direct exit, on any route
        self.assertIn("if ARENAKEEP and ROOMEXIT:", SOURCE)   # the route's require is added on this route only


class Readers(unittest.TestCase):
    def setUp(self): self.s = scope(None)

    def test_fact_12_comes_from_the_watchers_last_line(self):
        state, idle = self.s['replay_state'], self.s['replay_idle']
        self.assertIsNone(state('SPAWN x\n'))
        text = REPLAY.format(1, 0) + '\n' + REPLAY.format(0, 1) + '\n'
        self.assertEqual({k: state(text)[k] for k in ('runs', 'room')}, dict(runs=0, room=1))
        self.assertTrue(idle(state(text), 1)); self.assertFalse(idle(state(text), 0)); self.assertFalse(idle(None, 0))
        self.assertTrue(idle(state(REPLAY.format(0, 0)), 0))
        self.assertFalse(idle(state(REPLAY.format(1, 0)), 0))
        self.assertFalse(idle(state(REPLAY.format(-1, 0)), 0))   # unknown is not zero
        self.assertFalse(idle(state('REPLAY boss replay runs 0, BossBattle 1, AfterBeatBoss 0, GameOver 0, private room 0'), 0))
        self.assertFalse(idle(state('REPLAY boss replay runs 0, BossBattle 0, AfterBeatBoss 0, GameOver 1, private room 0'), 0))

    def test_world_and_room_states(self):
        world, room, menu = self.s['world_settled'], self.s['room_settled'], self.s['menu_up']
        self.assertTrue(world(WORLD))
        for state in (ROOM, WORLD.replace('world=1', 'world=0'), WORLD.replace('flags=none', 'flags=StayPrivateRoom'),
                      WORLD.replace('flags=none', 'flags=Loading'), 'UI state: loading flags=Loading page=7 world=1',
                      WORLD.replace('flags=none', 'flags=BossBattle'), 'not ticking', ''):
            self.assertFalse(world(state), state)
        self.assertTrue(room(ROOM) and not menu(ROOM))
        self.assertTrue(menu(ROOM.replace('page=unknown', 'page=3:ui_figure_view')))

    def test_roomexit_receipt(self):
        receipt = self.s['roomexit_receipt']
        ok = receipt('ROOMEXIT preflight: x\nROOMEXIT listener 0x1\nROOMEXIT porter 0x2\n' + ACCEPTED + '\n')
        self.assertTrue(ok['accepted'] and ok['answered'] and not ok['retry']); self.assertEqual(len(ok['lines']), 4)
        self.assertEqual(receipt('SPAWN x\n'), dict(lines=[], accepted=False, refused=None, answered=False, retry=False))
        busy = receipt('ROOMEXIT preflight: x\nROOMEXIT refused: room/world UI is busy or unknown (close figures and menus)\n')
        self.assertTrue(busy['retry'] and busy['answered'] and not busy['accepted'])
        for final in ('needs puppet_probe', 'native listener did not acknowledge exit state 2; no retry',
                      'preparation did not latch 1/0; event not sent (no retry)', 'native functions differ from the pinned image',
                      'a restored or borrowed territory is still listed; keep the arena dormant until the world',
                      'porter control preparation not observed; event not sent'):
            r = receipt(f'ROOMEXIT refused: {final}\n')
            self.assertEqual((r['accepted'], r['retry'], r['refused']), (False, False, final))
        self.assertFalse(receipt(ACCEPTED + '\nROOMEXIT refused: needs puppet_probe\n')['accepted'])
        self.assertFalse(receipt('ROOMEXIT unavailable: roomexit natives require Windows\n')['accepted'])

    def test_restore_kept_and_far_receipts(self):
        restore, kept, far = self.s['restore_receipt'], self.s['kept_summary'], self.s['far_receipt']
        self.assertTrue(restore(['SPAWN arenarestore: abcd scene record 0x40 (set to the held scene), listed 1, unit loaded, free 1'])['ok'])
        self.assertTrue(restore(['SPAWN arenarestore: abcd is listed already'])['ok'])
        for rows in ([], ['SPAWN arenarestore refused: arenarestore needs settled open-world gameplay after roomexit'],
                     ['SPAWN arenarestore: abcd scene record 0x40, listed 0, unit not loaded'],
                     ['SPAWN arenarestore: abcd scene record 0x40, listed 1, unit loaded, free 1', 'SPAWN arenarestore: efgh left alone: freed'],
                     ['SPAWN unavailable: x']):
            self.assertFalse(restore(rows)['ok'], rows)
        k = kept(KEPT)
        self.assertEqual((k['held_count'], k['objects_same'], k['kept_intact'], k['body_loaded']), (3, True, True, True))
        self.assertFalse(kept([l.replace('loaded, 0x30', 'not loaded, 0x30') if 'body link' in l else l for l in KEPT])['body_loaded'])
        self.assertFalse(kept(KEPT[:3] + ['SPAWN arena held scene 0x40: vtable changed (freed or reused)'])['objects_same'])
        self.assertFalse(kept(['SPAWN catcherkept: 0 kept'])['body_loaded'])
        self.assertTrue(far(FAR)['ok'])
        self.assertFalse(far([l for l in FAR if 'recreated' not in l])['ok'])   # a fight without the verified new actor
        self.assertFalse(far(FAR[:3])['ok'])
        refused = far(FAR[:2] + ['SPAWN catcherfar refused: boss request returned without a verified new live actor; territory retained for catcherat_end/catcherfar_drop'])
        self.assertTrue(refused['answered'] and not refused['ok'])

    def test_soft_findings(self):
        observed = self.s['observed']
        rows = [dict(boss=dict(catchers=[dict(life=80.0, at=[0, 0, 0])]), porter_damage='0'),
                dict(boss=dict(catchers=[dict(life=75.5, at=[3, 4, 0])]), porter_damage='12.5')]
        self.assertEqual(observed(rows), dict(boss_lives=[[80.0], [75.5]], boss_seen=2, boss_moved_m=5.0, ai_moves=True,
                                              boss_life_changed=True, porter_damage=['0', '12.5'], porter_hurt=True))
        none = observed([dict(boss=dict(catchers=[])), dict(boss=dict(error='x'))])
        self.assertEqual((none['boss_seen'], none['ai_moves'], none['boss_life_changed'], none['porter_hurt']), (0, None, None, None))


class Route(unittest.TestCase):
    ORDER = ['roomexit', 'arenarestore', 'catcherkept', 'catcherkept', 'muleat 1', 'catcherfar 140 20 30 3', 'bossstate',
             'catcherat_end 101', 'catcherfar_drop 0']   # `bossstate` asked once: this fake is an older mod, it does not answer

    def test_whole_route_in_order(self):
        game, out = route()
        self.assertEqual(game.sent, self.ORDER)   # the body link loaded on the second read; catcherfar without S
        self.assertEqual([(r['step'], r['ok']) for r in out['route_steps']], [(s, True) for s in STAGES])
        self.assertTrue(out['route_ok']); self.assertNotIn('route_failed', out); self.assertNotIn('log_tail', out)
        self.assertEqual([s['step'] for s in out['steps']], STAGES)
        by = {s['step']: s for s in out['steps']}
        self.assertIn(ACCEPTED, by['roomexit-request']['lines'])
        self.assertEqual(by['roomexit-fact12-zero']['replay']['runs'], 0)
        self.assertTrue(all(s.get('lines') for s in out['steps']))   # every stage carries its log lines
        self.assertEqual([r['at_s'] for r in out['observe']], [4, 30, 60])
        self.assertEqual((out['findings']['ai_moves'], out['findings']['boss_seen']), (True, 3))
        self.assertEqual(out['point'], [140.0, 20.0, 30.0])

    def test_a_refused_roomexit_sends_nothing_more(self):
        refusal = 'ROOMEXIT refused: needs puppet_probe'
        game, out = route(roomexit=[refusal])
        self.assertEqual(game.sent, ['roomexit'])   # no retry, no restore, no far fight: arena_keep's finally drops
        self.assertEqual((out['route_failed'], out['route_ok']), ('roomexit-request', False))
        self.assertIn(refusal, out['log_tail']); self.assertLessEqual(len(out['log_tail']), 60)
        self.assertIn('roomexit-request.ok_accepted', out['soft_failed'])
        self.assertEqual(out['steps'][-1]['refused'], 'needs puppet_probe')

    def test_a_settling_refusal_is_asked_again_and_a_final_one_is_not(self):
        busy = 'ROOMEXIT refused: room/world UI is busy or unknown (close figures and menus)'
        game, out = route(roomexit=[busy, ACCEPTED])
        self.assertEqual(game.sent, ['roomexit'] + self.ORDER); self.assertTrue(out['route_ok'])
        game, out = route(roomexit=[busy])
        self.assertEqual(game.sent, ['roomexit'] * 3); self.assertEqual(out['route_failed'], 'roomexit-request')
        game, out = route(roomexit=['ROOMEXIT refused: native listener did not acknowledge exit state 2; no retry'])
        self.assertEqual(game.sent, ['roomexit'])

    def test_each_failed_stage_stops_the_route_there(self):
        cases = ((dict(settled=False), 'roomexit-room-settled', []),
                 (dict(arrive=False), 'roomexit-world', ['roomexit']),
                 (dict(fact=False), 'roomexit-fact12-zero', ['roomexit']),
                 (dict(restore=False), 'roomexit-restore', ['roomexit', 'arenarestore']),
                 (dict(body_after=10 ** 6), 'roomexit-holds', None),
                 (dict(far=FAR[:2] + ['SPAWN catcherfar refused: released boss needs a readable idle unit']), 'roomexit-catcherfar', None),
                 (dict(far=[l for l in FAR if 'recreated' not in l]), 'roomexit-catcherfar', None),
                 (dict(alive=False), 'roomexit-world', ['roomexit']),
                 (dict(faults=True), 'roomexit-observe', None),
                 (dict(end=False), 'roomexit-end', None))
        for switch, failed, sent in cases:
            with self.subTest(switch=switch):
                game, out = route(**switch)
                self.assertEqual((out['route_failed'], out['route_ok']), (failed, False))
                self.assertTrue(out['log_tail']); self.assertIn('failed', out['blocked'])
                if sent is not None: self.assertEqual(game.sent, sent)
                if failed in ('roomexit-room-settled', 'roomexit-world', 'roomexit-fact12-zero'): self.assertNotIn('arenarestore', game.sent)
                if failed != 'roomexit-catcherfar' and 'catcherfar 140 20 30 3' not in game.sent:
                    self.assertNotIn('catcherat_end 101', game.sent)
                if any(c.startswith('catcherfar ') for c in game.sent):   # once the far fight was asked for, its end always is
                    self.assertEqual(game.sent[-2:], ['catcherat_end 101', 'catcherfar_drop 0'] if failed != 'roomexit-end' else ['catcherfar_drop 0'] * 2)

    def test_a_fight_the_game_ended_before_the_end_needs_no_release(self):
        # `catcherat_end before: 0 record(s), 0 active`, the release refused, the drop taken. Not a failure.
        game, out = route(end_counts=0)
        end = out['steps'][-1]
        self.assertEqual(game.sent, self.ORDER); self.assertEqual(end['step'], 'roomexit-end')
        self.assertEqual((end['ended_by_the_game'], end['records_before_end'], end['ok_end_sent'], end['ok']), (True, dict(records=0, active=0), True, True))
        self.assertTrue(out['route_ok']); self.assertIs(out['ended_by_the_game'], True)
        self.assertNotIn('kill_ends_fight', out['findings'])   # no kill sequence here (an older mod): nothing said about one
        # A record still active and the release refused: the stage fails as before.
        game, out = route(end_counts=1)
        end = out['steps'][-1]
        self.assertEqual((end['ended_by_the_game'], end['ok_end_sent'], end['ok']), (False, False, False)); self.assertEqual(out['route_failed'], 'roomexit-end')
        # A far fight that never started is not one the game ended.
        game, out = route(end_counts=0, far=FAR[:2] + ['SPAWN catcherfar refused: released boss needs a readable idle unit'])
        self.assertEqual(out['route_failed'], 'roomexit-catcherfar'); self.assertIs(out['ended_by_the_game'], False)
        self.assertIs(out['steps'][-1]['ended_by_the_game'], False)

    def test_a_replay_end_that_landed_in_the_world_skips_the_exit(self):
        game, out = route(where='world')
        self.assertEqual(game.sent, self.ORDER[1:]); self.assertTrue(out['route_ok'])
        self.assertEqual(out['route_steps'][0], dict(step='roomexit-request', ok=None, skipped="the replay's end landed in the world"))


if __name__ == '__main__':
    unittest.main()
