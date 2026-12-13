"""Offline coverage for the gazer health smoke: its plan and the rules that judge the rows read out of two games (no game)."""
import json
import os
import subprocess
import sys
import re
import runpy
import tempfile
import types
import unittest
from pathlib import Path
from unittest import mock

import smoketestenv  # noqa: F401  (temporary DSKIT_CONFIG, before any kit import)

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import gazerhp_rules as rules  # noqa: E402

SMOKE = KIT / 'gazerhp_smoke.py'


def row(key, life, full, lod=2, m=10.0):
    return f'GAZERHP row key {key} life {life:.1f} full {full:.1f} permille {int(life / full * 1000)} lod {lod} m {m:.1f}\n'


def answer(*rows):
    return ''.join(rows) + 'GAZERHP row=end\n'


class Plan(unittest.TestCase):
    def test_plan(self):
        env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'GAZERHP_'))}
        out = subprocess.run([sys.executable, '-B', str(SMOKE), 'example', '--dry'], env=env, capture_output=True, text=True, timeout=20)
        self.assertEqual(out.returncode, 0, out.stderr)
        plan = json.loads(out.stdout)
        self.assertEqual(plan['feature'], 'gazerhp')
        self.assertIn('group_gazer_health', plan['config_keys'])
        for stage in ('setup', 'share', 'control', 'authority', 'clean'):
            self.assertIn(stage, plan['stages'])
        for name in ("'share_not_counted_twice'", "'control_s1_stays'", "'authority_not_counted_twice'", "'share_never_raised_s1'"):
            self.assertIn(name, plan['assertions'])
        self.assertIn('gazerhp hurt', SMOKE.read_text())


class Rows(unittest.TestCase):
    def test_rows_take_the_last_reading_only(self):
        text = answer(row('0xaa', 1000, 1000)) + 'noise\n' + answer(row('0xAB', 700, 1000, m=3.0), row('0xcc', 500, 1000, lod=1, m=9.0))
        r = rules.rows(text)
        self.assertEqual(sorted(r), ['0xab', '0xcc'])
        self.assertEqual((r['0xab']['permille'], r['0xab']['lod']), (700, 2))
        self.assertEqual(rules.rows(''), {})
        self.assertEqual(rules.rows('GAZERHP row key 0x1 life 1.0 full 1.0 permille 1000 lod 2 m 1.0\n'), {})   # no closing line: not a reading

    def test_hurt_and_counters(self):
        self.assertEqual(rules.hurt('GAZERHP hurt key 0xAB life 1000.0 -> 700.0 12 m\n'), ('0xab', 1000.0, 700.0))
        self.assertIsNone(rules.hurt('GAZERHP hurt none\n'))
        self.assertEqual(rules.counters('GAZERHP said 3 heard 0 written 0 pending 1 held 0\n'), dict(said=3, heard=0, written=0, pending=1, held=0, off=False))
        self.assertTrue(rules.counters('GAZERHP said 0 heard 0 written 0 pending 0 held 0 (option off)\n')['off'])

    def test_pick_is_the_nearest_bodied_gazer_both_games_list(self):
        a = rules.rows(answer(row('0x1', 900, 1000, lod=1, m=2.0), row('0x2', 900, 1000, lod=2, m=5.0), row('0x3', 900, 1000, lod=2, m=8.0)))
        b = rules.rows(answer(row('0x3', 900, 1000), row('0x1', 900, 1000)))
        self.assertEqual(rules.pick(a, b), '0x3')          # 0x1 has no body, 0x2 is not listed in the other game
        self.assertIsNone(rules.pick(a, {}))


class Listing(unittest.TestCase):
    def test_pick_waits_for_a_known_share_in_both_games(self):
        a = rules.rows(answer(row('0x1', 900, 1000, m=2.0)))
        unknown = rules.rows('GAZERHP row key 0x1 life 900.0 full 0.0 permille -1 lod 2 m 3.0\nGAZERHP row=end\n')
        self.assertIsNone(rules.pick(a, unknown))          # listed in both, but one game cannot say a share yet: read again
        self.assertEqual(rules.pick(a, a), '0x1')
        self.assertIn('no known full life', rules.missing(a, unknown))

    def test_missing_names_what_the_tables_lack(self):
        a = rules.rows(answer(row('0x1', 900, 1000)))
        b = rules.rows(answer(row('0x2', 900, 1000)))
        self.assertIn('no gazer key is listed by both', rules.missing(a, b))
        self.assertIn('lists no gazer', rules.missing(a, {}))
        self.assertIn('no body', rules.missing(rules.rows(answer(row('0x1', 900, 1000, lod=1))), a))
        self.assertEqual(rules.missing(a, a), '')

    def test_the_control_accepts_a_whole_value_kept_and_never_an_unlisted_one(self):
        self.assertTrue(rules.stays(1000, 1000))
        self.assertTrue(rules.stays(1000, 985))
        self.assertFalse(rules.stays(1000, 700))
        self.assertFalse(rules.stays(None, None))          # not listed at all
        self.assertFalse(rules.stays(1000, None))


class Verdicts(unittest.TestCase):
    def test_the_other_game_follows_by_the_share(self):
        self.assertTrue(rules.share_ok(300, 290))
        self.assertTrue(rules.share_ok(300, 330))
        self.assertFalse(rules.share_ok(300, 0))           # the other game stayed
        self.assertFalse(rules.share_ok(300, 600))         # twice
        self.assertFalse(rules.share_ok(None, 300))
        self.assertFalse(rules.share_ok(0, 0))

    def test_not_twice(self):
        self.assertTrue(rules.not_twice(300, 300))
        self.assertTrue(rules.not_twice(300, 0))
        self.assertFalse(rules.not_twice(300, 550))
        self.assertFalse(rules.not_twice(300, None))

    def test_never_raised_and_stayed(self):
        self.assertTrue(rules.never_raised([1000, 700, 700, 695, None, 690]))
        self.assertFalse(rules.never_raised([1000, 700, 1000]))            # back to full
        self.assertFalse(rules.never_raised([1000, 700, 600, 700]))        # up from the lowest by more than 2 %
        self.assertTrue(rules.never_raised([1000, 700, 710]))
        self.assertTrue(rules.stayed(1000, 990))
        self.assertFalse(rules.stayed(1000, 700))
        self.assertFalse(rules.stayed(None, 700))

    def test_permille_and_drop(self):
        t = rules.rows(answer(row('0x1', 700, 1000)))
        self.assertEqual(rules.permille_of(t, '0x1'), 700)
        self.assertIsNone(rules.permille_of(t, '0x2'))
        self.assertIsNone(rules.permille_of({'0x1': dict(permille=-1)}, '0x1'))   # full unknown
        self.assertEqual(rules.dropped(1000, 700), 300)
        self.assertIsNone(rules.dropped(None, 700))


class World:
    """Both copies as the smoke sees them: each game's log, the gazers of each, the mod's answers to `gazerhp read`/`hurt`/`worldbts`, the
    restarts and the option keys. `behaviour` breaks one thing the mod must do. Time moves only when the smoke sleeps."""
    KEY = '0xab896f2a3614b'

    def __init__(self, behaviour=''):
        self.behaviour, self.now, self.logs = behaviour, 0.0, ['', '']
        self.life = [{self.KEY: 1000, '0x1': 1000}, {self.KEY: 1000, '0x1': 1000}]
        self.config = [{}, {}]
        self.calls, self.restarts, self.said, self.heard = [], [], [0, 0], [0, 0]
        self.authority, self.launches, self.launch_tags = False, [], []

    def say(self, slot, text):
        self.logs[slot] += text

    def hurt(self, pct):
        self.life[0][self.KEY] = int(self.life[0][self.KEY] * (100 - pct) / 100)
        self.say(0, f'GAZERHP hurt key {self.KEY} life 800.0 -> 560.0 33 m\n')
        self.said[0] += 1
        def follow():
            if self.behaviour == 'never_shared' or self.config[1].get('group_gazer_health') is False:
                return
            self.heard[1] += 1
            self.life[1][self.KEY] = min(self.life[1][self.KEY], self.life[0][self.KEY]) if self.behaviour != 'twice' else int(self.life[0][self.KEY] * 0.7)
            if self.behaviour == 'raises':
                self.later.append((self.now + 3, lambda: self.life[1].__setitem__(self.KEY, 1000)))
        self.later.append((self.now + 1, follow))

    later = None

    @property
    def restarts_area(self):
        return [c for c in self.calls if c[0] == 0 and c[1][1:2] == ['rain']]   # one per area set up: the porters sent, the rain placed

    def command(self, slot, words):
        self.calls.append((slot, words))
        if words[:2] == ['puppet.ride', 'on'] or words[0] == 'puppet.ride' or words[1:2] == ['rain']:
            return
        w = words[1:]
        if w[:2] == ['gazerhp', 'read']:
            rows = ''.join(f'GAZERHP row key {k} life {v:.1f} full 1000.0 permille {v} lod 2 m {5 + i}.0\n' for i, (k, v) in enumerate(self.life[slot].items()))
            self.say(slot, rows + 'GAZERHP row=end\n')
        elif w[:2] == ['gazerhp', 'hurt']:
            self.hurt(int(w[2]))
        elif w[0] == 'worldbts':
            off = ' (option off)' if self.config[slot].get('group_gazer_health') is False else ''
            self.say(slot, f'GAZERHP said {self.said[slot]} heard {self.heard[slot]} written {self.heard[slot]} pending 0 held 0 seen {self.heard[slot]} seen_gazer {self.heard[slot]}{off}\n')
        else:
            raise AssertionError(words)


def walk(behaviour='', stages=None):
    """The smoke's script run to its end against a fake pair of games: no game, no waiting. Returns (world, report, exit)."""
    world = World(behaviour); world.later = []
    report = {'tag': 'walk', 'live_verified': False}
    checks = []

    def tick(dt):
        world.now += dt
        for e in [e for e in world.later if e[0] <= world.now]:
            world.later.remove(e); e[1]()

    class Runtime:
        active = {0: 't0', 1: 't1'}
        def stop(self, slot, tag, verify=True):
            return True
        def ds(self, slot, tag, *args):
            world.restarts.append((slot, tag, args))
            if args == ('launch',):   # a new start: the keys the smoke wrote, and the gazers whole again
                world.config[slot] = json.loads(live_mods[slot].read_text()); world.launches.append((slot, tag, dict(world.config[slot])))
                world.life[slot] = {world.KEY: 1000, '0x1': 1000}; world.said[slot] = world.heard[slot] = 0
                if world.behaviour == 'unlisted_after_restart' and slot == 1:
                    world.life[1] = {'0x2': 1000}   # s1 lists none of the gazers the other game names
                if world.behaviour == 'unlisted_after_restart' and slot == 0:
                    world.life[0] = {world.KEY: 1000}
            return 'AUTO in game'
        def cleanup(self, mods, originals, check):
            pass

    live_mods = []

    class Live:
        def __init__(self, name, tag, port, **k):
            self.runtime, self.report, self.ok = Runtime(), report, True
            self.mods = [Path(tempfile.mkdtemp()) / 'mod.json' for _ in (0, 1)]
            for m in self.mods:
                m.write_text('{}')
            live_mods[:] = self.mods
            self.originals, self.tag = ['{}', '{}'], 'tg'
        def setup(self, configure, *a, **k):
            for slot in (0, 1):
                c = {}; configure(c, slot); world.config[slot].update(c)
        def check(self, name, value):
            checks.append((name, bool(value))); report[name] = bool(value); self.ok = self.ok and bool(value); return bool(value)
        def require(self, name, value, essential=True):
            if not self.check(name, value):
                raise RuntimeError(name)
        def optional(self, name, value):
            report.setdefault('optional', {})[name] = bool(value)
        def skip(self, name, why): pass
        def stage(self, name):
            import contextlib
            return contextlib.nullcontext()
        def ds(self, slot, *args):
            if args[0] == 'cmd':
                world.command(slot, list(args[1:]))
            return 'AUTO in game'
        def launch_both(self, slots=None, wait='240'):   # group_live.Live: the last slot first, each launched under the Live's current tag, then both showing each other
            world.launch_tags.append(self.tag)
            world.KEY = f'0xab896f2a3614{len(world.launch_tags):x}'   # a restarted game's gazers are named again: its own key, whatever it was before
            for slot in (1, 0):
                self.runtime.ds(slot, self.tag, 'launch')
        def log(self, slot): return world.logs[slot]
        def reader(self, slot, kind, *a): return 1
        def alive(self, slots=None): return True
        def finish(self): pass

    def until(fn, secs, step=0.5):
        end = world.now + secs
        while True:
            v = fn()
            if v:
                return v
            if world.now >= end:
                return v
            tick(step)

    stubs = {'feature_smoke': types.SimpleNamespace(entry=lambda *a, **k: None), 'group_live': types.SimpleNamespace(Live=Live, until=until)}
    real_restart_edit = None
    with mock.patch.dict(sys.modules, stubs), mock.patch.object(sys, 'argv', ['gazerhp_smoke.py', 'walk']), mock.patch.dict(os.environ, {'GAZERHP_STAGES': stages} if stages else {}), \
            mock.patch('time.sleep', lambda s: tick(s)), mock.patch('time.monotonic', lambda: world.now):
        scope = runpy.run_path(str(SMOKE), run_name='gazerhp_walk')
    world.checks = checks
    # the restarts rewrote mod.json: the keys of each slot as written
    return world, report, scope


class Walk(unittest.TestCase):
    def test_every_stage_runs_to_its_end_and_passes_against_a_mod_that_behaves(self):
        world, report, scope = walk()
        self.assertNotIn('error', report, report.get('error'))
        failed = [n for n, v in world.checks if not v]
        self.assertEqual(failed, [])
        names = [n for n, _ in world.checks]
        for want in ('share_other_follows_in_time', 'share_not_counted_twice', 'control_s1_stays', 'authority_not_counted_twice', 'alive'):
            self.assertIn(want, names)
        self.assertEqual([(r[0], r[1]) for r in world.restarts if r[2] == ('launch',)], [(1, 'tgc'), (0, 'tgc'), (1, 'tga'), (0, 'tga')])   # the setup's way: the last slot first, one after the other
        self.assertEqual(world.launch_tags, ['tgc', 'tga'])
        self.assertEqual(len(world.restarts_area), 3)   # the area set up again after each start: setup, control, authority

    def test_the_restart_keys_reach_each_copys_config(self):
        world, report, scope = walk()
        by_tag = {}
        for slot, tag, config in world.launches:
            by_tag.setdefault(tag, {})[slot] = config
        self.assertIs(by_tag['tgc'][1].get('group_gazer_health'), False)           # the control: the option off in s1 only
        self.assertNotIn('group_gazer_health', by_tag['tgc'][0])
        for slot in (0, 1):
            self.assertTrue(by_tag['tga'][slot].get('group_gazer_authority') and by_tag['tga'][slot].get('group_enemy_authority'))
            self.assertNotIn('group_gazer_health', by_tag['tga'][slot])

    def test_one_variant_alone_is_a_cold_run_of_its_own(self):
        world, report, scope = walk(stages='control')
        names = [n for n, _ in world.checks]
        self.assertNotIn('share_not_counted_twice', names)
        self.assertNotIn('authority_restarted', names)
        self.assertIn('control_s1_stays', names)
        self.assertEqual([n for n, v in world.checks if not v], [])
        world, report, scope = walk(stages='authority')
        names = [n for n, _ in world.checks]
        self.assertNotIn('control_s1_restarted', names)
        self.assertIn('authority_not_counted_twice', names)
        self.assertNotIn('error', report)

    def test_a_restarted_stage_names_its_own_gazer_and_a_missing_one_fails_clearly(self):
        world, report, scope = walk()
        self.assertNotEqual(report['share_key'], report['control_hurt']['named'])
        self.assertEqual(report['control_hurt']['named'], report['control_hurt']['key'])
        self.assertFalse(report['control_key_is_the_share_key'])
        self.assertFalse(report['authority_key_is_the_share_key'])
        world, report, scope = walk('unlisted_after_restart', stages='control')
        failed = [n for n, v in world.checks if not v]
        self.assertEqual(failed, ['control_gazer_listed_in_both'])
        self.assertIn('error', report)
        self.assertIn('control_gazer_listed_in_both', report['error'])
        self.assertIn('no gazer key is listed by both games', report['unlisted'])

    def test_a_mod_that_never_shares_fails_the_follow_checks(self):
        world, report, scope = walk('never_shared')
        failed = {n for n, v in world.checks if not v}
        self.assertIn('share_other_follows_in_time', failed)
        self.assertIn('share_heard_and_written_by_s1', failed)

    def test_a_double_count_and_a_raise_are_caught(self):
        failed = {n for n, v in walk('twice')[0].checks if not v}
        self.assertIn('share_not_counted_twice', failed)
        failed = {n for n, v in walk('raises')[0].checks if not v}
        self.assertTrue({'share_never_raised_s1'} & failed)


if __name__ == '__main__':
    unittest.main()
