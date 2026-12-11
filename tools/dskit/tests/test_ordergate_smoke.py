"""Game-free coverage of the B8 order-gate acceptance smoke: its plan and switches, the ORDERGATE/CUTFOLLOW/titleflow
parsers, the claim/holder verdicts, the wide-lock capture and the two-copy scenario on bsmoke_fake's fake games.

The smoke is run exactly as dskit would (argv TAG) with group_live.Live replaced by FakeLive: no Windows, no slot, no
sleeping. A passing world writes the mod's real log lines (`ORDERGATE on`, claimed/follow, the titleflow gate and its
refusal, the synchronized load) and the server's claim event; mutants remove or break one answer and the smoke must
fail with the check that names it. The order gate itself is C++ (mod/ordergate.cpp, its own tests); this proves the kit
scenario drives the supported commands, reads the traces, and judges claim authority, expiration and the applies.
"""
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import feature_smoke  # noqa: E402
import ordergate_smoke as smoke  # noqa: E402

sys.path.insert(0, str(Path(__file__).resolve().parent))
from bsmoke_fake import World, run_smoke  # noqa: E402

SMOKE = KIT / 'ordergate_smoke.py'
MOD_CONFIG = Path(__file__).resolve().parents[3] / 'mod' / 'config.cpp'


def setUpModule():
    """The fake run still goes through the smoke's own input check: put its checkpoint names in the throw-away state."""
    import kitenv
    base = Path(kitenv.STATE) / 'save-baselines'
    for name in ('story-20-order14-split', 'story-20-order14-split-s1'):
        (base / name).mkdir(parents=True, exist_ok=True)
    world = base / 'story-22-order14-friends-done'
    world.mkdir(parents=True, exist_ok=True)
    (world / 'server-world.json').write_text('{}')

TITLE = 'UI state: frontend flags=- next=- page=8:TitleMenu phase=0 layers=0/0 world=0 item=unknown'
WORLD = 'UI state: gameplay flags=- next=- page=0 phase=0 layers=0/0 world=1 item=unknown'
GATE = 'TITLEFLOW Continue/Load gate detour installed'
ON_APPLY = "ORDERGATE on: claims said, the others' story orders held back (detours installed)"
ON_OFF = 'ORDERGATE on: story order claims are said and counted (the detours are off: order_gate_apply)'
CLAIM = 'ORDERGATE claimed order 120'
HELD = 'ORDERGATE order 120 is held by Host Sam: this game follows'
TITLE_REFUSE = 'TITLEFLOW refused title load slot 15 255: waiting for the host to release Continue/Load'
TITLE_RELEASE = 'TITLEFLOW synchronized load nonce 2 slot 15 255: asked the game to load'
CLAIM_EVENT = {'kind': 'orderclaim', 'key': 120, 'value': 1, 'party': 2, 'age': 100}


def offline_env():
    return {k: v for k, v in os.environ.items()
            if not k.startswith(('COOP_', 'DS_', 'ORDERGATE_')) and k not in ('W', 'T', 'EV')}


def dry(*args, **extra):
    env = offline_env(); env.update(extra)
    out = subprocess.run([sys.executable, '-B', str(SMOKE), 'example', '--dry', *args],
                         env=env, cwd=str(KIT.parent), capture_output=True, text=True, timeout=60)
    return out.returncode, (json.loads(out.stdout) if out.returncode == 0 else out.stderr)


def status_line(directive=None):
    line = 'TITLEFLOW status: phase=waiting session=1 nonce=0 leader=0 owner_seen=0 on_title=1 in_world=0 peers=1 ready=0'
    return line + (f' directive={directive}' if directive else '')


def order_source(state=4, result=1):
    return {'orders': {'ok': True, 'why': '', 'total': 1,
                       'entries': {'78': {'id': 120, 'id_hex': '78', 'state': state, 'state_name': 'Progress' if state == 4 else 'Success',
                                          'result': result, 'flags': 0, 'display': 14, 'category': 0}}}}


def ordergate_world(mode='on', *, title=True, apply_line=True, claim=True, follow=True, expire=True, giveup=False,
                    events=True, wide_end=False, wide_refusal=False, start_state=None):
    """A fake two-copy run. Mutants switch one answer off."""
    w = World()
    w.ui_state = start_state if start_state is not None else (TITLE if (mode == 'on' and title) else WORLD)
    state = {'gated': False, 'allowed': False}

    def launch(w, slot, args):
        if mode == 'on':
            if title:
                w.ui_state = TITLE
            w.log(slot, GATE)
        else:
            w.ui_state = WORLD
        if apply_line:
            w.log(slot, ON_APPLY if mode == 'on' else ON_OFF)
        if claim and slot == 0:
            w.log(slot, CLAIM)
        if follow and slot == 1:
            w.log(slot, HELD)
        return ''

    def wait(w, slot, args):
        return 'AUTO in game'

    def status(w, slot, args):
        directive = 'allow_load#2(Host Sam)' if state['allowed'] else 'gate_load#1(Host Sam)' if state['gated'] else None
        w.log(slot, status_line(directive))
        return ''

    def gate(w, slot, args):
        state['gated'] = True
        w.log(0, 'TITLEFLOW lab gate: phase=gate_load session=1 nonce=1 leader=0 owner_seen=0 on_title=1 in_world=0 peers=1 ready=0')
        return ''

    def allow(w, slot, args):
        state['allowed'] = True
        w.log(0, 'TITLEFLOW lab allow: phase=allow_load session=1 nonce=2 leader=0 owner_seen=0 on_title=1 in_world=0 peers=1 ready=0')
        w.log(1, TITLE_RELEASE)
        w.ui_state = WORLD
        return ''

    def pad(w, slot, args):
        if slot == 1 and 'tap ENTER' in ' '.join(args) and state['gated'] and not state['allowed']:
            w.log(1, TITLE_REFUSE)
        return ''

    def stop(w, slot, args):
        w.log(1, 'ORDERGATE claimed order 85')
        if expire:
            w.log(1, CLAIM)   # the follower claims once the stopped holder's lease runs out
        return ''

    def order_request(w, slot, args):
        try:
            fail = int(str(args[-1])) >= 2000000000   # the +2e9 fail request
        except (TypeError, ValueError):
            fail = False
        if giveup and fail:
            w.log(slot, 'ORDERGATE let go of order 120: it is no longer in progress here')
            w.log(1, CLAIM)
        return ''

    def event_view(w, body, token):
        return {'events': [CLAIM_EVENT] if events else [], 'on': True, 'orders': True}

    w.on_ds(r'^launch$', launch)
    w.on_ds(r'^wait AUTO in game', wait)
    w.on_ds(r'titleflow status', status)
    w.on_ds(r'titleflow gate', gate)
    w.on_ds(r'titleflow allow', allow)
    w.on_ds(r'^pad ', pad)
    w.on_ds(r'^stop$', stop)
    w.on_ds(r'puppet\.cargo order', order_request)
    w.reader('--mission', lambda w, slot, args: order_source())
    w.route('GET', r'/coop/policy', lambda w, body, token: {'preset': 'friends', 'settings': [
        {'key': 'story_save', 'value': 'on'}, {'key': 'cargo', 'value': 'on'}]})
    w.route('GET', r'/coop/events', event_view)
    if wide_end:
        # A followed cutscene ended, but no native order call was refused: the capture must name the missing call.
        w.on_ds(r'^launch$', lambda w, slot, args: w.log(slot, 'CUTFOLLOW the followed cutscene row 12 is over here') or '')
    if wide_refusal:
        w.on_ds(r'^launch$', lambda w, slot, args: w.log(
            slot, 'ORDERGATE refused start of order 131: the wide lock after a followed cutscene (party 0)') or '')
    return w


ON_CHECKS = ['server_friends', 'story_save_on', 'cargo_on', 'on_title_s0', 'on_title_s1', 'gate_installed_s0', 'gate_installed_s1', 'host_gate_sent', 'guest_hears_gate',
             'guest_continue_refused', 'refusal_is_continue', 'guest_not_in_world_before_release', 'host_allow_sent',
             'guest_release_load', 'release_is_continue', 'guest_world_after_release', 'host_world',
             'ordergate_on_s0', 'ordergate_on_s1', 'apply_on_s0', 'apply_on_s1', 'claim_observed', 'claim_authority',
             'holder_name_reported', 'order_under_way', 'server_claim_served', 'claim_expired', 'follower_reclaimed',
             'follower_alive', 'crash_records_clean', 'saves_unchanged', 'slots_verified', 'servers_stopped']
GIVEUP_CHECKS = [c for c in ON_CHECKS if c != 'claim_expired'] + ['release_observed']
OFF_CHECKS = ['server_friends', 'story_save_on', 'cargo_on', 'world_s0', 'world_s1', 'auto_in_game_s0', 'auto_in_game_s1', 'ordergate_on_s0', 'ordergate_on_s1',
              'detours_off_s0', 'detours_off_s1', 'claims_still_said', 'no_refusal_lines',
              'crash_records_clean', 'saves_unchanged', 'slots_verified', 'servers_stopped']


def pads(world):
    return [c for c in world.calls if c[0] == 'pad']


def titleflow_commands(world):
    out = []
    for call in world.calls:
        if call[0] == 'ds' and call[2][:3] == ('cmd', 'puppet.cargo', 'titleflow'):
            out.append(' '.join(call[2][2:]))
    return out


class Plan(unittest.TestCase):
    def test_plan_is_game_free_and_names_the_acceptance(self):
        with tempfile.TemporaryDirectory() as folder:
            code, plan = dry()
            self.assertEqual(code, 0, plan)
            self.assertEqual(plan['feature'], 'ordergate')
            self.assertEqual(plan['baseline'], 'story-20-order14-split --per-slot')
            self.assertEqual(plan['copies'], 2)
            self.assertEqual(plan['release'], 'expiry')
            self.assertTrue(plan['writes_game'] and not plan['live_verified'])
            for key in ('order_gate', 'order_gate_apply', 'order_gate_wide_s', 'title_flow', 'title_flow_apply',
                        'share_story_cases', 'case_ledger'):
                self.assertIn(key, plan['config_keys'])
            self.assertEqual(plan['order'], dict(display=14, mission=120, mission_hex='78',
                                                 source='C1 Port Knot: story-20-order14-split, native mission 120 (0x78), display 14'))
            for name in ('guest_continue_refused', 'claim_observed', 'claim_authority', 'claim_expired',
                         'follower_reclaimed', 'detours_off_s0', 'detours_off_s1', 'no_refusal_lines'):
                self.assertIn("'%s'" % name, plan['assertions'])
            commands = ' | '.join(plan['commands'])
            self.assertIn("'titleflow', 'gate'", commands)
            self.assertIn("'titleflow', 'allow', 'continue'", commands)
            self.assertNotIn('titleload', commands)
            self.assertTrue(any('read-only' in step and 'wide lock' in step for step in plan['steps']))
            self.assertTrue(any('read-only capture' in f for f in plan['findings']))
            self.assertIn('story-20-order14-split-s1', plan['seed_baselines'])
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_apply_off_plan(self):
        code, plan = dry(ORDERGATE_APPLY='off')
        self.assertEqual(code, 0, plan)
        self.assertEqual(plan['mode'], 'off')
        self.assertIn("'detours_off_s0'", plan['assertions'])
        self.assertTrue(any('detours are off' in step for step in plan['steps']))

    def test_release_plan(self):
        code, plan = dry(ORDERGATE_RELEASE='giveup')
        self.assertEqual(code, 0, plan)
        self.assertEqual(plan['release'], 'giveup')
        self.assertTrue(any('gives the order up' in step for step in plan['steps']))

    def test_switches(self):
        code, plan = dry(ORDERGATE_MISSION='131', ORDERGATE_DISPLAY='15', ORDERGATE_WIDE_S='0',
                         ORDERGATE_CLAIM_WAIT_S='30', ORDERGATE_EXPIRY_WAIT_S='60')
        self.assertEqual(code, 0, plan)
        self.assertEqual((plan['order']['mission'], plan['order']['display'], plan['wide_s']), (131, 15, 0))
        for bad in (dict(ORDERGATE_MISSION='0'), dict(ORDERGATE_MISSION='x'), dict(ORDERGATE_DISPLAY='0'),
                    dict(ORDERGATE_WIDE_S='301'), dict(ORDERGATE_APPLY='maybe'), dict(ORDERGATE_RELEASE='later'),
                    dict(ORDERGATE_BASELINE='../x'),
                    dict(ORDERGATE_WORLD='a/b'), dict(ORDERGATE_CLAIM_WAIT_S='1'), dict(ORDERGATE_EXPIRY_WAIT_S='40')):
            with self.subTest(bad=bad):
                self.assertNotEqual(dry(**bad)[0], 0)

    def test_a_live_run_needs_a_valid_tag(self):
        out = subprocess.run([sys.executable, '-B', str(SMOKE)], env=offline_env(), cwd=str(KIT.parent),
                             capture_output=True, text=True, timeout=20)
        self.assertNotEqual(out.returncode, 0)
        out = subprocess.run([sys.executable, '-B', str(SMOKE), 'bad tag!'], env=offline_env(), cwd=str(KIT.parent),
                             capture_output=True, text=True, timeout=20)
        self.assertNotEqual(out.returncode, 0)

    @unittest.skipUnless(MOD_CONFIG.exists(), 'the mod checkout is not here')
    def test_config_keys_are_in_the_mods_guard(self):
        code, plan = dry()
        self.assertEqual(code, 0, plan)
        guard = feature_smoke.config_keys(MOD_CONFIG.read_text())
        self.assertFalse(set(plan['config_keys']) - guard, set(plan['config_keys']) - guard)

    def test_the_commands_never_write_game_memory_or_load_a_save(self):
        code, plan = dry()
        self.assertEqual(code, 0, plan)
        source = SMOKE.read_text()
        for unsafe in ('WriteProcessMemory', 'titleload', 'unitlose', 'memwrite'):
            self.assertNotIn(unsafe, source)
        commands = ' '.join(plan['commands'])
        self.assertNotIn('titleload', commands)
        self.assertNotIn("'puppet.cargo', 'deliver'", commands)


class Parsers(unittest.TestCase):
    def test_gate_state(self):
        on = smoke.gate_state(ON_APPLY)
        self.assertEqual((on['apply'], on['off']), (True, False))
        off = smoke.gate_state(ON_OFF)
        self.assertEqual((off['apply'], off['off']), (False, True))
        self.assertIsNone(smoke.gate_state('ORDERGATE unavailable: nope'))

    def test_claim_state_and_judge(self):
        texts = {0: CLAIM, 1: HELD}
        self.assertEqual(smoke.claim_state(CLAIM, 120), dict(claimed=True, held=None, released=False))
        verdict = smoke.judge_claims(texts, 120)
        self.assertEqual((verdict['holder'], verdict['follower'], verdict['holder_name']), (0, 1, 'Host Sam'))
        self.assertIsNone(smoke.judge_claims({0: CLAIM, 1: ''}, 120))
        self.assertIsNone(smoke.judge_claims({0: CLAIM, 1: CLAIM}, 120))
        self.assertIsNone(smoke.judge_claims({0: CLAIM, 1: HELD}, 131))
        self.assertIsNone(smoke.judge_claims({0: CLAIM + '\n' + HELD, 1: HELD}, 120))

    def test_release_and_refusals(self):
        text = ('ORDERGATE let go of order 120: it is no longer in progress here\n'
                'ORDERGATE refused success of order 120: another player holds the order (party 2)\n'
                'ORDERGATE refused start of order 131: the wide lock after a followed cutscene (party 0)')
        self.assertEqual(smoke.claim_state(text, 120)['released'], True)
        rows = smoke.refusals(text, 120)
        self.assertEqual(len(rows), 1)
        self.assertEqual((rows[0]['call'], rows[0]['why']), ('success', 'another player holds the order (party 2)'))
        self.assertEqual(len(smoke.refusals(text)), 2)

    def test_wide_capture(self):
        self.assertEqual(smoke.wide_capture({0: '', 1: ''}, 30)['status'], 'missing_trigger')
        with_end = smoke.wide_capture({0: 'CUTFOLLOW the followed cutscene row 12 is over here'}, 30)
        self.assertEqual(with_end['status'], 'missing_native_call')
        self.assertIn('native story-order start or success', with_end['missing'])
        with_refusal = smoke.wide_capture({1: 'CUTFOLLOW the followed cutscene row 12 is over here\n'
                                                 'ORDERGATE refused start of order 131: the wide lock after a followed cutscene'},
                                          30)
        self.assertEqual(with_refusal['status'], 'observed')
        self.assertEqual(len(with_refusal['refusals']), 1)

    def test_order_row(self):
        self.assertEqual(smoke.order_row(order_source(), 120)['state'], 4)
        self.assertIsNone(smoke.order_row({}, 120))
        self.assertIsNone(smoke.order_row({'orders': {'entries': {}}}, 120))


class Scenario(unittest.TestCase):
    def verdict(self, world, checks, env=None, failing=None):
        report, code = run_smoke('ordergate', world, env=env)
        if failing is None:
            self.assertEqual(code, 0, report.get('error') or {k: v for k, v in report.items() if v is False})
            self.assertTrue(report['pass'])
            for name in checks:
                self.assertIs(report.get(name), True, name)
        else:
            self.assertEqual(code, 1, (failing, report.get('error')))
            self.assertIs(report.get(failing), False, (failing, report))
        return report

    def test_apply_on_claims_authority_expiration_and_the_wide_capture(self):
        w = ordergate_world('on')
        report = self.verdict(w, ON_CHECKS)
        self.assertEqual(report['claims']['holder'], 0)
        self.assertEqual(report['claims']['follower'], 1)
        self.assertEqual(report['expiry_claim'], CLAIM)
        self.assertEqual(report['wide_capture']['status'], 'missing_trigger')
        self.assertEqual(report['optional']['wide_lock']['result'], 'skipped')
        # The load refusal is the guest's own pad.script Continue; the lab titleload verb is never used.
        commands = titleflow_commands(w)
        self.assertLess(commands.index('titleflow gate'), commands.index('titleflow allow continue'))
        self.assertEqual([c[1] for c in pads(w)], [1, 0])
        self.assertIn('tap ENTER', ' '.join(pads(w)[0][2]))
        self.assertNotIn('titleload', ' '.join(' '.join(c[2]) for c in w.calls if c[0] == 'ds'))

    def test_apply_on_names_the_followed_cutscene_gap(self):
        w = ordergate_world('on', wide_end=True)
        report = self.verdict(w, ON_CHECKS)
        self.assertEqual(report['wide_capture']['status'], 'missing_native_call')
        self.assertIn('native story-order start or success', report['wide_capture']['missing'])

    def test_apply_on_observes_a_wide_refusal_when_one_appears(self):
        w = ordergate_world('on', wide_end=True, wide_refusal=True)
        report = self.verdict(w, ON_CHECKS)
        self.assertEqual(report['wide_capture']['status'], 'observed')
        self.assertTrue(report['wide_capture']['refusals'])
        self.assertIs(report.get('wide_lock_observed'), True)

    def test_apply_on_release_by_giving_up(self):
        w = ordergate_world('on', giveup=True)
        report = self.verdict(w, GIVEUP_CHECKS, env={'ORDERGATE_RELEASE': 'giveup'})
        self.assertTrue(report['release_line'].startswith('ORDERGATE let go of order 120'))
        self.assertEqual(report['expiry_claim'], CLAIM)
        self.assertNotIn('claim_expired', report)

    def test_apply_off_shows_the_detours_are_absent(self):
        w = ordergate_world('off')
        report = self.verdict(w, OFF_CHECKS, env={'ORDERGATE_APPLY': 'off'})
        self.assertEqual(report['optional']['native_independent_passage']['result'], 'skipped')
        self.assertEqual(report['optional']['wide_lock']['result'], 'skipped')
        self.assertFalse([c for c in w.calls if c[0] == 'pad'])   # no title load in the apply-off run

    def test_mutants_fail_the_named_check(self):
        cases = [
            ('no_ordergate_on', dict(apply_line=False), ON_CHECKS, 'ordergate_on_s0', None),
            ('no_claim', dict(claim=False), ON_CHECKS, 'claim_observed', None),
            ('no_follow', dict(follow=False), ON_CHECKS, 'claim_observed', None),
            ('no_expiry_claim', dict(expire=False), ON_CHECKS, 'follower_reclaimed', None),
            ('no_server_event', dict(events=False), ON_CHECKS, 'server_claim_served', None),
            ('no_title', dict(title=False), ON_CHECKS, 'on_title_s1', None),
            ('apply_off_no_line', dict(apply_line=False), OFF_CHECKS, 'detours_off_s0', {'ORDERGATE_APPLY': 'off'}),
            ('apply_off_no_claim', dict(claim=False), OFF_CHECKS, 'claims_still_said', {'ORDERGATE_APPLY': 'off'}),
            ('giveup_no_release', dict(giveup=False), GIVEUP_CHECKS, 'release_observed', {'ORDERGATE_RELEASE': 'giveup'}),
        ]
        for name, kwargs, checks, failing, env in cases:
            with self.subTest(name=name):
                self.verdict(ordergate_world('off' if env else 'on', **kwargs), checks, env=env, failing=failing)

    def test_a_failed_ending_is_reported_by_the_standard_cleanup(self):
        w = ordergate_world('on'); w.ending_ok = False
        report, code = run_smoke('ordergate', w)
        self.assertEqual(code, 1)
        self.assertIs(report.get('saves_unchanged'), False)


if __name__ == '__main__':
    unittest.main()
