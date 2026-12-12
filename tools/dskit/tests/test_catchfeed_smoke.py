"""Offline coverage of the A6 catcher-feed acceptance smoke: the plan and switches, the CATCHFEED line readers, and a
fake one-copy run whose game answers spawn/defeat/gone/annihilate; mutants remove the hook, the spawn, the defeat and
the annihilation, and the smoke must fail or record the exact skip."""
import json
import os
import re
import subprocess
import sys
import unittest
from pathlib import Path
from unittest import mock

import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)
KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import bsmoke_fake  # noqa: E402
import catchfeed_smoke as smoke  # noqa: E402
import storyplay  # noqa: E402

SMOKE = KIT / 'catchfeed_smoke.py'
DSKIT = KIT / 'dskit'


def offline_env():
    return {k: v for k, v in os.environ.items()
            if not k.startswith(('COOP_', 'DS_', 'CATCHFEED_')) and k not in ('W', 'T', 'EV')}


def dry(*args, **extra):
    env = offline_env(); env.update(extra)
    out = subprocess.run([sys.executable, '-B', str(SMOKE), 'example', '--dry', *args],
                         env=env, cwd=str(KIT.parent), capture_output=True, text=True, timeout=60)
    return out.returncode, (json.loads(out.stdout) if out.returncode == 0 else out.stderr)


class Plan(unittest.TestCase):
    def test_plan_is_game_free_and_names_the_proof(self):
        code, plan = dry()
        self.assertEqual(code, 0, plan)
        self.assertEqual(plan['feature'], 'catchfeed')
        self.assertEqual((plan['copies'], plan['cold'], plan['baseline']), (1, True, 'ep3-28h'))
        self.assertEqual(plan['stages'], ['hook', 'spawn', 'defeat', 'annihilate'])
        self.assertEqual(plan['slots'], {'probe': 0})
        self.assertFalse(plan['live_verified'])
        for name in ('hook_in', 'spawn_edge', 'defeat_edge', 'annihilate_edge', 'alive', 'no_refusal'):
            self.assertIn(repr(name), plan['assertions'])
        self.assertTrue(any('never been seen live' in note for note in plan['notes']))
        self.assertTrue(any('hook' in skip for skip in plan['skips']))

    def test_switches_and_refusals(self):
        code, plan = dry(CATCHFEED_THROWS='5', CATCHFEED_EDGE_WAIT_S='10', CATCHFEED_KILL='0')
        self.assertEqual(code, 0, plan)
        self.assertEqual((plan['settings']['throws'], plan['settings']['edge_wait_s'], plan['settings']['kill']),
                         (5, 10.0, False))
        self.assertEqual(dry(CATCHFEED_SAVE='story-25-order15-done')[1]['baseline'], 'story-25-order15-done')
        for bad in (dict(CATCHFEED_THROWS='0'), dict(CATCHFEED_THROWS='x'), dict(CATCHFEED_HOOK_WAIT_S='1'),
                    dict(CATCHFEED_EDGE_WAIT_S='0')):
            with self.subTest(bad=bad):
                self.assertNotEqual(dry(**bad)[0], 0)


class Parsers(unittest.TestCase):
    TEXT = ('CATCHFEED hook in on the catcher notify (capture only: it queues the event and calls on)\n'
            'CATCHFEED spawn id 0x1e type 1 (notify)\n'
            'CATCHFEED defeat id 0x1e type 1 (notify)\n'
            'CATCHFEED gone id 0x1e type 1 (notify, after a defeat)\n'
            'CATCHFEED annihilate id 0x1f type 1 (notify)\n'
            'CATCHFEED counters: 5 notifies, 0 other hashes (last 0x0), 0 duplicates, 0 ignored (no record), 0 late, '
            '0 over the track limit, 0 lost from the ring\n')

    def test_hook_and_edges(self):
        self.assertEqual(smoke.hook_state('CATCHFEED hook in on the catcher notify\n'), ('in', 'hook in on the catcher notify'))
        self.assertEqual(smoke.hook_state('CATCHFEED the notify hook is unavailable: pinned bytes differ\n')[0], 'off')
        self.assertEqual(smoke.hook_state('nothing')[0], None)
        edges = smoke.parse_edges(self.TEXT)
        self.assertEqual([e['kind'] for e in edges], ['spawn', 'defeat', 'gone', 'annihilate'])
        self.assertEqual((edges[0]['id'], edges[0]['source'], edges[0]['type']), ('0x1e', 'notify', 1))
        self.assertEqual(smoke.edge_of(self.TEXT, 'defeat')['kind'], 'defeat')
        self.assertIsNone(smoke.edge_of('nothing', 'defeat'))

    def test_counters(self):
        self.assertEqual(smoke.counters(self.TEXT), dict(notifies=5, others=0, duplicates=0, ignored=0, late=0, overflow=0))
        self.assertIsNone(smoke.counters('nothing'))


class Kill:
    """The fake of storyplay.catcher: a clean fight or a recipe that never ends the catcher."""
    def __init__(self, world, ok=True):
        self.world, self.ok = world, ok

    def __call__(self, tag, slot, throws, come=None, ring=None):
        come(dict(dist='30.6', actor_place='693.86,268.02,156.54'))   # out of range: the smoke goes to it
        self.world.log(slot, 'BTPROBE row=end bts=0 all=1 unplaced=0 near_m=150 porter=1,2,3')
        if self.ok:
            self.world.log(slot, 'CATCHFEED defeat id 0x1e type 1 (notify)')
            self.world.log(slot, 'CATCHFEED gone id 0x1e type 1 (notify, after a defeat)')
            return dict(ok=True, throws=3, life=0, dist=5.0, why='catcher life 0')
        return dict(ok=False, throws=throws, life=80, dist=9.0, why='throw limit reached')


def world(*, hook=True, spawn=True, annihilate=True, kill=True, area=True):
    w = bsmoke_fake.World()
    spawns = dict(n=0, rain=False, area=area)
    w.spawns = spawns

    def goto(w, slot, args):
        spawns.setdefault('went', []).append(list(args[3:6]))
        w.log(slot, 'RIDE goto done')
        return ''

    def rain(w, slot, args):
        spawns['rain'] = True
        return ''

    def launch(w, slot, args):
        w.log(slot, 'CATCHFEED hook in on the catcher notify (capture only: it queues the event and calls on)'
              if hook else 'CATCHFEED the notify hook is unavailable: pinned bytes differ; the fight records alone give spawns '
                            'and ends')
        return ''

    def wait(w, slot, args):
        w.log(slot, 'UI state: gameplay flags=AllowPathRecord page=unknown world=1 item=unknown')   # the loading screen is gone
        return 'AUTO in game'

    def catcher(w, slot, args):
        if args[3] == '0':
            spawns['n'] += 1
            if spawn and spawns['rain']:   # the game's catcher comes only in an active BT area
                w.log(slot, f'CATCHFEED spawn id 0x{0x1e + spawns["n"]:x} type 1 (notify)')
        elif args[3] == '4' and annihilate:
            w.log(slot, 'CATCHFEED annihilate id 0x1f type 1 (notify)')
        return ''

    w.on_ds(r'^launch$', launch)
    w.on_ds(r'^wait AUTO in game', wait)
    w.on_ds(r'cmd puppet\.cargo catcher ', catcher)
    w.on_ds(r'cmd puppet\.ride goto ', goto)
    w.on_ds(r'cmd puppet\.cargo rain ', rain)
    return w


def run(world_, kill=True):
    def bt(runtime, slot):
        return f"active areas {int(world_.spawns['rain'] and world_.spawns['area'])}\n"
    with mock.patch.object(storyplay, 'catcher', Kill(world_, kill)), mock.patch.object(storyplay, 'bt_text', bt, create=True):
        return bsmoke_fake.run_smoke('catchfeed', world_)


class Scenario(unittest.TestCase):
    def test_the_real_edges_pass(self):
        w = world()
        report, code = run(w, kill=True)
        self.assertEqual(code, 0, report.get('error') or {k: v for k, v in report.items() if v is False})
        self.assertTrue(report['pass'])
        for name in ('hook_in', 'spawn_edge', 'defeat_edge', 'gone_after_defeat', 'annihilate_edge', 'no_refusal',
                     'alive'):
            self.assertIs(report.get(name), True, name)
        self.assertEqual(report['kill']['why'], 'catcher life 0')
        self.assertEqual(w.spawns['went'][-1], ['693.86', '264.02', '157.54'])   # beside the catcher

    def test_an_unavailable_hook_is_a_skip(self):
        report, code = run(world(hook=False), kill=True)
        self.assertEqual(code, 0, report.get('error'))
        self.assertEqual(report['outcome'], 'skipped')
        self.assertEqual(report['skipped']['kind'], 'catchfeed_hook_unavailable')

    def test_a_missing_defeat_edge_is_a_skip_not_a_pass(self):
        report, code = run(world(), kill=False)
        self.assertEqual(code, 0, report.get('error'))
        self.assertEqual(report['optional']['defeat_edge']['result'], 'skipped')
        self.assertNotIn('defeat_edge', report)

    def test_a_missing_annihilation_is_a_skip(self):
        report, code = run(world(annihilate=False), kill=True)
        self.assertEqual(code, 0, report.get('error'))
        self.assertEqual(report['optional']['annihilate_edge']['result'], 'skipped')

    def test_a_missing_spawn_fails(self):
        report, code = run(world(spawn=False), kill=True)
        self.assertEqual(code, 1, report.get('error'))
        self.assertIs(report.get('spawn_edge'), False)

    def test_no_active_bt_area_stops_before_the_catcher(self):
        report, code = run(world(area=False), kill=True)
        self.assertEqual(code, 1)
        self.assertIs(report.get('bt_area_active'), False)
        self.assertNotIn('spawn_edge', report)

    def test_registration(self):
        text = DSKIT.read_text()
        self.assertIn('[catchfeed]="catchfeed_smoke.py 9cf"', text)
        self.assertIn('catchfeed', re.search(r'FEATURE_SMOKES="([^"]*)"', text).group(1).split())
        self.assertIn('smoke catchfeed', (KIT / 'smoke-areas.txt').read_text())


if __name__ == '__main__':
    unittest.main()
