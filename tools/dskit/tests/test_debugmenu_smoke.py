"""Offline coverage for the debug menu smoke: its plan, its registration and the record-only rules."""
import ast
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest
import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)

KIT = Path(__file__).resolve().parents[1] / 'kit'
REPO = Path(__file__).resolve().parents[3]
SMOKE = KIT / 'debugmenu_smoke.py'


def offline_env():
    return {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_')) and k not in ('W', 'T', 'EV')}


def run(*args, cwd=None):
    return subprocess.run([sys.executable, '-B', str(SMOKE), *args], env=offline_env(), cwd=cwd,
                          capture_output=True, text=True, timeout=10)


class DebugMenuPlan(unittest.TestCase):
    def test_help_and_plan_need_no_session_or_mod_and_write_nothing(self):
        with tempfile.TemporaryDirectory() as folder:
            for args in (['--help'], ['example', '--dry'], ['--plan']):
                with self.subTest(args=args):
                    r = run(*args, cwd=folder)
                    self.assertEqual(r.returncode, 0, r.stderr)
                    if args == ['--help']:
                        self.assertIn('--dry', r.stdout)
                    else:
                        plan = json.loads(r.stdout)
                        self.assertEqual(plan['feature'], 'debugmenu')
                        self.assertEqual(plan['baseline'], 'ep3-28h')
                        self.assertFalse(plan['live_verified'])
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_plan_names_every_step(self):
        r = run('example', '--dry')
        self.assertEqual(r.returncode, 0, r.stderr)
        plan = json.loads(r.stdout)
        self.assertTrue({'debug_menu', 'group_pings', 'game_thread', 'puppet_probe', 'virtual_pad'} <= set(plan['config_keys']))
        commands = ' '.join(plan['commands'])
        for action in ('move.by', 'world.rain', 'players.crowd', 'diag.ui', 'enemies.alarm', 'group.ping'):
            self.assertIn(repr(action), commands)
        for line in ("'key F7 300'", "'press LS+RS 300'", "'key DOWN 150'", "'press DOWN 150'", "'puppet.environment'",
                     "'key', 'down'", "'key', 'enter'", "'key', 'back'", "'close'", "'open'", "'shot'"):
            self.assertIn(line, commands)
        joined = ' '.join(plan['assertions'])
        for name in ('f7_opens', 'telop_drawn', 'moveby_posted', 'moveby_goto_done', 'moveby_north', 'rain_placed',
                     'rain_map_wet', 'crowd_posted', 'crowd_taken', 'crowd_made', 'ui_state_logged', 'notyet_refused',
                     'notyet_posted_nothing', 'notyet_refused_counted', 'ping_menu_closed', 'ping_sent',
                     'ping_received', 'nav_down_next_category', 'nav_enter_opens_category', 'nav_back_to_categories',
                     'menu_ready', 'menu_on', 'alive', 'server_listening', 'both_shown'):
            self.assertIn(repr(name), joined)

    def test_plan_names_the_debug_actions(self):
        r = run('example', '--dry')
        self.assertEqual(r.returncode, 0, r.stderr)
        plan = json.loads(r.stdout)
        lines = plan['debug_actions']
        for action in ('porter.health', 'porter.heal', 'porter.stamina', 'porter.battery', 'cargo.bytype', 'vehicles.truck', 'vehicles.bike'):
            self.assertTrue(any(l.split()[2] == action for l in lines), action)
        self.assertEqual(sorted(l.split()[3] for l in lines if l.split()[2] == 'porter.material'), [str(i) for i in range(6)])
        self.assertIn(f'puppet.menu run cargo.bytype {0x0782598d}', lines)
        self.assertFalse(any('bosses.' in l for l in lines), 'boss replays belong to the bosses smoke')
        self.assertNotIn('bosses.replay', SMOKE.read_text())
        joined = ' '.join(plan['assertions'])
        for name in ('blood_read', 'health_observed', 'health_lowered', 'heal_observed', 'heal_full', 'materials_queued',
                     'materials_made', 'bytype_queued', 'bytype_made'):
            self.assertIn(repr(name), joined)
        self.assertIn('puppet.menu run vehicles.truck 8 0 1', lines)   # the menu's ahead/right/up (east/north overlapped him)
        for suffix in ('_queued', '_actor_seen', '_unit_live_grew', '_near_asked_spot', '_clear_of_porter', '_has_body'):
            self.assertIn(f"kind + {suffix!r}", joined)
        self.assertIn("name + '_observed'", joined)

    def test_debug_answer_skips_late_lines_of_earlier_requests(self):
        source = SMOKE.read_text()
        pattern = re.search(r"answer = after\(0, mark, (r'.*?'\s*r'.*?'), seconds\)", source, re.S)[1]
        regex = ''.join(ast.literal_eval(part) for part in re.findall(r"r'[^']*'", pattern))
        for line, own in (('DEBUGACTION queued: real cargo key 1 behind porter; awaiting a new world record', True),
                          ('DEBUGACTION observed: gauge full 500.000000', True),
                          ('DEBUGACTION refused: debug_menu and test mode are off', True),
                          ('DEBUGACTION observed: cargo key 1 record 7', False),
                          ('DEBUGACTION observed: actor and entity for ydebug-1-1; check Use Vehicle and driving live', False),
                          ('DEBUGACTION refused: cargo request timed out without a new matching record', False),
                          ('DEBUGACTION replay trigger: porter flag call returned', False)):
            with self.subTest(line=line):
                self.assertEqual(bool(re.match(regex, line)), own)

    def test_blood_set_is_asked_again_while_the_setter_is_checked(self):
        source = SMOKE.read_text()
        body = source[source.index('def porter_gauges'):source.index('def crate(')]
        self.assertIn("'still being checked' in answer", body)      # refused once, never asked again
        self.assertIn("startswith('DEBUGACTION queued: blood')", body)  # a newer mod queues it and answers later
        self.assertRegex(source, r'HEALTH_RETRY_S = \d+')
        # 500 set, 530.1 read a moment later; blood regained by itself is not a failed set
        self.assertIn("target - 1 <= low.get('value', -1e9) <= target + BLOOD_REGEN", body)
        self.assertNotIn('time.sleep', body[body.index("set_line = answer or ''"):])

    def test_bad_tag_refused_offline(self):
        self.assertEqual(run('bad/tag', '--dry').returncode, 2)

    def test_registered_in_dskit_with_its_own_prefix(self):
        specs = dict(re.findall(r'\[(\w+)\]="(\S+\.py \w+)[^"]*"', (KIT / 'dskit').read_text()))
        self.assertEqual(specs['debugmenu'], 'debugmenu_smoke.py 9dm')
        self.assertEqual(sum(s.split()[1] == '9dm' for s in specs.values()), 1)

    def test_record_only_parts_are_never_judged(self):
        source = SMOKE.read_text()
        self.assertIn('runtime.cleanup(mods, originals, check)', source)
        for node in ast.walk(ast.parse(source)):
            if isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and node.func.id == 'check':
                text = ast.unparse(node)
                # pictures, the real keyboard and the pad chord are recorded, never checks
                for word in ('shot', 'picture', 'real_keys', 'LS+RS', 'record'):
                    self.assertNotIn(word, text)


import modref
MOD_MENU = modref.mod_checkout() / 'mod/debugmenu.cpp'


class NotYetAction(unittest.TestCase):
    @unittest.skipUnless(MOD_MENU.exists(), 'no mod checkout with mod/debugmenu.cpp')
    def test_the_refused_action_is_still_not_built_in_the_mod(self):
        """The not-yet step needs an action the menu lists with later(...): enemies.spawnmule stopped being one on
        11-24 (spawn registry: "no such action"), and the smoke failed every run after."""
        not_yet = re.search(r"^NOT_YET = '([\w.]+)'", SMOKE.read_text(), re.M)[1]
        self.assertIn(f'later("{not_yet}"', MOD_MENU.read_text())
        self.assertIn(f"'puppet.menu', 'run', '{not_yet}')", SMOKE.read_text())   # the step runs that one

    @unittest.skipUnless(MOD_MENU.exists(), 'no mod checkout with mod/debugmenu.cpp')
    def test_every_action_the_smoke_runs_is_in_the_mods_menu(self):
        """players.peer and players.off left the menu with the two-player link (2026-12-07): a step that runs an action the
        menu no longer has fails every live run, so each `puppet.menu run NAME` of the smoke must be one of the menu's."""
        menu = set(re.findall(r'(?:cmd|later|press)\("([\w.]+)"', MOD_MENU.read_text()))
        self.assertIn('players.crowd', menu)
        source = SMOKE.read_text()
        ran = set(re.findall(r"'puppet\.menu', 'run', '([a-z][\w.]+)'", source)) | set(re.findall(r"puppet\.menu run ([a-z][\w.]+)", source))
        self.assertTrue(ran)
        self.assertEqual(sorted(ran - menu), [])


if __name__ == '__main__':
    unittest.main()
