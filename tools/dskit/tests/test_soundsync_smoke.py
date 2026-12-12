"""Offline coverage for the E4 soundsync acceptance smoke: plan, config-key guard, seeded allow-list parity with
mod/soundrules.cpp, observe/mirror/no-echo/voice-census/far-cull judges, and failure mutants."""
import copy
import json
import os
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import feature_smoke  # noqa: E402
import soundsync_smoke as smoke  # noqa: E402

SMOKE = KIT / 'soundsync_smoke.py'
REPO = Path(__file__).resolve().parents[3]
MOD_CONFIG = REPO / 'mod' / 'config.cpp'
SOUNDRULES_CPP = REPO / 'mod' / 'soundrules.cpp'
SOUNDRULES_H = REPO / 'mod' / 'soundrules.h'


def run(*args, **extra):
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(('COOP_', 'DS_', 'SOUNDSYNC_')) and k not in ('W', 'T', 'EV')}
    env.update(extra)
    return subprocess.run([sys.executable, '-B', str(SMOKE), *args], env=env, capture_output=True, text=True, timeout=20)


def blank_sound():
    return {
        'on': True,
        'tried': True,
        'sound_enabled': True,
        'sound_apply': True,
        'sound_installed': True,
        'voice_enabled': True,
        'voice_apply': False,
        'voice_installed': False,
        'online': True,
        'in_play': True,
        'gated': False,
        'why': '',
        'last_post_error': '',
        'sent_datagrams': 0,
        'sent_items': 0,
        'sent_seeded': 0,
        'sent_unseeded': 0,
        'sent_by_cat': {'foley': 0, 'steps': 0, 'weapon': 0, 'cargo': 0, 'gear': 0, 'bb': 0},
        'sent_by_slot': {'head': 0, 'left foot': 0, 'right foot': 0, 'right hand': 0, 'left hand': 0, 'back': 0, 'hips': 0},
        'sent_events': {},
        'heard_payloads': 0,
        'heard_self': 0,
        'heard_by_source': {},
        'played': 0,
        'played_seeded': 0,
        'played_unseeded': 0,
        'played_by_cat': {'foley': 0, 'steps': 0, 'weapon': 0, 'cargo': 0, 'gear': 0, 'bb': 0},
        'played_by_slot': {'head': 0, 'left foot': 0, 'right foot': 0, 'right hand': 0, 'left hand': 0, 'back': 0, 'hips': 0},
        'played_events': {},
        'played_by_source': {},
        'voices': 0,
        'refused': 0,
        'playing': 0,
        'capture': {
            'posts': 0, 'regs': 0, 'rtpcs': 0, 'unowned': 0, 'denied': 0, 'far_off': 0, 'gated': 0,
            'no_pid': 0, 'repeat': 0, 'rate': 0, 'no_joints': 0, 'sent': 0, 'sent_seeded': 0,
            'sent_unseeded': 0, 'learned': 0, 'recaptured': 0, 'recaptured_events': {},
            'voices': 0, 'voice_dropped': 0, 'ring_dropped': 0, 'labels': {},
        },
        'receive': {
            'payloads': 0, 'bad': 0, 'items': 0, 'voice_items': 0, 'queued': 0, 'queue_full': 0,
            'rate': 0, 'late': 0, 'planned': 0, 'planned_seeded': 0, 'planned_unseeded': 0,
            'voice_planned': 0, 'dupes': 0, 'played_events_by_source': {}, 'refused': {},
        },
        'native': {
            'posted': 0, 'post_failed': 0, 'positioned': 0, 'stopped': 0, 'voices_played': 0,
            'voice_refused': 0, 'faults': 0, 'pool_ignored': 0, 'ext_ignored': 0, 'global_ignored': 0,
        },
        'wire': {'sounds': 0, 'sounded': 0, 'sounds_held': 0, 'sound_refused': 0},
        'voice_census': {
            'reads': 2, 'situations': 423, 'sentences': 1566, 'bad': 0,
            'local_talker': True, 'remote_bodies': 1, 'remote_talkers': 1, 'why': '',
        },
    }


def walk_snapshots():
    b0, b1 = blank_sound(), blank_sound()
    a0, a1 = copy.deepcopy(b0), copy.deepcopy(b1)
    # s0 walks: observes & sends seeded footstep 0x04a0fa03 and foley 0x0c7cef35
    a0['sent_datagrams'] = 4
    a0['sent_items'] = 6
    a0['sent_seeded'] = 6
    a0['sent_by_cat']['steps'] = 4
    a0['sent_by_cat']['foley'] = 2
    a0['sent_by_slot']['left foot'] = 2
    a0['sent_by_slot']['right foot'] = 2
    a0['sent_by_slot']['hips'] = 2
    a0['sent_events'] = {'0x04a0fa03': 4, '0x0c7cef35': 2}
    a0['capture']['posts'] = 12
    a0['capture']['sent'] = 6
    a0['capture']['sent_seeded'] = 6
    # s1 mirrors s0 (201) with zero echo back
    a1['heard_payloads'] = 4
    a1['heard_by_source'] = {'201': 4}
    a1['played'] = 6
    a1['played_seeded'] = 6
    a1['played_by_cat']['steps'] = 4
    a1['played_by_cat']['foley'] = 2
    a1['played_by_slot']['left foot'] = 2
    a1['played_by_slot']['right foot'] = 2
    a1['played_by_slot']['hips'] = 2
    a1['played_events'] = {'0x04a0fa03': 4, '0x0c7cef35': 2}
    a1['played_by_source'] = {'201': 6}
    a1['receive']['played_events_by_source'] = {'201': {'0x04a0fa03': 4, '0x0c7cef35': 2}}
    a1['playing'] = 2
    a1['receive']['payloads'] = 4
    a1['receive']['items'] = 6
    a1['receive']['planned'] = 6
    a1['receive']['planned_seeded'] = 6
    a1['native']['posted'] = 6
    a1['native']['positioned'] = 6
    return b0, a0, b1, a1


class PlanAndRegistration(unittest.TestCase):
    def test_plan_needs_no_session_and_writes_nothing(self):
        with tempfile.TemporaryDirectory() as folder:
            out = run('example', '--dry')
            self.assertEqual(out.returncode, 0, out.stderr)
            plan = json.loads(out.stdout)
            self.assertEqual(plan['feature'], 'soundsync')
            self.assertEqual(plan['baseline'], 'ep3-28h')
            self.assertEqual(plan['copies'], 2)
            self.assertTrue(plan['writes_game'])
            self.assertFalse(plan['live_verified'])
            self.assertEqual(plan['stages'], ['setup', 'census', 'walk', 'voice', 'far'])
            self.assertIn('read-only census', plan['voice_mode'])
            for key in ('others_sound', 'others_sound_apply', 'others_voice', 'others_voice_apply'):
                self.assertIn(key, plan['config_keys'])
            for name in ("'sound_installed_s0'", "'voice_census_readable_both'", "'s0_observed_allowed_sound'",
                         "'s1_mirrored_allowed_sound'", "'exact_seeded_event_mirrored'", "'no_unapproved_events_played'",
                         "'no_replay_capture_s0'", "'no_replay_capture_s1'", "'plays_attributed_to_sender'",
                         "'no_self_heard_both'", "'no_step_echo_from_s1'", "'no_echo_back_to_s0'",
                         "'far_s1_stopped_prior_plays'", "'far_s1_mirrored_nothing'"):
                self.assertIn(name, plan['assertions'])
            self.assertEqual(plan['allowed_sound_scope']['unseeded_approved'], False)
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_switches_and_validation(self):
        out = run('example', '--dry', SOUNDSYNC_WALK_MS='4000', SOUNDSYNC_FAR_MIN_M='110', SOUNDSYNC_FAR_WAIT_S='10')
        self.assertEqual(out.returncode, 0, out.stderr)
        s = json.loads(out.stdout)['settings']
        self.assertEqual((s['walk_ms'], s['far_min_m'], s['far_wait_s']), (4000, 110.0, 10.0))
        voice = json.loads(run('example', '--dry', SOUNDSYNC_VOICE_APPLY='1', SOUNDSYNC_SHOUT_MS='1800').stdout)
        self.assertTrue(voice['settings']['voice_apply'])
        self.assertEqual(voice['settings']['shout_ms'], 1800)
        self.assertIn('native voice replay', voice['voice_mode'])
        self.assertTrue(any('key 5' in step for step in voice['steps']))
        for bad_voice in (dict(SOUNDSYNC_VOICE_APPLY='maybe'), dict(SOUNDSYNC_SHOUT_MS='100'),
                          dict(SOUNDSYNC_VOICE_WAIT_S='1')):
            with self.subTest(bad_voice=bad_voice):
                self.assertNotEqual(run('example', '--dry', **bad_voice).returncode, 0)
        for bad in (
            dict(SOUNDSYNC_WALK_MS='200'),
            dict(SOUNDSYNC_MIN_WALK_M='0'),
            dict(SOUNDSYNC_MIN_SEP_M='1.0'),     # inside OwnRootM = 1.0 m
            dict(SOUNDSYNC_MAX_SEP_M='100.0'),   # at MaxM = 100 m
            dict(SOUNDSYNC_FAR_MIN_M='95.0'),    # not beyond MaxM = 100 m
            dict(SOUNDSYNC_FAR_WAIT_S='5.0'),    # shorter than StopAfterMs = 8.0 s
        ):
            with self.subTest(bad=bad):
                self.assertNotEqual(run('example', '--dry', **bad).returncode, 0)

    def test_bad_or_missing_tag_refused(self):
        self.assertNotEqual(run().returncode, 0)
        self.assertNotEqual(run('bad/tag').returncode, 0)

    @unittest.skipUnless(MOD_CONFIG.exists(), 'mod/config.cpp not present')
    def test_config_keys_are_in_mods_guard(self):
        plan = json.loads(run('example', '--dry').stdout)
        guard = feature_smoke.config_keys(MOD_CONFIG.read_text())
        self.assertFalse(set(plan['config_keys']) - guard, set(plan['config_keys']) - guard)

    @unittest.skipUnless(SOUNDRULES_CPP.exists() and SOUNDRULES_H.exists(), 'soundrules source not present')
    def test_seeded_lists_match_cpp_and_leave_unknown_and_denied_unapproved(self):
        hdr = SOUNDRULES_H.read_text()
        cpp = SOUNDRULES_CPP.read_text()
        consts = {name: f'0x{int(val, 16):08x}'
                  for name, val in re.findall(r'\b((?:Seed|Deny)\w+)\s*=\s*(0x[0-9A-Fa-f]+)', hdr)}
        def parse_array(name):
            m = re.search(rf'const uint32_t {name}\[\]=\{{(.*?)\}};', cpp, re.S)
            self.assertIsNotNone(m, name)
            body = re.sub(r'//[^\n]*', '', m.group(1))
            out = set()
            for tok in re.findall(r'0x[0-9A-Fa-f]+|(?:Seed|Deny)\w+', body):
                out.add(f'0x{int(tok, 16):08x}' if tok.startswith('0x') else consts[tok])
            return out
        cpp_seed = parse_array('SeedEvents')
        cpp_deny = parse_array('DenyEvents')
        self.assertTrue(smoke.SEED_ALLOWED_EVENTS <= cpp_seed)
        self.assertEqual(len(smoke.SEED_STEPS_EVENTS), 15)
        self.assertEqual(len(smoke.SEED_FOLEY_EVENTS), 30)
        self.assertTrue(smoke.SEED_ALLOWED_EVENTS.isdisjoint(cpp_deny))


class JudgesAndMutants(unittest.TestCase):
    def setUp(self):
        self.s = smoke.settings({})

    def test_install_happy_and_voice_apply_mutant(self):
        s0, s1 = blank_sound(), blank_sound()
        log = 'SOUND installed: sound=on voice=census-only\n'
        self.assertTrue(all(smoke.judge_install(s0, s1, log, log).values()))
        # Mutant: voice_apply accidentally enabled
        bad = copy.deepcopy(s1)
        bad['voice_apply'] = True
        bad['voice_installed'] = True
        self.assertFalse(smoke.judge_install(s0, bad, log, log)['sound_installed_s1'])
        # Mutant: install failed
        off = copy.deepcopy(s0)
        off['on'] = False
        off['why'] = 'pin mismatch'
        self.assertFalse(smoke.judge_install(off, s1, 'SOUND off: pin mismatch\n', log)['sound_installed_s0'])

    def test_voice_census_happy_and_mutants(self):
        s0, s1 = blank_sound(), blank_sound()
        verdicts, _ = smoke.judge_voice_census(s0, s1)
        self.assertTrue(all(verdicts.values()), verdicts)
        # Mutant: unreadable sentence group
        bad = copy.deepcopy(s1)
        bad['voice_census']['sentences'] = 0
        bad['voice_census']['why'] = 'the local player has no resident sentence group'
        v, _ = smoke.judge_voice_census(s0, bad)
        self.assertFalse(v['voice_census_readable_both'])
        # Mutant: bad RTTI entry in sentence group
        bad2 = copy.deepcopy(s0)
        bad2['voice_census']['bad'] = 1
        v, _ = smoke.judge_voice_census(bad2, s1)
        self.assertFalse(v['voice_census_no_bad_entries_both'])
        # Mutant: remote talker missing
        bad3 = copy.deepcopy(s1)
        bad3['voice_census']['remote_talkers'] = 0
        v, _ = smoke.judge_voice_census(s0, bad3)
        self.assertFalse(v['voice_census_talkers_present_both'])
        # Mutant: voice played while apply is supposed to be read-only
        bad4 = copy.deepcopy(s1)
        bad4['native']['voices_played'] = 1
        v, _ = smoke.judge_voice_census(s0, bad4)
        self.assertFalse(v['voice_nothing_played_both'])

    def test_voice_install_and_census_in_apply_mode(self):
        s0, s1 = blank_sound(), blank_sound()
        for st in (s0, s1):
            st['voice_apply'] = True
            st['voice_installed'] = True
            st['native']['faults'] = 0
        log = 'SOUND installed: sound=on voice=on\n'
        self.assertTrue(all(smoke.judge_install(s0, s1, log, log, expect_voice=True).values()))
        # Mutant: apply set but the detour did not install
        bad = copy.deepcopy(s1)
        bad['voice_installed'] = False
        self.assertFalse(smoke.judge_install(s0, bad, log, log, expect_voice=True)['sound_installed_s1'])
        # Census stays valid in apply mode (the readability/talker checks are unchanged).
        verdicts, _ = smoke.judge_voice_census(s0, s1, expect_voice=True)
        self.assertTrue(verdicts['voice_apply_state_both'])
        self.assertTrue(verdicts['voice_census_readable_both'])

    def test_voice_play_happy_and_mutants(self):
        b0, b1 = blank_sound(), blank_sound()
        a0, a1 = copy.deepcopy(b0), copy.deepcopy(b1)
        a0['capture']['voices'] = 2
        a0['sent_items'] = 2
        a0['capture']['sent'] = 1
        a1['receive']['voice_items'] = 2
        a1['receive']['voice_planned'] = 2
        a1['native']['voices_played'] = 2
        verdicts, summary = smoke.judge_voice_play(b0, a0, b1, a1, self.s)
        self.assertTrue(all(verdicts.values()), verdicts)
        self.assertEqual(summary['s1_native']['voices_played'], 2)
        # Mutant: nothing played on the receiver.
        no_play = copy.deepcopy(a1)
        no_play['native']['voices_played'] = 0
        self.assertFalse(smoke.judge_voice_play(b0, a0, b1, no_play, self.s)[0]['s1_played_voice'])
        # Mutant: the sender played a voice too (echo).
        echo = copy.deepcopy(a0)
        echo['native']['voices_played'] = 1
        self.assertFalse(smoke.judge_voice_play(b0, echo, b1, a1, self.s)[0]['s0_played_no_voice'])
        # Voices both copies played before the shout are neither the replay nor an echo.
        early0, early1, late0, late1 = (copy.deepcopy(x) for x in (b0, b1, a0, a1))
        early0['native']['voices_played'] = late0['native']['voices_played'] = 2
        early1['native']['voices_played'] = 3
        late1['native']['voices_played'] = 4
        self.assertTrue(all(smoke.judge_voice_play(early0, late0, early1, late1, self.s)[0].values()))
        late1['native']['voices_played'] = 3
        self.assertFalse(smoke.judge_voice_play(early0, late0, early1, late1, self.s)[0]['s1_played_voice'])
        # Mutant: the receiver refused the line.
        refused = copy.deepcopy(a1)
        refused['native']['voice_refused'] = 1
        self.assertFalse(smoke.judge_voice_play(b0, a0, b1, refused, self.s)[0]['s1_voice_not_refused'])

    def test_walk_observe_mirror_no_echo_happy_path(self):
        b0, a0, b1, a1 = walk_snapshots()
        verdicts, summary = smoke.judge_walk(b0, a0, b1, a1, 3.8, 0.05, 5.8, 8.2, self.s)
        self.assertTrue(all(verdicts.values()), verdicts)
        self.assertEqual(summary['matched_seeded_events'], ['0x04a0fa03', '0x0c7cef35'])
        self.assertEqual(summary['unapproved_played_events'], [])
        self.assertEqual(summary['replay_capture_counts'], {'s0': 0, 's1': 0})
        self.assertEqual(summary['plays_by_source'], {'s0': [], 's1': ['201']})

    def test_mutant_s1_echoes_footstep_back_to_s0_fails(self):
        b0, a0, b1, a1 = walk_snapshots()
        # s1 re-captured s0's replayed step and echoed it back to s0
        a1['sent_datagrams'] = 1
        a1['sent_items'] = 1
        a1['sent_by_cat']['steps'] = 1
        a0['heard_payloads'] = 1
        a0['heard_by_source'] = {'202': 1}
        a0['played'] = 1
        a0['played_by_cat']['steps'] = 1
        a0['played_by_source'] = {'202': 1}
        verdicts, _ = smoke.judge_walk(b0, a0, b1, a1, 3.8, 0.05, 5.8, 8.2, self.s)
        self.assertFalse(verdicts['no_step_echo_from_s1'])
        self.assertFalse(verdicts['no_echo_back_to_s0'])

    def test_mutant_self_heard_fails(self):
        b0, a0, b1, a1 = walk_snapshots()
        a0['heard_self'] = 1
        verdicts, _ = smoke.judge_walk(b0, a0, b1, a1, 3.8, 0.05, 5.8, 8.2, self.s)
        self.assertFalse(verdicts['no_self_heard_both'])

        b0, a0, b1, a1 = walk_snapshots()
        a1['heard_by_source']['202'] = 1
        verdicts, _ = smoke.judge_walk(b0, a0, b1, a1, 3.8, 0.05, 5.8, 8.2, self.s)
        self.assertFalse(verdicts['no_self_heard_both'])

    def test_mutant_unapproved_unknown_event_played_fails(self):
        b0, a0, b1, a1 = walk_snapshots()
        a1['played_unseeded'] = 1
        a1['played_events']['0xdeadbeef'] = 1
        verdicts, summary = smoke.judge_walk(b0, a0, b1, a1, 3.8, 0.05, 5.8, 8.2, self.s)
        self.assertFalse(verdicts['no_unapproved_events_played'])
        self.assertEqual(summary['unapproved_played_events'], ['0xdeadbeef'])

    def test_locally_learned_events_and_distinct_listener_foley_are_allowed(self):
        b0, a0, b1, a1 = walk_snapshots()
        known_event = '0x4fce1a38'
        listener_foley = '0x22174d4d'
        a0['sent_events'][known_event] = 2
        a1['played_unseeded'] = 2
        a1['played_events'][known_event] = 2
        a1['receive']['played_events_by_source']['201'][known_event] = 2
        # Both copies independently post the same generic foley hash locally; the listener's native foley reaches s0.
        a1['sent_items'] = 1
        a1['sent_by_cat']['foley'] = 1
        a1['sent_events'][listener_foley] = 1
        a0['sent_events'][listener_foley] = 1
        a0['played'] = 1
        a0['played_events'][listener_foley] = 1
        a0['played_by_source'] = {'202': 1}
        a0['receive']['played_events_by_source'] = {'202': {listener_foley: 1}}
        verdicts, summary = smoke.judge_walk(b0, a0, b1, a1, 3.8, 0.05, 5.8, 8.2, self.s)
        self.assertTrue(verdicts['no_unapproved_events_played'])
        self.assertTrue(verdicts['plays_attributed_to_sender'])
        self.assertTrue(verdicts['no_echo_back_to_s0'])
        # A hash overlap remains on the record, but it is the two locals posting the same foley, not echo.
        self.assertEqual(summary['reflected_events'], [listener_foley])

    def test_replay_reaching_capture_fails_the_normal_trampoline_check(self):
        b0, a0, b1, a1 = walk_snapshots()
        a1['capture']['recaptured'] = 3
        a1['capture']['recaptured_events']['0x0c7cef35'] = 3
        verdicts, summary = smoke.judge_walk(b0, a0, b1, a1, 3.8, 0.05, 5.8, 8.2, self.s)
        self.assertFalse(verdicts['no_replay_capture_s1'])
        self.assertFalse(verdicts['no_echo_back_to_s0'])
        self.assertEqual(summary['replay_capture_counts']['s1'], 3)
        # Two local posts of the same hash without a replay-pool provenance stay clean.
        b0, a0, b1, a1 = walk_snapshots()
        a0['sent_events']['0x0c7cef35'] = 2
        a0['played_events']['0x0c7cef35'] = 2
        a0['played_by_source'] = {'202': 2}
        a0['receive']['played_events_by_source'] = {'202': {'0x0c7cef35': 2}}
        a1['sent_events']['0x0c7cef35'] = 2
        verdicts, summary = smoke.judge_walk(b0, a0, b1, a1, 3.8, 0.05, 5.8, 8.2, self.s)
        self.assertTrue(verdicts['no_replay_capture_s0'])
        self.assertTrue(verdicts['no_replay_capture_s1'])
        self.assertTrue(verdicts['no_echo_back_to_s0'])
        self.assertEqual(summary['reflected_events'], ['0x0c7cef35'])

    def test_peer_attribution_requires_every_play(self):
        b0, a0, b1, a1 = walk_snapshots()
        a1['receive']['played_events_by_source']['201']['0x04a0fa03'] = 3
        verdicts, _ = smoke.judge_walk(b0, a0, b1, a1, 3.8, 0.05, 5.8, 8.2, self.s)
        self.assertFalse(verdicts['plays_attributed_to_sender'])

    def test_mutant_mismatched_event_ids_fails_exact_intersection(self):
        b0, a0, b1, a1 = walk_snapshots()
        a1['played_events'] = {'0x0b509ef4': 4}   # a different seeded ID than what s0 sent
        verdicts, summary = smoke.judge_walk(b0, a0, b1, a1, 3.8, 0.05, 5.8, 8.2, self.s)
        self.assertFalse(verdicts['exact_seeded_event_mirrored'])
        self.assertEqual(summary['matched_seeded_events'], [])

    def test_mutant_held_back_gear_or_bb_sent_fails(self):
        b0, a0, b1, a1 = walk_snapshots()
        a0['sent_by_cat']['gear'] = 1
        verdicts, _ = smoke.judge_walk(b0, a0, b1, a1, 3.8, 0.05, 5.8, 8.2, self.s)
        self.assertFalse(verdicts['s0_held_back_categories_silent'])

    def test_mutant_too_close_or_no_walk_or_post_failed(self):
        b0, a0, b1, a1 = walk_snapshots()
        # Copies within 1 m footstep radius
        v_close, _ = smoke.judge_walk(b0, a0, b1, a1, 3.8, 0.05, 0.8, 6.0, self.s)
        self.assertFalse(v_close['separation_in_range'])
        # s0 did not walk
        v_still, _ = smoke.judge_walk(b0, a0, b1, a1, 0.2, 0.05, 5.8, 8.2, self.s)
        self.assertFalse(v_still['s0_walked'])
        # s1 post failed
        a1['native']['post_failed'] = 1
        v_fail, _ = smoke.judge_walk(b0, a0, b1, a1, 3.8, 0.05, 5.8, 8.2, self.s)
        self.assertFalse(v_fail['s1_mirrored_allowed_sound'])

    def test_far_cull_and_stop_happy_and_mutants(self):
        _, b0, _, b1 = walk_snapshots()
        # After 9.5 s wait, s1 expired earlier plays (playing=0, stopped=6)
        b1['playing'] = 0
        b1['native']['stopped'] = 6
        a0, a1 = copy.deepcopy(b0), copy.deepcopy(b1)
        a0['sent_datagrams'] += 3
        a0['sent_items'] += 4
        verdicts, _ = smoke.judge_far(b0, a0, b1, a1, 124.0, 3.0, self.s)
        self.assertTrue(all(verdicts.values()), verdicts)
        # Mutant: s1 still mirrored a sound past 100 m
        bad_mirror = copy.deepcopy(a1)
        bad_mirror['played'] += 1
        bad_mirror['native']['posted'] += 1
        v, _ = smoke.judge_far(b0, a0, b1, bad_mirror, 124.0, 3.0, self.s)
        self.assertFalse(v['far_s1_mirrored_nothing'])
        # Mutant: StopPlayingID never ran
        bad_stop = copy.deepcopy(a1)
        bad_stop['native']['stopped'] = 0
        v, _ = smoke.judge_far(b0, a0, b1, bad_stop, 124.0, 3.0, self.s)
        self.assertFalse(v['far_s1_stopped_prior_plays'])


if __name__ == '__main__':
    unittest.main()
