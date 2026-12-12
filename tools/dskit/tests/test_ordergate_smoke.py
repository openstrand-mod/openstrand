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
    for name in ('story-20-order14-split', 'story-20-order14-split-s1', 'story-25-order15-done'):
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
        self.assertEqual(plan['scenario'], 'lease')
        self.assertEqual(plan['mode'], 'off')
        self.assertIn("'detours_off_s0'", plan['assertions'])
        self.assertTrue(any('detours are off' in step for step in plan['steps']))

    def test_wide_mode_plans(self):
        code, plan = dry(ORDERGATE_MODE='wide')
        self.assertEqual(code, 0, plan)
        self.assertEqual(plan['scenario'], 'wide')
        self.assertEqual(plan['mode'], 'on')
        self.assertEqual(plan['baseline'], 'story-25-order15-done')
        self.assertEqual(plan['recipe'], 'order16')
        self.assertEqual(plan['cutscene_rule'], 'players')
        self.assertEqual(plan['order']['mission'], 130)
        self.assertEqual(plan['order']['display'], 16)
        self.assertTrue(plan['recipe_steps'])
        self.assertTrue(any(st['type'] == 'hold' and st['slots'] == [1] for st in plan['recipe_steps']))
        self.assertTrue(any(st['type'] == 'place' and st['slots'] == [1] for st in plan['recipe_steps']))
        self.assertTrue(any(st['type'] == 'walk_in_trigger' and st['slots'] == [0] for st in plan['recipe_steps']))
        trigger = next(st for st in plan['recipe_steps'] if st['type'] == 'walk_in_trigger')
        self.assertEqual(trigger['settle_seconds'], 40)
        self.assertGreaterEqual(trigger['load_timeout'], 100)
        self.assertIn('story-25-order15-done', plan['checkpoint_needed'])
        self.assertIn('0x1433B80A0', plan['native_call_needed'])
        code_off, plan_off = dry(ORDERGATE_MODE='wide', ORDERGATE_APPLY='off', ORDERGATE_WIDE_S='25')
        self.assertEqual(code_off, 0, plan_off)
        self.assertEqual((plan_off['scenario'], plan_off['mode'], plan_off['wide_s']), ('wide', 'off', 25))
        self.assertTrue(any('apply off control' in step for step in plan_off['steps']))

    def test_wide_switches_refuse_invalid_values(self):
        for bad in (dict(ORDERGATE_MODE='bogus'),
                    dict(ORDERGATE_MODE='wide', ORDERGATE_WIDE_S='0'),
                    dict(ORDERGATE_MODE='wide', ORDERGATE_WIDE_START_SETTLE='0'),
                    dict(ORDERGATE_MODE='wide', ORDERGATE_CUTSCENE_RULE='each'),
                    dict(ORDERGATE_MODE='wide', ORDERGATE_RECIPE='no_such_recipe'),
                    dict(ORDERGATE_MODE='wide', ORDERGATE_LEADER_SLOT='2'),
                    dict(ORDERGATE_MODE='wide', ORDERGATE_WIDE_SKIP='2'),
                    dict(ORDERGATE_MODE='wide', ORDERGATE_EXPECT_NATIVE_MISSION='0')):
            with self.subTest(bad=bad):
                self.assertNotEqual(dry(**bad)[0], 0)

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

    def test_parse_ordergate_status_and_wide_events(self):
        line = ('ORDERGATE status: on=1 apply=1 installed=1 sharing=1 wide_s=30 wide_on=1 wide_left_ms=25000 '
                'opened=1 extended=0 suspended=0 checked=2 story_allowed=0 own=1 not_story=0 refused=1 wide_refused=1 held_refused=0 holding=0')
        st = smoke.parse_ordergate_status(line)
        self.assertEqual((st['installed'], st['wide_s'], st['wide_on'], st['wide_refused'], st['own']), (1, 30, 1, 1, 1))
        self.assertIsNone(smoke.parse_ordergate_status('no status here'))
        log = '\n'.join([
            'CUTFOLLOW this game starts cs02_s03300 by its play fact',
            'CUTFOLLOW the cutscene cs02_s03300 began here',
            'CUTFOLLOW the play fact of cs02_s03300 put back',
            'CUTFOLLOW the followed cutscene cs02_s03300 is over here',
            'CUTFOLLOW the scene cs02_s03300 finished by its local fact ldfp_00130_demo_finished_Cs02s03300 '
            '(def01188-4317-4648-aef4-4b0d10d6bc07)',
            'ORDERGATE wide lock opened for 30 s after followed cutscene cs02_s03300',
            'ORDERGATE refused start of order 130: the wide lock after a followed cutscene',
            'ORDERGATE wide lock closed (checked=1 story_allowed=0 own=0 not_story=0 refused=1 wide=1 held=0 extended=0 suspended=0)',
        ])
        ev = smoke.wide_events(log)
        self.assertEqual(len(ev['started']), 1)
        self.assertEqual(len(ev['began']), 1)
        self.assertEqual(len(ev['restored']), 1)
        self.assertEqual(len(ev['ended']), 1)
        self.assertEqual((ev['opened'][0]['seconds'], ev['opened'][0]['scene'], ev['opened'][0]['detours_off']), (30, 'cs02_s03300', False))
        self.assertEqual(ev['closed'][0]['detail']['wide'], 1)
        self.assertEqual(ev['wide_refusals'][0]['mission'], 130)
        self.assertEqual(len(ev['finished_by_fact']), 1)
        self.assertEqual((ev['finished_by_fact'][0]['fact'], ev['finished_by_fact'][0]['guid']),
                         ('ldfp_00130_demo_finished_Cs02s03300', 'def01188-4317-4648-aef4-4b0d10d6bc07'))

    def test_stale_cutstate_after_the_follow_began(self):
        self.assertTrue(smoke.stale_cutstate_in_log(
            'CUTFOLLOW the cutscene cs02_s03300 began here\n'
            'UI state: cutscene flags=Cutscene+BossBattle page=unknown world=1\n'))
        self.assertFalse(smoke.stale_cutstate_in_log('UI state: cutscene flags=Cutscene+BossBattle world=1'))
        self.assertFalse(smoke.stale_cutstate_in_log(
            'CUTFOLLOW the cutscene cs02_s03300 began here\nUI state: gameplay flags=BossBattle world=1\n'))
        self.assertFalse(smoke.stale_cutstate_in_log(
            'CUTFOLLOW the cutscene cs02_s03300 began here\nUI state: gameplay flags=Cutscene world=1\n'))

    def test_story_order_diffs_ignores_standard_orders_and_tracks_start_and_success(self):
        before = {'orders': {'entries': {
            '82': {'id': 130, 'id_hex': '82', 'state': 1, 'state_name': 'Available', 'result': 1, 'flags': 0, 'display': 16, 'category': 0},
            '200': {'id': 512, 'id_hex': '200', 'state': 1, 'state_name': 'Available', 'result': 1, 'flags': 0, 'display': 99, 'category': 2},
        }}}
        after = {'orders': {'entries': {
            '82': {'id': 130, 'id_hex': '82', 'state': 4, 'state_name': 'Progress', 'result': 2, 'flags': 0, 'display': 16, 'category': 0},
            '200': {'id': 512, 'id_hex': '200', 'state': 4, 'state_name': 'Progress', 'result': 2, 'flags': 0, 'display': 99, 'category': 2},
        }}}
        diffs = smoke.story_order_diffs(before, after)
        self.assertEqual(len(diffs), 1)
        self.assertEqual((diffs[0]['mission'], diffs[0]['started'], diffs[0]['succeeded']), (130, True, False))

    def test_order16_preconditions_guard(self):
        good = {'ok': True, 'facts': {
            'ldfp_00120_start': {'value': 1},
            'ldfp_00120_success': {'value': 1},
            'ldfp_00130_demo_finished_Cs02s03300': {'value': 0},
            'ldfn_00130_demo_playing_Cs02s03300_trigger_once': {'value': 0},
        }}
        self.assertTrue(smoke.check_order16_preconditions({0: good, 1: good}, 0, 1)['ok'])
        bad = {'ok': True, 'facts': dict(good['facts'], ldfp_00130_demo_finished_Cs02s03300={'value': 1})}
        res = smoke.check_order16_preconditions({0: good, 1: bad}, 0, 1)
        self.assertFalse(res['ok'])
        self.assertTrue(any('ldfp_00130_demo_finished_Cs02s03300=1' in m for m in res['mismatches']))
        unreadable = smoke.check_order16_preconditions({0: {'ok': False, 'why': 'no db'}, 1: good}, 0, 1)
        self.assertFalse(unreadable['ok'])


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


CUTSCENE_UI = 'UI state: gameplay flags=Cutscene+BossBattle next=- page=0 phase=0 layers=0/0 world=1 item=unknown'
WIDE_ON_CHECKS = [
    'server_friends', 'story_save_on', 'cargo_on', 'cutscene_rule_not_each',
    'world_s0', 'world_s1', 'auto_in_game_s0', 'auto_in_game_s1',
    'ordergate_on_s0', 'ordergate_on_s1', 'cutfollow_on_s0', 'cutfollow_on_s1',
    'apply_on_s0', 'apply_on_s1', 'status_before_s0', 'status_before_s1',
    'detours_installed_match_s0', 'detours_installed_match_s1', 'wide_s_configured_s0', 'wide_s_configured_s1',
    'completion_fact_baseline_s0', 'completion_fact_baseline_s1', 'completion_fact_uuid_s0', 'completion_fact_uuid_s1',
    'recipe_ok', 'follower_trigger_untouched', 'followed_cutscene_started', 'followed_cutscene_ended',
    'completion_fact_true_s0', 'completion_fact_true_s1', 'completion_fact_finished',
    'follower_cutstate_still_cutscene',
    'no_leader_wide_lock', 'wide_lock_opened', 'wide_lock_closed', 'both_alive',
    'wide_lock_suppressed_native_call', 'crash_records_clean', 'saves_unchanged', 'slots_verified', 'servers_stopped',
]
WIDE_OFF_CHECKS = [
    'server_friends', 'story_save_on', 'cargo_on', 'cutscene_rule_not_each',
    'world_s0', 'world_s1', 'auto_in_game_s0', 'auto_in_game_s1',
    'ordergate_on_s0', 'ordergate_on_s1', 'cutfollow_on_s0', 'cutfollow_on_s1',
    'detours_off_s0', 'detours_off_s1', 'status_before_s0', 'status_before_s1',
    'detours_installed_match_s0', 'detours_installed_match_s1', 'wide_s_configured_s0', 'wide_s_configured_s1',
    'completion_fact_baseline_s0', 'completion_fact_baseline_s1', 'completion_fact_uuid_s0', 'completion_fact_uuid_s1',
    'recipe_ok', 'follower_trigger_untouched', 'followed_cutscene_started', 'followed_cutscene_ended',
    'completion_fact_true_s0', 'completion_fact_true_s1', 'completion_fact_finished',
    'follower_cutstate_still_cutscene',
    'no_leader_wide_lock', 'wide_lock_opened', 'wide_lock_closed', 'both_alive',
    'no_refusal_lines', 'detours_not_installed_follower', 'native_call_unblocked_when_apply_off',
    'crash_records_clean', 'saves_unchanged', 'slots_verified', 'servers_stopped',
]


def order16_orders(state130=1, result130=1, state131=1):
    names = {1: 'Available', 4: 'Progress', 16: 'Success'}
    return {'orders': {'ok': True, 'why': '', 'total': 3, 'entries': {
        '78': {'id': 120, 'id_hex': '78', 'state': 16, 'state_name': 'Success', 'result': 4, 'flags': 0, 'display': 14, 'category': 0},
        '82': {'id': 130, 'id_hex': '82', 'state': state130, 'state_name': names.get(state130, str(state130)),
               'result': result130, 'flags': 0, 'display': 16, 'category': 0},
        '83': {'id': 131, 'id_hex': '83', 'state': state131, 'state_name': names.get(state131, str(state131)),
               'result': 2 if state131 == 4 else 1, 'flags': 0, 'display': 17, 'category': 0},
    }}}


def wide_world(mode='on', *, wide_s=30, status_wide_s=None, cutfollow_on=True, pre_finished=False,
               follower_self_triggered=False, emit_cut_end=True, emit_completion_fact=True,
               completion_guid=None, follower_cutstate_stale=True,
               emit_wide_open=True, open_seconds=None,
               emit_wide_close=True, leader_opens_wide=False, native_call='refuse',
               advance_despite_refusal=False, force_installed_on_off=False, stray_refusal_on_off=False,
               leader_progress=True, different_order_advanced=False, followed_result=2,
               started_scene='cs02_s03300'):
    """A fake two-copy ORDERGATE_MODE=wide run driving storysteps order16 and wide-lock diagnostics."""
    w = World()
    w.ui_state = WORLD
    status_wide_s = wide_s if status_wide_s is None else status_wide_s
    open_seconds = wide_s if open_seconds is None else open_seconds
    installed = 1 if (mode == 'on' or force_installed_on_off) else 0
    st = {
        'facts': {
            0: {'ldfp_00120_start': 1, 'ldfp_00120_success': 1, 'ldfn_00130_is_near_107': 0,
                'ldfn_00130_demo_playing_Cs02s03300_trigger_once': 0, 'ldfn_00130_demo_playing_Cs02s03300': 0,
                'ldfp_00130_demo_finished_Cs02s03300': 1 if pre_finished else 0, 'ldfn_00130_spawned_catcher': 0,
                'ldfp_00130_start': 0, 'ldfp_00130_progress': 0, 'ldfp_00130_success': 0},
            1: {'ldfp_00120_start': 1, 'ldfp_00120_success': 1, 'ldfn_00130_is_near_107': 0,
                'ldfn_00130_demo_playing_Cs02s03300_trigger_once': 0, 'ldfn_00130_demo_playing_Cs02s03300': 0,
                'ldfp_00130_demo_finished_Cs02s03300': 1 if pre_finished else 0, 'ldfn_00130_spawned_catcher': 0,
                'ldfp_00130_start': 0, 'ldfp_00130_progress': 0, 'ldfp_00130_success': 0},
        },
        'phase': 'before',   # before -> cutscene -> open -> closed
        'order130_state': 1,
        'order130_result': 1,
        'status_asks': {0: 0, 1: 0},
    }

    def launch(w, slot, args):
        w.ui_states[slot] = WORLD
        w.log(slot, ON_APPLY if mode == 'on' else ON_OFF)
        if cutfollow_on or slot == 0:
            w.log(slot, 'CUTFOLLOW on: a story cutscene one player starts is started in the others\' games (their own play fact, or the scene streamed in first)')
        return ''

    def place(w, slot, args):
        x = float(args[3])
        if slot == 0 and abs(x - (-1984.4)) < 1.0:
            st['facts'][0]['ldfn_00130_is_near_107'] = 1
        elif slot == 1 and abs(x - (-1984.4)) < 1.0:
            st['facts'][1]['ldfn_00130_is_near_107'] = 1
        elif slot == 0 and abs(x - (-1935.0)) < 1.0:
            st['facts'][0]['ldfn_00130_demo_playing_Cs02s03300_trigger_once'] = 1
            st['facts'][0]['ldfn_00130_demo_playing_Cs02s03300'] = 1
            if follower_self_triggered:
                st['facts'][1]['ldfn_00130_demo_playing_Cs02s03300_trigger_once'] = 1
            st['phase'] = 'cutscene'
            w.ui_states[0] = CUTSCENE_UI
            w.ui_states[1] = CUTSCENE_UI
            w.log(1, f'CUTFOLLOW this game starts {started_scene} by its play fact',
                  f'CUTFOLLOW the cutscene {started_scene} began here',
                  'CUTFOLLOW the play fact of cs02_s03300 put back')
        return ''

    def pad(w, slot, args):
        if 'F10' in ' '.join(args) and slot == 1:
            for s in (0, 1):
                st['facts'][s]['ldfn_00130_demo_playing_Cs02s03300'] = 0
                st['facts'][s]['ldfp_00130_demo_finished_Cs02s03300'] = 1
                st['facts'][s]['ldfn_00130_spawned_catcher'] = 1
                w.ui_states[s] = WORLD
            # The follower leaves the cutscene kind set and enters the catcher fight: the old quiet end never came.
            if follower_cutstate_stale:
                w.ui_states[1] = CUTSCENE_UI
            st['phase'] = 'open'
            if emit_cut_end:
                w.log(1, 'CUTFOLLOW the followed cutscene cs02_s03300 is over here')
            if emit_completion_fact:
                guid = completion_guid or smoke.COMPLETION_GUID
                w.log(1, f'CUTFOLLOW the scene cs02_s03300 finished by its local fact {smoke.COMPLETION_FACT} ({guid})')
            if leader_opens_wide:
                w.log(0, f'ORDERGATE wide lock opened for {open_seconds} s after followed cutscene cs02_s03300')
            if emit_wide_open:
                tail = ' (detours off: order_gate_apply)' if mode == 'off' else ''
                w.log(1, f'ORDERGATE wide lock opened for {open_seconds} s after followed cutscene cs02_s03300{tail}')
            if mode == 'on':
                if native_call == 'refuse':
                    w.log(1, 'ORDERGATE refused start of order 130: the wide lock after a followed cutscene')
                    if advance_despite_refusal:
                        st['order130_state'], st['order130_result'] = 4, 2
                elif native_call == 'slip':
                    st['order130_state'], st['order130_result'] = 4, 2
                elif native_call == 'followed':
                    st['order130_state'], st['order130_result'] = 4, followed_result
            else:
                if stray_refusal_on_off:
                    w.log(1, 'ORDERGATE refused start of order 130: the wide lock after a followed cutscene')
                if native_call == 'unblocked':
                    st['order130_state'], st['order130_result'] = 4, 2
                    st['facts'][1]['ldfp_00130_start'] = 1
                    st['facts'][1]['ldfp_00130_progress'] = 1
            if emit_wide_close:
                checked = 1 if (mode == 'on' and native_call in ('refuse', 'slip')) else 0
                story_allowed = 1 if (mode == 'on' and native_call == 'slip') else 0
                refused = 1 if (mode == 'on' and native_call == 'refuse') else 0
                w.log(1, f'ORDERGATE wide lock closed (checked={checked} story_allowed={story_allowed} own=0 not_story=0 refused={refused} wide={refused} held=0 extended=0 suspended=0)')
                st['phase'] = 'closed'
        return ''

    def og_status(w, slot, args):
        st['status_asks'][slot] += 1
        opened = 1 if (slot == 1 and st['phase'] in ('open', 'closed')) else 0
        wide_on = 1 if (slot == 1 and st['phase'] == 'open') else 0
        left = 20000 if wide_on else 0
        checked = 1 if (slot == 1 and mode == 'on' and st['phase'] in ('open', 'closed') and native_call in ('refuse', 'slip')) else 0
        story_allowed = 1 if (slot == 1 and mode == 'on' and st['phase'] in ('open', 'closed') and native_call == 'slip') else 0
        refused = 1 if (slot == 1 and ((mode == 'on' and st['phase'] in ('open', 'closed') and native_call == 'refuse') or (mode == 'off' and stray_refusal_on_off and st['phase'] in ('open', 'closed')))) else 0
        w.log(slot, f'ORDERGATE status: on=1 apply={1 if mode == "on" else 0} installed={installed} sharing=1 '
                    f'wide_s={status_wide_s} wide_on={wide_on} wide_left_ms={left} opened={opened} extended=0 suspended=0 '
                    f'checked={checked} story_allowed={story_allowed} own=0 not_story=0 '
                    f'refused={refused} wide_refused={refused} held_refused=0 holding=0')
        return ''

    def read_obj(w, slot, args):
        names = [a.split('=', 1)[1] for a in args if str(a).startswith('fact=')]
        uuids = {smoke.COMPLETION_FACT: smoke.COMPLETION_GUID}
        return {'ok': True, 'factdb_readable': True, 'mission_system': '0x1', 'fact_database': '0x2',
                'facts': {n: {'value': st['facts'][slot].get(n, 0), 'where': 'factdb',
                              'uuid': uuids.get(n, '00000000-0000-0000-0000-000000000000')} for n in names},
                'unknown': [], 'bad_presets': [], 'bad_cores': []}

    w.on_ds(r'^launch$', launch)
    w.on_ds(r'^wait AUTO in game', lambda w, slot, args: 'AUTO in game')
    w.on_ds(r'puppet\.ride place', place)
    w.on_ds(r'^pad ', pad)
    w.on_ds(r'ordergate status', og_status)
    w.reader('--json', read_obj)
    def read_orders(w, slot, args):
        after = st['phase'] in ('open', 'closed')
        if slot == 1:
            return order16_orders(st['order130_state'], st['order130_result'],
                                  4 if after and different_order_advanced else 1)
        return order16_orders(4, 2) if after and native_call == 'followed' and leader_progress else order16_orders()

    w.reader('--mission', read_orders)
    w.route('GET', r'/coop/policy', lambda w, body, token: {'preset': 'friends', 'settings': [
        {'key': 'story_save', 'value': 'on'}, {'key': 'cargo', 'value': 'on'}, {'key': 'cutscene_skip', 'value': 'players'}]})
    return w


class WideScenario(unittest.TestCase):
    def verdict(self, world, checks=(), env=None, failing=None, expect_skip=False):
        run_env = {'ORDERGATE_MODE': 'wide'}
        if env:
            run_env.update(env)
        report, code = run_smoke('ordergate', world, env=run_env)
        if failing is not None:
            self.assertEqual(code, 1, (failing, report.get('error')))
            self.assertIs(report.get(failing), False, (failing, report))
            return report
        self.assertEqual(code, 0, report.get('error') or {k: v for k, v in report.items() if v is False})
        self.assertTrue(report['pass'])
        for name in checks:
            self.assertIs(report.get(name), True, name)
        if expect_skip:
            self.assertEqual(report.get('outcome'), 'skipped')
            self.assertFalse(report.get('live_verified'))
        else:
            self.assertTrue(report.get('live_verified'))
        return report

    def test_wide_apply_on_suppresses_native_story_order_call(self):
        w = wide_world('on', native_call='refuse')
        report = self.verdict(w, WIDE_ON_CHECKS)
        self.assertEqual(report['wide_verdict']['native']['status'], 'suppressed')
        # Follower was staged at DP 107 arrival and then 27 m outside the trigger volume; leader entered trigger.
        places = [(c[1], float(c[2][3])) for c in w.calls if c[0] == 'ds' and c[2][:3] == ('cmd', 'puppet.ride', 'place')]
        self.assertTrue(any(s == 1 and abs(x - (-1984.4)) < 0.1 for s, x in places))
        self.assertTrue(any(s == 1 and abs(x - (-1960.0)) < 0.1 for s, x in places))
        self.assertTrue(any(s == 0 and abs(x - (-1935.0)) < 0.1 for s, x in places))

    def test_wide_apply_off_control_allows_native_story_order_call(self):
        w = wide_world('off', native_call='unblocked')
        report = self.verdict(w, WIDE_OFF_CHECKS, env={'ORDERGATE_APPLY': 'off'})
        self.assertEqual(report['wide_verdict']['native']['status'], 'unblocked_control')
        self.assertEqual(report['wide_verdict']['native']['unblocked'][0]['mission'], 130)

    def test_wide_allows_the_same_followed_order_without_claiming_suppression(self):
        checks = [c for c in WIDE_ON_CHECKS if c != 'wide_lock_suppressed_native_call']
        report = self.verdict(wide_world(native_call='followed'), checks + ['wide_lock_same_followed_order_allowed'])
        native = report['wide_verdict']['native']
        self.assertEqual(native['status'], 'followed_order_allowed')
        self.assertEqual(native['allowed_followed_starts'][0]['mission'], 130)
        self.assertFalse(native['suppression_proven'])
        self.assertNotIn('wide_lock_suppressed_native_call', report)

    def test_same_followed_order_mutants_fail_closed(self):
        # Break one part of the permitted start. A separate refusal or an expected-mission filter must never
        # conceal a different order's advance; these are fake-game mutants, like the other smoke protections.
        cases = [
            ('leader_did_not_start', dict(leader_progress=False), None),
            ('wrong_result', dict(followed_result=4), None),
            ('different_scene', dict(started_scene='cs02_s03400'), None),
            ('no_local_completion', dict(emit_completion_fact=False), None),
            ('wrong_local_completion', dict(completion_guid='11111111-2222-3333-4444-555555555555'), None),
            ('follower_self_triggered', dict(follower_self_triggered=True), None),
            ('different_order_also_started', dict(different_order_advanced=True), None),
            ('expected_mission_hides_other_order', dict(different_order_advanced=True),
             {'ORDERGATE_EXPECT_NATIVE_MISSION': '130'}),
        ]
        for name, kwargs, env in cases:
            with self.subTest(name=name):
                self.verdict(wide_world(native_call='followed', **kwargs), env=env,
                             failing='wide_lock_suppressed_native_call')
        for expect in (None, {'ORDERGATE_EXPECT_NATIVE_MISSION': '130'}):
            with self.subTest(refusal_hides_other_order=expect):
                self.verdict(wide_world(native_call='refuse', different_order_advanced=True), env=expect,
                             failing='wide_lock_suppressed_native_call')

    def test_wide_apply_off_completion_fact_control(self):
        # The explicit apply-off control also proves the exact completion fact ends the stale Cutscene+BossBattle follow.
        w = wide_world('off', native_call='unblocked')
        report = self.verdict(w, WIDE_OFF_CHECKS, env={'ORDERGATE_APPLY': 'off'})
        self.assertTrue(report['wide_verdict']['completion_fact_finished'])
        self.assertTrue(report['follower_cutstate_still_cutscene'])
        opened = report['wide_verdict']['follower_events']['opened']
        self.assertEqual(len(opened), 1)
        self.assertIn('(detours off: order_gate_apply)', opened[0]['line'])
        self.assertFalse(report['wide_verdict']['native']['refusals'])
        self.assertTrue(report['wide_verdict']['native']['detours_not_installed'])

    def test_wide_apply_on_skips_with_exact_diagnostics_when_no_native_call_fires(self):
        w = wide_world('on', native_call='none')
        checks = [c for c in WIDE_ON_CHECKS if c != 'wide_lock_suppressed_native_call']
        report = self.verdict(w, checks, expect_skip=True)
        self.assertEqual(report['wide_verdict']['native']['status'], 'missing_native_call')
        opt = report['optional']['wide_lock_native_suppression']
        self.assertEqual(opt['result'], 'skipped')
        self.assertIn('0x1433B80A0', opt['reason'])

    def test_wide_apply_off_skips_with_exact_diagnostics_when_no_native_call_fires(self):
        w = wide_world('off', native_call='none')
        checks = [c for c in WIDE_OFF_CHECKS if c != 'native_call_unblocked_when_apply_off']
        report = self.verdict(w, checks, env={'ORDERGATE_APPLY': 'off'}, expect_skip=True)
        self.assertEqual(report['wide_verdict']['native']['status'], 'missing_native_call')
        self.assertEqual(report['optional']['native_call_unblocked_when_apply_off']['result'], 'skipped')

    def test_wide_preflight_guard_skips_without_moving_porters_on_wrong_checkpoint(self):
        w = wide_world('on', pre_finished=True)
        report = self.verdict(w, expect_skip=True)
        self.assertFalse(report['checkpoint_guard']['ok'])
        self.assertEqual(report['optional']['wide_lock_checkpoint']['result'], 'skipped')
        self.assertIn('story-25-order15-done', report['optional']['wide_lock_checkpoint']['reason'])
        # Neither porter may be teleported when preconditions fail.
        self.assertFalse([c for c in w.calls if c[0] == 'ds' and c[2][:3] == ('cmd', 'puppet.ride', 'place')])

    def test_wide_missing_baseline_exits_2_naming_checkpoint_state(self):
        w = wide_world('on')
        report, code = run_smoke('ordergate', w, env={'ORDERGATE_MODE': 'wide', 'ORDERGATE_BASELINE': 'missing-checkpoint'})
        self.assertEqual(code, 2)
        self.assertEqual(w.calls, [])

    def test_wide_mutants_fail_their_named_checks(self):
        cases = [
            ('no_cutfollow_on', 'on', dict(cutfollow_on=False), 'cutfollow_on_s1', None),
            ('wrong_wide_s', 'on', dict(status_wide_s=15), 'wide_s_configured_s1', None),
            ('follower_self_triggered', 'on', dict(follower_self_triggered=True), 'follower_trigger_untouched', None),
            ('no_cutfollow_end', 'on', dict(emit_cut_end=False), 'followed_cutscene_ended', None),
            ('no_completion_fact_line', 'on', dict(emit_completion_fact=False), 'completion_fact_finished', None),
            ('wrong_completion_guid', 'on', dict(completion_guid='11111111-2222-3333-4444-555555555555'), 'completion_fact_finished', None),
            ('cutstate_not_stale', 'on', dict(follower_cutstate_stale=False), 'follower_cutstate_still_cutscene', None),
            ('no_wide_open_line', 'on', dict(emit_wide_open=False), 'wide_lock_opened', None),
            ('wrong_wide_open_seconds', 'on', dict(open_seconds=15), 'wide_lock_opened', None),
            ('leader_opened_wide_lock', 'on', dict(leader_opens_wide=True), 'no_leader_wide_lock', None),
            ('no_wide_close', 'on', dict(emit_wide_close=False), 'wide_lock_closed', None),
            ('story_order_slipped_past_lock', 'on', dict(native_call='slip'), 'wide_lock_suppressed_native_call', None),
            ('refusal_but_order_advanced', 'on', dict(native_call='refuse', advance_despite_refusal=True), 'wide_lock_suppressed_native_call', None),
            ('apply_off_detours_installed', 'off', dict(native_call='unblocked', force_installed_on_off=True), 'detours_installed_match_s1', {'ORDERGATE_APPLY': 'off'}),
            ('apply_off_stray_refusal', 'off', dict(native_call='unblocked', stray_refusal_on_off=True), 'no_refusal_lines', {'ORDERGATE_APPLY': 'off'}),
        ]
        for name, mode, kwargs, failing, env in cases:
            with self.subTest(name=name):
                self.verdict(wide_world(mode, **kwargs), env=env, failing=failing)


if __name__ == '__main__':
    unittest.main()
