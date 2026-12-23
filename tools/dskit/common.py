"""Shared game-free path, inventory and report helpers. No Windows execution."""
import argparse
import errno
import hashlib
import json
import os
from pathlib import Path
import stat
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parent))
import dsconfig  # noqa: E402

HERE = Path(__file__).resolve().parent
DEFAULT_PROFILE = HERE / 'profile.json'


# Where each named base folder comes from when the profile does not name it (tests give a profile explicit bases, so
# they never ask Windows). kojima_root is the only one that needs Windows (%LOCALAPPDATA%), so it is resolved only when used.
BASE_DEFAULTS = {
    'steam_root': lambda: dsconfig.STEAM_ROOT,
    'userdata_root': lambda: dsconfig.STEAM_ROOT / 'userdata',
    'kojima_root': lambda: dsconfig.local_appdata() / 'KojimaProductions',
}


def load_profile(path=DEFAULT_PROFILE):
    """The pinned build profile. `bases` (steam_root, userdata_root, kojima_root) are not in the file: they come from
    dsconfig unless the profile (a test's) names them. The Steam Cloud save root exists only when dsconfig has a
    steam_account: its `relative` is "{steam_account}/<app id>"."""
    profile = json.loads(Path(path).read_text())
    cloud = profile.get('save_roots', {}).get('steam_cloud')
    if cloud and '{steam_account}' in cloud['relative']:
        if dsconfig.STEAM_ACCOUNT: cloud['relative'] = cloud['relative'].replace('{steam_account}', dsconfig.STEAM_ACCOUNT)
        else: del profile['save_roots']['steam_cloud']
    return profile


def base(profile, name):
    """One base folder: the profile's own value, else the dsconfig default (resolved only now)."""
    given = profile.get('bases', {}).get(name)
    return Path(given).resolve() if given else Path(BASE_DEFAULTS[name]()).resolve()


def bases(profile):
    names = set(profile.get('bases', {})) | set(BASE_DEFAULTS) | {i['base'] for i in profile['save_roots'].values()}
    return {n: base(profile, n) for n in sorted(names)}


def paths(profile):
    install = base(profile, 'steam_root') / 'steamapps/common' / profile['install_dir']
    roots = {name: base(profile, item['base']) / item['relative']
             for name, item in profile['save_roots'].items()}
    return install, roots


def within(path, root):
    # Windows paths on NTFS are case insensitive, including when viewed via WSL.
    a, b = str(Path(path).resolve()).casefold(), str(Path(root).resolve()).casefold()
    return a == b or a.startswith(b.rstrip('/') + '/')


def overlaps(a, b):
    return within(a, b) or within(b, a)


_PROTECTED = {}


def protected(profile):
    # Fixture overrides can never remove protection for the real roots (the default profile's).
    # Resolved once per process and profile: each resolve is several lstat calls, which cost about 1 ms each on a
    # WSL drive mount, and launch checks call this for every file of the install (66 s per launch before caching).
    key = json.dumps([load_profile(), profile], sort_keys=True)
    if key not in _PROTECTED:
        result = []
        for p in (load_profile(), profile):
            install, roots = paths(p)
            result.extend([install, *roots.values()])
            result.extend(bases(p).values())
        _PROTECTED[key] = [Path(r).resolve() for r in result]
    return list(_PROTECTED[key])


def safe_destination(path, profile):
    path = Path(path).absolute()
    resolved = str(path.resolve()).casefold()
    for root in protected(profile):
        # Roots are already resolved; compare as within() does (case-insensitive NTFS).
        r = str(root).casefold()
        if resolved == r or resolved.startswith(r.rstrip('/') + '/'):
            raise ValueError('protected destination: ' + str(path))
    # Reject symlinks even when they resolve to an otherwise acceptable path.
    for part in (path, *path.parents):
        if part.is_symlink():
            raise ValueError('symlink destination: ' + str(part))
    if path.exists() and (not path.is_dir()) and path.stat().st_nlink != 1:
        raise ValueError('aliased destination: ' + str(path))
    return path


def write_json(path, value, profile):
    path = safe_destination(path, profile)
    # Never truncate an existing file (including a hard link to protected data).
    with path.open('x') as stream:
        json.dump(value, stream, indent=2, sort_keys=True)
        stream.write('\n')


def digest(path):
    path = Path(path)
    for delay in (0.5, 1.0, 2.0, None):
        try:
            h = hashlib.sha256()
            with path.open('rb') as stream:
                for block in iter(lambda: stream.read(1024 * 1024), b''):
                    h.update(block)
            return h.hexdigest()
        except OSError as error:
            # DrvFs has returned ENOMEM mid-read under concurrent lab load. Restart the hash from byte zero.
            if delay is None or error.errno != errno.ENOMEM:
                raise
            time.sleep(delay)


# What the OpenStrand player build's Setup writes into the real game folder (launcher/install.cpp: the proxy avrt.dll and
# its receipt, top level only), and settings.cfg, the graphics settings the game writes beside itself as soon as it is played without
# the mod. The real install is allowed to carry exactly these; any other new or changed file still counts.
OPENSTRAND_GAME_FILES = frozenset({'avrt.dll', 'avrt.dll.coop-receipt.json', 'settings.cfg'})


def inventory(root, hash_names=None, stats=None, pool=None, ignore=None):
    """Reject links and special files; never silently omit unreadable subtrees.

    hash_names limits hashing to those relative paths (the other files get size only and
    sha256 None). The 80 GB install must not be fully hashed over the Windows filesystem.
    stats, when a dict, receives the lstat result of every file by relative path (a regular file's lstat is its
    stat), so a caller need not stat each file again: over the WSL drive mount every stat costs about 2 ms.
    pool (a ThreadPoolExecutor) makes those directory-entry stats run in parallel; the result is the same.
    ignore: top-level file names (compared case-insensitively) left out of the result, as if not there
    (OPENSTRAND_GAME_FILES for the real game install). Nothing else is ever skipped.
    """
    ignored = {n.casefold() for n in (ignore or ())}
    root = Path(root)
    for part in (root, *root.parents):
        if part.is_symlink():
            raise ValueError('symlink source: ' + str(part))
    if not root.exists():
        return {'exists': False, 'directories': [], 'files': []}
    if not root.is_dir():
        raise ValueError('root is not a directory: ' + str(root))
    dirs, files = ['.'], []
    def visit(directory):
        with os.scandir(directory) as entries:
            entries = sorted(entries, key=lambda x: x.name)
            if pool is not None and len(entries) > 4:
                firsts = list(pool.map(lambda x: x.stat(follow_symlinks=False), entries))
            else:
                firsts = [x.stat(follow_symlinks=False) for x in entries]
            for entry, first in zip(entries, firsts):
                p = Path(entry.path)
                mode = first.st_mode
                rel = p.relative_to(root).as_posix()
                if ignored and '/' not in rel and rel.casefold() in ignored and stat.S_ISREG(mode):
                    continue
                if stat.S_ISDIR(mode):
                    dirs.append(rel)
                    visit(p)
                elif stat.S_ISREG(mode):
                    if hash_names is None or rel in hash_names:
                        before = p.stat()
                        sha = digest(p)
                        after = p.stat()
                        if (before.st_size, before.st_mtime_ns, before.st_ino) != (
                                after.st_size, after.st_mtime_ns, after.st_ino):
                            raise ValueError('source changed during hash: ' + str(p))
                    else:   # nothing is read, so there is no read to race: the directory scan's own lstat is the stat
                        sha, after = None, first
                    if stats is not None:
                        stats[rel] = after
                    files.append({'path': rel, 'size': after.st_size, 'sha256': sha})
                else:
                    raise ValueError('link or special source: ' + str(p))
    visit(root)
    return {'exists': True, 'directories': sorted(dirs),
            'files': sorted(files, key=lambda x: x['path'])}


def parser(description):
    p = argparse.ArgumentParser(description=description)
    p.add_argument('--profile', type=Path, default=DEFAULT_PROFILE)
    return p


def run(main):
    try:
        report = main()
        print(json.dumps(report, indent=2, sort_keys=True))
        raise SystemExit(0 if report.get('ok', False) else 1)
    except (OSError, ValueError, KeyError, TypeError) as error:
        print(json.dumps({'ok': False, 'status': 'error', 'error': str(error)}))
        raise SystemExit(1)
