"""Offline coverage for the bosses smoke's BOSSES_WARRIORS=world (the mod's `warriorkeep`, `warriorkept`,
`warriorrestore`, `warriorbody`, `warriordrop` around the room exit, on one copy): its plan, the readers of the mod's
lines, the order of its steps and commands against a fake game, the cleanup after each step that can fail, and that
BOSSES_WARRIORS=1 and the default map run are as they were."""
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
ENV = dict(BOSSES_MAP='1', BOSSES_WARRIORS='world')
STAGES = ['warriors-world', 'warriors-replay', 'warriors-inventory', 'warriors-keep', 'warriors-exit-replay', 'roomexit-room-settled',
          'roomexit-request', 'roomexit-world', 'roomexit-fact12-zero', 'warriors-ground', 'warriors-kept-world', 'warriors-restore',
          'warriors-spawn-world', 'warriors-cleanup']   # BOSSES_WARRIORS_EXIT=first: the title's first row, then the room exit
LOAD_STAGES = STAGES[:5] + ['storyload-landed', 'storyload-room-settled', 'storyload-request', 'roomexit-world', 'roomexit-fact12-zero',
                            'warriors-landed'] + STAGES[9:]   # the default: the world save by name through the title's Load Game
PLACE = (1052.25, 410.97, 143.63)   # manualsave0: where the jobs smokes' save stands
TITLE = 'UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 item=unknown'
LOADING = 'UI state: frontend flags=- next=Loading+SystemPause page=7:ui_loading_screen_menu_view phase=2 layers=4/4 world=0 item=unknown'
WORLD = 'UI state: gameplay flags=none page=unknown world=1'
BATTLE = 'UI state: gameplay flags=BossBattle+WW1 page=unknown world=1'
PAUSE = 'UI state: menu flags=BossBattle+WW1+PauseMenu page=3:ui_ingame_pause_menu_view world=1'
ROOM = 'UI state: busy flags=PrivateRoom+StayPrivateRoom page=unknown world=0'
REPLAY = 'REPLAY boss replay runs {}, BossBattle {}, AfterBeatBoss 0, GameOver 0, private room {}'
ACCEPTED = 'ROOMEXIT accepted: native listener scheduled state 2; StayPrivateRoom clear requested; world arrival unknown'
RESOURCE, UNIT, ACTOR, ID, UUID = '0x1c0ffee00', '0x88000', '0x2a000', '0x2003', '00112233445566778899aabbccddeeff'
NO_RESOURCE = 'SPAWN warriorat refused: no selected resource'
HELD = [('unit resource', RESOURCE), ('config (+0x60)', '0x600'), ('unit config (+0x68)', '0x680'), ('body data', '0x5b0d1'),
        ('body entity resource (+0x38)', '0x5b100')]
TAIL = ['HUMANINV gameFlags 0x40 initialHiggsPhase 0 replayFact12 {fact}', 'SPAWN missioncheck 20615 flag 0: the game\'s check says no',
        'SPAWN missioncheck 25320 flag 0: the game\'s check says no', 'HUMANINV registry mission scenes 0; completeness/arena match unknown']
ID_LINE = (f'SPAWN warriorat id {ID} kind 1 actor {ACTOR} moved 1 LOD 0 weak body 0x0 config 0x600 unit config 0x680; the unit\'s own update '
           'realizes it within 680 m (236 m while a catcher fight runs): warriorbody after a few seconds')


def resource_line(live, unit='0x77000'):
    return (f'HUMANINV resource {RESOURCE} type 0x4c0dc60 UUID {UUID} unit {unit} unitClass 0x3db71b8 MuleType 4 '
            f'pool 4 live {live} bodyHandle 0x900 streamFlags 0x1 bodyData 0x5b0d1 bodyDataClass 0x3cfbc38 config 0x600 variation 0x0 scene/nav unknown')


def actor_line(live, actor=ACTOR, actor_id=ID, slot=3):
    return (f'HUMANINV actor {actor} class 0x3db7078 id {actor_id} kind 1 poolSlot {slot} live {live} nativeLookup {actor if live else "0x0"} '
            f'matchesPool {"yes" if live else "no/unknown"} LOD 2 locator 0x0 weakBody 0x0 bodyClass 0x0 components/weapon/target/AI unknown')


def keep_lines():
    return [f'SPAWN warriorkeep: {what} {obj} vtable 0x3db4f58, references {n + 1} -> {n + 2}' for n, (what, obj) in enumerate(HELD)] + \
        ['SPAWN warriorkeep: low-LOD data (+0x70) is null: not held (the game allows it)',
         f'SPAWN warriorkeep ready: resource {RESOURCE} UUID {UUID}, {len(HELD)} objects held; the replay may end (warriorrelease first)']


def kept_lines(unit='not loaded', stream='linked, not loaded', state='intact', owned=0, listed=False, same=1):
    return [f'SPAWN warriorkept: resource {RESOURCE} {state}, references 2, unit {unit}, units with its UUID {same}'
            f'{", listed by warriorrestore" if listed else ""}, body stream {stream}, owned warriors {owned}'] + \
        [f'SPAWN warrior held {what} {obj}: same object, references 2' for what, obj in HELD]


def dry(**extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'BOSSES_')) and k not in ('W', 'T', 'EV')}
    env['BOSSES_BASELINE_DIR'] = '/nonexistent/save-baselines'   # no save file is read here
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
        self.switch = dict(in_play=True, resource=True, keep='ready', kept_battle='intact', owned_battle=0, quit=True, roomexit=[ACCEPTED],
                           arrive=True, fact=True, goto='done', kept_world='intact', restore='made', body_after=2, spawn='made', body='game',
                           release=True, drop='ok', alive=True, fault_at=None, raise_on=None)
        self.switch.update(switch)
        self.where = 'world'
        self.text = REPLAY.format(0, 0, 0) + '\n'
        self.sent, self.pads, self.pictures, self.owned, self.clock = [], [], [], [], Clock()
        self.kept = self.listed = False
        self.polls = 0; self.gotos = 0; self.loading = 0
        if self.switch['owned_battle']: self.owned = ['0x2009']

    def write(self, *rows): self.text += ''.join(r + '\n' for r in rows)
    def log(self, slot): return self.text
    def ui(self, slot): return dict(world=WORLD, battle=BATTLE, pause=PAUSE, room=ROOM, open=WORLD, save=WORLD, title=TITLE, loading=LOADING)[self.where]
    def loaded(self): return self.where == 'battle' or self.listed and self.polls >= self.switch['body_after']

    def cargo(self, *words):
        verb = words[0]; s = self.switch; self.sent.append(' '.join(map(str, words)))
        if s['raise_on'] == verb: raise ValueError('reader broke at ' + verb)
        if verb == 'humaninv':
            rows = []
            if self.where == 'battle' and s['resource']: rows = [resource_line(3), actor_line(1, '0x2a100', '0x2000', 0), actor_line(0)]
            elif self.listed:
                live = ID in self.owned
                rows = [resource_line(int(live), UNIT), actor_line(int(live))] + \
                    [f'HUMANINV warrior {ACTOR} ai state11c 3 flags120 0x0 config 0x600 unitConfig 0x680 variation 0x0 stream 0x938 campEntry 0x0 campActor 0 '
                     'timer 0 lifetime 0 lodRank 0 noLod 0 pending 0x700 owned yes; target/weapon: no actor offset established (the entity\'s AI holds them)'] * live
            self.write(*rows, f'HUMANINV registered human/warrior resources {1 if rows else 0}; unregistered resources unknown (no heap scan)',
                       *[t.format(fact=int(self.where == 'battle')) for t in TAIL])
        elif verb == 'missioncheck': self.write(f"SPAWN missioncheck {words[1]} flag 0: the game's check says no")
        elif verb == 'muleat':
            at = (1370, 216, 138.1 + (430 if self.gotos <= s.get('hang', 0) else 0)) if self.where == 'open' else s.get('landed', PLACE) if self.where == 'save' else (100, 20, 30)
            self.write(f"MULEPOS test: {3 if self.where == 'open' else 0} MULEs, porter at " + ','.join(f'{v:g}' for v in at))
        elif verb == 'goto':
            self.gotos += 1
            if s['goto'] == 'done': self.where = 'open'
            self.write(f"RIDE goto {s['goto']}")
        elif verb == 'state': self.write(self.ui(0))   # puppet.ui state: the goto's retry waits for a playable world
        elif verb in ('roomload', 'load'): self.write('ROOMLOAD refused: not in this test' if verb == 'roomload' else 'STORY test: load not asked (unavailable)')
        elif verb == 'roomexit':
            answers = s['roomexit']; answer = answers[min(self.sent.count('roomexit') - 1, len(answers) - 1)]
            self.write('ROOMEXIT preflight: busy, replay 0, armed 0, arena listed 0', answer)
            if answer == ACCEPTED and s['arrive']:
                self.where = 'world'; self.write(REPLAY.format(0 if s['fact'] else 1, 0, 0))
        elif verb == 'warriorkeep':
            if self.where != 'battle' or s['keep'] != 'ready':
                self.write('SPAWN warriorkeep refused: ' + (s['keep'] if self.where == 'battle' else 'no loaded Warriors_Battle unit') +
                           '; nothing is held, do not rely on it after the replay')
            else: self.kept = True; self.write(*keep_lines())
        elif verb == 'warriorkept':
            if not self.kept: self.write('SPAWN warriorkept: nothing kept')
            elif self.where == 'battle':
                self.write(*kept_lines('0x77000 pool 4 live 3', 'loaded 0x5b0d1 (the held object)', s['kept_battle'], len(self.owned)))
            else:
                if self.listed: self.polls += 1
                stream = 'loaded 0x5c000 (a new object)' if self.loaded() else 'linked, not loaded'
                self.write(*kept_lines(f'{UNIT} pool 4 live {len(self.owned)}' if self.listed else 'not loaded', stream,
                                       'intact' if self.where != 'open' else s['kept_world'], len(self.owned), self.listed, int(self.listed)))
        elif verb == 'warriorrestore':
            if s['restore'] == 'made' and self.kept and self.where == 'open':
                self.listed = True
                self.write(f'SPAWN warriorrestore: unit {UNIT} made from the kept resource {RESOURCE}, pool 4 live 0, body stream linked, not loaded yet '
                           '(it streams: warriorkept until loaded)')
            else: self.write('SPAWN warriorrestore refused: ' + s['restore'])
        elif verb == 'warriorat':
            head = [f'SPAWN warriorat resource {RESOURCE} UUID {UUID} unit {UNIT} pool 4 live 0 free 4 config 0x600 variation 0x0 body loaded',
                    'SPAWN warriorat patrol 0x8800 first 10,20,30; native creates at node 0 before move; guards passed, requesting 1']
            if not self.listed: rows = [NO_RESOURCE]
            elif not self.loaded(): rows = ['SPAWN warriorat refused: body stream or entity resource is not loaded/readable']
            elif s['spawn'] == 'made': rows = head + [ID_LINE, 'SPAWN warriorat requested 1 returned 1; owned key coop-warrior count 1']; self.owned = [ID]
            elif s['spawn'] == 'bad':
                rows = head + [f'SPAWN warriorat refused: id {ID} made in a bad state (actor+0xb0 is not the resource\'s body stream): released at once',
                               'SPAWN warriorat requested 1 returned 1; owned key coop-warrior count 0']
            else: rows = ['SPAWN warriorat refused: ' + s['spawn']]
            self.write(*rows)
        elif verb == 'warriorbody':
            line = 'LOD 0 weak body 0x0 body class 0x0 flags 0x4000 state 1'
            if not self.owned: self.write('WARRIORBODY: no owned warriors')
            elif s['body'] == 'game': self.write(f'WARRIORBODY id {ID} actor {ACTOR} before: LOD 2 weak body 0x9920 body class 0x3def9b0 flags 0x4000 state 1 stream loaded',
                                                 f'WARRIORBODY id {ID} realized by the game: nothing to do')
            elif s['body'] == 'promoted': self.write(f'WARRIORBODY id {ID} actor {ACTOR} before: {line} stream loaded',
                                                     f'WARRIORBODY id {ID} after 0x22f6e90: LOD 2 weak body 0x9920 body class 0x3def9b0 flags 0x4000 state 1; promoted')
            else: self.write(f'WARRIORBODY id {ID} actor {ACTOR} before: {line} stream loaded',
                             f'WARRIORBODY id {ID} after 0x22f6e90: {line}; NOT realized (the body creation returned nothing: entity pool or resource)')
        elif verb == 'warriorrelease':
            if not self.owned: self.write('SPAWN warriorrelease: no owned warriors')
            elif s['release']: self.write(*[f'SPAWN warriorrelease id {i}: native lookup gone, route/camp/list entries gone' for i in self.owned]); self.owned = []
            else: self.write(f'SPAWN warriorrelease refused id {self.owned[0]}: native release not confirmed; bookkeeping retained')
        elif verb == 'warriordrop':
            if not self.kept: self.write('SPAWN warriordrop: nothing kept')
            elif self.owned: self.write(f'SPAWN warriordrop refused: {len(self.owned)} owned warrior(s) still live on this resource: warriorrelease first')
            elif s['drop'] != 'ok': self.write('SPAWN warriordrop refused: ' + s['drop'])
            else:
                rows = [f'SPAWN warriordrop: restored unit {UNIT} taken away (0x22fb000)'] * self.listed + \
                    [f'SPAWN warriordrop: {what} {obj} given back' for what, obj in reversed(HELD)]
                self.kept = self.listed = False; self.write(*rows)

    def ds(self, slot, verb, *args):
        if verb == 'alive': return 'True' if self.switch['alive'] else 'False'
        if verb == 'cmd': self.cargo(*args[1:]); return ''
        raise AssertionError((verb, args))

    def pad(self, slot, lines):
        self.pads.append(lines)
        if self.where == 'battle': self.where = 'pause'
        elif self.where == 'pause' and len(self.pads) >= 5 and self.switch['quit']:   # the recipe's last step
            if self.switch.get('exit') == 'load': self.where = 'title'   # Return to Title Screen: the title, where Load Game is taken
            else: self.where = 'room'; self.write(REPLAY.format(0, 0, 1))
        elif self.where == 'title' and lines == ['tap ENTER', 'wait 2500']:   # the save list's pick
            load = self.switch.get('load', 'taken')
            if load == 'room': self.where = 'room'; self.write(REPLAY.format(0, 0, 1))   # the pick missed: the latest save, the room
            else: self.where = 'loading'; self.loading = 2
        elif self.where == 'loading':
            self.loading -= 1
            if self.loading <= 0:
                if self.switch.get('load') == 'corrupt': self.where = 'title'   # the dialog's OK: back at the title
                else: self.where = 'save'; self.write(REPLAY.format(-1, 0, -1))   # a load leaves the watcher's facts unread
        return 'PAD script finished'

    def enter_replay(self, seen):   # what map_code does between the two halves
        ok = self.switch['in_play']
        if ok: self.where = 'battle'; self.write(REPLAY.format(1, 1, 0))
        seen.update(room_entered=True, started_with='292' if ok else None, in_play=ok, figures_open=True, play_state=self.ui(0), load_clicks=['x'])


def scope(game, **constants):
    tree = ast.parse(SOURCE)
    wanted = ('steps', 'controllable', 'menu_up', 'room_settled', 'world_settled', 'game_over_screen', 'room_step', 'replay_state', 'replay_idle',
              'roomexit_receipt', 'roomexit_leave', 'roomexit_ground', 'human_inventory', 'warrior_resource', 'warriorat_receipt',
              'warriorrelease_receipt', 'warrior_gone', 'warriors_command', 'warriors_health', 'warriors_step', 'warriors_inventory',
              'warriors_point', 'inventory_brief', 'warriors_world', 'warriors_spawn', 'warriors_leave', 'warriors_arrive', 'warriors_choose',
              'warriors_error', 'warriorkeep_receipt', 'warriorkept_receipt', 'warriorrestore_receipt', 'warriorbody_receipt',
              'warriordrop_receipt', 'warworld_step', 'warworld_kept', 'warworld_keep', 'warworld_exit', 'warworld_ground', 'warworld_restore',
              'warworld_cleanup', 'warworld_route', 'warworld', 'warworld_verdict', 'warworld_landed', 'ground_verdict', 'porter_place',
              'porter_ground', 'storyload_title', 'storyload_picked', 'storyload_ask', 'storyload_place', 'save_number', 'loading_now',
              'roomload_receipt', 'storyload_receipt')
    names = ('ROOM_BUSY', 'ROOMEXIT_RETRY', 'ROUTE_LOG', 'WARRIOR_LOG', 'HUMANINV_END', 'WARRIORAT_END', 'WARRIORRELEASE_END', 'WARWORLD_LOG', 'WARRIOR_GATE',
             'WARRIORKEEP_END', 'WARRIORKEPT_END', 'WARRIORRESTORE_END', 'WARRIORDROP_END', 'WARRIORBODY_END', 'WARWORLD_MILESTONES', 'WARWORLD_SHOTS')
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
             LOAD_TRIES=6, NOT_TICKING_TRIES=2, TITLE_ROW=0, WARRIORS_M=10.0, WARWORLD_AT='1370,216,150', WARWORLD_OBSERVE=45, WARWORLD_BODY_WAIT=120,
             ROOMEXIT_SETTLE=[], ROOMEXIT_WAIT=60, ROOMEXIT_TRIES=3, STORYLOAD_SAVE='manualsave0', STORYLOAD_VIA='title', STORYLOAD_TITLE_ROW=2,
             STORYLOAD_LIST=['tap UP', 'wait 700'], STORYLOAD_TAKEN=45, STORYLOAD_NEAR=list(PLACE),
             ARENAKEEP_QUIT='tap ESC;wait 2500|tap UP;wait 800|tap ENTER;wait 2000|tap UP;wait 700|tap ENTER;wait 2500')
    if game:
        blood = iter(range(100, 0, -7))
        s.update(ui=game.ui, log=game.log, ds=game.ds, runtime=Runtime(), pad_done=game.pad, back_to_room=lambda slot, seen: True,
                 settle_room=lambda slot, skips: game.ui(slot), picture=lambda slot, name: game.pictures.append(name) or name,
                 probe_read=lambda kind: dict(units=[], porter_blood=dict(value=next(blood))), probe_brief=lambda row: dict(blood=row['porter_blood']['value']))
    s.update(constants)
    for node in tree.body:
        if isinstance(node, ast.FunctionDef) and node.name in wanted or \
           isinstance(node, ast.Assign) and any(getattr(t, 'id', '') in names for t in node.targets):
            exec(compile(ast.Module([node], []), 'bosses', 'exec'), s)
    return s


def route(**switch):
    """The route against the fake game. exit='load' (the default route): the replay left through the title's Load Game."""
    game = Game(**switch)
    s = scope(game, WARWORLD_LOAD=switch.get('exit') == 'load')
    seen = {}
    s['warworld'](seen, '36', 'world')
    game.enter_replay(seen)
    s['warworld'](seen, '36', 'battle')
    out = seen['warriors']
    json.dumps(out)   # everything must fit the JSON report
    return game, out, s['warworld_verdict'](out)


def step(out, name): return next(r for r in out['steps'] if r['step'] == name)
def names(out): return [r['step'] for r in out['steps']]
CLEANUP = ['warriorrelease', 'warriordrop', 'warriorkept']


class Plan(unittest.TestCase):
    def test_the_route_is_named_stage_by_stage_in_order(self):
        plan = dry(**ENV)
        w = plan['warriors_world']
        self.assertEqual((plan['mode'], plan['codes']), ('map', ['36']))   # Cliff WW1, one launch of one copy
        self.assertEqual([s['step'] for s in w['stages']], LOAD_STAGES)
        # The replay is left through Load Game of the jobs smokes' own save, so BOSSES_WARRIORS_AT is a place of that world.
        load = w['load']
        self.assertEqual((w['exit'], load['save'], load['number'], load['via'], load['seeded'], load['title_row'], load['list_keys'], load['near']),
                         ('load', 'manualsave0', 100, 'title', ['autosave6', 'manualsave0'], 2, ['tap UP', 'wait 700'], list(PLACE)))
        self.assertEqual(w['ground'], dict(tol_m=30.0, radius_m=15.0, wait_s=20, hop_m=0.0)); self.assertEqual(len(load['fallbacks']), 2)
        c = w['commands']; self.assertNotIn('roomexit', c)
        for first, then in (('warriorat 1 X Y Z', 'replaycode CODE+256'), ('replaycode CODE+256', 'warriorkeep [0xRESOURCE]'),
                            ('warriorkeep [0xRESOURCE]', 'puppet.ride goto 1370 216 150'),
                            ('puppet.ride goto 1370 216 150', 'warriorrestore'), ('warriorrestore', 'warriorbody'),
                            ('warriorbody', 'warriorrelease'), ('warriorrelease', 'warriordrop')):
            self.assertLess(c.index(first), len(c) - 1 - c[::-1].index(then), (first, then))
        first = dry(BOSSES_WARRIORS_EXIT='first', **ENV)['warriors_world']   # as before: the title's first row, the room exit
        self.assertEqual(([s['step'] for s in first['stages']], first['exit']), (STAGES, 'first')); self.assertNotIn('load', first)
        self.assertLess(first['commands'].index('roomexit'), first['commands'].index('puppet.ride goto 1370 216 150'))
        for bad in (dict(BOSSES_WARRIORS_EXIT='room'), dict(BOSSES_STORYLOAD_SAVE='autosave6'), dict(BOSSES_GROUND_RADIUS='0')):
            with self.assertRaises(AssertionError, msg=bad): dry(**bad, **ENV)
        self.assertEqual(c[-3:], CLEANUP)
        self.assertEqual((w['at'], w['metres'], w['observe_s'], w['shots_s'], w['body_wait_s'], w['pass_requires'], w['live_verified']),
                         ('1370,216,150', 10, 45, [3, 20, 40], 120, ['warriors_world'], False))
        for key in ('kept', 'exited', 'restored', 'body_loaded', 'spawned', 'realized', 'released', 'dropped'):
            self.assertIn(key, w['findings'])
        self.assertIn('last 80 SPAWN/HUMANINV', w['on_failure'])
        self.assertEqual(w['quit'][0], ['tap ESC', 'wait 2500'])
        self.assertIn("'warriors_world'", plan['assertions'])
        self.assertNotIn('warriors', plan); self.assertNotIn('arenakeep', plan)
        custom = dry(BOSSES_WARRIORS_AT='1145,295,165', BOSSES_WARRIORS_OBSERVE='60', BOSSES_WARRIORS_BODY_WAIT='30', **ENV)['warriors_world']
        self.assertEqual((custom['at'], custom['observe_s'], custom['body_wait_s']), ('1145,295,165', 60, 30))
        self.assertIn('puppet.ride goto 1145 295 165', custom['commands'])

    def test_the_other_routes_are_unchanged(self):
        default, one = dry(BOSSES_MAP='1'), dry(BOSSES_MAP='1', BOSSES_WARRIORS='1')
        self.assertNotIn('warriors_world', default); self.assertNotIn('warriors_world', one)
        self.assertEqual(default['codes'], [str(c) for c in range(36, 46)])
        self.assertEqual((one['codes'], one['warriors']['observe_s'], one['warriors']['shots_s']), (['36'], 30, [3, 20]))
        self.assertEqual([s['step'] for s in one['warriors']['steps']][-1], 'warriors-end')
        world = dry(**ENV)
        self.assertEqual({k: v for k, v in world.items() if k not in ('warriors_world', 'codes')}, {k: v for k, v in default.items() if k != 'codes'})
        self.assertNotIn('roomexit', dry(BOSSES_MAP='1', BOSSES_MAP_CODES='33', BOSSES_ARENAKEEP='1')['arenakeep'])
        self.assertIn("WARRIORS = os.environ.get('BOSSES_WARRIORS') == '1'", SOURCE)
        self.assertIn("WARWORLD = os.environ.get('BOSSES_WARRIORS') == 'world'", SOURCE)
        part = SOURCE[SOURCE.index('def map_code'):SOURCE.index('def room():')]
        self.assertEqual(part.count('WARWORLD'), 2)   # two guarded calls in map_code, nothing else there
        self.assertLess(part.index("if WARWORLD: warworld(seen, code, 'world')"), part.index("seen['room_entered'] = enter_room("))
        self.assertLess(part.index('through_loading(0, seen)'), part.index("if WARWORLD: warworld(seen, code, 'battle')"))
        main = SOURCE[SOURCE.index('\ntry:\n    if REPLAY:'):]
        self.assertEqual(main.count('WARWORLD'), 1)
        self.assertIn("check('warriors_world', all(r['ok'] for r in report['warriors_world'].values()))", main)
        self.assertIn('if WARWORLD and (not MAP or ARENAKEEP or SPAWNFAR or SPAWNFAR_DATA or MISSIONSTART', SOURCE)
        # Both routes that leave the room go through the same stages, and the in-replay route through the same first steps.
        self.assertEqual(SOURCE.count("stage('roomexit-request'"), 1); self.assertEqual(SOURCE.count("'warriors-inventory', inventory="), 1)
        self.assertEqual(SOURCE.count('roomexit_leave(out, where, '), 3); self.assertEqual(SOURCE.count("command('roomexit'"), 1)
        self.assertEqual(SOURCE.count("stage('storyload-landed'"), 1); self.assertEqual(SOURCE.count('storyload_ask(out, where, command, stage)'), 4)   # one load for the world routes (the def, storyload, warriors, Higgs)
        self.assertEqual(SOURCE.count('def porter_ground'), 1); self.assertGreaterEqual(SOURCE.count('porter_ground(out, '), 4)   # one ground check
        self.assertEqual(SOURCE.count('def warriors_leave'), 1); self.assertEqual(SOURCE.count('warriors_leave(out)'), 5)   # the def, the two warriors routes and the two Higgs routes


class Readers(unittest.TestCase):
    def setUp(self): self.s = scope(None)

    def test_a_keep_needs_each_increment_and_the_ready_line(self):
        receipt = self.s['warriorkeep_receipt']
        r = receipt('\n'.join(keep_lines()) + '\n')
        self.assertTrue(r['ok'] and r['ready'] and r['each_plus_one'] and r['answered'])
        self.assertEqual((r['resource'], r['uuid'], r['objects'], len(r['references'])), (RESOURCE, UUID, 5, 5))
        self.assertEqual(r['references'][1], dict(what='config (+0x60)', object='0x600', before=2, after=3))
        self.assertFalse(receipt('\n'.join(keep_lines()[:-1]) + '\n')['ok'])   # no ready line
        self.assertTrue(receipt('\n'.join(keep_lines()[1:]) + '\n')['ok'])     # the ready line may count objects reported on other lines (weapon parameters, nested objects)
        bad = receipt('SPAWN warriorkeep: body data 0x5b0d1 reference increment not verified (2 -> 2)\n'
                      'SPAWN warriorkeep refused: hold incomplete (the new references were given back); nothing is held, do not rely on it after the replay\n')
        self.assertFalse(bad['ok']); self.assertEqual(len(bad['refused']), 2); self.assertTrue(bad['answered'])
        for line in ('SPAWN warrior keep refused: a game event runs', 'SPAWN warrior keep unavailable: natives', 'SPAWN refused: not in the world'):
            self.assertEqual((receipt(line + '\n')['ok'], receipt(line + '\n')['answered']), (False, True), line)
        again = receipt(f'SPAWN warriorkeep: resource {RESOURCE} is kept already (intact); warriordrop first for another\n')
        self.assertTrue(again['already'] and again['answered']); self.assertFalse(again['ok'])
        self.assertFalse(receipt('')['answered'])

    def test_kept_reads_the_unit_and_the_body_stream(self):
        receipt = self.s['warriorkept_receipt']
        battle = receipt('\n'.join(kept_lines('0x77000 pool 4 live 3', 'loaded 0x5b0d1 (the held object)')) + '\n')
        self.assertEqual((battle['intact'], battle['unit_loaded'], battle['stream'], battle['body'], battle['body_loaded'], battle['owned']),
                         (True, True, 'loaded', 'held', True, 0))
        self.assertEqual((battle['held_count'], battle['held_same'], battle['references'], battle['resource']), (5, True, 2, RESOURCE))
        world = receipt('\n'.join(kept_lines()) + '\n')
        self.assertEqual((world['intact'], world['unit'], world['unit_loaded'], world['stream'], world['body_loaded'], world['listed']),
                         (True, 'not loaded', False, 'linked', False, False))
        new = receipt('\n'.join(kept_lines(f'{UNIT} pool 4 live 1', 'loaded 0x5c000 (a new object)', owned=1, listed=True)) + '\n')
        self.assertEqual((new['body'], new['body_loaded'], new['listed'], new['owned'], new['same_uuid']), ('new', True, True, 1, '1'))
        self.assertEqual(receipt('\n'.join(kept_lines(stream='no link')) + '\n')['stream'], 'no link')
        changed = receipt('\n'.join(kept_lines(state="the unit resource's UUID changed", stream='no link')[:1] +
                                    ['SPAWN warrior held unit resource 0x1: vtable changed (freed or reused)']) + '\n')
        self.assertFalse(changed['intact']); self.assertFalse(changed['held_same']); self.assertIn('UUID changed', changed['state'])
        nothing = receipt('SPAWN warriorkept: nothing kept\n')
        self.assertTrue(nothing['nothing_kept'] and nothing['answered']); self.assertFalse(nothing['intact'])
        gate = receipt('SPAWN warrior keep refused: a load runs\n')
        self.assertTrue(gate['answered']); self.assertFalse(gate['intact'] or gate['nothing_kept'])
        self.assertFalse(receipt('')['answered'])

    def test_a_restore_is_clean_only_before_the_listing_native(self):
        receipt = self.s['warriorrestore_receipt']
        made = receipt(f'SPAWN warriorrestore: unit {UNIT} made from the kept resource {RESOURCE}, pool 4 live 0, body stream NO LINK: the body cannot stream here\n')
        self.assertEqual((made['made'], made['unit'], made['pool'], made['clean_refusal']), (True, UNIT, 4, False)); self.assertIn('NO LINK', made['stream'])
        for why in ('nothing kept (warriorkeep inside the Cliff replay first)', 'arenarestore needs settled open-world gameplay after roomexit',
                    'another loaded unit resource carries the kept UUID (the replay runs?); warriordrop, then keep that one'):
            r = receipt(f'SPAWN warriorrestore refused: {why}\n')
            self.assertTrue(r['clean_refusal'] and r['answered'] and not r['made'], why)
        late = receipt('SPAWN warriorrestore refused: the handler made no MULE unit for the kept resource (MaxInstanceCount over the id range, or the list is unreadable)\n')
        self.assertFalse(late['clean_refusal']); self.assertFalse(late['made']); self.assertTrue(late['answered'])
        there = receipt(f'SPAWN warriorrestore: the unit {UNIT} of the kept resource is loaded already (the replay\'s, or restored before): nothing to do\n')
        self.assertTrue(there['already'] and there['answered']); self.assertFalse(there['made'])
        self.assertFalse(receipt('')['answered'])

    def test_a_body_is_realized_by_the_game_or_promoted(self):
        receipt = self.s['warriorbody_receipt']
        before = f'WARRIORBODY id {ID} actor {ACTOR} before: LOD 0 weak body 0x0 body class 0x0 flags 0x4000 state 1 stream loaded\n'
        self.assertTrue(receipt(before + f'WARRIORBODY id {ID} realized by the game: nothing to do\n')['realized'])
        promoted = receipt(before + f'WARRIORBODY id {ID} after 0x22f6e90: LOD 2 weak body 0x9 body class 0x3def9b0 flags 0x4000 state 1; promoted\n')
        self.assertEqual((promoted['realized'], promoted['promoted']), (True, [ID]))
        for tail in (f'WARRIORBODY id {ID} after 0x22f6e90: LOD 0 weak body 0x0 body class 0x0 flags 0x4000 state 1; NOT realized (the body creation returned nothing: entity pool or resource)\n',
                     f'WARRIORBODY id {ID} not at LOD 0 without a body: left to the game\n',
                     f'WARRIORBODY refused id {ID}: the body stream is not loaded: no promotion (the game\'s unit update makes none either)\n'):
            r = receipt(before + tail)
            self.assertEqual((r['realized'], r['answered']), (False, True), tail)
        self.assertFalse(receipt(before)['answered'])   # the `before` line alone is not the answer
        self.assertFalse(re.search(self.s['WARRIORBODY_END'], before, re.M))
        nothing = receipt('WARRIORBODY: no owned warriors\n')
        self.assertTrue(nothing['nothing_owned'] and nothing['answered']); self.assertFalse(nothing['realized'])
        self.assertTrue(receipt('SPAWN warrior keep refused: a load runs\n')['refused'])

    def test_a_drop_takes_the_unit_away_and_gives_each_object_back(self):
        receipt = self.s['warriordrop_receipt']
        r = receipt(f'SPAWN warriordrop: restored unit {UNIT} taken away (0x22fb000)\n' +
                    ''.join(f'SPAWN warriordrop: {what} {obj} given back\n' for what, obj in HELD))
        self.assertEqual((r['taken'], r['given'], r['refused'], r['left_alone']), ([UNIT], [w for w, _ in HELD], [], []))
        left = receipt('SPAWN warriordrop: body data 0x5b0d1 changed: left alone\nSPAWN warriordrop: config (+0x60) 0x600 given back\n')
        self.assertEqual((len(left['left_alone']), left['given']), (1, ['config (+0x60)']))
        refused = receipt('SPAWN warriordrop refused: the restored unit has 1 live actor(s): warriorrelease first\n')
        self.assertTrue(refused['refused'] and refused['answered']); self.assertFalse(refused['given'])
        self.assertTrue(receipt('SPAWN warriordrop: nothing kept\n')['nothing_kept'])
        self.assertTrue(receipt('SPAWN warriordrop: the unit warriorrestore made is gone (another actor manager or unit list): nothing to unlist\n')['unit_gone'])
        self.assertFalse(receipt('')['answered'])

    def test_the_request_names_the_kind_and_a_bad_state(self):
        receipt = self.s['warriorat_receipt']
        made = receipt(ID_LINE + '\nSPAWN warriorat requested 1 returned 1; owned key coop-warrior count 1\n')
        self.assertEqual((made['made'], made['ids'], made['kinds'], made['bad_state']), (True, [ID], ['1'], []))
        bad = receipt('SPAWN warriorat patrol 0x8800 first 10,20,30; native creates at node 0 before move; guards passed, requesting 1\n'
                      f'SPAWN warriorat refused: id {ID} made in a bad state (no pending spawn record): released at once\n'
                      'SPAWN warriorat requested 1 returned 1; owned key coop-warrior count 0\n')
        self.assertEqual((bad['made'], bad['clean_refusal'], len(bad['bad_state'])), (False, False, 1))


class Route(unittest.TestCase):
    def test_the_whole_sequence_in_order(self):
        game, out, verdict = route()
        self.assertEqual(names(out), STAGES)
        self.assertTrue(verdict['ok'], verdict)
        self.assertEqual(game.sent, [
            'humaninv', 'missioncheck 20615', 'missioncheck 25320', 'muleat 1', 'warriorat 1 110 20 30',   # warriors-world
            'humaninv', f'warriorkeep {RESOURCE}', 'warriorkept',                                         # inventory, keep
            'humaninv', 'warriorkept',                                                                     # after the quit
            'roomexit', 'goto 1370 216 150', 'muleat 1', 'muleat 1',                                       # room exit, open ground: two reads that agree
            'warriorkept', 'warriorrestore', 'warriorkept', 'warriorkept', 'humaninv',                     # kept-world, restore, body
            'muleat 1', 'warriorat 1 1380 216 138.1', 'warriorbody', 'humaninv', 'humaninv',                 # one warrior, watched
            'warriorrelease', 'warriordrop', 'warriorkept'])
        keep = step(out, 'warriors-keep')
        self.assertEqual((keep['resource'], keep['objects'], keep['stream'], keep['body'], keep['owned'], keep['released_first']),
                         (RESOURCE, 5, 'loaded', 'held', 0, None))
        self.assertTrue(all(r['after'] == r['before'] + 1 for r in keep['references']))
        leave = step(out, 'warriors-exit-replay')
        self.assertTrue(leave['back_in_room']); self.assertEqual(leave['unloaded'], [UUID])
        self.assertEqual([r['keys'][0] for r in leave['sub_steps']], ['tap ESC', 'tap UP', 'tap ENTER', 'tap UP', 'tap ENTER'])
        self.assertTrue(all(r['pad'] == 'PAD script finished' and r['ui'] and r['picture'] for r in leave['sub_steps']))
        self.assertEqual((leave['replay']['runs'], leave['replay']['room'], leave['kept_state']), (0, 1, 'intact'))
        self.assertIn('ROOMEXIT accepted', step(out, 'roomexit-request')['lines'][-1])
        ground = step(out, 'warriors-ground')
        self.assertEqual((ground['at'], ground['goto'], ground['porter'], ground['metres_from_target'], ground['mules']),
                         ([1370.0, 216.0, 150.0], ['done'], [1370.0, 216.0, 138.1], 0.0, 3))
        self.assertEqual((ground['grounded'], ground['height_m'], ground['attempts'], ground['why']), (True, -11.9, 1, None))
        world = step(out, 'warriors-kept-world')
        self.assertEqual((world['unit'], world['stream'], world['as_expected']), ('not loaded', 'linked', True))
        restore = step(out, 'warriors-restore')
        self.assertEqual((restore['outcome'], restore['unit'], restore['polls'], restore['body_loaded'], restore['body'], restore['soft_failed']),
                         ('made', UNIT, 2, True, 'new', False))
        spawn = step(out, 'warriors-spawn-world')
        self.assertEqual((spawn['outcome'], spawn['ids'], spawn['resource'], spawn['realized'], spawn['soft_failed']), ('made', [ID], None, True, False))
        self.assertEqual([r['at_s'] for r in spawn['samples']], [3, 20, 40, 45])
        self.assertEqual([r.get('picture') for r in spawn['samples']],
                         ['warriors-spawn-world-36-3s', 'warriors-spawn-world-36-20s', 'warriors-spawn-world-36-40s', None])
        self.assertEqual((spawn['porter_blood'], spawn['porter_hurt']), ([100, 93], True))
        self.assertIn('ai state11c', spawn['warrior_lines_end'][0]); self.assertIn('realized by the game', spawn['body_lines'][-1])
        self.assertNotIn('body_lines_late', spawn)
        cleanup = step(out, 'warriors-cleanup')
        self.assertEqual((cleanup['outcome'], cleanup['released'], cleanup['taken'], len(cleanup['given_back']), cleanup['held'], cleanup['drop_attempts']),
                         ('dropped', [ID], [UNIT], 5, 5, 1))
        f = out['findings']
        self.assertEqual({k: f[k] for k in self_milestones()}, dict.fromkeys(self_milestones(), True))
        self.assertEqual((f['reached'], f['world_refusal'], f['restore_refusal'], f['spawn_refusal'], f['body_object']), ('realized', NO_RESOURCE, None, None, 'new'))
        self.assertNotIn('failed', out); self.assertNotIn('log_tail', out)
        self.assertEqual(game.pads[0], ['tap ESC', 'wait 2500'])

    def test_a_promoted_body_counts_and_a_missing_one_is_a_finding(self):
        self.assertTrue(route(body='promoted')[1]['findings']['realized'])
        game, out, verdict = route(body='none')
        spawn = step(out, 'warriors-spawn-world')
        self.assertTrue(verdict['ok'], verdict)   # no crash, nothing refused: the missing body is what the run found
        self.assertEqual((spawn['ok'], spawn['realized'], spawn['soft_failed']), (True, False, True))
        self.assertIn('NOT realized', spawn['body_lines_late'][-1]); self.assertEqual(game.sent.count('warriorbody'), 2)
        self.assertEqual((out['findings']['spawned'], out['findings']['realized'], out['findings']['reached']), (True, False, 'spawned'))
        self.assertEqual(game.sent[-3:], CLEANUP)

    def test_a_body_that_never_streams_is_a_finding_and_the_mod_refuses_the_request_itself(self):
        game, out, verdict = route(body_after=10 ** 6)
        restore = step(out, 'warriors-restore')
        self.assertEqual((restore['ok'], restore['body_loaded'], restore['soft_failed'], restore['stream']), (True, False, True, 'linked'))
        self.assertEqual(restore['polls'], 21)   # every 5 s (and the second each answer takes here) for 120 s
        spawn = step(out, 'warriors-spawn-world')
        self.assertEqual((spawn['outcome'], spawn['ok']), ('refused', True))
        self.assertTrue(verdict['ok'], verdict)
        f = out['findings']
        self.assertEqual((f['restored'], f['body_loaded'], f['spawned'], f['released'], f['dropped'], f['reached']), (True, False, False, None, True, 'restored'))
        self.assertIn('not loaded/readable', f['spawn_refusal'][0])
        self.assertNotIn('warriorbody', game.sent); self.assertEqual(game.sent[-3:], CLEANUP)

    def test_a_clean_refusal_of_the_restore_or_the_request_is_a_finding_then_cleanup(self):
        game, out, verdict = route(restore='another loaded unit resource carries the kept UUID (the replay runs?); warriordrop, then keep that one')
        self.assertEqual(names(out), STAGES[:12] + ['warriors-cleanup'])
        self.assertTrue(verdict['ok'], verdict)
        self.assertEqual(step(out, 'warriors-restore')['outcome'], 'refused')
        f = out['findings']
        self.assertEqual((f['restored'], f['dropped'], f['reached']), (False, True, 'exited')); self.assertIn('kept UUID', f['restore_refusal'][0])
        self.assertNotIn('warriorat 1 1380 216 150', game.sent)
        self.assertEqual(step(out, 'warriors-cleanup')['taken'], [])   # no unit was made: none to take away
        game, out, verdict = route(spawn='no loaded patrol path with readable first node')
        self.assertEqual(names(out), STAGES); self.assertTrue(verdict['ok'], verdict)
        self.assertEqual((out['findings']['spawned'], out['findings']['reached']), (False, 'body_loaded'))
        self.assertEqual(step(out, 'warriors-cleanup')['taken'], [UNIT])

    def test_the_cleanup_runs_after_each_step_that_fails_once_the_keep_was_asked(self):
        cases = dict(
            keep=(dict(keep='multiple battle warrior resources; give a humaninv resource address'), 'warriors-keep', 'battle'),
            kept=(dict(kept_battle="the unit resource's reference count is 0"), 'warriors-keep', 'battle'),
            quit=(dict(quit=False), 'warriors-exit-replay', 'pause'),
            roomexit=(dict(roomexit=['ROOMEXIT refused: listener receipt failed; no retry']), 'roomexit-request', 'room'),
            arrive=(dict(arrive=False), 'roomexit-world', 'room'),
            fact=(dict(fact=False), 'roomexit-fact12-zero', 'world'),
            goto=(dict(goto='refused'), 'warriors-ground', 'world'),
            changed=(dict(kept_world='body data changed or lost its references'), 'warriors-kept-world', 'open'),
            handler=(dict(restore='the handler made no MULE unit for the kept resource (MaxInstanceCount over the id range, or the list is unreadable)'),
                     'warriors-restore', 'open'),
            bad=(dict(spawn='bad'), 'warriors-spawn-world', 'open'),
            fault=(dict(fault_at=60), 'warriors-spawn-world', 'open'))
        for name, (switch, failed, where) in cases.items():
            game, out, verdict = route(**switch)
            self.assertFalse(verdict['ok'], name); self.assertEqual((out['failed'], verdict['failed']), (failed, failed), name)
            self.assertEqual(names(out), STAGES[:STAGES.index(failed) + 1] + ['warriors-cleanup'], name)   # the route stops there, then the cleanup
            self.assertEqual(game.sent[-3:], CLEANUP, name)
            self.assertEqual(game.where, where, name)   # dropped where the porter then is: in the replay too
            self.assertFalse(game.kept or game.listed or game.owned, name)
            cleanup = step(out, 'warriors-cleanup')
            if name not in ('fault',): self.assertTrue(cleanup['ok'], (name, cleanup['failed']))
            self.assertEqual(cleanup['outcome'], 'nothing kept' if name == 'keep' else 'dropped', name)
            self.assertTrue(0 < len(out['log_tail']) <= 80 and out['log_tail_end'], name)
            self.assertTrue(all(l.startswith(('SPAWN', 'HUMANINV', 'WARRIORBODY', 'ROOMEXIT', 'REPLAY')) for l in out['log_tail']), name)
            self.assertFalse(out['findings']['spawned'] and name != 'fault', name)
        game, out, verdict = route(spawn='bad')
        self.assertEqual(step(out, 'warriors-spawn-world')['failed'], ['ok_kind_1', 'ok_no_bad_state', 'ok_made_one_new_id', 'ok_actor_live'])   # no id line at all
        game, out, verdict = route(fault_at=60)
        self.assertIn('ok_no_fault_record_throughout', step(out, 'warriors-spawn-world')['failed'])
        self.assertEqual(step(out, 'warriors-cleanup')['released'], [ID])
        self.assertEqual(step(out, 'roomexit-request')['ok'], True)
        self.assertEqual(route(roomexit=['ROOMEXIT refused: listener receipt failed; no retry'])[0].sent.count('roomexit'), 1)

    def test_an_owned_warrior_is_released_before_the_replay_ends(self):
        game, out, verdict = route(owned_battle=1)
        keep = step(out, 'warriors-keep')
        self.assertTrue(keep['ok'], keep['failed']); self.assertEqual(keep['owned'], 0)
        self.assertIn('SPAWN warriorrelease id 0x2009', keep['released_first'][0])
        self.assertEqual(game.sent[6:10], [f'warriorkeep {RESOURCE}', 'warriorkept', 'warriorrelease', 'warriorkept'])
        self.assertTrue(verdict['ok'], verdict)
        game, out, verdict = route(owned_battle=1, release=False)   # it stays: the replay is not left with it
        self.assertEqual((out['failed'], step(out, 'warriors-keep')['failed']), ('warriors-keep', ['ok_no_owned_warriors']))
        self.assertNotIn('roomexit', game.sent); self.assertEqual(game.pads, [])
        cleanup = step(out, 'warriors-cleanup')
        self.assertEqual((cleanup['ok'], cleanup['drop_attempts'], cleanup['outcome']), (False, 3, 'unclear'))
        self.assertIn('ok_not_refused', cleanup['failed']); self.assertFalse(out['findings']['dropped'])

    def test_a_refused_drop_or_release_fails_the_run(self):
        game, out, verdict = route(drop='the unit is still listed after 0x22fb000: the references stay')
        self.assertFalse(verdict['ok']); self.assertEqual(out['failed'], 'warriors-cleanup')
        cleanup = step(out, 'warriors-cleanup')
        self.assertEqual(cleanup['drop_attempts'], 3)
        self.assertEqual(cleanup['failed'], ['ok_not_refused', 'ok_unit_taken_away', 'ok_given_back_each', 'ok_nothing_kept'])
        f = out['findings']
        self.assertEqual((f['realized'], f['released'], f['dropped'], f['reached']), (True, True, False, 'realized'))
        game, out, verdict = route(release=False)
        self.assertFalse(verdict['ok']); self.assertIn('ok_released_each', step(out, 'warriors-cleanup')['failed'])
        self.assertEqual(out['findings']['released'], False)

    def test_no_battlefield_or_no_resource_asks_nothing_it_cannot(self):
        game, out, verdict = route(in_play=False)
        self.assertEqual(names(out), STAGES[:2]); self.assertFalse(verdict['ok']); self.assertEqual(out['failed'], 'warriors-replay')
        self.assertEqual(len(game.sent), 5); self.assertEqual(game.pads, [])   # nothing kept: no cleanup to make
        self.assertTrue(out['log_tail'])
        game, out, verdict = route(resource=False, keep='no loaded Warriors_Battle unit')
        self.assertEqual(game.sent[6], 'warriorkeep')   # no resource address made up: the mod's own refusal
        self.assertEqual(names(out), STAGES[:4] + ['warriors-cleanup']); self.assertEqual(out['failed'], 'warriors-keep')
        self.assertEqual(game.pads, [])   # the replay is not left with nothing kept

    def test_a_warrior_made_in_the_open_world_first_fails_the_run_and_the_rest_still_runs(self):
        game = Game(); s = scope(game); seen = {}
        game.listed = True; game.polls = 5; game.kept = True   # as if an earlier run left a restored unit behind
        s['warworld'](seen, '36', 'world')
        out = seen['warriors']
        self.assertEqual(out['failed'], 'warriors-world'); self.assertEqual(game.sent[5], 'warriorrelease'); self.assertTrue(out['world_cleanup'])
        game.listed = game.kept = False; game.polls = 0
        game.enter_replay(seen); s['warworld'](seen, '36', 'battle')
        self.assertEqual(names(out), STAGES); self.assertFalse(s['warworld_verdict'](out)['ok'])
        self.assertTrue(out['log_tail'] and out['log_tail_end'])

    def test_an_exception_is_a_failed_route_and_what_is_kept_is_still_dropped(self):
        game, out, verdict = route(raise_on='roomexit')
        self.assertFalse(verdict['ok']); self.assertIn('reader broke at roomexit', verdict['error'])
        self.assertEqual(names(out)[-2:], ['roomexit-room-settled', 'warriors-cleanup'])
        self.assertEqual(game.sent[-3:], CLEANUP); self.assertFalse(game.kept)
        self.assertTrue(out['findings']['dropped']); self.assertEqual(out['failed'], 'error')
        game, out, verdict = route(raise_on='warriorkeep')
        self.assertFalse(verdict['ok']); self.assertEqual(game.sent[-3:], CLEANUP)   # the keep may have been taken: asked to drop anyway
        self.assertFalse(scope(None)['warworld_verdict']({})['ok'])   # a code whose launch never got to the route


class LoadExit(unittest.TestCase):
    """The default exit: the replay left through the title's Load Game of the jobs smokes' save, checked by its place."""
    def test_the_whole_sequence_through_load_game(self):
        game, out, verdict = route(exit='load')
        self.assertEqual(names(out), [n for n in LOAD_STAGES if n not in ('storyload-room-settled', 'storyload-request')])
        self.assertTrue(verdict['ok'], verdict)
        self.assertEqual(game.sent, [
            'humaninv', 'missioncheck 20615', 'missioncheck 25320', 'muleat 1', 'warriorat 1 110 20 30',   # warriors-world
            'humaninv', f'warriorkeep {RESOURCE}', 'warriorkept',                                         # inventory, keep
            'humaninv', 'warriorkept',                                                                     # after the load
            'muleat 1', 'muleat 1',                                                                        # warriors-landed: the save's place
            'goto 1370 216 150', 'muleat 1', 'muleat 1',                                                   # the camp, on the ground
            'warriorkept', 'warriorrestore', 'warriorkept', 'warriorkept', 'humaninv',
            'muleat 1', 'warriorat 1 1380 216 138.1', 'warriorbody', 'humaninv', 'humaninv',
            'warriorrelease', 'warriordrop', 'warriorkept'])
        self.assertNotIn('roomexit', game.sent)   # no room on this way
        leave = step(out, 'warriors-exit-replay')
        self.assertEqual([r['name'] for r in leave['sub_steps']][-5:], ['warriors-36-quit-04', 'warriors-36-title-load', 'warriors-36-title-list',
                                                                         'warriors-36-title-pick', 'warriors-36-title-loading'])
        self.assertEqual((leave['in_world'], leave['back_in_room'], leave['load_refused']), (True, False, None))
        # Load Game is the title's row 2; the world save is the list's last row (UP wraps); ENTER; then the load, with ENTER and Resume Game.
        self.assertEqual(game.pads[5:9], [['wait 2000', 'tap DOWN', 'wait 700', 'tap DOWN', 'wait 700', 'tap ENTER', 'wait 3000'],
                                          ['tap UP', 'wait 700', 'wait 800'], ['tap ENTER', 'wait 2500'], ['wait 500']])
        self.assertEqual(game.pads[9], ['tap ENTER', 'wait 1500', 'resume', 'wait 1000'])
        landed = step(out, 'storyload-landed')
        self.assertEqual((landed['where'], landed['via'], landed['save'], landed['number'], landed['ok_save_taken']), ('world', 'title', 'manualsave0', 100, True))
        self.assertEqual(landed['title_steps'], ['warriors-36-title-load', 'warriors-36-title-list', 'warriors-36-title-pick', 'warriors-36-title-loading'])
        self.assertTrue(step(out, 'roomexit-fact12-zero')['after_a_load'])
        place = step(out, 'warriors-landed')
        self.assertEqual((place['here'], place['asked'], place['near'], place['level'], place['grounded']), (list(PLACE), list(PLACE), True, True, True))
        ground = step(out, 'warriors-ground')
        self.assertEqual((ground['porter'], ground['grounded'], ground['attempts'], ground['mules']), ([1370.0, 216.0, 138.1], True, 1, 3))
        self.assertEqual(out['findings']['reached'], 'realized'); self.assertTrue(out['findings']['exited'])

    def test_a_save_the_game_calls_corrupted_fails_the_exit_with_the_reason(self):
        game, out, verdict = route(exit='load', load='corrupt')   # the dialog over the loading screen, then the title
        self.assertFalse(verdict['ok']); self.assertEqual(out['failed'], 'warriors-exit-replay')
        leave = step(out, 'warriors-exit-replay')
        self.assertIn('ok_save_taken', leave['failed']); self.assertIn('did not load manualsave0', leave['load_refused'])
        self.assertEqual([r['name'] for r in leave['sub_steps']][-2:], ['warriors-36-title-loading', 'warriors-36-title-refused'])   # both pictured
        self.assertEqual(game.where, 'title')   # the dialog's OK was pressed; no other row tried
        self.assertFalse(any(p[:3] == ['wait 2000', 'tap ENTER', 'wait 4000'] for p in game.pads))   # never the title's first row
        self.assertEqual(game.sent[-3:], CLEANUP); self.assertNotIn('goto 1370 216 150', game.sent)
        self.assertEqual(names(out)[-2:], ['warriors-exit-replay', 'warriors-cleanup'])

    def test_another_save_loaded_fails_the_landing_before_any_goto(self):
        game, out, verdict = route(exit='load', landed=(1370.0, 216.0, 568.043))   # a world that is not this save's
        self.assertEqual(out['failed'], 'warriors-landed'); self.assertFalse(out['findings']['exited'])
        place = step(out, 'warriors-landed')
        self.assertFalse(place['near']); self.assertIn("another save's world", place['why'])
        self.assertNotIn('goto 1370 216 150', game.sent); self.assertNotIn('warriorrestore', game.sent); self.assertEqual(game.sent[-3:], CLEANUP)

    def test_a_porter_left_hanging_fails_the_ground_step_and_one_retry_is_made(self):
        game, out, verdict = route(exit='load', hang=2)   # standing still 418 m over the asked height
        self.assertEqual((out['failed'], game.sent.count('goto 1370 216 150')), ('warriors-ground', 2))
        ground = step(out, 'warriors-ground')
        self.assertIn('ok_on_the_ground', ground['failed']); self.assertIn('hanging: 418.1 m above the asked height 150', ground['why'])
        self.assertEqual((ground['porter'], ground['attempts']), ([1370.0, 216.0, 568.1], 2))
        self.assertNotIn('warriorrestore', game.sent); self.assertNotIn('warriorat 1 1380 216 568.1', game.sent); self.assertEqual(game.sent[-3:], CLEANUP)
        game, out, verdict = route(exit='load', hang=1)   # the ground streamed in by the second goto
        self.assertTrue(verdict['ok'], verdict); self.assertEqual(step(out, 'warriors-ground')['attempts'], 2)

    def test_a_pick_that_lands_in_the_room_falls_back_as_the_storyload_route_does(self):
        game, out, verdict = route(exit='load', load='room')   # `roomload N`, not taken here: `roomexit`, then `puppet.story load N`
        self.assertEqual(names(out)[5:11], ['storyload-landed', 'storyload-room-settled', 'roomexit-room-settled', 'roomexit-request', 'roomexit-world',
                                            'roomexit-fact12-zero'])
        self.assertEqual(out['failed'], 'storyload-request')   # this fake takes neither load: the step says so
        self.assertEqual([w for w in game.sent if w.split()[0] in ('roomload', 'roomexit', 'load')], ['roomload 100', 'roomexit', 'load 100'])
        self.assertEqual(game.sent[-3:], CLEANUP)


def self_milestones(): return ('kept', 'exited', 'restored', 'body_loaded', 'spawned', 'realized', 'released', 'dropped')


if __name__ == '__main__':
    unittest.main()
