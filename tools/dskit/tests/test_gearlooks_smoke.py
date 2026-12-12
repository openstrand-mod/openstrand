"""Offline coverage for the E7 gear-appearance smoke (`gearlooks_smoke.py`): plan/switches, preserved apply-off
defaults, zero stress-setter/memory-mutation contract, log parsers, passive inventory/reference comparison,
guarded opt-in receiver ArtParts and internal LightColor/LightIntensity verification (with BottomLight isolation),
exact missing physical stress-change input/baseline reporting, mocked two-copy end-to-end runs, and registration."""
import io
import json
import os
import subprocess
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path
from unittest import mock

import smoketestenv  # noqa: F401  (temporary DSKIT_CONFIG before any kit import)

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import feature_smoke  # noqa: E402
import gearlooks_smoke as smoke  # noqa: E402

SMOKE = KIT / 'gearlooks_smoke.py'
MOD_CONFIG = Path(__file__).resolve().parents[3] / 'mod' / 'config.cpp'


def run_cli(*args, **extra):
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(('COOP_', 'DS_', 'GEARLOOKS_')) and k not in ('W', 'T', 'EV')}
    env.update(extra)
    return subprocess.run([sys.executable, '-B', str(SMOKE), *args], env=env, capture_output=True, text=True, timeout=20)


def sv(hash_, floats, part=0x1ff, name=None, excluded=False):
    return dict(key=hex(int(hash_, 16) | (part << 50)), hash=hash_, part=part, count=len(floats),
                floats=list(floats), name=name, excluded=excluded)


def var_row(guid_id, comp='0x6000', res='0x6200'):
    return dict(component=comp, resource=res, guid='00' * 16, guid_id=guid_id)


def pod_candidates(light_rgb=None, light_int=None, bottom_rgb=(0.1, 0.2, 0.9), bottom_int=0.3, part=0x1ff):
    return {
        'light': {
            'colour': {'hash': '0x4358c509', 'name': 'LightColor', 'present': light_rgb is not None,
                       'part': part if light_rgb is not None else None,
                       'count': 3 if light_rgb is not None else None,
                       'floats': list(light_rgb) if light_rgb is not None else None},
            'intensity': {'hash': '0x381eb25b', 'name': 'LightIntensity', 'present': light_int is not None,
                          'part': part if light_int is not None else None,
                          'count': 1 if light_int is not None else None,
                          'floats': [light_int] if light_int is not None else None},
        },
        'bottom': {
            'colour': {'hash': '0x978e0a1', 'name': 'BottomLightColor', 'present': bottom_rgb is not None,
                       'part': part if bottom_rgb is not None else None,
                       'count': 3 if bottom_rgb is not None else None,
                       'floats': list(bottom_rgb) if bottom_rgb is not None else None},
            'intensity': {'hash': '0x2b11751d', 'name': 'BottomLightIntensity', 'present': bottom_int is not None,
                          'part': part if bottom_int is not None else None,
                          'count': 1 if bottom_int is not None else None,
                          'floats': [bottom_int] if bottom_int is not None else None},
        },
    }


def visual_candidates(light_rgb=(1.0, 0.55, 0.15), light_int=1.0, bottom_rgb=(0.1, 0.2, 0.9), bottom_int=0.3):
    return {
        'light': {
            'colour': {'hash': '0x4358c509', 'name': 'LightColor', 'present': True,
                       'entry': {'target_colour': list(light_rgb), 'current_colour': list(light_rgb)}},
            'intensity': {'hash': '0x381eb25b', 'name': 'LightIntensity', 'present': True,
                          'entry': {'target_values': [light_int, light_int], 'current_values': [light_int, 0.0, 0.0]}},
        },
        'bottom': {
            'colour': {'hash': '0x978e0a1', 'name': 'BottomLightColor', 'present': True,
                       'entry': {'target_colour': list(bottom_rgb), 'current_colour': list(bottom_rgb)}},
            'intensity': {'hash': '0x2b11751d', 'name': 'BottomLightIntensity', 'present': True,
                          'entry': {'target_values': [bottom_int, bottom_int], 'current_values': [bottom_int, 0.0, 0.0]}},
        },
    }


def gear_piece(helper='HLP_Backpack', ordinal=0, worn_index=0, is_pod=False, entity='0x2000',
               variations=(), held=(), shader_vars=(), bb_cands=None):
    return dict(
        entity=entity, vtable_rva='0x3dcb9e0' if helper == 'HLP_Backpack' else '0x3d04050',
        entity_kind='backpack' if helper == 'HLP_Backpack' else 'entity',
        mover_kind='backpack' if helper == 'HLP_Backpack' else 'plain',
        helper=helper, ordinal=ordinal, flags='0x2', visible=True, copyable=True,
        worn_index=worn_index, is_pod=is_pod, art='0x4000', holder='0x4200',
        variations=[var_row(g) for g in variations],
        held_variation_ids=sorted(set(held) | set(variations)),
        shader_vars=list(shader_vars),
        bb_candidates=bb_cands,
    )


def make_bb(stress=10.0, maximum=100.0, pod_is_pod=True, vis=None, art_cands=None):
    pct = int(round(min(1.0, max(0.0, stress / maximum)) * 20) * 5) if maximum > 0 else None
    return dict(
        porter='0x1000', params='0x1100', inventory='0x1200',
        pod='0x1300' if pod_is_pod else None, pod_is_pod=pod_is_pod,
        stress=stress, max=maximum, percent=pct,
        visual=dict(entries=[], candidates=vis or visual_candidates()),
        art=dict(data='0x1400', holder='0x1500', entries=[], candidates=art_cands or pod_candidates()),
    )


def make_snap(porter_gear=None, body_gear=None, bb=None, porter_held=(), black=False):
    body_gear = list(body_gear or [])
    body_pod = next((r for r in body_gear if r.get('is_pod')), None)
    return dict(
        porter='0x1000',
        porter_gear=list(porter_gear or []),
        porter_held_variation_ids=sorted(porter_held),
        bb=bb if bb is not None else make_bb(),
        bb_black_raw_unverified=black,
        body='0x9000' if body_gear else None,
        body_gear=body_gear,
        body_pod=body_pod,
    )


class Plan(unittest.TestCase):
    def test_default_plan_preserves_apply_off_and_writes_nothing(self):
        with tempfile.TemporaryDirectory() as folder:
            out = run_cli('example', '--dry')
            self.assertEqual(out.returncode, 0, out.stderr)
            plan = json.loads(out.stdout)
            self.assertEqual(plan['feature'], 'gearlooks')
            self.assertEqual(plan['baseline'], 'ep3-28h')
            self.assertEqual(plan['copies'], 2)
            self.assertEqual(plan['mode'], 'passive')
            self.assertEqual(plan['apply'], {'others_gearlooks_apply': []})
            self.assertFalse(plan['writes_game'])
            self.assertFalse(plan['live_verified'])
            self.assertTrue(plan['stress_staging']['no_stress_setter_invented'])
            self.assertFalse(plan['stress_staging']['supported_path'])
            self.assertIn('GEARLOOKS_STRESS_PAD', plan['stress_staging']['missing_if_unset'])
            for key in ('others_gear', 'others_gearlooks', 'others_gearlooks_apply', 'provider', 'relay_mode'):
                self.assertIn(key, plan['config_keys'])
            self.assertTrue(any("'puppet.cargo', 'gear', '9'" in c for c in plan['commands']))
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_candidate_same_facility_pair_plan(self):
        out = run_cli('example', '--dry',
                      GEARLOOKS_APPLY='1', GEARLOOKS_REQUIRE_ART='1', GEARLOOKS_REQUIRE_STRESS_CHANGE='1',
                      GEARLOOKS_SAVE_S0='story-24-order15-taken',
                      GEARLOOKS_SAVE_S1='story-25-order15-done')
        self.assertEqual(out.returncode, 0, out.stderr)
        plan = json.loads(out.stdout)
        self.assertEqual((plan['baseline_s0'], plan['baseline_s1']),
                         ('story-24-order15-taken', 'story-25-order15-done'))
        self.assertEqual(plan['mode'], 'apply')
        self.assertTrue(plan['settings']['require_art'])
        self.assertTrue(plan['settings']['require_stress_change'])

    def test_opt_in_apply_and_switches_and_refusals(self):
        out = run_cli('example', '--dry',
                      GEARLOOKS_APPLY='1',
                      GEARLOOKS_SAVE='gl-e7 --per-slot',
                      GEARLOOKS_STRESS_PAD='key W 2000|wait 1000',
                      GEARLOOKS_REQUIRE_ART='1',
                      GEARLOOKS_REQUIRE_STRESS_CHANGE='1',
                      GEARLOOKS_BBWATCH_S='12', GEARLOOKS_HOLD_S='15', GEARLOOKS_WAIT_S='60', GEARLOOKS_STEP_S='2')
        self.assertEqual(out.returncode, 0, out.stderr)
        plan = json.loads(out.stdout)
        self.assertEqual(plan['mode'], 'apply')
        self.assertEqual(plan['apply'], {'others_gearlooks_apply': [1]})
        self.assertTrue(plan['writes_game'])
        self.assertEqual(plan['baseline_s0'], 'gl-e7')
        self.assertEqual(plan['baseline_s1'], 'gl-e7-s1')
        self.assertTrue(plan['stress_staging']['supported_path'])
        self.assertEqual(plan['stress_staging']['pad'], ['key W 2000', 'wait 1000'])
        self.assertTrue(plan['settings']['require_art'])
        self.assertTrue(plan['settings']['require_stress_change'])

        both = json.loads(run_cli('example', '--dry', GEARLOOKS_APPLY='both',
                                  GEARLOOKS_SAVE_S0='gl-a --only manualsave0',
                                  GEARLOOKS_SAVE_S1='gl-b --only manualsave1').stdout)
        self.assertEqual(both['apply'], {'others_gearlooks_apply': [0, 1]})
        self.assertEqual((both['baseline_s0'], both['baseline_s1']), ('gl-a --only manualsave0', 'gl-b --only manualsave1'))

        for bad in (
            dict(GEARLOOKS_SAVE='../secret'),
            dict(GEARLOOKS_SAVE_S0='a --per-slot'),
            dict(GEARLOOKS_APPLY='maybe'),
            dict(GEARLOOKS_STRESS_PAD='tap E||wait 500'),
            dict(GEARLOOKS_STRESS_PAD='WriteProcessMemory 0x1'),
            dict(GEARLOOKS_STRESS_PAD='looks_read.py set cap=1'),
            dict(GEARLOOKS_REQUIRE_ART='yes'),
            dict(GEARLOOKS_BBWATCH_S='1'),
            dict(GEARLOOKS_WAIT_S='5'),
            dict(GEARLOOKS_HOLD_S='2'),
            dict(GEARLOOKS_STEP_S='0'),
        ):
            with self.subTest(bad=bad):
                self.assertNotEqual(run_cli('example', '--dry', **bad).returncode, 0)

    def test_zero_stress_setter_and_zero_memory_mutation_contract(self):
        source = SMOKE.read_text()
        self.assertNotIn('WriteProcessMemory', source)
        self.assertNotRegex(source, r"looks_read\.py['\"],\s*['\"]set['\"]")
        plan = json.loads(run_cli('example', '--dry').stdout)
        commands = ' '.join(plan['commands'])
        self.assertIn("'puppet.cargo', 'gear', '9'", commands)
        for forbidden in ('memwrite', 'WriteProcessMemory', "'set'"):
            self.assertNotIn(forbidden, commands)

    @unittest.skipUnless(MOD_CONFIG.exists(), 'the mod checkout is not here')
    def test_config_keys_in_guard_and_mod_apply_default_preserved(self):
        cfg = MOD_CONFIG.read_text()
        plan = json.loads(run_cli('example', '--dry').stdout)
        guard = feature_smoke.config_keys(cfg)
        self.assertFalse(set(plan['config_keys']) - guard, set(plan['config_keys']) - guard)
        # Apply default MUST remain false in mod/config.cpp.
        self.assertIn('c.othersGearLooksApply=boolean("others_gearlooks_apply",false);', cfg)


class DomainAndParsers(unittest.TestCase):
    def test_bb_tiers_hysteresis_and_expected_light(self):
        self.assertEqual(smoke.bb_tier(0), 'calm')
        self.assertEqual(smoke.bb_tier(34), 'calm')
        self.assertEqual(smoke.bb_tier(35), 'uneasy')
        self.assertEqual(smoke.bb_tier(30, previous='uneasy'), 'uneasy')
        self.assertEqual(smoke.bb_tier(29, previous='uneasy'), 'calm')
        self.assertEqual(smoke.bb_tier(70, previous='uneasy'), 'stressed')
        self.assertEqual(smoke.bb_tier(65, previous='stressed'), 'stressed')
        self.assertEqual(smoke.bb_tier(64, previous='stressed'), 'uneasy')
        self.assertEqual(smoke.bb_tier(80, black=True), 'not working')
        self.assertEqual(smoke.bb_tier(80, has_pod=False), 'not working')
        self.assertEqual(smoke.bb_tier(None), 'calm')

        calm = smoke.expected_bb_light('calm')
        uneasy = smoke.expected_bb_light('uneasy')
        stressed = smoke.expected_bb_light('stressed')
        self.assertEqual(calm['intensity'], 1.0)
        self.assertEqual(uneasy['intensity'], 1.5)
        self.assertEqual(stressed['intensity'], 2.5)
        self.assertLess(stressed['rgb'][1], calm['rgb'][1])

    def test_log_parsers(self):
        text = '\n'.join([
            'GEARLOOK native calls checked',
            'GEARLOOK sending 2 pieces with something to say, BB 35 percent',
            'GEARLOOK player 201 shows 1 variations and 2 variables on 2 pieces, BB 35 percent (3 copies found; would apply; others_gearlooks_apply is off)',
            'GEARLOOK player 201 BB 35 percent, uneasy',
            'GEARLOOK player 201 variation 0xabcdef added to piece 0',
            'GEARLOOK player 201 variation 0x1111 removed from piece 0',
            'GEARLOOK player 201 variation 0xdeadbeef on piece 1 is not held by this game; left out',
            'GEARLOOK player 201 variable 0x4358c509 part 511 set on piece 254',
            'GEARLOOK player 201 variable 0x381eb25b part 511 set on piece 254',
            'GEARBODY player 201 body 8192',
        ])
        self.assertEqual(smoke.readiness(text)['kind'], 'on')
        self.assertEqual(smoke.sending_lines(text)[0]['bb_pct'], 35)
        self.assertEqual(smoke.would_apply_lines(text, 201)[0]['copies'], 3)
        self.assertEqual(smoke.bb_tier_events(text, 201)[0]['tier'], 'uneasy')
        vev = smoke.variation_events(text, 201)
        self.assertEqual([(e['action'], e['guid_id'], e['piece']) for e in vev], [
            ('added', '0xabcdef', 0),
            ('removed', '0x1111', 0),
            ('unresolved', '0xdeadbeef', 1),
        ])
        svs = smoke.variable_events(text, 201)
        self.assertEqual([(e['hash'], e['part'], e['piece']) for e in svs], [
            ('0x4358c509', 511, 254),
            ('0x381eb25b', 511, 254),
        ])
        self.assertEqual(len(smoke.native_write_lines(text)), 5)
        self.assertEqual(smoke.gearbody_address(text, 201), 8192)
        self.assertEqual(smoke.readiness('GEARLOOK unavailable: gear looks functions differ')['kind'], 'unavailable')


class PassiveAndVerification(unittest.TestCase):
    def test_passive_comparison_splits_resolvable_and_unresolved_variations(self):
        s0 = make_snap(
            porter_gear=[
                gear_piece('HLP_Backpack', 0, 0, variations=('0xaaa',), shader_vars=(sv('0x3a3714ed', [22.0]), sv(smoke.HASH_DITHER, [0.5], excluded=True))),
                gear_piece('HLP_Cover', 0, 1, variations=('0xbbb',)),
                gear_piece('HLP_Bbp', 0, 2, is_pod=True, bb_cands=pod_candidates()),
            ],
            body_gear=[gear_piece('HLP_Bbp', 0, None, is_pod=True, bb_cands=pod_candidates())],
            bb=make_bb(stress=10.0),
        )
        s1 = make_snap(
            porter_gear=[
                gear_piece('HLP_Backpack', 0, 0, variations=('0x111',), held=('0x111', '0xaaa')),  # holds 0xaaa!
                gear_piece('HLP_Cover', 0, 1, variations=('0x222',), held=('0x222',)),              # does NOT hold 0xbbb!
                gear_piece('HLP_Bbp', 0, 2, is_pod=True, bb_cands=pod_candidates()),
            ],
            body_gear=[
                gear_piece('HLP_Backpack', 0, None, variations=('0x111',)),
                gear_piece('HLP_Cover', 0, None, variations=('0x222',)),
                gear_piece('HLP_Bbp', 0, None, is_pod=True, bb_cands=pod_candidates()),
            ],
            bb=make_bb(stress=10.0),
        )
        cmp_ = smoke.inventory_reference_comparison(s0, s1)
        self.assertEqual(len(cmp_['s0_to_s1']['distinct_resolvable_variations']), 1)
        self.assertEqual(cmp_['s0_to_s1']['distinct_resolvable_variations'][0]['helper'], 'HLP_Backpack')
        self.assertEqual(len(cmp_['s0_to_s1']['distinct_unresolved_variations']), 1)
        self.assertEqual(cmp_['s0_to_s1']['distinct_unresolved_variations'][0]['unresolved'], ['0xbbb'])
        self.assertEqual(len(cmp_['s0_to_s1']['distinct_shader_vars']), 1)
        self.assertTrue(cmp_['staging']['has_distinct_resolvable_art'])
        self.assertTrue(cmp_['staging']['has_bb_pod_and_stress'])
        self.assertIsNone(cmp_['staging']['missing_art_baseline'])

    def test_apply_off_control_catches_unexpected_native_write_or_pod_mutation(self):
        before = make_snap(body_gear=[gear_piece('HLP_Bbp', 0, None, is_pod=True, bb_cands=pod_candidates())])
        after_same = make_snap(body_gear=[gear_piece('HLP_Bbp', 0, None, is_pod=True, bb_cands=pod_candidates())])
        after_mut = make_snap(body_gear=[gear_piece('HLP_Bbp', 0, None, is_pod=True, bb_cands=pod_candidates(light_rgb=(1.0, 0.55, 0.15), light_int=1.0))])
        log_ok = 'GEARLOOK player 201 shows 0 variations and 0 variables on 0 pieces, BB 10 percent (1 copies found; would apply; others_gearlooks_apply is off)\n'
        self.assertTrue(smoke.verify_apply_off_control(log_ok, before, after_same, 201)['ok'])
        self.assertFalse(smoke.verify_apply_off_control(log_ok + 'GEARLOOK native calls checked\n', before, after_same, 201)['ok'])
        self.assertFalse(smoke.verify_apply_off_control(log_ok, before, after_mut, 201)['ok'])

    def test_receiver_art_variations_verified_and_unresolved_preserved(self):
        s0 = make_snap(
            porter_gear=[
                gear_piece('HLP_Backpack', 0, 0, variations=('0xaaa',), shader_vars=(sv('0x3a3714ed', [22.0]),)),
                gear_piece('HLP_Cover', 0, 1, variations=('0xbbb',)),
            ],
            body_gear=[],
        )
        s1_good = make_snap(
            porter_gear=[
                gear_piece('HLP_Backpack', 0, 0, variations=('0x111',), held=('0x111', '0xaaa')),
                gear_piece('HLP_Cover', 0, 1, variations=('0x222',), held=('0x222',)),
            ],
            body_gear=[
                gear_piece('HLP_Backpack', 0, None, variations=('0xaaa',), shader_vars=(sv('0x3a3714ed', [22.0]),)),
                gear_piece('HLP_Cover', 0, None, variations=('0x222',)),  # kept existing!
            ],
        )
        log = '\n'.join([
            'GEARLOOK player 201 variation 0xaaa added to piece 0',
            'GEARLOOK player 201 variable 0x3a3714ed part 511 set on piece 0',
            'GEARLOOK player 201 variation 0xbbb on piece 1 is not held by this game; left out',
        ])
        cmp_good = smoke.inventory_reference_comparison(s0, s1_good)
        res = smoke.verify_receiver_art_variations(cmp_good, log, 201)
        self.assertTrue(res['ok'], res)
        self.assertTrue(res['verified'])

        # Mutant: receiver stripped existing 0x222 despite 0xbbb being unresolved -> MUST FAIL.
        s1_stripped = make_snap(
            porter_gear=s1_good['porter_gear'],
            body_gear=[
                s1_good['body_gear'][0],
                gear_piece('HLP_Cover', 0, None, variations=()),
            ],
        )
        res_bad = smoke.verify_receiver_art_variations(smoke.inventory_reference_comparison(s0, s1_stripped), log, 201)
        self.assertFalse(res_bad['ok'])
        self.assertIn('stripped', res_bad['why'])

    def test_receiver_bb_light_verifies_internal_pair_and_bottom_isolation(self):
        want_uneasy = smoke.expected_bb_light('uneasy')
        before_pod = gear_piece('HLP_Bbp', 0, None, is_pod=True, bb_cands=pod_candidates())
        after_pod = gear_piece('HLP_Bbp', 0, None, is_pod=True,
                               bb_cands=pod_candidates(light_rgb=want_uneasy['rgb'], light_int=want_uneasy['intensity']))
        log_ok = '\n'.join([
            'GEARLOOK player 201 BB 40 percent, uneasy',
            'GEARLOOK player 201 variable 0x4358c509 part 511 set on piece 254',
            'GEARLOOK player 201 variable 0x381eb25b part 511 set on piece 254',
        ])
        res = smoke.verify_receiver_bb_light(make_bb(stress=40.0), after_pod, log_ok, 201, before_body_pod=before_pod)
        self.assertTrue(res['ok'], res)
        self.assertTrue(res['bottom_untouched'])

        # Wrong part index (0 instead of 511) MUST FAIL.
        bad_part = gear_piece('HLP_Bbp', 0, None, is_pod=True,
                              bb_cands=pod_candidates(light_rgb=want_uneasy['rgb'], light_int=want_uneasy['intensity'], part=0))
        self.assertFalse(smoke.verify_receiver_bb_light(make_bb(stress=40.0), bad_part, log_ok, 201, before_body_pod=before_pod)['ok'])

        # Writing static bottom light MUST FAIL.
        log_bottom = log_ok + '\nGEARLOOK player 201 variable 0x978e0a1 part 511 set on piece 254\n'
        res_bot = smoke.verify_receiver_bb_light(make_bb(stress=40.0), after_pod, log_bottom, 201, before_body_pod=before_pod)
        self.assertFalse(res_bot['ok'])
        self.assertFalse(res_bot['bottom_untouched'])

        # The same variable on another worn piece is that piece's look, not the pod's light.
        log_other = log_ok + '\nGEARLOOK player 201 variable 0x978e0a1 part 1 set on piece 3\n'
        self.assertTrue(smoke.verify_receiver_bb_light(make_bb(stress=40.0), after_pod, log_other, 201, before_body_pod=before_pod)['ok'])

        # Mutating bottom light floats in memory MUST FAIL.
        mut_bot = gear_piece('HLP_Bbp', 0, None, is_pod=True,
                             bb_cands=pod_candidates(light_rgb=want_uneasy['rgb'], light_int=want_uneasy['intensity'], bottom_int=0.9))
        res_bot2 = smoke.verify_receiver_bb_light(make_bb(stress=40.0), mut_bot, log_ok, 201, before_body_pod=before_pod)
        self.assertFalse(res_bot2['ok'])
        self.assertFalse(res_bot2['bottom_untouched'])

    def test_physical_stress_change_paths_and_missing_input_baseline_reporting(self):
        calm_l = smoke.expected_bb_light('calm')
        str_l = smoke.expected_bb_light('stressed')
        bb_calm = make_bb(stress=10.0, vis=visual_candidates(light_rgb=(1.0, 0.55, 0.15), light_int=1.0))
        bb_stressed = make_bb(stress=80.0, vis=visual_candidates(light_rgb=(1.0, 0.04, 0.02), light_int=2.5))
        pod_calm = gear_piece('HLP_Bbp', 0, None, is_pod=True, bb_cands=pod_candidates(light_rgb=calm_l['rgb'], light_int=calm_l['intensity']))
        pod_stressed = gear_piece('HLP_Bbp', 0, None, is_pod=True, bb_cands=pod_candidates(light_rgb=str_l['rgb'], light_int=str_l['intensity']))
        log_str = 'GEARLOOK player 201 BB 80 percent, stressed\nGEARLOOK player 201 variable 0x4358c509 part 511 set on piece 254\nGEARLOOK player 201 variable 0x381eb25b part 511 set on piece 254\n'

        # 1. Missing stress pad and identical calm baselines -> clean skip naming exact missing input and baseline.
        watch_flat = dict(first=bb_calm, last=bb_calm, changed={})
        miss = smoke.verify_physical_stress_change(watch_flat, pod_calm, pod_calm, '', 201, bb_calm, bb_calm, [], apply_on=True)
        self.assertEqual(miss['status'], 'skipped')
        self.assertFalse(miss['verified'])
        self.assertTrue(miss['missing']['no_stress_setter_invented'])
        self.assertIn('GEARLOOKS_STRESS_PAD', miss['missing']['missing_input'])
        self.assertIn('GEARLOOKS_SAVE_S0', miss['missing']['missing_baseline'])

        # 2. Live physical stress transition via pad + visual inside light moved -> PASS.
        watch_up = dict(first=bb_calm, last=bb_stressed,
                        changed={'visual_light_colour': {}, 'visual_light_intensity': {}})
        ok_live = smoke.verify_physical_stress_change(watch_up, pod_calm, pod_stressed, log_str, 201, bb_calm, bb_calm,
                                                      ['key W 2000'], apply_on=True)
        self.assertEqual((ok_live['status'], ok_live['verified'], ok_live['kind']), ('passed', True, 'live_stress_transition'))

        # 3. Visual bottom light moving with stress -> FAIL.
        watch_bad = dict(first=bb_calm, last=bb_stressed,
                         changed={'visual_light_colour': {}, 'visual_bottom_intensity': {}})
        bad_bot = smoke.verify_physical_stress_change(watch_bad, pod_calm, pod_stressed, log_str, 201, bb_calm, bb_calm,
                                                      ['key W 2000'], apply_on=True)
        self.assertEqual((bad_bot['status'], bad_bot['ok']), ('failed', False))

        # 4. Two-tier known baselines (s0 stressed vs s1 calm) without in-run stress change -> PASS.
        watch_s0_str = dict(first=bb_stressed, last=bb_stressed, changed={})
        ok_two = smoke.verify_physical_stress_change(watch_s0_str, pod_calm, pod_stressed, log_str, 201,
                                                     bb_stressed, bb_calm, [], apply_on=True)
        self.assertEqual((ok_two['status'], ok_two['verified'], ok_two['kind']), ('passed', True, 'two_tier_baseline'))


class Staging(unittest.TestCase):
    """Stable control staging: cumulative log use, receipt freshness against the settled sender, and inconclusive
    (never a fabricated pass or a false mutation failure) when the game itself keeps changing."""

    BODY = '0x9000'

    def _snap(self, variation='0xaaa', body=BODY):
        snap = make_snap(body_gear=[gear_piece('HLP_Backpack', 0, None, variations=(variation,))])
        snap['body'] = body
        return snap

    def test_sent_looks_summary_caps_like_the_wire(self):
        # The retest's sender logged 5 pieces, 1 variation and 19 variables; 22 live variables cap to 19 at MaxVars=6.
        rows = [
            gear_piece('HLP_Ammo', 0, 0, shader_vars=(sv('0x1', [1.0]), sv('0x2', [2.0]))),
            gear_piece('HLP_Head', 6, 1, variations=('0xaaa',),
                       shader_vars=tuple(sv(hex(0x10 + i), [1.0]) for i in range(5))),
            gear_piece('HLP_Bbp', 0, 2, is_pod=True,
                       shader_vars=tuple(sv(hex(0x20 + i), [1.0]) for i in range(5)) + tuple(
                           sv(h, [1.0]) for h in ('0x4358c509', '0x381eb25b', '0x978e0a1', '0x2b11751d'))),   # its lights are not sent
            gear_piece('HLP_Bbp', 1, 3),          # nothing to say
            gear_piece('HLP_Hcuf', 2, 4, shader_vars=tuple(sv(hex(0x30 + i), [1.0]) for i in range(4))),
            gear_piece('HLP_Boot', 0, 5),         # nothing to say
            gear_piece('HLP_Backpack', 0, 6, shader_vars=(sv('0x40', [1.0]), sv('0x41', [2.0]))),
        ]
        summary = smoke.sent_looks_summary(make_snap(porter_gear=rows))
        self.assertEqual((summary['pieces'], summary['variations'], summary['variables']), (5, 1, 18))
        self.assertEqual((smoke.MAX_VARIATIONS, smoke.MAX_VARS), (3, 6))

    def test_only_a_value_the_mod_gave_up_on_is_left_to_the_game(self):
        line = 'GEARLOOK player 201 variable 0x32d5ae44 part 511 does not stay on piece 5: left to the game'
        self.assertEqual(smoke.left_to_game(line, 201), {(5, '0x32d5ae44:511')})
        self.assertEqual(smoke.left_to_game(line, 202), set())
        self.assertEqual(smoke.left_to_game('GEARLOOK player 201 variable 0x32d5ae44 part 511 set on piece 5', 201), set())

    def test_receipt_matches_only_the_settled_sender_not_a_stale_row(self):
        summary = smoke.sent_looks_summary(make_snap(
            porter_gear=[gear_piece('HLP_Backpack', 0, 0, variations=('0xaaa',))]))
        good = dict(pieces=1, variations=1, variables=0)
        self.assertTrue(smoke.receipt_matches_snapshot(good, summary))
        self.assertTrue(smoke.receipt_matches_snapshot(dict(pieces=1), summary))   # a sending row carries only pieces
        self.assertFalse(smoke.receipt_matches_snapshot(dict(pieces=2, variations=1, variables=0), summary))
        self.assertFalse(smoke.receipt_matches_snapshot(dict(pieces=1, variations=2, variables=0), summary))
        self.assertFalse(smoke.receipt_matches_snapshot(dict(pieces=1, variations=1, variables=3), summary))
        self.assertIs(smoke.newest_matching_receipt([dict(pieces=2), good], summary), good)

    def test_settle_waits_through_transient_views_and_reports_instability(self):
        stable, other = self._snap('0xaaa'), self._snap('0xbbb')
        views = [self._snap('0x111'), other, stable, stable]
        got, is_stable, obs = smoke.settle_body_appearance(
            lambda: views.pop(0), self.BODY, timeout=10, interval=0)
        self.assertTrue(is_stable)
        self.assertIs(got, stable)
        self.assertGreaterEqual(len(obs), 4)
        self.assertTrue(all(o['identified'] for o in obs))
        self.assertGreater(len({o['appearance']['gear'][0]['variations'][0] for o in obs}), 1)

        flip = {'n': 0}

        def changing():
            flip['n'] += 1
            return stable if flip['n'] % 2 else other
        got2, is_stable2, obs2 = smoke.settle_body_appearance(
            changing, self.BODY, timeout=0.06, interval=0.02)
        self.assertFalse(is_stable2)
        self.assertEqual(sum(1 for o in obs2 if o['identified']), len(obs2))

    def test_settle_requires_the_identified_body_address(self):
        wrong = self._snap(body='0x1234')
        got, is_stable, obs = smoke.settle_body_appearance(lambda: wrong, self.BODY, timeout=0.001, interval=0)
        self.assertFalse(is_stable)
        self.assertFalse(smoke.body_identified(wrong, self.BODY))
        self.assertIsNone(obs[-1]['appearance'])

    def test_bb_summary_reports_the_exact_pod_guard_and_verified_gear_pod(self):
        bb = make_bb(pod_is_pod=False)
        bb.update(pod_guard='no_pod_component', params_verified=True, inventory_verified=True,
                  pod_component_count=3, pod_matching_components=0,
                  gear_pod='0x6000', gear_pod_is_pod=True)
        summary = smoke._bb_summary(make_snap(bb=bb))
        self.assertEqual((summary['pod_is_pod'], summary['pod_guard']), (False, 'no_pod_component'))
        self.assertEqual((summary['pod_component_count'], summary['pod_matching_components']), (3, 0))
        self.assertEqual((summary['gear_pod'], summary['gear_pod_is_pod']), ('0x6000', True))
        self.assertTrue(summary['visual_light_present'])

    def test_apply_off_control_inconclusive_on_natural_instability_but_write_strict(self):
        before, after = self._snap('0xaaa'), self._snap('0xbbb')
        log = ('GEARLOOK player 201 shows 1 variations and 0 variables on 1 pieces, BB 10 percent '
               '(1 copies found; would apply; others_gearlooks_apply is off)\n')
        unstable = smoke.verify_apply_off_control(
            log, before, after, 201, before_stable=False, after_stable=False)
        self.assertEqual(unstable['status'], 'inconclusive')
        self.assertTrue(unstable['inconclusive'])
        self.assertFalse(unstable['ok'])
        self.assertTrue(unstable['zero_native_writes'])
        self.assertTrue(unstable['would_apply_logged'])

        # A native write stays a hard failure even when the game was unstable.
        written = smoke.verify_apply_off_control(
            log + 'GEARLOOK native calls checked\n', before, after, 201, before_stable=False, after_stable=False)
        self.assertEqual(written['status'], 'failed')
        self.assertFalse(written['zero_native_writes'])

        # Two *settled* but different views are a real mutation; two settled identical views pass.
        self.assertEqual(smoke.verify_apply_off_control(log, before, after, 201)['status'], 'failed')
        same = smoke.verify_apply_off_control(log, before, self._snap('0xaaa'), 201)
        self.assertEqual((same['status'], same['ok'], same['appearance_unchanged']), ('passed', True, True))
        # A receipt that does not describe the settled sender leaves the control inconclusive.
        stale = smoke.verify_apply_off_control(log, before, self._snap('0xaaa'), 201, receipt_fresh=False)
        self.assertEqual(stale['status'], 'inconclusive')
        self.assertIn('receipt', stale['why'])


class Scenario(unittest.TestCase):
    """End-to-end mocked run() tests: passive default, guarded apply pass, partial skip, gate refusal, dwell fail."""

    def _run_fake(self, reader_fn, logs_by_slot, env_extra=None):
        reader_calls = []
        ds_calls = []
        configured_by_slot = {}

        class FakeRuntime:
            ending = {'ok': True}
            def reader(self, slot, script, *args):
                reader_calls.append((slot, script, args))
                doc = reader_fn(slot, script, args, len(reader_calls))
                if (script == 'looks_read.py' and args and args[0] == 'gearlooks'
                        and len(args) > 1 and isinstance(doc, dict)):
                    doc = dict(doc)
                    doc['body'] = args[1]      # the reader echoes the requested partner body address
                return doc
            def cleanup(self, mods, originals, check):
                pass

        class FakeLive:
            def __init__(self, name, tag, port):
                self.name, self.tag, self.port = name, tag, port
                self.runtime = FakeRuntime()
                self.mods, self.originals = [], []
                self.report = {'tag': tag, 'live_verified': False}
                self.ok = True
                self.started = 0.0
                self.tools = KIT

            def setup(self, configure, baseline=('ep3-28h',), launch=True):
                for slot in (0, 1):
                    c = {}
                    configure(c, slot)
                    configured_by_slot[slot] = c

            def ds(self, slot, *args):
                ds_calls.append((slot, args))
                if args and args[0] == 'wait':
                    return 'AUTO in game'
                return ''

            def pad_done(self, slot, lines, timeout=60):
                ds_calls.append((slot, ('pad_done', tuple(lines))))
                return 'PAD script finished'

            def log(self, slot):
                # group_live.Live.log() is the whole log so far (smokelib.LogTail.read), never a delta.
                return logs_by_slot[slot]

            def check(self, name, value):
                self.report[name] = bool(value)
                self.ok = self.ok and bool(value)
                return bool(value)

            def require(self, name, value, essential=True):
                if not self.check(name, value):
                    raise RuntimeError(name)
                return value

            def skip(self, name, why):
                self.report.setdefault('optional', {})[name] = {'result': 'skipped', 'reason': why}

            def alive(self):
                return True

        fake_clock = [0.0]
        def fake_mono():
            return fake_clock[0]
        def fake_sleep(dt):
            fake_clock[0] += dt

        env = {k: v for k, v in os.environ.items() if not k.startswith('GEARLOOKS_')}
        env.update(GEARLOOKS_HOLD_S='6', GEARLOOKS_STEP_S='3', GEARLOOKS_BBWATCH_S='2')
        if env_extra:
            env.update(env_extra)
        fake_mod = type(sys)('group_live')
        fake_mod.Live = FakeLive
        fake_mod.shown_pattern = lambda n: 'OTHERS near 1 connected 1 bodies made 1 shown 1'
        fake_mod.until = lambda fn, timeout, step=0.5: fn()
        buf = io.StringIO()
        with mock.patch.dict(os.environ, env, clear=True), \
             mock.patch.dict(sys.modules, {'group_live': fake_mod}), \
             mock.patch.object(sys, 'argv', ['gearlooks_smoke.py', 't1']), \
             mock.patch.object(smoke.time, 'monotonic', fake_mono), \
             mock.patch.object(smoke.time, 'sleep', fake_sleep), \
             redirect_stdout(buf):
            rc = smoke.run()
        return rc, json.loads(buf.getvalue()), reader_calls, ds_calls, configured_by_slot

    def test_passive_default_preserves_apply_off_and_reports_staging_gaps(self):
        logs = {
            0: '\n'.join([
                'OTHERS near 1 connected 1 bodies made 1 shown 1',
                'GEARBODY player 202 body 4096',
                'GEARLOOK sending 1 pieces with something to say, BB 10 percent',
                'GEARLOOK player 202 shows 1 variations and 0 variables on 1 pieces, BB 10 percent (2 copies found; would apply; others_gearlooks_apply is off)',
            ]) + '\n',
            1: '\n'.join([
                'OTHERS near 1 connected 1 bodies made 1 shown 1',
                'GEARBODY player 201 body 8192',
                'GEARLOOK sending 1 pieces with something to say, BB 10 percent',
                'GEARLOOK player 201 shows 1 variations and 0 variables on 1 pieces, BB 10 percent (2 copies found; would apply; others_gearlooks_apply is off)',
            ]) + '\n',
        }
        bb_calm = make_bb(stress=10.0)
        same_snap = make_snap(
            porter_gear=[gear_piece('HLP_Backpack', 0, 0, variations=('0x111',)),
                         gear_piece('HLP_Bbp', 0, 1, is_pod=True, bb_cands=pod_candidates())],
            body_gear=[gear_piece('HLP_Backpack', 0, None, variations=('0x111',)),
                       gear_piece('HLP_Bbp', 0, None, is_pod=True, bb_cands=pod_candidates())],
            bb=bb_calm,
        )
        def reader(slot, script, args, _n):
            if args[0] == 'bbwatch':
                return dict(first=bb_calm, last=bb_calm, changed={})
            return same_snap
        rc, rep, reader_calls, ds_calls, cfgs = self._run_fake(reader, logs)
        self.assertEqual(rc, 0, rep)
        self.assertEqual(rep['mode'], 'passive')
        self.assertFalse(cfgs[0]['others_gearlooks_apply'])
        self.assertFalse(cfgs[1]['others_gearlooks_apply'])
        self.assertTrue(rep['passive_verified'])
        self.assertTrue(rep['zero_native_writes_while_apply_off'])
        self.assertFalse(rep['live_verified'])
        self.assertIn('receiver_apply_opt_in', rep['optional'])
        self.assertIn('physical_stress_change', rep['optional'])
        self.assertIn('GEARLOOKS_STRESS_PAD', rep['physical_stress_change']['missing']['missing_input'])
        self.assertTrue(all(args[0] in ('gearlooks', 'bbwatch') for _, _, args in reader_calls))
        cmds = [a for _, a in ds_calls if a and a[0] == 'cmd']
        self.assertTrue(all(c == ('cmd', 'puppet.cargo', 'gear', '9') for c in cmds))

    def test_passive_natural_body_instability_is_inconclusive_not_failed(self):
        """The retest's s1 partner body changed on its own during sampling with apply off. That must be reported as
        inconclusive, never fabricated as a pass and never blamed on the apply-off mod."""
        logs = {
            0: '\n'.join([
                'OTHERS near 1 connected 1 bodies made 1 shown 1',
                'GEARBODY player 202 body 4096',
                'GEARLOOK sending 1 pieces with something to say, BB 10 percent',
                'GEARLOOK player 202 shows 1 variations and 0 variables on 1 pieces, BB 10 percent (2 copies found; would apply; others_gearlooks_apply is off)',
            ]) + '\n',
            1: '\n'.join([
                'OTHERS near 1 connected 1 bodies made 1 shown 1',
                'GEARBODY player 201 body 8192',
                'GEARLOOK sending 1 pieces with something to say, BB 10 percent',
                'GEARLOOK player 201 shows 1 variations and 0 variables on 1 pieces, BB 10 percent (2 copies found; would apply; others_gearlooks_apply is off)',
            ]) + '\n',
        }
        bb_calm = make_bb(stress=10.0)
        stable_snap = make_snap(
            porter_gear=[gear_piece('HLP_Backpack', 0, 0, variations=('0x111',)),
                         gear_piece('HLP_Bbp', 0, 1, is_pod=True, bb_cands=pod_candidates())],
            body_gear=[gear_piece('HLP_Backpack', 0, None, variations=('0x111',)),
                       gear_piece('HLP_Bbp', 0, None, is_pod=True, bb_cands=pod_candidates())],
            bb=bb_calm,
        )
        flips = {'n': 0}

        def reader(slot, script, args, _n):
            if args[0] == 'bbwatch':
                return dict(first=bb_calm, last=bb_calm, changed={})
            if slot == 0:
                return stable_snap
            flips['n'] += 1
            variation = '0x111' if flips['n'] % 2 else '0x222'
            return make_snap(
                porter_gear=[gear_piece('HLP_Backpack', 0, 0, variations=('0x111',)),
                             gear_piece('HLP_Bbp', 0, 1, is_pod=True, bb_cands=pod_candidates())],
                body_gear=[gear_piece('HLP_Backpack', 0, None, variations=(variation,)),
                           gear_piece('HLP_Bbp', 0, None, is_pod=True, bb_cands=pod_candidates())],
                bb=bb_calm,
            )

        rc, rep, _, _, _ = self._run_fake(reader, logs)
        # Inconclusive is a distinct verdict: not a pass (so it is never reused as green) and not a failure claim.
        self.assertEqual(rc, 1, rep)
        self.assertFalse(rep['pass'])
        self.assertEqual(rep['outcome'], 'inconclusive')
        self.assertFalse(rep['passive_verified'])
        self.assertFalse(rep['apply_off_conclusive'])
        self.assertTrue(rep['zero_native_writes_while_apply_off'])
        self.assertIn('apply_off_control_s1', rep['inconclusive'])
        self.assertEqual(rep['optional']['apply_off_control_s1']['result'], 'inconclusive')
        self.assertTrue(rep['apply_off_control_s0'])          # the stable copy is still a conclusive control

    def test_guarded_opt_in_apply_full_pass_with_art_and_live_stress_transition(self):
        calm_l = smoke.expected_bb_light('calm')
        str_l = smoke.expected_bb_light('stressed')
        bb_calm = make_bb(stress=10.0, vis=visual_candidates(light_rgb=(1.0, 0.55, 0.15), light_int=1.0))
        bb_str = make_bb(stress=80.0, vis=visual_candidates(light_rgb=(1.0, 0.04, 0.02), light_int=2.5))
        logs = {
            0: '\n'.join([
                'OTHERS near 1 connected 1 bodies made 1 shown 1',
                'GEARBODY player 202 body 4096',
                'GEARLOOK sending 1 pieces with something to say, BB 10 percent',
                'GEARLOOK player 202 shows 1 variations and 0 variables on 1 pieces, BB 10 percent (2 copies found; would apply; others_gearlooks_apply is off)',
            ]) + '\n',
            1: '\n'.join([
                'OTHERS near 1 connected 1 bodies made 1 shown 1',
                'GEARBODY player 201 body 8192',
                'GEARLOOK sending 1 pieces with something to say, BB 10 percent',
                'GEARLOOK native calls checked',
                'GEARLOOK player 201 variation 0xaaa added to piece 0',
                'GEARLOOK player 201 BB 80 percent, stressed',
                'GEARLOOK player 201 variable 0x4358c509 part 511 set on piece 254',
                'GEARLOOK player 201 variable 0x381eb25b part 511 set on piece 254',
            ]) + '\n',
        }
        pad_ran = [False]
        def reader(slot, script, args, call_no):
            if args[0] == 'bbwatch':
                pad_ran[0] = True
                return dict(first=bb_calm, last=bb_str,
                            changed={'visual_light_colour': {}, 'visual_light_intensity': {}})
            if slot == 0:
                return make_snap(
                    porter_gear=[gear_piece('HLP_Backpack', 0, 0, variations=('0xaaa',)),
                                 gear_piece('HLP_Bbp', 0, 1, is_pod=True, bb_cands=pod_candidates())],
                    body_gear=[gear_piece('HLP_Backpack', 0, None, variations=('0x111',)),
                               gear_piece('HLP_Bbp', 0, None, is_pod=True, bb_cands=pod_candidates())],
                    bb=bb_str if pad_ran[0] else bb_calm,
                )
            # s1: before pad has calm pod; after pad has stressed pod + gold backpack variation 0xaaa.
            pod_c = pod_candidates(light_rgb=str_l['rgb'], light_int=str_l['intensity']) if pad_ran[0] else pod_candidates(light_rgb=calm_l['rgb'], light_int=calm_l['intensity'])
            bp_var = ('0xaaa',) if pad_ran[0] else ('0x111',)
            return make_snap(
                porter_gear=[gear_piece('HLP_Backpack', 0, 0, variations=('0x111',), held=('0x111', '0xaaa')),
                             gear_piece('HLP_Bbp', 0, 1, is_pod=True, bb_cands=pod_candidates())],
                body_gear=[gear_piece('HLP_Backpack', 0, None, variations=bp_var),
                           gear_piece('HLP_Bbp', 0, None, is_pod=True, bb_cands=pod_c)],
                bb=bb_calm,
            )
        rc, rep, _, _, cfgs = self._run_fake(reader, logs, env_extra=dict(
            GEARLOOKS_APPLY='1', GEARLOOKS_STRESS_PAD='key W 1500|wait 500'))
        self.assertEqual(rc, 0, rep)
        self.assertFalse(cfgs[0]['others_gearlooks_apply'])
        self.assertTrue(cfgs[1]['others_gearlooks_apply'])
        self.assertEqual(rep['outcome'], 'passed')
        self.assertTrue(rep['live_verified'])
        self.assertTrue(rep['apply_off_control_s0'])
        self.assertTrue(rep['receiver_art_variations_verified'])
        self.assertTrue(rep['receiver_bb_inside_light_verified'])
        self.assertTrue(rep['receiver_bb_bottom_light_untouched'])
        self.assertTrue(rep['physical_stress_change_verified'])
        self.assertTrue(rep['receiver_values_held'])

    def test_guarded_apply_without_stress_pad_reports_exact_missing_baseline_and_honest_live_verified_false(self):
        calm_l = smoke.expected_bb_light('calm')
        bb_calm = make_bb(stress=10.0)
        logs = {
            0: '\n'.join([
                'OTHERS near 1 connected 1 bodies made 1 shown 1',
                'GEARBODY player 202 body 4096',
                'GEARLOOK sending 0 pieces with something to say, BB 10 percent',
                'GEARLOOK player 202 shows 0 variations and 0 variables on 0 pieces, BB 10 percent (1 copies found; would apply; others_gearlooks_apply is off)',
            ]) + '\n',
            1: '\n'.join([
                'OTHERS near 1 connected 1 bodies made 1 shown 1',
                'GEARBODY player 201 body 8192',
                'GEARLOOK sending 0 pieces with something to say, BB 10 percent',
                'GEARLOOK native calls checked',
                'GEARLOOK player 201 BB 10 percent, calm',
                'GEARLOOK player 201 variable 0x4358c509 part 511 set on piece 254',
                'GEARLOOK player 201 variable 0x381eb25b part 511 set on piece 254',
            ]) + '\n',
        }
        def reader(slot, script, args, _n):
            if args[0] == 'bbwatch':
                return dict(first=bb_calm, last=bb_calm, changed={})
            pod_c = pod_candidates(light_rgb=calm_l['rgb'], light_int=calm_l['intensity']) if slot == 1 else pod_candidates()
            return make_snap(
                porter_gear=[gear_piece('HLP_Bbp', 0, 0, is_pod=True, bb_cands=pod_candidates())],
                body_gear=[gear_piece('HLP_Bbp', 0, None, is_pod=True, bb_cands=pod_c)],
                bb=bb_calm,
            )
        rc, rep, _, _, _ = self._run_fake(reader, logs, env_extra=dict(GEARLOOKS_APPLY='1'))
        self.assertEqual(rc, 0, rep)
        self.assertTrue(rep['receiver_light_verified'])
        self.assertFalse(rep['art_variation_verified'])
        self.assertFalse(rep['stress_change_verified'])
        self.assertFalse(rep['live_verified'])
        self.assertIn('physical_stress_change', rep['optional'])
        self.assertIn('receiver_art_verification', rep['optional'])

        # With GEARLOOKS_REQUIRE_STRESS_CHANGE=1, ends cleanly as skipped with exact blocker.
        rc2, rep2, _, _, _ = self._run_fake(reader, logs, env_extra=dict(
            GEARLOOKS_APPLY='1', GEARLOOKS_REQUIRE_STRESS_CHANGE='1'))
        self.assertEqual(rc2, 0, rep2)
        self.assertEqual(rep2['outcome'], 'skipped')
        self.assertFalse(rep2['live_verified'])
        self.assertEqual(rep2['skipped']['kind'], 'missing_stress_staging_or_baseline')

    def test_gate_unavailable_skips_cleanly(self):
        bb_calm = make_bb(stress=10.0)
        logs = {
            0: 'OTHERS near 1 connected 1 bodies made 1 shown 1\nGEARBODY player 202 body 4096\nGEARLOOK sending 0 pieces with something to say, BB 10 percent\nGEARLOOK player 202 shows 0 variations and 0 variables on 0 pieces, BB 10 percent (1 copies found; would apply; others_gearlooks_apply is off)\n',
            1: 'OTHERS near 1 connected 1 bodies made 1 shown 1\nGEARBODY player 201 body 8192\nGEARLOOK sending 0 pieces with something to say, BB 10 percent\nGEARLOOK unavailable: gear looks functions differ\n',
        }
        snap = make_snap(porter_gear=[gear_piece('HLP_Bbp', 0, 0, is_pod=True, bb_cands=pod_candidates())],
                         body_gear=[gear_piece('HLP_Bbp', 0, None, is_pod=True, bb_cands=pod_candidates())],
                         bb=bb_calm)
        reader = lambda slot, script, args, _n: dict(first=bb_calm, last=bb_calm, changed={}) if args[0] == 'bbwatch' else snap
        rc, rep, _, _, _ = self._run_fake(reader, logs, env_extra=dict(GEARLOOKS_APPLY='1'))
        self.assertEqual(rc, 0, rep)
        self.assertEqual(rep['outcome'], 'skipped')
        self.assertFalse(rep['live_verified'])
        self.assertEqual(rep['skipped']['kind'], 'gearlooks_gate_refused')


class Registration(unittest.TestCase):
    def test_dskit_registers_gearlooks_smoke(self):
        text = (KIT / 'dskit').read_text()
        self.assertIn('[gearlooks]="gearlooks_smoke.py 9gl"', text)
        self.assertIn(' gearlooks ', text)
        self.assertIn('gearlooks', feature_smoke.FEATURES)
        self.assertIn('gearlooks', feature_smoke.GROUP_BATCH)
        areas = (KIT / 'smoke-areas.txt').read_text()
        self.assertIn('smoke gearlooks      covers: bodies', areas)
        self.assertIn('mod/gearlook.*', areas)
        backlog = json.loads((KIT / 'backlog.json').read_text())
        self.assertIn('gearlooks', backlog['features']['others-gearlooks']['smokes'])
        docs = ''.join(p.read_text() for p in [KIT.parent / 'README.md', *sorted((KIT.parent / 'docs').glob('*.md'))])
        self.assertIn('`gearlooks`', docs)
        self.assertIn('GEARLOOKS_APPLY', docs)


if __name__ == '__main__':
    unittest.main()
