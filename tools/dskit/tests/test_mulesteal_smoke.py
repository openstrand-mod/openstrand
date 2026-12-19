"""Offline coverage for the mulesteal smoke: its game-free head (the log parsers, the place of a record, the duplicate rule of the
trail, the settings), its registration and its --dry plan. The live scenario is not run here: game clients are not allowed;
`dskit smoke mulesteal TAG` runs it later on the disposable copies."""
import ast
import atexit
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import shutil
import types
import unittest

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
_HOME = tempfile.mkdtemp(prefix='dskit-test-')
atexit.register(shutil.rmtree, _HOME, True)
CFG = os.path.join(_HOME, 'dskit.json')
open(CFG, 'w').write(json.dumps(dict(state=os.path.join(_HOME, 'state'))))
os.environ['DSKIT_CONFIG'] = CFG

SMOKE = KIT / 'mulesteal_smoke.py'
SOURCE = SMOKE.read_text()


def helpers():
    """The smoke's game-free head (everything before its entry() call), run on its own."""
    tree = ast.parse(SOURCE)
    stop = next(i for i, n in enumerate(tree.body) if isinstance(n, ast.Expr) and isinstance(n.value, ast.Call)
                and getattr(n.value.func, 'id', '') == 'entry')
    scope = {'__name__': 'mulesteal_head'}
    exec(compile(ast.Module(tree.body[1:stop], []), str(SMOKE), 'exec'), scope)
    return types.SimpleNamespace(**{k: v for k, v in scope.items() if not k.startswith('__')})


H = helpers()
REC = ('CARGO rec 77 handle=0x6a5a8825 state=0x107 loc=2 kind=7 item=0x1 hash=0x782598d carrier=0x8 holder84=0x204d slot90=0x6a5a8825700 '
       'mission=0x0 d4=0x0 f8=0x0 flags=0x0,0x0,0x0 life=1,1 amount=40 at=1371.5,214.25,150.5 guid=none cat=0 unit=0/0 c4=0x0 o88=0x0 f0=0x0 f4=0x0 fc=0x0 nm=0x0')
MULE_TEXT = '''12 34 ab WCARGO row=mule uuid=AABBCCDD-0011-2233-4455-66778899AABB actor=0x74600001 id=0x204d name=0x1234 e58=0x74606880fc0 carrierPtr=0x74606880fc0 at=1380.0,220.0,150.0
12 35 ab WCARGO row=mulecargo uuid=aabbccdd00112233445566778899aabb i=77 cat=0 carrier=8 handle=0x6a5a8825 hash=0x782598d fc=0x0 nearby=0
WCARGO row=mulecargo uuid=ffeeddccbbaa99887766554433221100 i=5 cat=4 carrier=8 handle=0x99 hash=0x1 fc=0x5 nearby=1
WCARGO row=end mules=1
'''


class Parsers(unittest.TestCase):
    def test_numbers_are_decimal_or_hex_and_unread_is_none(self):
        self.assertEqual((H.number('0x10'), H.number('9'), H.number('?'), H.number(None)), (16, 9, None, None))

    def test_a_rec_line_gives_the_place_and_the_masked_carrier(self):
        r = H.rec_of('noise\n' + REC + '\n', 77)
        self.assertEqual((r['handle'], r['loc'], r['carrier'], r['cid'], r['hash']), (0x6a5a8825, 2, 8, 0x204d, 0x782598d))
        self.assertEqual(r['at'], [1371.5, 214.25, 150.5])
        self.assertEqual(H.place_of(r), 'mule')
        self.assertEqual(H.rec_of(REC, 78), None)
        self.assertEqual(H.rec_of(REC.replace('handle=0x6a5a8825', 'handle=0x0'), 77), None)   # a slot not in use

    def test_places(self):
        mk = lambda loc, carrier: dict(loc=loc, carrier=carrier)
        self.assertEqual([H.place_of(mk(1, 0)), H.place_of(mk(2, 1)), H.place_of(mk(2, 8)), H.place_of(mk(2, 9)), H.place_of(mk(2, 3)),
                          H.place_of(mk(9, 0)), H.place_of(None)], ['ground', 'porter', 'mule', 'post', 'vehicle', 'other', 'gone'])

    def test_a_mule_census_names_the_carrier_and_skips_a_nearby_drop(self):
        mules, cargo = H.mule_rows(MULE_TEXT)
        uuid = 'aabbccdd00112233445566778899aabb'
        self.assertIn(H.norm_uuid('AABBCCDD-0011-2233-4455-66778899AABB'), mules)
        self.assertEqual(mules[H.norm_uuid('AABBCCDD-0011-2233-4455-66778899AABB')]['id'], 0x204d)
        self.assertEqual(H.carried_by(cargo, 0x6a5a8825), H.norm_uuid(uuid))
        self.assertEqual(H.carried_by(cargo, 0x99), '')   # nearby=1: a drop beside the MULE, not carried
        self.assertEqual(H.carried_by(cargo, 0x1234), '')

    def test_post_rows(self):
        text = ('WCARGO row=post i=223 construction=562 slot=19 cid=0x8bf6 handle=0x77 hash=0x782598d family=g cat=7 loc=2 guid=none at=1452.8,209.1,133.7 d=12.0\n'
                'WCARGO row=post i=224 construction=? slot=? cid=0x8bf7 handle=0x78 hash=0x1 family=- cat=7 loc=2 guid=none at=1450.0,210.0,133.0\n')
        rows = H.post_rows(text)
        self.assertEqual((rows[0]['index'], rows[0]['construction'], rows[0]['slot'], rows[1]['construction']), (223, 562, 19, None))
        self.assertEqual(H.post_with(rows, 0x78)['index'], 224)
        self.assertEqual(H.post_with(rows, 0x9), None)
        self.assertEqual(H.post_ids(rows), [(562, 19), (None, None)])
        self.assertEqual(H.shelf_carrier(562, 19), 'post-562-19')

    def test_census_rows_and_new_records(self):
        text = ('WCARGO row=rec i=3 guid=none n=0 handle=0x10 kind=7 loc=1 cat=0 hash=0x782598d at=1.000,2.000,3.000 carrier=0 cid=0x1fffff\n'
                'WCARGO row=rec i=4 guid=none n=0 handle=0x11 kind=7 loc=2 cat=0 hash=0x1 at=1.000,2.000,3.000 carrier=1 cid=0x5\n')
        rows = H.census_records(text)
        self.assertEqual([(r['index'], r['handle'], r['loc']) for r in rows], [(3, 0x10, 1), (4, 0x11, 2)])
        self.assertEqual([r['index'] for r in H.census_records(text, 0x782598d)], [3])
        self.assertEqual([r['index'] for r in H.new_records(rows, {0x10})], [4])

    def test_standoff_is_west_of_the_camp_at_its_height(self):
        self.assertEqual(H.standoff([1370.0, 216.0, 150.0], 90), [1280.0, 216.0, 150.0])
        self.assertEqual(H.metres([0, 0, 5], [3, 4, 99]), 5.0)
        self.assertEqual(H.nearest([[0, 0, 0], [10, 0, 0]], [9, 0, 0]), (1.0, [10, 0, 0]))


class Trail(unittest.TestCase):
    def sample(self, t, where, s0=0, s1=0):
        return dict(t=t, server_where=where, s0_extra=s0, s1_copies=s1)

    def test_a_clean_theft_and_delivery_has_no_violation(self):
        trail = [self.sample(0, 'ground', 0, 1), self.sample(15, 'ground', 0, 1), self.sample(30, 'mule', 0, 1), self.sample(60, 'mule', 0, 0),
                 self.sample(90, 'shelf', 0, 0), self.sample(120, 'porter', 0, 0)]
        self.assertEqual(H.judge_trail(trail), [])

    def test_a_second_record_in_s0_is_a_violation_at_any_time(self):
        bad = H.judge_trail([self.sample(0, 'ground', 0, 1), self.sample(15, 'mule', 1, 0)])
        self.assertEqual([b['t'] for b in bad], [15])

    def test_a_copy_in_s1_while_the_mule_or_post_holds_it_is_a_violation_after_the_grace(self):
        self.assertEqual(H.judge_trail([self.sample(0, 'ground', 0, 1), self.sample(10, 'mule', 0, 1)]), [])   # inside the grace
        bad = H.judge_trail([self.sample(0, 'ground', 0, 1), self.sample(10, 'mule', 0, 1), self.sample(70, 'mule', 0, 1)])
        self.assertEqual([b['t'] for b in bad], [70])
        bad = H.judge_trail([self.sample(0, 'mule', 0, 0), self.sample(50, 'shelf', 0, 0), self.sample(120, 'shelf', 0, 1)])
        self.assertEqual([b['t'] for b in bad], [120])

    def test_two_copies_in_s1_are_always_too_many_on_the_ground(self):
        bad = H.judge_trail([self.sample(0, 'ground', 0, 2)])
        self.assertEqual(len(bad), 1)

    def test_a_post_shown_everywhere_and_a_copy_made_there_by_the_home_are_no_violation(self):
        trail = [self.sample(0, 'ground', 0, 1), self.sample(30, 'mule', 0, 0), self.sample(270, 'post', 1, 1), self.sample(300, 'post', 1, 1)]
        for s in trail:
            s['s0_total'] = 1
        self.assertEqual(H.judge_trail(trail), [])
        bad = H.judge_trail(trail + [dict(t=400, server_where='post', s0_extra=2, s0_total=2, s1_copies=2)])
        self.assertEqual([b['what'] for b in bad], ['s0 has 2 Resins records', 's1 shows 2 copy(ies) while the server says post'])

    def test_unread_counts_are_not_judged(self):
        self.assertEqual(H.judge_trail([dict(t=0, server_where='mule', s0_extra=None, s1_copies=None)]), [])

    def test_first_seen(self):
        s = [dict(t=0, place='ground'), dict(t=15, place='mule'), dict(t=40, place='post')]
        self.assertEqual((H.first_seen(s, 'mule'), H.first_seen(s, 'post'), H.first_seen(s, 'porter')), (15, 40, None))


class Settings(unittest.TestCase):
    def test_defaults(self):
        s = H.settings({})
        self.assertEqual((s['recipes'], s['camp'], s['standoff'], s['far'], s['deliver']), (['gather'], [1370.0, 216.0, 150.0], 90.0, 150.0, 900.0))
        self.assertGreaterEqual(s['standoff'], 60)   # the lab's rule: nearer than 60 m the porter is attacked

    def test_the_carried_recipe_is_opt_in_and_validated(self):
        self.assertEqual(H.settings({'MULESTEAL_RECIPES': 'carried,calm,calm'})['recipes'], ['carried', 'calm'])
        self.assertEqual(H.recipes_from({'MULESTEAL_RECIPES': 'natural'}), ['calm', 'near'])   # the AI alone: nothing forced
        self.assertEqual(H.recipes_from({'MULESTEAL_RECIPES': 'natural,gather'}), ['calm', 'near', 'gather'])
        with self.assertRaises(SystemExit):
            H.settings({'MULESTEAL_RECIPES': 'calm,force'})
        with self.assertRaises(SystemExit):
            H.settings({'MULESTEAL_CALM_S': '-1'})
        with self.assertRaises(SystemExit):
            H.settings({'MULESTEAL_CAMP_AT': '1,2'})


class Registration(unittest.TestCase):
    def run_dry(self, **env):
        e = {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'LAB_', 'DS_', 'MULESTEAL_'))}
        e.update(DSKIT_CONFIG=CFG, **env)
        return subprocess.run([sys.executable, '-B', str(SMOKE), '--dry'], env=e, capture_output=True, text=True, timeout=60)

    def test_dry_plan_lists_the_stages_the_config_and_the_recipe(self):
        done = self.run_dry()
        self.assertEqual(done.returncode, 0, done.stderr)
        plan = json.loads(done.stdout)
        self.assertEqual(plan['stages'], ['setup', 'crate', 'steal', 'onmule', 'deliver', 'back', 'end'])
        for key in ('case_ledger', 'share_world_cargo', 'group_enemies', 'group_enemy_authority', 'lab_godmode'):
            self.assertIn(key, plan['config_keys'])
        self.assertEqual(plan['recipes'], ['gather'])
        for name in ('server_says_mule', 'server_says_post', 's1_shows_the_case_at_the_post', 'server_holder_is_s1', 'no_duplicate_over_the_trail'):
            self.assertIn(repr(name), plan['assertions'])

    def test_plan_alias_and_env_recipes(self):
        done = subprocess.run([sys.executable, '-B', str(SMOKE), '--plan'], env={**os.environ, 'DSKIT_CONFIG': CFG, 'MULESTEAL_RECIPES': 'carried'},
                              capture_output=True, text=True, timeout=60)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertEqual(json.loads(done.stdout)['recipes'], ['carried'])

    def test_a_bad_recipe_is_refused(self):
        self.assertNotEqual(self.run_dry(MULESTEAL_RECIPES='fly').returncode, 0)

    def test_registered_everywhere(self):
        dskit = (KIT / 'dskit').read_text()
        self.assertIn('[mulesteal]="mulesteal_smoke.py ', dskit)
        self.assertIn(' mulesteal ', __import__('re').search(r'FEATURE_SMOKES="([^"]*)"', dskit).group(1))
        self.assertIn('smoke mulesteal', (KIT / 'smoke-areas.txt').read_text())
        backlog = json.loads((KIT / 'backlog.json').read_text())['features']
        self.assertIn('mulesteal', backlog['group-mule-cargo']['smokes'])
        self.assertIn('mulesteal', backlog['group-mule-posts']['smokes'])
        import feature_smoke
        self.assertIn('mulesteal', feature_smoke.FEATURES)
        self.assertIn('mulesteal', feature_smoke.GROUP_BATCH)

    def test_s0_leaves_the_camp_before_any_rung(self):
        # Left 5 m from the MULE, s0 kept the case from being taken home (live pi2-1: not in 900 s).
        crate = SOURCE.split('def stage_crate', 1)[1].split('\ndef ', 1)[0]
        made, back = crate.index("'puppet.cargo', 'create'"), crate.index("live.require('s0_back_at_standoff', goto(0, standoff(")
        self.assertLess(made, back)
        self.assertIn("setup=('setup', 'crate')", SOURCE)

    def test_no_forced_steal_in_the_scenario(self):
        # No field write, no forced goal anywhere, and the game's own take call (`gather`) only in its own rung, which is reported as
        # `gather`, never as the AI's theft.
        body = SOURCE.split('\ntry:\n    live.setup', 1)[0].split('def stage_setup', 1)[1]
        for word in ("'field'", "'mulegoal'", "'mulegoto'", "'mulefix'"):
            self.assertNotIn(word, body)
        outside = body.split('def rung_gather', 1)[0] + body.split('def rung_carried', 1)[1]
        self.assertNotIn("'gather'", outside.replace("'gather' if state['rung'] == 'gather'", '').replace("state['rung'] != 'gather'", '').replace("'gather' not in S['recipes']", ''))
        self.assertEqual(H.recipes_from({})[-1], 'gather')
        self.assertIn("report['left_by']", body)


if __name__ == '__main__':
    unittest.main()
