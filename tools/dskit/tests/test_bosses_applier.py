"""Offline coverage for the bosses smoke's A4 native applier damage acceptance (BOSSES_APPLIER=1|control on a Cliff or
Higgs replay): the dry plan and its refusals, the readers of the mod's `bossapplier` line and the owner's scale line, and
the stage against a fake game: the pinned attack and raw life damage, the exact owner with two players, the scaled delta
(raw*damageScale(2), not the raw baseline) or the control's raw delta, and the failures a no-op scale, a wrong attack or a
wrong drop must cause. The default replay path (the `hits` stage) is unchanged."""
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


def dry(**extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'BOSSES_')) and k not in ('W', 'T', 'EV')}
    env['BOSSES_BASELINE_DIR'] = '/nonexistent/save-baselines'   # no save file is read here
    env.update(extra)
    return subprocess.run([sys.executable, '-B', str(SMOKE), 'example', '--dry'], env=env, capture_output=True, text=True, timeout=10)


def plan(**extra):
    r = dry(**extra)
    assert r.returncode == 0, r.stderr
    return json.loads(r.stdout)


def refused(**extra):
    return dry(**extra).returncode != 0


def scope(**constants):
    """The stage and its readers, exec'd from the smoke source with the constants the environment would set."""
    tree = ast.parse(SOURCE)
    wanted = ('applier', 'full_log', 'human', 'human_life', 'damage_scale', 'applier_receipt', 'applier_scale_line')
    s = dict(re=re, max=max, abs=abs)
    s.update(constants)
    for node in tree.body:
        if isinstance(node, ast.FunctionDef) and node.name in wanted:
            exec(compile(ast.Module([node], []), 'bosses', 'exec'), s)
    return s


class Live:
    """The Live pieces the stage uses: strict require/check (the cold-run default) and alive()."""
    def __init__(self): self.report, self.ok, self.required = {}, True, []
    def check(self, name, value):
        self.report[name] = bool(value); self.ok = self.ok and bool(value); return bool(value)
    def require(self, name, value, essential=True):
        self.required.append(name)
        if not self.check(name, value): raise RuntimeError(name)
        return value
    def alive(self, slots=None): return True


LINES = {'cliff': 'BOSSMIRROR cliff damage scale: 0.67 (2 players)', 'higgs': 'BOSSMIRROR higgs damage scale: 0.67 (2 players)'}


class BossApplierFixture:
    """A fake owner/visitor pair and a mod that answers `bossstrike` and `bossapplier`; the receipt is the switch."""
    def __init__(self, kind='cliff', out=336.6667, raw=505.0, attack=0x47, factor=0.6667, target=True, scaled=True,
                 scale_line=True, visitors=1, phase=0):
        self.kind, self.out, self.raw, self.attack, self.factor = kind, out, raw, attack, factor
        self.target, self.scaled, self.visitors, self.phase = target, scaled, visitors, phase
        self.full_life = 3000.0 if kind == 'cliff' else 6000.0
        self.life, self.struck, self.calls = self.full_life, False, 0
        self.pending = {0: '', 1: ''}
        self.all = {0: (LINES[kind] + '\n') if scale_line else '', 1: ''}
        self.sent = []
    def write(self, slot, *lines):
        text = ''.join(l.rstrip('\n') + '\n' for l in lines)
        self.pending[slot] += text; self.all[slot] += text
    def log(self, slot): text, self.pending[slot] = self.pending[slot], ''; return text
    def full_log(self, slot): return self.all[slot]
    def group(self, slot):
        return dict(role='owner', visitors=self.visitors) if slot == 0 else dict(role='visitor', joined=True)
    def boss(self, slot):
        life = self.life if self.struck else self.full_life
        return {self.kind: dict(percent=100.0 * life / self.full_life, life=life, full=self.full_life,
                                **({'phase': self.phase} if self.kind == 'higgs' else {}))}
    def ds(self, slot, verb, *args):
        if verb == 'alive': return 'True'
        assert (slot, verb) == (0, 'cmd'), (slot, verb, args)
        words = args[1:]; self.sent.append(' '.join(map(str, words)))
        if words[0] == 'bossstrike':
            self.struck = True; self.life = self.full_life - self.out
            self.write(0, 'BOSSMIRROR strike: delivered 500 to the boss')
        elif words[0] == 'bossapplier':
            self.calls += 1
            self.write(0, f'BOSSAPPLIER {self.kind} attack 0x{self.attack:x} raw {self.raw:.3f} out {self.out:.3f} '
                          f'factor {self.factor:.4f} target {"matched" if self.target else "unarmed"} '
                          f'{"scaled" if self.scaled else "unchanged"} calls {self.calls}')
        return ''


def run_stage(game, **constants):
    mode = constants.get('APPLIER', '1')
    consts = dict(APPLIER='1', APPLIER_SOLO=False, APPLIER_FACTOR=(1.0 if mode in ('control', 'solo') else 2 / 3),
                  APPLIER_KIND=game.kind,
                  APPLIER_ATTACK={'cliff': 0x47, 'higgs': 0x104},
                  APPLIER_RAW={'cliff': 505.0, 'higgs': 1190.0}, APPLIER_TOL=1.0)
    consts.update(constants)
    s = scope(**consts)
    live = Live()
    clock = type('Clock', (), dict(now=0.0, sleep=lambda self, seconds: setattr(self, 'now', self.now + seconds)))()
    def until(pred, seconds, step=None):
        for _ in range(8):
            value = pred()
            if value: return value
        return pred()
    s.update(live=live, report=dict(owner_slot=0, visitor_slot=None if consts['APPLIER_SOLO'] else 1),
             group=game.group, boss=game.boss, ds=game.ds, log=game.log,
             full_log=game.full_log, until=until, time=clock, check=live.check)
    try: s['applier']()
    except RuntimeError as error:   # Live.run_stages catches the failed require, as the real run does
        live.ok, live.failed = False, str(error)
    return live, s['report']


class Plan(unittest.TestCase):
    def test_default_replay_is_the_hits_stage_and_has_no_applier(self):
        p = plan()
        self.assertEqual((p['mode'], p['stages']), ('replay', ['room', 'replay_start', 'roles', 'hits']))
        self.assertNotIn('applier', p)
        self.assertIn("ds(slot, 'cmd', 'puppet.cargo', command, str(100 + hit))", p['commands'])

    def test_scaled_cliff_plan_reads_the_pinned_attack_and_raw_damage(self):
        p = plan(BOSSES_REPLAY='292', BOSSES_APPLIER='1')
        a = p['applier']
        self.assertEqual((p['mode'], p['stages']), ('replay', ['room', 'replay_start', 'roles', 'applier']))
        self.assertEqual((a['kind'], a['attack'], a['raw'], a['players'], a['factor'], a['control'], a['expects']),
                         ('cliff', '0x47', 505.0, 2, 0.6667, False, 'raw*damageScale(2)'))
        self.assertEqual(a['reads'], ['puppet.cargo bossstrike 500', 'puppet.cargo bossapplier'])
        self.assertIn("ds(owner, 'cmd', 'puppet.cargo', 'bossstrike', '500')", p['commands'])
        self.assertIn("ds(owner, 'cmd', 'puppet.cargo', 'bossapplier')", p['commands'])
        self.assertIn("c.update(group_boss_scale=APPLIER != 'control')", p['configuration'])

    def test_higgs_control_plan_is_raw_with_the_scale_off(self):
        a = plan(BOSSES_REPLAY='290', BOSSES_APPLIER='control')['applier']
        self.assertEqual((a['kind'], a['attack'], a['raw'], a['players'], a['factor'], a['control'], a['expects']),
                         ('higgs', '0x104', 1190.0, 2, 1.0, True, 'raw (group_boss_scale false)'))

    def test_solo_plan_is_the_one_player_control(self):
        a = plan(BOSSES_REPLAY='290', BOSSES_APPLIER='solo')['applier']
        self.assertEqual((a['kind'], a['attack'], a['raw'], a['players'], a['factor']), ('higgs', '0x104', 1190.0, 1, 1.0))
        self.assertTrue(a['control'] and a['one_player'])
        self.assertIn('one player in the fight', a['expects'])
        # The other spellings are the same mode, and the one-player control needs the boss's reader on as well.
        self.assertEqual(plan(BOSSES_REPLAY='292', BOSSES_APPLIER='one-player')['applier']['players'], 1)
        self.assertTrue(refused(BOSSES_APPLIER='solo', BOSSES_REPLAY='290', BOSSES_HIGGS='0'))

    def test_the_option_needs_a_cliff_or_higgs_replay_and_their_reader(self):
        self.assertTrue(refused(BOSSES_APPLIER='1'))
        self.assertTrue(refused(BOSSES_APPLIER='1', BOSSES_REPLAY='287'))       # the default catcher replay
        self.assertTrue(refused(BOSSES_APPLIER='1', BOSSES_REPLAY='292', BOSSES_CLIFF='0'))
        self.assertTrue(refused(BOSSES_APPLIER='control', BOSSES_REPLAY='290', BOSSES_HIGGS='0'))
        self.assertTrue(refused(BOSSES_APPLIER='sideways', BOSSES_REPLAY='292'))


class Readers(unittest.TestCase):
    def setUp(self): self.s = scope()
    def test_receipt_keeps_the_native_numbers(self):
        r = self.s['applier_receipt']('BOSSAPPLIER cliff attack 0x47 raw 505.000 out 336.667 factor 0.6667 target matched scaled calls 3\n')
        self.assertEqual(r, dict(kind='cliff', attack=0x47, raw=505.0, out=336.667, factor=0.6667, target=True, scaled=True, calls=3))
        self.assertIsNone(self.s['applier_receipt']('BOSSAPPLIER none: the applier detours have not seen a hit\n'))
        unarmed = self.s['applier_receipt']('BOSSAPPLIER higgs attack 0x104 raw 1190.000 out 1190.000 factor 1.0000 target unarmed unchanged calls 1\n')
        self.assertEqual((unarmed['target'], unarmed['scaled'], unarmed['calls']), (False, False, 1))
    def test_the_scale_line_names_the_players_and_factor(self):
        s = self.s
        self.assertEqual(s['applier_scale_line'](LINES['cliff'], 'cliff'), dict(factor=0.67, players=2))
        self.assertIsNone(s['applier_scale_line'](LINES['cliff'], 'higgs'))
        self.assertIsNone(s['applier_scale_line']('BOSSMIRROR cliff damage scale: off\n', 'cliff'))
        self.assertEqual(s['damage_scale'](2), 2 / 3)
        self.assertEqual(s['damage_scale'](3), 0.5)
        self.assertEqual(s['damage_scale'](100), 0.1)   # the floor
        self.assertEqual(s['human_life']({'cliff': dict(percent=50.0, life=1500.0, full=3000.0)})[0:2], ('cliff', 1500.0))


class Stage(unittest.TestCase):
    def test_scaled_two_players_matches_the_configured_applier_scale(self):
        g = BossApplierFixture()
        live, report = run_stage(g)
        self.assertTrue(live.ok, live.report)
        self.assertAlmostEqual(report['applier_measured']['delta'], 505.0 * 2 / 3, delta=0.5)
        self.assertEqual((report['applier_expected']['attack'], report['applier_expected']['raw']), ('0x47', 505.0))
        for name in ('applier_owner_is_owner', 'applier_two_players', 'applier_human_boss', 'applier_scale_armed',
                     'applier_scale_two_players', 'applier_hit_delivered', 'applier_receipt', 'applier_attack', 'applier_raw',
                     'applier_target', 'applier_scaled_flag', 'applier_factor', 'applier_output', 'applier_life_matches_output',
                     'applier_life_delta', 'applier_not_solo_raw'):
            self.assertTrue(live.report.get(name), name)
        self.assertEqual(g.sent, ['bossapplier', 'bossstrike 500', 'bossapplier'])

    def test_scaled_higgs_delta(self):
        live, report = run_stage(BossApplierFixture(kind='higgs', out=1190.0 * 2 / 3, raw=1190.0, attack=0x104))
        self.assertTrue(live.ok, live.report)
        self.assertAlmostEqual(report['applier_measured']['delta'], 1190.0 * 2 / 3, delta=0.5)

    def test_solo_control_keeps_the_applier_unarmed_and_the_raw_delta(self):
        g = BossApplierFixture(kind='higgs', out=1190.0, raw=1190.0, attack=0x104, factor=1.0,
                               target=False, scaled=False, scale_line=False, visitors=0)
        live, report = run_stage(g, APPLIER='solo', APPLIER_SOLO=True, APPLIER_FACTOR=1.0)
        self.assertTrue(live.ok, live.report)
        for name in ('applier_one_player', 'applier_scale_not_armed', 'applier_control_is_raw'):
            self.assertTrue(live.report.get(name), name)
        self.assertNotIn('applier_two_players', live.report)
        self.assertAlmostEqual(report['applier_measured']['delta'], 1190.0, delta=0.5)
        # A solo run that arms a two-player scale is not the control: the unarmed premise and the raw delta both fail.
        armed = BossApplierFixture(kind='higgs', out=1190.0 * 2 / 3, raw=1190.0, attack=0x104, visitors=0)
        live2, _ = run_stage(armed, APPLIER='solo', APPLIER_SOLO=True, APPLIER_FACTOR=1.0)
        self.assertFalse(live2.ok)
        self.assertFalse(live2.report.get('applier_scale_not_armed'))

    def test_a_no_op_scale_is_not_accepted(self):
        # The applier saw the known attack but did not scale it (unarmed/unchanged): the raw delta must fail.
        live, _ = run_stage(BossApplierFixture(out=505.0, target=False, scaled=False))
        self.assertFalse(live.ok)
        self.assertFalse(live.report.get('applier_target'))
        self.assertFalse(live.report.get('applier_not_solo_raw'))

    def test_a_wrong_attack_or_raw_damage_is_a_structural_failure(self):
        for switch, check in ((dict(attack=0x46), 'applier_attack'), (dict(raw=500.0, out=500.0), 'applier_raw')):
            live, _ = run_stage(BossApplierFixture(**switch))
            self.assertFalse(live.ok, switch)
            self.assertFalse(live.report.get(check), switch)

    def test_control_with_two_players_is_the_raw_solo_delta(self):
        live, report = run_stage(BossApplierFixture(out=1190.0, raw=1190.0, attack=0x104, factor=1.0, target=False, scaled=False,
                                      scale_line=False, kind='higgs'), APPLIER='control')
        self.assertTrue(live.ok, live.report)
        self.assertTrue(live.report['applier_control_is_raw'])
        self.assertEqual(report['applier_measured']['delta'], 1190.0)
        self.assertFalse(live.report.get('applier_not_solo_raw'))   # the scaled-only comparison is not made

    def test_control_rejects_a_scaled_drop(self):
        # A scaled drop under the disabled setting is not the raw baseline: the acceptance must fail.
        live, _ = run_stage(BossApplierFixture(out=793.3333, raw=1190.0, attack=0x104, factor=1.0, target=False, scaled=False,
                                 scale_line=False, kind='higgs'), APPLIER='control')
        self.assertFalse(live.ok)
        self.assertFalse(live.report.get('applier_life_delta'))

    def test_a_missing_second_player_fails_before_the_hit(self):
        live, _ = run_stage(BossApplierFixture(scale_line=False, visitors=0))
        self.assertFalse(live.ok)
        self.assertFalse(live.report.get('applier_two_players'))

    def test_higgs_phase_two_is_refused_before_the_hit(self):
        live, _ = run_stage(BossApplierFixture(kind='higgs', out=1190.0 * 2 / 3, raw=1190.0, attack=0x104, phase=2))
        self.assertFalse(live.ok)
        self.assertFalse(live.report.get('applier_higgs_phase'))


if __name__ == '__main__':
    unittest.main()
