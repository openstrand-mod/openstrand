"""Offline coverage for the jobs smoke (the mod's job runner and its traps, live): its plan and switches, the jobs it
writes (axes, distances, the traps), the readers of the mod's JOB lines."""
import json
import math
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import jobs_smoke as smoke  # noqa: E402

SMOKE = KIT / 'jobs_smoke.py'


def run(*args, cwd=None, **extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'JOBS_')) and k not in ('W', 'T', 'EV')}
    env.update(extra)
    return subprocess.run([sys.executable, '-B', str(SMOKE), *args], env=env, cwd=cwd, capture_output=True, text=True, timeout=10)


class Plan(unittest.TestCase):
    def test_plan_needs_no_session_and_writes_nothing(self):
        with tempfile.TemporaryDirectory() as folder:
            for args in (['--help'], ['example', '--dry'], ['--plan']):
                with self.subTest(args=args):
                    r = run(*args, cwd=folder)
                    self.assertEqual(r.returncode, 0, r.stderr)
                    if args != ['--help']:
                        plan = json.loads(r.stdout)
                        self.assertEqual((plan['feature'], plan['copies'], plan['baseline']), ('jobs', 1, 'ep3-28h'))
                        self.assertTrue(plan['config']['jobs'] and plan['config']['puppet_probe'] and plan['config']['game_thread'])
                        self.assertEqual(plan['config']['job_actions'], 'boss')
                        self.assertTrue(plan['writes_game'] and plan['soft_steps'])
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_parts_in_order_and_switches(self):
        steps = '\n'.join(json.loads(run('x', '--dry').stdout)['steps'])
        order = [steps.index(w) for w in ('load smoke race', 'pad W 26000', 'catcherat 728 252.5 159.75 8', 'catcherat_end 101',
                                          'mulereinforce 2 1330 216 150', 'mulerelease 0')]
        self.assertEqual(order, sorted(order))
        only = json.loads(run('x', '--dry', JOBS_PARTS='traps', JOBS_CATCHER='1,2,3').stdout)
        self.assertEqual(only['settings']['parts'], ['traps'])
        self.assertNotIn('smoke race', '\n'.join(only['steps']))
        self.assertIn('catcherat 1 2 3 8', '\n'.join(only['steps']))
        server = json.loads(run('x', '--dry').stdout)['steps']
        self.assertIn('openstrand-server.exe on 127.0.0.1:47909', server[0])   # the server before the launch
        self.assertTrue(server.index('puppet.job publish srv: JOB published ID') < server.index('puppet.job fetch ID race; go; after held -> running: W in legs, where after each'))
        self.assertNotIn('openstrand-server', '\n'.join(json.loads(run('x', '--dry', JOBS_PARTS='race').stdout)['steps']))
        goto = json.loads(run('x', '--dry', JOBS_MOVE='goto').stdout)
        self.assertIn('load smoke coop', '\n'.join(goto['steps']))
        for bad in (dict(JOBS_PARTS='race,nope'), dict(JOBS_BT='1,2'), dict(JOBS_MOVE='fly')):
            self.assertNotEqual(run('x', '--dry', **bad).returncode, 0, bad)


class BoardAndStory(unittest.TestCase):
    """The board part (the job board page) and the story part (a story job: a standard order, or a Boss Battle)."""
    def test_board_and_story_plan(self):
        steps = json.loads(run('x', '--dry', JOBS_PARTS='board,story').stdout)['steps']
        text = '\n'.join(steps)
        self.assertIn('openstrand-server.exe on 127.0.0.1:47909', steps[0])   # the board reads the server's list
        order = [text.index(w) for w in ('page open', 'JOB fetched ID', 'JOB story boss-octopus', 'story order-372d7 coop', 'order 226007', 'order 1000226007')]
        self.assertEqual(order, sorted(order))
        boss = '\n'.join(json.loads(run('x', '--dry', JOBS_PARTS='story', JOBS_STORY='boss-titan').stdout)['steps'])
        self.assertIn('privateroom 1', boss)
        self.assertIn('abandon', boss)
        self.assertNotIn('openstrand-server', boss)

    def test_readers(self):
        self.assertEqual(smoke.story_order('order-372d7'), 0x372d7)
        self.assertIsNone(smoke.story_order('boss-octopus'))
        self.assertIsNone(smoke.story_order('order-xyz'))
        log = 'JOB server list: ab12cd34ef56 v2 "A" tier race runs 0 likes 0\nJOB server list: cd34ef56ab12 v1 "B" tier message runs 1 likes 0\n'
        self.assertEqual(smoke.listed(log), ['ab12cd34ef56', 'cd34ef56ab12'])


class Jobs(unittest.TestCase):
    def test_axes_and_heading(self):
        self.assertEqual(smoke.presence([728, 252.5, 159.8]), [728, 159.75, 252.5])   # game (x, y, z up) -> presence (x, y up, z)
        self.assertIsNone(smoke.heading([0, 0, 0], [1, 1, 0]))
        h = smoke.heading([0, 0, 0], [3, 4, 9]); self.assertAlmostEqual(h[0], .6); self.assertAlmostEqual(h[1], .8)
        self.assertEqual(smoke.game_line([728, 252.5, 159.8]), '728 252.5 159.75')
        self.assertEqual(smoke.game_line([1330, 216, 150]), '1330 216 150')

    def test_race_job_lays_its_points_along_the_way(self):
        doc = smoke.race_job([100, 200, 50], [0.0, 1.0])
        self.assertEqual((doc['modes'], doc['team']['min'], doc['start']['at'], doc['start']['countdown']), (['race'], 1, [100, 50, 200], True))
        cps = {c['name']: c['at'] for c in doc['checkpoints']}
        self.assertEqual(cps, {'Ridge': [100, 50, 220], 'Pass': [100, 50, 240], 'End': [100, 50, 260]})
        self.assertEqual(doc['areas'][0]['circle']['at'], [100, 50, 230])
        self.assertEqual(doc['stages'][0]['objectives'][0]['reach'], ['c1', 'c2', 'c3'])
        acts = doc['triggers'][0]['do']
        self.assertEqual(acts, [dict(message='Rain on the line.'), dict(rain=dict(seconds=60))])
        self.assertEqual(smoke.race_job([0, 0, 0], [1, 0], 'coop')['modes'], ['coop'])
        json.dumps(doc)

    def test_traps_job(self):
        doc = smoke.traps_job([668, 252, 175], [728, 252.5, 159.8], [1370, 216, 150], [1330, 216, 150], 25, 20)
        self.assertEqual(doc['modes'], ['coop'])
        self.assertEqual([s['id'] for s in doc['stages']], ['s1', 's2', 's3'])
        self.assertEqual(doc['stages'][0]['objectives'][0], dict(survive=dict(seconds=25)))
        self.assertEqual(doc['checkpoints'][0]['at'], [1370, 150, 216])
        t1, t2 = doc['triggers']
        self.assertEqual((t1['when'], t2['when']), (dict(stage='s1', at='start'), dict(stage='s3', at='start')))
        self.assertEqual(t1['do'][1], dict(boss_trap=dict(boss='catcher', at=[728, 159.75, 252.5])))
        self.assertEqual(t2['do'][1], dict(mule_trap=dict(count=2, at=[1330, 150, 216])))


class Lines(unittest.TestCase):
    TEXT = ('JOB loaded local-1a2b3c4d v1 digest 00 tier weather\n'
            'JOB Smoke line loaded (race, 1 stage). Go to its start.\n'
            'JOB state loaded -> ready\nJOB countdown here (offline)\nJOB state ready -> held\nJOB state held -> running\n'
            'JOB Ridge reached.\nJOB action rain -> puppet.cargo rain 60\nJOB posted puppet.cargo rain 60\n'
            'WEATHER test: rain for 60 s\nJOB Pass reached.\nJOB state running -> finished\nJOB result finished 21400 ms\n'
            'SPAWN catcher fight started: actor id 0x4001\n')

    def test_the_mods_job_lines(self):
        # As mod/jobrunner.cpp and mod.cpp tickJobs write them.
        self.assertEqual(smoke.states(self.TEXT), ['loaded', 'ready', 'held', 'running', 'finished'])
        self.assertEqual(smoke.posted(self.TEXT), ['puppet.cargo rain 60'])
        self.assertEqual(smoke.result(self.TEXT), dict(state='finished', ms=21400, rest=''))
        self.assertEqual(smoke.result('JOB result failed 900 ms (the catcher won)\n')['rest'], '(the catcher won)')
        self.assertIsNone(smoke.result('nothing'))
        self.assertTrue(smoke.said(self.TEXT, 'Ridge reached.'))
        self.assertFalse(smoke.said(self.TEXT, 'catcher fight'))   # a SPAWN line is not a JOB line
        self.assertEqual(len(smoke.job_lines(self.TEXT)), 12)

    def test_the_server_lines(self):
        text = ('JOB published 000000000001 v1 digest 575c5df0a232e2b27298738dba7895ca\n'
                'JOB report: run start, convoy 2188295\nJOB verdict track-only place 1 likes 1\n')
        self.assertEqual(smoke.published(text), dict(id='000000000001', version=1, digest='575c5df0a232e2b27298738dba7895ca'))
        self.assertEqual(smoke.verdict(text), dict(verdict='track-only', place=1, likes=1, reason=''))
        self.assertEqual(smoke.verdict('JOB verdict refused place 0 likes 0 (the claimed time is longer)\n')['reason'], 'the claimed time is longer')
        self.assertIsNone(smoke.published('JOB server publish not asked: no server\n'))


class Arena(unittest.TestCase):
    """The arena part (titan and whale traps through the arena load, mod feature bosstraps): its plan and switches, the job
    it writes, the readers of the driver's ARENATRAP lines, the far fight, bosshit, catcherkept, mod_status, and the
    Game Over branch's menu decisions. Lines as mod.cpp tickArenaTrap, spawners.cpp and bossstate.cpp write them."""
    # A beaten titan: preload, go, the trap, the fight, hits to the floor, beaten, the release in order.
    BEAT = ('JOB Smoke arena loaded (convoy, 1 stage). Go to its start.\n'
            'JOB state idle -> loaded\n'
            'ARENATRAP titan load: ok\n'
            'ARENALOAD titan: arenaloaded: the collection is streaming\n'
            'ARENATRAP titan poll: waiting (the collection is streaming)\n'
            'ARENATRAP titan poll: ok\n'
            'ARENATRAP loaded\n'
            'JOB state loaded -> ready\nJOB state ready -> held\nJOB state held -> running\n'
            'JOB action trigger t1 boss_trap -> the arena driver: titan at 1200 295 149 (the arena load, then catcherfar), fight 1\n'
            'ARENATRAP titan spawn: ok\n'
            'SPAWN far catcher fight started: actor id 0x1c0042, 1 active record(s), the territory stays at the point until catcherfar_drop, catcher at 1201.5,294.0,149.2, 2 m from the point\n'
            'ARENATRAP fighting (fight 1)\n'
            'JOB trap boss_trap titan: its fight runs (fight 1)\n'
            'BOSSHIT actor 0x1c0042 0x7ff612340000 life 200000 -> 150000 (25 points)\n'
            'BOSSSTATE {"actors_known":true,"actors":[{"id":1835074,"kind":3,"life":{"current":150000,"full":200000}}],"porter":{"blood":{"current":980,"full":1000}}}\n'
            'BOSSHIT refused: life at floor\n'
            'BOSSSTATE {"actors_known":true,"actors":[{"id":1835074,"kind":3,"life":{"current":100,"full":200000}}]}\n'
            'JOB Titan beaten.\nJOB state running -> finished\nJOB result finished 61000 ms\n'
            'JOB cleanup of boss_trap (titan or whale, fight 1): the arena driver ends the fight and gives the arena back\n'
            'ARENATRAP titan end: ok\nARENATRAP titan dropfar: ok\n'
            'ARENATRAP titan unload: refused (catcherkeep still holds the territory: catcherfar_drop 1 first)\n'
            'ARENATRAP titan dropkept: ok\nARENATRAP titan unload: ok\nARENATRAP released (fight 1)\n'
            'SPAWN catcherkept: 0 kept\n')
    # The titan won: the run fails at the Game Over, nothing runs until the world is back, then the release without end.
    LOST = ('ARENATRAP titan spawn: ok\nSPAWN far catcher fight started: actor id 0x1c0042, 1 active record(s), the territory stays at the point until catcherfar_drop, the actor is not readable yet\n'
            'ARENATRAP fighting (fight 1)\n'
            'JOB state running -> failed\nJOB result failed 46000 ms (the titan won)\n'
            'JOB cleanup of boss_trap (titan or whale, fight 1): the arena driver ends the fight and gives the arena back\n'
            'ARENATRAP another world (fight 1): the fight was lost in a load or a Game Over\n'
            'ARENATRAP titan dropfar: ok\nARENATRAP titan dropkept: ok\nARENATRAP titan unload: ok\nARENATRAP released\n'
            'SPAWN catcherkept: 0 kept\n')

    def test_plan_parts_and_switches(self):
        default = json.loads(run('x', '--dry').stdout)
        self.assertEqual(default['settings']['parts'], ['race', 'traps', 'server', 'board', 'story'])   # unchanged: arena is asked for
        self.assertNotIn('job_arena_bosses', default['config'])
        self.assertNotIn('arena', '\n'.join(default['steps']))
        self.assertIn('arena', smoke.PARTS)
        plan = json.loads(run('x', '--dry', JOBS_PARTS='arena').stdout)
        self.assertEqual((plan['copies'], plan['slot'], plan['config']['job_arena_bosses'], plan['config']['jobs']), (1, 0, True, True))
        s, steps = plan['settings'], plan['steps']
        self.assertEqual((s['arena_boss'], s['arena_end'], s['arena_hit']), ('titan', 'beat', 25))
        text = '\n'.join(steps)
        self.assertNotIn('openstrand-server', text)
        order = [text.index(w) for w in ('arena-preload', 'load arena coop', 'ARENATRAP titan poll: ok', 'before the trap fires', 'arena-go',
                                         'arena-fight', 'bosshit 25', 'JOB Titan beaten.', 'arena-cleanup', 'end, dropfar, dropkept, unload')]
        self.assertEqual(order, sorted(order))
        self.assertIn('Game Over before beaten', text)
        both = json.loads(run('x', '--dry', JOBS_PARTS='board,arena,story').stdout)['steps']   # arena runs before story
        self.assertLess(['arena-preload' in x for x in both].index(True), ['puppet.job story' in x for x in both].index(True))
        whale = '\n'.join(json.loads(run('x', '--dry', JOBS_PARTS='arena', JOBS_ARENA_BOSS='whale').stdout)['steps'])
        self.assertIn('boss_trap whale', whale); self.assertIn('JOB Whale beaten.', whale)
        lose = '\n'.join(json.loads(run('x', '--dry', JOBS_PARTS='arena', JOBS_ARENA_LOSE='1').stdout)['steps'])
        self.assertNotIn('bosshit', lose)
        order = [lose.index(w) for w in ('arena-fight', 'arena-lost', '(the titan won)', 'arena-gameover:', 'ENTER',
                                         'arena-gameover-cleanup', 'ARENATRAP another world', 'no end')]
        self.assertEqual(order, sorted(order))
        abandon = '\n'.join(json.loads(run('x', '--dry', JOBS_PARTS='arena', JOBS_ARENA_ABANDON='1').stdout)['steps'])
        self.assertLess(abandon.index('puppet.job abandon'), abandon.index('arena-cleanup'))
        self.assertNotIn('bosshit', abandon)
        for bad in (dict(JOBS_ARENA_BOSS='higgs'), dict(JOBS_ARENA_LOSE='1', JOBS_ARENA_ABANDON='1'), dict(JOBS_ARENA_GAP='120'),
                    dict(JOBS_ARENA_METRES='600'), dict(JOBS_ARENA_HIT='0')):
            self.assertNotEqual(run('x', '--dry', JOBS_PARTS='arena', **bad).returncode, 0, bad)

    def test_places(self):
        plan = json.loads(run('x', '--dry', JOBS_PARTS='arena').stdout)['settings']
        start, area, trap = plan['arena_start'], plan['arena_area'], plan['arena_at']
        self.assertEqual(start, plan['open_at'])
        self.assertAlmostEqual(math.dist(start[:2], area[:2]), 100)
        self.assertAlmostEqual(math.dist(area[:2], trap[:2]), 45)       # the porter in the area: 40-60 m from the boss
        self.assertLess(math.dist(start[:2], trap[:2]), 500)              # preloaded from the start (job_arena_preload_metres)
        given = json.loads(run('x', '--dry', JOBS_PARTS='arena', JOBS_ARENA_AREA='1,2,3', JOBS_ARENA_AT='4,5,6').stdout)['settings']
        self.assertEqual((given['arena_area'], given['arena_at']), ([1, 2, 3], [4, 5, 6]))

    def test_arena_job(self):
        doc = smoke.arena_job([1145, 295, 149], [1245, 295, 150], [1200, 295, 148.9], 'whale', 12)
        json.dumps(doc)
        self.assertEqual((doc['modes'], doc['start']['at'], doc['start']['countdown']), (['coop'], [1145, 149, 295], True))
        self.assertEqual(len(doc['stages']), 1)
        self.assertEqual(doc['stages'][0]['objectives'], [dict(reach=['c1']), dict(defeat='t1')])   # the format's "beat the boss"
        self.assertEqual(doc['checkpoints'][0]['at'], [1245, 150, 295])
        self.assertEqual(doc['areas'][0]['circle'], dict(at=[1245, 150, 295], radius=12))
        t = doc['triggers'][0]
        self.assertEqual((t['id'], t['when']), ('t1', dict(enter='a1')))
        self.assertEqual(t['do'][1], dict(boss_trap=dict(boss='whale', at=[1200, 149, 295])))

    def test_driver_lines(self):
        steps = smoke.arena_steps(self.BEAT)
        self.assertEqual(steps[0], dict(boss='titan', step='load', result='ok', why=''))
        self.assertEqual(steps[1], dict(boss='titan', step='poll', result='waiting', why='the collection is streaming'))
        self.assertEqual([n['kind'] for n in smoke.arena_news(self.BEAT)], ['loaded', 'fighting', 'released'])
        self.assertEqual(smoke.arena_news(self.LOST)[1], dict(kind='another world', fight=1, why='the fight was lost in a load or a Game Over'))
        # The release: a refused unload tried again after dropkept is still the whole release in order.
        self.assertEqual(smoke.release_order(self.BEAT, 'titan'), ['end', 'dropfar', 'dropkept', 'unload'])
        self.assertTrue(smoke.release_ok(self.BEAT, 'titan'))
        self.assertFalse(smoke.release_ok(self.BEAT, 'whale'))
        self.assertFalse(smoke.release_ok(self.BEAT.replace('ARENATRAP titan dropkept: ok\n', ''), 'titan'))   # skipped
        swapped = self.BEAT.replace('ARENATRAP titan dropkept: ok\nARENATRAP titan unload: ok\n', 'ARENATRAP titan unload: ok\nARENATRAP titan dropkept: ok\n')
        self.assertFalse(smoke.release_ok(swapped, 'titan'))   # the order mutant
        self.assertTrue(smoke.release_ok(self.LOST, 'titan', end=False))
        self.assertFalse(smoke.release_ok(self.LOST, 'titan'))   # no end after a Game Over
        # Preloaded before the trap: poll ok and loaded come before the trap's line.
        self.assertLess(smoke.first_index(self.BEAT, r'^ARENATRAP titan poll: ok'), smoke.first_index(self.BEAT, r'^JOB action .*-> the arena driver'))
        self.assertIsNone(smoke.first_index(self.BEAT, r'^ARENATRAP whale'))

    def test_game_over_window(self):
        between = lambda t: smoke.steps_between(t, r'^JOB result failed', r'^ARENATRAP another world')
        self.assertEqual(between(self.LOST), [])
        bad = self.LOST.replace('ARENATRAP another world', 'ARENATRAP titan end: refused (world/room unavailable or loading)\nARENATRAP another world')
        self.assertEqual([x['step'] for x in between(bad)], ['end'])   # a step during the Game Over: the loading mutant
        self.assertIsNone(between('ARENATRAP another world\n'))
        self.assertEqual(len(between('JOB result failed 1 ms (the titan won)\nARENATRAP titan end: ok\n')), 1)   # never came back

    def test_far_fight_bosshit_and_kept(self):
        far = smoke.far_started(self.BEAT)
        self.assertEqual((far['actor'], far['active'], far['at'], far['metres']), (0x1c0042, 1, [1201.5, 294.0, 149.2], 2))
        unread = smoke.far_started(self.LOST)
        self.assertEqual((unread['actor'], unread['at'], unread['metres']), (0x1c0042, None, None))
        self.assertIsNone(smoke.far_started('SPAWN catcherfar refused: x\n'))
        first = smoke.hit_receipt(self.BEAT.split('BOSSHIT refused')[0], 0x1c0042)
        self.assertEqual((first['mod_life'], first['landed'], first['at_floor'], first['refused']), ([200000, 150000], True, False, None))
        self.assertEqual(first['life'], [150000, 200000, 75.0])
        floor = smoke.hit_receipt('BOSSHIT refused: life at floor\n' + self.BEAT.split('BOSSHIT refused: life at floor\n')[1], 0x1c0042)
        self.assertEqual((floor['landed'], floor['at_floor'], floor['life'][2]), (False, True, 0.05))
        gate = smoke.hit_receipt('BOSSSTATE refused: no settled loaded world\n')
        self.assertEqual((gate['refused'], gate['answered'], gate['life']), ('no settled loaded world', True, None))
        self.assertFalse(smoke.hit_receipt('')['answered'])
        self.assertEqual(smoke.kept(self.BEAT), dict(kept=0, borrowed=False))
        self.assertEqual(smoke.kept("SPAWN catcherkept: 1 kept, a far fight's territory 0x1 is at 1.0,2.0,3.0 (listed by catcherfar)\n"), dict(kept=1, borrowed=True))
        self.assertIsNone(smoke.kept(''))
        self.assertTrue(smoke.said(self.BEAT, 'Titan beaten.'))
        self.assertEqual(smoke.result(self.LOST), dict(state='failed', ms=46000, rest='(the titan won)'))

    def test_status_and_lines(self):
        st = dict(arena_trap=dict(phase='fighting', boss='titan', mine=True, serial=1, releasing='', why='', loads=1, spawns=1, releases=0, worlds=0),
                  job=dict(state='running', stage=0, arena_fight=1, arena_preload='', fired=['t1'], refused=[]))
        brief = smoke.arena_status(st)
        self.assertEqual((brief['phase'], brief['arena_fight'], brief['job_state'], brief['fired']), ('fighting', 1, 'running', ['t1']))
        self.assertIn('error', smoke.arena_status(dict(error='timed out')))
        self.assertIn('error', smoke.arena_status(None))
        text = ''.join(f'JOB line {i}\nPRESENCE x\nSPAWN s {i}\n' for i in range(60)) + self.BEAT
        kept = smoke.arena_lines(text)
        self.assertEqual(len(kept), 80)
        self.assertEqual(kept[-1], 'SPAWN catcherkept: 0 kept')
        self.assertFalse(any(l.startswith('PRESENCE') for l in kept))
        self.assertTrue(any(l.startswith('BOSSHIT') for l in kept) and any(l.startswith('ARENALOAD') for l in kept))

    def test_game_over_menu(self):
        act = smoke.gameover_action
        self.assertEqual(act('UI state: gameplay flags=InGame'), 'done')
        self.assertEqual(act('UI state: menu page=ui_game_over_menu_view flags=GameOver'), ['tap ENTER', 'wait 3000'])   # the first option
        self.assertEqual(act('UI state: gameplay flags=InGame,GameOver', 1), ['tap DOWN', 'wait 700', 'tap ENTER', 'wait 3000'])
        self.assertEqual(act('UI state: menu page=6 ui_common_dialogue'), ['tap ENTER', 'wait 2000'])   # a confirm
        self.assertEqual(act('UI state: loading flags=Loading'), [smoke.RESUME, 'wait 1000'])
        self.assertIsNone(act('UI state: loading (mod not ticking)'))   # a long load: wait
        self.assertEqual(act('UI state: cutscene flags=Cutscene'), [smoke.SKIP, 'wait 1500'])
        self.assertEqual(act('UI state: cutscene flags=Cutscene', 0, 1), [smoke.SKIP_HELD, 'wait 1500'])   # a click, then a held press
        # the Skip click opened the cutscene's Pause dialog (Continue, Skip): RIGHT to Skip, ENTER; never the corner again.
        paused = 'UI state: paused flags=Cutscene+SystemPause page=2:ui_demo_pause_menu_view phase=2 layers=6/0 world=1 item=unknown'
        self.assertEqual(act(paused), ['tap RIGHT', 'wait 600', 'tap ENTER', 'wait 1500'])
        self.assertEqual(act(paused, 2, 3), ['tap RIGHT', 'wait 600', 'tap ENTER', 'wait 1500'])
        self.assertIsNone(act(''))
        for state in ('UI state: gameplay flags=PrivateRoom', 'UI state: gameplay flags=BossBattle', 'UI state: gameplay flags=Cutscene'):
            self.assertNotEqual(act(state), 'done', state)

    def test_settled_world(self):
        play, cut = 'UI state: gameplay flags=-', 'UI state: cutscene flags=Cutscene'
        self.assertTrue(smoke.settled_since([(0, play), (5, play), (10, play)], 10))
        self.assertFalse(smoke.settled_since([(0, play), (5, play), (9, play)], 10))
        self.assertFalse(smoke.settled_since([(0, play), (5, cut), (12, play)], 10))   # the cutscene breaks it
        self.assertTrue(smoke.settled_since([(0, cut), (2, play), (12, play)], 10))
        self.assertFalse(smoke.settled_since([(0, 'UI state: gameplay flags=GameOver'), (20, 'UI state: gameplay flags=GameOver')], 10))
        self.assertFalse(smoke.settled_since([], 10))

    def test_lose_near_the_boss(self):
        plan = json.loads(run('x', '--dry', JOBS_PARTS='arena', JOBS_ARENA_LOSE='1').stdout)
        self.assertEqual((plan['settings']['arena_near_m'], plan['settings']['arena_settle_s']), (35, 10))
        text = '\n'.join(plan['steps'])
        order = [text.index(w) for w in ('arena-fight', 'goto 35 m from the boss', 'arena-lost', 'the world settled (10 s')]
        self.assertEqual(order, sorted(order))
        self.assertNotIn('m from the boss (the trap', '\n'.join(json.loads(run('x', '--dry', JOBS_PARTS='arena').stdout)['steps']))   # beat: not moved
        stay = json.loads(run('x', '--dry', JOBS_PARTS='arena', JOBS_ARENA_LOSE='1', JOBS_ARENA_NEAR_M='0').stdout)
        self.assertNotIn('m from the boss (the trap', '\n'.join(stay['steps']))
        self.assertEqual(json.loads(run('x', '--dry', JOBS_PARTS='arena', JOBS_ARENA_NEAR_M='30').stdout)['settings']['arena_near_m'], 30)
        for bad in ('3', '500'):
            self.assertNotEqual(run('x', '--dry', JOBS_PARTS='arena', JOBS_ARENA_LOSE='1', JOBS_ARENA_NEAR_M=bad).returncode, 0, bad)
        # The default layout: the trap 45 m short of the area; the porter goes to 35 m from it, on the area's side.
        s = plan['settings']; at = smoke.near_place(s['arena_at'], s['arena_area'], 35)
        self.assertAlmostEqual(math.dist(at[:2], s['arena_at'][:2]), 35, places=0)
        self.assertLess(math.dist(at[:2], s['arena_area'][:2]), math.dist(at[:2], s['arena_start'][:2]))
        boss = [1210.0, 300.0, 150.0]; at = smoke.near_place(boss, [1245, 295, 165], 40)
        self.assertAlmostEqual(math.dist(at[:2], boss[:2]), 40, places=0)
        self.assertTrue(150 <= at[2] <= 165)
        self.assertEqual(smoke.near_place([1, 2, 3], [1, 2, 3], 35), [1, 2, 3])

    def test_live_source(self):
        source = SMOKE.read_text()
        live = source[source.index('    def arena():'):]
        # The hits come at once after the spawn, before the status read and the pictures (the boss kills in about 45 s).
        self.assertLess(live.index("if far and s['arena_end'] == 'beat': hit()"), live.index('st = status()', live.index("ds('cmd', 'puppet.ride', 'goto', *(f'{v:g}' for v in s['arena_area']))")))
        # The preload is judged before go; the Game Over branch reads the window between the failed result and another world.
        self.assertLess(live.index("step('arena-preload'"), live.index("command('puppet.job', 'go'"))
        self.assertIn("steps_between(text, r'^JOB result failed', r'^ARENATRAP another world')", live)
        self.assertIn("A['lines'] = arena_lines(log()[part:])", live)
        self.assertIn("command('puppet.job', 'unload', wait=3)", live[live.index('finally:'):])
        self.assertIn("'arena'", source[source.index("for name in ('smoke'"):].split('\n')[0])   # the job file removed at the end
        self.assertIn("c.update(config(s))", source)
        # LOSE: the porter goes near the boss after the spawn (before the lost result is awaited); the cleanup checks wait
        # for the settled world after the Game Over; the menu loop counts its skips (click, then held).
        near = live.index("near_place(far['at'] or trap, s['arena_area'], s['arena_near_m'])")
        self.assertLess(live.index("far = far_started(log()[mark:])"), near)
        self.assertLess(near, live.index("game_over_branch(mark)\n        except"))
        branch = live[live.index('def game_over_branch(mark):'):live.index('        try:')]
        self.assertLess(branch.index("gameover_action(now, s['arena_gameover_downs'], skips)"), branch.index('settled_since(reads'))
        self.assertLess(branch.index('settled_since(reads'), branch.index("kept(command('puppet.cargo', 'catcherkept'"))
        self.assertIn('ok_world_settled=settled', branch)


class Spawn(unittest.TestCase):
    """The spawn part (mod feature spawnreg: the job action `spawn`, format 2): its plan and switches, the jobs it writes,
    the readers of the posted lines and of `spawned` (spawnreg.cpp census), and the live code's checks. Lines as
    jobrunner.cpp (JOB action, cleanup), mod.cpp (JOB posted, runSpawnLine) and spawnreg.cpp (census) write them."""
    # Stage 1 of the default: three soldiers placed, the stage ends at its checkpoint, the group given back.
    STAGE = ('JOB state held -> running\n'
             'JOB posted puppet.cargo spawn soldier 3 1225 335 160.5 roam spread 6 tag 4\n'
             'JOB Stage 1: 3 soldier.\n'
             'JOB action spawn -> puppet.cargo spawn soldier 3 1225 335 160.5 roam spread 6 tag 4\n'
             'SPAWNREG queued group 7: 3 soldier (roam, owner tag:4); `spawned` reads its progress, `despawn 7` gives it back\n'
             'JOB trap spawn ran\n'
             'SPAWNREG soldier: load loading pool 3, 3 wanted\n'
             'SPAWNREG 7 soldier x3 placing at 1225.0 335.0 160.5 (roam, spread 6) owner tag:4: the unit is streaming\n'
             'SPAWNREG soldier: load ready pool 3, 3 wanted\n'
             'SPAWNREG 7 soldier x3 alive 3/3 alive at 1225.0 335.0 160.5 (roam, spread 6) owner tag:4\n'
             'SPAWNREG 3 titan x1 gone at 1.0 2.0 3.0 (hold, spread 30) owner lab: released\n')
    END = ('JOB posted puppet.cargo despawn tag 4\n'
           'JOB Spawn 1 reached.\nJOB Stage 2/3.\n'
           'JOB action cleanup of spawn -> puppet.cargo despawn tag 4\n'
           'SPAWNREG 1 group(s) of tag 4 to release\n'
           'SPAWNREG soldier: load none pool 3, 0 wanted\n'
           'SPAWNREG 7 soldier x3 gone at 1225.0 335.0 160.5 (roam, spread 6) owner tag:4: released\n')

    def test_plan_and_switches(self):
        default = json.loads(run('x', '--dry').stdout)
        self.assertNotIn('spawn', default['settings']['parts'])   # only when asked, until it passed live
        self.assertIn('spawn', smoke.PARTS)
        plan = json.loads(run('x', '--dry', JOBS_PARTS='spawn').stdout)
        s, steps = plan['settings'], plan['steps']
        self.assertEqual(s['parts'], ['spawn'])
        self.assertTrue(plan['config']['job_arena_bosses'])   # titan and quad: the boss tier's arena gate
        self.assertIn('openstrand-server.exe on 127.0.0.1:47909', steps[0])   # submitted through the server
        self.assertEqual([[g['kind'] for g in st] for st in s['spawn_stages']], [['soldier'], ['titan', 'quad'], ['soldier_ww2']])
        self.assertEqual(s['spawn_stages'][1][0], dict(kind='titan', count=2, behaviour='hold'))
        self.assertEqual((s['spawn_end'], s['spawn_start'], s['spawn_step'], s['spawn_side'], s['spawn_format1']), ('finish', s['open_at'], 80, 40, True))
        text = '\n'.join(steps)
        order = [text.index(w) for w in ('godmode on', 'spawn-place1..N', 'spawn-format1', 'spawnold', 'Format 1 still runs.', 'spawn-format-gate',
                                         'a spawn action needs format 2', 'spawn-load', 'format 2, traps [spawn], tier boss', 'spawn-go',
                                         'spawn-stage1-alive', 'spawn soldier 3 1225 335 165 roam', 'spawn-stage1-despawn', 'JOB Stage 2/3.',
                                         'despawn tag K', 'spawn-stage2-alive', 'spawn titan 2 1305 335 165 hold', 'spawn quad 1 1305 335 165 roam',
                                         'spawn-stage3-alive', 'spawn soldier_ww2 2 1385 335 165 roam', 'spawn-stage3-despawn', 'c3 1385 295 165: JOB result finished',
                                         'spawn-empty', 'despawn all')]
        self.assertEqual(order, sorted(order))
        abandon = '\n'.join(json.loads(run('x', '--dry', JOBS_PARTS='spawn', JOBS_SPAWN_END='abandon').stdout)['steps'])
        last = abandon[abandon.index('spawn-stage3-despawn'):]
        self.assertIn('puppet.job abandon', last); self.assertIn('cleanup of spawn (stopped by the player)', last)
        self.assertNotIn('goto checkpoint c3', abandon)
        self.assertNotIn('spawnold', '\n'.join(json.loads(run('x', '--dry', JOBS_PARTS='spawn', JOBS_SPAWN_FORMAT1='0').stdout)['steps']))
        soldiers = json.loads(run('x', '--dry', JOBS_PARTS='spawn', JOBS_SPAWN_STAGES='soldier 2; soldier_vn 1').stdout)
        self.assertNotIn('job_arena_bosses', soldiers['config'])   # no boss kind: the arena gate stays off
        self.assertIn('tier enemies', '\n'.join(soldiers['steps']))
        both = json.loads(run('x', '--dry', JOBS_PARTS='board,spawn,arena,story').stdout)['steps']   # after board, before arena and story
        at = lambda w: [w in x for x in both].index(True)
        self.assertLess(at('page open'), at('spawn-load')); self.assertLess(at('spawn-empty'), at('arena-preload')); self.assertLess(at('arena-preload'), at('puppet.job story'))
        for bad in (dict(JOBS_SPAWN_END='fail'), dict(JOBS_SPAWN_STAGES='hands 1'), dict(JOBS_SPAWN_STAGES='gazer 1 hold'), dict(JOBS_SPAWN_STAGES='soldier 65'),
                    dict(JOBS_SPAWN_STAGES='soldier'), dict(JOBS_SPAWN_STAGES='cliff 1'), dict(JOBS_SPAWN_STAGES=';'.join(['soldier 1'] * 9)),
                    dict(JOBS_SPAWN_STEP='10'), dict(JOBS_SPAWN_SIDE='300'), dict(JOBS_SPAWN_WAIT_S='5')):
            self.assertNotEqual(run('x', '--dry', JOBS_PARTS='spawn', **bad).returncode, 0, bad)

    def test_kinds_follow_the_mods_table(self):
        # spawnkinds.h: titan and whale take all three (a held whale is anchored within 80 m); hands and cliff* are not offered here.
        self.assertEqual(smoke.SPAWN_KINDS['titan'][0], ('hold', 'roam', 'toward'))
        self.assertEqual(smoke.SPAWN_KINDS['whale'][0], ('hold', 'roam', 'toward'))
        for refused in ('hands', 'cliff', 'cliff_ww2', 'cliff_vn'): self.assertNotIn(refused, smoke.SPAWN_KINDS)
        self.assertTrue(smoke.spawn_boss([[dict(kind='quad', count=1, behaviour='roam')]]))
        self.assertFalse(smoke.spawn_boss([[dict(kind='soldier', count=1, behaviour='roam')]]))
        mod = Path(__file__).resolve().parents[3] / 'mod/spawnkinds.h'
        if mod.is_file():   # the mod's table, when the checkout is here: every kind and behaviour the kit offers runs there
            import re
            rows = {m.group(1): (m.group(2), m.group(3), m.group(4)) for m in re.finditer(r'\{"(\w+)",\s*Family::\w+,\s*Loader::\w+,\s*\w+,\s*([\w|]+),\s*[\d.]+,\s*(true|false),\s*"([^"]*)"', mod.read_text())}   # limits may be IdRange, rows may wrap
            self.assertGreaterEqual(len(rows), 20)   # the table was read
            for kind, (behaviours, boss) in smoke.SPAWN_KINDS.items():
                self.assertIn(kind, rows); allowed, is_boss, refused = rows[kind]
                self.assertEqual(refused, '', kind); self.assertEqual(is_boss == 'true', boss, kind)
                names = {'Hold': 'hold', 'Roam': 'roam', 'Toward': 'toward'}
                want = set(names.values()) if allowed == 'AnyBehaviour' else {names[b] for b in allowed.split('|')}
                self.assertEqual(set(behaviours), want, kind)

    def test_places_and_jobs(self):
        cps, places = smoke.spawn_places([1145, 295, 165], 3, 80, 40)
        self.assertEqual(cps, [[1225, 295, 165], [1305, 295, 165], [1385, 295, 165]])
        self.assertEqual(places[1], [1305, 335, 165])
        stages = smoke.spawn_stages(smoke.DEFAULT_SPAWN_STAGES)
        doc = smoke.spawn_job([1145, 295, 165], cps, places, stages)
        json.dumps(doc)
        self.assertEqual((doc['format'], doc['modes'], doc['start']['at'], doc['start']['countdown']), (2, ['coop'], [1145, 165, 295], True))
        self.assertEqual([c['at'] for c in doc['checkpoints']], [[1225, 165, 295], [1305, 165, 295], [1385, 165, 295]])
        self.assertEqual([st['objectives'] for st in doc['stages']], [[dict(reach=['c1'])], [dict(reach=['c2'])], [dict(reach=['c3'])]])
        t2 = doc['triggers'][1]
        self.assertEqual(t2['when'], dict(stage='s2', at='start'))
        self.assertEqual(t2['do'][1:], [dict(spawn=dict(kind='titan', count=2, at=[1305, 165, 335], behaviour='hold')),
                                         dict(spawn=dict(kind='quad', count=1, at=[1305, 165, 335], behaviour='roam'))])
        self.assertEqual(t2['do'][0], dict(message='Stage 2: 2 titan, 1 quad.'))
        self.assertEqual(smoke.spawn_job([0, 0, 0], cps, places, stages, fmt=1)['format'], 1)   # the format gate's document
        old = smoke.format1_job([1145, 295, 165])
        self.assertEqual((old['format'], old['checkpoints'][0]['at']), (1, [1170, 165, 295]))
        self.assertNotIn('spawn', json.dumps(old))
        self.assertEqual(old['triggers'][0]['do'], [dict(message=smoke.FORMAT1_MESSAGE)])

    def test_lines_and_census(self):
        text = self.STAGE + self.END
        posts = smoke.spawn_posts(text)
        self.assertEqual(posts, [dict(kind='soldier', count=3, at=[1225, 335, 160.5], behaviour='roam', spread=6, tag=4)])
        self.assertTrue(smoke.matches(posts, [dict(kind='soldier', count=3, behaviour='roam')]))
        self.assertFalse(smoke.matches(posts, [dict(kind='soldier', count=2, behaviour='roam')]))
        self.assertEqual(smoke.despawn_posts(text), [4]); self.assertEqual(smoke.despawn_posts(self.STAGE), [])
        self.assertEqual(smoke.released_tags(text), {4: 1})
        groups = smoke.spawned_groups(self.STAGE)
        self.assertEqual(sorted(groups), [3, 7])
        g = groups[7]   # the last row of a key wins: alive, not placing
        self.assertEqual((g['kind'], g['count'], g['state'], g['alive'], g['members'], g['owner'], g['tag'], g['why']), ('soldier', 3, 'alive', 3, 3, 'tag:4', 4, ''))
        self.assertEqual((groups[3]['tag'], groups[3]['owner'], groups[3]['why']), (None, 'lab', 'released'))
        self.assertEqual(smoke.of_tags(groups, [4, 9]), [g, None])
        self.assertTrue(smoke.settled([g])); self.assertFalse(smoke.settled([g, None])); self.assertFalse(smoke.settled([]))
        self.assertFalse(smoke.settled(smoke.of_tags(smoke.spawned_groups(self.STAGE.split('SPAWNREG soldier: load ready')[0]), [4])))   # still placing
        self.assertEqual(smoke.spawned_loads(self.STAGE), [dict(kind='soldier', state='ready', stale=False, pool=3, wanted=3)])
        gone = smoke.spawned_groups(text)[7]
        self.assertEqual((gone['state'], gone['alive'], gone['why']), ('gone', 0, 'released'))
        self.assertEqual(smoke.spawned_loads("SPAWNREG titan: load loading (the old world's) pool 2, 0 wanted\n")[0]['stale'], True)
        self.assertEqual(smoke.spawned_groups('SPAWNREG nothing placed\n'), {})
        refused = smoke.spawned_groups('SPAWNREG 9 quad x1 refused at 1.0 2.0 3.0 (roam, spread 20) owner tag:12: the quad unit was not loaded: no arena\n')[9]
        self.assertEqual((refused['state'], refused['tag'], refused['why']), ('refused', 12, 'the quad unit was not loaded: no arena'))
        kept = smoke.spawnreg_lines(''.join(f'PRESENCE {i}\n' for i in range(5)) + text)
        self.assertTrue(kept[0].startswith('JOB state') and kept[-1].startswith('SPAWNREG 7 soldier x3 gone'))

    def test_live_source(self):
        source = SMOKE.read_text()
        live = source[source.index('    def spawn_part():'):source.index("    M = MODDIR / 'mod.json'")]
        # Through the server (publish, the server's copy, fetch) like the server part; one publish a minute: once more.
        self.assertIn("command('puppet.job', 'publish', name, wait=10, until_text='JOB published')", live)
        self.assertIn("command('puppet.job', 'fetch', pub['id'], 'coop'", live)
        self.assertIn('last_pub[0] + 62', live)
        self.assertIn("for p in SERVER_PARTS", source[source.index('def live(tag):'):])
        # Godmode before anything spawns; the format-1 regression and the gate before the spawn job; the stage's
        # groups judged alive before the porter moves; the despawn awaited after; nothing held at the end.
        order = [live.index(w) for w in ("god('on')", "load('spawnold', doc)", "load', 'spawnbad', 'coop'", "load('spawn', spawn_job(", "mark0 = len(log()); ds('cmd', 'puppet.job', 'go')",
                                         'rows, loads = wait_settled(tags)', "step(f'{name}-alive'", "command('puppet.job', 'abandon'",
                                         "ds('cmd', 'puppet.ride', 'goto', *(f'{v:g}' for v in cps[i]))", 'gone = wait_gone(tags)',
                                         "step(f'{name}-despawn'", "step('spawn-empty'", "command('puppet.cargo', 'despawn', 'all'", "god('off')")]
        self.assertEqual(order, sorted(order))
        self.assertIn('ok_not_early=not early', live)
        self.assertIn("ok_cleanup_line=all(f'JOB action cleanup of spawn{why} -> puppet.cargo despawn tag {t}' in text for t in tags)", live)
        self.assertIn("ok_nothing_held=not held", live)
        self.assertIn("'spawn', 'spawnold', 'spawnbad'", source[source.index("for name in ('smoke'"):])   # the job files removed at the end
        self.assertLess(source.index("        if 'spawn' in s['parts']:\n            spawn_part()"), source.index("        if 'arena' in s['parts']:\n            arena()"))


class Registration(unittest.TestCase):
    def test_source_shape(self):
        source = SMOKE.read_text()
        self.assertNotIn("'1', tag", source)   # s0 only
        self.assertIn("ds('shot', f'{count[0]:02d}-{name}')", source)   # pictures carry the run tag
        # ds.py pad only writes the script; the smoke waits for the mod's "PAD script finished" before it reads where
        # the porter is, and puts him at the job's start before every `go` (the server job's countdown saw him 10 m off).
        self.assertIn("'PAD script finished' in log()[mark:]", source)
        # one short leg from standing gave a heading the walk did not follow: two legs, the second's line.
        self.assertIn('direction = heading(mid, end)', source)
        self.assertEqual(source.count('direction, here, legs = probe(here)'), 2)
        # the second probe leg did not move him (a wall 2.6 m ahead of the spawn) and the run's walk neither: both
        # parts start on open ground, a blocked probe turns the camera and tries again, and the run walks in legs only
        # once its state is running, each leg's place recorded.
        self.assertIn("goto('server-open', s['open_at']", source)
        self.assertIn("goto('race-open', s['open_at']", source)
        self.assertIn("'mouse 1500 0 600'", source)
        self.assertLess(source.index("'-> running' in log()[mark:], 12"), source.index("walk_line(here, direction, s['walk_ms']) if running"))
        self.assertNotIn("ds('pad', f\"key W {s[", source)
        for part in ('race', 'server'):
            self.assertLess(source.index(f"at_start(here, '{part}')"), source.index("'go'", source.index(f"at_start(here, '{part}')")))


if __name__ == '__main__':
    unittest.main()
