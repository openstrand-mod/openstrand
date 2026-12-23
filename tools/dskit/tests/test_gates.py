import errno
import hashlib
import io
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import types
import unittest
from unittest import mock

import testenv  # noqa: F401  (first: the settings the tests run under)
HERE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(HERE))
import common
import identify_build as identify
import prepare_instances as prepare
import snapshot_saves as saves
import verify_isolation as isolation


class DigestTest(unittest.TestCase):
    def test_transient_memory_error_restarts_hash_at_byte_zero(self):
        failed = mock.MagicMock()
        failed.__enter__.return_value.read.side_effect = [b'partial', OSError(errno.ENOMEM, 'read')]
        with mock.patch.object(Path, 'open', side_effect=[failed, io.BytesIO(b'expected')]) as opened, \
                mock.patch.object(common.time, 'sleep') as sleep:
            self.assertEqual(common.digest('test.dll'), hashlib.sha256(b'expected').hexdigest())
        self.assertEqual(opened.call_count, 2)
        sleep.assert_called_once_with(0.5)

    def test_other_errors_and_persistent_memory_errors_fail_closed(self):
        for code, attempts in ((errno.ENOENT, 1), (errno.ENOMEM, 4)):
            with self.subTest(code=code), mock.patch.object(Path, 'open', side_effect=OSError(code, 'open')) as opened, \
                    mock.patch.object(common.time, 'sleep'):
                with self.assertRaises(OSError) as failure:
                    common.digest('test.dll')
                self.assertEqual(failure.exception.errno, code)
                self.assertEqual(opened.call_count, attempts)


def pe_bytes():
    data = bytearray(1024)
    data[:2] = b'MZ'
    struct.pack_into('<I', data, 60, 128)
    data[128:132] = b'PE\0\0'
    struct.pack_into('<HHI', data, 132, 34404, 1, 12345)
    struct.pack_into('<H', data, 148, 240)
    struct.pack_into('<H', data, 152, 0x20b)
    struct.pack_into('<H', data, 220, 2)
    data[392:400] = b'.text\0\0\0'
    struct.pack_into('<IIII', data, 400, 512, 4096, 512, 512)
    return data


def vdf_dump(value):
    return '\n'.join('"'+k+'" '+('{\n'+vdf_dump(v)+'\n}' if isinstance(v, dict)
                             else '"'+v+'"') for k, v in value.items())


class Fixture(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        with mock.patch.object(common.dsconfig, 'STEAM_ACCOUNT', '1000001'):
            self.profile = common.load_profile()
        self.profile['bases'] = {k: str(self.root/k) for k in common.BASE_DEFAULTS}
        self.install, self.roots = common.paths(self.profile)
        self.install.mkdir(parents=True)
        self.profile['directories'] = ['Movies', 'data', 'logs']
        for d in self.profile['directories']:
            (self.install/d).mkdir()
        (self.install/'ds.exe').write_bytes(pe_bytes())
        (self.install/'steam_api64.dll').write_bytes(pe_bytes())
        (self.install/'data/a.bin').write_bytes(b'archive')
        (self.install/'Movies/movies.mpk').write_bytes(b'movie')
        (self.install/'logs/runtime.log').write_bytes(b'writable')
        (self.install/'data/unknown.cfg').write_bytes(b'private')
        (self.install/'data/writable.cfg').write_bytes(b'writable archive')
        for path in ('data/a.bin', 'Movies/movies.mpk', 'steam_api64.dll'):
            (self.install/path).chmod(0o444)
        self.profile['files'] = {name: {'size': (self.install/name).stat().st_size,
                                      'sha256': common.digest(self.install/name),
                                      'pe': identify.pe_facts(self.install/name)}
                                 for name in ('ds.exe', 'steam_api64.dll')}
        inv = common.inventory(self.install)
        self.profile['install_size'] = sum(f['size'] for f in inv['files'])
        self.profile['install_file_count'] = len(inv['files'])
        self.profile['manifest']['SizeOnDisk'] = str(self.profile['install_size'])
        self.app = {**self.profile['manifest'], 'installdir': self.profile['install_dir'],
                    'InstalledDepots': self.profile['depots'],
                    'SharedDepots': self.profile['shared_depots']}
        self.manifest = self.install.parents[1]/'appmanifest_1850570.acf'
        self.save_manifest()
        self.profile_path = self.root/'fixture.json'
        self.profile_path.write_text(json.dumps(self.profile))
        self.slot = self.root/'slots/s1'
        self.roots['kojima_dc'].mkdir(parents=True)
        self.savefile = self.roots['kojima_dc']/'profile.dat'
        self.savefile.write_bytes(b'save')

    def save_manifest(self):
        self.manifest.write_text(vdf_dump({'AppState': self.app}))

    def make_plan(self):
        return prepare.plan(self.profile, self.slot, reserve_bytes=0)

    def clients(self):
        result = []
        for n in (1, 2):
            folder = self.root/('client'+str(n)); folder.mkdir(exist_ok=True)
            result.append({'instance': str(folder), 'save': str(folder/'save'),
                           'config': str(folder/'config'), 'method': 'path-hook'})
        return {'instances': result}

    def cli(self, script, *args):
        completed = subprocess.run([sys.executable, '-B', str(HERE/script),
                                    '--profile', str(self.profile_path), *map(str, args)],
                                   capture_output=True, text=True)
        return completed.returncode, json.loads(completed.stdout)


class IdentityTests(Fixture):
    def test_valid_build(self):
        self.assertTrue(identify.identify(self.profile)['ok'])
        code, report = self.cli('identify_build.py')
        self.assertEqual(code, 0)
        self.assertEqual(report['status'], 'pinned build verified')

    def test_changed_hash_mutant(self):
        with (self.install/'ds.exe').open('r+b') as stream:
            stream.seek(1000); stream.write(b'X')
        report = identify.identify(self.profile)
        self.assertFalse(report['ok'])
        self.assertEqual(report['status'], 'corrupt')
        self.assertIn('ds.exe sha256 mismatch', report['errors'])
        self.assertNotEqual(self.cli('identify_build.py')[0], 0)

    def test_changed_build_mutant(self):
        self.app['buildid'] = '999'
        self.save_manifest()
        report = identify.identify(self.profile)
        self.assertFalse(report['ok'])
        self.assertEqual(report['status'], 'game updated, re-pin required')

    def test_missing_dll_mutant(self):
        (self.install/'steam_api64.dll').unlink()
        self.assertIn('missing steam_api64.dll', identify.identify(self.profile)['errors'])

    def test_openstrand_player_build_files_do_not_change_the_identity(self):
        for name in ('avrt.dll', 'AVRT.DLL.coop-receipt.json'):
            (self.install/name).write_bytes(b'openstrand')
        self.assertTrue(identify.identify(self.profile)['ok'])
        (self.install/'d3d11.dll').write_bytes(b'another mod')   # anything else still counts
        self.assertIn('root DLL set mismatch', identify.identify(self.profile)['errors'])
        (self.install/'d3d11.dll').unlink()
        (self.install/'avrt.dll.bak').write_bytes(b'x')
        self.assertIn('file count mismatch', identify.identify(self.profile)['errors'])

    def test_extra_dll_metadata_and_directory_mutants(self):
        (self.install/'extra.dll').touch()
        self.assertIn('root DLL set mismatch', identify.identify(self.profile)['errors'])
        (self.install/'extra.dll').unlink()
        original = self.app['InstalledDepots']
        self.app['InstalledDepots'] = {}; self.save_manifest()
        self.assertIn('installed depots mismatch', identify.identify(self.profile)['errors'])
        self.app['InstalledDepots'] = original; self.save_manifest()
        (self.install/'newdir').mkdir()
        self.assertIn('directory set mismatch', identify.identify(self.profile)['errors'])
        (self.install/'newdir').rmdir()
        self.app['appid'] = '1'; self.save_manifest()
        self.assertIn('manifest appid mismatch', identify.identify(self.profile)['errors'])

    def test_unreadable_and_malformed_fail_closed(self):
        with mock.patch.object(Path, 'read_text', side_effect=PermissionError('denied')):
            self.assertEqual(identify.identify(self.profile)['status'], 'corrupt')
        self.manifest.write_text('"AppState" { "appid" "1"')
        self.assertFalse(identify.identify(self.profile)['ok'])
        self.manifest.write_text('\"AppState\" \"bad\"')
        self.assertFalse(identify.identify(self.profile)['ok'])
        with self.assertRaises(ValueError):
            identify.vdf('"a" "1" "a" "2"')

    def test_pe_facts_mutant(self):
        self.profile['files']['ds.exe']['pe']['machine'] = 123
        self.assertIn('ds.exe PE machine mismatch', identify.identify(self.profile)['errors'])


class SnapshotTests(Fixture):
    def test_sorted_absent_and_no_changes(self):
        baseline = saves.snapshot(self.profile)
        self.assertFalse(baseline['roots']['steam_cloud']['exists'])
        self.assertEqual(saves.compare(baseline, saves.snapshot(self.profile)), [])
        for r in baseline['roots'].values():
            self.assertEqual(r['directories'], sorted(r['directories']))
            self.assertEqual(r['files'], sorted(r['files'], key=lambda f: f['path']))

    def test_byte_added_deleted_directory_and_absent_root_mutants(self):
        for mutation in ('byte', 'added', 'deleted', 'directory', 'absent_root'):
            baseline = saves.snapshot(self.profile)
            if mutation == 'byte':
                self.savefile.write_bytes(b'Save')
            elif mutation == 'added':
                (self.roots['kojima_dc']/'extra').write_bytes(b'new')
            elif mutation == 'deleted':
                self.savefile.unlink()
            elif mutation == 'directory':
                (self.roots['kojima_dc']/'empty').mkdir()
            else:
                self.roots['steam_cloud'].mkdir(parents=True)
            with self.subTest(mutation=mutation):
                self.assertTrue(saves.compare(baseline, saves.snapshot(self.profile)))

    def test_second_compare_catches_settled_change(self):
        baseline = saves.snapshot(self.profile)
        with mock.patch.object(saves.time, 'sleep', side_effect=lambda _: self.savefile.write_bytes(b'cloud')) as sleep:
            report = saves.compare_now(self.profile, baseline, 0)
        sleep.assert_called_once_with(0)
        self.assertEqual(report['changes'], [])
        self.assertTrue(report['settled_changes'])
        self.assertFalse(report['ok'])

    def test_invalid_settle_time(self):
        for value in (-1, float('nan'), float('inf'), 3601):
            with self.subTest(value=value), self.assertRaises(ValueError):
                saves.compare_now(self.profile, saves.snapshot(self.profile), value)

    def test_snapshot_cli_and_compare_cli(self):
        output = self.root/'baseline.json'
        self.assertEqual(self.cli('snapshot_saves.py', '--output', output)[0], 0)
        self.assertEqual(self.cli('snapshot_saves.py', '--compare', output, '--settle-seconds', 0)[0], 0)
        self.savefile.write_bytes(b'changed')
        code, report = self.cli('snapshot_saves.py', '--compare', output)
        self.assertEqual(code, 1)
        self.assertTrue(report['changes'])

    def test_symlink_source_rejected(self):
        (self.roots['kojima_dc']/'escape').symlink_to(self.install/'ds.exe')
        with self.assertRaisesRegex(ValueError, 'link'):
            saves.snapshot(self.profile)


class PreparationTests(Fixture):
    def test_allowlist_ignores_mode_and_unknowns_default_to_copy(self):
        for name in ('data/a.bin', 'Movies/movies.mpk', 'steam_api64.dll'):
            (self.install/name).chmod(0o777)
            self.assertEqual(prepare.classification(name, 0o777, self.profile), 'link')
        for name in ('ds.exe', 'data/new.cfg', 'data/sub/new.bin', 'Movies/new.mpk',
                     'Movies/a.bk2', 'Movies/a.bik', 'new.dll', 'settings.ini'):
            with self.subTest(name=name):
                self.assertEqual(prepare.classification(name, 0o444, self.profile), 'copy')
        state = self.make_plan()
        self.assertEqual(state['unexpected_asset_files'], ['data/unknown.cfg', 'data/writable.cfg'])

    def test_update_new_file_is_private_after_identity_review(self):
        new = self.install/'Movies/new.mpk'
        new.write_bytes(b'new update file')
        with self.assertRaisesRegex(ValueError, 'source identity failed'):
            self.make_plan()
        # Simulate a reviewed re-pin; identity must not silently accept updates.
        self.profile['install_file_count'] += 1
        self.profile['install_size'] += new.stat().st_size
        self.profile['manifest']['SizeOnDisk'] = str(self.profile['install_size'])
        self.app['SizeOnDisk'] = str(self.profile['install_size'])
        self.save_manifest()
        state = self.make_plan()
        entry = next(f for f in state['files'] if f['path'] == 'Movies/new.mpk')
        self.assertEqual(entry['action'], 'copy')
        self.assertIsNotNone(entry['sha256'])
        self.assertIn('Movies/new.mpk', state['unexpected_asset_files'])
        prepare.create(self.profile, state)
        self.assertFalse(os.path.samefile(new, self.slot/'Movies/new.mpk'))
        with mock.patch.object(prepare.shutil, 'disk_usage', return_value=types.SimpleNamespace(free=state['required_free_bytes']-1)):
            self.assertFalse(prepare.plan(self.profile, self.root/'slots/s2', 0)['ok'])

    def test_proxy_write_must_use_new_name_and_never_linked_path(self):
        state = self.make_plan()
        prepare.assert_private_writes(state, ['version.dll', 'ds.exe', prepare.STATE])
        for name in ('steam_api64.dll', 'STEAM_API64.DLL', 'data/a.bin', 'Movies/movies.mpk'):
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, 'write targets linked'):
                prepare.assert_private_writes(state, [name])
        state['write_paths'].append('steam_api64.dll')
        with self.assertRaisesRegex(ValueError, 'write targets linked'):
            prepare.create(self.profile, state)
        self.assertFalse(self.slot.exists())

    def test_plan_and_create(self):
        state = self.make_plan()
        actions = {f['path']: f['action'] for f in state['files']}
        self.assertEqual(actions['ds.exe'], 'copy')
        self.assertEqual(actions['logs/runtime.log'], 'copy')
        self.assertEqual(actions['data/unknown.cfg'], 'copy')
        self.assertEqual(actions['data/writable.cfg'], 'copy')
        for path in ('data/a.bin', 'Movies/movies.mpk', 'steam_api64.dll'):
            self.assertEqual(actions[path], 'link')
        before = saves.snapshot(self.profile)
        self.assertTrue(prepare.create(self.profile, state)['ok'])
        self.assertTrue(prepare.verify_sources(state, self.profile)['ok'])
        self.assertFalse(os.path.samefile(self.install/'ds.exe', self.slot/'ds.exe'))
        self.assertTrue(os.path.samefile(self.install/'data/a.bin', self.slot/'data/a.bin'))
        self.assertEqual(saves.compare(before, saves.snapshot(self.profile)), [])

    def test_two_slots_and_expected_peer_link_counts(self):
        first = self.make_plan(); prepare.create(self.profile, first)
        second = prepare.plan(self.profile, self.root/'slots/s2', 0)
        prepare.create(self.profile, second)
        self.assertTrue(prepare.verify_sources(first, self.profile, [second])['ok'])
        self.assertTrue(prepare.verify_sources(second, self.profile, [first])['ok'])
        self.assertFalse(os.path.samefile(self.slot/'ds.exe', self.root/'slots/s2/ds.exe'))
        # verify_sources adds the sibling copies it finds (s[0-9]* with a state file), so the link
        # count is explained without naming the peer. A copy that is NOT recorded (no state file) is still an
        # unexplained extra link on every source file and must fail.
        self.assertTrue(prepare.verify_sources(first, self.profile)['ok'])
        (self.root/'slots/s2'/prepare.STATE).unlink()
        with self.assertRaisesRegex(ValueError, 'source changed'):
            prepare.verify_sources(first, self.profile)

    def two_slots(self):
        first = self.make_plan(); prepare.create(self.profile, first)
        second = prepare.plan(self.profile, self.root/'slots/s2', 0); prepare.create(self.profile, second)
        return first, second

    def same_size_rewrite(self, path, data):
        """A write that keeps the size and puts the mtime back: only a hash can see it."""
        before = path.stat()
        path.chmod(0o644)
        path.write_bytes(data)
        os.utime(path, ns=(before.st_atime_ns, before.st_mtime_ns))
        path.chmod(0o444)

    def test_verify_group_checks_both_slots_like_two_single_verifies(self):
        first, second = self.two_slots()
        self.assertTrue(prepare.verify_group([first, second], self.profile)['ok'])
        code, report = self.cli('prepare_instances.py', '--verify-group', self.slot, '--verify-group', self.root/'slots/s2')
        self.assertEqual((code, report['ok']), (0, True))
        self.assertNotEqual(self.cli_code('prepare_instances.py', '--verify-group', self.slot), 0)

    def cli_code(self, script, *args):
        return subprocess.run([sys.executable, '-B', str(HERE/script), '--profile', str(self.profile_path),
                               *map(str, args)], capture_output=True, text=True).returncode

    def test_fast_verify_still_fails_on_a_same_size_write_through_a_link_mutant(self):
        # A pinned linked file rewritten through the instance link, same size, mtime restored: size, mtime, inode and
        # link count all look right, so the hash of the source must still catch it (single and group verify).
        first, second = self.two_slots()
        self.same_size_rewrite(self.slot/'steam_api64.dll', b'X'*(self.install/'steam_api64.dll').stat().st_size)
        with self.assertRaisesRegex(ValueError, 'source changed: steam_api64.dll'):
            prepare.verify_sources(first, self.profile, [second])
        with self.assertRaisesRegex(ValueError, 'source changed: steam_api64.dll'):
            prepare.verify_group([first, second], self.profile)

    def test_fast_verify_still_fails_on_a_same_size_private_copy_change_mutant(self):
        first, second = self.two_slots()
        self.same_size_rewrite(self.slot/'ds.exe', b'Y'*(self.slot/'ds.exe').stat().st_size)
        with self.assertRaisesRegex(ValueError, 'instance file changed: ds.exe'):
            prepare.verify_group([first, second], self.profile)

    def test_fast_verify_still_fails_on_a_wrong_link_count_mutant(self):
        first, second = self.two_slots()
        self.assertTrue(prepare.verify_group([first, second], self.profile)['ok'])
        os.link(self.install/'data/a.bin', self.root/'stray-link')   # one link too many on a source archive
        with self.assertRaisesRegex(ValueError, 'source changed: data/a.bin'):
            prepare.verify_group([first, second], self.profile)
        os.unlink(self.root/'stray-link')

    def test_fast_verify_fails_on_a_private_file_linked_between_slots_mutant(self):
        first, second = self.two_slots()
        (self.root/'slots/s2/ds.exe').unlink()
        os.link(self.slot/'ds.exe', self.root/'slots/s2/ds.exe')
        with self.assertRaisesRegex(ValueError, 'private files shared|source changed|identity'):
            prepare.verify_group([first, second], self.profile)

    def test_linked_instance_file_is_not_hashed_again_but_source_and_private_copies_are(self):
        first, second = self.two_slots()
        seen = []
        original = prepare.digest
        def spy(path):
            seen.append(str(path)); return original(path)
        with mock.patch.object(prepare, 'digest', side_effect=spy):
            prepare.verify_group([first, second], self.profile)
        self.assertIn(str(self.install/'steam_api64.dll'), seen)
        self.assertNotIn(str(self.slot/'steam_api64.dll'), seen)   # the same inode as the source
        self.assertIn(str(self.slot/'ds.exe'), seen)               # a private copy has bytes of its own
        self.assertEqual(seen.count(str(self.install/'steam_api64.dll')), 1)   # shared by the group, hashed once

    def test_private_files_cannot_be_shared_between_slots(self):
        first = self.make_plan(); prepare.create(self.profile, first)
        second_path = self.root/'slots/s2'
        second = prepare.plan(self.profile, second_path, 0)
        prepare.create(self.profile, second)
        (second_path/'ds.exe').unlink()
        os.link(self.slot/'ds.exe', second_path/'ds.exe')
        with self.assertRaisesRegex(ValueError, 'private files shared'):
            prepare.verify_sources(first, self.profile, [second])

    def test_stale_or_retargeted_plan_mutant(self):
        state = self.make_plan()
        state['source'] = str(self.root/'wrong-source')
        with self.assertRaisesRegex(ValueError, 'plan changed'):
            prepare.create(self.profile, state)
        self.assertFalse(self.slot.exists())

    def test_real_source_creation_gate_without_real_writes(self):
        source, _ = common.paths(common.load_profile())
        with self.assertRaisesRegex(ValueError, 'real-install creation closed'):
            prepare.create(self.profile, {'source': str(source), 'destination': str(self.slot)})
        self.assertFalse(self.slot.exists())

    def test_protected_destinations_mutant(self):
        for root in [self.install, *self.roots.values(), *common.bases(common.load_profile()).values()]:
            with self.subTest(root=root), self.assertRaisesRegex(ValueError, 'protected|overlaps'):
                prepare.plan(self.profile, root/'evil', 0)

    def test_writable_link_plan_mutant(self):
        state = self.make_plan()
        next(f for f in state['files'] if f['path'] == 'ds.exe')['action'] = 'link'
        with self.assertRaisesRegex(ValueError, 'planned write targets linked path: ds.exe'):
            prepare.create(self.profile, state)
        self.assertFalse(self.slot.exists())

    def test_writable_link_actual_mutant(self):
        state = self.make_plan(); prepare.create(self.profile, state)
        (self.slot/'ds.exe').unlink()
        os.link(self.install/'ds.exe', self.slot/'ds.exe')
        with self.assertRaisesRegex(ValueError, 'source changed|identity|private file linked'):
            prepare.verify_sources(state, self.profile)

    def test_source_modified_after_provision_mutant(self):
        state = self.make_plan(); prepare.create(self.profile, state)
        archive = self.slot/'data/a.bin'
        archive.chmod(0o644)
        archive.write_bytes(b'corrupt')
        with self.assertRaisesRegex(ValueError, 'source changed'):
            prepare.verify_sources(state, self.profile)

    def test_openstrand_files_in_the_real_install_keep_the_sources_verified(self):
        state = self.make_plan(); prepare.create(self.profile, state)
        (self.install/'avrt.dll').write_bytes(b'openstrand proxy')
        (self.install/'avrt.dll.coop-receipt.json').write_text('{}')
        (self.install/'settings.cfg').write_text('{}')
        prepare.verify_sources(state, self.profile)
        self.assertNotIn('avrt.dll', [f['path'] for f in prepare.source_inventory(self.install, self.profile)['files']])
        def mutant():   # a verify that counts every file again refuses the install
            with mock.patch.object(prepare, 'OPENSTRAND_GAME_FILES', frozenset()):
                prepare.verify_sources(state, self.profile)
        with self.assertRaisesRegex(ValueError, 'source inventory changed'):
            mutant()
        (self.install/'foreign.dll').write_bytes(b'x')
        with self.assertRaisesRegex(ValueError, 'source inventory changed'):
            prepare.verify_sources(state, self.profile)
        (self.install/'foreign.dll').unlink()
        (self.install/'ds.exe').chmod(0o644)
        (self.install/'ds.exe').write_bytes(pe_bytes() + b'!')
        with self.assertRaises(ValueError):
            prepare.verify_sources(state, self.profile)

    def test_archive_metadata_never_hashes_contents(self):
        original = common.digest
        def small_only(path):
            if Path(path).parent.name in ('data', 'Movies') and Path(path).suffix in ('.bin', '.bk2', '.bik', '.mpk'):
                raise AssertionError('archive contents must not be read')
            return original(path)
        with mock.patch.object(common, 'digest', side_effect=small_only), \
             mock.patch.object(prepare, 'digest', side_effect=small_only):
            state = self.make_plan()
            prepare.create(self.profile, state)
            prepare.verify_sources(state, self.profile)
        self.assertIsNone(next(f for f in state['files'] if f['path'] == 'data/a.bin')['sha256'])

    def test_linked_archive_same_size_write_mutant(self):
        state = self.make_plan(); prepare.create(self.profile, state)
        archive = self.slot/'data/a.bin'
        before = archive.stat()
        archive.chmod(0o644)
        archive.write_bytes(b'changed')  # same size, and restore mode to isolate metadata
        archive.chmod(0o444)
        os.utime(archive, ns=(before.st_atime_ns, before.st_mtime_ns+1000000))
        with self.assertRaisesRegex(ValueError, 'source changed: data/a.bin'):
            prepare.verify_sources(state, self.profile)

    def test_copied_archive_metadata_mutant(self):
        state = self.make_plan(); prepare.create(self.profile, state)
        archive = self.slot/'data/writable.cfg'
        archive.write_bytes(b'truncated')
        with self.assertRaisesRegex(ValueError, 'instance file changed: data/writable.cfg'):
            prepare.verify_sources(state, self.profile)

    def test_required_hash_removed_mutant(self):
        state = self.make_plan(); prepare.create(self.profile, state)
        next(f for f in state['files'] if f['path'] == 'ds.exe')['sha256'] = None
        with self.assertRaisesRegex(ValueError, 'missing required hash'):
            prepare.verify_sources(state, self.profile)

    def test_linked_archive_mtime_only_mutant_and_rollback(self):
        state = self.make_plan(); prepare.create(self.profile, state)
        archive = self.slot/'Movies/movies.mpk'
        before = archive.stat()
        os.utime(archive, ns=(before.st_atime_ns, before.st_mtime_ns+1000000))
        with self.assertRaisesRegex(ValueError, 'source changed: Movies/movies.mpk'):
            prepare.verify_sources(state, self.profile)
        os.utime(archive, ns=(before.st_atime_ns, before.st_mtime_ns))
        prepare.shutil.rmtree(self.slot)
        self.assertTrue(prepare.verify_sources(state, self.profile, source_only=True)['ok'])
        os.link(self.install/'Movies/movies.mpk', self.root/'leftover-link')
        with self.assertRaisesRegex(ValueError, 'source changed'):
            prepare.verify_sources(state, self.profile, source_only=True)

    def test_slot_zero_and_plan_verification_cli(self):
        code, state = self.cli('prepare_instances.py', '--slot', 0, '--dry-run', '--copies', self.root/'slots')
        self.assertEqual(code, 0)
        self.assertTrue(state['destination'].endswith('/s0'))
        baseline = self.root/'plan.json'
        baseline.write_text(json.dumps(state))
        self.assertEqual(self.cli('prepare_instances.py', '--verify-plan', baseline, '--source-only')[0], 0)
        prepare.create(self.profile, state)
        self.assertEqual(self.cli('prepare_instances.py', '--verify-plan', baseline)[0], 0)

    def test_mtime_and_linkcount_mutants(self):
        state = self.make_plan(); prepare.create(self.profile, state)
        source = self.install/'ds.exe'
        old = source.stat()
        os.utime(source, ns=(old.st_atime_ns, old.st_mtime_ns+1))
        with self.assertRaisesRegex(ValueError, 'source changed'):
            prepare.verify_sources(state, self.profile)
        os.utime(source, ns=(old.st_atime_ns, old.st_mtime_ns))
        os.link(source, self.root/'unexpected-link')
        with self.assertRaisesRegex(ValueError, 'source changed'):
            prepare.verify_sources(state, self.profile)

    def test_remounted_device_id_is_not_a_source_change(self):
        # The drive's st_dev changed across a WSL reboot while nothing else did.
        first = self.make_plan(); prepare.create(self.profile, first)
        second = prepare.plan(self.profile, self.root/'slots/s2', 0); prepare.create(self.profile, second)
        for state in (first, second):
            for entry in state['files']: entry['device'] = entry['device'] + 1000
        self.assertTrue(prepare.verify_sources(first, self.profile, [second])['ok'])
        # A different file on the same device is still a change: the inode must match.
        for state in (first, second): state['files'][0]['inode'] += 1
        with self.assertRaisesRegex(ValueError, 'source changed'):
            prepare.verify_sources(first, self.profile, [second])

    def test_space_fails_before_creation(self):
        with mock.patch.object(prepare.shutil, 'disk_usage', return_value=types.SimpleNamespace(free=0)):
            state = self.make_plan()
            self.assertFalse(state['ok'])
            with self.assertRaisesRegex(ValueError, 'insufficient'):
                prepare.create(self.profile, state)
        self.assertFalse(self.slot.exists())

    def test_symlink_escape_and_existing_slot(self):
        (self.root/'escape').symlink_to(self.install, target_is_directory=True)
        with self.assertRaises(ValueError):
            prepare.plan(self.profile, self.root/'escape/s1', 0)
        self.slot.mkdir(parents=True)
        with self.assertRaisesRegex(ValueError, 'already exists'):
            self.make_plan()

    def test_dry_run_cli_no_writes_and_real_cli_fixture(self):
        code, report = self.cli('prepare_instances.py', '--slot', 1, '--dry-run', '--copies', self.root/'slots')
        self.assertEqual(code, 0)
        self.assertFalse(self.slot.exists())
        self.assertGreater(report['required_free_bytes'], report['private_bytes'])
        self.assertEqual(self.cli('prepare_instances.py', '--slot', 1, '--copies', self.root/'slots')[0], 0)
        self.assertEqual(self.cli('prepare_instances.py', '--verify', self.slot)[0], 0)

    def test_windows_commands_quote_exact_paths(self):
        command = prepare.windows_command('link', Path('/mnt/c/source/a.bin'), Path("/mnt/c/slots/a'b.bin"))
        self.assertEqual(command, "New-Item -ItemType HardLink -Path 'C:\\slots\\a''b.bin' -Target 'C:\\source\\a.bin'")


class IsolationTests(Fixture):
    def test_independent_declared_destinations_and_original_hashes(self):
        baseline = saves.snapshot(self.profile)
        report = isolation.verify(self.profile, self.clients(), baseline, 0)
        self.assertTrue(report['ok'])
        self.assertEqual(report['live_redirection'], 'UNPROVEN')

    def test_wrong_destination_mutant(self):
        config = self.clients()
        config['instances'][0]['save'] = str(self.roots['kojima_dc'])
        with self.assertRaises(ValueError):
            isolation.verify(self.profile, config, saves.snapshot(self.profile))

    def test_shared_destination_mutant(self):
        for overlap in ('same', 'nested', 'case'):
            config = self.clients()
            first = config['instances'][0]['save']
            config['instances'][1]['save'] = (first if overlap == 'same' else
                                            first+'/nested' if overlap == 'nested' else first.upper())
            with self.subTest(overlap=overlap), self.assertRaises(ValueError):
                isolation.verify(self.profile, config, saves.snapshot(self.profile))

    def test_original_changed_mutant(self):
        baseline = saves.snapshot(self.profile)
        self.savefile.write_bytes(b'changed')
        self.assertFalse(isolation.verify(self.profile, self.clients(), baseline)['ok'])

    def test_pure_path_function_windows(self):
        instances = [{'instance': 'C:/slots/s1', 'save': 'C:/slots/s1/save', 'config': 'C:/slots/s1/config'},
                     {'instance': 'C:/slots/s2', 'save': 'C:/slots/s2/save', 'config': 'C:/slots/s2/config'}]
        self.assertTrue(isolation.validate_destinations(instances, ['C:/Steam', 'C:/Users/someone/saves'])['ok'])
        instances[1]['config'] = 'C:/slots/s1/save/nested'
        with self.assertRaises(ValueError):
            isolation.validate_destinations(instances, ['C:/Steam'])

    def test_cli_isolation(self):
        baseline, config = self.root/'before.json', self.root/'clients.json'
        baseline.write_text(json.dumps(saves.snapshot(self.profile)))
        config.write_text(json.dumps(self.clients()))
        code, report = self.cli('verify_isolation.py', '--config', config, '--baseline', baseline, '--settle-seconds', 0)
        self.assertEqual(code, 0)
        self.assertEqual(report['live_redirection'], 'UNPROVEN')


class SafetyTests(Fixture):
    def test_snapshot_output_inside_original_mutant(self):
        for path in (self.install/'oops.json', self.roots['kojima_dc']/'oops.json',
                     common.base(common.load_profile(), 'kojima_root')/'oops.json'):
            with self.subTest(path=path), self.assertRaisesRegex(ValueError, 'protected'):
                common.write_json(path, {}, self.profile)
        self.assertEqual(self.savefile.read_bytes(), b'save')

    def test_existing_hardlink_output_never_truncated(self):
        alias = self.root/'alias.json'
        os.link(self.savefile, alias)
        with self.assertRaises(ValueError):
            common.write_json(alias, {}, self.profile)
        self.assertEqual(self.savefile.read_bytes(), b'save')


if __name__ == '__main__':
    unittest.main()
