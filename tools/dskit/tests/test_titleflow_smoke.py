"""The titleflow smoke game-free: its plan, and the two-copy Continue/Load gate scenario on bsmoke_fake's fake games.

The smoke is run exactly as dskit would (argv TAG) with group_live.Live replaced by FakeLive: no Windows, no slot, no
sleeping. A passing world writes the mod's real log lines (the UI state reader, `titleflow status`, the gate install, the
refusal and the synchronized load) and the server's policy answer; mutants remove or break one answer and the smoke must
fail with the check that names it. The gate itself is C++ (mod/titleflow.cpp, its own tests); this proves the kit scenario
drives the supported commands, reads the title state, and judges refusal and world entry.
"""
import json
import os
import subprocess
import sys
import unittest
import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from bsmoke_fake import World, run_smoke

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import feature_smoke

import modref
MOD_CONFIG = modref.mod_checkout() / 'mod/config.cpp'

TITLE = 'UI state: frontend flags=- next=- page=8:TitleMenu phase=0 layers=0/0 world=0 item=unknown'
LOADING = 'UI state: frontend flags=- next=Loading+SystemPause page=7:ui_loading_screen_menu_view phase=2 layers=4/4 world=0 item=unknown'
WORLD = 'UI state: gameplay flags=- next=- page=none phase=0 layers=0/0 world=1 item=unknown'
GATE = 'TITLEFLOW Continue/Load gate detour installed'
REFUSE = 'TITLEFLOW refused title load slot 15 255: waiting for the host to release Continue/Load'
RELEASE = 'TITLEFLOW synchronized load nonce 2 slot 15 255: asked the game to load'


def status_line(directive=None):
    line = 'TITLEFLOW status: phase=waiting session=1 nonce=0 leader=0 owner_seen=0 on_title=1 in_world=0 peers=1 ready=0'
    return line + (f' directive={directive}' if directive else '')


def titleflow_world(mode='continue', *, gate_installed=True, start_state=TITLE, refuse=True, refusal=REFUSE,
                    release_load=True, world_entry=True, preset='friends', story_save='on', cargo='on', stale_observation=False,
                    newgame=False, ng_accept=True, ng_same=True, ng_lock=True, ng_world=True):
    """A fake title screen and server. Mutants switch one keyword argument off."""
    w = World()
    w.ui_state = start_state
    state = {'gated': False, 'allowed': False}
    ng = {'accepted': False, 'reads': 0}

    def launch(w, slot, args):
        if gate_installed:
            w.log(slot, GATE)
        return ''

    observers = set()

    def observe(w, slot, args):
        if args[-1] == 'on':
            observers.add(slot)
        else:
            observers.discard(slot)
        return ''

    def status(w, slot, args):
        directive = 'allow_load#2(Host Sam)' if state['allowed'] else 'gate_load#1(Host Sam)' if state['gated'] else None
        if slot not in observers:
            observation = 'ng_observe=0 ng_instance=0 ng_accept=0 ng_world=0'
        elif slot == 1 and w.ui_state == WORLD and not stale_observation:
            observation = 'ng_observe=1 ng_instance=0 ng_instance_why=world loaded ng_accept=0 ng_world=0'
        else:
            observation = 'ng_observe=1 ng_instance=1 ng_this=0x10000 ng_ticks=3 ng_age_ms=1'
            if newgame and slot == 0 and ng['accepted'] and ng_accept:
                this = '0x10000' if ng_same else '0xdead00'
                observation += (f' ng_accept=1 ng_accept_this={this} ng_start_type=1 ng_fade=0x1a2b ng_fade_owner=0x3c4d '
                                f'ng_accept_age_ms=5 ng_same_instance={1 if ng_same else 0} '
                                f'ng_lock={1 if ng_lock else 0} ng_lock_seen={1 if ng_lock else 0}')
                ng['reads'] += 1
                if ng_world and ng['reads'] >= 2:
                    observation += ' ng_world=1 ng_flow_ms=800'
            else:
                observation += ' ng_accept=0 ng_world=0'
        w.log(slot, status_line(directive) + ' ' + observation)
        return ''

    def gate(w, slot, args):
        state['gated'] = True
        w.log(0, 'TITLEFLOW lab gate: phase=gate_load session=1 nonce=1 leader=0 owner_seen=0 on_title=1 in_world=0 peers=1 ready=0')
        return ''

    def allow(w, slot, args):
        state['allowed'] = True
        w.log(0, 'TITLEFLOW lab allow: phase=allow_load session=1 nonce=2 leader=0 owner_seen=0 on_title=1 in_world=0 peers=1 ready=0')
        if mode == 'continue' and release_load:
            w.log(1, RELEASE)
            if world_entry:
                w.ui_state = WORLD
        return ''

    def pad(w, slot, args):
        text = ' '.join(args)
        if newgame and slot == 0:
            if 'tap DOWN' in text:      # the title's New Game row: the native accept and its fade follow
                ng['accepted'] = True
            return ''
        if slot != 1 or 'tap ENTER' not in text:
            return ''
        if state['allowed']:            # mode any: the game's own Continue passes the gate
            if mode == 'any' and world_entry:
                w.ui_state = WORLD
        elif state['gated'] and refuse:  # the host holds the gate
            w.log(1, refusal)
        return ''

    def policy(w, body, token):
        return {'preset': preset, 'settings': [{'key': 'story_save', 'value': story_save}, {'key': 'cargo', 'value': cargo}]}

    w.on_ds(r'^launch$', launch)
    w.on_ds(r'titleflow status', status)
    w.on_ds(r'titleflow observe (on|off)', observe)
    w.on_ds(r'titleflow gate', gate)
    w.on_ds(r'titleflow allow', allow)
    w.on_ds(r'^pad ', pad)
    w.route('GET', r'/coop/policy', policy)
    return w


CONTINUE_CHECKS = ['server_friends', 'story_save_on', 'cargo_on', 'on_title_s0', 'on_title_s1', 'gate_installed_s0',
                   'gate_installed_s1', 'host_coord_on_title', 'guest_coord_on_title', 'host_gate_sent', 'guest_hears_gate',
                   'guest_continue_refused', 'refusal_is_continue_slot', 'refusal_waits_for_leader',
                   'guest_not_in_world_after_refusal', 'guest_still_on_title_after_refusal', 'host_allow_sent',
                   'guest_release_load', 'release_is_continue_slot', 'guest_in_world_after_allow', 'alive',
                   'crash_records_clean', 'saves_unchanged', 'slots_verified', 'servers_stopped']
ANY_CHECKS = ['server_friends', 'story_save_on', 'cargo_on', 'on_title_s0', 'on_title_s1', 'gate_installed_s0',
              'gate_installed_s1', 'host_coord_on_title', 'guest_coord_on_title', 'host_gate_sent', 'guest_hears_gate',
              'guest_continue_refused', 'refusal_is_continue_slot', 'refusal_waits_for_leader',
              'guest_not_in_world_after_refusal', 'guest_still_on_title_after_refusal', 'host_allow_sent',
              'guest_hears_allow', 'guest_in_world_after_allow', 'alive', 'crash_records_clean', 'saves_unchanged',
              'slots_verified', 'servers_stopped']
# TITLEFLOW_NEWGAME=1 (the opt-in native New Game observation): the shared title/setup checks and the new evidence.
NEWGAME_CHECKS = ['server_friends', 'story_save_on', 'cargo_on', 'on_title_s0', 'on_title_s1', 'gate_installed_s0',
                  'gate_installed_s1', 'host_coord_on_title', 'guest_coord_on_title', 'title_menu_instance_s0',
                  'title_menu_instance_s1', 'title_observe_before_s0', 'title_no_accept_before_s0', 'title_instance_before_s0',
                  'title_observe_before_s1', 'title_no_accept_before_s1', 'title_instance_before_s1',
                  'newgame_accept', 'newgame_start_type',
                  'newgame_same_instance', 'newgame_lock_seen', 'newgame_world', 'newgame_flow_ms',
                  'newgame_lock_seen_final', 'guest_no_newgame_accept', 'guest_still_on_title',
                  'title_observation_disarmed_s0', 'title_observation_disarmed_s1', 'alive', 'crash_records_clean',
                  'saves_unchanged', 'slots_verified', 'servers_stopped']


def offline_env():
    return {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_')) and k not in ('W', 'T', 'EV')}


def dry(extra_env=None):
    env = offline_env()
    env.update(extra_env or {})
    out = subprocess.run([sys.executable, '-B', str(KIT / 'titleflow_smoke.py'), 'example', '--dry'],
                         env=env, cwd=str(KIT.parent), capture_output=True, text=True, timeout=60)
    return out.returncode, (json.loads(out.stdout) if out.returncode == 0 else out.stderr)


def titleflow_commands(world):
    """The mod's titleflow commands, in call order: 'status', 'gate', 'allow continue', 'allow any'."""
    out = []
    for call in world.calls:
        if call[0] == 'ds' and call[2][:3] == ('cmd', 'puppet.cargo', 'titleflow'):
            out.append(' '.join(call[2][2:]))
    return out


def pads(world):
    return [call for call in world.calls if call[0] == 'pad']


class Plan(unittest.TestCase):
    def test_plan_is_game_free_and_uses_the_supported_commands(self):
        code, plan = dry()
        self.assertEqual(code, 0, plan)
        self.assertEqual(plan['feature'], 'titleflow')
        self.assertFalse(plan['live_verified'])
        self.assertIn('title_flow', plan['config_keys'])
        self.assertTrue({'auto_continue', 'auto_load', 'skip_logos', 'title_flow', 'title_flow_apply'} <= set(plan['config_keys']))
        self.assertIn("c.update(auto_continue=False, auto_load='', skip_logos=True, title_flow=True, title_flow_apply=True, title_flow_session='titleflow-smoke')",
                      plan['configuration'])
        commands = ' | '.join(plan['commands'])
        self.assertIn("'titleflow', 'gate'", commands)
        self.assertIn("'titleflow', 'allow', 'continue'", commands)
        self.assertIn("'titleflow', 'allow', 'any'", commands)     # the pad-allowed mode
        # The lab titleload bypasses the detour, and the lab New Game verbs are never called (the opt-in mode presses
        # New Game through pad.script only).
        self.assertNotIn('titleload', commands)
        self.assertNotIn("'titleflow', 'newgame'", commands)
        self.assertNotIn("'ready'", commands)
        self.assertIn("'guest_continue_refused'", plan['assertions'])
        self.assertIn("'guest_in_world_after_allow'", plan['assertions'])
        self.assertNotIn('newgame', plan)   # the New Game mode is opt-in and its evidence plan is absent by default

    def test_newgame_plan_lists_the_normal_pad_press(self):
        code, plan = dry({'TITLEFLOW_NEWGAME': '1', 'TITLEFLOW_NEWGAME_ROW': '2'})
        self.assertEqual(code, 0, plan)
        self.assertEqual(plan['newgame']['row'], 2)
        self.assertIn('tap DOWN', plan['newgame']['pad'])
        self.assertEqual(plan['newgame']['pad'].count('tap ENTER'), 4)   # the row, the dialog, difficulty, font size
        self.assertIn("'newgame_accept'", plan['assertions'])
        self.assertIn("'newgame_world'", plan['assertions'])
        self.assertNotIn("'titleflow', 'newgame'", ' | '.join(plan['commands']))

    def test_config_keys_are_in_the_mods_guard(self):
        code, plan = dry()
        self.assertEqual(code, 0, plan)
        guard = feature_smoke.config_keys(MOD_CONFIG.read_text())
        self.assertFalse(set(plan['config_keys']) - guard, set(plan['config_keys']) - guard)


class Scenario(unittest.TestCase):
    def verdict(self, world, checks, env=None, failing=None):
        report, code = run_smoke('titleflow', world, env=env)
        if failing is None:
            self.assertEqual(code, 0, report.get('error') or {k: v for k, v in report.items() if v is False})
            self.assertTrue(report['pass'])
            for name in checks:
                self.assertIs(report.get(name), True, name)
        else:
            self.assertEqual(code, 1, (failing, report.get('error')))
            self.assertIs(report.get(failing), False, (failing, report))
        return report

    def test_continue_release_passes_and_drives_the_gate_with_pad(self):
        w = titleflow_world()
        report = self.verdict(w, CONTINUE_CHECKS, env={'TITLEFLOW_RELEASE': 'continue'})
        commands = titleflow_commands(w)
        self.assertLess(commands.index('titleflow gate'), commands.index('titleflow allow continue'))
        self.assertIn('titleflow status', commands)
        # One pad.script Continue, pressed while gated; the lab titleload verb is never used.
        self.assertEqual(len(pads(w)), 1)
        self.assertIn('tap ENTER', ' '.join(pads(w)[0][2]))
        self.assertNotIn('titleload', ' '.join(' '.join(c[2]) for c in w.calls if c[0] == 'ds'))
        self.assertEqual((report['refusal'], report['release']), (REFUSE, RELEASE))

    def test_title_observation_lifetime_and_disarm(self):
        checks = CONTINUE_CHECKS + ['title_menu_instance_s0', 'title_menu_instance_s1',
                                     'title_observation_invalidated', 'title_observation_disarmed_s0',
                                     'title_observation_disarmed_s1']
        self.verdict(titleflow_world(), checks, env={'TITLEFLOW_OBSERVE': '1'})
        self.verdict(titleflow_world(stale_observation=True), checks,
                     env={'TITLEFLOW_OBSERVE': '1'}, failing='title_observation_invalidated')

    def test_any_release_lets_the_guests_own_continue_through_pad(self):
        w = titleflow_world('any')
        self.verdict(w, ANY_CHECKS, env={'TITLEFLOW_RELEASE': 'any'})
        self.assertEqual(len(pads(w)), 2)                                  # the refused one, then the allowed one
        self.assertEqual(w.ui_state, WORLD)
        self.assertIn('titleflow allow any', titleflow_commands(w))

    def test_a_copy_not_on_the_title_sends_no_input(self):
        w = titleflow_world(start_state=LOADING)
        report, code = run_smoke('titleflow', w, env={'TITLEFLOW_RELEASE': 'continue'})
        self.assertEqual(code, 1)
        self.assertIs(report.get('on_title_s1'), False)
        self.assertFalse(pads(w), w.calls)

    def test_a_gate_that_is_not_installed_fails(self):
        self.verdict(titleflow_world(gate_installed=False), CONTINUE_CHECKS, failing='gate_installed_s0')

    def test_a_continue_that_is_not_refused_fails(self):
        self.verdict(titleflow_world(refuse=False), CONTINUE_CHECKS, failing='guest_continue_refused')

    def test_a_refusal_for_another_reason_fails_the_reason_check(self):
        self.verdict(titleflow_world(refusal='TITLEFLOW refused title load slot 15 255: already in the world'),
                     CONTINUE_CHECKS, failing='refusal_waits_for_leader')

    def test_a_refusal_for_another_slot_fails_the_slot_check(self):
        self.verdict(titleflow_world(refusal='TITLEFLOW refused title load slot 1 0: waiting for the host to release Continue/Load'),
                     CONTINUE_CHECKS, failing='refusal_is_continue_slot')

    def test_no_release_load_fails(self):
        self.verdict(titleflow_world(release_load=False), CONTINUE_CHECKS, failing='guest_release_load')

    def test_no_world_after_the_release_fails(self):
        self.verdict(titleflow_world(world_entry=False), CONTINUE_CHECKS, failing='guest_in_world_after_allow')

    def test_the_server_rules_are_required(self):
        self.verdict(titleflow_world(story_save='off'), CONTINUE_CHECKS, failing='story_save_on')
        self.verdict(titleflow_world(cargo='off'), CONTINUE_CHECKS, failing='cargo_on')
        self.verdict(titleflow_world(preset='solo'), CONTINUE_CHECKS, failing='server_friends')

    def test_a_failed_ending_is_reported_by_the_standard_cleanup(self):
        w = titleflow_world(); w.ending_ok = False
        report, code = run_smoke('titleflow', w, env={'TITLEFLOW_RELEASE': 'continue'})
        self.assertEqual(code, 1)
        self.assertIs(report.get('saves_unchanged'), False)

    # TITLEFLOW_NEWGAME=1: a normal pad New Game observed on s0. The guest presses nothing.
    def test_newgame_observation_proves_accept_lock_and_world(self):
        w = titleflow_world(newgame=True)
        report = self.verdict(w, NEWGAME_CHECKS, env={'TITLEFLOW_NEWGAME': '1'})
        # The fake's UI line is the guest's (still on the title); s0's world is the status's ng_world.
        self.assertTrue(report['newgame_world_status'].find('ng_world=1') >= 0)
        pressed = [' '.join(c[2]) for c in w.calls if c[0] == 'ds' and c[2][:1] == ('pad',)]
        self.assertEqual(len(pressed), 1, pressed)                     # one pad script, on s0 only
        self.assertIn('tap DOWN', pressed[0])
        # The lab verbs (titleflow newgame/ready) and the native start are never used.
        self.assertNotIn('titleflow newgame', ' '.join(titleflow_commands(w)))
        self.assertNotIn('titleflow ready', ' '.join(titleflow_commands(w)))
        self.assertTrue(report['newgame_accept_this'] == report['newgame_instances_before']['0'],
                        (report['newgame_accept_this'], report['newgame_instances_before']))

    def test_newgame_without_an_accept_fails(self):
        self.verdict(titleflow_world(newgame=True, ng_accept=False), NEWGAME_CHECKS,
                     env={'TITLEFLOW_NEWGAME': '1'}, failing='newgame_accept')

    def test_newgame_on_another_instance_fails(self):
        self.verdict(titleflow_world(newgame=True, ng_same=False), NEWGAME_CHECKS,
                     env={'TITLEFLOW_NEWGAME': '1'}, failing='newgame_same_instance')

    def test_newgame_without_the_input_lock_fails(self):
        self.verdict(titleflow_world(newgame=True, ng_lock=False), NEWGAME_CHECKS,
                     env={'TITLEFLOW_NEWGAME': '1'}, failing='newgame_lock_seen')

    def test_newgame_without_a_world_fails(self):
        self.verdict(titleflow_world(newgame=True, ng_world=False), NEWGAME_CHECKS,
                     env={'TITLEFLOW_NEWGAME': '1'}, failing='newgame_world')


if __name__ == '__main__':
    unittest.main()
