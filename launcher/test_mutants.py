"""Every mutant must reach an assertion in the unchanged game-free oracle."""
from pathlib import Path
import os
import shlex
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent
KEYS = ['advice.cpp', '../common/characters.cpp', 'jobs.cpp', '../mod/jobs.cpp', '../mod/raid.cpp', '../mod/picks.cpp', '../mod/route.cpp', '../world/identity.cpp', '../world/collection.cpp', '../vendor/monocypher/monocypher.c', '../vendor/monocypher/monocypher-ed25519.c']

sys.path.insert(0, str(ROOT.parent/'mod'))
import mutants  # the shared side-by-side runner

def run(args, **kwargs):
    if args[0] in ('g++', 'cc'):
        args = shlex.split(os.environ.get('OBJCACHE', '')) + args
    return subprocess.run(args, cwd=ROOT, text=True, capture_output=True, **kwargs)

# python3 test_mutants.py [STAGE ...]: the stages named (no argument: all, in order), so `make -j` can run them side by side.
STAGES = ['core', 'group', 'identity', 'owner', 'collections', 'install', 'saves', 'testsaves', 'invite']
stages = sys.argv[1:] or STAGES
unknown = [s for s in stages if s not in STAGES]
if unknown:
    raise SystemExit('unknown stage %s (stages: %s)' % (unknown, ' '.join(STAGES)))

with tempfile.TemporaryDirectory(prefix='ds-launcher-mutants-') as directory:
    work = Path(directory)
    def core_exe(name):
        """core_test built with -DMUTANT_name (the socket stages run it too, so each stage builds what it needs)."""
        exe = work/name
        if not exe.exists():
            result = run(['g++', '-std=c++17', '-O1', '-Wall', '-Wextra', '-Werror', '-DMUTANT_'+name,
                          'core_test.cpp', 'core.cpp', 'group_features.cpp', 'strand.cpp', 'owner.cpp', '../mod/config.cpp', '../mod/comfort.cpp', '../mod/flow.cpp', '../mod/cargolabels.cpp', '../redirect/path_map.cpp', *KEYS, '../world/signatures.cpp', '-o', str(exe)])
            if result.returncode:
                raise SystemExit(result.stderr)
        return exe
    def one(name):
        exe = core_exe(name)
        with tempfile.TemporaryDirectory(dir=work) as fixture:
            result = run([str(exe), fixture])
        if result.returncode != 1 or 'launcher oracle:' not in result.stderr:
            raise SystemExit(f'SURVIVED or crashed {name}: {result.returncode}\n{result.stdout}\n{result.stderr}')
        return name
    if 'core' in stages:
        for name in mutants.parallel(one, ['GROUP_SERVICE_SILENT', 'GROUP_SERVICE_DROPPED', 'GROUP_SERVICE_ANYWHERE', 'GROUP_NO_NAME', 'STRAND_PLAY_STYLE', 'STRAND_NAME_OLD', 'COLOURS_LAUNCHER', 'CONFIG_PLAY', 'SOLO_NO_STRANDBOX', 'GROUP_PEER', 'GROUP_PEERS', 'GROUP_NO_RELAY', 'GROUP_KEY', 'GROUP_ID', 'GROUP_ROUTE', 'GROUP_INVITE_KIND', 'GROUP_TYPED_ADDRESS', 'GROUP_STEAM_IS_HOST', 'OPENSTRAND_SCHEME', 'GROUP_SAME_PC', 'GROUP_EPIC_NAMED', 'GROUP_HOST_ACCOUNT', 'DIAG_GROUP_KEY',
                                          'GROUP_POLICY', 'STRAND_ACCOUNT', 'STRAND_EPIC_WORDS', 'STRAND_PARSE', 'STRAND_WRONG_KEY', 'STRAND_HOST_STALE', 'STRAND_OLD_SERVER', 'STRAND_SEND_FAIL', 'STRAND_FRIENDS_READ', 'STRAND_DEFAULTS', 'STRAND_PER_SERVER', 'STRAND_SETTINGS_KEEP', 'SETTINGS_UNREADABLE', 'ATOMIC_SAME_BYTES', 'FILE_NO_RETRY', 'BACKUP_LINKS', 'OUTPUT_LINKS',
                                          'MISSING_CONFIG_CLOSES', 'TICKET_TARGET', 'TICKET_EXPIRY', 'TICKET_NETWORK', 'TICKET_SERVICE_ANY', 'TICKET_LATIN1', 'TICKET_COMFORT_FIELDS', 'TICKET_COMFORT_POLICY', 'COMFORT_IMPORTS',
                                          'KEYS_KEEP', 'STRAND_SERVER_WORLD', 'GROUP_NO_SERVER_WORLD', 'GROUP_NO_WORLD_CARGO', 'STRAND_SIGN', 'STRAND_NO_PASSES', 'GROUP_TICKET', 'GROUP_RELAY_TOKEN', 'DIAG_TICKET', 'GROUP_NOTICE_TOKEN', 'GROUP_NO_MAP', 'GROUP_NO_PINGS','GROUP_NO_HANDOVER','GROUP_NO_HANDOVER_KEY', 'GROUP_NO_ORDERS', 'GROUP_NO_COLOURS', 'GROUP_NO_TOGETHER', 'GROUP_NO_CASE_LEDGER', 'GROUP_NO_CASE_MARKERS', 'GROUP_NO_ENEMIES', 'GROUP_NO_ROADS', 'GROUP_NO_VEHICLES', 'GROUP_PAIRS', 'GROUP_NO_GEAR', 'GROUP_NO_HELP', 'GROUP_NO_CHAT', 'GROUP_QUICK_CHAT_ALWAYS', 'GROUP_NO_QUICK_CHAT', 'GROUP_NO_TRAVEL', 'GROUP_NO_STATS', 'GROUP_BUILD_RECEIVED', 'GROUP_BUILD_SETTING', 'GROUP_NO_BUILD_SOCIAL', 'GROUP_OFFER_STRAND', 'GROUP_TEST_OWN', 'STRAND_TEST_MODE', 'STRAND_NOTICE_FATAL', 'DIAG_NOTICE_TOKEN', 'STRAND_FREE_BUILD', 'STRAND_VOICE', 
                                          'OWNER_UNSIGNED', 'OWNER_CLOCK', 'OWNER_REJECT_ALL', 'OWNER_REFUSAL', 'OWNER_REMOVE_TEXT', 'OWNER_HOST_ONLY', 'OWNER_PARSE',
                                          'PORT_RANGE', 'BACKUP_RUNNING', 'NESTED_LAB', 'NESTED_RELEASE',
                                          'DIAG_SECRET', 'DIAG_STEAM_ACCOUNT', 'DIAG_EPIC_ACCOUNT', 'DIAG_ADDRESS', 'DIAG_USER', 'DIAG_BOUND', 'DIAG_EXIT_CODE', 'DIAG_REASON', 'DIAG_OUTPUT', 
                                          'LAUNCHER_COLLECTION_UNCHECKED', 'LAUNCHER_CHARACTER_UNOFFERED', 'LAUNCHER_CHARACTER_DISALLOWED', 'LAUNCHER_CHARACTER_ALWAYS_WRITTEN', 'LAUNCHER_SELF_CHARACTER_DROPPED', 'PLAYFLOW_CHARACTERS_DROPPED', 'CHOICES_STORY_CASES', 'CHOICES_STORY_DIALOGS', 'CHOICES_STORY_FINISH', 'CHOICES_FINISH_HOST_READ', 'CHOICES_STORY_EARLY', 'CHOICES_STORY_SHARED', 'CHOICES_STORY_LEAD', 'CHOICES_STORY_OPTIONS', 'CHOICES_NEEDS', 'CHOICES_BODY_DEFAULT', 'CHOICES_CUTSCENE', 'CHOICES_EXTRA_NEEDS', 'CHOICES_ENEMY_APPLY', 'CHOICES_DRIVE_APPLY', 'GROUP_NO_APPLY', 'GROUP_NO_ORDER_APPLY', 'CHOICES_EXTRA_OFF', 'GROUP_MENU_OFF_DROPPED', 'RUINED_CARGO_OFF_DROPPED', 'SUIT_COLOR_DROPPED', 'STATUS_SCREEN_OFF_DROPPED', 'OWN_LOOK_OFF_DROPPED', 'OWN_LOOK_FROM_OTHER', 'JOINER_ORIGIN_ALWAYS', 'JOINER_PREFER_DROPPED', 'CHOICES_ROUTE_KEY_ANY', 'CHOICES_ROUTE_KEY_DROPPED', 'CHOICES_BOARD_KEY_ALWAYS', 'CHOICES_HOSTILE_KEY_ALWAYS', 'CHOICES_WINDOW_RANGE', 'CHOICES_WATCH_AUTO', 'CHOICES_HANDOVER_KEY_ANY', 'CHOICES_STRANDBOX_KEY_DROPPED', 'CHOICES_KEYS_CLASH', 'CHOICES_SHOUT_ALONE', 'CHOICES_REPLAY_BOSS', 'CHOICES_FIGHTS_ONE_KEY', 'UPGRADE_NEVER', 'UPGRADE_OWN', 'UPGRADE_FRESH_LISTS', 'UPGRADE_NO_WRITE', 'UPGRADE_V2_ALL', 'CHOICES_OFF_UNWRITTEN']):
            print('killed', name)
    # The socket test (test_group.py) must fail too when the games' key is not the server's, the server has no relay,
    # a joiner on the host's PC signs in or acts as the host's account, the host's rules do not reach a new world, or
    # a join goes on (or stops) when it should not. One at a time: each socket test takes the first free server port.
    def group(name):
        result = run([sys.executable, '-B', 'test_group.py', str(core_exe(name)), '../world/build/openstrand-server', '../mod/build/coop-swarm'])
        if result.returncode != 1 or 'group server oracle:' not in result.stderr:
            raise SystemExit(f'SURVIVED or crashed {name} (socket test): {result.returncode}\n{result.stdout}\n{result.stderr}')
        return name
    if 'group' in stages:
        for name in map(group, ['GROUP_KEY', 'GROUP_NO_RELAY', 'GROUP_SAME_PC', 'GROUP_EPIC_NAMED', 'GROUP_HOST_ACCOUNT', 'GROUP_POLICY', 'STRAND_ACCOUNT', 'STRAND_WRONG_KEY', 'STRAND_OLD_SERVER', 'STRAND_SEND_FAIL']):
            print('killed', name, '(socket test)')
    # Identity keys on the real server (test_identity.py): the game's ticket and relay token, the signed calls, the kept key.
    def keyed(name):
        result = run([sys.executable, '-B', 'test_identity.py', str(core_exe(name)), '../world/build/openstrand-server'])
        if result.returncode != 1 or 'identity oracle:' not in result.stderr:
            raise SystemExit(f'SURVIVED or crashed {name} (identity socket test): {result.returncode}\n{result.stdout}\n{result.stderr}')
        return name
    if 'identity' in stages:
        for name in map(keyed, ['GROUP_TICKET', 'GROUP_RELAY_TOKEN', 'STRAND_SIGN', 'KEYS_KEEP', 'GROUP_BUILD_RECEIVED', 'GROUP_OFFER_STRAND']):
            print('killed', name, '(identity socket test)')
    # The owner's calls on the real server (test_owner.py): signed with the owner key, one player's objects only, refusals.
    def owned(name):
        result = run([sys.executable, '-B', 'test_owner.py', str(core_exe(name)), '../world/build/openstrand-server'])
        if result.returncode != 1 or 'owner oracle:' not in result.stderr:
            raise SystemExit(f'SURVIVED or crashed {name} (owner socket test): {result.returncode}\n{result.stdout}\n{result.stderr}')
        return name
    if 'owner' in stages:
        for name in map(owned, ['OWNER_UNSIGNED', 'OWNER_REJECT_ALL', 'OWNER_REFUSAL']):
            print('killed', name, '(owner socket test)')
    # Collections on the real server (test_collections.py): a changed string never leaves the launcher.
    def collected(name):
        result = run([sys.executable, '-B', 'test_collections.py', str(core_exe(name)), '../world/build/openstrand-server'])
        if result.returncode != 1 or 'launcher collections oracle:' not in result.stderr:
            raise SystemExit(f'SURVIVED or crashed {name} (collections socket test): {result.returncode}\n{result.stdout}\n{result.stderr}')
        return name
    if 'collections' in stages:
        for name in map(collected, ['LAUNCHER_COLLECTION_UNCHECKED']):
            print('killed', name, '(collections socket test)')
    # The install core (install.h, shared with Setup): every protection of install_test.cpp has its mutant.
    def installer(name):
        exe = work/('install-'+name)
        result = run(['g++', '-std=c++17', '-O1', '-Wall', '-Wextra', '-DMUTANT_INSTALL_'+name, 'install_test.cpp', 'install.cpp', '-o', str(exe)])
        if result.returncode:
            raise SystemExit(result.stderr)
        with tempfile.TemporaryDirectory(dir=work) as fixture:
            result = run([str(exe), fixture])
        if result.returncode != 1 or 'install oracle:' not in result.stderr:
            raise SystemExit(f'SURVIVED or crashed install {name}: {result.returncode}\n{result.stdout}\n{result.stderr}')
        return name
    if 'install' in stages:
        for name in mutants.parallel(installer, ['OVERWRITE_FOREIGN', 'TRUSTS_EXISTENCE', 'RECEIPT_IGNORES_PENDING', 'NO_BUILD_CHECK', 'IGNORES_RUNNING',
                                                 'NO_PACKAGE_CHECK', 'STALE_KEPT', 'PRUNE_ANYTHING', 'NO_ROLLBACK', 'UNINSTALL_DELETES_CHANGED', 'UNINSTALL_DELETES_FOREIGN',
                                                 'MANIFEST_ESCAPE', 'FOLLOWS_LINKS', 'VDF_ESCAPES', 'VDF_FIRST_ONLY', 'ACF_IGNORED', 'GAME_DUPLICATES', 'UNINSTALL_ENTRY_ONLY', 'EPIC_FIRST', 'EPIC_ANY_APP', 'XBOX_ANY_PACKAGE', 'XBOX_ANY_FOLDER', 'XBOX_ANY_PACKAGE_NAME',
                                                 'UNINSTALL_IGNORES_FAILURE', 'LEGACY_RECEIPT_REFUSED', 'MIGRATE_FOLLOWS_LINKS', 'MIGRATE_IGNORES_RUNNING',
                                                 'MIGRATE_NO_RECURSE', 'MIGRATE_OVERWRITES', 'MIGRATE_DROPS_OLD']):
            print('killed install', name)
    def save(name):
        exe = work/name
        result = run(['g++', '-std=c++17', '-O1', '-Wall', '-Wextra', '-Werror', '-DMUTANT_'+name,
                      'saves_test.cpp', 'saves.cpp', 'core.cpp', 'group_features.cpp', 'strand.cpp', '../mod/config.cpp', '../redirect/path_map.cpp', *KEYS, '-o', str(exe)])
        if result.returncode:
            raise SystemExit(result.stderr)
        with tempfile.TemporaryDirectory(dir=work) as fixture:
            result = run([str(exe), fixture])
        if result.returncode != 1 or 'launcher oracle:' not in result.stderr:
            raise SystemExit(f'SURVIVED or crashed {name}: {result.returncode}\n{result.stdout}\n{result.stderr}')
        return name
    if 'saves' in stages:
        for name in mutants.parallel(save, ['SAVE_LINKS', 'SAVE_RESIGN', 'SAVE_NAMED_OTHER', 'SAVE_PADDING', 'SAVE_TAIL', 'SAVE_EPIC_ID', 'SAVE_EPIC_ROOT', 'SAVE_STEAM_ROOT', 'SAVE_EPIC_USER', 'SAVE_EPIC_NEWEST', 'SAVE_XBOX_NAMES', 'SAVE_XBOX_USER', 'SAVE_XBOX_FOLDER']):
            print('killed', name)
    # Test saves (testsaves.h): the pack against its manifest, checkpoints only, re-signed for the player, the co-op
    # saves moved aside first, never the ordinary saves, never while the game runs.
    def testsave(name):
        exe = work/name
        result = run(['g++', '-std=c++17', '-O1', '-Wall', '-Wextra', '-Werror', '-DMUTANT_'+name,
                      'testsaves_test.cpp', 'testsaves.cpp', 'saves.cpp', 'core.cpp', 'group_features.cpp', 'strand.cpp', '../mod/config.cpp', '../redirect/path_map.cpp', *KEYS, '-o', str(exe)])
        if result.returncode:
            raise SystemExit(result.stderr)
        with tempfile.TemporaryDirectory(dir=work) as fixture:
            result = run([str(exe), fixture])
        if result.returncode != 1 or 'launcher oracle:' not in result.stderr:
            raise SystemExit(f'SURVIVED or crashed {name}: {result.returncode}\n{result.stdout}\n{result.stderr}')
        return name
    if 'testsaves' in stages:
        for name in mutants.parallel(testsave, ['TESTSAVES_HASH', 'TESTSAVES_LEGACY_NAME', 'TESTSAVES_PATH', 'TESTSAVES_EXTRA', 'TESTSAVES_RESIGN', 'TESTSAVES_BACKUP', 'TESTSAVES_ORDINARY', 'TESTSAVES_RUNNING', 'TESTSAVES_EPIC_TREE',
                                                 'REPAIR_ANY', 'REPAIR_UNVERIFIED', 'REPAIR_NO_BACKUP', 'REPAIR_LINKS', 'REPAIR_INSTALL']):
            print('killed', name)
    if 'invite' in stages:
        changes = [
            ('invite-crc', 'coop_invite.h', ' || ci_crc8(b, n - 1) != b[n - 1]', '', 'coop_invite_test.c'),
            ('invite-prefix', 'coop_invite.h', 'if (which != mine)', 'if (0 && which != mine)', 'coop_invite_test.c'),
        ]
        for name, header, before, after, test in changes:
            mutant = work/name
            shutil.copytree(ROOT/'vendor', mutant)
            path = mutant/header
            source = path.read_text()
            if source.count(before) != 1:
                raise SystemExit(f'mutant drift {name}: {source.count(before)}')
            path.write_text(source.replace(before, after))
            exe = mutant/'test'
            result = run(['cc', '-std=c99', '-O1', '-I'+str(mutant), str(mutant/'tests'/test), '-o', str(exe)])
            if result.returncode:
                raise SystemExit(result.stderr)
            result = run([str(exe), '1000'])
            if result.returncode != 1 or 'FAIL' not in result.stdout:
                raise SystemExit(f'SURVIVED or crashed {name}: {result.returncode}\n{result.stdout}\n{result.stderr}')
            print('killed', name)
