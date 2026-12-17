"""epiccopy: DS_EPIC_SLOT puts the Epic copy's data folder in one copy's place; the other copy stays a kit copy."""
import os
import pathlib
import sys
import unittest
from unittest import mock

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / 'kit'))
import epiccopy  # noqa: E402

EPIC = dict(DS_EPIC_GAME='C:\\Games\\Epic copy', DS_EPIC_DATA='C:\\scratch\\epic-data', DS_EPIC_START='C:\\tools\\legendary.exe')


class EpicSlot(unittest.TestCase):
    def test_no_slot_without_the_setting(self):
        with mock.patch.dict(os.environ, {'DS_EPIC_SLOT': ''}):
            self.assertIsNone(epiccopy.slot())
            self.assertFalse(epiccopy.is_epic(0) or epiccopy.is_epic(1))

    def test_slot_is_zero_or_one(self):
        for bad in ('2', 'x', '-1'):
            with mock.patch.dict(os.environ, {'DS_EPIC_SLOT': bad}), self.assertRaises(SystemExit):
                epiccopy.slot()

    def test_folder_of_the_epic_slot_is_its_data_folder(self):
        with mock.patch.dict(os.environ, dict(EPIC, DS_EPIC_SLOT='1')), \
                mock.patch.object(epiccopy, 'lin', lambda p: pathlib.Path('/fake') / p.split('\\')[-1]):
            self.assertTrue(epiccopy.is_epic(1) and epiccopy.is_epic('1') and not epiccopy.is_epic(0))
            self.assertEqual(epiccopy.folder(1), pathlib.Path('/fake/epic-data'))
            import kitenv
            self.assertEqual(epiccopy.folder(0), kitenv.LAB / 's0')

    def test_epic_slot_needs_its_settings(self):
        with mock.patch.dict(os.environ, {'DS_EPIC_SLOT': '0', 'DS_EPIC_GAME': '', 'DS_EPIC_DATA': '', 'DS_EPIC_START': ''}):
            with self.assertRaises(SystemExit) as raised:
                epiccopy.folder(0)
            self.assertIn('DS_EPIC_DATA', str(raised.exception))

    def test_a_windows_start_program_is_started_by_its_wsl_path(self):
        env = {'DS_EPIC_GAME': 'C:\\G', 'DS_EPIC_DATA': 'C:\\D'}
        with mock.patch.dict(os.environ, dict(env, DS_EPIC_START='C:\\Tools\\start.exe')), mock.patch.object(epiccopy, 'lin', lambda p: pathlib.Path('/mnt/c/Tools/start.exe')):
            self.assertEqual(epiccopy.start_program(), '/mnt/c/Tools/start.exe')
        with mock.patch.dict(os.environ, dict(env, DS_EPIC_START='/usr/local/bin/start')):
            self.assertEqual(epiccopy.start_program(), '/usr/local/bin/start')

    def test_smoke_logs_of_an_epic_run_are_in_its_data_folder(self):
        import smokelib
        epic = dict(pid=7, created=0x1d, store='epic', instance='/fake/epic-data')
        self.assertEqual(smokelib.log_path(1, epic, '/copies'), pathlib.Path('/fake/epic-data/redirect-data/mod/mod-7-000000000000001d.log'))
        self.assertEqual(smokelib.log_path(1, dict(pid=7, created=0x1d, instance='/copies/s1'), '/copies'),
                         pathlib.Path('/copies/s1/redirect-data/mod/mod-7-000000000000001d.log'))


if __name__ == '__main__':
    unittest.main()
