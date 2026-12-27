"""Game-free checks of the story-automation tools in kit/: each imports under the test settings and prints its usage; the pure
functions are checked where there are any (the fact hash of objectives.py, the level rule and mask of progress_read.py, the
result and hand-over pages of storydrive.classify, storyplay's stance file). No game, no Windows."""
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import testenv  # noqa: F401  (first: the settings the tests run under)

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import objectives, progress_read, storydrive, storyplay  # noqa: E402
import camyaw, worldcargo_live1  # noqa: E402,F401
import dsconfig  # noqa: E402 (storyplay's import of kitenv puts its folder on sys.path)

TOOLS = ('areachange', 'camyaw', 'dropcache', 'gazerbody', 'objectives', 'progress_read', 'rope_line', 'storyplay', 'walkin', 'worldcargo_live1')


def run(tool, *args):
    return subprocess.run([sys.executable, '-B', str(KIT / (tool + '.py')), *args], capture_output=True, text=True, timeout=60, cwd=tempfile.gettempdir())


class Usage(unittest.TestCase):
    def test_every_tool_has_a_usage_line_without_a_game(self):
        for tool in TOOLS:
            for flag in ('--help', '-h'):
                done = run(tool, flag)
                text = done.stdout + done.stderr
                self.assertIn(tool + '.py', text, f'{tool} {flag}: {text[-300:]}')
                self.assertNotIn('Traceback', text, f'{tool} {flag}')

    def test_a_tool_without_its_arguments_refuses_and_names_its_usage(self):
        for tool in ('camyaw', 'gazerbody', 'rope_line', 'walkin', 'dropcache'):
            done = run(tool)
            self.assertEqual(done.returncode, 2, tool)
            self.assertIn(tool + '.py', done.stdout + done.stderr, tool)


class Objectives(unittest.TestCase):
    def test_crc32c_is_castagnoli(self):
        self.assertEqual(objectives.crc32c(b'123456789', 0xffffffff) ^ 0xffffffff, 0xE3069283)   # init and final xor of the standard
        self.assertEqual(objectives.crc32c(b''), 0)

    def test_the_key_hash_has_its_top_bit_and_is_not_the_plain_crc(self):
        key = bytes(range(16))
        h = objectives.hash16(key)
        self.assertTrue(h & 0x80000000)
        self.assertEqual(h, (objectives.crc32c(key[8:], objectives.crc32c(key[:8])) | 0x80000000))

    def test_the_table_has_the_order_16_facts_with_uuids(self):
        self.assertTrue(objectives.FACTS)
        for name, (uuid, default, integer, persistent) in objectives.FACTS.items():
            self.assertEqual(len(uuid), 36, name)
            self.assertIn(default, range(0, 1 << 31), name)

    def test_the_exact_completion_fact_matches_the_mod(self):
        # cs02_s03300 (row 60) ends into its boss fight with the cutscene state still set: the mod may use only this
        # exact persistent fact, and its GUID must be the static ldf_00130.core table's (no invented value).
        self.assertEqual(objectives.FACTS['ldfp_00130_demo_finished_Cs02s03300'],
                         ('def01188-4317-4648-aef4-4b0d10d6bc07', 0, False, True))
        header = (KIT.parents[2] / 'mod' / 'cutfollow.h').read_text()
        self.assertIn('CompletionRow=60', header)
        self.assertIn('CompletionName="ldfp_00130_demo_finished_Cs02s03300"', header)
        self.assertIn('CompletionGuidText="def01188-4317-4648-aef4-4b0d10d6bc07"', header)

    def test_the_order_38_trigger_facts_match_the_decoded_00270_core(self):
        # The countdown trigger is the tar-swamp scene's activation fact, not the acceptance: the rows must be the
        # exact ldf_00270.core resources, and the preset must expose them together.
        self.assertEqual(objectives.FACTS['ldfp_00270_progress_nuclear_event'],
                         ('42a84b7f-d3e3-44cd-8e11-dcab5217e643', 0, False, True))
        self.assertEqual(objectives.FACTS['ldfp_00270_already_activateed_scene_for_Cs03S01290'],
                         ('ff2aefda-7d86-44d1-b9f2-2bbe51cdbd8c', 0, False, True))
        self.assertEqual(objectives.FACTS['ldfp_00270_is_bomb_in_tar_swamp'],
                         ('3607c913-0d2e-4656-8c79-a81a669cc8e2', 0, False, True))
        self.assertEqual(objectives.FACTS['ldfp_00270_progress_nuclear_timer'],
                         ('7fd73ac0-d1ae-4b3e-b488-c636e9158713', 0, False, True))
        self.assertEqual(objectives.FACTS['ldfp_00270_mission_scene_activate'],
                         ('c5a3303e-bbc1-4c02-ba9e-3ade8a496ece', 0, False, True))
        self.assertEqual(objectives.FACTS['ldfp_00270_mission_scene_unloading'],
                         ('9e41875f-9a6d-4055-b491-546745a3c87f', 0, False, True))
        self.assertEqual(objectives.FACTS['ldfn_00270_timer_call_count_at_232_sensor'],
                         ('bd446efe-1d0b-440b-9073-ff5117a7c194', 0, True, False))
        self.assertEqual(objectives.FACTS['ldfn_00270_nuclear_game_over_count'],
                         ('548d6a99-1667-4608-9964-fed7231c61f2', 0, True, False))
        for name in ('ldfp_00270_progress', 'ldfp_00270_progress_nuclear_event',
                     'ldfp_00270_mission_scene_activate', 'ldfp_00270_start',
                     'ldfp_00270_already_activateed_scene_for_Cs03S01290',
                     'ldfp_00270_is_in_trigger_around_tar', 'ldfp_00270_is_bomb_in_tar_swamp',
                     'ldfp_00270_progress_nuclear_timer', 'ldfp_00270_start_nuclear_timer',
                     'ldfn_00270_start_timer_at_232_sensor', 'ldfn_00270_nuclear_game_over_count'):
            self.assertIn(name, objectives.PRESETS['order38'])
        self.assertIn('ldfp_00270_already_activateed_scene_for_Cs03S01290', objectives.PRESETS['order38'])
        self.assertIn('ds/mission/main_sub_mission/00270/ldf_00270.core', objectives.CORE_FACTS)
        self.assertEqual(objectives.core_facts('ldf_00270.core'),
                         objectives.CORE_FACTS['ds/mission/main_sub_mission/00270/ldf_00270.core'])

    @staticmethod
    def wrong_byte_order(facts):
        """Rows whose version-4 nibble is not in byte 6: copied from a little-endian text form, they match no live fact."""
        return sorted(name for name, row in facts.items() if objectives.parse_uuid(row[0])[6] >> 4 != 4)

    def test_every_fact_uuid_is_in_memory_byte_order(self):
        self.assertEqual(self.wrong_byte_order(objectives.FACTS), [])
        # The form the order 38 rows had on 2026-12-12: every one read as absent in a live game that had set it.
        swapped = {'x': ('7f4ba842-e3d3-cd44-8e11-dcab5217e643', 0, False, True)}
        self.assertEqual(self.wrong_byte_order(swapped), ['x'])

    def test_facts_the_mod_also_mirrors_have_the_mods_bytes(self):
        text = (KIT.parents[2] / 'data' / 'story' / 'native' / 'story_catalogue.inc').read_text()
        rows = {}
        for line in text.splitlines():
            if line.startswith('ST_MFACT("'):
                cells = [c.strip() for c in line[len('ST_MFACT('):].rstrip(')').split(',')]
                rows[cells[0].strip('"')] = bytes(int(c, 16) for c in cells[-16:])
        shared = sorted(set(rows) & set(objectives.FACTS))
        self.assertIn('ldfp_00270_progress', shared)
        for name in shared:
            self.assertEqual(objectives.parse_uuid(objectives.FACTS[name][0]), rows[name], name)

    def test_read_named_facts_returns_defaults_and_tracks_unknowns(self):
        facts, unknown = objectives.read_named_facts(
            lambda a, n: b'', lambda a: 0, lambda a: 0, 0, b'',
            ['ldfp_00120_start', 'ldfp_00130_demo_finished_Cs02s03300', 'no_such_fact'],
        )
        self.assertEqual(unknown, ['no_such_fact'])
        self.assertEqual(facts['ldfp_00120_start']['value'], 0)
        self.assertEqual(facts['ldfp_00120_start']['where'], 'default')
        self.assertTrue(facts['ldfp_00120_start']['persistent'])
        self.assertFalse(facts['ldfp_00130_demo_finished_Cs02s03300']['integer'])


class Progress(unittest.TestCase):
    FAC = {'thresholds': [10, 20, 30, 40, 50], 'step': 10}

    def test_a_level_is_the_thresholds_reached_in_a_row_up_to_the_cap(self):
        self.assertEqual(progress_read.level_of(self.FAC, 0, 9), 0)
        self.assertEqual(progress_read.level_of(self.FAC, 25, 9), 2)
        self.assertEqual(progress_read.level_of(self.FAC, 50, 9), 5)
        self.assertEqual(progress_read.level_of(self.FAC, 70, 9), 7)      # past the fifth: one step each
        self.assertEqual(progress_read.level_of(self.FAC, 10 ** 6, 3), 3)  # never above the cap

    def test_the_grade_mask_keeps_the_key_in_the_low_word(self):
        for key in (0, 1, 0x1234, 0xffffffff):
            self.assertEqual(progress_read.mask64(key) & 0xffffffff, key)
        self.assertEqual(progress_read.mask64(0), 0)

    def test_material_names_cover_the_six_crates(self):
        self.assertEqual(len(progress_read.MATERIAL_ORDER), 6)


class Camera(unittest.TestCase):
    def test_the_windows_python_comes_from_the_settings(self):
        self.assertEqual(camyaw.kitenv.WINPY[-1], '-I')
        self.assertTrue(camyaw.GP.endswith('group_play_read.py'))


class StoryPages(unittest.TestCase):
    def test_new_pages_are_told_apart(self):
        for line, kind in [('UI state: menu flags=Result page=0:ui_device_menu_view', 'result'),
                           ('UI state: menu flags=TerminalOperation menu=QpidResult dialog=none', 'qpid'),
                           ('UI state: menu flags=TerminalOperation menu=HandOver dialog=none', 'handover'),
                           ('UI state: menu flags=TerminalOperation+HandcuffDevice+Cutscene+CallingRadio page=0:ui_device_menu_view menu=Radio', 'radio'),
                           ('UI state: menu flags=TerminalOperation dialog=pnl_tutorial', 'tutorial')]:
            self.assertEqual(storydrive.classify(line)[0], kind, line)
        for kind in ('result', 'tutorial', 'qpid', 'handover', 'reward'):
            self.assertTrue(storydrive.action_for(kind, None, 0), kind)

    def test_a_terminal_menu_in_a_cutscene_is_a_menu_not_a_cutscene(self):
        line = 'UI state: menu flags=Cutscene+TerminalOperation page=0:ui_device_menu_view world=1'
        self.assertEqual(storydrive.classify(line)[0], 'unrecognised')
        self.assertEqual(storydrive.classify('UI state: menu flags=Cutscene page=unknown world=1')[0], 'cutscene')


class Stances(unittest.TestCase):
    def test_the_stance_file_is_in_the_state_folder(self):
        self.assertEqual(storyplay.STANCES, dsconfig.STATE / 'story-stances.json')

    def test_no_file_no_stances(self):
        self.assertEqual(storyplay.stances() if not storyplay.STANCES.exists() else {}, {})

    def test_stances_are_read_from_the_file(self):
        storyplay.STANCES.parent.mkdir(parents=True, exist_ok=True)
        storyplay.STANCES.write_text(json.dumps({'t': [1, 2, 3]}))
        try:
            self.assertEqual(storyplay.stances(), {'t': [1, 2, 3]})
        finally:
            storyplay.STANCES.unlink()


class DropCache(unittest.TestCase):
    def test_it_counts_the_files_and_skips_links(self):
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / 'a').mkdir(); (Path(d) / 'a/x').write_text('1'); (Path(d) / 'y').write_text('2')
            (Path(d) / 'link').symlink_to(Path(d) / 'y')
            self.assertEqual(run('dropcache', d).stdout.strip(), 'files 2')


if __name__ == '__main__':
    unittest.main()
