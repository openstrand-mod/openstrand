"""xboxcopy: DS_XBOX_SLOT puts the Xbox app's copy in one copy's place; its start ticket carries only the proxy's keys."""
import os
import pathlib
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / 'kit'))
import epiccopy  # noqa: E402
import xboxcopy  # noqa: E402

XBOX = dict(DS_XBOX_GAME='C:\\XboxGames\\DSDC\\Content', DS_XBOX_DATA='C:\\scratch\\xbox-data', DS_EPIC_SLOT='')
PACKAGE = 'C:\\Program Files\\WindowsApps\\KOJIMAPRODUCTIONSCo.Ltd.DSDC_1.4.1961.0_x64__98qq2hk7wynyj\\ds.exe'


class XboxSlot(unittest.TestCase):
    def test_no_slot_without_the_setting(self):
        with mock.patch.dict(os.environ, {'DS_XBOX_SLOT': '', 'DS_EPIC_SLOT': ''}):
            self.assertIsNone(xboxcopy.slot())
            self.assertFalse(xboxcopy.is_xbox(0) or xboxcopy.is_xbox(1) or epiccopy.is_store_copy(0))

    def test_slot_is_zero_or_one_and_not_beside_an_epic_slot(self):
        for bad in ('2', 'x', '-1'):
            with mock.patch.dict(os.environ, {'DS_XBOX_SLOT': bad}), self.assertRaises(SystemExit):
                xboxcopy.slot()
        with mock.patch.dict(os.environ, {'DS_XBOX_SLOT': '1', 'DS_EPIC_SLOT': '0'}), self.assertRaises(SystemExit):
            xboxcopy.slot()

    def test_folder_of_the_xbox_slot_is_its_data_folder(self):
        with mock.patch.dict(os.environ, dict(XBOX, DS_XBOX_SLOT='1')), \
                mock.patch.object(xboxcopy, 'lin', lambda p: pathlib.Path('/fake') / p.split('\\')[-1]):
            self.assertTrue(xboxcopy.is_xbox(1) and xboxcopy.is_xbox('1') and not xboxcopy.is_xbox(0))
            self.assertTrue(epiccopy.is_store_copy(1) and not epiccopy.is_store_copy(0) and not epiccopy.is_epic(1))
            self.assertEqual(epiccopy.folder(1), pathlib.Path('/fake/xbox-data'))
            import kitenv
            self.assertEqual(epiccopy.folder(0), kitenv.LAB / 's0')

    def test_only_the_xbox_copys_ds_exe_is_its_process(self):
        with mock.patch.dict(os.environ, XBOX):
            self.assertTrue(xboxcopy.owns(PACKAGE))
            self.assertTrue(xboxcopy.owns('c:\\xboxgames\\dsdc\\content\\DS.EXE'))
            self.assertFalse(xboxcopy.owns('C:\\coop\\lab\\deathstranding\\s0\\ds.exe'))
            self.assertFalse(xboxcopy.owns(PACKAGE.replace('ds.exe', 'GameLaunchHelper.exe')))
            self.assertFalse(xboxcopy.owns('C:\\Program Files\\WindowsApps\\Other.Game_1.0_x64__abc\\ds.exe'))

    def seeded(self, root, user, only=None):
        """seed() on a fake data folder: which folders it signed for which user, and the folders left in the account's."""
        account = root / 'data' / xboxcopy.SAVES / '0009_title'
        for d in ('profile', 'quicksave1', 'manualsave2', 'transfer'): (account / d).mkdir(parents=True)
        (account / 'profile/profile.dat').write_bytes(b'p')
        for d in ('quicksave0', 'manualsave3', 'notes'): (root / 'base' / d).mkdir(parents=True)
        signed = []
        import dsresign
        with mock.patch.object(xboxcopy, 'data', lambda: root / 'data'), mock.patch.object(xboxcopy, 'pids', lambda: []), \
                mock.patch.object(dsresign, 'split', lambda raw: (b'', raw)), mock.patch.object(dsresign, 'xor', lambda b: None), \
                mock.patch.object(dsresign, 'user_id', lambda b: user), mock.patch.object(epiccopy, 'steam_profile', lambda n: root / 'steam'), \
                mock.patch.object(epiccopy, 'copy_signed', lambda src, to, who: signed.append((src.name, to.relative_to(account).as_posix(), who))):
            names = xboxcopy.seed(root / 'base', only, profile_from=0)
        return names, signed, sorted(f.name for f in account.iterdir())

    def test_seed_replaces_the_saves_and_signs_for_the_copys_own_user(self):
        user = 'ms_' + '0b' * 16
        with tempfile.TemporaryDirectory() as t:
            names, signed, left = self.seeded(pathlib.Path(t), user)
        self.assertEqual(names, ['manualsave3', 'quicksave0'])
        self.assertEqual(signed, [('steam', 'profile', user), ('manualsave3', 'manualsave3', user), ('quicksave0', 'quicksave0', user)])
        self.assertEqual(left, ['profile', 'transfer'])   # its old checkpoints gone, nothing else

    def test_seed_refuses_another_stores_user_and_an_empty_choice_before_touching_a_save(self):
        for user, only in (('epic_' + '0b' * 16, None), ('76561190000000000', None), ('ms_' + '0b' * 16, 'quicksave9')):
            with tempfile.TemporaryDirectory() as t:
                with self.assertRaises(SystemExit): self.seeded(pathlib.Path(t), user, only)
                self.assertTrue((pathlib.Path(t) / 'data' / xboxcopy.SAVES / '0009_title/quicksave1').is_dir())

    def test_no_profile_yet_is_no_account(self):
        with tempfile.TemporaryDirectory() as t, mock.patch.object(xboxcopy, 'data', lambda: pathlib.Path(t)):
            self.assertEqual(xboxcopy.account(), (None, None))

    @staticmethod
    def env():
        env = {k: 'C:\\Users\\p\\' + k for k in xboxcopy.TICKET_KEYS}
        env.update(COOP_MODULE_INSTANCE='C:\\data', COOP_REDIRECT_INSTANCE='C:\\data\\redirect-data', COOP_MODULE_POLICY='allowlist',
                   COOP_NETWORK_POLICY='enforce', COOP_NETWORK_PEERS='127.0.0.1')
        return env

    def test_a_ticket_the_proxy_would_refuse_starts_nothing(self):
        # Seen live: an empty COOP_NETWORK_PEERS made the proxy refuse the ticket, and the game ran on the account's real saves.
        target = 'C:\\XboxGames\\DSDC\\Content\\ds.exe'
        self.assertEqual(xboxcopy.ticket_why(xboxcopy.ticket_text(self.env(), target)), '')
        for key, value in (('COOP_NETWORK_PEERS', ''), ('COOP_REAL_LOCAL', ''), ('COOP_REAL_ROAMING', 'C:\\data\\x'), ('COOP_REAL_DOCUMENTS', 'a\tb'),
                           ('COOP_REDIRECT_INSTANCE', 'C:\\other\\redirect-data'), ('COOP_NETWORK_POLICY', 'log-only'), ('COOP_MODULE_POLICY', 'off')):
            with self.assertRaises(SystemExit, msg=key): xboxcopy.ticket_text(dict(self.env(), **{key: value}), target)
        good = xboxcopy.ticket_text(self.env(), target)
        for bad in (good[:-1], good + 'OTHER=1\n', good + 'target=x\n', good.replace('expires=', 'expires=x'), good.split('\n', 1)[1], good + '\n'):
            self.assertNotEqual(xboxcopy.ticket_why(bad), '')

    def test_a_start_that_does_not_take_its_ticket_fails_and_leaves_no_ticket(self):
        for said, pid in (('4242|taken', 4242), ('4242|stopped', None), ('none|not started', None), ('', None)):
            with tempfile.TemporaryDirectory() as t:
                ticket = pathlib.Path(t) / 'launcher-session.ini'; ticket.write_text(xboxcopy.ticket_text(self.env(), 'C:\\g\\ds.exe'))
                run = lambda cmd, **kw: mock.Mock(stdout='C:\\t.ini\n' if cmd[0] == 'wslpath' else said + '\n')
                with mock.patch.object(xboxcopy, 'settings', lambda: ('C:\\g', 'C:\\data')), mock.patch.object(xboxcopy, 'pids', lambda: []), \
                        mock.patch.object(xboxcopy.subprocess, 'run', run):
                    if pid: self.assertEqual(xboxcopy.start(ticket), pid)
                    else:
                        with self.assertRaises(SystemExit): xboxcopy.start(ticket)
                self.assertFalse(ticket.exists())

    def test_ticket_holds_the_proxys_keys_the_target_and_two_minutes(self):
        env = self.env()
        env.update(COOP_VIRTUAL_PAD='1', COOP_BACKGROUND_FPS='2')   # kit switches the release proxy refuses in a ticket
        lines = xboxcopy.ticket_text(env, 'C:\\XboxGames\\DSDC\\Content\\ds.exe', now=1000).splitlines()
        keys = [l.split('=', 1)[0] for l in lines]
        self.assertEqual(sorted(keys), sorted(list(xboxcopy.TICKET_KEYS) + ['target', 'expires']))
        self.assertIn('expires=1120', lines)
        self.assertIn('target=C:\\XboxGames\\DSDC\\Content\\ds.exe', lines)

    def test_ticket_keys_are_the_release_proxys(self):
        # redirect/startup_policy.h Keys: a key the proxy does not know makes it refuse the whole ticket.
        text = (pathlib.Path(__file__).resolve().parents[3] / 'redirect' / 'startup_policy.h').read_text()
        listed = text.split('Keys[] = {', 1)[1].split('};', 1)[0]
        self.assertEqual(sorted(xboxcopy.TICKET_KEYS), sorted(k.strip().strip('"') for k in listed.replace('\n', '').split(',') if k.strip()))

    def test_scripted_input_takes_the_kits_own_proxy_and_never_the_players(self):
        with tempfile.TemporaryDirectory() as tree:
            build = pathlib.Path(tree) / 'redirect/build'; build.mkdir(parents=True)
            self.assertEqual(xboxcopy.proxy_dll(tree, dict(virtual_pad=True)).name, 'avrt.dll')   # not built: the player proxy, no scripted input
            (build / 'testpad-avrt.dll').write_bytes(b'x')
            self.assertEqual(xboxcopy.proxy_dll(tree, dict(virtual_pad=True)).name, 'testpad-avrt.dll')
            self.assertEqual(xboxcopy.proxy_dll(tree, dict(virtual_pad=False)).name, 'avrt.dll')
            self.assertEqual(xboxcopy.proxy_dll(tree, {}).name, 'avrt.dll')
        root = pathlib.Path(__file__).resolve().parents[3]
        rules = [l for l in (root / 'redirect/Makefile').read_text().splitlines() if 'COOP_TEST_PAD' in l]
        self.assertEqual(len(rules), 1); self.assertNotIn('AVRT_VERSION_RES', rules[0])
        self.assertNotIn('testpad', (root / 'tools/release.sh').read_text())


if __name__ == '__main__':
    unittest.main()
