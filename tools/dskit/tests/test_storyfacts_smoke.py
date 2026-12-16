"""Offline coverage of the B5/B6 story-fact acceptance smoke: the dry plan and its switches, the readers of the
STORYFACTS/STEPS lines, the candidate rule (F class, both copies at 0), and a fake two-copy run that proves the exact
fact reaches the receiver once and is refused when the recipe sets nothing; mutants break the set, the play-fact
refusal and the step stream."""
import json
import os
import re
import subprocess
import sys
import tempfile
import unittest
import unittest.mock
from pathlib import Path

import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)
KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import bsmoke_fake  # noqa: E402
import storyfacts_smoke as smoke  # noqa: E402

SMOKE = KIT / 'storyfacts_smoke.py'
DSKIT = KIT / 'dskit'
ROOT = Path(__file__).resolve().parents[3]


def offline_env():
    return {k: v for k, v in os.environ.items()
            if not k.startswith(('COOP_', 'DS_', 'STORYFACTS_')) and k not in ('W', 'T', 'EV')}


def dry(*args, **extra):
    env = offline_env(); env.update(extra)
    out = subprocess.run([sys.executable, '-B', str(SMOKE), 'example', '--dry', *args],
                         env=env, cwd=str(KIT.parent), capture_output=True, text=True, timeout=60)
    return out.returncode, (json.loads(out.stdout) if out.returncode == 0 else out.stderr)


CHOICE = 'ldf_00010_Cs00S00100_AlreadyPlaying'
SECOND = 'ldf_00010_Cs00S00110_finished'


class Plan(unittest.TestCase):
    def test_plan_is_game_free_and_names_the_proof(self):
        code, plan = dry()
        self.assertEqual(code, 0, plan)
        self.assertEqual(plan['feature'], 'storyfacts')
        self.assertEqual(plan['baseline'], 'ep3-28h')
        self.assertEqual(plan['copies'], 2)
        self.assertFalse(plan['live_verified'])
        self.assertEqual(plan['stages'], ['facts', 'set', 'steps'])
        self.assertEqual(plan['apply_slot'], 1)
        self.assertEqual(plan['play_fact'], 'ldfp_00270_progress_nuclear_event')
        self.assertGreater(plan['allowlist_facts'], 150)
        for name in ("f'readiness_s{slot}'", "f'diagnosis_s{slot}'", "'receiver_set_once'", "'receiver_still_set'",
                     "'play_fact_refused'", "'steps_handler_ran'", "'alive'"):
            self.assertIn(name, plan['assertions'])
        self.assertTrue(any('mission context' in skip for skip in plan['skips']))
        self.assertTrue(any('read back 1' in skip for skip in plan['skips']))

    def test_switches_and_refusals(self):
        code, plan = dry(STORYFACTS_SAVE='full --only autosave6', STORYFACTS_STABLE_S='10',
                         STORYFACTS_MAX_CANDIDATES='3')
        self.assertEqual(code, 0, plan)
        self.assertEqual(plan['baseline'], 'full --only autosave6')
        for bad in (dict(STORYFACTS_SAVE='../secret'), dict(STORYFACTS_SAVE='full --per-slot'),
                    dict(STORYFACTS_READ_WAIT_S='1'), dict(STORYFACTS_MAX_CANDIDATES='0'),
                    dict(STORYFACTS_STABLE_S='-1')):
            with self.subTest(bad=bad):
                self.assertNotEqual(dry(**bad)[0], 0)


class Parsers(unittest.TestCase):
    def test_readiness_diagnosis_and_resolved(self):
        on = 'STORYFACTS on: story facts are said to the group and counted (the writes are off: story_facts_apply)\n'
        state = smoke.readiness('nothing\n' + on)
        self.assertEqual((state['kind'], 'writes are off' in state['detail']), ('on', True))
        self.assertEqual(smoke.readiness('STORYFACTS unavailable: the game differs\n')['kind'], 'unavailable')
        self.assertIsNone(smoke.readiness('nothing here'))
        diag = smoke.parse_diagnose('STORYFACTS diagnose resolved: 1785 boolean and 208 integer entries; '
                                    'mission context available (1/13 success facts verified, 1 classified, 12 refused; '
                                    'table readable, 4 records)\n')
        self.assertEqual((diag['category'], diag['mission_context']), ('resolved', 'available'))
        self.assertIn('1/13', diag['mission_detail'])
        self.assertIsNone(smoke.parse_diagnose('STORYFACTS 1 x: group 0, here 0\n'))
        res = smoke.parse_resolved('STORYFACTS resolved 60 of 158 here, heard 0 from others; resolved: the maps\n')
        self.assertEqual((res['resolved'], res['total'], res['heard']), (60, 158, 0))

    def test_describe_lab_set_and_mirror_set(self):
        text = ('STORYFACTS 0 ' + CHOICE + ': group 0, here 0\n'
                'STORYFACTS 1 ' + SECOND + ': group ?, here not resolved\n')
        rows = smoke.parse_describe(text)
        self.assertEqual((rows[0]['name'], rows[0]['here'], rows[1]['here']), (CHOICE, '0', 'not resolved'))
        receipt = smoke.lab_set_line('STORYFACTS lab set ' + CHOICE + ' 0 -> 1, reads 1\n', CHOICE)
        self.assertEqual((receipt['before'], receipt['value'], receipt['reads'], receipt['failed']), ('0', 1, '1', False))
        failed = smoke.lab_set_line('STORYFACTS lab set ' + CHOICE + ' 0 -> 1, reads 0 (failed: no loaded sequence '
                                    'network BooleanFact object here; the FactDatabase maps are read-only)\n', CHOICE)
        self.assertTrue(failed['failed'])
        self.assertIsNone(smoke.lab_set_line('STORYFACTS lab set other 0 -> 1, reads 1\n', CHOICE))
        setline = smoke.latest_set('STORYFACTS set ' + CHOICE + ' 0 -> 1\n', CHOICE)
        self.assertEqual((setline['from_'], setline['to'], setline['failed']), (0, 1, False))
        self.assertTrue(smoke.latest_set('STORYFACTS set ' + CHOICE + ' 0 -> 1 (failed)\n', CHOICE)['failed'])
        self.assertIsNone(smoke.latest_set('STORYFACTS set other 0 -> 1\n', CHOICE))

    def test_candidates_are_f_class_at_zero_in_both_copies(self):
        allow = smoke.load_allowlist()
        self.assertGreater(len(allow), 150)
        self.assertNotIn(smoke.PLAY_FACT, allow)
        self.assertEqual(allow[CHOICE]['cls'], 'F')
        describe = [dict(idx=0, name=CHOICE, group='0', here='0', note=''),
                    dict(idx=1, name=SECOND, group='0', here='1', note=''),
                    dict(idx=2, name='ldfp_00020_success', group='0', here='0', note='')]
        self.assertEqual(smoke.choose_candidates(describe, allow, 8), [CHOICE])
        describe[0]['group'] = '?'   # never said by anyone: still a candidate; raised in the group: not one
        self.assertEqual(smoke.choose_candidates(describe, allow, 8), [CHOICE])
        describe[0]['group'] = '1'
        self.assertEqual(smoke.choose_candidates(describe, allow, 8), [])
        # A fact the game keeps in its save comes before one it does not (the reload stage reads it back from a save).
        late = 'ldfp_scn_00610_demo_cs07s00600_unload'
        self.assertTrue(allow[late]['persistent'] and not allow[SECOND]['persistent'])
        rows = [dict(idx=1, name=SECOND, group='0', here='0', note=''), dict(idx=2, name=late, group='0', here='0', note='')]
        self.assertEqual(smoke.choose_candidates(rows, allow, 8), [late, SECOND])

    def test_steps(self):
        rows = [dict(name='Host Sam', mission=10, message=588835585)]
        text = ('STEPS handler runs 5, said 3, heard 0, dropped 0, unresolved 0\n'
                'STEPS player Host Sam ran mission 10 message 588835585\n')
        self.assertEqual(smoke.step_counters(text), dict(runs=5, said=3, heard=0, dropped=0, unresolved=0))
        self.assertEqual(smoke.step_players(text), rows)
        self.assertIsNone(smoke.step_counters('STEPS on: the mission graph is watched\n'))


SHOWN = 'OTHERS near 1 connected 1 bodies made 1 shown 1'


def world(*, sets=True, set_failed=False, play_refusal=True, steps=3, heard=True, mission_context='available',
          receiver_fails=False, stable_fails=False, handler=True, saves=True, save_kept=True, reload_sets=False,
          maps_fill=True):
    """A fake pair. The switches break one answer each, so a mutant must fail the named check. The reload stage's
    switches: the checkpoint is not asked, the saved game lost the fact, the restarted game still sets."""
    w = bsmoke_fake.World()
    folder = Path(tempfile.mkdtemp())
    w.mods = [folder / f's{s}.json' for s in (0, 1)]
    for m in w.mods:
        m.write_text('{"story_facts_apply": true}')
    state = dict(set=False, launches=0, saved=False)
    facts_calls = {0: 0, 1: 0}

    def launch(w, slot, args):
        apply = json.loads(w.mods[slot].read_text()).get('story_facts_apply') and slot == 1
        if slot == 1:
            state['launches'] += 1
            if state['launches'] > 1:   # the restart from the checkpoint: the fact is what the save kept
                state['after'] = 1 if (state['saved'] and save_kept) else 0
                state['reloaded'] = True
                if reload_sets:
                    w.log(1, 'STORYFACTS set ' + CHOICE + ' 0 -> 1')
        w.log(slot, SHOWN)
        w.log(slot, 'STORYFACTS on: story facts are said to the group' +
              (' and the group\'s are set' if apply else ' (the writes are off: story_facts_apply)'))
        if state.get('reloaded') and slot == 1:
            w.log(1, 'STORYFACTS resolved %d of 158 here, heard 1 from others; resolved: detail' % (60 if maps_fill else 0))
        if steps is not None:
            w.log(slot, 'STEPS on: the mission graph\'s steps are said to the server (a record; nothing is replayed)')
            w.log(slot, f'STEPS handler runs 0, said 0, heard 0, dropped 0, unresolved 0')
        return ''

    def wait(w, slot, args):
        return 'AUTO in game'

    def facts(w, slot, args):
        facts_calls[slot] += 1
        # s1: 0 before the set, 1 on the first read after it, then 0 again when the mutant says the game puts it back.
        here = '0'
        if slot == 1 and state.get('reloaded'):
            here = '1' if state['after'] else '0'
        elif slot == 1 and state['set']:
            state['after'] = state.get('after', 0) + 1
            here = '0' if (stable_fails and state['after'] > 1) else '1'
        w.log(slot, 'STORYFACTS diagnose resolved: the maps read; mission context ' + mission_context +
              (' (1/13 success facts verified, 1 classified, 12 refused; table readable, 4 records)' if mission_context == 'available' else ' (the order table is not read)'))
        w.log(slot, 'STORYFACTS resolved 60 of 158 here, heard 0 from others; resolved: detail')
        w.log(slot, 'STORYFACTS 0 ' + CHOICE + f': group 0, here {here}')
        w.log(slot, 'STORYFACTS 1 ' + SECOND + ': group 0, here 1')
        w.log(slot, 'STORYFACTS mission-evidence: table=readable records=4 story=3 duplicates=0 verified=1/13 classified=1 refused=12')
        return ''

    def lab_set(w, slot, args):
        name = args[3]
        if name == smoke.PLAY_FACT:
            w.log(slot, 'STORYFACTS lab set refused: ' + name + ' is not on the allow-list (a play fact is never mirrored)'
                  if play_refusal else 'STORYFACTS lab set ' + name + ' 0 -> 1, reads 1')
            return ''
        if set_failed or not sets:
            w.log(slot, 'STORYFACTS lab set ' + name + ' 0 -> 1, reads 0 (failed: no loaded sequence network '
                        'BooleanFact object here; the FactDatabase maps are read-only)')
            return ''
        state['set'] = True
        w.log(slot, 'STORYFACTS lab set ' + name + ' 0 -> 1, reads 1')
        if not receiver_fails:
            w.log(1, 'STORYFACTS set ' + name + ' 0 -> 1')   # the server relay; the receiver's own setter
        return ''

    def order(w, slot, args):
        w.log(slot, f'ORDER test: request 1 id {smoke.DEFAULT_ORDER:x} accepted')
        if handler:
            w.log(slot, f'STEPS handler runs 5, said {steps}, heard 0, dropped 0, unresolved 0')
            if heard:
                w.log(1, 'STEPS player Host Sam ran mission 10 message 588835585')
        return ''

    def save(w, slot, args):
        if saves:
            w.log(slot, 'STORY test: asking for a checkpoint; before: readable=1 newest=none')
            w.log(slot, 'STORY test: asked; after: readable=1 pending_type=4 newest=none')
            if saves != 'declined':
                state['saved'] = True
                w.log(slot, 'STORY watch: porter=1 event=0 readable=1 newest=autosave1 size=293603 time=-46402')
        else:
            w.log(slot, 'STORY test: save not asked (not in the world)')
        return ''

    def save_state(w, slot, args):
        w.log(slot, 'STORY test: state readable=1 in_game=1 newest=autosave0 size=286145 time=-46403')
        return ''

    def events(w, body, token):
        return dict(events=[dict(kind='fact', key=12, value=1, party=1, name='Host Sam', age=1, own=False, stamp=5)])

    w.on_ds(r'^launch$', launch)
    w.on_ds(r'^wait AUTO in game', wait)
    w.on_ds(r'cmd puppet\.storyview facts 1', facts)
    w.on_ds(r'cmd puppet\.storyview set ', lab_set)
    w.on_ds(r'cmd puppet\.cargo order ', order)
    w.on_ds(r'cmd puppet\.story save 1', save)
    w.on_ds(r'cmd puppet\.story state', save_state)
    w.route('GET', r'/coop/events', events)
    return w


def run(world_):
    return bsmoke_fake.run_smoke('storyfacts', world_)


class Scenario(unittest.TestCase):
    def test_a_set_fact_reaches_the_receiver_once_and_stays(self):
        report, code = run(world())
        self.assertEqual(code, 0, report.get('error') or {k: v for k, v in report.items() if v is False})
        self.assertTrue(report['pass'])
        for name in ('storyfacts_on_both', 'diagnosis_s0', 'resolves_facts_s0', 'mission_context_available_both',
                     'fact_set_on_sender', 'sender_never_sets', 'receiver_set_once', 'receiver_readback',
                     'server_holds_fact', 'receiver_still_set', 'play_fact_refused', 'steps_handler_ran',
                     'steps_several_said', 'steps_heard_other', 'alive'):
            self.assertIs(report.get(name), True, name)
        self.assertEqual(report['chosen_fact'], CHOICE)
        self.assertEqual(report['steps_said'], 3)

    def test_no_settable_fact_is_a_skip_with_the_exact_blocker(self):
        report, code = run(world(sets=False))
        self.assertEqual(code, 0, report.get('error'))
        self.assertEqual(report['outcome'], 'skipped')
        self.assertEqual(report['skipped']['kind'], 'fact_not_settable')
        self.assertIn('read back 1', report['skipped']['why'])

    def test_mission_context_unavailable_is_a_skip(self):
        report, code = run(world(mission_context='unavailable'))
        self.assertEqual(code, 0, report.get('error'))
        self.assertEqual(report['skipped']['kind'], 'mission_context_unavailable')

    def test_mutants_fail_the_named_check(self):
        cases = [
            ('receiver_never_sets', dict(receiver_fails=True), 'receiver_set_once'),
            ('receiver_puts_it_back', dict(stable_fails=True), 'receiver_still_set'),
            ('play_fact_not_refused', dict(play_refusal=False), 'play_fact_refused'),
            ('no_step_handlers', dict(handler=False), 'steps_handler_ran'),
            ('one_step_only', dict(steps=1), 'mission_steps_recipe'),
            ('no_heard_node', dict(heard=False), 'steps_heard_other'),
        ]
        for name, switches, failing in cases:
            with self.subTest(mutant=name):
                report, code = run(world(**switches))
                if failing == 'mission_steps_recipe':
                    self.assertEqual(code, 0, report.get('error'))
                    self.assertEqual(report['outcome'], 'passed')
                    self.assertEqual(report['optional'][failing]['result'], 'skipped')
                elif failing == 'steps_heard_other':
                    self.assertEqual(code, 0, report.get('error'))
                    self.assertEqual(report['optional'][failing]['result'], 'skipped')
                else:
                    self.assertEqual(code, 1, (name, report.get('error')))
                    self.assertIs(report.get(failing), False, (name, report))

    def test_facts_alone_say_that_the_steps_were_not_checked(self):
        with unittest.mock.patch.dict(os.environ, STORYFACTS_STAGES='facts,set'):
            report, code = run(world(handler=False))
            self.assertEqual(code, 0, report.get('error'))
            self.assertEqual(report['optional']['mission_steps']['result'], 'skipped')
            self.assertNotIn('steps_handler_ran', report)
            report, code = run(world(handler=False, receiver_fails=True))
            self.assertEqual(code, 1)
        self.assertRaises(ValueError, smoke.settings, dict(STORYFACTS_STAGES='facts'))

    def test_reload_from_a_checkpoint_with_the_writes_off(self):
        with unittest.mock.patch.dict(os.environ, STORYFACTS_STAGES='facts,set,reload'):
            w = world()
            report, code = run(w)
            self.assertEqual(code, 0, report.get('error') or {k: v for k, v in report.items() if v is False})
            for name in ('receiver_saved', 'receiver_stopped', 'reload_in_world', 'reload_writes_off', 'reload_maps_read',
                         'reload_fact_kept', 'reload_no_sets'):
                self.assertIs(report.get(name), True, name)
            self.assertFalse(json.loads(w.mods[1].read_text())['story_facts_apply'])
            self.assertIn(('stop', 1, 't'), w.calls)
            self.assertEqual(report['optional']['mission_steps']['result'], 'skipped')
            for name, switches, failing in (('save_not_asked', dict(saves=False), 'receiver_saved'),
                                            ('save_declined', dict(saves='declined'), 'receiver_saved'),
                                            ('save_lost_the_fact', dict(save_kept=False), 'reload_fact_kept'),
                                            ('restart_still_sets', dict(reload_sets=True), 'reload_no_sets'),
                                            ('maps_never_read', dict(maps_fill=False), 'reload_maps_read')):
                with self.subTest(mutant=name):
                    report, code = run(world(**switches))
                    self.assertEqual(code, 1, (name, report.get('error')))
                    self.assertIs(report.get(failing), False, (name, report))
        self.assertRaises(ValueError, smoke.settings, dict(STORYFACTS_STAGES='facts,reload'))
        self.assertRaises(ValueError, smoke.settings, dict(STORYFACTS_SAVE_SETTLE_S='1'))
        self.assertRaises(ValueError, smoke.settings, dict(STORYFACTS_SAVE_TRIES='0'))
        self.assertEqual(smoke.newest_save('STORY test: state readable=1 newest=none\n'), None)
        self.assertEqual(smoke.newest_save('STORY watch: porter=1 newest=autosave2 size=5 time=-7\n'), ('autosave2', '5', '-7'))

    def test_registration(self):
        text = DSKIT.read_text()
        self.assertIn('[storyfacts]="storyfacts_smoke.py 9sf"', text)
        self.assertIn('storyfacts', re.search(r'FEATURE_SMOKES="([^"]*)"', text).group(1).split())
        self.assertIn('smoke storyfacts', (KIT / 'smoke-areas.txt').read_text())


if __name__ == '__main__':
    unittest.main()
