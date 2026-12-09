"""Game-free tests of the quiet, explained test copy (redirect/test_run.h): the kit starts every disposable copy with
COOP_MUTE_AUDIO=1 and COOP_EXIT_TRACE=1, DS_TEST_QUIET=0 leaves them off, a bad value is refused, and each launch path of a
game copy uses it. Mutants: a kit that forgets one switch, a kit that ignores the opt-out and a launch path that never asks
must each fail the check that guards it."""
import re
import sys
import unittest
from pathlib import Path
from unittest import mock

import testenv  # noqa: F401  (first: the settings the tests run under)
HERE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(HERE)); sys.path.insert(0, str(HERE / 'live'))
import redirect_support  # noqa: E402

SWITCHES = ('COOP_MUTE_AUDIO', 'COOP_EXIT_TRACE')
PATHS = {'ds.py': HERE / 'kit' / 'ds.py', 'launcherpair.py': HERE / 'kit' / 'launcherpair.py', 'live/instance.py': HERE / 'live' / 'instance.py'}


def check_default(quiet_env):
    env = quiet_env({})
    assert all(env.get(k) == '1' for k in SWITCHES), env
    assert quiet_env({'DS_TEST_QUIET': '1'}) == env
    assert quiet_env({'DS_TEST_QUIET': ''}) == env


def check_opt_out(quiet_env):
    assert quiet_env({'DS_TEST_QUIET': '0'}) == {}


def check_refuses(quiet_env):
    for bad in ('2', 'no', 'true', '0 '):
        try:
            quiet_env({'DS_TEST_QUIET': bad})
        except ValueError:
            continue
        raise AssertionError('accepted ' + repr(bad))


def check_launch_paths(sources):
    for name, text in sources.items():
        assert re.search(r'quiet_env\(\)', text), name + ' starts a copy without the quiet switches'


class QuietCopy(unittest.TestCase):
    def test_default_switches_on(self): check_default(redirect_support.quiet_env)
    def test_opt_out(self): check_opt_out(redirect_support.quiet_env)
    def test_bad_value_refused(self): check_refuses(redirect_support.quiet_env)

    def test_the_process_environment_is_read_when_none_is_given(self):
        with mock.patch.dict('os.environ', {'DS_TEST_QUIET': '0'}):
            self.assertEqual(redirect_support.quiet_env(), {})
        with mock.patch.dict('os.environ', {}, clear=False):
            import os
            os.environ.pop('DS_TEST_QUIET', None)
            self.assertEqual(redirect_support.quiet_env(), dict(redirect_support.QUIET_COPY))

    def test_the_returned_dict_is_a_copy(self):
        redirect_support.quiet_env({})['COOP_MUTE_AUDIO'] = '0'
        self.assertEqual(redirect_support.QUIET_COPY['COOP_MUTE_AUDIO'], '1')

    def test_each_launch_path_asks_for_it(self):
        check_launch_paths({k: p.read_text() for k, p in PATHS.items()})

    def test_the_live_copy_launches_with_both_switches(self):
        import instance
        copy = instance.Copy(mock.MagicMock(), None, 0, {}, extra_env={'COOP_BACKGROUND_FPS': '2'})
        self.assertTrue(all(copy.launch_env[k] == '1' for k in SWITCHES))
        self.assertEqual(copy.launch_env['COOP_BACKGROUND_FPS'], '2')   # the caller's own entries still win
        with mock.patch.dict('os.environ', {'DS_TEST_QUIET': '0'}):
            self.assertFalse(any(k in instance.Copy(mock.MagicMock(), None, 0, {}).launch_env for k in SWITCHES))

    def test_the_player_launcher_lane_does_not_get_them(self):
        text = PATHS['launcherpair.py'].read_text()
        self.assertRegex(text, r"LAUNCHERPAIR_PLAYER.*\n\s+env = \{\}")

    # Mutants: every one must fail the check that guards that piece.
    def test_mutant_one_switch_missing(self):
        with self.assertRaises(AssertionError):
            check_default(lambda e: {'COOP_MUTE_AUDIO': '1'} if e.get('DS_TEST_QUIET') != '0' else {})

    def test_mutant_opt_out_ignored(self):
        with self.assertRaises(AssertionError):
            check_opt_out(lambda e: dict(redirect_support.QUIET_COPY))

    def test_mutant_bad_value_accepted(self):
        with self.assertRaises(AssertionError):
            check_refuses(lambda e: dict(redirect_support.QUIET_COPY))

    def test_mutant_launch_path_forgets(self):
        sources = {k: p.read_text() for k, p in PATHS.items()}
        sources['ds.py'] = sources['ds.py'].replace('quiet_env()', 'dict()')
        with self.assertRaises(AssertionError):
            check_launch_paths(sources)


if __name__ == '__main__':
    unittest.main()
