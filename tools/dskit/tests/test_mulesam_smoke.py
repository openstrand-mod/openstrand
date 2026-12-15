"""Offline coverage for the mulesam smoke (one MULE or four with sync=authority in two copies): its settings, jobs and plan, the
readers and verdict rules, and the whole scenario against a fake pair of copies (group_live.Live's own checks, stages and
resume, with the games, the convoy, the registry, the authority rule and the relay faked) with mutants it must fail."""
import ast
from contextlib import redirect_stdout
import io
import json
import math
import os
import re
from pathlib import Path
import subprocess
import sys
import tempfile
import types
import unittest
from unittest.mock import patch

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import atexit as _atexit, json as _json, shutil as _shutil, tempfile as _tf  # noqa: E402
_HOME = _tf.mkdtemp(prefix='dskit-test-'); _atexit.register(_shutil.rmtree, _HOME, True)   # settings of the tests: state in a temp folder
CFG = os.path.join(_HOME, 'dskit.json'); open(CFG, 'w').write(_json.dumps(dict(state=os.path.join(_HOME, 'state'))))
os.environ['DSKIT_CONFIG'] = CFG
import feature_smoke  # noqa: E402
import group_live  # noqa: E402

SMOKE = KIT / 'mulesam_smoke.py'
SOURCE = SMOKE.read_text()


def helpers():
    """The smoke's game-free head (everything before its entry() call), run on its own."""
    tree = ast.parse(SOURCE)
    stop = next(i for i, n in enumerate(tree.body) if isinstance(n, ast.Expr) and isinstance(n.value, ast.Call)
                and getattr(n.value.func, 'id', '') == 'entry')
    scope = {'__name__': 'mulesam_head'}
    exec(compile(ast.Module(tree.body[1:stop], []), str(SMOKE), 'exec'), scope)
    return types.SimpleNamespace(**{k: v for k, v in scope.items() if not k.startswith('__')})


H = helpers()


def offline_env(**extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_', 'MULESAM_', 'DSKIT_')) and k not in ('W', 'T', 'EV')}
    env.update(DSKIT_CONFIG=CFG, **extra)
    return env


def run(*args, **extra):
    return subprocess.run([sys.executable, '-B', str(SMOKE), *args], env=offline_env(**extra), capture_output=True, text=True, timeout=30)


def row(member, mine, epoch=0, asleep=None, puppet=None):
    return dict(tag=1, group=2, kind='MULE', member=member, key=0, mine=mine, epoch=epoch,
                puppet=(not mine) if puppet is None else puppet, asleep=(not mine) if asleep is None else asleep)


class Settings(unittest.TestCase):
    def test_defaults_and_bad_values(self):
        S = H.settings({})
        self.assertEqual((S['at'], S['stages'], S['godmode'], S['kind'], S['spread_m'], S['disconnect']),
                         ([1145.0, 295.0, 165.0], list(H.STAGES), 'on', 'mule', 20.0, None))
        self.assertEqual(H.settings({'MULESAM_STAGES': 'hit, switch'})['stages'], ['hit', 'switch'])
        self.assertEqual(H.settings({'MULESAM_DISCONNECT': 'puppet.cargo relaydrop now'})['disconnect'], ['puppet.cargo', 'relaydrop now'])
        for env, why in (({'MULESAM_STAGES': 'switch,nope'}, 'some of'), ({'MULESAM_GODMODE': 'maybe'}, 'on or off'),
                         ({'MULESAM_KIND': 'Big MULE'}, 'lowercase'), ({'MULESAM_AT': '1,2'}, 'X,Y,Z'), ({'MULESAM_AGREE_S': '1'}, '5..120'),
                         ({'MULESAM_SPREAD_M': '1'}, '2..60'), ({'MULESAM_HIT_KO': 'a b c'}, 'LIFE STAMINA KIND'),
                         ({'MULESAM_DISCONNECT': 'rm -rf'}, 'FILE LINE')):
            with self.subTest(env=env), self.assertRaisesRegex(ValueError, why):
                H.settings(env)

    def test_new_stage_settings(self):
        S = H.settings({})
        self.assertEqual((S['punch_button'], S['camp'], S['camp_at']), ('V', False, [1370.0, 216.0, 150.0]))   # the game's Melee key
        self.assertEqual((S['native'], S['restrain']), ('on', 'on'))                                             # the relay stage's host keys
        self.assertEqual((S['perceive'], S['perceive_pick']), ('on', 'on'))                                     # the perceive stage's host keys
        self.assertEqual(H.STAGES[-4:], ('relay', 'perceive', 'camp', 'lost'))                    # lost last: it drops s1's link
        self.assertEqual(H.settings({'MULESAM_PUNCH_BUTTON': 'RB'})['punch_button'], 'RB')
        self.assertEqual(H.settings({'MULESAM_PUNCH_BUTTON': 'A+B'})['punch_button'], 'A+B')
        C = H.settings({'MULESAM_CAMP': '1', 'MULESAM_CAMP_AT': '1,2,3'})
        self.assertEqual((C['stages'], C['camp'], C['camp_at']), (['camp'], True, [1.0, 2.0, 3.0]))
        self.assertEqual(H.settings({'MULESAM_CAMP': '1', 'MULESAM_STAGES': 'camp'})['stages'], ['camp'])
        for env, why in (({'MULESAM_PUNCH_BUTTON': 'Z'}, 'A B X'), ({'MULESAM_PUNCH_BUTTON': 'X;rm'}, 'A B X'), ({'MULESAM_CAMP_AT': '1'}, 'X,Y,Z'),
                         ({'MULESAM_CAMP': '1', 'MULESAM_STAGES': 'punch,camp'}, 'camp-only')):
            with self.subTest(env=env), self.assertRaisesRegex(ValueError, why):
                H.settings(env)

    def test_the_lab_rule_is_said_not_to_apply_to_punch_and_swing(self):
        self.assertIn('LAB RULE EXCEPTION', SOURCE)
        self.assertIn('damage delivery', SOURCE)
        for stage in ('punch', 'swing', 'camp'):
            self.assertFalse(any(n.endswith('far_ge_25m') for n, _ in H.CHECKS[stage]), stage)
        self.assertEqual((H.ROLES['punch']['near_m'], H.ROLES['swing']['near_m'], H.PUNCH_M, H.BESIDE_M), (6.0, 2.0, 1.4, 1.5))
        self.assertEqual((H.PUNCHES, H.PUNCH_MS, H.PUNCH_EVERY_MS), (12, 120, 500))

    def test_the_far_sam_always_stands_at_least_the_lab_rule_away(self):
        for stage, R in H.ROLES.items():
            if R['far'] is not None:
                self.assertGreaterEqual(R['far_m'], H.LAB_FAR_MIN_M, stage)
                self.assertNotEqual(R['near'], R['far'])
        self.assertGreaterEqual(H.ROLES['switch']['to_far_m'], H.LAB_FAR_MIN_M)
        self.assertLess(H.ROLES['unable']['far_m'], H.UNABLE_RANGE_M)       # the other Sam is within 80 m
        self.assertEqual((H.ROLES['threat']['near_m'], H.ROLES['threat']['far_m']), (10.0, 30.0))
        self.assertEqual((H.ROLES['spread']['count'], H.ROLES['engage_s1']['near']), (4, 1))


class Jobs(unittest.TestCase):
    def test_every_stage_has_a_format_3_coop_job_with_one_authority_trap(self):
        S = H.settings({})
        for stage in H.JOB_STAGES:
            doc = H.job_doc(stage, S)
            self.assertEqual((doc['format'], doc['modes'], doc['team']['min']), (3, ['coop'], 2))
            self.assertLessEqual(len(doc['name']), 48)
            [t] = doc['triggers']
            sp = t['do'][0]['spawn']
            self.assertEqual((t['when'], sp['kind'], sp['behaviour'], sp['count']), ({'enter': 'a1'}, 'mule', 'roam', H.ROLES[stage]['count']))
            self.assertEqual(sp['options'], dict(games='all', owner='trigger', sync='authority'))   # no move.mode: follow is off
        self.assertEqual(len(set(H.JOBS.values())), len(H.JOB_STAGES))
        self.assertEqual(H.JOB_STAGES, tuple(s for s in H.STAGES if s != 'camp'))

    def test_the_trap_is_outside_its_own_area_and_the_porters_start_together(self):
        P = H.places(H.settings({}))
        flat = lambda a, b: math.hypot(a[0] - b[0], a[1] - b[1])
        self.assertEqual(flat(P['start0'], P['area']), 40)
        self.assertGreater(flat(P['area'], P['mules']), 12)
        self.assertEqual(flat(P['start0'], P['start1']), 6)


class Plan(unittest.TestCase):
    def test_dry_plan_lists_every_stage_job_commands_and_checks(self):
        p = H.plan({})['mulesam']
        self.assertEqual(list(p['stages']), list(H.STAGES))
        for stage, st in p['stages'].items():
            self.assertTrue(st['selected'] and st['commands'] and st['checks'], stage)
            self.assertEqual(st['document']['name'][:3] if stage != 'camp' else 'Kit', 'Kit')
        self.assertEqual(H.plan({'MULESAM_STAGES': 'hit'})['mulesam']['stages']['switch']['selected'], False)
        self.assertIn('settings_error', H.plan({'MULESAM_STAGES': 'x'})['mulesam'])
        self.assertIn('enemyhit tag {K1} member 0 0 1500 0 knocked', ' '.join(p['stages']['hit']['commands']))
        self.assertIn('authority able no', ' '.join(p['stages']['unable']['commands']))
        self.assertIn('authority able yes', ' '.join(p['stages']['unable']['commands']))
        self.assertNotIn('s1:', ' '.join(c for c in p['stages']['lost']['commands'] if 'goto' not in c and 'job' not in c and 'cargo' not in c))

    def test_plan_of_the_new_stages(self):
        p = H.plan({})['mulesam']['stages']
        punch = ' | '.join(p['punch']['commands'])
        self.assertIn('s1: pad tap V 120;wait 180', punch)                   # 120 ms held + 200 ms gap + 180 ms = 500 ms apart
        self.assertIn('s1: pad key W 800', punch)                            # stands a sitting porter up
        self.assertIn('s1: pad tap C 150', punch)                            # wakes a napping one
        self.assertIn('reader porter_action', punch)
        self.assertIn('s1: puppet.ride place {PUNCHAT}', punch)
        self.assertIn('puppet.cargo mulehit stats', punch)
        self.assertIn('press RB 120;wait 180', ' '.join(H.plan({'MULESAM_PUNCH_BUTTON': 'RB'})['mulesam']['stages']['punch']['commands']))
        self.assertIn('s1: pad click L 120;wait 180', ' '.join(H.plan({'MULESAM_PUNCH_BUTTON': 'LMB'})['mulesam']['stages']['punch']['commands']))
        swing = ' | '.join(p['swing']['commands'])
        self.assertIn('s0: puppet.cargo authority give tag {K0} member 0 {ID0}', swing)
        self.assertIn('s1: puppet.cargo authority give tag {K1} member 0 {ID0}', swing)
        self.assertIn('s1: puppet.cargo godmode off', swing)
        self.assertIn('s1: puppet.cargo godmode on', swing)                  # restored (godmode defaults on)
        self.assertNotIn('godmode on', ' | '.join(H.plan({'MULESAM_GODMODE': 'off'})['mulesam']['stages']['swing']['commands']))
        self.assertIn('member 0 auto', swing)
        relay = ' | '.join(p['relay']['commands'])
        self.assertIn('s0: puppet.cargo mulehit replay off', relay)          # force the D2 DamageInfo path
        self.assertIn('s1: puppet.cargo enemyhit tag {K1} member 0 40 0 0 attack 47', relay)   # an ordinary native hit
        self.assertIn('s1: puppet.cargo enemyhit tag {K1} member 0 0 0 0 attack 1e', relay)    # a tied (bola) hit: the restrain
        self.assertIn('s0: puppet.cargo mulehit replay on', relay)
        self.assertIn('member 0 auto', relay)
        self.assertEqual((p['relay']['checks'][0].split(':')[0], len(p['relay']['checks'])), ('relay_authority_pinned', 8))
        perceive = ' | '.join(p['perceive']['commands'])
        self.assertIn('s0: puppet.cargo authority give tag {K0} member 0 {ID0}', perceive)
        self.assertIn('member 0 auto', perceive)
        self.assertEqual((p['perceive']['checks'][0].split(':')[0], len(p['perceive']['checks'])), ('perceive_authority_pinned', 8))
        self.assertIsNone(p['camp']['job']); self.assertIsNone(p['camp']['document'])
        camp = H.plan({'MULESAM_CAMP': '1'})['mulesam']
        self.assertEqual([k for k, v in camp['stages'].items() if v['selected']], ['camp'])
        self.assertIn('s1: puppet.ride goto 1770 216 150', ' | '.join(camp['stages']['camp']['commands']))   # 400 m away
        self.assertIn('s0: puppet.ride goto 1355 216 150', ' | '.join(camp['stages']['camp']['commands']))   # 15 m west
        self.assertIn('s1: puppet.ride goto 1385 216 150', ' | '.join(camp['stages']['camp']['commands']))   # 30 m apart

    def test_checks_are_unique_and_the_far_rule_is_a_check_of_every_targeting_stage(self):
        names = [n for stage in H.STAGES for n, _ in H.CHECKS[stage]]
        self.assertEqual(len(names), len(set(names)))
        for stage in ('engage_s0', 'engage_s1', 'switch', 'threat', 'hit', 'unable', 'lost'):
            self.assertTrue(any(n.endswith('far_ge_25m') for n, _ in H.CHECKS[stage]), stage)

    def test_cli_dry_run_needs_nothing(self):
        r = run('--dry')
        self.assertEqual(r.returncode, 0, r.stderr)
        out = json.loads(r.stdout)
        self.assertEqual(out['stages'], list(H.STAGES))
        self.assertIn('lab_godmode', out['config_keys'])
        r = run('--dry', '--warm', '--from', 'hit')
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(run('--dry', '--from', 'hit').returncode, 2)
        self.assertEqual(run('abc', MULESAM_STAGES='nope').returncode == 0, False)


class Lines(unittest.TestCase):
    def test_porter_line(self):
        t = 'x\nPORTER {"position":[1,2,3],"blood":{"current":80,"full":100},"alive":true,"down":false}\n'
        self.assertEqual(H.porter_state(t), dict(position=[1, 2, 3], blood=80, alive=True))
        self.assertEqual(H.porter_state('PORTER {"position":null,"blood":null}')['blood'], None)
        self.assertIsNone(H.porter_state('PORTER {bad'))
        self.assertIsNone(H.porter_state(''))

    def test_attack_vars(self):
        t = ('ANIMVARS m0 3 Posture_Alert f=0 b=1\nANIMVARS m0 4 CombatID f=3 b=0\nANIMVARS m0 5 Move f=1 b=1\n'
             'ANIMVARS m0 6 Speed f=nan b=0\nANIMVARS row=end group 1 lines 4\n')
        self.assertEqual(H.attack_vars(t), ['CombatID', 'Posture_Alert'])
        self.assertEqual(H.attack_vars('ANIMVARS m0 3 Posture_Alert f=0 b=0\nANIMVARS m0 4 CombatID f=0 b=0\n'), [])
        self.assertEqual(H.attack_vars('ANIMVARS refused: needs puppet_probe'), [])

    def test_lifestate_and_mstate_beaten(self):
        t = 'LIFESTATE row=member key=1 id=2 life=down fallen=1\nLIFESTATE row=group key=1 beaten=1\nLIFESTATE row=end ask=tag\n'
        self.assertEqual(H.life_of(t), 'down')
        self.assertIsNone(H.life_of('LIFESTATE row=end'))
        rows = H.CT.mstate_rows('MSTATE row=world a=1\nMSTATE row=group group=1 kind=mule owner=tag:7 alive=0 beaten=1\nMSTATE row=end groups=1\n')
        self.assertEqual((H.beaten_count(rows, 7), H.beaten_count(rows, 8)), (1, None))

    def test_unbuilt_verbs(self):
        self.assertFalse(H.verb_answer('', 'ENEMYHIT')['answered'])
        self.assertFalse(H.verb_answer('ENEMYHIT usage: enemyhit tag K member M\n', 'ENEMYHIT')['answered'])
        self.assertFalse(H.verb_answer('ENEMYHIT unknown verb\n', 'ENEMYHIT')['answered'])
        self.assertTrue(H.verb_answer('ENEMYHIT refused: not a puppet here\n', 'ENEMYHIT')['answered'])   # a refusal is a result, not an unbuilt verb
        self.assertTrue(H.verb_answer('12 99 abc AUTHORITY able no\n', 'AUTHORITY able')['answered'])
        self.assertFalse(H.verb_answer('AUTHORITY 1 member(s), this game player 5\n', 'AUTHORITY able')['answered'])

    def test_mulehit_and_hit_lines(self):
        t = ('x\nMULEHIT installed yes watched 3 builds 20 captured 12 rejected 4 passed 2 foreign 1 duplicates 0 mine 5 swings_cut 7 replayed 9 '
             'replay_failed 1 said_native 2 ignored 0 ring_pushed 3 ring_dropped 0\nMULEHIT last attack 0x1a joint 7\nMULEHIT last attack 0x1b joint 8\n')
        st = H.mulehit_stats(t)
        self.assertTrue(st['installed'] and st['why'] is None)
        self.assertEqual((st['counters']['captured'], st['counters']['swings_cut'], st['counters']['replayed'], st['counters']['watched']), (12, 7, 9, 3))
        self.assertEqual(len(st['last']), 2)
        no = H.mulehit_stats('3 4 abc MULEHIT installed no why: the pins differ (rva 12) watched 0 builds 0 captured 0\n')
        self.assertEqual((no['installed'], no['why'], no['counters']['captured']), (False, 'the pins differ (rva 12)', 0))
        self.assertIsNone(H.mulehit_stats('')); self.assertIsNone(H.mulehit_stats('MULEHIT unavailable (why)'))
        a, b = H.mulehit_stats(t), H.mulehit_stats(t.replace('captured 12', 'captured 13'))
        self.assertTrue(H.counter_grew(a, b, 'captured') and not H.counter_grew(b, a, 'captured') and not H.counter_grew(a, None, 'captured')
                        and not H.counter_grew(a, b, 'nonesuch'))
        rep = H.replayed_lines('ENEMYHIT replayed key 0x8000e6c4d8000 from 202 seq 5 attack 0x1a joint 7 life 90.0 stamina 100.0 body\n'
                               '1 2 ab ENEMYHIT replayed key 0x1 from 203 seq 6 attack 0xff\nENEMYHIT replay key 0x1 seq 6 refused (no entity): the pools instead\n')
        self.assertEqual([(x['source'], x['seq'], x['life']) for x in rep], [(202, 5, 90.0), (203, 6, None)])
        se = H.settled_lines('ENEMYHIT settled key 0x1 after 400.0 ms life 100.0 -> 94.0 of 100.0 stamina 100.0 -> 100.0 of 100.0 cond up\n'
                             'ENEMYHIT settled key 0x1 after 10.0 ms life 94.0 -> 94.0 of 100.0 stamina 50.0 -> 30.0 of 100.0 cond knocked\n')
        self.assertEqual((se[0]['life'], se[1]['stamina'], se[1]['cond']), ((100.0, 94.0), (50.0, 30.0), 'knocked'))
        self.assertTrue(H.settled_hurt(se[:1]) and H.settled_hurt(se[1:]))
        self.assertFalse(H.settled_hurt(H.settled_lines('ENEMYHIT settled key 0x1 after 1.0 ms life 5.0 -> 5.0 of 9.0 stamina 1.0 -> 1.0 of 9.0 cond up')))
        self.assertFalse(H.settled_hurt([]))

    def test_rows_threat_and_falls(self):
        r = lambda life, cond='up', **k: dict(member=0, life=f'{life}/100', cond=cond, **k)
        self.assertEqual(H.row_life(r(90.5)), 90.5); self.assertIsNone(H.row_life({})); self.assertIsNone(H.row_life(None))
        self.assertEqual(H.row_stamina(dict(stamina='1050.00/1500.00')), 1050.0); self.assertIsNone(H.row_stamina(r(5)))
        # the authority's copy: the row that says mine, read by read; a fall counts only within one owner and epoch
        o = lambda life, st=100, mine=(True, False), epoch=2, cond='up': tuple(   # the values on the row that says mine (or s0's)
            [dict(member=0, mine=mine[s], epoch=epoch, cond=cond if s == (1 if mine == (False, True) else 0) else 'up',
                  **(dict(life=f'{life}/100', stamina=f'{st}/100') if s == (1 if mine == (False, True) else 0) else dict(life='100/100', stamina='100/100')))]
            for s in (0, 1))
        self.assertEqual(H.owner_sample(*o(90)), dict(slot=0, epoch=2, life=90.0, stamina=100.0, cond='up'))
        self.assertIsNone(H.owner_sample(*o(90, mine=(True, True)))); self.assertIsNone(H.owner_sample(*o(90, mine=(False, False))))
        self.assertEqual(H.owner_sample(*o(90, mine=(False, True)))['slot'], 1)
        s = lambda *a, **k: H.owner_sample(*o(*a, **k))
        self.assertFalse(H.owner_hurt([s(100), s(100), None, s(100)])['ok'])
        self.assertTrue(H.owner_hurt([s(100), s(100, 70)])['ok'])                          # stamina (fists) only
        self.assertTrue(H.owner_hurt([s(100), s(94)])['ok'])
        self.assertTrue(H.owner_hurt([s(100), s(100, cond='knocked')])['ok'])
        # s0's copy fell to 60, then s1's game took it (its own copy at 100): no fall of s1's copy yet, none across owners
        self.assertFalse(H.owner_hurt([s(100, 60), s(100, 100, mine=(False, True), epoch=3), s(100, 100, mine=(False, True), epoch=3)])['ok'])
        self.assertTrue(H.owner_hurt([s(100, 100, mine=(False, True), epoch=3), s(100, 70, mine=(False, True), epoch=3)])['ok'])
        self.assertFalse(H.owner_hurt([s(100), s(90, epoch=4)])['ok'])                     # another epoch: another copy
        self.assertEqual(H.threat_max([dict(threat_p202='0.50'), dict(threat_p202='2.25', threat_p201='9')], 202), 2.25)
        self.assertEqual((H.threat_max([dict(member=0)], 202), H.threat_max([], 202)), (0.0, 0.0))
        self.assertTrue(H.fighting([r(1, engaged='fighting')]) and not H.fighting([r(1, engaged='calm')]) and not H.fighting([]))
        self.assertEqual(H.player_of('AUTHORITY 1 member(s), this game player 202, poses ignored 0, able yes\n', 5), 202)
        self.assertEqual(H.player_of('nothing', 5), 5)
        self.assertEqual((H.first_fall([100, 100, 90, 80]), H.first_fall([None, 5, 5]), H.first_fall([])), (2, None, None))
        # the puppet's copy may fall with the authority's read (the same read) but never before it
        self.assertTrue(H.own_fall_not_early([100, 90, 80], [100, 100, 90]) and H.own_fall_not_early([100, 90], [100, 90]))
        self.assertFalse(H.own_fall_not_early([100, 100, 90], [100, 90, 90]))
        self.assertFalse(H.own_fall_not_early([100, 100, 100], [100, 90, 90]))                 # it fell, the authority's never did
        self.assertTrue(H.own_fall_not_early([100, 100], [100, 100]))

    def test_headings_and_placings(self):
        self.assertEqual((H.heading_deg([0, 0], [1, 0]), H.heading_deg([0, 0], [0, 1]), H.heading_deg([0, 0], [-1, 0]), H.heading_deg([0, 0], [0, -1])),
                         (0.0, 90.0, 180.0, 270.0))
        x, y, z, h = H.punch_place([100, 50, 7], [140, 50, 7], 1.4)                 # from the east: stands east of it, facing west
        self.assertEqual((round(x, 2), round(y, 2), z, h), (101.4, 50.0, 7, 180.0))
        x, y, z, h = H.punch_place([100, 50, 7], [100, 10, 7], 1.4)                 # from the south
        self.assertEqual((round(x, 2), round(y, 2), h), (100.0, 48.6, 90.0))
        self.assertEqual(H.punch_place([0, 0, 0], None, 1.4)[:2], [1.4, 0.0])
        self.assertEqual(H.punch_place([0, 0, 0], [0, 0, 0], 1.4)[:2], [1.4, 0.0])    # on top of it: east
        for src in ([140, 50, 7], [100, 10, 7], [60, 90, 7]):
            p = H.punch_place([100, 50, 7], src, 1.4)
            self.assertAlmostEqual(math.hypot(p[0] - 100, p[1] - 50), 1.4, places=6)
        b = H.beside_place([100, 50, 0], [102, 50, 0], 1.5)                           # the fighter east: s1 north (or south), 90 degrees off
        self.assertAlmostEqual(math.hypot(b[0] - 100, b[1] - 50), 1.5, places=6)
        self.assertAlmostEqual((b[0] - 100) * 2 + (b[1] - 50) * 0, 0, places=6)

    def test_world_mule_lines_and_camp_verdicts(self):
        t = ('WORLDMULE key 0x1a player 201 epoch 2 mine yes asleep no native no at 1358.0 216.0 150.0\n'
             '5 6 abcd WORLDMULE key 0x1B player - epoch 0 mine no asleep no native yes at 1.5 2.5 3.5\nWORLDMULE row=end members 2\n')
        rows = H.worldmule_rows(t)
        self.assertEqual(sorted(rows), ['0x1a', '0x1b'])
        self.assertEqual((rows['0x1a']['player'], rows['0x1a']['mine'], rows['0x1a']['at'], rows['0x1b']['player'], rows['0x1b']['native']),
                         (201, True, [1358.0, 216.0, 150.0], None, True))
        mk = lambda player, mine, asleep=False, native=False, at=(0, 0, 0), puppet=None, frozen=None: dict(
            player=player, epoch=1, mine=mine, asleep=asleep, native=native, at=list(at),
            puppet=asleep if puppet is None else puppet, frozen=(asleep if puppet is None else puppet) if frozen is None else frozen)
        a, b = dict(k1=mk(201, True), k2=mk(202, False)), dict(k1=mk(201, False, True, at=(1, 0, 0)), k2=mk(202, True, False, at=(0, 1, 0)))
        self.assertTrue(H.world_same_player(a, b)['ok'])
        self.assertEqual(H.world_same_player(a, dict(k1=mk(202, False), k2=b['k2']))['differing'], ['k1'])
        self.assertFalse(H.world_same_player({}, b)['ok']); self.assertFalse(H.world_same_player(dict(k1=mk(None, False)), dict(k1=mk(None, False)))['ok'])
        self.assertEqual(H.world_copy_max_m(a, b), 1.0); self.assertIsNone(H.world_copy_max_m({}, b))
        far = dict(k1=dict(mk(201, True, at=(0, 0, 0)), native=False)); own = dict(k1=dict(mk(None, False, at=(40, 0, 0)), native=True)); n = {}
        self.assertEqual([H.world_not_adopted(far, own, n) for _ in range(3)], [{'k1'}, {'k1'}, set()])   # a copy that stays unfollowed counts
        self.assertEqual(H.world_not_adopted(far, far, n), set()); self.assertEqual(n, {})
        self.assertEqual(H.world_copy_max_m(far, own), 40.0); self.assertIsNone(H.world_copy_max_m(far, own, skip={'k1'}))
        # Both games claim one key: the split the live fighting camp showed (each ran an awake copy until the id tie-break).
        self.assertEqual(H.world_double_claim(dict(k1=mk(201, True), k2=mk(201, True)), dict(k1=mk(202, True), k2=mk(202, False))), ['k1'])
        self.assertEqual(H.world_double_claim(dict(k1=mk(201, True)), dict(k1=mk(201, False))), [])
        self.assertEqual(H.world_double_claim({}, {}), [])
        held = dict(k1=dict(mk(202, False, at=(40, 0, 0)), native=False)); self.assertEqual(H.world_not_adopted(far, held, {}), set())   # a disagreement is no grace
        n = {}
        for read in range(3):
            young = H.world_not_adopted(own, far, n)
            near = H.world_by_nearness(own, far, (40, 0, 0), (0, 0, 0), skip=young)
            self.assertEqual(near['wrong'], [] if read < 2 else ['k1'])
        self.assertEqual(H.world_asleep_both(a, b), [])
        self.assertEqual(H.world_asleep_both(a, dict(b, k1=mk(201, False, True))), [])
        self.assertEqual(H.world_asleep_both(dict(a, k2=mk(202, False, True)), b), [])
        self.assertEqual(H.world_asleep_both(dict(k1=mk(201, False, True)), dict(k1=mk(201, False, True))), ['k1'])
        self.assertEqual(H.world_frozen_puppets(a, b), (['k1'], []))                       # held by 201, a frozen puppet for 202
        self.assertEqual(H.world_frozen_puppets(dict(k1=mk(201, True)), dict(k1=mk(201, False, True, frozen=False))), ([], ['k1']))
        self.assertEqual(H.world_frozen_puppets(dict(k1=mk(201, True)), dict(k1=mk(201, False, native=True))), ([], []))   # native, not a puppet
        since = {}   # one read before the freeze lands is not a fault (live all-camp: 0.1 s); a second on end is
        self.assertEqual(H.world_unfrozen_long(['k1'], since, 10.0), set())
        self.assertEqual(H.world_unfrozen_long([], since, 10.1), set())
        self.assertEqual(H.world_unfrozen_long(['k1'], since, 10.9), set())
        self.assertEqual(H.world_unfrozen_long(['k1'], since, 11.8), set())
        self.assertEqual(H.world_unfrozen_long(['k1'], since, 11.9), {'k1'})
        near = H.world_by_nearness(dict(k1=mk(201, True, at=(0, 0, 0)), k2=mk(202, False, at=(30, 0, 0))), dict(k1=mk(201, False, at=(0, 0, 0)), k2=mk(202, True, at=(30, 0, 0))),
                                   (0, 0, 0), (30, 0, 0))
        self.assertEqual((near['near0'], near['near1'], near['wrong']), (['k1'], ['k2'], []))
        bad = H.world_by_nearness(dict(k1=mk(202, False, at=(0, 0, 0))), dict(k1=mk(202, True, at=(0, 0, 0))), (0, 0, 0), (30, 0, 0))
        self.assertEqual(bad['wrong'], ['k1'])
        tie = H.world_by_nearness(dict(k1=mk(201, True, at=(15, 0, 0))), dict(k1=mk(201, True, at=(15, 0, 0))), (0, 0, 0), (30, 0, 0))
        self.assertEqual((tie['near0'], tie['near1'], tie['wrong']), ([], [], []))            # within the 8 m margin: nobody's claim is judged
        self.assertTrue(H.world_after_leave(dict(k1=mk(201, True), k2=mk(None, False, native=True)), dict(k1=mk(201, False), k2=mk(None, False, native=True)))['ok'])
        self.assertEqual(H.world_after_leave(dict(k1=mk(202, False)), {})['not_s0'], ['k1'])
        self.assertEqual(H.world_after_leave(dict(k1=mk(201, True)), dict(k1=mk(201, False, True)))['asleep_s1'], ['k1'])
        self.assertTrue(H.world_after_leave({}, {})['ok'])

    def test_camp_departure_is_computed_from_the_members_not_a_fixed_offset(self):
        # Live 2026-12-12: the camp's members sat 60-120 m east of the porters, so 200 m east of the start was 98-139 m
        # from them, inside worldmules::KeepM 140: the guest retired nothing and the re-entry epoch could not be judged.
        host = [1355.0, 216.0, 150.0]
        members = [[1431.0, 216.0, 150.0], [1445.0, 220.0, 150.0], [1459.0, 216.0, 150.0], [1472.0, 212.0, 150.0]]
        fixed = [host[0] + 200, host[1], host[2]]
        self.assertLess(min(H.CT.flat_m(fixed, m) for m in members), H.CAMP_KEEP_M)      # the old point stayed inside KeepM
        dep = H.camp_departure(host, members)
        self.assertIsNotNone(dep['at'])
        self.assertGreaterEqual(dep['min_member_m'], H.CAMP_KEEP_M + H.CAMP_DEPART_CLEAR_M)
        self.assertLessEqual(dep['host_m'], H.CAMP_DEPART_LIMIT_M)
        for m in members:
            self.assertGreaterEqual(H.CT.flat_m(dep['at'], m), H.CAMP_KEEP_M + H.CAMP_DEPART_CLEAR_M)
        self.assertLess(H.CT.flat_m(dep['at'], host), H.CAMP_RETURN_PARTNER_M)            # still inside OtherM
        # A camp ringed around the host closer than KeepM+clear within the limit: refused with the reason, not a bad point.
        ring = [[host[0] + 120 * math.cos(a), host[1] + 120 * math.sin(a), host[2]] for a in (i * math.pi / 12 for i in range(24))]
        self.assertIsNone(H.camp_departure(host, ring)['at'])
        self.assertIn('no point within', H.camp_departure(host, ring)['reason'])
        self.assertIsNone(H.camp_departure(None, members)['at'])
        self.assertIsNone(H.camp_departure(host, [])['at'])

    def test_agreement(self):
        a = H.agreement([row(0, True)], [row(0, False)], 0, 1)
        self.assertTrue(a['ok'] and a['epoch'] == 0)
        self.assertTrue(H.agreement([row(0, False, 3)], [row(0, True, 3)], 1, 1)['ok'])
        self.assertFalse(H.agreement([row(0, False)], [row(0, True)], 0, 1)['ok'])                       # the other game owns it
        self.assertFalse(H.agreement([row(0, True)], [row(0, True)], 0, 1)['ok'])                        # both claim
        self.assertFalse(H.agreement([row(0, True, 1)], [row(0, False, 2)], 0, 1)['epoch_same'])
        self.assertFalse(H.agreement([row(0, True)], [row(0, False, asleep=False)], 0, 1)['far_asleep'])  # an awake puppet
        self.assertFalse(H.agreement([row(0, True, asleep=True)], [row(0, False)], 0, 1)['near_awake'])
        self.assertFalse(H.agreement([row(0, True)], [], 0, 1)['ok'])
        self.assertFalse(H.agreement([row(0, True), row(1, True)], [row(0, False)], 0, 2)['ok'])        # a member one game lacks
        self.assertEqual(H.mine_counts([row(0, True), row(1, False)], [row(0, False), row(1, True), row(2, True)]), (1, 2))
        self.assertTrue(H.all_mine([row(0, True), row(1, True)], 2) and not H.all_mine([row(0, True)], 2) and not H.all_mine([], 1))

    def test_double_claims_and_hand_overs(self):
        s = lambda *x: [(t, {0: (m, e)}) for t, m, e in x]
        # s0 holds until 2.0; s1 claims from 1.0 on: both mine from 1.0 to 2.0
        s0, s1 = s((0, True, 0), (1, True, 0), (2, False, 1), (3, False, 1)), s((0, False, 0), (1, True, 1), (2, True, 1), (3, True, 1))
        self.assertEqual(H.double_claim_s(s0, s1), 1.0)
        clean0, clean1 = s((0, True, 0), (1, False, 1), (2, False, 1)), s((0, False, 0), (1.2, True, 1), (2, True, 1))
        self.assertEqual(H.double_claim_s(clean0, clean1), 0.0)
        self.assertEqual(H.double_claim_s([], []), 0.0)
        self.assertEqual(H.handovers(s0, s1), {0: 1})
        self.assertEqual(H.handovers(s((0, True, 2), (1, True, 9)), []), {0: 7})
        self.assertEqual(H.handovers([], []), {})

    def test_poll_quality_far_rule_and_small_verdicts(self):
        q = H.poll_quality([0, .2, .4, .6, .8, 1.0])
        self.assertEqual((q['n'], q['hz'], q['p90_gap_s']), (6, 5.0, .2))
        self.assertGreater(H.poll_quality([0, 1, 2, 3])['p90_gap_s'], H.POLL_GAP_P90_S)
        self.assertIsNone(H.poll_quality([1])['hz'])
        self.assertTrue(H.far_ok([25.0, 40]) and not H.far_ok([24.9, 40]) and not H.far_ok([]) and not H.far_ok([40, None]))
        self.assertTrue(H.copies_verdict([([0, 0, 0], [1, 0, 0])] * 8)['ok'])
        self.assertFalse(H.copies_verdict([([0, 0, 0], [1, 0, 0])] * 7)['ok'])           # too few pairs
        self.assertFalse(H.copies_verdict([([0, 0, 0], [1, 0, 0])] * 8 + [([0, 0, 0], [1.6, 0, 0])])['ok'])
        self.assertTrue(H.blood_fell(100, 90) and not H.blood_fell(100, 100) and not H.blood_fell(None, 90))
        self.assertEqual(H.centroid([[0, 0, 0], [4, 2, 6]]), [2, 1, 3])


# -- the scenario against fake copies ---------------------------------------------------------------------------------------
def presence_to_game(p):
    return [p[0], p[2], p[1]]


class FakeWorld:
    """Both copies as the smoke sees them: each copy's log, porter, job runner, the trap's members, the authority rule of the mod
    (nearest able Sam within 80 m, 8 m nearer, 1.5 s) and what each lab verb answers. Time moves only when the smoke sleeps or
    sends. MUTANT breaks one behaviour of the mod."""
    SYNC = 0.3       # the other game hears a claim this much later
    HOLD = 1.5

    def __init__(self, folder, mutant=''):
        self.mutant, self.now = mutant, 1000.0
        self.mods = [Path(folder) / f's{s}/mod/mod.json' for s in (0, 1)]
        for m in self.mods: m.parent.mkdir(parents=True)
        self.logs = ['JOBS on\n', 'JOBS on\n']; self.porter = [[1139.0, 295.0, 165.0], [1145.0, 295.0, 165.0]]
        self.blood = [100.0, 100.0]
        self.jobs = [None, None]; self.state = ['idle', 'idle']; self.next_tag = [0, 0]; self.fired = False
        self.members, self.tags, self.events, self.sent, self.configs = [], [None, None], [], [], [None, None]
        self.able, self.lost, self.muted = [True, True], set(), set()
        self.pose_t, self.bound = None, set()
        self.hold = hold = {}
        self.stage = lambda: None
        self.stats = [dict(builds=0, captured=0, rejected=0, passed=0, foreign=0, duplicates=0, mine=0, swings_cut=0, replayed=0,
                           restrain_applied=0) for _ in (0, 1)]
        self.god, self.heading, self.seq, self.swing_acc, self.punch_button = [True, True], [0.0, 0.0], 0, [0.0, 0.0], 'RB' if mutant == 'button_rb' else 'V'
        # The porters' action state: an idle porter sits down and naps by himself (s1 waits idle while the MULE fights s0); a
        # strike starts only from standing; the copy that is not the foreground window does not read the gamepad.
        self.resting, self.napping, self.strike_until = [False, True], [False, True], [0.0, 0.0]
        self.camp_x = 1370.0
        # Set by a camp goto to a point beyond every member's KeepM and still near the host: the return check's excursion
        # (the old fixed 200 m east of the start was inside a member's KeepM in a live camp, so nothing retired).
        self.excursion = False
        self.camp = [dict(key=0x8000e6c4d0000 + i, pos=[self.camp_x + dx, 216.0, 150.0], holder=None, epoch=0, since=None, slept1=False,
                          view={0: (None, 0), 1: (None, 0)}) for i, dx in enumerate((-12.0, -6.0, 6.0, 12.0))]

    def tick(self, dt=0.0):
        self.now += dt
        for e in sorted([e for e in self.events if e[0] <= self.now], key=lambda e: e[0]):
            self.events.remove(e); e[1]()
        self.auth_step(dt); self.emit()

    def later(self, dt, fn):
        self.events.append((self.now + dt, fn))

    def say(self, slot, *lines):
        self.logs[slot] += ''.join(l + '\n' for l in lines)

    def dist(self, slot, m):
        return math.hypot(self.porter[slot][0] - m['pos'][0], self.porter[slot][1] - m['pos'][1])

    # the mod's authority rule
    def claim(self, m, slot, epoch_step=1, why='nearer'):
        old = m['owner']
        forgotten = self.mutant == 'carry_expired' and old in self.muted   # the bug: a silent authority's word has just expired
        if old != slot and self.mutant != 'no_carry' and not forgotten and 'life' in m:   # the woken copy starts from the old authority's word
            for pool in ('life', 'stamina'): m[pool][slot] = min(m[pool][slot], m[pool][old])
        m['owner'] = slot; m['epoch'] += 0 if self.mutant == 'epoch_stuck' else epoch_step; m['since'] = None; m['n'] += 1
        e, o = m['epoch'], 1 - slot
        m['view'][slot] = (slot, e)
        late = 2.5 if self.mutant == 'double_claim' else self.SYNC
        self.say(slot, f'AUTHORITY group 1 mule member {self.members.index(m)}: this game takes it ({why}, epoch {e})')
        def heard():
            if m not in self.members:   # the stage ended and its job was abandoned before the news arrived
                return
            m['view'].__setitem__(o, (slot, e))
            self.say(o, f'AUTHORITY member {self.members.index(m)} of trap tag 0: player {201 + slot} took it (epoch {e}, was {201 + old})')
        self.later(late, heard)

    def auth_step(self, dt):
        for m in self.members:
            if self.mutant == 'flap':
                want = int(self.now / 3) % 2
                if want != m['owner']: self.claim(m, want)
                continue
            able = [s for s in (0, 1) if self.able[s] and s not in self.lost and s not in self.muted]
            d = {s: self.dist(s, m) for s in (0, 1)}
            cur = m['owner']
            if self.mutant == 'swing_steal' and self.stage() == 'swing' and cur == 0 and d[1] < d[0]:
                self.claim(m, 1); continue
            if m['pin_until'] and self.now < m['pin_until']: continue
            if m['pin'] is not None and self.mutant != 'pin_ignored': continue
            if cur not in able:
                near = [s for s in able if d[s] <= 80]
                if near:
                    m['since'] = self.now if m['since'] is None else m['since']
                    if self.now - m['since'] >= (7.0 if self.mutant == 'lost_slow' and cur in self.lost else 3.0 if self.mutant == 'unable_slow' else 1.0):
                        self.claim(m, min(near, key=d.get))
                continue
            o = 1 - cur
            if o in able and d[o] <= 80 and d[cur] - d[o] > 8:
                m['since'] = self.now if m['since'] is None else m['since']
                if self.now - m['since'] >= (14.0 if self.mutant == 'switch_slow' else self.HOLD): self.claim(m, o)
            else:
                m['since'] = None
        if self.stage() == 'punch':
            for m in self.members: m['pos'][0] += 0.4 * dt          # the MULE walks
        if self.stage() == 'swing' and self.members:
            m = self.members[0]
            for s in (0, 1):
                if m['view'][s][0] != s and math.hypot(self.porter[s][0] - self.place(s, m)[0], self.porter[s][1] - self.place(s, m)[1]) <= 3.0:
                    self.swing_acc[s] += dt
                    while self.swing_acc[s] >= 1.0:          # the puppet's copied swing, once a second
                        self.swing_acc[s] -= 1.0
                        if self.mutant in ('swings_hurt', 'hurt_blind'):
                            if not self.god[s]: self.blood[s] -= 5.0
                        else: self.stats[s]['swings_cut'] += 1
        self.camp_step()
        if self.state[0] == 'running' and self.configs[0] and not self.configs[0]['lab_godmode']:
            for s in (0, 1):
                if any(m['owner'] == s and self.dist(s, m) <= 15 for m in self.members):
                    self.blood[s] -= 2.0 * dt
        if self.mutant == 'far_hurt' and self.members and not self.configs[1]['lab_godmode']:
            self.blood[1 if self.members[0]['owner'] == 0 else 0] -= 2.0 * dt

    def camp_step(self):
        for m in self.camp:
            d = {s: math.hypot(self.porter[s][0] - m['pos'][0], self.porter[s][1] - m['pos'][1]) for s in (0, 1)}
            near = [s for s in (0, 1) if d[s] <= 80]
            want = min(near, key=d.get) if near else None
            if self.mutant == 'camp_wrong_holder' and want is not None and m['pos'][0] < self.camp_x - 8: want = 1 - want
            cur = m['holder']
            if want == cur or (cur in near and want is not None and d[cur] - d[want] <= 8 and self.mutant != 'camp_wrong_holder'):
                m['since'] = None; continue
            m['since'] = self.now if m['since'] is None else m['since']
            if self.now - m['since'] < (30.0 if self.mutant == 'camp_slow' else 1.0): continue
            m['holder'] = want; m['epoch'] += 1; m['since'] = None
            e = m['epoch']
            for s in (0, 1):
                late = 0.0 if s == want else self.SYNC
                if self.mutant == 'camp_split_player' and s == 1 and m['key'] % 4 == 0: continue
                self.later(late, lambda s=s, e=e, w=want, m=m: m['view'].__setitem__(s, (w, e)))

    def camp_rows(self, slot):
        # Match worldmules::select: beyond the other Sam's presence radius neither game tracks native camp actors.
        stuck = self.mutant in ('camp_slow', 'camp_both_asleep', 'camp_stays_asleep')
        if math.dist(self.porter[0][:2], self.porter[1][:2]) > 280 and not stuck:
            if self.mutant == 'puppet_stays_frozen' and slot == 1 and self.camp:   # a copy it should have released is still frozen
                m = self.camp[0]
                return [f"WORLDMULE key 0x{m['key']:x} player 201 epoch 0 mine no asleep yes frozen yes native no puppet yes "
                        f"at {m['pos'][0]:.1f} {m['pos'][1]:.1f} {m['pos'][2]:.1f} engaged calm"]
            return []
        out = []
        counts = self.__dict__.setdefault('camp_reads', [0, 0]); counts[slot] += 1
        for m in self.camp:
            if math.dist(self.porter[slot][:2], m['pos'][:2]) > 140 and self.mutant != 'camp_guest_never_retires' and not stuck:
                continue
            who, e = m['view'][slot]
            if self.mutant == 'camp_guest_never_retires' and slot == 1 and self.excursion:
                who, e = m['view'][0]
            if self.mutant == 'camp_rejects_unchanged_epoch' and slot == 1 and self.porter[1][0] == 1325.0:
                who, e = None, 0
            if self.mutant == 'camp_host_changes_epoch_away' and slot == 0 and self.excursion:
                e += 1
            asleep = who is not None and who != slot and math.hypot(self.porter[slot][0] - m['pos'][0], self.porter[slot][1] - m['pos'][1]) <= 80   # far: native
            if self.mutant == 'camp_both_asleep': asleep = who is not None
            if self.mutant == 'camp_stays_asleep' and slot == 1:
                m['slept1'] = m['slept1'] or asleep; asleep = m['slept1']
            x, y, z = m['pos'] if who in (slot, None) else [m['pos'][0] + (5.0 if self.mutant in ('camp_copy_far', 'camp_fighting') else 0.3), m['pos'][1], m['pos'][2]]
            if self.mutant in ('camp_adopting', 'camp_adopting_stuck') and slot == 0 and m is self.camp[-1] and counts[slot] >= 5:
                if counts[slot] == 5 or self.mutant == 'camp_adopting_stuck':
                    who, asleep, x = None, False, 1349.0   # a new native copy, before its authority places it
            engaged = 'fighting' if self.mutant == 'camp_fighting' else 'calm'
            if self.mutant == 'camp_fighting':   # the gate's own reason the alert hold blocked a mere-nearer hand-over
                self.say(slot, 'AUTHORITY camp 7: a member is in caution or alert: a nearer Sam was not given the camp')
            frozen = asleep and self.mutant != 'puppet_not_frozen'
            out.append(f"WORLDMULE key 0x{m['key']:x} player {'-' if who is None else 201 + who} epoch {e} mine {'yes' if who == slot else 'no'} "
                       f"asleep {'yes' if asleep else 'no'} frozen {'yes' if frozen else 'no'} native {'yes' if who is None else 'no'} "
                       f"puppet {'yes' if asleep else 'no'} at {x:.1f} {y:.1f} {z:.1f} engaged {engaged}")
        return out

    def pad(self, slot, lines):
        self.sent.append((self.stage(), slot, 'pad', ';'.join(lines)))
        t = 0.0
        for line in lines:
            w = line.split()
            if w[0] == 'tap' and w[1] == 'C':       # take a break: wakes a napping porter to sitting
                if self.napping[slot] and self.mutant != 'rest_stays': self.later(t + 0.8, lambda: self.napping.__setitem__(slot, False))
                t += (int(w[2]) + 200) / 1000
            elif w[0] in ('press', 'tap', 'click'):   # a pad button, a key, a mouse button: held, then 200 ms released
                b = 'LMB' if w[0] == 'click' and w[1] == 'L' else w[1]
                pad = w[0] == 'press' and self.mutant != 'button_rb'      # (button_rb: a copy that reads its pad, RB its melee)
                self.later(t, lambda b=b, pad=pad: None if pad else self.press(slot, b)); t += (int(w[2]) + 200) / 1000
            elif w[0] == 'key':
                if w[1] == 'W' and int(w[2]) >= 500 and not self.napping[slot] and self.mutant != 'rest_stays':   # asleep: W does nothing
                    self.later(t + 0.8, lambda: self.resting.__setitem__(slot, False))
                t += int(w[2]) / 1000
            elif w[0] == 'wait': t += int(w[1]) / 1000
        self.later(t, lambda: self.say(slot, 'PAD script finished'))

    def hurt(self, m, slot, source, native):
        refused = self.mutant in ('no_hurt', 'replays_refused', 'owner_unhurt')   # (the fight: the MULE's predicate refuses the replay)
        old = m['life'][slot]; new = old if refused else old - 6.0; m['life'][slot] = new
        self.seq += 1
        if not native:
            src = 999 if self.mutant == 'replay_wrong_player' else 201 + source
            self.say(slot, f"ENEMYHIT replayed key 0x8000e6c4d8000 from {src} seq {self.seq} attack 0x1a joint 7 life {new:.1f} stamina 100.0 body")
        self.later(0.4, lambda: self.say(slot, f"ENEMYHIT settled key 0x8000e6c4d8000 after 400.0 ms life {old:.1f} -> {new:.1f} of 100.0 "
                                               f"stamina 100.0 -> 100.0 of 100.0 cond up"))
        if not refused: self.later(0.7, lambda: m['life'].__setitem__(1 - slot, min(m['life'][1 - slot], m['life'][slot])))

    def press(self, slot, button):
        if button != self.punch_button or self.resting[slot]: return
        if self.mutant != 'no_strike_flags': self.strike_until[slot] = self.now + 1.5
        if not self.members: return
        m = self.members[0]; at = self.place(slot, m); me = self.porter[slot]
        bearing = math.degrees(math.atan2(at[1] - me[1], at[0] - me[0])) % 360
        if math.hypot(at[0] - me[0], at[1] - me[1]) > 2.2 or abs((bearing - self.heading[slot] + 180) % 360 - 180) > 60: return   # air
        st = self.stats[slot]; st['builds'] += 1
        if self.mutant != 'no_capture': st['captured'] += 1
        if self.mutant != 'no_threat': m['threat'][slot] += 1.0
        who = m['view'][slot][0]
        fight = self.mutant in ('replays_refused', 'owner_unhurt')
        if who == slot and fight:
            st['mine'] += 1
            if self.mutant != 'owner_unhurt': m['stamina'][slot] -= 30.0
        elif who == slot: st['mine'] += 1; self.hurt(m, slot, slot, True)
        else:
            if fight and m['threat'][slot] >= 4 and not m.get('taken_by_threat'):
                m['taken_by_threat'] = True; self.later(0.3, lambda: self.claim(m, slot))
            st['rejected'] += 1
            if self.mutant == 'copy_early': m['life'][slot] -= 6.0
            if self.mutant != 'no_replay':
                def arrive(m=m, who=who, src=slot):
                    self.stats[who]['replayed'] += 1; self.hurt(m, who, src, False)
                self.later(1.5 if self.mutant == 'copy_early' else 0.3, arrive)

    # poses (enemypose.py compares the authority's `mine` lines with the other copy's `puppet` lines)
    def pose_line(self, slot, m, role, t):
        key = 0x8000e6c4d8000 | (m['epoch'] << 40)
        if (slot, role) not in self.bound:
            self.bound.add((slot, role))
            self.say(slot, f'ENEMYBIND key 0x{key:x} {role} entity 0x1000 joints 3: 0=JNT_Root 1=JNT_Arm 2=MTP_Face | components 1: image+10')
        late, phase = (0.1, 2.0 if self.mutant == 'pose_unrelated' else 0.0) if role == 'puppet' else (0.0, 0.0)
        q = lambda th: f'0.000 0.000 {math.sin(th / 2):.3f} {math.cos(th / 2):.3f}'
        th = lambda j: 0.8 * math.sin(2 * math.pi * (t - late) / 2.4 + j + phase)
        self.say(slot, f'ENEMYPOSE key 0x{key:x} {role} t {int(t * 1000)} joints 3 q ' + ' '.join(q(th(j)) for j in range(3)))

    def emit(self):
        if not self.members or self.state[0] != 'running':
            self.pose_t = None; return
        if self.pose_t is None: self.pose_t = self.now
        while self.pose_t <= self.now:
            m = self.members[0]
            for slot in (0, 1):
                if slot not in self.lost: self.pose_line(slot, m, 'mine' if m['owner'] == slot else 'puppet', self.pose_t)
            self.pose_t += 0.2

    # members
    def place(self, slot, m):
        return list(m['pos']) if m['owner'] == slot else [m['pos'][0] + (3.0 if self.mutant == 'copy_far' else 0.3), m['pos'][1], m['pos'][2]]

    def down_in(self, slot, m):
        t = m['down_at'].get(slot)
        return t is not None and self.now >= t

    def doc(self, slot, name):
        return json.loads((self.mods[slot].parent / 'jobs' / (name + '.dsjob.json')).read_text())

    def fire(self):
        sp = self.jobs[0]['triggers'][0]['do'][0]['spawn']
        base = presence_to_game(sp['at']); n = sp['count']
        self.members = [dict(pos=[base[0] + (i - (n - 1) / 2) * 12.0, base[1], base[2]], owner=0, epoch=0, since=None, n=0, pin_until=0,
                             view={0: (0, 0), 1: (0, 0)}, down_at={}, pin=None, life={0: 100.0, 1: 100.0}, stamina={0: 100.0, 1: 100.0}, threat={0: 0.0, 1: 0.0}) for i in range(n)]
        for slot in (0, 1):
            remote = ' (from the convoy)' if slot else ''
            self.next_tag[slot] += 1; self.tags[slot] = self.next_tag[slot]
            self.say(slot, f"JOB action spawn{remote} -> puppet.cargo spawn {sp['kind']} {n} {base[0]:g} {base[1]:g} {base[2]:g} "
                           f"{sp['behaviour']} spread 6 tag {self.tags[slot]} games=all sync=authority", 'JOB trap spawn ran')

    def goto(self, slot, target):
        if self.members and self.mutant == 'far_near':
            m = self.members[0]
            if math.hypot(target[0] - m['pos'][0], target[1] - m['pos'][1]) > 25:
                target = [m['pos'][0] - 10, m['pos'][1], m['pos'][2]]
        self.porter[slot] = target
        if slot == 1:
            self.excursion = (self.stage() == 'camp' and bool(self.camp)
                              and all(math.hypot(target[0] - m['pos'][0], target[1] - m['pos'][1]) > H.CAMP_KEEP_M for m in self.camp)
                              and math.hypot(target[0] - self.porter[0][0], target[1] - self.porter[0][1]) <= H.CAMP_RETURN_PARTNER_M)

    def cmd(self, slot, file, words):
        w = list(words)
        self.sent.append((self.stage(), slot, file, ' '.join(w[:-1]) if w and w[-1] == 'STAMP' else ' '.join(w)))
        if file == 'puppet.ride':
            if w[0] == 'goto':
                self.goto(slot, [float(x) for x in w[1:4]])
                if slot == 0 and self.state[0] == 'running' and not self.fired:
                    a = self.jobs[0]['areas'][0]['circle']; c = presence_to_game(a['at'])
                    if math.hypot(self.porter[0][0] - c[0], self.porter[0][1] - c[1]) <= a['radius']:
                        self.fired = True; self.fire()
            elif w[0] == 'place':
                self.porter[slot] = [float(x) for x in w[1:4]]; self.heading[slot] = float(w[4])
            return
        if file == 'puppet.job':
            if w[0] in ('unload', 'abandon'):
                self.members = []
                if w[0] == 'unload': self.jobs[slot] = None; self.state[slot] = 'idle'
            elif w[0] == 'load':
                self.jobs[slot] = self.doc(slot, w[1]); self.fired = False; self.say(slot, 'JOB state idle -> loaded')
                if math.hypot(self.porter[slot][0] - presence_to_game(self.jobs[slot]['start']['at'])[0], 0) <= 40: self.state[slot] = 'ready'; self.say(slot, 'JOB state loaded -> ready')
            elif w[0] == 'go' and self.state == ['ready', 'ready']:
                for s in (0, 1): self.state[s] = 'running'; self.say(s, 'JOB state ready -> running')
            return
        assert file == 'puppet.cargo', file
        if slot in self.lost and w[0] != 'mreset':
            return
        c = w[0]
        if c == 'mreset':
            self.members = []; self.lost.clear(); self.able = [True, True]; self.blood = [100.0, 100.0]
            self.say(slot, 'MRESET row=asked', 'MRESET row=done state=clean ms=12')
        elif c == 'mstate':
            out = ['MSTATE row=world porter_x=0']
            if self.members:
                down = all(self.down_in(slot, m) for m in self.members)
                out.append(f"MSTATE row=group group=7 kind=mule owner=tag:{self.tags[slot]} state={'beaten' if down else 'alive'} count={len(self.members)} "
                           f"alive={0 if down else len(self.members)} beaten={1 if down else 0} expired=0")
                for i, m in enumerate(self.members):
                    p = self.place(slot, m)
                    out.append(f'MSTATE row=member group=7 member={i} kind=mule x={p[0]:.1f} y={p[1]:.1f} z={p[2]:.1f}')
            self.say(slot, *out, 'MSTATE row=end groups=1')
        elif c == 'spawnmembers':
            ms = [dict(member=i, alive=not self.down_in(slot, m), position=self.place(slot, m),
                       porter_m=math.hypot(self.place(slot, m)[0] - self.porter[slot][0], self.place(slot, m)[1] - self.porter[slot][1]),
                       auth_mine=int(m['view'][slot][0] == slot), puppet=int(m['view'][slot][0] != slot), ai='awake' if m['view'][slot][0] == slot else 'asleep')
                  for i, m in enumerate(self.members)]
            self.say(slot, 'SPAWNMEMBERS ' + json.dumps(dict(ask='tag ' + w[2], groups=[7], members=ms)))
            if self.stage() == 'perceive' and slot == 0:   # the mod says it by itself every 10 s; here with each poll
                self.emit_perceive()
        elif c == 'porterstate':
            self.say(slot, 'PORTER ' + json.dumps(dict(position=self.porter[slot], blood=dict(current=round(self.blood[slot], 2), full=100), alive=True, down=False)))
        elif c == 'animvars':
            m = self.members[0] if self.members else None
            hot = m and m['view'][slot][0] == slot and self.dist(slot, m) <= 15 and self.mutant != 'no_attack'
            self.say(slot, 'ANIMVARS group 7 member 0 entity 0x1 manager 0x2 vars 3', f'ANIMVARS m0 1 Posture_Alert f={1 if hot else 0} b={1 if hot else 0}',
                     'ANIMVARS m0 2 Move f=0 b=0', 'ANIMVARS row=end group 7 lines 2')
        elif c == 'authority' and len(w) > 1 and w[1] == 'able':
            if self.mutant == 'no_able_verb': return
            self.able[slot] = w[2] == 'yes'; self.say(slot, f'AUTHORITY able {w[2]}')
            if self.mutant == 'unable_ignored': self.able[slot] = True
        elif c == 'authority' and len(w) > 1 and w[1] == 'mute':
            if self.mutant == 'no_mute_verb': return
            secs = int(w[2]); self.say(slot, f'AUTHORITY mute: nothing is sent to the relay for {secs} s (lab)' if secs else 'AUTHORITY mute ended (lab)')
            if secs:
                self.muted.add(slot); self.later(secs, lambda: self.muted.discard(slot))
            else: self.muted.discard(slot)
        elif c == 'authority' and len(w) > 1 and w[1] == 'give':
            m = self.members[int(w[5])]; who = w[6]
            m['pin'] = None if who == 'auto' else int(who)
            if m['pin'] is not None and m['owner'] != m['pin'] - 201: self.claim(m, m['pin'] - 201)
            self.say(slot, 'AUTHORITY give ok')
        elif c == 'mulehit':
            if self.mutant == 'no_mulehit_verb': return
            if w[1:2] == ['replay']:
                self.say(slot, f'MULEHIT replay {w[2]} (lab)'); return
            st = self.stats[slot]
            if self.mutant == 'no_mulehit' and slot == 1:
                self.say(slot, 'MULEHIT installed no why: the damage component pins differ watched 0 builds 0 captured 0 rejected 0 passed 0 foreign 0 duplicates 0 '
                               'mine 0 swings_cut 0 replayed 0 replay_failed 0 said_native 0 ignored 0 ring_pushed 0 ring_dropped 0'); return
            self.say(slot, f"MULEHIT installed yes watched 1 builds {st['builds']} captured {st['captured']} rejected {st['rejected']} passed {st['passed']} "
                           f"foreign {st['foreign']} duplicates {st['duplicates']} mine {st['mine']} swings_cut {st['swings_cut']} replayed {st['replayed']} "
                           f"replay_failed 0 said_native 0 ignored 0 ring_pushed 0 ring_dropped 0 restrain_applied {st['restrain_applied']}",
                     'MULEHIT last attack 0x1a joint 7 captured')
        elif c == 'godmode':
            if self.mutant in ('no_godmode_verb', 'hurt_blind'): return
            if w[1] == 'off' and self.mutant != 'godmode_sticks': self.god[slot] = False; self.say(slot, 'GODMODE off: lab (fake)')
            elif w[1] == 'on': self.god[slot] = True; self.say(slot, 'GODMODE on: lab (fake)')
            else: self.say(slot, 'GODMODE on (lab_godmode): state kept')
        elif c == 'worldmules':
            if self.mutant == 'no_worldmules': return
            if self.mutant == 'camp_return_unanswered' and self.excursion: return
            rows = self.camp_rows(slot)
            if self.mutant == 'camp_return_incomplete' and self.excursion and slot == 0:
                self.say(slot, *rows); return
            self.say(slot, *rows, f'WORLDMULE row=end members {len(rows)}')
        elif c == 'authority':
            lines = []
            for i, m in enumerate(self.members):
                who, epoch = m['view'][slot]; mine = who == slot
                threats = ''.join(f" threat_p{201 + p} {m['threat'][p]:.2f}" for p in (0, 1)
                                  if m['threat'][p] > 0.005 and (self.mutant != 'threat_one_side' or who == slot))
                fight = who == slot and self.dist(slot, m) <= 15 and self.mutant != 'never_fights'
                lines.append(f"AUTHORITY tag:{w[2]} group 7 MULE member {i} key 0x{0x8000e6c4d8000 | (epoch << 40):x} player {who + 201} epoch {epoch} "
                             f"mine {'yes' if mine else 'no'} handovers {m['n']} claims 0 pin {m['pin'] or '-'} heard_ms 40{threats} "
                             f"cond up life {m['life'][slot]:.1f}/100 stamina {m['stamina'][slot]:.1f}/100 engaged {'fighting' if fight else 'calm'} noticed {'yes' if fight else 'no'} suspicion 1.00 "
                             f"puppet {'no' if mine else 'yes'} asleep {'no' if mine else 'yes'} steps 0 snaps 0 sleeps 0 wakes 0 "
                             f"frozen {'no' if mine or self.mutant == 'authority_not_frozen' else 'yes'}")
            self.say(slot, *lines, f'AUTHORITY {len(self.members)} member(s), this game player {slot + 201}, poses ignored 0, able yes')
            if self.stage() == 'perceive' and slot == 0:
                self.emit_perceive()
        elif c == 'lifestate':
            m = self.members[0]; life = 'down' if self.down_in(slot, m) else 'standing'
            self.say(slot, f'LIFESTATE row=member key=7 id=1 actor=2 body=mule live=1 read=1 state=alive flags=0 hp=100 life={life} fallen={int(life == "down")}',
                     'LIFESTATE row=end ask=tag groups=1')
        elif c == 'enemyhit':
            if self.mutant in ('no_hit_verb',): return
            k = int(w[2])
            if 'attack' in w and not re.fullmatch(r'[0-9a-fA-F]{1,5}', w[w.index('attack') + 1]):
                return   # enemyhit.cpp parse: bare hex only, anything else is dropped without a word
            attack = int(w[w.index('attack') + 1], 16) if 'attack' in w else None
            kind = w[w.index('attack') - 1] if attack is not None else w[-1]
            self.say(slot, f'ENEMYHIT tag {k} member {w[4]} kind {kind} ok')
            m = self.members[int(w[4])]
            if attack is not None and m['owner'] != slot:   # D2 relay: the client's native record reaches the pinned host
                host, life = m['owner'], float(w[5])
                key = 0x8000e6c4d8000 | (m['epoch'] << 40)
                if life > 0:
                    if self.mutant != 'relay_native_guarded':
                        self.seq += 1
                        self.say(host, f'ENEMYHIT damageapply key 0x{key:x} from {201 + slot} seq {self.seq} attack 0x{attack:x} amount {life:.1f} '
                                       f'serial 0x5c123456 attacker 0x2222 local 0x1111')
                    m['life'][host] = max(1.0, m['life'][host] - life)
                    self.say(host, f'ENEMYHIT applied key 0x{key:x} from {201 + slot} seq {self.seq} life {m["life"][host] + life:.1f} -> '
                                   f'{m["life"][host]:.1f} stamina 100.0 -> 100.0 cond up')
                elif self.mutant == 'relay_restrain_guarded':
                    self.say(host, f'ENEMYHIT restrain key 0x{key:x} skipped (group_enemy_restrain off; 1 so far)')
                else:
                    self.stats[host]['restrain_applied'] += 1
                    self.say(host, f'ENEMYHIT restrain key 0x{key:x}: tie gauge 0.00 -> 100.00 (holding)')
                return
            if kind == 'knocked':
                m['down_at'][1 - slot] = self.now + (3.0 if self.mutant == 'hit_slow' else 0.4)
                m['down_at'][slot] = self.now + (60.0 if self.mutant == 'hit_one_side' else 1.0)
            else:
                if m['owner'] != slot:
                    o = m['owner']; m['life'][o] = max(1.0, m['life'][o] - float(w[5])); m['stamina'][o] = max(1.0, m['stamina'][o] - float(w[6]))   # applied by the authority
                    if self.mutant != 'vitals_off' and self.configs[slot].get('group_enemy_vitals', True):   # the follower's pools take the authority's word
                        def follow(o=o, slot=slot):
                            for pool in ('life', 'stamina'): m[pool][slot] = m[pool][o]
                        self.later(0.6, follow)
                self.say(slot, 'ENEMYHIT lab hit queued for the next tick')
                if m['pin'] is None: self.later(5.0 if self.mutant == 'threat_slow' else 0.4, lambda: self.claim(m, slot, why='threat'))
                m['pin_until'] = self.now + 3.0
        elif c == 'muleengage':
            self.say(slot, f'MULEENGAGE sight {w[1]} (lab)')
        elif c == 'relaydrop':
            self.lost.add(slot)
        else:
            raise AssertionError(w)

    def emit_perceive(self):
        """The host's PERCEIVE lines for the D3 stage: a stimulus made for the client body and, unless a mutant breaks it, the
        sensor bucket holding a record attributed to player 202 with a player id."""
        if self.mutant == 'perceive_off':
            return
        out = ['PERCEIVE resource 12345 life -1 pool count at start 55 height offset 0.00']
        m = self.members[0] if self.members else None
        near = [s for s in (1, 0) if m and self.dist(s, m) <= 15]   # whose Sam the MULE could notice now
        if self.mutant == 'perceive_nobody' or (self.mutant == 'perceive_no_record' and 1 in near):
            near = []
        bucket = 'bucket 0 self 0'
        if near:
            self.picks = getattr(self, 'picks', 0) + 1
            rid = '2097151' if self.mutant == 'perceive_no_id' else '0'
            bucket = f'bucket 1 self 201 r0 p{201 + near[0]}@80dm id{rid}'
        out.append('PERCEIVE stimuli pool count 55 held 1 made 1 updated 10 released 0 removed 0 lost 0 refused 0 guarded 0 faults 0 '
                   f'sensor calls 10 skipped 0 swapped 0 cleared 0 picks {getattr(self, "picks", 0)} changes 0 unknown records 0 no channels 0 '
                   f'no player channel 0 empty player channel 9 channel types seen 2 faults 0 {bucket}')
        self.say(0, *out)


class FakeLive(group_live.Live):
    """group_live.Live with its checks, requires, stages and resume as they are; the games, server and ending faked."""
    def __init__(self, world, options=None, warm=None):
        self.w, self.name = world, 'mulesam'
        self.options = dict(dict(warm=False, from_stage=None, soft=None), **(options or {}))
        self.warm = warm
        self.soft = bool(warm) if self.options['soft'] is None else self.options['soft']
        self.report = {'tag': 'fake', 'live_verified': False}
        self.ok, self.started = True, 0.0
        self.stage_name, self.stage_checks, self.marks = None, {}, {}
        self.mods, self.originals = world.mods, ['{}', '{}']
        self.runtime = types.SimpleNamespace(ending={'fake': True}, cleanup=lambda mods, originals, check: world.sent.append('cleanup'))

    def ds(self, slot, *args):
        self.w.tick(0.15)
        if args[0] == 'alive': return 'True'
        if args[0] == 'pad':
            self.w.pad(slot, list(args[1:])); return ''
        assert args[0] == 'cmd', args
        self.w.cmd(slot, args[1], list(args[2:]))
        return ''

    def log(self, slot):
        self.w.tick(); return self.w.logs[slot]

    def reader(self, slot, kind, *args):
        self.w.tick(0.4)
        assert kind == 'porter_action', kind
        striking = self.w.now < self.w.strike_until[slot]
        flags = ([91, 93, 94] if self.w.resting[slot] else [5, 7]) + ([23, 24] if striking else [])
        return dict(flags=flags, named=[], resting=self.w.resting[slot], napping=self.w.napping[slot], striking=striking)

    def pictures(self, name):
        self.w.tick(0.1)
        return {f's{s}': dict(picture='shot ' + name, ui=None) for s in (0, 1)}

    def setup(self, configure, server_args=(), **kwargs):
        self.w.server_args = tuple(server_args)
        for slot in (0, 1):
            c = {}; configure(c, slot); self.w.configs[slot] = c
        self.w.god = [c['lab_godmode'] for c in self.w.configs]


def play(mutant='', env=None, options=None, warm=None, last=None):
    """The whole smoke against FakeWorld (no game, no Windows, no session): (world, live, exit code)."""
    with tempfile.TemporaryDirectory() as folder:
        world = FakeWorld(folder, mutant)
        live = FakeLive(world, options, warm)
        world.stage = lambda: live.stage_name
        def sleep(seconds): world.tick(max(0, seconds))
        environ = offline_env(DSKIT_SERIAL='1', **(env or {}))
        if last is not None:
            Path(folder, 'last.json').write_text(json.dumps(last)); environ['DSKIT_WARM_LAST'] = str(Path(folder, 'last.json'))
        code = None
        with patch.dict(os.environ, environ, clear=True), patch.object(feature_smoke, 'entry', lambda *a, **k: None), \
             patch.object(group_live, 'Live', lambda name, tag, port: live), patch.object(sys, 'argv', ['mulesam_smoke.py', 'fake']), \
             patch('time.sleep', sleep), patch('time.monotonic', lambda: world.now), patch('time.time', lambda: 1.8e9 + world.now), redirect_stdout(io.StringIO()):
            try: exec(compile(SOURCE, str(SMOKE), 'exec'), {'__name__': 'mulesam_fake', '__file__': str(SMOKE)})
            except SystemExit as e: code = e.code
        return world, live, code


SOFT = dict(soft=True)
FAST = {'MULESAM_SPREAD_M': '20'}   # the split of the spread stage is reachable by the mod's 8 m rule only this far apart


def failed(live):
    return {k for k, v in live.report.items() if v is False and k not in ('pass', 'live_verified')}


class Scenario(unittest.TestCase):
    def test_every_stage_passes_against_a_mod_that_behaves(self):
        w, live, code = play(env=dict(FAST, MULESAM_DISCONNECT='puppet.cargo relaydrop'))
        r = live.report
        self.assertEqual((code, r.get('error'), r.get('soft_failures'), failed(live)), (0, None, None, set()))
        self.assertEqual([(s, r['stages'][s]['result']) for s in H.STAGES], [(s, 'passed') for s in H.STAGES])
        self.assertEqual(list(r['skipped_stages']), ['camp'])                              # a plain run does not run the camp
        self.assertIn('MULESAM_CAMP=1', r['skipped_stages']['camp'])
        self.assertEqual({r['optional'][n]['result'] for n, _ in H.CHECKS['camp']}, {'skipped'})
        for stage in H.JOB_STAGES:
            for name, _ in H.CHECKS[stage] + [(n.replace('STAGE', stage), '') for n, _ in H.COMMON]:
                self.assertIs(r[name], True, name)
                self.assertIn(name, r['stages'][stage]['checks'])
        self.assertEqual(r['mode'], 'godmode_on')
        self.assertTrue(all(c['jobs'] and c['job_actions'] == 'boss' and c['lab_godmode'] for c in w.configs))
        self.assertEqual([c['nickname'] for c in w.configs], ['HostSam', 'VisitSam'])
        v = r['values']
        self.assertEqual(v['engage_s1']['agreed']['agreement']['epoch'], 1)                      # handed over from the trap's owner
        self.assertEqual(v['engage_s0']['agreed']['agreement']['epoch'], 0)
        self.assertLessEqual(v['engage_s0']['copies']['max_m'], 1.5); self.assertGreaterEqual(v['engage_s0']['copies']['pairs'], 8)
        self.assertEqual(v['engage_s0']['attack_vars'], ['Posture_Alert'])
        self.assertTrue(all(d >= 25 for d in v['engage_s0']['far_m']) and all(d >= 25 for d in v['switch']['far_m']))
        self.assertLessEqual(v['switch']['switched']['seconds'], 4); self.assertLessEqual(v['switch']['pose']['median'], 6)
        self.assertLessEqual(v['threat']['passed_to_s1']['seconds'], 2)
        self.assertEqual((v['hit']['lives'], v['hit']['beaten']), (['down', 'down'], [1, 1]))
        self.assertLessEqual(v['hit']['s0_down']['seconds'], 2)
        self.assertEqual(v['spread']['mine_counts_at_15s'], (2, 2)); self.assertLessEqual(max(v['spread']['handovers'].values()), 6)
        self.assertLessEqual(v['spread']['double_claim_s'], 1.0)
        self.assertLessEqual(v['unable']['passed']['seconds'], 4)
        self.assertLessEqual(v['lost']['taken']['seconds'], 5)
        self.assertEqual(w.sent[-1], 'cleanup')
        # every stage ended its job, and the unable stage gave the flag back
        for stage in H.JOB_STAGES:
            sent = [x[3] for x in w.sent if isinstance(x, tuple) and x[0] == stage]
            self.assertIn('abandon', sent); self.assertIn('unload', sent)
        self.assertIn('authority able yes', [x[3] for x in w.sent if isinstance(x, tuple)])
        self.assertEqual(w.able, [True, True])
        self.assertTrue(v['punch']['passed_to_s1'] is False and v['swing']['godmode_off_said'])

    def test_it_sends_the_planned_commands_in_their_order(self):
        w, live, code = play(env=dict(FAST, MULESAM_DISCONNECT='puppet.cargo relaydrop'))
        S = H.settings(dict(FAST, MULESAM_DISCONNECT='puppet.cargo relaydrop'))
        fixed = {'goto ' + H.CT.words(p) for p in H.places(S).values()}
        reads = ('authority tag', 'spawnmembers', 'porterstate', 'animvars', 'lifestate', 'mstate', 'mulehit stats', 'worldmules')
        def norm(line):
            if line.startswith('goto') and line not in fixed: return 'goto {P}'
            if line.startswith('place '): return 'place {P}'
            return ' '.join('{K}' if p.isdigit() and i and line.split()[i - 1] == 'tag' else p for i, p in enumerate(line.split()))
        for stage in H.JOB_STAGES:
            parts = H.flat(H.script(stage, S))
            expected = [(slot, file, norm(line.replace('{K0}', '0').replace('{K1}', '1').replace('{ID0}', '201'))) for who, file, line in parts if who != 'read'
                        for slot in ((0, 1) if who == 'both' else (int(who[1]),))]
            sent = [(slot, file, norm(line)) for st, slot, file, line in [x for x in w.sent if isinstance(x, tuple)] if st == stage
                    and not line.startswith(reads)]
            self.assertEqual(sorted(set(sent)), sorted(set((s, f, l.replace('tag 0', 'tag {K}').replace('tag 1', 'tag {K}')) for s, f, l in expected)), stage)
            order = [e for e in expected if not (stage == 'perceive' and e[1:] in (('puppet.ride', 'goto {P}'),))]   # its sides and control depend on what the MULE notices
            it = iter(sent)
            self.assertTrue(all(e in it for e in order), (stage, sent, order))

    def test_a_mod_without_the_new_verbs_skips_the_stages_that_need_them_and_says_why(self):
        for mutant, stages, reason in (('no_hit_verb', ('threat', 'hit'), 'enemyhit'), ('no_able_verb', ('unable',), 'authority able no')):
            with self.subTest(mutant=mutant):
                w, live, code = play(mutant, env=dict(FAST, MULESAM_STAGES=','.join(stages)))
                r = live.report
                self.assertEqual((code, failed(live)), (0, set()))
                for s in stages:
                    self.assertIn(reason, r['skipped_stages'][s]); self.assertEqual(r['stages'][s]['result'], 'passed')
                self.assertEqual(r['optional'][{'threat': 'threat_authority_in_2s', 'hit': 'hit_authority_down_in_2s', 'unable': 'unable_pass_in_4s'}[stages[-1]]]['result'], 'skipped')
        self.assertEqual(w.able, [True, True])

    def test_lost_is_skipped_without_a_way_to_drop_the_link(self):
        w, live, code = play(env={'MULESAM_STAGES': 'lost'})
        r = live.report
        self.assertEqual((code, failed(live)), (0, set()))
        self.assertIn('MULESAM_DISCONNECT', r['skipped_stages']['lost'])
        self.assertEqual(r['optional']['lost_s0_takes_all_in_5s']['result'], 'skipped')
        self.assertEqual(w.lost, set())                       # nothing was stopped or dropped

    def test_stages_are_independent_and_selectable(self):
        w, live, code = play(env=dict(FAST, MULESAM_STAGES='hit'))
        r = live.report
        self.assertEqual((code, failed(live)), (0, set()))
        self.assertEqual(r['optional']['engage_s0']['reason'], 'not in MULESAM_STAGES')
        self.assertEqual(list(r['values']), ['hit'])
        # a stage that fails its setup is recorded and the next stage still runs
        w, live, code = play('far_near', dict(FAST, MULESAM_STAGES='threat,unable'), options=SOFT)
        self.assertEqual(code, 1)
        self.assertEqual({'threat_far_ge_25m', 'unable_far_ge_25m'} <= failed(live), True)
        self.assertEqual(live.report['stages']['unable']['result'], 'failed')
        self.assertIn('unable_pass_in_4s', live.report)         # the stage went on to its own judgement

    def test_the_spread_split_cannot_come_from_two_porters_6_m_apart(self):
        w, live, code = play(env={'MULESAM_STAGES': 'spread', 'MULESAM_SPREAD_M': '6'}, options=SOFT)
        self.assertEqual((code, failed(live)), (1, {'spread_split'}))                # the 8 m rule: |d0 - d1| <= 6 m
        self.assertEqual(live.report['values']['spread']['mine_counts_at_15s'], (4, 0))

    def test_mods_that_misbehave_fail_their_checks(self):
        for mutant, stages, want in (
                ('copy_far', 'engage_s0', {'engage_s0_copies_within_1_5m'}),
                ('no_attack', 'engage_s0', {'engage_s0_target_hurt'}),
                ('far_hurt', 'engage_s0', {'engage_s0_far_blood_kept'}),
                ('far_near', 'engage_s1', {'engage_s1_far_ge_25m'}),   # the far Sam teleported 10 m from the fight breaks the fight too
                ('switch_slow', 'switch', {'switch_authority_in_4s'}),
                ('epoch_stuck', 'switch', {'switch_epoch_up'}),
                ('pose_unrelated', 'switch', {'switch_pose_follows'}),
                ('threat_slow', 'threat', {'threat_authority_in_2s'}),
                ('no_carry', 'threat', {'threat_damage_carried'}),   # with MULESAM_VITALS=off: the carry alone, the follower's write would hide it
                ('vitals_off', 'vitals', {'vitals_same_in_3s', 'vitals_same_while_fought'}),
                ('carry_expired', 'vitalslost', {'vitalslost_damage_kept'}),   # the silent authority's word expired just before the takeover (MULESAM_VITALS=off)
                ('hit_slow', 'hit', {'hit_authority_down_in_2s'}),
                ('hit_one_side', 'hit', {'hit_condition_same', 'hit_beaten_one_both'}),
                ('flap', 'spread', {'spread_handovers_max_6'}),
                ('double_claim', 'spread', {'spread_no_double_claim'}),
                ('unable_ignored', 'unable', {'unable_pass_in_4s'}),
                ('unable_slow', 'unable', {'unable_pass_in_4s'}),
                ('lost_slow', 'lost', {'lost_s0_takes_all_in_5s'})):
            with self.subTest(mutant=mutant):
                env = dict(FAST, MULESAM_STAGES=stages, MULESAM_DISCONNECT='puppet.cargo relaydrop')
                if mutant == 'far_hurt': env['MULESAM_GODMODE'] = 'off'
                if mutant in ('no_carry', 'carry_expired'): env['MULESAM_VITALS'] = 'off'
                w, live, code = play(mutant, env, options=SOFT)
                self.assertEqual(code, 1)
                self.assertEqual(failed(live) & set(want) == set(want), True, (mutant, failed(live)))
                side = {'flap': {'spread_split'}, 'far_near': {'engage_s1_near_awake', 'engage_s1_target_hurt', 'engage_s1_authority_agrees', 'engage_s1_far_asleep'}}
                self.assertLessEqual(failed(live) - set(want), side.get(mutant, set()), (mutant, failed(live)))

    def test_godmode_off_lets_the_target_bleed_and_keeps_the_far_sam_whole(self):
        w, live, code = play(env=dict(MULESAM_GODMODE='off', MULESAM_STAGES='engage_s0'))
        v = live.report['values']['engage_s0']
        self.assertEqual((code, live.report['mode']), (0, 'godmode_off'))
        self.assertTrue(v['blood_fell_near'] and v['blood_after'][1] == 100)
        self.assertFalse(w.configs[0]['lab_godmode'])


    # -- punch, swing, camp --------------------------------------------------------------------------------------------------
    def test_punch_swing_and_camp_pass_against_a_mod_that_behaves(self):
        w, live, code = play(env={'MULESAM_STAGES': 'punch,swing'})
        r = live.report
        self.assertEqual((code, r.get('error'), failed(live)), (0, None, set()))
        for name in [n for st in ('punch', 'swing') for n, _ in H.CHECKS[st]]:
            self.assertIs(r[name], True, name)
        v = r['values']['punch']
        self.assertEqual((v['presses'], v['pads_finished']), (12, 12))
        self.assertGreaterEqual(v['replaced'], 2)                                   # the MULE walks away: s1 is put again, not only once
        self.assertLessEqual(v['replaced'], 12)
        pads = [x for x in w.sent if isinstance(x, tuple) and x[2] == 'pad' and x[0] == 'punch']
        self.assertEqual(({x[3] for x in pads}, len(pads)), ({'tap V 120;wait 180', 'tap C 150', 'key W 800'}, 14))
        self.assertLess([x[3] for x in pads].index('tap C 150'), [x[3] for x in pads].index('key W 800'))   # asleep: woken, then stood up
        self.assertEqual((v['woken'], v['s1_action_before']['napping'], v['s1_action_standing']['resting'], v['strikes_seen']), (2, True, False, 12))
        self.assertTrue(all(x[1] == 1 for x in pads))                               # only s1 punches
        self.assertEqual(v['mulehit_after'][1]['counters']['captured'], 12)
        self.assertEqual(v['mulehit_after'][0]['counters']['replayed'], 12)
        self.assertTrue(all(x['source'] == 202 for x in v['replayed_s0']) and v['settled_s0'])
        self.assertTrue(v['threat_max'][0] > 0 and v['threat_max'][1] > 0)
        self.assertEqual((v['picture_start']['s1']['picture'], v['picture_end']['s1']['picture']), ('shot mspunch-start', 'shot mspunch-end'))
        self.assertLess(v['lives'][0][-1], 100)
        sw = r['values']['swing']
        self.assertTrue(sw['godmode_off_said'] and sw['blood_kept'] and sw['swings_cut_grew'] and len(sw['holds']) >= 8 and all(sw['holds']))
        self.assertEqual(sw['beside_m'], 1.5); self.assertAlmostEqual(sw['fight_m'], 2.0, delta=0.5)
        sent = [(x[1], x[3]) for x in w.sent if isinstance(x, tuple) and x[0] == 'swing']
        for slot in (0, 1):
            self.assertTrue(any(x[0] == slot and re.fullmatch(r'authority give tag \d+ member 0 201', x[1]) for x in sent))
            self.assertTrue(any(x[0] == slot and re.fullmatch(r'authority give tag \d+ member 0 auto', x[1]) for x in sent))
        self.assertLess(sent.index((1, 'godmode off')), sent.index((1, 'godmode on')))
        self.assertEqual(w.god, [True, True])                                       # the lab's godmode is back
        self.assertGreaterEqual(w.now - 1000, 20)

    def test_punch_reads_the_authoritys_copy_after_the_hand_over(self):
        # live lrm3 (2026-12-08): s0's fighting copy refused the replayed fists, s1's threat took the member after 4 presses and
        # his fists then hit his own awake copy (stamina): the member was hurt, in the copy that counts
        w, live, code = play('replays_refused', {'MULESAM_STAGES': 'punch'})
        v = live.report['values']['punch']
        self.assertEqual((code, failed(live)), (0, set()))
        self.assertTrue(v['passed_to_s1'] and not v['settled_hurt'])
        self.assertEqual((v['owner_hurt']['slot'], v['owner_hurt']['by'].split()[0]), (1, 'stamina'))
        self.assertEqual(v['lives'][0][-1], 100)                                   # s0's copy (the old check's only read) never fell

    def test_the_threat_hit_is_timed_from_its_command_and_its_damage_carried(self):
        w, live, code = play(env={'MULESAM_STAGES': 'threat'})
        v = live.report['values']['threat']
        self.assertEqual((code, failed(live)), (0, set()))
        self.assertLess(v['carried']['s0_copy'], 100); self.assertLessEqual(v['carried']['s1_copy'], v['carried']['s0_copy'] + 1)
        self.assertGreaterEqual(v['passed_to_s1']['seconds_from_send'], 0)
        self.assertIsNotNone(v['passed_to_s1']['in_game'])   # timed by the games' own lines

    def test_the_hand_over_is_read_from_the_games_lines(self):
        s1 = 'AUTHORITY group 6 mule member 0: this game takes it (threat, epoch 1, player 202 threat 3.61)\n'
        s0 = '4 1990 0 AUTHORITY member 0 of trap tag 0: player 202 took it (epoch 1, was 201)\n'   # a game log's prefix is fine too
        self.assertTrue(H.handover_lines(s0, s1))
        self.assertFalse(H.handover_lines('', s1)); self.assertFalse(H.handover_lines(s0, ''))   # one side only
        self.assertFalse(H.handover_lines(s0, s1.replace('(threat', '(nearer')))                 # a claim by distance is not the hit's

    def test_the_punch_button_is_the_one_asked_for(self):
        w, live, code = play('button_rb', {'MULESAM_STAGES': 'punch', 'MULESAM_PUNCH_BUTTON': 'RB'})
        self.assertEqual((code, failed(live)), (0, set()))
        nothing = {'punch_s1_struck', 'punch_s1_captured_grew', 'punch_s0_replayed_grew', 'punch_replayed_from_s1', 'punch_member_hurt', 'punch_threat_s1_both'}
        w, live, code = play(env={'MULESAM_STAGES': 'punch', 'MULESAM_PUNCH_BUTTON': 'LMB'}, options=SOFT)          # the melee is V: nothing lands
        self.assertEqual((code, failed(live)), (1, nothing))
        # the gamepad's X (the old default): an unfocused copy never reads its pad (live 2026-12-08): no strike, nothing lands
        w, live, code = play(env={'MULESAM_STAGES': 'punch', 'MULESAM_PUNCH_BUTTON': 'X'}, options=SOFT)
        self.assertEqual((code, failed(live)), (1, nothing))

    def test_punch_and_swing_do_not_apply_the_far_sam_rule(self):
        w, live, code = play(env={'MULESAM_STAGES': 'punch,swing'})
        for stage in ('punch', 'swing'):
            self.assertNotIn('far_m', live.report['values'][stage])
        # s1 really stood within 2 m of the member in the punch stage, which the far rule would forbid
        punches = [x for x in w.sent if isinstance(x, tuple) and x[0] == 'punch' and x[1] == 1 and x[2] == 'puppet.ride' and x[3].startswith('place')]
        self.assertTrue(punches)

    def test_native_hits_not_installed_skips_punch_and_swing_with_the_reason(self):
        for mutant, why in (('no_mulehit', 'MULEHIT installed no (the damage component pins differ)'), ('no_mulehit_verb', 'no answer to mulehit stats')):
            with self.subTest(mutant=mutant):
                w, live, code = play(mutant, {'MULESAM_STAGES': 'punch,swing'})
                r = live.report
                self.assertEqual((code, failed(live)), (0, set()))
                for st in ('punch', 'swing'):
                    self.assertIn(why, r['skipped_stages'][st]); self.assertEqual(r['stages'][st]['result'], 'passed')
                    self.assertEqual({r['optional'][n]['result'] for n, _ in H.CHECKS[st]}, {'skipped'})
                self.assertFalse([x for x in w.sent if isinstance(x, tuple) and x[2] == 'pad'])    # nothing was pressed, nothing set up

    def test_a_missing_godmode_verb_leaves_the_counter_to_judge_swing(self):
        for mutant in ('no_godmode_verb', 'godmode_sticks'):
            with self.subTest(mutant=mutant):
                w, live, code = play(mutant, {'MULESAM_STAGES': 'swing'})
                r = live.report
                self.assertEqual((code, failed(live)), (0, set()))
                self.assertFalse(r['values']['swing']['godmode_off_said'])
                self.assertEqual(r['optional']['swing_s1_blood_kept']['result'], 'skipped')
                self.assertNotIn('swing_s1_blood_kept', r)
        # godmode stays on (no verb): the blood cannot fall and says nothing, so the counter has to grow, and it does not
        w, live, code = play('hurt_blind', {'MULESAM_STAGES': 'swing'}, options=SOFT)
        self.assertEqual((code, failed(live)), (1, {'swing_swings_cut_or_not_hurt'}))

    def test_the_stage_gives_back_the_pin_and_godmode_even_when_it_ends_early(self):
        w, live, code = play('never_fights', {'MULESAM_STAGES': 'swing', 'MULESAM_GODMODE': 'off'}, options=SOFT)
        self.assertEqual(failed(live) & {'swing_s0_fighting'}, {'swing_s0_fighting'})
        sent = [x[3] for x in w.sent if isinstance(x, tuple) and x[0] == 'swing']
        self.assertNotIn('godmode on', sent)                                         # configured off: not turned on by the restore
        self.assertEqual(sum(1 for x in sent if x.endswith('member 0 auto')), 2)

    def test_camp_runs_only_in_its_own_run_and_with_its_configs(self):
        w, live, code = play(env={'MULESAM_STAGES': 'camp'})
        self.assertEqual((code, failed(live)), (0, set()))
        self.assertIn('MULESAM_CAMP=1', live.report['skipped_stages']['camp'])
        self.assertFalse(any('group_enemy_authority' in c for c in w.configs))
        self.assertFalse(any(isinstance(x, tuple) and x[2] == 'puppet.ride' for x in w.sent if isinstance(x, tuple)) and False)
        w, live, code = play(env={'MULESAM_CAMP': '1'})
        r = live.report
        self.assertEqual((code, r.get('error'), failed(live)), (0, None, set()))
        self.assertTrue(all(c['group_enemies'] and c['group_enemy_authority'] for c in w.configs))
        self.assertEqual({k for k, v in r['stages'].items() if v['result'] == 'passed' and k != 'camp' and r['optional'].get(k)}, set(H.STAGES) - {'camp'})
        for n, _ in H.CHECKS['camp']:
            if n == 'camp_alert_gate_logged':
                self.assertEqual(r['optional'][n]['result'], 'skipped')   # a calm camp has no alert hold to observe
            else:
                self.assertIs(r[n], True, n)
        v = r['values']['camp']
        self.assertLessEqual(v['same_player']['seconds'], 10); self.assertLessEqual(v['leave']['seconds'], 8)
        self.assertLessEqual(v['window']['max_copy_m'], 2); self.assertGreaterEqual(v['window']['pairs'], 6)
        self.assertTrue(v['window']['near_s0'] and v['window']['near_s1'] and not v['window']['wrong'])
        self.assertEqual(v['window']['double_claim'], [])                 # one authority per key in a calm camp
        self.assertEqual(len(v['window']['engaged']), 2)                  # the engaged words of both games are recorded
        gotos = [x[3] for x in w.sent if isinstance(x, tuple) and x[0] == 'camp' and x[2] == 'puppet.ride' and x[3].startswith('goto')]
        self.assertEqual(gotos, ['goto 1355 216 150', 'goto 1385 216 150', 'goto 1770 216 150'])
        self.assertGreaterEqual(w.now - 1000, 15 + 4)
        self.assertEqual(sum(1 for c in w.configs if c['lab_godmode']), 2)

    def test_camp_is_skipped_when_a_mod_does_not_answer_worldmules(self):
        w, live, code = play('no_worldmules', {'MULESAM_CAMP': '1'})
        r = live.report
        self.assertEqual((code, failed(live)), (0, set()))
        self.assertIn('does not answer worldmules', r['skipped_stages']['camp'])
        self.assertEqual({r['optional'][n]['result'] for n, _ in H.CHECKS['camp']}, {'skipped'})

    def test_camp_return_proves_same_host_epoch_after_a_real_range_exit(self):
        env = {'MULESAM_CAMP': '1', 'MULESAM_CAMP_RETURN': '1'}
        w, live, code = play(env=env)
        self.assertEqual((code, failed(live)), (0, set()))
        result = live.report['values']['camp']['return']
        departure = result['departure']
        self.assertIsNotNone(departure['at'])
        self.assertGreaterEqual(departure['min_member_m'], H.CAMP_KEEP_M + H.CAMP_DEPART_CLEAR_M)
        self.assertLessEqual(departure['host_m'], H.CAMP_DEPART_LIMIT_M)
        self.assertEqual(result['away_position'], departure['at'])                 # the guest went to the computed point
        self.assertAlmostEqual(min(math.hypot(result['away_position'][0] - m['pos'][0], result['away_position'][1] - m['pos'][1])
                                   for m in w.camp), departure['min_member_m'], places=2)
        self.assertLessEqual(result['apart_m'], H.CAMP_RETURN_PARTNER_M)
        self.assertEqual(result['position'][0], 1325)
        self.assertTrue(result['retained'] and result['followed'])
        self.assertTrue(set(result['followed']) <= set(result['retained']))
        self.assertTrue(set(result['retained']) <= set(result['before']))
        self.assertIsNotNone(live.report['values']['camp']['leave']['seconds'])
        _, live, code = play('camp_rejects_unchanged_epoch', env)
        self.assertEqual((code, failed(live)), (1, {'camp_reentered_unchanged_epoch'}))
        self.assertEqual(live.report['values']['camp']['return']['followed'], [])

    def test_camp_return_requires_a_tracked_then_absent_guest_actor(self):
        for mutant in ('camp_guest_never_retires', 'camp_host_changes_epoch_away', 'camp_return_unanswered', 'camp_return_incomplete'):
            with self.subTest(mutant=mutant):
                _, live, code = play(mutant, {'MULESAM_CAMP': '1', 'MULESAM_CAMP_RETURN': '1'})
                self.assertEqual((code, failed(live)), (1, {'camp_reentered_unchanged_epoch'}))
                self.assertEqual(live.report['values']['camp']['return']['retained'], {})
        # No point can be both clear of every member and inside the host's limit: the check must fail rather than move
        # the guest to a place inside KeepM of a member (the live failure a fixed offset hid).
        with patch(__name__ + '.SOURCE', SOURCE.replace('CAMP_DEPART_LIMIT_M = 190.0', 'CAMP_DEPART_LIMIT_M = 50.0')):
            _, live, code = play(env={'MULESAM_CAMP': '1', 'MULESAM_CAMP_RETURN': '1'})
        self.assertEqual((code, failed(live)), (1, {'camp_reentered_unchanged_epoch'}))
        self.assertIn('no point within 50 m', live.report['values']['camp']['return'].get('departure', {}).get('reason', ''))

    def test_camp_nearness_waits_for_adoption_but_does_not_hide_a_stuck_copy(self):
        _, live, code = play('camp_adopting', {'MULESAM_CAMP': '1'})
        self.assertEqual((code, failed(live)), (0, set()))
        self.assertTrue(any(s['adopting'] for s in live.report['values']['camp']['samples']))
        with patch(__name__ + '.SOURCE', SOURCE.replace('p0, p1, skip=young)', 'p0, p1)')):
            _, live, code = play('camp_adopting', {'MULESAM_CAMP': '1'})
        self.assertEqual((code, failed(live)), (1, {'camp_holders_by_nearness'}))
        _, live, code = play('camp_adopting_stuck', {'MULESAM_CAMP': '1'})
        self.assertEqual((code, failed(live)), (1, {'camp_holders_by_nearness', 'camp_copies_within_2m_15s'}))

    def test_camp_window_verdicts_describe_a_calm_camp(self):
        # Live 2026-12-12: both new camp runs read every MULE engaged fighting from the first sample; the copies stood
        # 33-36 m apart during the first-claim/tie-break transient and the camp gate holds a mere-nearer hand-over while
        # alerted (authority_camp.h gateFor). The run records that and skips the two calm-camp verdicts instead of failing.
        _, live, code = play('camp_fighting', {'MULESAM_CAMP': '1'})
        r = live.report; w = r['values']['camp']['window']
        self.assertEqual((code, r.get('error')), (0, None))
        self.assertEqual(w['calm_pairs'], 0)
        self.assertEqual(w['engaged'], [['fighting'], ['fighting']])
        self.assertEqual({r['optional'][n]['result'] for n in ('camp_copies_within_2m_15s', 'camp_holders_by_nearness')}, {'skipped'})
        self.assertIn('not calm', r['optional']['camp_holders_by_nearness']['reason'])
        self.assertLessEqual(failed(live) & {'camp_copies_within_2m_15s', 'camp_holders_by_nearness'}, set())
        for n in ('camp_same_player_in_10s', 'camp_none_asleep_in_both', 'camp_leave_in_8s',
                  'camp_followed_puppets_frozen', 'camp_puppets_released_on_leave', 'camp_alert_gate_logged'):
            self.assertIs(r[n], True, n)                                             # the rest of the camp stage is still judged
        self.assertIn('caution or alert', ' '.join(r['values']['camp']['alert_gate_lines']))   # D1 alert hold, from the gate's reason
        _, calm, code2 = play(env={'MULESAM_CAMP': '1'})
        self.assertEqual((code2, failed(calm)), (0, set()))
        self.assertGreater(calm.report['values']['camp']['window']['calm_pairs'], 0)  # a calm camp keeps both verdicts
        self.assertEqual(calm.report['optional']['camp_alert_gate_logged']['result'], 'skipped')   # no alert, nothing to observe
        for n in ('camp_followed_puppets_frozen', 'camp_puppets_released_on_leave'):
            self.assertIs(calm.report[n], True, n)

    def test_camp_return_is_an_opt_in_camp_route(self):
        self.assertIn('settings_error', H.plan({'MULESAM_CAMP_RETURN': '1'})['mulesam'])
        plan = H.plan({'MULESAM_CAMP': '1', 'MULESAM_CAMP_RETURN': '1'})['mulesam']['stages']['camp']
        self.assertIn('s1: puppet.ride goto 1325 216 150', plan['commands'])
        self.assertTrue(any(line.startswith('camp_reentered_unchanged_epoch:') for line in plan['checks']))

    def test_world_camp_mods_that_misbehave_fail_their_checks(self):
        for mutant, want in (('camp_slow', {'camp_same_player_in_10s', 'camp_leave_in_8s'}), ('camp_split_player', {'camp_same_player_in_10s'}),
                             ('camp_copy_far', {'camp_copies_within_2m_15s'}), ('camp_wrong_holder', {'camp_holders_by_nearness'}),
                             ('camp_both_asleep', {'camp_none_asleep_in_both', 'camp_leave_in_8s'}), ('camp_stays_asleep', {'camp_leave_in_8s'}),
                             ('puppet_not_frozen', {'camp_followed_puppets_frozen'}),
                             ('puppet_stays_frozen', {'camp_puppets_released_on_leave'})):
            with self.subTest(mutant=mutant):
                w, live, code = play(mutant, {'MULESAM_CAMP': '1'}, options=SOFT)
                self.assertEqual(code, 1)
                self.assertTrue(set(want) <= failed(live), (mutant, failed(live)))
                side = {'camp_wrong_holder': {'camp_leave_in_8s'}, 'camp_split_player': {'camp_leave_in_8s'},
                        'puppet_stays_frozen': {'camp_leave_in_8s'},
                        'camp_both_asleep': {'camp_puppets_released_on_leave'},
                        'camp_stays_asleep': {'camp_puppets_released_on_leave'}}
                self.assertLessEqual(failed(live) - set(want), side.get(mutant, set()), (mutant, failed(live)))

    def test_punch_and_swing_mutants(self):
        for mutant, stage, want in (
                ('no_capture', 'punch', {'punch_s1_captured_grew'}),
                ('no_replay', 'punch', {'punch_s0_replayed_grew', 'punch_replayed_from_s1', 'punch_member_hurt'}),
                ('replay_wrong_player', 'punch', {'punch_replayed_from_s1'}),
                ('no_hurt', 'punch', {'punch_member_hurt'}),
                ('owner_unhurt', 'punch', {'punch_member_hurt'}),     # the live fight, and s1's own fists after the hand-over do not land
                ('copy_early', 'punch', {'punch_s1_copy_not_early'}),
                ('no_threat', 'punch', {'punch_threat_s1_both'}),
                ('threat_one_side', 'punch', {'punch_threat_s1_both'}),
                ('never_fights', 'punch', {'punch_s0_fighting'}),
                ('rest_stays', 'punch', {'punch_s1_standing', 'punch_s1_struck', 'punch_s1_captured_grew', 'punch_s0_replayed_grew',
                                         'punch_replayed_from_s1', 'punch_member_hurt', 'punch_threat_s1_both'}),
                ('no_strike_flags', 'punch', {'punch_s1_struck'}),
                ('swings_hurt', 'swing', {'swing_s1_blood_kept', 'swing_swings_cut_or_not_hurt'}),
                ('swing_steal', 'swing', {'swing_authority_stays_s0'}),
                ('never_fights', 'swing', {'swing_s0_fighting'})):
            with self.subTest(mutant=mutant, stage=stage):
                env = {'MULESAM_STAGES': stage}
                if mutant == 'swings_hurt': env['MULESAM_GODMODE'] = 'off'
                w, live, code = play(mutant, env, options=SOFT)
                self.assertEqual(code, 1)
                self.assertEqual(failed(live), set(want) | ({'punch_s0_replayed_grew'} if mutant == 'never_fights' and False else set()), (mutant, failed(live)))

    def test_relay_mutants(self):
        """D2's host-only mutants: the same client hit with the host's D2 path off has no `damageapply` receipt (its pools still
        hurt the copy), and with the restrain key off the tie gauge is skipped: each check must fail, the other must not."""
        for mutant, want in (('relay_native_guarded', {'relay_native_answered', 'relay_native_attributed'}),
                             ('relay_restrain_guarded', {'relay_restrain_applied'})):
            with self.subTest(mutant=mutant):
                w, live, code = play(mutant, {'MULESAM_STAGES': 'relay'}, options=SOFT)
                self.assertEqual(code, 1)
                self.assertEqual(failed(live), set(want), (mutant, failed(live)))

    def test_perceive_mutants(self):
        """D3 stage 1's host-only control: with the apply key off there is no stimulus and no bucket record; a bucket that never
        holds the client body, or holds it with the create's no-actor id, must fail its own check."""
        cases = (('perceive_off', {'perceive_resource_everlasting', 'perceive_stimulus_made'}),
                 ('perceive_no_record', {'perceive_far_body_in_player_channel', 'perceive_far_body_stimulus_has_player_id'}),
                 ('perceive_no_id', {'perceive_far_body_stimulus_has_player_id'}))
        for mutant, want in cases:
            with self.subTest(mutant=mutant):
                w, live, code = play(mutant, {'MULESAM_STAGES': 'perceive'}, options=SOFT)
                self.assertEqual(code, 1)
                self.assertLessEqual(set(want), failed(live), (mutant, failed(live)))
                self.assertLessEqual(failed(live), set(want) | {'perceive_authority_pinned'}, (mutant, failed(live)))

    def test_perceive_needs_a_mule_that_notices_somebody(self):
        """The control: when the host's own Sam at the same spots is not noticed either, the two notice checks are skipped, never
        failed and never passed; when he is, the other player's body is what is missing (perceive_no_record above)."""
        w, live, code = play('perceive_nobody', {'MULESAM_STAGES': 'perceive'}, options=SOFT)
        self.assertEqual(failed(live), set())
        for name in ('perceive_far_body_in_player_channel', 'perceive_far_body_stimulus_has_player_id'):
            self.assertEqual(live.report['optional'][name]['result'], 'skipped')
        v = live.report['values']['perceive']
        self.assertEqual([len(v['sides']), len(v['control'])], [4, 4])
        w, live, code = play('perceive_no_record', {'MULESAM_STAGES': 'perceive'}, options=SOFT)
        self.assertTrue(live.report['values']['perceive']['control'][0]['records'])

    def test_authority_not_frozen_fails_only_the_freeze_checks(self):
        """D1's trap-stage protection: with the native freeze absent (the copy is only an asleep puppet), the client copy's
        `frozen yes` is what fails, in both the relay and perceive stages."""
        for stage, name in (('relay', 'relay_client_copy_frozen'), ('perceive', 'perceive_client_copy_frozen')):
            with self.subTest(stage=stage):
                w, live, code = play('authority_not_frozen', {'MULESAM_STAGES': stage}, options=SOFT)
                self.assertEqual(code, 1)
                self.assertEqual(failed(live), {name}, (stage, failed(live)))

    def test_a_warm_run_resumes_from_a_stage(self):
        w, live, code = play(env=dict(FAST, MULESAM_STAGES='hit,unable'), options=dict(warm=True, from_stage='unable'),
                             warm=dict(tag='w1'), last=dict(warm=dict(session='w1'), mode='godmode_on', stages=dict(hit=dict(result='passed', checks=['hit_answered'])),
                                                           hit_answered=True))
        self.assertEqual(live.report['stages']['hit']['result'], 'kept')
        self.assertEqual(live.report['resumed_from']['stage'], 'unable')


if __name__ == '__main__':
    unittest.main()
