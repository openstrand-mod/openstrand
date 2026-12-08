#!/usr/bin/env python3
"""Plan disposable slots; create Linux fixture slots without running any executable.

A write through a hard link modifies the ORIGINAL. Never patch/chmod linked files:
replace the instance entry with a private copy first. verify_sources() detects
source metadata changes and unexpected link counts, including writes through
links. Ordinary writes change mtime (and size when resized). Metadata cannot detect
a same-size write with restored mtime. SHA-256 covers pinned and non-archive files;
large data/Movies archives use size, mtime_ns, device/inode and link count only.
It detects damage after the fact; it cannot prevent a game from doing it.
Speed (every stat on the WSL drive mount costs ~2 ms, so a verify was ~25 s): each file is stat'ed once (the source
by the inventory walk, every instance file by one lstat, shared across a verify_group of slots), identity compares
st_dev/st_ino of those stats (what os.path.samefile does), pinned files hash in parallel threads, and a linked
instance file is not hashed a second time (same inode = same bytes). No check was dropped.
The explicit allowlist ignores POSIX mode (NTFS through WSL reports 0777):
data/*.bin, Movies/movies.mpk, and reviewed pinned root DLLs only. Everything else
is private. Planned writes must never target linked paths; a later proxy DLL must
use deploy_redirect.py: unlink that instance DLL entry, then exclusively create
private proxy/original files; never write through the old link.
If the game writes a linked archive it modifies the real install. Check metadata
after provisioning AND every later run; Steam's "Verify integrity of game files"
repairs damage. This residual risk is accepted as the
only way to fit two instances, and must be re-evaluated if the check ever fires.
Runtime write behavior is UNPROVEN. Real-install creation is intentionally closed;
--dry-run emits commands for a separately authorized Windows verifier to review.
Run in a trusted, quiescent tree: concurrent renames/mount changes are unsupported.
"""
import json
import os
from pathlib import Path
import shutil
import dsconfig
import stat
from common import (OPENSTRAND_GAME_FILES, digest, inventory, load_profile, overlaps, parser, paths,
                    protected, run, safe_destination, write_json)
from identify_build import identify

STATE = '.ds-instance.json'


def metadata_archive(relative):
    p = Path(relative)
    return (len(p.parts) == 2 and
            ((p.parts[0] == 'data' and p.suffix == '.bin') or
             relative == 'Movies/movies.mpk'))


def source_inventory(source, profile):
    # Only allowlisted archives skip hashing; unknown files remain private and hashed.
    inv = inventory(source, hash_names=set(), ignore=OPENSTRAND_GAME_FILES)
    names = {f['path'] for f in inv['files']
             if f['path'] in profile['files'] or
             not metadata_archive(f['path'])}
    return inventory(source, hash_names=names, ignore=OPENSTRAND_GAME_FILES)


def classification(relative, mode, profile):
    # mode is deliberately ignored: NTFS through WSL exposes 0777 for all files.
    p = Path(relative)
    if metadata_archive(relative):
        return 'link'
    if len(p.parts) == 1 and p.suffix.lower() == '.dll' and relative in profile['files']:
        return 'link'
    return 'copy'


def assert_private_writes(state, write_paths):
    """Guard copy/state writes and future proxy deployment against linked aliases.

    New proxy names are allowed; callers must use exclusive creation, never replace
    an existing DLL. This validates the plan, not arbitrary future game writes.
    """
    linked = {f['path'].casefold() for f in state['files'] if f['action'] == 'link'}
    for relative in write_paths:
        p = Path(relative)
        if p.is_absolute() or '..' in p.parts or '\\' in relative:
            raise ValueError('write must be instance-relative: '+relative)
        if p.as_posix().casefold() in linked:
            raise ValueError('planned write targets linked path: '+relative)


def windows_path(path):
    parts = Path(path).absolute().parts
    if len(parts) >= 4 and parts[1] == 'mnt' and len(parts[2]) == 1:
        return parts[2].upper()+':\\'+'\\'.join(parts[3:])
    return None


def psquote(value):
    return "'"+value.replace("'", "''")+"'"


def windows_command(action, source, destination):
    src, dst = windows_path(source), windows_path(destination)
    if src is None or dst is None:
        return None  # Linux fixtures have no known Windows drive mapping.
    if action == 'mkdir':
        return 'New-Item -ItemType Directory -Path '+psquote(dst)
    if action == 'link':
        return ('New-Item -ItemType HardLink -Path '+psquote(dst)+' -Target '+psquote(src))
    return 'Copy-Item -LiteralPath '+psquote(src)+' -Destination '+psquote(dst)


def nearest_existing(path):
    while not path.exists():
        path = path.parent
    return path


def plan(profile, destination, reserve_bytes=64*1024*1024):
    install, _ = paths(profile)
    destination = safe_destination(destination, profile)
    if any(overlaps(destination, root) for root in protected(profile)):
        raise ValueError('destination overlaps protected root')
    if destination.exists():
        raise ValueError('destination already exists; use a new disposable slot')
    if reserve_bytes < 0:
        raise ValueError('negative space reserve')
    identity = identify(profile)
    if not identity['ok']:
        raise ValueError('source identity failed: '+json.dumps(identity))
    inv = source_inventory(install, profile)
    files = []
    for entry in inv['files']:
        if entry['path'] == STATE:
            raise ValueError('reserved instance-state name in source')
        source = install/entry['path']
        st = source.stat()
        action = classification(entry['path'], st.st_mode, profile)
        files.append({**entry, 'action': action, 'mtime_ns': st.st_mtime_ns,
                      'nlink': st.st_nlink, 'inode': st.st_ino, 'device': st.st_dev,
                      'mode': stat.S_IMODE(st.st_mode),
                      'windows_command': windows_command(action, source, destination/entry['path'])})
    write_paths = [f['path'] for f in files if f['action'] == 'copy'] + [STATE]
    assert_private_writes({'files': files}, write_paths)
    parent = nearest_existing(destination.parent)
    if any(f['action'] == 'link' and f['device'] != parent.stat().st_dev for f in files):
        raise ValueError('hard links require the same filesystem; no full-copy fallback')
    private_bytes = sum(f['size'] for f in files if f['action'] == 'copy')
    # Conservative allocation estimate: one 64 KiB unit per directory/file plus reserve.
    overhead = 65536*(len(files)+len(inv['directories'])+1)
    needed = private_bytes+reserve_bytes+overhead
    free = shutil.disk_usage(parent).free
    return {'ok': free >= needed, 'source': str(install), 'destination': str(destination),
            'files': files, 'directories': inv['directories'],
            'write_paths': write_paths,
            'unexpected_asset_files': [f['path'] for f in files
                                       if Path(f['path']).parts[0] in ('data', 'Movies')
                                       and f['action'] == 'copy'],
            'directory_commands': [windows_command('mkdir', install, destination/d)
                                   for d in inv['directories']],
            'private_count': sum(f['action'] == 'copy' for f in files),
            'linked_count': sum(f['action'] == 'link' for f in files),
            'private_bytes': private_bytes, 'linked_bytes': sum(f['size'] for f in files if f['action'] == 'link'),
            'reserve_bytes': reserve_bytes, 'overhead_bytes': overhead,
            'required_free_bytes': needed, 'available_bytes': free,
            'status': 'plan only; live hard-link/write behavior UNPROVEN',
            'windows_shell': 'PowerShell; null commands mean Linux fixture paths have no drive mapping'}


def renames_game_dll(peer_state):
    """True when this instance's d3dcompiler_47.dll is a private proxy (legacy layout), so the game's DLL is a
    renamed private copy and the instance holds no link to the source. The avrt layout keeps the link."""
    dep = peer_state.get('redirect_deployment')
    return bool(dep) and dep.get('variant', 'd3dcompiler_47') == 'd3dcompiler_47'


def _lstat(path, cache):
    """lstat once per verify (None when missing); a regular file's lstat is its stat."""
    key = str(path)
    if key not in cache:
        try:
            cache[key] = os.lstat(path)
        except OSError:
            cache[key] = None
    return cache[key]


def _same_file(a, b):
    """What os.path.samefile decides, from two stats already taken."""
    return a.st_dev == b.st_dev and a.st_ino == b.st_ino


def _pool(shared, name, workers):
    from concurrent.futures import ThreadPoolExecutor
    if name not in shared:
        shared[name] = ThreadPoolExecutor(workers)
    return shared[name]


def _close(shared):
    for name in ('hash_pool', 'stat_pool'):
        if name in shared:
            shared[name].shutdown(wait=True)


def _hash_start(paths, known, shared):
    """Start reading every path not in known now, in parallel threads (hashlib and file reads release the GIL and
    the drive mount is latency bound), so the hashing overlaps the directory walk and the stats. known maps a path
    to its future; a read error stays in the future and is raised only where the result is used."""
    pool = _pool(shared, 'hash_pool', 8)
    for path in dict.fromkeys(paths):
        if path not in known:
            known[path] = pool.submit(digest, path)   # digest looked up now: tests may patch it


def _sha(path, known):
    return known[path].result() if path in known else digest(path)


def verify_group(states, profile, source_only=False):
    """verify_sources for every state against all the others, sharing the source walk, the source hashes and the
    instance-file stats (one verify of the pair costs about what one single-slot verify did). Each state is still
    checked exactly as verify_sources(state, profile, the others) would check it."""
    shared = {}
    try:
        for i, state in enumerate(states):
            _verify(state, profile, states[:i]+states[i+1:], source_only, shared)
    finally:
        _close(shared)
    return {'ok': True, 'status': 'source metadata and selected hashes verified; archive content not hashed',
            'slots': [str(s['destination']) for s in states]}


def verify_sources(state, profile, peers=(), source_only=False):
    shared = {}
    try:
        return _verify(state, profile, peers, source_only, shared)
    finally:
        _close(shared)


def _verify(state, profile, peers, source_only, shared):
    # Every copy beside this one links the same source files (the expected link count is one per copy): siblings
    # that were not named are included, so the check holds with any number of copies.
    if not source_only:
        named = {str(Path(state['destination']).resolve()), *(str(Path(p['destination']).resolve()) for p in peers)}
        peers = list(peers)
        for d in sorted(Path(state['destination']).resolve().parent.glob('s[0-9]*')):
            if str(d.resolve()) not in named and (d/STATE).is_file():
                from redirect_support import load_state   # with the copy's deployment record, as the callers load theirs
                peers.append(load_state(d))
    assert_private_writes(state, state['write_paths'])
    source, destination = Path(state['source']), Path(state['destination'])
    expected_source, _ = paths(profile)
    if source.resolve() != expected_source.resolve():
        raise ValueError('state source differs from configured install')
    safe_destination(destination, profile)
    peer_paths = [str(Path(peer['destination']).resolve()).casefold() for peer in peers]
    if len(set(peer_paths)) != len(peer_paths) or str(destination.resolve()).casefold() in peer_paths:
        raise ValueError('duplicate peer instance')
    for peer in peers:
        if peer['source'] != state['source'] or peer['destination'] == state['destination']:
            raise ValueError('peer must be a distinct instance of the same source')
    if shared.get('source') != str(source):
        _close(shared)
        shared.clear()
        stats = {}
        shared.update(source=str(source), stats=stats, lstat={}, sha={})
        # Reading the pinned files starts first and runs beside the walk and the stats below.
        _hash_start([source/f['path'] for f in state['files'] if f['sha256'] is not None], shared['sha'], shared)
        shared['inv'] = inventory(source, hash_names=set(), stats=stats, pool=_pool(shared, 'stat_pool', 16),
                                   ignore=OPENSTRAND_GAME_FILES)
    inv, stats, lstats, shas = shared['inv'], shared['stats'], shared['lstat'], shared['sha']
    if inv['directories'] != state['directories'] or [f['path'] for f in inv['files']] != [f['path'] for f in state['files']]:
        raise ValueError('source inventory changed')
    # A WSL drive mount gets a new st_dev after a reboot (for example 69 -> 114 with every inode, size,
    # mtime and link count unchanged). Identity across a remount is the inode plus the link count, and the
    # destination checks below use samefile; the recorded device is accepted when it still equals the current
    # device of the instance folder, which hard links require anyway.
    device_now = destination.stat().st_dev if destination.exists() else None
    for entry in state['files']:
        if entry['sha256'] is None and (entry['path'] in profile['files'] or
                                        not metadata_archive(entry['path'])):
            raise ValueError('missing required hash: '+entry['path'])
    if not source_only:
        for peer in peers:   # a property of the folder, not of a file: once, not per file
            safe_destination(Path(peer['destination']), profile)
    if not source_only:   # every pinned private copy is read in parallel too, and every instance file stat'ed at once
        _hash_start([destination/f['path'] for f in state['files']
                     if f['sha256'] is not None and f['action'] != 'link'], shas, shared)
        wanted = [d/f['path'] for d in (destination, *(Path(p['destination']) for p in peers)) for f in state['files']]
        list(_pool(shared, 'stat_pool', 16).map(lambda path: _lstat(path, lstats), wanted))
    for entry in state['files']:
        src, dst = source/entry['path'], destination/entry['path']
        st = stats[entry['path']]   # the inventory walk's stat of the source file, one per file per verify
        records = [entry]
        destinations = [destination]
        for peer in peers:
            other = next((f for f in peer['files'] if f['path'] == entry['path']), None)
            if other is None or any(other[k] != entry[k] for k in ('sha256', 'mtime_ns', 'inode', 'device', 'mode', 'size', 'action')):
                raise ValueError('peer source evidence mismatch')
            records.append(other)
            destinations.append(Path(peer['destination']))
        expected_links = (entry['nlink'] if source_only else
                          min(f['nlink'] for f in records) + sum(
                              f['action'] == 'link' and not (
                                  entry['path'] == 'd3dcompiler_47.dll' and renames_game_dll(peer_state))
                              for f, peer_state in zip(records, [state, *peers])))
        if entry['sha256'] is not None and _sha(src, shas) != entry['sha256']:
            raise ValueError('source changed: '+entry['path'])
        if (st.st_size != entry['size'] or
                st.st_mtime_ns != entry['mtime_ns'] or st.st_nlink != expected_links or
                st.st_ino != entry['inode'] or (st.st_dev != entry['device'] and st.st_dev != device_now) or
                stat.S_IMODE(st.st_mode) != entry['mode']):
            raise ValueError('source changed: '+entry['path'])
        if source_only:
            continue
        if entry['path'] == 'd3dcompiler_47.dll' and any(peer_state.get('redirect_deployment') for peer_state in [state, *peers]):
            from redirect_support import verify_deployment
            for folder, peer_state in zip(destinations, [state, *peers]):
                dep = peer_state.get('redirect_deployment')
                if dep:
                    verify_deployment(folder, dep)   # also refuses an unknown variant and a second proxy
                    if dep['original_sha256'] != entry['sha256']:
                        raise ValueError('renamed original differs from pin')
                    if not renames_game_dll(peer_state) and not os.path.samefile(src, folder/entry['path']):
                        raise ValueError('avrt layout: game DLL is not the linked source file')
                elif not (folder/entry['path']).is_file() or not os.path.samefile(src, folder/entry['path']):
                    raise ValueError('undeployed peer DLL identity mismatch')
            continue
        dst_stat = _lstat(dst, lstats)
        if dst_stat is None or stat.S_ISLNK(dst_stat.st_mode) or not stat.S_ISREG(dst_stat.st_mode):
            raise ValueError('missing or symlink instance file: '+entry['path'])
        if dst_stat.st_size != entry['size'] or dst_stat.st_mtime_ns != entry['mtime_ns']:
            raise ValueError('instance file changed: '+entry['path'])
        linked = _same_file(st, dst_stat)
        if linked != (entry['action'] == 'link'):
            raise ValueError('incorrect file identity: '+entry['path'])
        if linked and classification(entry['path'], st.st_mode, profile) != 'link':
            raise ValueError('non-allowlisted/private file linked: '+entry['path'])
        for peer_destination in destinations[1:]:
            peer_stat = _lstat(peer_destination/entry['path'], lstats)
            if (peer_stat is None or stat.S_ISLNK(peer_stat.st_mode) or not stat.S_ISREG(peer_stat.st_mode) or
                    _same_file(st, peer_stat) != linked):
                raise ValueError('peer file identity mismatch')
            if not linked and _same_file(dst_stat, peer_stat):
                raise ValueError('private files shared between instances')
        # A linked instance file is the source file (same device and inode, checked just above), whose hash was
        # compared with the pin; only a private copy has bytes of its own to hash.
        if entry['sha256'] is not None and not linked and _sha(dst, shas) != entry['sha256']:
            raise ValueError('instance file changed: '+entry['path'])
    return {'ok': True, 'status': 'source metadata and selected hashes verified; archive content not hashed'}


def create(profile, state):
    source, destination = Path(state['source']), Path(state['destination'])
    # Never permit configurable fixture roots to authorize writes to the real install.
    if any(overlaps(source, root) for root in protected(load_profile())):
        raise ValueError('real-install creation closed: live gate UNPROVEN; use --dry-run')
    assert_private_writes(state, state['write_paths'])
    # Replan to reject stale plans, capacity changes, or a mutated link policy.
    fresh = plan(profile, destination, state['reserve_bytes'])
    if fresh['source'] != state['source'] or fresh['files'] != state['files'] or fresh['directories'] != state['directories']:
        raise ValueError('source or plan changed before creation')
    if not fresh['ok']:
        raise ValueError('insufficient free space')
    safe_destination(destination, profile).mkdir(parents=True, exist_ok=False)
    for directory in state['directories']:
        if directory != '.':
            safe_destination(destination/directory, profile).mkdir()
    for entry in state['files']:
        dst = safe_destination(destination/entry['path'], profile)
        if entry['action'] == 'link':
            os.link(source/entry['path'], dst)
        else:
            # Destination is new; copy2 retains timestamps and never changes source mode.
            with dst.open('xb') as target, (source/entry['path']).open('rb') as origin:
                shutil.copyfileobj(origin, target)
            shutil.copystat(source/entry['path'], dst)
    verify_sources(state, profile)
    write_json(destination/STATE, state, profile)
    return {'ok': True, 'destination': str(destination), 'status': 'fixture created and source verified; live gate UNPROVEN'}


def main():
    p = parser(__doc__)
    p.add_argument('--slot', type=int)
    p.add_argument('--copies', type=Path, help='the folder that holds the slots s0, s1 (default: the copies folder of dsconfig)')
    p.add_argument('--dry-run', action='store_true')
    p.add_argument('--verify', type=Path, help='verify an existing instance from its recorded state')
    p.add_argument('--verify-plan', type=Path, help='verify saved dry-run JSON after Windows provisioning')
    p.add_argument('--source-only', action='store_true', help='check original baseline before provisioning or after rollback')
    p.add_argument('--verify-group', type=Path, action='append', default=[], metavar='INSTANCE',
                   help='verify these recorded instances together (each against all the others), sharing the source scan')
    p.add_argument('--peer-plan', type=Path, action='append', default=[])
    p.add_argument('--peer-instance', type=Path, action='append', default=[],
                   help='other recorded instances whose expected links are included in verification')
    p.add_argument('--reserve-bytes', type=int, default=64*1024*1024)
    args = p.parse_args()
    profile = load_profile(args.profile)
    if args.source_only and not args.verify_plan:
        raise ValueError('--source-only requires --verify-plan')
    if args.verify_plan:
        return verify_sources(json.loads(args.verify_plan.read_text()), profile,
                              [json.loads(peer.read_text()) for peer in args.peer_plan],
                              source_only=args.source_only)
    if args.verify_group:
        from redirect_support import load_state
        if len(args.verify_group) < 2:
            raise ValueError('--verify-group needs at least two instances')
        return verify_group([load_state(i) for i in args.verify_group], profile)
    if args.verify:
        from redirect_support import load_state
        return verify_sources(load_state(args.verify), profile,
                              [load_state(peer) for peer in args.peer_instance])
    if args.slot is None or not 0 <= args.slot <= 15:
        raise ValueError('--slot must be 0..15')
    destination = (args.copies or dsconfig.COPIES) / ('s'+str(args.slot))
    state = plan(profile, destination, args.reserve_bytes)
    if args.dry_run:
        return state
    return create(profile, state)


if __name__ == '__main__':
    run(main)
