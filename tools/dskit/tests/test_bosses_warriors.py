"""Offline coverage for the bosses smoke's BOSSES_WARRIORS=1 (the mod's `humaninv`, `warriorat`, `warriorrelease`
acceptance sequence on one copy): its plan, the readers of the mod's lines, the order of its steps and commands against
a fake game, how a refusal or a failure ends, and that the default map run is as it was."""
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
ENV = dict(BOSSES_MAP='1', BOSSES_WARRIORS='1')
STEPS = ['warriors-world', 'warriors-replay', 'warriors-inventory', 'warriors-spawn', 'warriors-release', 'warriors-spawn-again',
         'warriors-release-again', 'warriors-end']
WORLD = 'UI state: gameplay flags=none page=unknown world=1'
BATTLE = 'UI state: gameplay flags=BossBattle+WW1 page=unknown world=1'
PAUSE = 'UI state: menu flags=BossBattle+WW1+PauseMenu page=3:ui_ingame_pause_menu_view world=1'
ROOM = 'UI state: busy flags=PrivateRoom+StayPrivateRoom page=unknown world=0'
RESOURCE, ACTOR, ID = '0x1c0ffee00', '0x2a000', '0x2003'
NO_RESOURCE = 'SPAWN warriorat refused: no selected resource'
TAIL = ['HUMANINV gameFlags 0x40 initialHiggsPhase 0 replayFact12 {fact}', 'SPAWN missioncheck 20615 flag 0: the game\'s check says no',
        'SPAWN missioncheck 25320 flag 0: the game\'s check says no', 'HUMANINV registry mission scenes 0; completeness/arena match unknown']


def resource_line(live, mule_type=4, body='0x5b0d1'):
    return (f'HUMANINV resource {RESOURCE} type 0x4c0dc60 UUID 00112233445566778899aabbccddeeff unit 0x77000 unitClass 0x3db71b8 MuleType {mule_type} '
            f'pool 4 live {live} bodyHandle 0x900 streamFlags 0x1 bodyData {body} bodyDataClass 0x3cfbc38 config 0x600 variation 0x0 scene/nav unknown')


def actor_line(live, actor=ACTOR, actor_id=ID, slot=3):
    return (f'HUMANINV actor {actor} class 0x3db7078 id {actor_id} kind 1 poolSlot {slot} live {live} nativeLookup {actor if live else "0x0"} '
            f'matchesPool {"yes" if live else "no/unknown"} LOD 2 locator 0x0 weakBody 0x0 bodyClass 0x0 components/weapon/target/AI unknown')


def made_lines(owned=1):
    return [f'SPAWN warriorat resource {RESOURCE} UUID 00112233445566778899aabbccddeeff unit 0x77000 pool 4 live 3 free 1 config 0x600 variation 0x0 body loaded',
            'SPAWN warriorat patrol 0x8800 first 10,20,30; native creates at node 0 before move; guards passed, requesting 1',
            f'SPAWN warriorat id {ID} kind 1 actor {ACTOR} moved 1 LOD 2 weak body 0x0; realization/AI/weapon unverified',
            f'SPAWN warriorat requested 1 returned 1; owned key coop-warrior count {owned}']


def dry(**extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'BOSSES_')) and k not in ('W', 'T', 'EV')}
    env.update(extra)
    r = subprocess.run([sys.executable, '-B', str(SMOKE), 'example', '--dry'], env=env, capture_output=True, text=True, timeout=10)
    assert r.returncode == 0, r.stderr
    return json.loads(r.stdout)


class Clock:
    def __init__(self): self.now = 0.0
    def monotonic(self): return self.now
    def sleep(self, seconds): self.now += max(0, seconds)


class Game:
    """What the route talks to: the mod's log and command file, the UI line, the pad. Switches make one step fail."""
    def __init__(self, **switch):
        self.switch = dict(world=[NO_RESOURCE], resource=True, spawn='made', release=True, alive=True, fault_at=None, in_play=True,
                           quit=True, game_over=False)
        self.switch.update(switch)
        self.where = 'world'
        self.text = 'REPLAY boss replay runs 0, BossBattle 0, AfterBeatBoss 0, GameOver 0, private room 0\n'
        self.sent, self.pads, self.pictures, self.owned, self.clock = [], [], [], [], Clock()

    def write(self, *rows): self.text += ''.join(r + '\n' for r in rows)
    def log(self, slot): return self.text
    def ui(self, slot): return dict(world=WORLD, battle=BATTLE, pause=PAUSE, room=ROOM, over='UI state: menu flags=GameOver page=5:ui_game_over_menu_view world=1')[self.where]

    def cargo(self, *words):
        verb = words[0]; s = self.switch; self.sent.append(' '.join(map(str, words)))
        if verb == 'humaninv':
            rows = []
            if self.where == 'battle' and s['resource']:
                rows = [resource_line(3 + len(self.owned)), actor_line(1, '0x2a100', '0x2000', 0), actor_line(1 if self.owned else 0),
                        f'HUMANINV warrior {ACTOR} state 2 flags 0 reinforcementIndex {0 if self.owned else -1} campMapSlot -1 routeMapSlot -1 (-1 means absent or unreadable)']
            self.write(*rows, f'HUMANINV registered human/warrior resources {1 if rows else 0}; unregistered resources unknown (no heap scan)',
                       *[t.format(fact=int(self.where == 'battle')) for t in TAIL])
        elif verb == 'missioncheck': self.write(f"SPAWN missioncheck {words[1]} flag 0: the game's check says no")
        elif verb == 'muleat': self.write('MULEPOS test: 0 MULEs, porter at 100,20,30')
        elif verb == 'warriorat':
            if self.where != 'battle': rows = s['world']
            elif not s['resource']: rows = [NO_RESOURCE]
            elif s['spawn'] == 'made': rows = made_lines()
            elif s['spawn'] == 'late': rows = made_lines()[:2] + ['SPAWN warriorat refused: returned ID was not a free slot of the selected unit, not owned here: 0x2001',
                                                                 'SPAWN warriorat requested 1 returned 1; owned key coop-warrior count 0']
            else: rows = ['SPAWN warriorat refused: ' + s['spawn']]
            if any(' moved ' in r for r in rows): self.owned = [ID]
            self.write(*rows)
        elif verb == 'warriorrelease':
            if not self.owned: self.write('SPAWN warriorrelease: no owned warriors')
            elif s['release']: self.write(f'SPAWN warriorrelease id {ID}: native lookup gone, route/camp/list entries gone'); self.owned = []
            else: self.write(f'SPAWN warriorrelease refused id {ID}: native release not confirmed; bookkeeping retained')

    def ds(self, slot, verb, *args):
        if verb == 'alive': return 'True' if self.switch['alive'] else 'False'
        if verb == 'cmd': self.cargo(*args[1:]); return ''
        raise AssertionError((verb, args))

    def pad(self, slot, lines):
        self.pads.append(lines)
        if self.where == 'battle': self.where = 'over' if self.switch['game_over'] else 'pause'
        elif self.where == 'pause' and len(self.pads) >= 5 and self.switch['quit']: self.where = 'room'   # the recipe's last step
        return 'PAD script finished'

    def enter_replay(self, seen):   # what map_code does between the two halves
        ok = self.switch['in_play']
        if ok: self.where = 'battle'; self.write('REPLAY boss replay runs 1, BossBattle 1, AfterBeatBoss 0, GameOver 0, private room 0')
        seen.update(room_entered=True, started_with='292' if ok else None, in_play=ok, figures_open=True, play_state=self.ui(0), load_clicks=['x'])


def scope(game):
    tree = ast.parse(SOURCE)
    wanted = ('steps', 'controllable', 'room_settled', 'world_settled', 'game_over_screen', 'room_step', 'human_inventory', 'warrior_resource',
              'warriorat_receipt', 'warriorrelease_receipt', 'warrior_gone', 'warriors_command', 'warriors_health', 'warriors_step',
              'warriors_inventory', 'warriors_point', 'inventory_brief', 'warriors_world', 'warriors_spawn', 'warriors_release', 'warriors_leave', 'storyload_picked',
              'warriors_arrive', 'warriors_choose',
              'warriors_battle', 'warriors_error', 'warriors_verdict')
    names = ('ROOM_BUSY', 'WARRIOR_LOG', 'HUMANINV_END', 'WARRIORAT_END', 'WARRIORRELEASE_END', 'WARRIORS_SHOTS', 'WARRIORS_STEPS')
    clock = game.clock if game else Clock()
    def until(pred, seconds, step=None):
        end = clock.now + seconds
        while True:
            value = pred()
            if value or clock.now >= end: return value
            clock.sleep(step or 1)
    class Runtime:
        active = {0: 'ta'}
        def no_faults(self, slot, launches): return not (game.switch['fault_at'] is not None and clock.now >= game.switch['fault_at'])
    s = dict(re=re, time=clock, until=until, NOT_TICKING='not ticking', RESUME='resume', SKIP='skip {}', settle=lambda ms, state: f'wait {ms}',
             LOAD_TRIES=6, NOT_TICKING_TRIES=2, TITLE_ROW=0, WARRIORS_M=10.0, WARRIORS_OBSERVE=30,
             ARENAKEEP_QUIT='tap ESC;wait 2500|tap UP;wait 800|tap ENTER;wait 2000|tap UP;wait 700|tap ENTER;wait 2500')
    if game:
        def back_to_room(slot, seen): game.where = 'room'; seen['back_s0'] = ['over']; return True
        s.update(ui=game.ui, log=game.log, ds=game.ds, runtime=Runtime(), pad_done=game.pad, back_to_room=back_to_room,
                 settle_room=lambda slot, skips: game.ui(slot), picture=lambda slot, name: game.pictures.append(name) or name)
    for node in tree.body:
        if isinstance(node, ast.FunctionDef) and node.name in wanted or \
           isinstance(node, ast.Assign) and any(getattr(t, 'id', '') in names for t in node.targets):
            exec(compile(ast.Module([node], []), 'bosses', 'exec'), s)
    return s


def route(**switch):
    game = Game(**switch)
    s = scope(game)
    seen = {}
    s['warriors_world'](seen, '36')
    game.enter_replay(seen)
    s['warriors_battle'](seen, '36')
    out = seen['warriors']
    json.dumps(out)   # everything must fit the JSON report
    return game, out, s['warriors_verdict'](out)


def step(out, name): return next(r for r in out['steps'] if r['step'] == name)


class Plan(unittest.TestCase):
    def test_the_route_is_named_step_by_step_in_order(self):
        plan = dry(**ENV)
        w = plan['warriors']
        self.assertEqual((plan['mode'], plan['codes']), ('map', ['36']))   # Cliff WW1, one launch of one copy
        self.assertEqual([s['step'] for s in w['steps']], STEPS)
        self.assertEqual(w['commands'][:5], ['humaninv', 'missioncheck 20615', 'missioncheck 25320', 'muleat 1', 'warriorat 1 X Y Z'])
        self.assertLess(w['commands'].index('replaycode CODE+256'), w['commands'].index('warriorat 1 X Y Z 0xRESOURCE'))
        self.assertLess(w['commands'].index('warriorat 1 X Y Z 0xRESOURCE'), w['commands'].index('warriorrelease'))
        self.assertEqual(w['commands'][-1], 'humaninv')
        self.assertEqual((w['metres'], w['observe_s'], w['shots_s'], w['pass_requires'], w['live_verified']), (10, 30, [3, 20], ['warriors_route'], False))
        self.assertIn('spawn_worked', w['findings']); self.assertIn('release_worked', w['findings'])
        self.assertIn('last 60 SPAWN/HUMAN/WARRIOR/REPLAY', w['on_failure'])
        self.assertEqual(w['quit'][0], ['tap ESC', 'wait 2500'])   # the other routes' pause-menu quit
        self.assertIn("'warriors_route'", plan['assertions'])
        higgs = dry(BOSSES_MAP_CODES='34', BOSSES_WARRIORS_OBSERVE='45', **ENV)
        self.assertEqual((higgs['codes'], higgs['warriors']['observe_s']), (['34'], 45))

    def test_the_default_run_is_unchanged(self):
        default, off = dry(BOSSES_MAP='1'), dry(BOSSES_MAP='1', BOSSES_WARRIORS='0')
        self.assertEqual(default, off)
        self.assertNotIn('warriors', default)
        self.assertEqual(default['codes'], [str(c) for c in range(36, 46)])
        for plan in (dry(), dry(BOSSES_REPLAY='292')):
            self.assertNotIn('warriors', plan)
        with_it = dry(**ENV)
        self.assertEqual({k: v for k, v in with_it.items() if k not in ('warriors', 'codes')}, {k: v for k, v in default.items() if k != 'codes'})
        part = SOURCE[SOURCE.index('def map_code'):SOURCE.index('def room():')]
        # The route touches map_code at two guarded places and one wait; everything else there is as it was.
        self.assertEqual(part.count('WARRIORS'), 3)
        self.assertEqual(part.count('if WARRIORS:'), 2)
        self.assertLess(part.index('warriors_world(seen, code)'), part.index("seen['room_entered'] = enter_room("))
        self.assertLess(part.index('through_loading(0, seen)'), part.index('warriors_battle(seen, code)'))
        self.assertIn("60 if seen['in_play'] and not WARRIORS else 10", part)
        main = SOURCE[SOURCE.index('\ntry:\n    if REPLAY:'):]
        self.assertEqual(main.count('WARRIORS'), 1)
        self.assertIn("if WARRIORS:   # this route's steps are requires", main)
        self.assertIn("check('warriors_route', all(r['ok'] for r in report['warriors'].values()))", main)
        self.assertIn("if WARRIORS and (not MAP or ARENAKEEP or SPAWNFAR or SPAWNFAR_DATA or MISSIONSTART", SOURCE)
        self.assertIn("WARRIORS = os.environ.get('BOSSES_WARRIORS') == '1'", SOURCE)


class Readers(unittest.TestCase):
    def setUp(self): self.s = scope(None)

    def test_the_inventory_names_the_battle_resource_its_body_and_free_slots(self):
        read, pick = self.s['human_inventory'], self.s['warrior_resource']
        text = '\n'.join([resource_line(3), actor_line(1, '0x2a100', '0x2000', 0), actor_line(0),
                          'HUMANINV registered human/warrior resources 1; unregistered resources unknown (no heap scan)'] + TAIL) + '\n'
        inv = read(text)
        self.assertTrue(inv['answered'] and inv['listed']); self.assertEqual(inv['registered'], 1)
        chosen = pick(inv)
        self.assertEqual((chosen['resource'], chosen['bodyData'], chosen['free'], chosen['MuleType']), (RESOURCE, '0x5b0d1', 1, '4'))
        self.assertEqual([(a['id'], a['live'], a['nativeLookup'], a['resource']) for a in inv['actors']],
                         [('0x2000', '1', '0x2a100', RESOURCE), (ID, '0', '0x0', RESOURCE)])
        self.assertTrue(self.s['warrior_gone'](inv, ID)); self.assertFalse(self.s['warrior_gone'](inv, '0x2000'))
        # A particle warrior (MuleType 3), a body not loaded and a full pool are never chosen.
        for line in (resource_line(3, mule_type=3), resource_line(3, body='0x0'), resource_line(3, body='unknown'), resource_line(4)):
            self.assertIsNone(pick(read(line + '\nHUMANINV registered human/warrior resources 1; x\n')))
        refused = read('SPAWN humaninv refused: human experiment needs a loaded world\n')
        self.assertTrue(refused['answered']); self.assertFalse(refused['listed'])
        self.assertFalse(self.s['warrior_gone'](refused, ID))   # a refused inventory proves nothing
        self.assertFalse(read('SPAWN x\n')['answered'])

    def test_a_refusal_is_clean_only_before_the_native_request(self):
        receipt = self.s['warriorat_receipt']
        for line in (NO_RESOURCE, 'SPAWN refused: a game event runs', 'SPAWN warriorat refused: multiple battle warrior resources; select a humaninv resource address'):
            r = receipt(line + '\n')
            self.assertTrue(r['clean_refusal'] and r['answered'] and not r['made'], line)
        made = receipt('\n'.join(made_lines()) + '\n')
        self.assertEqual((made['made'], made['ids'], made['returned'], made['owned'], made['clean_refusal']), (True, [ID], 1, 1, False))
        late = receipt('\n'.join(made_lines()[:2] + ['SPAWN warriorat refused: no loaded patrol path with readable first node']) + '\n')
        self.assertFalse(late['clean_refusal']); self.assertFalse(late['made']); self.assertTrue(late['native_requested'])
        kept = receipt('\n'.join(made_lines()[:3] + ['SPAWN warriorat refused: id 0x2004 not moved (x); retained for cleanup', made_lines()[3]]) + '\n')
        self.assertFalse(kept['made']); self.assertFalse(kept['clean_refusal'])
        self.assertFalse(receipt('')['answered'])

    def test_a_release_is_its_own_line_per_id(self):
        receipt = self.s['warriorrelease_receipt']
        self.assertEqual(receipt(f'SPAWN warriorrelease id {ID}: native lookup gone, route/camp/list entries gone\n')['released'], [ID])
        refused = receipt(f'SPAWN warriorrelease refused id {ID}: owned actor identity changed; nothing released\n')
        self.assertEqual((refused['released'], len(refused['refused']), refused['answered']), ([], 1, True))
        self.assertTrue(receipt('SPAWN warriorrelease: no owned warriors\n')['nothing_owned'])
        self.assertEqual(len(receipt('SPAWN cleanup line waits: not in a loaded world (a load, a Game Over or a cutscene)\n')['refused']), 1)
        self.assertFalse(receipt('')['answered'])


class Route(unittest.TestCase):
    def test_the_whole_sequence_in_order_with_slot_reuse(self):
        game, out, verdict = route()
        self.assertEqual([r['step'] for r in out['steps']], STEPS)
        self.assertTrue(verdict['ok'], verdict)
        point = '110 20 30'   # 10 m east of the porter, at his height
        self.assertEqual(game.sent, ['humaninv', 'missioncheck 20615', 'missioncheck 25320', 'muleat 1', f'warriorat 1 {point}',
                                     'humaninv', 'muleat 1', f'warriorat 1 {point} {RESOURCE}', 'humaninv', 'warriorrelease', 'humaninv',
                                     'muleat 1', f'warriorat 1 {point} {RESOURCE}', 'humaninv', 'warriorrelease', 'humaninv', 'humaninv'])
        world = step(out, 'warriors-world')
        self.assertEqual((world['refusal'], world['native_requested'], world['world_settled']), ([NO_RESOURCE], False, True))
        self.assertEqual(list(world['missioncheck']), ['20615', '25320'])
        self.assertNotIn('world_cleanup', out)
        self.assertEqual(step(out, 'warriors-inventory')['chosen']['resource'], RESOURCE)
        spawn = step(out, 'warriors-spawn')
        self.assertEqual((spawn['outcome'], spawn['ids'], [r['at_s'] for r in spawn['samples']]), ('made', [ID], [3, 20, 30]))
        self.assertEqual([r.get('picture') for r in spawn['samples']], ['warriors-spawn-36-3s', 'warriors-spawn-36-20s', None])
        self.assertIn(f' id {ID} ', spawn['actor_lines'][0]); self.assertIn(' live 1 ', spawn['actor_lines'][0])
        release = step(out, 'warriors-release')
        self.assertEqual((release['outcome'], release['released']), ('released', [ID]))
        self.assertIn(' live 0 ', release['actor_lines'][0])
        end = step(out, 'warriors-end')
        self.assertTrue(end['back_in_room']); self.assertEqual(end['inventory']['registered'], 0)
        self.assertEqual(game.pads[0], ['tap ESC', 'wait 2500'])
        self.assertEqual(out['findings'], dict(world_refusal=NO_RESOURCE, battle_resource=dict(resource=RESOURCE, uuid='00112233445566778899aabbccddeeff',
                         body_data='0x5b0d1', free=1), spawn_worked=True, spawn_refusal=None, release_worked=True, respawn_worked=True,
                         rerelease_worked=True, slot_reused=True, unloaded=['00112233445566778899aabbccddeeff']))
        self.assertNotIn('failed', out); self.assertNotIn('log_tail', out)

    def test_a_clean_refusal_in_the_battlefield_is_a_finding_and_the_route_goes_on(self):
        game, out, verdict = route(spawn='selected warrior unit lacks requested capacity')
        self.assertEqual([r['step'] for r in out['steps']], STEPS[:5] + ['warriors-end'])   # no second spawn
        self.assertTrue(verdict['ok'], verdict)
        self.assertEqual(step(out, 'warriors-spawn')['outcome'], 'refused')
        self.assertEqual(step(out, 'warriors-release')['outcome'], 'nothing owned')
        f = out['findings']
        self.assertEqual((f['spawn_worked'], f['release_worked'], f['respawn_worked']), (False, False, None))
        self.assertEqual(f['spawn_refusal'], ['SPAWN warriorat refused: selected warrior unit lacks requested capacity'])

    def test_no_battle_resource_is_soft_and_the_mod_is_asked_for_its_own_refusal(self):
        game, out, verdict = route(resource=False)
        inventory = step(out, 'warriors-inventory')
        self.assertTrue(inventory['ok'] and inventory['soft_failed']); self.assertIsNone(inventory['chosen'])
        self.assertTrue(inventory['lines'])
        self.assertEqual(game.sent[7], 'warriorat 1 110 20 30')   # no resource address made up
        self.assertEqual(step(out, 'warriors-spawn')['outcome'], 'refused')
        self.assertTrue(verdict['ok'], verdict); self.assertIsNone(out['findings']['battle_resource'])

    def test_a_warrior_made_in_the_open_world_fails_the_run_and_is_released(self):
        game, out, verdict = route(world=made_lines())
        self.assertFalse(verdict['ok']); self.assertEqual((out['failed'], verdict['failed']), ('warriors-world', 'warriors-world'))
        self.assertEqual(step(out, 'warriors-world')['failed'], ['ok_refused_before_native'])
        self.assertEqual(game.sent[5], 'warriorrelease'); self.assertTrue(out['world_cleanup'])
        self.assertTrue(0 < len(out['log_tail']) <= 60)
        self.assertTrue(all(l.startswith(('SPAWN', 'HUMAN', 'WARRIOR', 'REPLAY')) for l in out['log_tail']))
        self.assertEqual(out['steps'][-1]['step'], 'warriors-end')   # the rest still runs
        silent = route(world=[])[2]
        self.assertFalse(silent['ok'])   # no answer is not a refusal

    def test_a_refusal_after_the_native_request_fails_and_cleanup_still_runs(self):
        game, out, verdict = route(spawn='late')
        self.assertFalse(verdict['ok']); self.assertEqual(out['failed'], 'warriors-spawn')
        spawn = step(out, 'warriors-spawn')
        self.assertEqual(spawn['outcome'], 'unclear'); self.assertIn('ok_made_one_new_id', spawn['failed'])
        self.assertIn('warriorrelease', game.sent)
        self.assertEqual([r['step'] for r in out['steps']][-2:], ['warriors-release', 'warriors-end'])
        self.assertTrue(out['log_tail'] and out['log_tail_end'])
        self.assertFalse(out['findings']['spawn_worked'])

    def test_a_refused_release_fails_and_is_not_repeated(self):
        game, out, verdict = route(release=False)
        self.assertFalse(verdict['ok']); self.assertEqual(out['failed'], 'warriors-release')
        self.assertEqual(step(out, 'warriors-release')['failed'], ['ok_released_each', 'ok_ids_gone'])
        f = out['findings']
        self.assertEqual((f['spawn_worked'], f['release_worked']), (True, False))
        self.assertEqual(out['steps'][-1]['step'], 'warriors-end')

    def test_a_fault_record_or_a_dead_game_fails_the_step_it_shows_in(self):
        game, out, verdict = route(fault_at=25)   # during the 30 s watch
        self.assertFalse(verdict['ok']); self.assertEqual(out['failed'], 'warriors-spawn')
        self.assertIn('ok_no_fault_record_throughout', step(out, 'warriors-spawn')['failed'])
        game, out, verdict = route(alive=False)
        self.assertFalse(verdict['ok']); self.assertEqual(out['failed'], 'warriors-world')
        self.assertIn('ok_alive', step(out, 'warriors-world')['failed'])

    def test_no_battlefield_ends_the_route_at_the_replay_step(self):
        game, out, verdict = route(in_play=False)
        self.assertEqual([r['step'] for r in out['steps']], STEPS[:2])
        self.assertFalse(verdict['ok']); self.assertEqual(out['failed'], 'warriors-replay')
        self.assertEqual(len(game.sent), 5)   # nothing asked after the world's five
        self.assertEqual(game.pads, [])

    def test_a_game_over_or_a_quit_that_misses_is_handled_at_the_end(self):
        game, out, verdict = route(game_over=True)
        self.assertTrue(out['game_over']); self.assertTrue(step(out, 'warriors-end')['back_in_room'])
        game, out, verdict = route(quit=False)
        self.assertFalse(verdict['ok']); self.assertEqual(out['failed'], 'warriors-end')
        self.assertEqual(step(out, 'warriors-end')['failed'], ['ok_left_replay'])

    def test_an_exception_is_a_failed_route_with_its_tail(self):
        game = Game(); s = scope(game); seen = {}
        s['warriors_error'](seen, '36', RuntimeError('reader broke'))
        verdict = s['warriors_verdict'](seen['warriors'])
        self.assertFalse(verdict['ok']); self.assertIn('reader broke', verdict['error'])
        self.assertFalse(s['warriors_verdict']({})['ok'])   # a code whose launch never got to the route


if __name__ == '__main__':
    unittest.main()
