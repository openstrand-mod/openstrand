"""Game-free checks of kit/showcase_keep.py (Higgs and Cliff's soldiers for the showcase): its interface, the bosses
smoke's route functions it runs (loaded and wired), the dry plan through a real probekit Probe, and the whole keep
route, restore, spawn, census and cleanup against a fake game, with the mutants that must fail."""
import json, math, os, re, subprocess, sys, tempfile, unittest
from pathlib import Path

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import atexit as _atexit, json as _json, shutil as _shutil, tempfile as _tf  # noqa: E402
_HOME = _tf.mkdtemp(prefix='dskit-test-'); _atexit.register(_shutil.rmtree, _HOME, True)   # settings of the tests: state in a temp folder
CFG = os.path.join(_HOME, 'dskit.json'); open(CFG, 'w').write(_json.dumps(dict(state=os.path.join(_HOME, 'state'))))
os.environ['DSKIT_CONFIG'] = CFG
import showcase_keep as keep
from probekit import Stop

PLACE = (1052.25, 410.97, 143.63)   # manualsave0
ROOM_PLACE = keep.ROOM_SAVE_PLACE
TITLE = 'UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 item=unknown'
LOADING = 'UI state: frontend flags=- next=Loading+SystemPause page=7:ui_loading_screen_menu_view phase=2 layers=4/4 world=0 item=unknown'
WORLD = 'UI state: gameplay flags=none page=unknown world=1'
BATTLE = 'UI state: gameplay flags=BossBattle page=unknown world=1'
PAUSE = 'UI state: menu flags=BossBattle+PauseMenu page=3:ui_ingame_pause_menu_view world=1'
ROOM = 'UI state: busy flags=PrivateRoom+StayPrivateRoom page=unknown world=0'
DYING = 'UI state: busy flags=GameOver+BossBattle+PlayerDied page=unknown world=1 item=unknown'   # show5, before the menu
GAMEOVER = 'UI state: menu flags=GameOver+BossBattle page=5:ui_game_over_menu_view world=1'
LOADLIST = 'UI state: menu flags=GameOver page=9:ui_load_menu_view world=1'
REPLAY = 'REPLAY boss replay runs {}, BossBattle {}, AfterBeatBoss 0, GameOver 0, private room {}'
W_RES, W_UNIT, W_ID, W_UUID = '0x1c0ffee00', '0x88000', '0x20ea', '00112233445566778899aabbccddeeff'
W_HELD = [('unit resource', W_RES), ('config (+0x60)', '0x600'), ('unit config (+0x68)', '0x680'), ('body data', '0x5b0d1')]
RESTORABLE = 'restorable: config (+0x60) null after the unload, the object(s) still held (warriorrestore sets them again)'
H_RES, H_CONFIG, H_ID, H_BODY, H_FRESH = '0x1d00', '0x600', '0x28000', '0x5b0d1', '0x5c000'
H_HELD = [('unit resource', H_RES), ('config', H_CONFIG), ('body data', H_BODY)]
PATROL = 'SPAWN warriorat patrol 0x7cf527cc100 first 1276.0,110.0,137.0; native creates at node 0 before move; guards passed, requesting 1'


class Clock:
    def __init__(self): self.now = 0.0
    def monotonic(self): return self.now
    def time(self): return 1.7e9 + self.now
    def sleep(self, seconds): self.now += max(0, seconds)


class Game:
    """One copy: the room save's facility, the private room, the two replays (Cliff 36, Higgs 34), the title's Load
    Game (the row picked by its UPs: 2 the room save, 1 the world save), the world, and the mod's warrior and Higgs
    commands. Switches: second_drops (the Higgs replay's load takes the soldier keep away: the mutant), spawn_path
    (False: no loaded patrol path), die_after_keep ('higgs' / 'soldier': the boss kills the porter right after that
    keep; the Game Over menu: 0 DOWNs the room, 1 the replay again, 2 Load and its save list)."""
    def __init__(self, **switch):
        self.switch = dict(second_drops=False, spawn_path=True, die_after_keep=None); self.switch.update(switch); self.dying_reads = 0
        self.where = 'facility'; self.battle = None; self.text = REPLAY.format(0, 0, 0) + '\n'; self.clock = Clock()
        self.sent, self.pads, self.shots = [], [], []
        self.w_kept = self.w_listed = False; self.w_polls = 0; self.w_owned = []; self.w_restores = 0
        self.h_kept = self.h_listed = False; self.h_polls = 0; self.h_owned = False
        self.ups = 0; self.since_battle = 0; self.loading = 0; self.target = None; self.loads = []

    def write(self, *rows): self.text += ''.join(r + '\n' for r in rows)
    def log(self, slot=0): return self.text
    def ui(self): return dict(facility=WORLD, world=WORLD, open=WORLD, battle=BATTLE, pause=PAUSE, room=ROOM, title=TITLE, loading=LOADING,
                              dying=DYING, gameover=GAMEOVER, loadlist=LOADLIST)[self.where]
    def die(self, kind):
        if self.switch['die_after_keep'] == kind: self.where = 'dying'; self.dying_reads = 0; self.battle = None
    def in_world(self): return self.where in ('facility', 'world', 'open')

    def ds(self, slot, verb, *args):
        if verb == 'alive': return 'True'
        if verb == 'shot': self.shots.append(args[0]); return ''
        if verb == 'pad': self.pad(list(args)); self.write('PAD script finished'); return ''
        if verb == 'cmd': self.cargo(args[0], *args[1:]); return ''
        raise AssertionError((verb, args))

    def pad(self, lines):
        self.pads.append(lines)
        if self.where == 'battle': self.where = 'pause'; self.since_battle = 1
        elif self.where == 'pause':
            self.since_battle += 1
            if self.since_battle >= 5: self.where = 'title'; self.battle = None
        elif self.where == 'dying': raise AssertionError('a key while the porter dies: ' + repr(lines))
        elif self.where == 'gameover' and 'tap ENTER' in lines:
            downs = lines.count('tap DOWN')
            self.where = {0: 'room', 1: 'battle', 2: 'loadlist'}[downs]
            if downs == 1: self.battle = 'higgs'; self.write(REPLAY.format(1, 1, 0))
        elif self.where == 'loadlist':
            if any(l == 'tap UP' for l in lines): self.ups = sum(l == 'tap UP' for l in lines)
            if lines == ['tap ENTER', 'wait 2500']: self.where = 'loading'; self.loading = 2; self.target = {2: 'autosave6', 1: 'manualsave0'}.get(self.ups)
        elif self.where == 'title':
            if any(l == 'tap UP' for l in lines): self.ups = sum(l == 'tap UP' for l in lines)
            if lines == ['tap ENTER', 'wait 2500']: self.where = 'loading'; self.loading = 2; self.target = {2: 'autosave6', 1: 'manualsave0'}.get(self.ups)
        elif self.where == 'loading':
            self.loading -= 1
            if self.loading <= 0:
                self.loads.append(self.target); self.where = 'facility' if self.target == 'autosave6' else 'world'
                self.write(REPLAY.format(-1, 0, -1))
                if self.target == 'autosave6' and self.switch['second_drops']: self.w_kept = False

    def kept_w(self):
        if not self.w_kept: return ['SPAWN warriorkept: nothing kept']
        cliff = self.where in ('battle', 'pause') and self.battle == 'cliff'
        state = 'intact' if cliff or self.w_listed else RESTORABLE
        unit = '0x77000 pool 8 live 3' if cliff else f'{W_UNIT} pool 8 live {len(self.w_owned)}' if self.w_listed else 'not loaded'
        stream = 'loaded 0x5b0d1 (the held object)' if cliff else 'loaded 0x5c000 (a new object)' if self.w_listed and self.w_polls >= 2 else 'linked, not loaded'
        return [f'SPAWN warriorkept: resource {W_RES} {state}, references 2, unit {unit}, units with its UUID {int(cliff or self.w_listed)}'
                f'{", listed by warriorrestore" if self.w_listed else ""}, body stream {stream}, owned warriors {len(self.w_owned)}'] + \
            [f'SPAWN warrior held {w} {o}: same object, references 2' for w, o in W_HELD]

    def kept_h(self):
        if not self.h_kept: return ['SPAWN higgskept: nothing kept']
        fresh = self.h_listed and self.h_polls >= 2
        stream = 'loaded' if self.where in ('battle', 'pause') or fresh else 'linked, not loaded'
        return ['SPAWN higgskept: intact', f'SPAWN higgskept: resource {H_RES} config {H_CONFIG} body stream {stream} body {H_FRESH if fresh else H_BODY} owned {int(self.h_owned)}'] + \
            [f'SPAWN higgskept: held {w} {o} references 2' for w, o in H_HELD]

    def humaninv(self):
        rows = []
        if self.battle == 'cliff' and self.where in ('battle', 'pause'):
            rows = [f'HUMANINV resource {W_RES} type 0x4c0dc60 UUID {W_UUID} unit 0x77000 unitClass 0x3db71b8 MuleType 4 pool 8 live 3 bodyHandle 0x900 '
                    'streamFlags 0x1 bodyData 0x5b0d1 bodyDataClass 0x3cfbc38 config 0x600 variation 0x0 scene/nav unknown']
        for i in self.w_owned:
            rows.append(f'HUMANINV actor 0x2a000 class 0x3db7078 id {i} kind 1 poolSlot 3 live 1 nativeLookup 0x2a000 matchesPool yes LOD 2 locator 0x0 '
                        'weakBody 0x0 bodyClass 0x0 components/weapon/target/AI unknown')
        if self.h_owned or (self.battle == 'higgs' and self.where in ('battle', 'pause')):
            rows.append(f'HUMANINV actor 0x2b000 class 0x3e2b738 id {H_ID} kind 20 poolSlot 0 live 1 nativeLookup 0x2b000 matchesPool yes LOD 2 locator 0x3000 '
                        'weakBody 0x9920 bodyClass 0x3def9b0 components/weapon/target/AI unknown')
        return rows + [f'HUMANINV registered human/warrior resources {len(rows)}; unregistered resources unknown (no heap scan)',
                       f"HUMANINV gameFlags 0x40 initialHiggsPhase 0 replayFact12 {int(self.where in ('battle', 'pause'))}",
                       'HUMANINV registry mission scenes 0; completeness/arena match unknown']

    def cargo(self, file, *words):
        verb = words[0]; self.sent.append(' '.join(map(str, words)))
        if verb == 'state':
            if self.where == 'dying':
                self.dying_reads += 1
                if self.dying_reads > 2: self.where = 'gameover'
            self.write(self.ui())
        elif self.where in ('dying', 'gameover', 'loadlist') and verb in ('warriorkept', 'higgskept', 'higgsinv', 'humaninv'):
            self.write('SPAWN Higgs refused: Higgs experiment needs a loaded world' if verb.startswith('higgs') else 'SPAWN warrior keep refused: needs a loaded world')
        elif verb in ('replaylog', 'replay', 'bosslife'): pass
        elif verb == 'replaycode':
            if self.where == 'room':
                self.battle = {36: 'cliff', 34: 'higgs'}[int(words[1]) % 256]; self.where = 'battle'; self.write(REPLAY.format(1, 1, 0))
        elif verb == 'muleat':
            at = {'facility': ROOM_PLACE, 'world': PLACE, 'open': (1145, 295, 148.9)}.get(self.where, (0, 0, 0))
            self.write('MULEPOS test: 0 MULEs, porter at ' + ','.join(f'{v:g}' for v in at))
        elif verb == 'goto': self.where = 'open'; self.write('RIDE goto done')
        elif verb == 'humaninv': self.write(*self.humaninv())
        elif verb == 'higgsinv':
            self.write(*self.humaninv())
            if self.battle == 'higgs' and self.where in ('battle', 'pause'):
                self.write(f'HIGGSINV actor 0x2b000 locator 0x3000 locatorConfig {H_CONFIG} config {H_CONFIG} type 0x4cac550 P1/P2/P3 12000,13000,5000')
        elif verb == 'warriorkeep':
            if self.battle != 'cliff': self.write('SPAWN warriorkeep refused: no loaded Warriors_Battle unit; nothing is held, do not rely on it after the replay')
            else:
                self.w_kept = True
                self.write(*[f'SPAWN warriorkeep: {w} {o} vtable 0x3db4f58, references {n + 1} -> {n + 2}' for n, (w, o) in enumerate(W_HELD)],
                           f'SPAWN warriorkeep ready: resource {W_RES} UUID {W_UUID}, {len(W_HELD)} objects held; the replay may end (warriorrelease first)')
                self.die('soldier')
        elif verb == 'warriorkept':
            if self.w_listed: self.w_polls += 1
            self.write(*self.kept_w())
        elif verb == 'warriorrestore':
            if not self.w_kept or not self.in_world(): self.write('SPAWN warriorrestore refused: nothing kept')
            else:
                self.w_restores += 1; self.w_listed = True
                self.write(f'SPAWN warriorrestore: unit {W_UNIT} made from the kept resource {W_RES}, pool 8 live 0, body stream linked, not loaded yet')
        elif verb == 'warriorat':
            if not self.switch['spawn_path']: self.write('SPAWN warriorat refused: no loaded patrol path with readable first node'); return
            self.w_owned.append(W_ID)
            self.write(f'SPAWN warriorat resource {W_RES} UUID {W_UUID} unit {W_UNIT} pool 8 live 0 free 8 config 0x600 variation 0x0 body loaded', PATROL,
                       f'SPAWN warriorat id {W_ID} kind 1 actor 0x2a000 moved 1 LOD 0 weak body 0x0 config 0x600 unit config 0x680 weapon ids [0x40]; the unit\'s own update',
                       'SPAWN warriorat requested 1 returned 1; owned key coop-warrior count 1')
        elif verb == 'warriorbody':
            self.write(f'WARRIORBODY id {W_ID} actor 0x2a000 before: LOD 2 weak body 0x9920 body class 0x3def9b0 flags 0x4000 state 1 stream loaded',
                       f'WARRIORBODY id {W_ID} realized by the game: nothing to do')
        elif verb == 'warriorrelease':
            self.write(*[f'SPAWN warriorrelease id {i}: native lookup gone, route/camp/list entries gone' for i in self.w_owned] or ['SPAWN warriorrelease: no owned warriors'])
            self.w_owned = []
        elif verb == 'warriordrop':
            if not self.w_kept: self.write('SPAWN warriordrop: nothing kept')
            else:
                self.w_kept = self.w_listed = False
                self.write(f'SPAWN warriordrop: restored unit {W_UNIT} taken away (0x22fb000)', *[f'SPAWN warriordrop: {w} {o} given back' for w, o in W_HELD])
        elif verb == 'higgskeep':
            if self.battle != 'higgs': self.write('SPAWN higgskeep refused: higgskeep needs the Higgs replay (34) running')
            else:
                self.h_kept = True; self.write(f'SPAWN higgskeep: ready: {len(H_HELD)} objects held, 7 reference slots, 5 arrays; mission actor untouched')
                self.die('higgs')
        elif verb == 'higgskept':
            if self.h_listed: self.h_polls += 1
            self.write(*self.kept_h())
        elif verb == 'higgsrestore':
            if not self.h_kept or not self.in_world(): self.write('SPAWN higgsrestore refused: nothing kept; higgskeep in replay 34 first')
            else: self.h_listed = True; self.write(f'SPAWN higgsrestore: unit 0x99000 pool 1 live 0 body stream linked, not loaded; higgskept until loaded')
        elif verb == 'higgsat':
            self.h_owned = True
            self.write(f'SPAWN higgsat: created id {H_ID} actor 0x2b000 phase 0 life 12000.000000 ring 8 radius 12 Z 148.900000; LOD/body/AI/damage unverified')
        elif verb == 'higgsrelease': self.h_owned = False; self.write('SPAWN higgsrelease: native lookup gone, live 0, body null (or no owned actor)')
        elif verb == 'higgsdrop':
            if not self.h_kept: self.write('SPAWN higgsdrop refused: nothing kept; higgskeep in replay 34 first')
            else: self.h_kept = self.h_listed = False; self.write('SPAWN higgsdrop: unit removed, restored references/arrays undone, holds returned')
        else: raise AssertionError(('unknown command', words))


class FakeProbe:
    """What showcase_keep asks of probekit's Probe."""
    def __init__(self, game, dry=False):
        self.game, self.dry = game, dry; self.report = {}; self.records = []; self.lines = []; self.run_tag = 't-showcase'
    def ds(self, *args, timeout=600):
        self.lines.append(' '.join(map(str, args))); return ''
    def sleep(self, s): self.lines.append(f'(wait {s:g} s)')
    def reader(self, script, *args):
        self.lines.append(f'reader {script} ' + ' '.join(args))
        if self.dry: return ''
        return json.dumps(dict(porter_blood=dict(value=900), actors=[
            dict(id='0x20ea', lod=2, actor_at=[1150.0, 300.0, 149.0], actor_distance=7.1, body=dict(health=dict(current=100.0, full=100.0))),
            dict(id='0x28000', lod=2, actor_at=[1160.0, 295.0, 149.0], actor_distance=15.0, body=dict(health={}, boss_health=dict(higgs=dict(life=12000.0, phase=0))))]))
    def faults(self): return 0
    def flush(self): json.dumps(self.report)   # everything must fit the JSON report
    def record(self, what, command, lines, verdict, kind='read-only', stop=None, **extra):
        self.records.append(dict(what=what, command=command, lines=lines, verdict=verdict))
        if stop and verdict not in ('ok', 'skipped'): raise Stop(f'{verdict} after: {what}')


def live(game):
    """A probe on GAME with the route's namespace on the fake clock (the room's own pad recipe and the replay's load
    are the smoke's enter_room / through_loading, which have their own tests: here they are the fake's moves)."""
    p = FakeProbe(game)
    clock = game.clock
    def until(pred, seconds, step=None):
        end = clock.now + seconds
        while True:
            v = pred()
            if v or clock.now >= end: return v
            clock.sleep(step or 1)
    s = keep.route_scope(dict(ds=game.ds, log=game.log, until=until, time=clock, NOT_TICKING='not ticking', NOT_TICKING_MARK='mod not ticking',
                              runtime=keep._Runtime(p), probe_read=lambda kind, *a: json.loads(p.reader('bossprobe_read.py', kind, *a)),
                              WARWORLD_LOAD=True, HIGGSWORLD=True))
    def enter_room(slot, seen):
        assert game.where == 'facility', game.where   # the terminal beside the room save
        game.where = 'room'; game.write(REPLAY.format(0, 0, 1)); seen['figures_open'] = True; return True
    def through_loading(slot, seen): seen['play_state'] = game.ui(); return game.where == 'battle'
    s.update(enter_room=enter_room, through_loading=through_loading, live=keep._Live(s['ui']))
    p._showkeep_scope = s
    keep.time = clock
    return p


class Interface(unittest.TestCase):
    def tearDown(self): keep.time = __import__('time')

    def test_needs_order_and_limits(self):
        self.assertEqual(keep.needs({'titan': 6, 'whale': 1, 'higgs': 1, 'soldier': 4}), ['soldier', 'higgs'])
        self.assertEqual(keep.needs({'titan': 10}), []); self.assertEqual(keep.needs({'higgs': 1, 'soldier': 0}), ['higgs'])
        for bad in ({'higgs': 2}, {'soldier': 9}): self.assertRaises(ValueError, keep.needs, bad)
        self.assertEqual(keep.parse_bosses('titan:6, whale:1,soldier:4,higgs'), {'titan': 6, 'whale': 1, 'soldier': 4, 'higgs': 1})

    def test_spawn_order_catchers_whale_last_then_soldiers_then_higgs(self):
        self.assertEqual(keep.spawn_order({'higgs': 1, 'soldier': 3, 'whale': 1, 'titan': 6}), ['titan', 'whale', 'soldier', 'higgs'])
        self.assertEqual(keep.spawn_order({'whale': 1, 'titan': 0, 'higgs': 1}), ['whale', 'higgs'])

    def test_baseline(self):
        self.assertEqual(keep.baseline([]), 'ep3-28h')
        self.assertEqual(keep.baseline(['higgs']).split(), ['full', '--only', 'autosave6,manualsave0'])

    def test_patrol_finding(self):
        f = keep.patrol_finding('SPAWN warriorat patrol 0x7cf527cc100 first 1401.1,204.0,134.6; native creates at node 0 before move', [1370, 216, 150])
        self.assertEqual((f['path'], f['first'], f['metres']), ('0x7cf527cc100', [1401.1, 204.0, 134.6], 33.3))
        self.assertIsNone(keep.patrol_finding('SPAWN warriorat refused: no loaded patrol path with readable first node', [0, 0, 0]))


class Scope(unittest.TestCase):
    def test_every_route_function_loads_and_every_name_resolves(self):
        s = keep.route_scope(dict(ds=None, log=None, until=None, time=None, NOT_TICKING='', NOT_TICKING_MARK='', runtime=None, probe_read=None, live=None))
        self.assertEqual(keep.unresolved(s), [])
        self.assertEqual(s['STORYLOAD_TITLE_ROW'], 2); self.assertEqual(s['ROOM_STEPS'], [['tap 4', 'wait 3000']])

    def test_a_renamed_smoke_function_is_named(self):
        src = (KIT / 'bosses_smoke.py').read_text().replace('def warworld_keep(', 'def warworld_keep_renamed(')
        with self.assertRaises(KeyError) as e: keep.route_scope({}, src)
        self.assertIn('warworld_keep', str(e.exception))

    def test_the_bosses_environment_never_changes_the_showcase(self):
        code = ('import showcase_keep as k; s = k.route_scope({}); print(s["ARENAKEEP_QUIT"][:7], s["GROUND_TOL"], s["HIGGS_PHASE"], s["STORYLOAD_SAVE"])')
        r = subprocess.run([sys.executable, '-B', '-c', code], cwd=KIT, capture_output=True, text=True,
                           env=dict(os.environ, BOSSES_ARENAKEEP_QUIT='tap X', BOSSES_GROUND_TOL='99', BOSSES_HIGGS_PHASE='1', BOSSES_STORYLOAD_SAVE='quicksave1'))
        self.assertEqual(r.stdout.split(), ['tap', 'ESC', '30.0', '0', 'manualsave0'], r.stderr)

    def test_load_game_rows_from_the_save_headers(self):
        s = keep.route_scope({})
        with tempfile.TemporaryDirectory() as d:
            for name, when in (('autosave6', 200), ('manualsave0', 100)):
                (Path(d) / name).mkdir(); (Path(d) / name / 'checkpoint.dat').write_bytes(b'ModificationTime = %d\n' % when)
            s['BASELINE_DIR'] = d
            self.assertEqual(keep._target(s, 'autosave6', ROOM_PLACE)['ups'], 2)   # the room save: the row above the last
            self.assertEqual(s['STORYLOAD_LIST'], ['tap UP', 'wait 700'] * 2)
            self.assertEqual(keep._target(s, 'manualsave0', PLACE)['ups'], 1)      # the world save: the last row
            self.assertEqual((s['STORYLOAD_SAVE'], s['STORYLOAD_NEAR']), ('manualsave0', list(PLACE) + [60.0]))
            s['BASELINE_DIR'] = str(Path(d) / 'none')   # headers unread: the known order
            self.assertEqual((keep._target(s, 'autosave6', ROOM_PLACE)['ups'], keep._target(s, 'manualsave0', PLACE)['ups']), (2, 1))


class Dry(unittest.TestCase):
    def test_plan_through_a_probe(self):
        """A real probekit Probe, --dry, with a keeps step and the baseline words."""
        code = ('import showcase_keep as k\nfrom probekit import Probe\nK = k.needs({"titan": 3, "higgs": 1, "soldier": 2})\n'
                'def step(p):\n    k.keep_and_load(p, K); k.restore(p, K)\n    for i in range(2): k.spawn(p, "soldier", (1150.5, 300, 149), i)\n'
                '    k.spawn(p, "higgs", (1160, 295, 149), 0); k.spawn(p, "higgs", (1160, 300, 149), 1); k.census(p); k.cleanup(p, K)\n'
                'P = Probe("keeptest", "doc", [("keeps", "native", "the keeps", step)], k.baseline(K), {})\nraise SystemExit(P.main(["x", "--dry"]))\n')
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / 'mod').mkdir(); (Path(d) / 'mod' / 'config.cpp').write_text('')
            env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'BOSSES_', 'SHOWCASE_'))}
            env.update(DSKIT_SESSION='s', DS_MOD=d)
            r = subprocess.run([sys.executable, '-B', '-c', code], cwd=KIT, env=env, capture_output=True, text=True, timeout=60)
            self.assertEqual([p for p in (Path(_HOME) / 'state' / 'runs').rglob('*') if p.is_file()], [])   # nothing written
        self.assertEqual(r.returncode, 0, r.stderr + r.stdout[-2000:]); out = r.stdout
        order = ['savebase.py s0 full --only autosave6,manualsave0', 'replay 0', 'replaycode 292', 'warriorkeep', 'Load Game, autosave6',
                 'replaycode 290', 'higgskeep', 'Load Game, manualsave0', 'Game Over menu Load (2 DOWNs)', 'puppet.ride goto 1145 295 165',
                 'cmd puppet.cargo warriorkept',
                 'warriorrestore', 'higgsrestore', 'warriorat 1 1150.5 300 149', 'warriorbody', 'higgsat 1160 295 149 0', 'bossprobe_read.py',
                 'higgsrelease', 'higgsdrop', 'warriorrelease', 'warriordrop', 'ds.py 0 x-keeptest stop', 'savebase.py s0 ep1']
        at = 0
        for w in order:   # each after the one before
            at = out.find(w, at); self.assertNotEqual(at, -1, f'{w} (in this order: {order})')
        self.assertEqual(out.count('warriorat 1 '), 2); self.assertEqual(out.count('higgsat '), 1)   # one Higgs at a time
        self.assertLess(out.find('replaycode 292'), out.find('replaycode 290'))   # soldiers first, then Higgs

    def test_plan_rows(self):
        both = keep.plan(['soldier', 'higgs']); one = keep.plan(['higgs'])
        cmds = [c for _, _, c in both]
        self.assertEqual([c for c in cmds if c.startswith('replaycode')], ['replaycode 292', 'replaycode 290'])
        replay = cmds[cmds.index('replaycode 290'):cmds.index('pad quit recipe', cmds.index('replaycode 290'))]
        self.assertEqual(replay, ['replaycode 290', 'pad Resume Game / Skip', 'higgskeep', 'higgskept'])   # the keep and nothing else
        self.assertIn('warriorkept', cmds[cmds.index('puppet.ride goto 1145 295 165'):])   # the soldiers read in the world
        self.assertTrue(any('autosave6 (2 UPs)' in w for _, w, _ in both)); self.assertTrue(any('manualsave0 (1 UP' in w for _, w, _ in both))
        self.assertNotIn('warriorkept', [c for _, _, c in one]); self.assertFalse(any('autosave6' in w for _, w, _ in one))
        self.assertEqual(keep.plan([]), keep.plan([])[:4])


class Route(unittest.TestCase):
    def tearDown(self): keep.time = __import__('time')

    def test_both_kept_soldiers_first_then_higgs_then_the_world_save(self):
        game = Game(); p = live(game)
        st = keep.keep_and_load(p, ['higgs', 'soldier'])
        self.assertIsNone(st['failed'], st.get('routes', {}).get('soldier', {}).get('failed'))
        self.assertEqual(game.loads, ['autosave6', 'manualsave0'])   # the room save between the replays, the world save after
        codes = [c for c in game.sent if c.startswith('replaycode')]
        self.assertEqual(codes, ['replaycode 292', 'replaycode 290'])
        self.assertLess(game.sent.index('warriorkeep ' + W_RES), game.sent.index('higgskeep'))
        self.assertEqual(game.where, 'open'); self.assertEqual(st['porter'][:2], [1145.0, 295.0])
        self.assertEqual([r['where'] for r in st['two_keeps']], ['after the load of autosave6', 'after the load of manualsave0', 'the world'])
        self.assertEqual(game.sent[game.sent.index('replaycode 290') + 1:game.sent.index('replaycode 290') + 3], ['higgskeep', 'higgskept'])   # no listing first
        self.assertTrue(all(r['held'] for r in st['two_keeps'])); self.assertTrue(st['two_keeps_answer'].startswith('both held'))
        self.assertEqual(p.records[-1]['verdict'], 'ok')
        # restore, then soldiers before Higgs, the census, the cleanup
        self.assertEqual(keep.restore(p, ['soldier', 'higgs']), {'soldier': True, 'higgs': True})
        rows = [keep.spawn(p, 'soldier', (1150, 300, 149), 0), keep.spawn(p, 'higgs', (1160, 295, 149), 0), keep.spawn(p, 'higgs', (1160, 300, 149), 1)]
        self.assertEqual((rows[0]['made'], rows[0]['id'], rows[0]['realized'], rows[0]['patrol']['metres']), (True, W_ID, True, 228.0))
        self.assertEqual((rows[1]['made'], rows[1]['id'], rows[1]['life']), (True, H_ID, '12000.000000'))
        self.assertFalse(rows[2]['made']); self.assertIn('one Higgs', rows[2]['refused']); self.assertEqual(game.sent.count('higgsat 1160 295 149 0'), 1)
        c = keep.census(p)
        self.assertEqual((c['soldiers'][0]['live'], c['soldiers'][0]['realized'], c['soldiers'][0]['at']), ('1', True, [1150.0, 300.0, 149.0]))
        self.assertEqual((c['higgs']['id'], c['higgs']['live'], c['higgs']['metres']), (H_ID, '1', 15.0))
        done = keep.cleanup(p, ['soldier', 'higgs'])
        self.assertLess(game.sent.index('higgsrelease'), game.sent.index('warriorrelease'))   # Higgs first: made last
        self.assertTrue(done['higgs']['released'] and done['higgs']['dropped'] and done['higgs']['nothing_kept'])
        self.assertTrue(done['soldier']['released'] and done['soldier']['nothing_kept']); self.assertEqual(len(done['soldier']['given_back']), len(W_HELD))
        json.dumps(p.report)

    def test_killed_after_the_keep_leaves_through_the_game_over_load(self):
        for kind in ('higgs', 'soldier'):
            game = Game(die_after_keep=kind); p = live(game)
            st = keep.keep_and_load(p, ['soldier', 'higgs'])
            self.assertIsNone(st['failed'], (kind, st['routes'][kind].get('failed')))
            self.assertEqual(game.loads, ['autosave6', 'manualsave0']); self.assertEqual(st['usable'], ['soldier', 'higgs'])
            route = st['routes'][kind]
            self.assertTrue(route['game_over_in_replay'].startswith('UI state: busy flags=GameOver')); self.assertTrue(route['game_over'])
            self.assertEqual(route['gameover']['save'], 'autosave6' if kind == 'soldier' else 'manualsave0')
            keep_step = next(r for r in route['steps'] if r['step'].endswith('-keep'))
            self.assertTrue(keep_step['ok']); self.assertTrue(keep_step['kept_refused'])   # read refused in the Game Over: judged in the world
            self.assertEqual(keep.restore(p, ['soldier', 'higgs']), {'soldier': True, 'higgs': True})

    def test_mutant_game_over_row_that_reloads_the_replay_fails(self):
        game = Game(die_after_keep='higgs'); p = live(game)
        keep.GAMEOVER_LOAD_DOWNS = 1   # 'Load Latest Save Data': the replay's own checkpoint (ak3)
        try:
            with self.assertRaises(Stop): keep.keep_and_load(p, ['higgs'])
        finally: keep.GAMEOVER_LOAD_DOWNS = 2
        self.assertIn('the replay again', p.report['keeps']['routes']['higgs']['gameover']['refused'])
        self.assertEqual(game.where, 'battle'); self.assertFalse(any('tap UP' in l for l in game.pads[-1]))   # no list keys into the replay

    def test_one_kind_goes_straight_to_the_world_save(self):
        for kind in ('soldier', 'higgs'):
            game = Game(); p = live(game)
            st = keep.keep_and_load(p, [kind])
            self.assertIsNone(st['failed']); self.assertEqual(game.loads, ['manualsave0']); self.assertIsNone(st['two_keeps'])
            self.assertEqual(len([c for c in game.sent if c.startswith('replaycode')]), 1)

    def test_mutant_second_replay_drops_the_first_keep_fails(self):
        game = Game(second_drops=True); p = live(game)
        st = keep.keep_and_load(p, ['soldier', 'higgs'])   # the route held: the probe goes on with Higgs alone
        self.assertIn('changed the soldier keep', st['two_keeps_answer']); self.assertEqual(p.records[-1]['verdict'], 'unexpected')
        self.assertEqual(st['usable'], ['higgs']); self.assertEqual(keep.restore(p, ['soldier', 'higgs']), {'higgs': True})
        self.assertNotIn('warriorrestore', game.sent)

    def test_mutant_wrong_row_lands_in_the_wrong_save_and_fails(self):
        game = Game(); p = live(game)
        real = keep._target
        keep._target = lambda s, save, near, radius=60.0: real(s, save, near if save != 'autosave6' else PLACE, radius)   # the room save expected at the world save's place
        try:
            with self.assertRaises(Stop): keep.keep_and_load(p, ['soldier', 'higgs'])
        finally: keep._target = real
        self.assertIn('landed', str(p.report['keeps']['failed']))

    def test_cleanup_waits_for_a_settled_world_and_rereads_after_a_world_change(self):
        game = Game(); p = live(game)
        keep.keep_and_load(p, ['soldier']); keep.restore(p, ['soldier']); keep.spawn(p, 'soldier', (1150, 300, 149), 0)
        game.where = 'title'
        done = keep.cleanup(p, ['soldier'])
        self.assertIn('no settled world', done['soldier']); self.assertNotIn('warriorrelease', game.sent)
        game.where = 'open'; game.write('UI state: loading flags=Loading page=7 world=0'); game.w_owned = []   # a load: the ledger is gone
        done = keep.cleanup(p, ['soldier'])
        self.assertEqual(done['soldier']['ids'], []); self.assertNotIn('warriorrelease', game.sent)   # nothing listed: no release asked
        self.assertIn('warriordrop', game.sent); self.assertTrue(p.report['keeps']['world_changes'])

    def test_no_patrol_path_is_asked_again_then_reported(self):
        game = Game(spawn_path=False); p = live(game)
        keep.keep_and_load(p, ['soldier']); keep.restore(p, ['soldier'])
        row = keep.spawn(p, 'soldier', (1150, 300, 149), 0)
        self.assertFalse(row['made']); self.assertEqual(row['patrol_waits'], 5); self.assertIn('no loaded patrol path', row['refused'][0])
        self.assertEqual(game.sent.count('warriorat 1 1150 300 149'), 6)


if __name__ == '__main__':
    unittest.main()
