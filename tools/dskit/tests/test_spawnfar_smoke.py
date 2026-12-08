"""Offline coverage for the spawnfar smoke (a catcher fight far from every BT area with a kept territory): its plan and
switches, the readers of the mod's catcherkeep / catcherkept / catcherfar lines, its registration, and the
bosses map mode's BOSSES_SPAWNFAR plan."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import atexit as _atexit, json as _json, shutil as _shutil, tempfile as _tf  # noqa: E402
_HOME = _tf.mkdtemp(prefix='dskit-test-'); _atexit.register(_shutil.rmtree, _HOME, True)   # settings of the tests: state in a temp folder
CFG = os.path.join(_HOME, 'dskit.json'); open(CFG, 'w').write(_json.dumps(dict(state=os.path.join(_HOME, 'state'))))
os.environ['DSKIT_CONFIG'] = CFG
import spawnfar_smoke as smoke  # noqa: E402
import bossdata_read  # noqa: E402

SMOKE = KIT / 'spawnfar_smoke.py'


def run(*args, cwd=None, script=SMOKE, **extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'SPAWNFAR_', 'BOSSES_')) and k not in ('W', 'T', 'EV')}
    env.update(extra)
    return subprocess.run([sys.executable, '-B', str(script), *args], env=env, cwd=cwd, capture_output=True, text=True, timeout=10)


class Plan(unittest.TestCase):
    def test_plan_needs_no_session_and_writes_nothing(self):
        with tempfile.TemporaryDirectory() as folder:
            for args in (['--help'], ['example', '--dry'], ['--plan']):
                with self.subTest(args=args):
                    r = run(*args, cwd=folder)
                    self.assertEqual(r.returncode, 0, r.stderr)
                    if args != ['--help']:
                        plan = json.loads(r.stdout)
                        self.assertEqual((plan['feature'], plan['copies'], plan['baseline']), ('spawnfar', 1, 'ep3-28h'))
                        self.assertEqual(plan['config'], dict(game_thread=True, puppet_probe=True, debug_menu=True))
                        self.assertTrue(plan['writes_game'] and plan['soft_steps'] and not plan['live_verified'])
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_parts_in_order_and_switches(self):
        steps = '\n'.join(json.loads(run('x', '--dry').stdout)['steps'])
        order = [steps.index(w) for w in ('refused (nothing kept)', 'goto [668.0', 'catcherkeep 8', 'goto [1145.0', 'listed again, unit made',
                                          'catcherat_end 101', 'catcherfar_drop 1')]
        self.assertEqual(order, sorted(order))
        only = json.loads(run('x', '--dry', SPAWNFAR_PARTS='keep,far', SPAWNFAR_AWAY='1,2,3', SPAWNFAR_AHEAD_M='25', SPAWNFAR_TYPE='1').stdout)
        self.assertEqual(only['settings']['parts'], ['keep', 'far'])
        self.assertNotIn('nothing kept', '\n'.join(only['steps']))
        self.assertIn('goto [1.0, 2.0, 3.0]', '\n'.join(only['steps']))
        self.assertIn('catcherfar porter + 25 m east 1 (no S: refused', '\n'.join(only['steps']))
        self.assertIn('catcherfar porter + 25 m east 1 1 (stand-in', '\n'.join(only['steps']))
        self.assertEqual(json.loads(run('x', '--dry', SPAWNFAR_STAND_IN='0').stdout)['settings']['stand_in'], 0)
        for bad in (dict(SPAWNFAR_PARTS='far'), dict(SPAWNFAR_PARTS='keep,nope'), dict(SPAWNFAR_BT='1,2')):
            self.assertNotEqual(run('x', '--dry', **bad).returncode, 0, bad)


class Helpers(unittest.TestCase):
    # As mod/spawners.cpp writes them.
    KEEP = ('SPAWN catcherkeep: kept territory 374745eaa91a (quad, 0x66727b82800, resource 0x2b91985c210) centre 717.3,252.4,155.7 r 230, '
            '50 m from the porter; references 1 -> 2, resource 3 -> 4\n')
    KEPT = ('SPAWN catcherkept: 2 kept\n'
            'SPAWN kept 374745eaa91a (quad, 0x66727b82800, resource 0x2b91985c210): intact, references 2/4, listed 0, unit not loaded\n'
            'SPAWN kept 25077d01fc7d (titan, 0x6670000a000, resource 0x2b900001000): the territory\'s vtable changed (freed or reused)\n')

    def test_keep_and_kept_lines(self):
        self.assertEqual(smoke.keep_refs(self.KEEP), dict(uuid='374745eaa91a', type='quad', territory=[1, 2], resource=[3, 4]))
        self.assertIsNone(smoke.keep_refs('SPAWN catcherkeep refused: 0 territories loaded'))
        rows = smoke.kept_rows(self.KEPT)
        self.assertEqual(rows[0], dict(uuid='374745eaa91a', type='quad', intact=True, references=[2, 4], listed=0, unit_loaded=False, unit_free=None))
        self.assertEqual((rows[1]['intact'], rows[1]['type']), (False, 'titan'))
        self.assertIn('vtable changed', rows[1]['reason'])
        listed = smoke.kept_rows('SPAWN kept 374745eaa91a (quad, 0x1, resource 0x2): intact, references 2/2, listed 1, unit loaded, free 3\n')[0]
        self.assertEqual((listed['listed'], listed['unit_loaded'], listed['unit_free']), (1, True, 3))
        self.assertEqual(smoke.kept_count(self.KEPT + 'SPAWN catcherkept: 0 kept\n'), 0)
        self.assertIsNone(smoke.kept_count('nothing'))

    def test_far_lines_and_the_point(self):
        self.assertTrue(smoke.far_started(['SPAWN far catcher fight started: actor id 0xe001, 1 active record(s)']))
        self.assertFalse(smoke.far_started(['SPAWN catcher fight started: actor id 0xe001', 'SPAWN catcherfar refused: no intact kept']))
        self.assertEqual(smoke.ahead([1145.02, 295.04, 148.87], 40), [1185.0, 295.0, 148.9])
        self.assertIsNone(smoke.ahead(None, 40))
        # sf2: out of a replay arena the porter hung at z 446 over ground at 149: the point takes the ground's height.
        self.assertEqual(smoke.trap_point([1145.0, 295.0, 446.3], 40, 149.0), ([1185.0, 295.0, 149.0], False))
        self.assertEqual(smoke.trap_point([1145.0, 295.0, 148.9], 40, 149.0), ([1185.0, 295.0, 148.9], True))
        self.assertEqual(smoke.trap_point(None, 40, 149.0), (None, False))


class BossData(unittest.TestCase):
    BASE = 0x140000000

    def memory(self):
        import struct
        mem = {}
        def put(a, fmt, *v):
            for i, b in enumerate(struct.pack(fmt, *v)): mem[a + i] = b
        def read(a, n):
            if any(a + i not in mem for i in range(n)): raise OSError('unreadable')
            return bytes(mem[a + i] for i in range(n))
        return mem, put, read

    def test_body_link_resolves_as_the_game_and_classes_pointers(self):
        mem, put, read = self.memory()
        R, h, entry, body, sub = 0x1000, 0x2000, 0x3000, 0x4000, 0x5000
        put(R + 0x18, '<I', 0x400002); put(R + 0x38, '<Q', h)
        put(h, '<Q', entry); put(h + 8, '<Q', 0x80 << 52)            # loaded
        for off in range(0, 0x100, 8): put(body + off, '<Q', 0)
        put(entry + 0x20, '<Q', body); put(body, '<Q', 0x4100); put(body + 0x18, '<I', 3)
        put(body + 0x28, '<Q', sub); put(sub, '<Q', 0x77)            # readable, not an object
        put(body + 0x30, '<Q', self.BASE + 0x123)                     # an image pointer
        put(body + 0x38, '<Q', 0xdead0000)                            # unreadable
        put(0x4100, '<Q', 0)
        row = bossdata_read.resource_row(read, self.BASE, R)
        self.assertEqual(row['refs'], 2)   # the low 22 bits
        link = row['body']
        self.assertEqual((link['handle'], link['entry'], link['loaded'], link['body'], link['body_refs']), ('0x2000', '0x3000', True, '0x4000', 3))
        q = link['body_qwords']
        self.assertEqual(q['0x28'], ['0x5000', 'readable'])
        self.assertEqual(q['0x30'], [hex(self.BASE + 0x123), 'image 0x123'])
        self.assertEqual(q['0x38'], ['0xdead0000', 'unreadable'])
        put(h + 8, '<Q', 0)   # not loaded: no body
        self.assertNotIn('body', bossdata_read.body_link(read, self.BASE, R))
        self.assertEqual(bossdata_read.classify(read, self.BASE, 0), 'null')

    def test_mission_scene_records_are_found_by_their_vtable(self):
        mem, put, read = self.memory()
        region = 0x10000
        for off in range(0, 0x200, 8): put(region + off, '<Q', 0)
        put(region + 0x100, '<Q', self.BASE + bossdata_read.MISSION_SCENE)   # an object at +0x100
        put(region + 0x84, '<Q', self.BASE + bossdata_read.MISSION_SCENE)    # unaligned: not an object
        fact = 0x9000
        for off in range(0, 0x40, 8): put(fact + off, '<Q', 0)
        put(region + 0x130, '<Q', fact)
        found = bossdata_read.missions(read, self.BASE, [(region, 0x200)])
        self.assertEqual([r['object'] for r in found['found']], ['0x10100'])
        self.assertEqual(found['found'][0]['activation_fact']['at'], '0x9000')
        self.assertNotIn('unloading_fact', found['found'][0])
        # The arena's Scene object names its mission scene's UUID at some 8-aligned offset.
        scene = 0x20000
        for off in range(0, 0x200, 8): put(scene + off, '<Q', 0)
        uuid = found['found'][0]['scene_uuid']
        put(region + 0x120, '<Q', 0x1122334455667788); put(region + 0x128, '<Q', 0x99aabbccddeeff00)
        uuid = bossdata_read.missions(read, self.BASE, [(region, 0x200)])['found'][0]['scene_uuid']
        for i, b in enumerate(bytes.fromhex(uuid)): mem[scene + 0x98 + i] = b
        self.assertEqual(bossdata_read.matches(read, scene, {uuid}), {uuid: ['0x98']})
        # bd3: the zero UUID never matches; a UUID one pointer away (an object's +0x8) does.
        self.assertEqual(bossdata_read.matches(read, scene, {'00' * 16}), {})
        other = 0x30000
        for off in range(0, 0x20, 8): put(other + off, '<Q', 0)
        for i, b in enumerate(bytes.fromhex('ab' * 16)): mem[other + 8 + i] = b
        put(scene + 0x80, '<Q', other)
        self.assertEqual(bossdata_read.matches(read, scene, {'ab' * 16}), {'ab' * 16: ['0x80->+0x8']})


class Registration(unittest.TestCase):
    def test_registered(self):
        self.assertIn('[spawnfar]="spawnfar_smoke.py 9of"', (KIT / 'dskit').read_text())
        source = SMOKE.read_text()
        self.assertNotIn("'1', tag", source)   # s0 only
        self.assertIn("ds('shot', f'{count[0]:02d}-{name}')", source)   # pictures carry the run tag

    def test_arenakeep_dry_plan_names_native_release_gate_and_quit_override(self):
        env = dict(BOSSES_MAP='1', BOSSES_MAP_CODES='33,42', BOSSES_ARENAKEEP='1', BOSSES_ARENAKEEP_FORCE='1')
        with tempfile.TemporaryDirectory() as folder:
            result = run('example', '--dry', script=KIT / 'bosses_smoke.py', cwd=folder, **env)
            self.assertEqual(result.returncode, 0, result.stderr)
            plan = json.loads(result.stdout)
            self.assertEqual(plan['codes'], ['33', '42'])
            keep = plan['arenakeep']
            self.assertEqual((keep['route'], keep['force'], keep['command']), ('room', True, 'arenakeep 1'))
            self.assertIn('unit live 0', keep['release'])
            self.assertIn('arenakeep ready', keep['exit_gate'])
            self.assertEqual(keep['quit'][0], ['tap ESC', 'wait 2500'])
            self.assertTrue(keep['soft_steps'])
            self.assertFalse(keep['quit_live_verified'])
            self.assertIn('arenarestore', keep['steps'])
            self.assertEqual(list(Path(folder).iterdir()), [])
        recipe = 'tap ESC;wait 1200|tap DOWN;wait 600|tap ENTER;wait 900'
        custom = json.loads(run('example', '--dry', script=KIT / 'bosses_smoke.py',
                                BOSSES_ARENAKEEP_QUIT=recipe, **env).stdout)
        self.assertEqual(custom['arenakeep']['quit'], [['tap ESC', 'wait 1200'], ['tap DOWN', 'wait 600'], ['tap ENTER', 'wait 900']])
        plain = json.loads(run('example', '--dry', script=KIT / 'bosses_smoke.py', **dict(env, BOSSES_ARENAKEEP_FORCE='0')).stdout)
        self.assertEqual(plain['arenakeep']['command'], 'arenakeep')

    def test_bosses_map_mode_keeps_the_arena_territory(self):
        plan = json.loads(run('example', '--dry', script=KIT / 'bosses_smoke.py', BOSSES_MAP='1', BOSSES_SPAWNFAR='1', BOSSES_MAP_CODES='33,42').stdout)
        self.assertEqual(plan['spawnfar']['at'], '1145,295,165')
        self.assertEqual(plan['spawnfar']['steps'][0], 'catcherkeep T')
        self.assertNotIn('spawnfar', json.loads(run('example', '--dry', script=KIT / 'bosses_smoke.py', BOSSES_MAP='1').stdout))
        self.assertIn("if (SPAWNFAR or SPAWNFAR_DATA) and seen['started_with']:", (KIT / 'bosses_smoke.py').read_text())   # after the boss is up
        data = json.loads(run('example', '--dry', script=KIT / 'bosses_smoke.py', BOSSES_MAP='1', BOSSES_SPAWNFAR_DATA='1', BOSSES_SPAWNFAR_ROUTE='room').stdout)
        self.assertEqual((data['spawnfar_data']['reads'], data['spawnfar_data']['route']), (['arena', 'kept', 'away'], 'room'))
        self.assertEqual(data['spawnfar_data']['quit'][0], ['tap ESC', 'wait 2500'])
        self.assertEqual(data['spawnfar_data']['exit'], 'none')
        load = json.loads(run('example', '--dry', script=KIT / 'bosses_smoke.py', BOSSES_MAP='1', BOSSES_ARENAKEEP='1', BOSSES_ARENAKEEP_ROUTE='load').stdout)
        self.assertEqual(load['arenakeep']['route'], 'load')
        source = (KIT / 'bosses_smoke.py').read_text()
        part = source[source.index('def arena_keep'):source.index('def spawn_far')]
        self.assertIn("'tap DOWN', 'wait 700'] * downs + ['tap ENTER'", part)
        self.assertIn("2 if ARENAKEEP_ROUTE == 'load'", part)   # ak3: 'Load' (3rd), not 'Load Latest Save Data' (the replay's checkpoint)
        self.assertIn("'tap DOWN', 'wait 700'] * LOAD_ROW", part)
        self.assertIn("'not in the world' in l", part)   # ak3: the keep is asked again until the replay is in play
        self.assertLess(part.index("command('arenarestore'"), part.index("command('catcherfar'"))   # the restore before the far fight   # bd4/bd7: the direct exit crashed the game: never sent
        pad = json.loads(run('example', '--dry', script=KIT / 'bosses_smoke.py', BOSSES_MAP='1', BOSSES_SPAWNFAR_DATA='1', BOSSES_SPAWNFAR_EXIT='tap C;wait 1500').stdout)
        self.assertEqual(pad['spawnfar_data']['exit'], [['tap C', 'wait 1500']])
        source = (KIT / 'bosses_smoke.py').read_text()
        self.assertNotIn("command('privateroom', 0", source)   # bd4/bd7: never the direct exit
        part = source[source.index("def settle_room"):source.index("def arena_keep")]
        self.assertIn('RESUME', part)   # bd4: the room's loading screen gets Resume Game
        part = source[source.index("route.setdefault('room_skips'"):source.index("# The way out")]
        self.assertIn("if not settled:", part)
        r = run('example', '--dry', script=KIT / 'bosses_smoke.py', BOSSES_MAP='1', BOSSES_SPAWNFAR_DATA='1', BOSSES_SPAWNFAR_EXIT='mod')
        self.assertTrue(r.returncode != 0 or 'crashed' in r.stdout + r.stderr or '"exit"' in r.stdout)
        # bd6: settled means PrivateRoom+StayPrivateRoom without the direct entry, load, setup, pause or cutscene flags.
        import ast
        tree = ast.parse(source)
        scope = dict(re=__import__('re'))
        for node in tree.body:
            if isinstance(node, ast.FunctionDef) and node.name in ('room_settled', 'controllable') or \
               isinstance(node, ast.Assign) and any(getattr(t, 'id', '') == 'ROOM_BUSY' for t in node.targets):
                exec(compile(ast.Module([node], []), 'bosses', 'exec'), scope)
        settled = scope['room_settled']
        # ak1 (whale): only the Game Over screen counts as its Game Over, not the Annihilation flag in play.
        over = next(n for n in tree.body if isinstance(n, ast.FunctionDef) and n.name == 'game_over_screen')
        states = iter(['UI state: gameplay flags=BossBattle+Annihilation page=unknown world=1',
                       'UI state: paused flags=GameOver+BossBattle+SystemPause page=1:ui_game_over_menu_view phase=2 world=1'])
        scope2 = dict(re=__import__('re'), ui=lambda slot: next(states))
        exec(compile(ast.Module([over], []), 'bosses', 'exec'), scope2)
        self.assertIsNone(scope2['game_over_screen'](0))
        self.assertTrue(scope2['game_over_screen'](0))
        self.assertTrue(settled('UI state: busy flags=PrivateRoom+StayPrivateRoom page=unknown world=1'))
        self.assertFalse(settled('UI state: busy flags=PrivateRoom+DirectIntoPrivateRoom page=unknown world=1'))
        self.assertFalse(settled('UI state: busy flags=PrivateRoom+StayPrivateRoom+Cutscene page=unknown world=1'))
        self.assertFalse(settled('UI state: busy flags=PrivateRoom+StayPrivateRoom+BossBattle page=unknown world=1'))
        self.assertFalse(settled('UI state: loading flags=PrivateRoom+Loading+SystemPause+DirectIntoPrivateRoom page=7 world=1'))



if __name__ == '__main__':
    unittest.main()
