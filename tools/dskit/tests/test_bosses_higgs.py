"""Offline coverage for the bosses smoke's Higgs probe, BOSSES_MAP=1 with BOSSES_HIGGS=1 (inside the replay) or
BOSSES_HIGGS=world (the mod's `higgsinv`, `higgskeep`, `higgskept`, `higgsrestore`, `higgsat`, `higgsrelease`,
`higgsdrop` around the title's Load Game of the known world save, on one copy): the plans, the readers of the mod's
lines, the order of stages and commands against a fake game, what is a finding (a clean refusal) and what fails (a
crash, a fault record, no answer, an actor left owned), the cleanup after each failure, and that the other routes and
replay mode's BOSSES_HIGGS are as they were."""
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
PROBE_ENV = dict(BOSSES_MAP='1', BOSSES_HIGGS='1')
WORLD_ENV = dict(BOSSES_MAP='1', BOSSES_HIGGS='world')
HEAD = ['higgs-replay', 'higgs-inventory', 'higgs-keep', 'higgs-kept']
PROBE_STAGES = HEAD + ['higgs-spawn', 'higgs-release', 'higgs-end', 'higgs-drop']
WORLD_STAGES = HEAD + ['higgs-exit-replay', 'storyload-landed', 'storyload-room-settled', 'storyload-request', 'roomexit-world',
                       'roomexit-fact12-zero', 'higgs-landed', 'higgs-ground', 'higgs-kept-world', 'higgs-restore', 'higgs-spawn',
                       'higgs-release', 'higgs-drop']
RAN = [s for s in WORLD_STAGES if s not in ('storyload-room-settled', 'storyload-request')]   # the title's load lands in the world
PLACE = (1052.25, 410.97, 143.63)   # manualsave0: where the jobs smokes' save stands
TITLE = 'UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 item=unknown'
LOADING = 'UI state: frontend flags=- next=Loading+SystemPause page=7:ui_loading_screen_menu_view phase=2 layers=4/4 world=0 item=unknown'
WORLD = 'UI state: gameplay flags=none page=unknown world=1'
BATTLE = 'UI state: gameplay flags=BossBattle page=unknown world=1'
PAUSE = 'UI state: menu flags=BossBattle+PauseMenu page=3:ui_ingame_pause_menu_view world=1'
ROOM = 'UI state: busy flags=PrivateRoom+StayPrivateRoom page=unknown world=0'
REPLAY = 'REPLAY boss replay runs {}, BossBattle {}, AfterBeatBoss 0, GameOver 0, private room {}'
RESOURCE, CONFIG, ACTOR, ID, UNIT, BODY, FRESH = '0x1d00', '0x600', '0x2a000', '0x28000', '0x88000', '0x5b0d1', '0x5c000'
HELD = [('unit resource', RESOURCE), ('config', CONFIG), ('body data', BODY), ('body resource 0x38', '0x5b100'), ('entity dependency 0x48', '0x5b200')]
READY = f'SPAWN higgskeep: ready: {len(HELD)} objects held, 7 reference slots, 5 arrays; mission actor untouched'
IN_REPLAY = 'needs settled open world, no replay running/armed, mission 20615 idle'
NOT_FRESH = 'body/entity still the retained objects; wait for a fresh stream load, do not use cleared deep dependencies'
RELEASED = 'SPAWN higgsrelease: native lookup gone, live 0, body null (or no owned actor)'
DROPPED = 'SPAWN higgsdrop: unit removed, restored references/arrays undone, holds returned'
CLEANUP = ['higgsrelease', 'higgsinv', 'higgsdrop', 'higgskept']


def created_line(z='148.900000'):
    return f'SPAWN higgsat: created id {ID} actor {ACTOR} phase 0 life 6000.000000 ring 8 radius 12 Z {z}; LOD/body/AI/damage unverified'


def inventory_lines(live, fact, unit='0x77000', listed=True):
    rows = []
    if listed:
        rows = [f'HUMANINV resource {RESOURCE} type 0x4cac490 UUID 00112233445566778899aabbccddeeff unit {unit} unitClass 0x3e2b878 MuleType n/a pool 1 '
                f'live {live} bodyHandle 0x900 streamFlags 0x1 bodyData {BODY} bodyDataClass 0x3cfbc38 config {CONFIG} variation 0x0 scene/nav unknown',
                f'HUMANINV actor {ACTOR} class 0x3e2b738 id {ID} kind 20 poolSlot 0 live {live} nativeLookup {ACTOR if live else "0x0"} '
                f'matchesPool {"yes" if live else "no/unknown"} LOD 2 locator 0x3000 weakBody 0x9920 bodyClass 0x3def9b0 components/weapon/target/AI unknown']
    rows += [f'HUMANINV registered human/warrior resources {len(rows) // 2}; unregistered resources unknown (no heap scan)',
             f'HUMANINV gameFlags 0x40 initialHiggsPhase 0 replayFact12 {fact}', 'HUMANINV registry mission scenes 0; completeness/arena match unknown']
    if listed:
        rows += [f'HIGGSINV actor {ACTOR} locator 0x3000 locatorConfig {CONFIG} config {CONFIG} type 0x4cac550 P1/P2/P3 6000,6000,6000'] + \
            [f'HIGGSINV config array {off} count 8 data 0x7000' for off in ('0x20', '0x30', '0x50', '0x78', '0x88')] + \
            ['HIGGSINV candidate 0 1.0,2.0,3.0', 'HIGGSINV candidate 1 4.0,5.0,6.0']
    return rows


def kept_lines(state='intact', stream='loaded', body=BODY, owned=0, cleared=False, set_again=False):
    return [f'SPAWN higgskept: {state}', f'SPAWN higgskept: resource {RESOURCE} config {CONFIG} body stream {stream} body {body} owned {owned}'] + \
        [f'SPAWN higgskept: held {what} {obj} references 2' for what, obj in HELD] + \
        [f'SPAWN higgskept: reference entity dependency 0x48 {"0x0" if cleared else "0x5b200"}{" (set by higgsrestore)" if set_again else ""}',
         'SPAWN higgskept: reference body resource 0x38 0x5b100']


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
    """What the route talks to: the mod's log and command file, the UI line, the pad. Switches make one stage fail or
    the mod refuse: inv (listed | refused | silent), keep, kept, quit, load, goto, restore, fresh_after (the `higgskept`
    poll from which the body stream is a new object; None: never), spawn (made | failed | a refusal's text), release,
    drop, bossstate, phase_at (s at which his phase changes), alive, fault_at, raise_on."""
    def __init__(self, **switch):
        self.switch = dict(in_play=True, inv='listed', keep='ready', kept='intact', quit=True, load='taken', goto='done', restore='made',
                           fresh_after=2, spawn='made', release=True, drop='ok', bossstate=True, phase_at=None, alive=True, fault_at=None,
                           raise_on=None, world=False)
        self.switch.update(switch)
        self.where = 'world'
        self.text = REPLAY.format(0, 0, 0) + '\n'
        self.sent, self.pads, self.pictures, self.clock = [], [], [], Clock()
        self.kept = self.listed = self.owned = False
        self.polls = 0; self.gotos = 0; self.loading = 0; self.made_at = None

    def write(self, *rows): self.text += ''.join(r + '\n' for r in rows)
    def log(self, slot): return self.text
    def ui(self, slot): return dict(world=WORLD, battle=BATTLE, pause=PAUSE, room=ROOM, open=WORLD, save=WORLD, title=TITLE, loading=LOADING)[self.where]
    def in_replay(self): return self.where in ('battle', 'pause')
    def fresh(self): return self.listed and self.switch['fresh_after'] is not None and self.polls >= self.switch['fresh_after']

    def cargo(self, *words):
        verb = words[0]; s = self.switch; self.sent.append(' '.join(map(str, words)))
        if s['raise_on'] == verb: raise ValueError('reader broke at ' + verb)
        if verb == 'higgsinv':
            if s['inv'] == 'silent': return
            if s['inv'] == 'refused': self.write('SPAWN Higgs refused: Higgs experiment needs a loaded world')
            elif self.in_replay(): self.write(*inventory_lines(1, 1))
            elif self.listed: self.write(*inventory_lines(int(self.owned), 0, UNIT))
            else: self.write(*inventory_lines(0, 0, listed=False))
        elif verb == 'higgskeep':
            if not self.in_replay(): self.write('SPAWN higgskeep refused: higgskeep needs replay 34, mission 20615 running')
            elif s['keep'] != 'ready': self.write('SPAWN higgskeep refused: ' + s['keep'])
            else: self.kept = True; self.write(READY)
        elif verb == 'higgskept':
            if not self.kept: self.write('SPAWN higgskept: nothing kept')
            elif self.in_replay(): self.write(*kept_lines(s['kept']))
            elif self.where in ('title', 'loading'): self.write('SPAWN Higgs refused: Higgs experiment needs a loaded world')
            elif not self.listed: self.write(*kept_lines('held entity dependency 0x48 slot cleared', 'linked, not loaded', '0x0', cleared=True))
            else:
                self.polls += 1
                self.write(*kept_lines('intact', 'loaded' if self.fresh() or s['fresh_after'] is None else 'linked, not loaded',
                                       FRESH if self.fresh() else BODY, int(self.owned), set_again=True))
        elif verb == 'higgsrestore':
            if self.in_replay() or self.where == 'room': self.write('SPAWN higgsrestore refused: ' + IN_REPLAY)
            elif not self.kept: self.write('SPAWN higgsrestore refused: nothing kept; higgskeep in replay 34 first')
            elif s['restore'] != 'made': self.write('SPAWN higgsrestore refused: ' + s['restore'])
            else:
                self.listed = True
                self.write('SPAWN higgsrestore: entity dependency 0x48 restored', 'SPAWN higgsrestore: array 0x20 rebuilt in engine storage, count 8',
                           f'SPAWN higgsrestore: unit {UNIT} pool 1 live 0 body stream linked, not loaded; higgskept until loaded')
        elif verb == 'higgsat':
            if self.in_replay() or self.where == 'room': self.write('SPAWN higgsat refused: ' + IN_REPLAY)
            elif not self.kept: self.write('SPAWN higgsat refused: nothing kept; higgskeep in replay 34 first')
            elif not self.fresh(): self.write('SPAWN higgsat refused: ' + NOT_FRESH)
            elif s['spawn'] == 'made': self.owned = True; self.made_at = self.clock.now; self.write(created_line())
            elif s['spawn'] == 'failed':
                self.write('SPAWN higgsat: creation failed: actor released before update', 'SPAWN higgsat refused: insert/out-ID/native lookup mismatch')
            else: self.write('SPAWN higgsat refused: ' + s['spawn'])
        elif verb == 'higgsrelease':
            if self.owned and not s['release']: self.write('SPAWN higgsrelease refused: owned identity changed; nothing released')
            else: self.owned = False; self.write(RELEASED)
        elif verb == 'higgsdrop':
            if not self.kept: self.write('SPAWN higgsdrop refused: nothing kept; higgskeep in replay 34 first')
            elif self.owned: self.write('SPAWN higgsdrop refused: owned actor remains; higgsrelease first')
            elif self.in_replay(): self.write('SPAWN higgsdrop refused: a live Higgs still uses this resource')
            elif s['drop'] != 'ok': self.write('SPAWN higgsdrop refused: ' + s['drop'])
            else: self.kept = self.listed = False; self.write(DROPPED)
        elif verb == 'bossstate':
            if s['bossstate']:
                self.write('BOSSSTATE ' + json.dumps(dict(actors_known=True, records_known=True, actors=[], records=[], porter=dict(
                    destructibility_state='absent', damage=None, extra_life=None, full=None, blood=dict(current=900 - self.clock.now, full=1000)))))
        elif verb == 'muleat':
            at = (1145, 295, 148.9) if self.where == 'open' else s.get('landed', PLACE) if self.where == 'save' else (100, 20, 30)
            self.write('MULEPOS test: 0 MULEs, porter at ' + ','.join(f'{v:g}' for v in at))
        elif verb == 'goto':
            self.gotos += 1
            if s['goto'] == 'done': self.where = 'open'
            self.write(f"RIDE goto {s['goto']}")
        elif verb == 'state': self.write(self.ui(0))
        elif verb in ('roomload', 'load'): self.write('ROOMLOAD refused: not in this test' if verb == 'roomload' else 'STORY test: load not asked (unavailable)')
        elif verb == 'roomexit': self.write('ROOMEXIT refused: not in this test; no retry')

    def ds(self, slot, verb, *args):
        if verb == 'alive': return 'True' if self.switch['alive'] else 'False'
        if verb == 'cmd': self.cargo(*args[1:]); return ''
        raise AssertionError((verb, args))

    def pad(self, slot, lines):
        self.pads.append(lines)
        if self.where == 'battle': self.where = 'pause'
        elif self.where == 'pause' and len(self.pads) >= 5 and self.switch['quit']:   # the recipe's last step
            if self.switch['world']: self.where = 'title'   # Return to Title Screen: the title, where Load Game is taken
            else: self.where = 'room'; self.write(REPLAY.format(0, 0, 1))
        elif self.where == 'title' and lines == ['tap ENTER', 'wait 2500']:   # the save list's pick
            if self.switch['load'] == 'room': self.where = 'room'; self.write(REPLAY.format(0, 0, 1))
            else: self.where = 'loading'; self.loading = 2
        elif self.where == 'loading':
            self.loading -= 1
            if self.loading <= 0:
                if self.switch['load'] == 'corrupt': self.where = 'title'
                else: self.where = 'save'; self.write(REPLAY.format(-1, 0, -1))   # a load leaves the watcher's facts unread
        return 'PAD script finished'

    def probe(self, kind):   # bossprobe_read's Higgs actor fields, as probe_brief keeps them
        if not self.owned: return dict(bosses=[], blood=None)
        t = self.clock.now - self.made_at
        changed = self.switch['phase_at'] is not None and t >= self.switch['phase_at']
        return dict(bosses=[dict(id=ID, higgs=[dict(life=6000.0 - t, full=6000.0, phase=1 if changed else 0)])], blood=None)

    def enter_replay(self, seen):   # what map_code does before the route
        ok = self.switch['in_play']
        if ok: self.where = 'battle'; self.write(REPLAY.format(1, 1, 0))
        seen.update(room_entered=True, started_with='290' if ok else None, in_play=ok, figures_open=True, play_state=self.ui(0), load_clicks=['x'])


def scope(game, **constants):
    tree = ast.parse(SOURCE)
    wanted = ('steps', 'controllable', 'menu_up', 'room_settled', 'world_settled', 'game_over_screen', 'room_step', 'replay_state', 'replay_idle',
              'roomexit_receipt', 'roomexit_leave', 'human_inventory', 'warriors_command', 'warriors_health', 'warriors_leave', 'ground_verdict',
              'porter_place', 'porter_ground', 'storyload_title', 'storyload_picked', 'storyload_ask', 'storyload_place', 'save_number', 'loading_now',
              'roomload_receipt', 'storyload_receipt', 'bossstate_read', 'bossstate_brief', 'higgs_end', 'higgs_receipt', 'higgsinv_read',
              'higgskeep_receipt', 'higgskept_receipt', 'higgsrestore_receipt', 'higgsat_receipt', 'higgsrelease_receipt', 'higgsdrop_receipt',
              'higgs_vitals', 'higgs_step', 'higgs_command', 'higgs_inventory', 'higgs_kept', 'higgs_arrive', 'higgs_look', 'higgs_keep', 'higgs_exit',
              'higgs_landed', 'higgs_ground', 'higgs_restore', 'higgs_spawn', 'higgs_release', 'higgs_leave', 'higgs_drop', 'higgs_route', 'higgs',
              'higgs_verdict')
    names = ('ROOM_BUSY', 'ROOMEXIT_RETRY', 'ROUTE_LOG', 'HUMANINV_END', 'BOSSSTATE_END', 'HIGGS_LOG', 'HIGGS_GATE', 'HIGGSINV_END', 'HIGGS_ENDS',
             'HIGGS_MILESTONES', 'HIGGS_KIND', 'HIGGS_CONFIG', 'HIGGS_SHOTS')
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
             LOAD_TRIES=6, NOT_TICKING_TRIES=2, TITLE_ROW=0, HIGGS_M=15.0, HIGGS_PHASE=0, HIGGS_OBSERVE=45, HIGGS_AT='1145,295,165', HIGGS_BODY_WAIT=120,
             ROOMEXIT_SETTLE=[], ROOMEXIT_WAIT=60, ROOMEXIT_TRIES=3, STORYLOAD_SAVE='manualsave0', STORYLOAD_VIA='title', STORYLOAD_TITLE_ROW=2,
             STORYLOAD_LIST=['tap UP', 'wait 700'], STORYLOAD_TAKEN=45, STORYLOAD_NEAR=list(PLACE),
             ARENAKEEP_QUIT='tap ESC;wait 2500|tap UP;wait 800|tap ENTER;wait 2000|tap UP;wait 700|tap ENTER;wait 2500')
    if game:
        s.update(ui=game.ui, log=game.log, ds=game.ds, runtime=Runtime(), pad_done=game.pad, back_to_room=lambda slot, seen: True,
                 settle_room=lambda slot, skips: game.ui(slot), picture=lambda slot, name: game.pictures.append(name) or name,
                 probe_read=game.probe, probe_brief=lambda row: row)
    s.update(constants)
    for node in tree.body:
        if isinstance(node, ast.FunctionDef) and node.name in wanted or \
           isinstance(node, ast.Assign) and any(getattr(t, 'id', '') in names for t in node.targets):
            exec(compile(ast.Module([node], []), 'bosses', 'exec'), s)
    return s


def route(world=False, **switch):
    """The route against the fake game: BOSSES_HIGGS=1 (inside the replay), or world=True for BOSSES_HIGGS=world."""
    game = Game(world=world, **switch)
    s = scope(game, HIGGSWORLD=world)
    seen = {}
    game.enter_replay(seen)
    s['higgs'](seen, '34')
    out = seen['higgs']
    json.dumps(out)   # everything must fit the JSON report
    return game, out, s['higgs_verdict'](out)


def step(out, name): return next(r for r in out['steps'] if r['step'] == name)
def names(out): return [r['step'] for r in out['steps']]


class Plan(unittest.TestCase):
    def test_the_probe_inside_the_replay_is_named_stage_by_stage(self):
        plan = dry(**PROBE_ENV)
        h = plan['higgs_probe']
        self.assertEqual((plan['mode'], plan['codes']), ('map', ['34']))   # Higgs, packed 290: one launch of one copy
        self.assertEqual([s['step'] for s in h['stages']], PROBE_STAGES)
        self.assertEqual((h['mission'], h['packed_code'], h['metres'], h['phase'], h['observe_s'], h['shots_s'], h['pass_requires'], h['live_verified']),
                         (20615, 290, 15, 0, 45, [3, 20, 40], ['higgs_probe'], False))
        c = h['commands']
        for first, then in (('replaycode CODE+256', 'higgsinv'), ('higgsinv', 'higgskeep'), ('higgskeep', 'higgskept'), ('higgskept', 'higgsat X Y Z 0'),
                            ('higgsat X Y Z 0', 'higgsrelease'), ('higgsrelease', 'higgsdrop')):
            self.assertLess(c.index(first), len(c) - 1 - c[::-1].index(then), (first, then))
        self.assertEqual(c[-2:], ['higgsdrop', 'higgskept']); self.assertNotIn('higgsrestore', c)
        self.assertNotIn('load', h); self.assertNotIn('at', h); self.assertNotIn('higgs_world', plan)
        self.assertIn('last 80 SPAWN/HIGGS/HUMANINV/REPLAY', h['on_failure']); self.assertIn('clean refusal', h['soft'])
        self.assertIn("'higgs_probe'", plan['assertions'])
        for key in ('kept', 'exited', 'restored', 'body_loaded', 'created', 'released', 'dropped', 'spawn_refusal'): self.assertIn(key, h['findings'])

    def test_the_world_route_leaves_by_the_known_save_and_names_its_stages(self):
        plan = dry(**WORLD_ENV)
        h = plan['higgs_world']
        self.assertEqual((plan['mode'], plan['codes']), ('map', ['34'])); self.assertNotIn('higgs_probe', plan)
        self.assertEqual([s['step'] for s in h['stages']], WORLD_STAGES)
        load = h['load']
        self.assertEqual((load['save'], load['number'], load['via'], load['seeded'], load['title_row'], load['list_keys'], load['near']),
                         ('manualsave0', 100, 'title', ['autosave6', 'manualsave0'], 2, ['tap UP', 'wait 700'], list(PLACE)))
        self.assertEqual((h['at'], h['body_wait_s'], h['ground'], h['pass_requires']),
                         ('1145,295,165', 120, dict(tol_m=30.0, radius_m=15.0, wait_s=20, hop_m=0.0), ['higgs_world']))
        c = h['commands']
        for first, then in (('higgskeep', 'puppet.ride goto 1145 295 165'), ('puppet.ride goto 1145 295 165', 'higgsrestore'), ('higgsrestore', 'higgsat X Y Z 0'),
                            ('higgsat X Y Z 0', 'bossstate'), ('bossstate', 'higgsrelease'), ('higgsrelease', 'higgsdrop')):
            self.assertLess(c.index(first), len(c) - 1 - c[::-1].index(then), (first, then))
        self.assertIn("'higgs_world'", plan['assertions'])
        custom = dry(BOSSES_HIGGS_AT='1370,216,150', BOSSES_HIGGS_M='20', BOSSES_HIGGS_PHASE='1', BOSSES_HIGGS_OBSERVE='60', BOSSES_HIGGS_BODY_WAIT='30', **WORLD_ENV)['higgs_world']
        self.assertEqual((custom['at'], custom['metres'], custom['phase'], custom['observe_s'], custom['body_wait_s']), ('1370,216,150', 20, 1, 60, 30))
        self.assertIn('higgsat X Y Z 1', custom['commands']); self.assertIn('puppet.ride goto 1370 216 150', custom['commands'])

    def test_what_it_refuses(self):
        for bad in (dict(BOSSES_HIGGS='2'), dict(BOSSES_HIGGS='world', BOSSES_MAP=''), dict(BOSSES_WARRIORS='1', **PROBE_ENV),
                    dict(BOSSES_WARRIORS='world', **WORLD_ENV), dict(BOSSES_ARENAKEEP='1', **PROBE_ENV), dict(BOSSES_HIGGS_PHASE='2', **WORLD_ENV),
                    dict(BOSSES_HIGGS_M='0', **PROBE_ENV), dict(BOSSES_HIGGS_AT='here', **WORLD_ENV), dict(BOSSES_STORYLOAD_SAVE='autosave6', **WORLD_ENV)):
            with self.assertRaises(AssertionError, msg=bad): dry(**bad)

    def test_the_other_routes_and_replay_modes_switch_are_unchanged(self):
        default = dry(BOSSES_MAP='1')
        self.assertEqual(default['codes'], [str(c) for c in range(36, 46)])
        self.assertFalse(any('higgs' in k for k in default))
        for env, key in ((PROBE_ENV, 'higgs_probe'), (WORLD_ENV, 'higgs_world')):   # the route's own key and its code, nothing else
            self.assertEqual({k: v for k, v in dry(**env).items() if k not in (key, 'codes')}, {k: v for k, v in default.items() if k != 'codes'})
        self.assertEqual(dry(BOSSES_MAP='1', BOSSES_HIGGS='0'), default)
        self.assertEqual(dry(BOSSES_MAP='1', BOSSES_WARRIORS='1')['codes'], ['36'])
        # Replay mode (both copies): BOSSES_HIGGS=1 is still `group_boss_higgs`, set by itself for code 34 / 290.
        for env, higgs in ((dict(BOSSES_REPLAY='290'), True), (dict(BOSSES_REPLAY='289'), False), (dict(BOSSES_REPLAY='289', BOSSES_HIGGS='1'), True),
                           (dict(BOSSES_REPLAY='290', BOSSES_HIGGS='0'), False)):
            plan = dry(**env)
            self.assertEqual((plan['mode'], plan['higgs']), ('replay', higgs), env); self.assertNotIn('higgs_probe', plan)
        self.assertIn("HIGGSPROBE = MAP and os.environ.get('BOSSES_HIGGS') == '1'", SOURCE)
        self.assertIn("HIGGSWORLD = os.environ.get('BOSSES_HIGGS') == 'world'", SOURCE)
        part = SOURCE[SOURCE.index('def map_code'):SOURCE.index('def room():')]
        self.assertEqual(part.count('higgs('), 1)   # one guarded call in map_code, after the replay's load
        self.assertLess(part.index('through_loading(0, seen)'), part.index("if globals().get('HIGGSPROBE') or globals().get('HIGGSWORLD'): higgs(seen, code)"))
        main = SOURCE[SOURCE.index('\ntry:\n    if REPLAY:'):]
        self.assertIn("check('higgs_probe', all(r['ok'] for r in report['higgs'].values()))", main)
        self.assertIn("check('higgs_world', all(r['ok'] for r in report['higgs'].values()))", main)
        self.assertEqual(SOURCE.count("command('roomexit'"), 1); self.assertEqual(SOURCE.count('def warriors_leave'), 1)   # the same way out and load


class Readers(unittest.TestCase):
    def setUp(self): self.s = scope(None)

    def test_higgsinv_is_the_human_inventory_and_his_own_rows(self):
        got = self.s['higgsinv_read']('\n'.join(inventory_lines(1, 1)) + '\n')
        self.assertTrue(got['answered'] and got['listed'])
        self.assertEqual(([a['id'] for a in got['actors']], [a['kind'] for a in got['actors']], len(got['native']), got['fact12']), ([ID], ['20'], 1, '1'))
        self.assertEqual(got['configs'], [dict(actor=ACTOR, locator='0x3000', config=CONFIG, type='0x4cac550', lives=[6000.0, 6000.0, 6000.0], ok=True)])
        self.assertEqual((len(got['arrays']), got['candidates'], got['arrays'][0]), (5, 2, ('0x20', '8', '0x7000')))
        dead = self.s['higgsinv_read']('\n'.join(inventory_lines(0, 0, UNIT)) + '\n')
        self.assertEqual((len(dead['actors']), dead['live'], dead['native'], dead['fact12']), (1, [], [], '0'))
        none = self.s['higgsinv_read']('\n'.join(inventory_lines(0, 0, listed=False)) + '\n')
        self.assertEqual((none['answered'], none['actors'], none['configs'], none['registered']), (True, [], [], 0))
        bad = self.s['higgsinv_read']('HIGGSINV actor 0x1 locator 0x0 locatorConfig unknown config 0x2 type 0x4cac551 P1/P2/P3 unknown,0,1\n')
        self.assertEqual((bad['configs'][0]['ok'], bad['configs'][0]['lives'], bad['answered']), (False, None, False))
        zero = self.s['higgsinv_read']('HIGGSINV actor 0x1 locator 0x0 locatorConfig 0x0 config 0x2 type 0x4cac550 P1/P2/P3 6000,0,6000\n')
        self.assertFalse(zero['configs'][0]['ok'])   # a phase life must be positive
        refused = self.s['higgsinv_read']('SPAWN Higgs refused: Higgs experiment needs a loaded world\n')
        self.assertEqual((refused['answered'], refused['listed'], refused['refused']), (True, False, ['Higgs experiment needs a loaded world']))
        self.assertFalse(self.s['higgsinv_read']('')['answered'])

    def test_keep_and_kept(self):
        keep = self.s['higgskeep_receipt'](READY + '\n')
        self.assertEqual((keep['ready'], keep['objects'], keep['slots'], keep['arrays'], keep['refused'], keep['answered']), (True, 5, 7, 5, [], True))
        for text, why in (('SPAWN higgskeep refused: higgskeep needs replay 34, mission 20615 running\n', 'higgskeep needs replay 34, mission 20615 running'),
                          ('SPAWN Higgs refused: mission 20615 state unknown\n', 'mission 20615 state unknown'),
                          ('SPAWN Higgs unavailable: Higgs natives need Windows\n', 'Higgs natives need Windows')):
            r = self.s['higgskeep_receipt'](text)
            self.assertEqual((r['ready'], r['refused'], r['answered']), (False, [why], True))
        self.assertFalse(self.s['higgskeep_receipt'](READY + '\nSPAWN higgskeep refused: later\n')['ready'])
        self.assertFalse(self.s['higgskeep_receipt']('SPAWN warriorkeep ready: resource 0x1 UUID x, 3 objects held\n')['answered'])
        kept = self.s['higgskept_receipt']('\n'.join(kept_lines()) + '\n')
        self.assertEqual((kept['state'], kept['intact'], kept['resource'], kept['config'], kept['stream'], kept['body'], kept['owned'], kept['body_loaded']),
                         ('intact', True, RESOURCE, CONFIG, 'loaded', BODY, 0, True))
        self.assertEqual((kept['held_count'], kept['held_referenced'], kept['held'][3], len(kept['slots']), kept['slots_cleared'], kept['nothing_kept']),
                         (5, True, dict(what='body resource 0x38', object='0x5b100', references=2), 2, [], False))
        after = self.s['higgskept_receipt']('\n'.join(kept_lines('held Higgs resource identity changed', 'linked, not loaded', '0x0', cleared=True)) + '\n')
        self.assertEqual((after['intact'], after['state'], after['stream'], after['body_loaded'], len(after['slots_cleared']), after['held_count']),
                         (False, 'held Higgs resource identity changed', 'linked, not loaded', False, 1, 5))   # the reason is the first row, whatever it starts with
        again = self.s['higgskept_receipt']('\n'.join(kept_lines(body=FRESH, owned=1, set_again=True)) + '\n')
        self.assertEqual((again['body'], again['owned'], len(again['slots_set'])), (FRESH, 1, 1))
        lost = self.s['higgskept_receipt']('\n'.join(kept_lines()).replace(f'held config {CONFIG} references 2', f'held config {CONFIG} references 0') + '\n')
        self.assertFalse(lost['held_referenced'])
        nothing = self.s['higgskept_receipt']('SPAWN higgskept: nothing kept\n')
        self.assertEqual((nothing['nothing_kept'], nothing['answered'], nothing['intact'], nothing['held']), (True, True, False, []))

    def test_restore_at_release_and_drop(self):
        restore = self.s['higgsrestore_receipt']('SPAWN higgsrestore: entity dependency 0x48 restored\nSPAWN higgsrestore: array 0x20 rebuilt in engine storage, count 8\n'
                                                 f'SPAWN higgsrestore: unit {UNIT} pool 1 live 0 body stream linked, not loaded; higgskept until loaded\n')
        self.assertEqual((restore['made'], restore['unit'], restore['live'], restore['stream'], restore['restored'], len(restore['arrays'])),
                         (True, UNIT, 0, 'linked, not loaded', ['entity dependency 0x48 restored'], 1))
        refused = self.s['higgsrestore_receipt']('SPAWN higgsrestore: entity dependency 0x48 restored\nSPAWN higgsrestore refused: body relink not verified; no unit listed\n')
        self.assertEqual((refused['made'], refused['refused'], refused['restored']), (False, ['body relink not verified; no unit listed'], ['entity dependency 0x48 restored']))
        made = self.s['higgsat_receipt'](created_line() + '\n')
        self.assertEqual((made['created'], made['id'], made['actor'], made['phase'], made['life'], made['clean_refusal']), (True, ID, ACTOR, 0, '6000.000000', False))
        clean = self.s['higgsat_receipt']('SPAWN higgsat refused: ' + NOT_FRESH + '\n')
        self.assertEqual((clean['created'], clean['clean_refusal'], clean['creation_failed'], clean['refused']), (False, True, False, [NOT_FRESH]))
        gate = self.s['higgsat_receipt']('SPAWN Higgs refused: mission 20615 state unknown\n')
        self.assertTrue(gate['clean_refusal'])
        failed = self.s['higgsat_receipt']('SPAWN higgsat: creation failed: actor released before update\nSPAWN higgsat refused: insert/out-ID/native lookup mismatch\n')
        self.assertEqual((failed['created'], failed['clean_refusal'], failed['creation_failed']), (False, False, True))   # the native ran: not a clean refusal
        self.assertFalse(self.s['higgsat_receipt']('')['answered'])
        self.assertTrue(self.s['higgsrelease_receipt'](RELEASED + '\n')['released'])
        kept = self.s['higgsrelease_receipt']('SPAWN higgsrelease refused: owned identity changed; nothing released\n')
        self.assertEqual((kept['released'], kept['refused'], kept['answered']), (False, ['owned identity changed; nothing released'], True))
        drop = self.s['higgsdrop_receipt'](DROPPED + '\n')
        self.assertEqual((drop['dropped'], drop['nothing_kept'], drop['refused']), (True, False, []))
        nothing = self.s['higgsdrop_receipt']('SPAWN higgsdrop refused: nothing kept; higgskeep in replay 34 first\n')
        self.assertEqual((nothing['dropped'], nothing['nothing_kept'], nothing['refused'], nothing['answered']), (False, True, [], True))
        live = self.s['higgsdrop_receipt']('SPAWN higgsdrop refused: a live Higgs still uses this resource\n')
        self.assertEqual((live['dropped'], live['refused']), (False, ['a live Higgs still uses this resource']))

    def test_the_ends_of_the_answers_and_his_vitals(self):
        end = self.s['higgs_end']
        self.assertTrue(re.search(end('higgskeep'), READY, re.M)); self.assertTrue(re.search(end('higgskeep'), 'SPAWN higgskeep refused: x', re.M))
        self.assertTrue(re.search(end('higgskept'), 'SPAWN higgskept: nothing kept', re.M))
        self.assertFalse(re.search(end('higgskept'), 'SPAWN higgskept: intact', re.M))   # the resource row follows it
        self.assertTrue(re.search(end('higgskept'), '\n'.join(kept_lines()), re.M))
        self.assertFalse(re.search(end('higgsrestore'), 'SPAWN higgsrestore: entity dependency 0x48 restored', re.M))
        self.assertTrue(re.search(end('higgsrestore'), f'SPAWN higgsrestore: unit {UNIT} pool 1 live 0 body stream no link; higgskept until loaded', re.M))
        self.assertFalse(re.search(end('higgsat'), 'SPAWN higgsat: creation failed: actor released before update', re.M))   # its refusal follows
        for verb in ('higgskeep', 'higgskept', 'higgsrestore', 'higgsat', 'higgsrelease', 'higgsdrop'):
            self.assertTrue(re.search(end(verb), 'SPAWN Higgs refused: not on the game thread', re.M), verb)
            self.assertTrue(re.search(end(verb), 'SPAWN Higgs unavailable: Higgs natives need Windows', re.M), verb)
        vitals = self.s['higgs_vitals']
        self.assertEqual(vitals(dict(bosses=[dict(id=ID, higgs=[dict(life=5000.0, full=6000.0, phase=1)])])), (5000.0, 1))
        self.assertEqual(vitals(dict(bosses=[dict(id=1, titan=[dict(life=5.0)])])), (None, None)); self.assertEqual(vitals(dict(error='x')), (None, None))


class InReplay(unittest.TestCase):
    def test_the_probe_inside_the_replay_in_order(self):
        game, out, verdict = route()
        self.assertEqual(names(out), PROBE_STAGES); self.assertTrue(verdict['ok'], verdict)
        self.assertEqual(game.sent, ['higgsinv', 'higgskeep', 'higgskept',   # inventory, keep, kept
                                     'muleat 1', 'higgsat 115 20 30 0',       # 15 m east of the porter: the mod refuses inside the replay
                                     'higgsrelease', 'higgsinv',              # nothing owned
                                     'higgsinv', 'higgskept',                 # after the quit, in the room
                                     'higgsdrop', 'higgskept'])               # the drop only after the replay
        self.assertEqual(len(game.pads), 5)   # the quit recipe's five steps, between the release and the drop
        inventory = step(out, 'higgs-inventory')
        self.assertEqual((inventory['actor_kind_20'], inventory['native_live'], inventory['config_ok'], inventory['lives'], inventory['arrays'], inventory['fact12']),
                         (True, True, True, [[6000.0, 6000.0, 6000.0]], 5, '1'))
        keep, kept = step(out, 'higgs-keep'), step(out, 'higgs-kept')
        self.assertEqual((keep['outcome'], keep['objects'], keep['slots'], keep['arrays']), ('ready', 5, 7, 5))
        self.assertEqual((kept['state'], kept['stream'], kept['body'], kept['owned'], kept['soft_failed']), ('intact', 'loaded', BODY, 0, False))
        spawn = step(out, 'higgs-spawn')
        self.assertEqual((spawn['outcome'], spawn['refusal'], spawn['point'], spawn['soft_failed'], spawn['ok']), ('refused', [IN_REPLAY], [115.0, 20.0, 30.0], False, True))
        end = step(out, 'higgs-end')
        self.assertTrue(end['back_in_room']); self.assertEqual(end['fact12'], '0')
        self.assertEqual((step(out, 'higgs-release')['outcome'], step(out, 'higgs-drop')['outcome']), ('released', 'dropped'))
        f = verdict['findings']
        self.assertEqual((f['kept'], f['exited'], f['created'], f['released'], f['dropped'], f['reached'], f['spawn_refusal']),
                         (True, False, False, None, True, 'kept', [IN_REPLAY]))
        self.assertTrue(all(r['lines'] for r in out['steps'])); self.assertTrue(all(r['picture'].startswith('room-higgs-34-') for r in out['steps']))
        self.assertNotIn('failed', out); self.assertNotIn('log_tail', out)
        self.assertTrue(all(name.startswith('room-higgs-34-') for name in game.pictures))   # the way out under his own names

    def test_a_refused_keep_is_a_finding_and_the_cleanup_and_the_way_out_still_run(self):
        game, out, verdict = route(keep='no exact loaded Higgs resource')
        self.assertEqual(names(out), ['higgs-replay', 'higgs-inventory', 'higgs-keep', 'higgs-release', 'higgs-end', 'higgs-drop'])
        self.assertTrue(verdict['ok'], verdict)   # refused cleanly: nothing failed
        self.assertEqual((verdict['findings']['kept'], verdict['findings']['keep_refusal'], verdict['findings']['dropped']),
                         (False, ['no exact loaded Higgs resource'], True))
        self.assertEqual(step(out, 'higgs-drop')['outcome'], 'nothing kept'); self.assertNotIn('higgsat', ' '.join(game.sent))
        self.assertEqual(game.sent[-5:-2], ['higgsinv', 'higgsinv', 'higgskept']); self.assertEqual(game.sent[-2:], ['higgsdrop', 'higgskept'])

    def test_a_mod_without_the_commands_fails_at_the_inventory_and_still_leaves_the_replay(self):
        game, out, verdict = route(inv='silent')
        self.assertEqual(names(out), ['higgs-replay', 'higgs-inventory', 'higgs-end'])
        self.assertEqual((verdict['ok'], out['failed']), (False, 'higgs-inventory')); self.assertIn('ok_answered', step(out, 'higgs-inventory')['failed'])
        self.assertNotIn('higgskeep', game.sent); self.assertNotIn('higgsdrop', game.sent); self.assertTrue(step(out, 'higgs-end')['back_in_room'])
        game, out, verdict = route(inv='refused')   # the gate's refusal is an answer: asked on, each stage its own
        self.assertEqual(names(out), PROBE_STAGES); self.assertTrue(step(out, 'higgs-inventory')['soft_failed'])

    def test_no_controllable_fight_asks_nothing(self):
        game, out, verdict = route(in_play=False)
        self.assertEqual((names(out), game.sent, verdict['ok'], out['failed']), (['higgs-replay'], [], False, 'higgs-replay'))
        self.assertIn('blocked', out); self.assertLessEqual(len(out['log_tail']), 80)

    def test_a_drop_still_refused_after_the_replay_is_a_finding(self):
        game, out, verdict = route(drop='restored unit manager changed')
        drop = step(out, 'higgs-drop')
        self.assertEqual((drop['outcome'], drop['attempts'], drop['refusal'], drop['soft_failed'], drop['ok']),
                         ('refused', 3, ['restored unit manager changed'], True, True))
        self.assertEqual((verdict['findings']['dropped'], verdict['findings']['drop_refusal']), (False, ['restored unit manager changed']))
        self.assertEqual(game.sent[-4:], ['higgsdrop', 'higgsdrop', 'higgsdrop', 'higgskept']); self.assertEqual(len(drop['held_left']), 5)


class World(unittest.TestCase):
    def test_the_whole_sequence_in_order(self):
        game, out, verdict = route(world=True)
        self.assertEqual(names(out), RAN); self.assertTrue(verdict['ok'], verdict)
        watch = ['bossstate'] + ['bossstate', 'higgsinv'] * 4
        self.assertEqual(game.sent, ['higgsinv', 'higgskeep', 'higgskept',                # inventory, keep, kept
                                     'higgskept',                                         # after the title's load
                                     'muleat 1', 'muleat 1',                              # landed: two reads that agree
                                     'goto 1145 295 165', 'muleat 1', 'muleat 1',         # open ground
                                     'higgskept', 'higgsinv', 'higgsrestore', 'higgskept', 'higgskept',   # kept-world, restore, a fresh body on the second poll
                                     'muleat 1', 'higgsat 1160 295 148.9 0', 'higgsinv'] + watch +        # created, his id live, the watch
                                    CLEANUP)
        leave = step(out, 'higgs-exit-replay')
        self.assertTrue(leave['in_world']); self.assertEqual([r['keys'][0] for r in leave['sub_steps']][:5], ['tap ESC', 'tap UP', 'tap ENTER', 'tap UP', 'tap ENTER'])
        self.assertTrue(any('-title-pick' in r['name'] for r in leave['sub_steps']))
        self.assertEqual((step(out, 'storyload-landed')['where'], step(out, 'roomexit-fact12-zero')['after_a_load']), ('world', True))
        self.assertEqual(step(out, 'higgs-landed')['here'], list(PLACE))
        ground = step(out, 'higgs-ground')
        self.assertEqual((ground['at'], ground['goto'], ground['porter'], ground['grounded']), ([1145.0, 295.0, 165.0], ['done'], [1145.0, 295.0, 148.9], True))
        world = step(out, 'higgs-kept-world')
        self.assertEqual((world['stream'], world['fact12'], world['owned'], world['as_expected'], len(world['slots_cleared']), world['soft_failed']),
                         ('linked, not loaded', '0', 0, True, 1, False))
        restore = step(out, 'higgs-restore')
        self.assertEqual((restore['outcome'], restore['unit'], restore['polls'], restore['stream'], restore['body'], restore['kept_body'], restore['soft_failed']),
                         ('made', UNIT, 2, 'loaded', FRESH, BODY, False))
        self.assertEqual((restore['restored'], len(restore['arrays']), len(restore['slots_set'])), (['entity dependency 0x48 restored'], 1, 1))
        spawn = step(out, 'higgs-spawn')
        self.assertEqual((spawn['outcome'], spawn['id'], spawn['actor'], spawn['life'], spawn['created_confirmed'], spawn['boundary']),
                         ('created', ID, ACTOR, '6000.000000', True, None))
        self.assertEqual([r['at_s'] for r in spawn['samples']], [3, 20, 40, 45])
        self.assertEqual([r['picture'] for r in spawn['samples']], [f'higgs-34-watch-{t}s' for t in (3, 20, 40, 45)])
        self.assertTrue(all(r['bossstate']['porter']['blood'] and r['actor_lines'] and r['higgs_lines'] and r['phase'] == 0 for r in spawn['samples']))
        release, drop = step(out, 'higgs-release'), step(out, 'higgs-drop')
        self.assertEqual((release['outcome'], release['gone'], drop['outcome'], drop['attempts'], drop['held_left']), ('released', True, 'dropped', 1, []))
        f = verdict['findings']
        self.assertEqual((f['kept'], f['exited'], f['restored'], f['body_loaded'], f['body_object'], f['created'], f['released'], f['dropped'], f['reached']),
                         (True, True, True, True, 'new', True, True, True, 'created'))
        self.assertEqual((f['porter_hurt'], f['higgs_life_changed'], f['bossstate_answered'], f['boundary'], f['spawn_refusal']), (True, True, True, None, None))
        self.assertTrue(all(r['lines'] for r in out['steps'] if r['step'].startswith('higgs-'))); self.assertNotIn('log_tail', out)

    def test_each_clean_refusal_is_a_finding_and_ends_what_depends_on_it(self):
        cases = ((dict(restore='another resource has the held UUID'), 'higgs-restore', 'restore_refusal', ['another resource has the held UUID'], 'exited'),
                 (dict(fresh_after=None), 'higgs-spawn', 'spawn_refusal', [NOT_FRESH], 'restored'),
                 (dict(spawn='Higgs pool occupied; mission actors are never released here'), 'higgs-spawn', 'spawn_refusal',
                  ['Higgs pool occupied; mission actors are never released here'], 'body_loaded'))
        for switch, last, key, why, reached in cases:
            with self.subTest(switch=switch):
                game, out, verdict = route(world=True, **switch)
                self.assertEqual(names(out), RAN[:RAN.index(last) + 1] + ['higgs-release', 'higgs-drop'])
                self.assertTrue(verdict['ok'], verdict); self.assertNotIn('failed', out)
                f = verdict['findings']
                self.assertEqual((f[key], f['reached'], f['created'], f['released'], f['dropped']), (why, reached, False, None, True))
                self.assertEqual(step(out, last)['outcome'], 'refused'); self.assertEqual(game.sent[-4:], CLEANUP)
                if last == 'higgs-restore': self.assertNotIn('higgsat', ' '.join(game.sent))
        stale = step(route(world=True, fresh_after=None)[1], 'higgs-restore')   # loaded, but the kept object: not a fresh load
        self.assertEqual((stale['stream'], stale['body'], stale['soft_failed'], stale['ok']), ('loaded', BODY, True, True))

    def test_a_creation_the_mod_took_back_is_recorded_as_not_clean(self):
        game, out, verdict = route(world=True, spawn='failed')
        spawn = step(out, 'higgs-spawn')
        self.assertEqual((spawn['outcome'], spawn['creation_failed'], spawn['soft_failed'], spawn['ok']), ('creation failed', True, True, True))
        self.assertEqual(game.sent[-4:], CLEANUP); self.assertTrue(verdict['findings']['dropped'])

    def test_a_crash_or_a_fault_record_fails_and_the_cleanup_still_runs(self):
        for switch in (dict(fault_at=0), dict(alive=False)):
            with self.subTest(switch=switch):
                game, out, verdict = route(world=True, **switch)
                self.assertFalse(verdict['ok']); self.assertEqual(out['failed'], 'higgs-replay')
        game, out, verdict = route(world=True)
        late = game.made_at + 10   # a fault record ten seconds into the watch
        game, out, verdict = route(world=True, fault_at=late)
        spawn = step(out, 'higgs-spawn')
        self.assertEqual((out['failed'], verdict['ok'], spawn['ok']), ('higgs-spawn', False, False))
        self.assertIn('ok_no_fault_record_throughout', spawn['failed'])
        self.assertEqual([r['at_s'] for r in spawn['samples']], [3, 20])   # the watch stops at the first bad sample
        self.assertEqual(game.sent[-4:], CLEANUP)
        self.assertLessEqual(len(out['log_tail']), 80); self.assertTrue(any(l.startswith('SPAWN higgsat: created') for l in out['log_tail']))
        self.assertTrue(all(re.match(r'(SPAWN|HIGGS|HUMANINV|REPLAY)', l) for l in out['log_tail'])); self.assertIn(DROPPED, out['log_tail_end'])

    def test_a_created_actor_the_mod_does_not_release_fails_and_nothing_is_dropped(self):
        game, out, verdict = route(world=True, release=False)
        release, drop = step(out, 'higgs-release'), step(out, 'higgs-drop')
        self.assertEqual((out['failed'], verdict['ok'], release['outcome']), ('higgs-release', False, 'refused'))
        self.assertEqual(release['failed'], ['ok_created_released', 'ok_created_gone'])
        self.assertEqual((drop['outcome'], drop['soft_failed']), ('skipped', True)); self.assertNotIn('higgsdrop', game.sent)   # the mod: a failed release is a stop
        self.assertEqual((verdict['findings']['released'], verdict['findings']['dropped']), (False, False))

    def test_a_phase_change_ends_the_watch_at_once(self):
        game, out, verdict = route(world=True, phase_at=15)
        spawn = step(out, 'higgs-spawn')
        self.assertEqual([r['at_s'] for r in spawn['samples']], [3, 20]); self.assertIn('at 20 s: phase 1', spawn['boundary'])
        self.assertEqual(verdict['findings']['boundary'], spawn['boundary']); self.assertTrue(verdict['ok'])   # a finding; released right after
        self.assertEqual(game.sent[-4:], CLEANUP); self.assertTrue(verdict['findings']['released'])

    def test_an_older_mod_without_bossstate_is_watched_without_it(self):
        game, out, verdict = route(world=True, bossstate=False)
        spawn = step(out, 'higgs-spawn')
        self.assertEqual(game.sent.count('bossstate'), 1); self.assertTrue(verdict['ok'])
        self.assertTrue(all(r['bossstate'] is None for r in spawn['samples'])); self.assertIs(verdict['findings']['bossstate_answered'], False)
        self.assertIsNone(verdict['findings']['porter_hurt'])

    def test_each_failed_stage_of_the_way_there_ends_through_the_cleanup(self):
        cases = ((dict(quit=False), 'higgs-exit-replay', 3),   # still in the replay: the mod refuses the drop each time (a finding)
                 (dict(load='corrupt'), 'higgs-exit-replay', 1), (dict(landed=(10, 10, 10)), 'higgs-landed', 1), (dict(goto='refused'), 'higgs-ground', 1))
        for switch, failed, drops in cases:
            with self.subTest(switch=switch):
                game, out, verdict = route(world=True, **switch)
                self.assertEqual((out['failed'], verdict['ok']), (failed, False))
                self.assertEqual(names(out)[-3:], [failed, 'higgs-release', 'higgs-drop']); self.assertNotIn('higgsat', ' '.join(game.sent))
                self.assertNotIn('higgsrestore', game.sent)
                self.assertEqual([c for c in game.sent if c in ('higgsrelease', 'higgsdrop')], ['higgsrelease'] + ['higgsdrop'] * drops)
                self.assertLessEqual(len(out['log_tail']), 80); self.assertTrue(out['log_tail_end'])
        game, out, verdict = route(world=True, load='room')   # the pick missed: the room; the room's own load is refused here
        self.assertEqual(out['failed'], 'roomexit-request'); self.assertEqual(names(out)[-2:], ['higgs-release', 'higgs-drop'])

    def test_a_world_route_that_stops_inside_the_replay_leaves_it_before_the_drop(self):
        for switch, last in ((dict(kept='config changed or lost references'), 'higgs-kept'), (dict(keep='multiple Higgs resources'), 'higgs-keep')):
            with self.subTest(switch=switch):
                game, out, verdict = route(world=True, **switch)
                self.assertEqual(names(out), HEAD[:HEAD.index(last) + 1] + ['higgs-release', 'higgs-end', 'higgs-drop'])
                self.assertTrue(verdict['ok'], verdict)   # what the mod says of its own keep is a finding
                self.assertFalse(verdict['findings']['kept']); self.assertTrue(verdict['findings']['dropped'])
                self.assertEqual(game.sent.count('higgsdrop'), 1); self.assertFalse(game.kept)   # out of the replay first: one drop, taken
                self.assertTrue(step(out, 'higgs-end')['in_world'])   # by the same Load Game
        kept = step(route(world=True, kept='config changed or lost references')[1], 'higgs-kept')
        self.assertEqual((kept['state'], kept['soft_failed'], kept['ok']), ('config changed or lost references', True, True))

    def test_an_error_is_the_routes_failure_and_the_cleanup_is_still_asked(self):
        game, out, verdict = route(world=True, raise_on='higgsrestore')
        self.assertEqual((out['failed'], verdict['ok']), ('error', False)); self.assertIn('reader broke at higgsrestore', out['error'])
        self.assertEqual(game.sent[-4:], CLEANUP); self.assertEqual(names(out)[-2:], ['higgs-release', 'higgs-drop'])
        game, out, verdict = route(world=True, raise_on='higgsinv')   # before anything was kept: nothing to clean up
        self.assertEqual(out['failed'], 'error'); self.assertNotIn('higgsdrop', game.sent)


if __name__ == '__main__':
    unittest.main()
