#!/usr/bin/env python3
"""Seed one instance's private save tree. The real save tree is only ever READ.

The proxy answers every read, existence check and directory listing under the real Kojima folder from the
instance copy (redirect/README.md), so an instance starts with NO saves and, without a seed, without even
the account folder the game expects to find (the game reports "data cannot be saved").

  --mode empty   create only the directory skeleton KojimaProductions/DeathStrandingDC/<account>/profile,
                 so the first run creates a fresh profile and its own autosave folders.
  --mode copy    copy the source tree (default: the real DeathStrandingDC folder; or --from an evidence
                 copy of it) into the instance. Never a link; every file is exclusively created; refused if the
                 destination holds anything but earlier probe leftovers; the source is hashed before and after
                 and any change fails the copy (the files this run created are removed again); the save-root
                 baseline comparison (snapshot_saves) must still pass afterwards.

Run it with the instance stopped, once per slot, before the probe. It never starts the game.
"""
import hashlib
import json
import os
from pathlib import Path
import re
from common import digest, inventory, load_profile, parser, paths, run, safe_destination, within, write_json
from redirect_support import load_state
from snapshot_saves import compare_now, snapshot

SEED_RECORD = '.ds-seed.json'
PROBE_LEFTOVER = '_coop_probe'


def account_id(profile, explicit=None):
    """The Steam account folder name. Explicit wins; else the single numeric folder under the real Kojima
    root (read-only listing); else the numeric prefix of the steam_cloud save root in profile.json."""
    if explicit is not None:
        if not re.fullmatch(r'[0-9]{3,20}', explicit): raise ValueError('account id must be digits')
        return explicit
    _, roots = paths(profile)
    found = None
    real = roots['kojima_dc']
    if real.is_dir():
        numeric = sorted(e.name for e in os.scandir(real) if e.is_dir(follow_symlinks=False) and e.name.isdigit())
        if len(numeric) > 1: raise ValueError('several account folders; pass --account: '+', '.join(numeric))
        found = numeric[0] if numeric else None
    declared = profile['save_roots'].get('steam_cloud', {}).get('relative', '').split('/')[0]
    declared = declared if declared.isdigit() else None
    if found and declared and found != declared: raise ValueError('account folders disagree: %s vs %s' % (found, declared))
    if not (found or declared): raise ValueError('no account id found; pass --account')
    return found or declared


def instance_root(instance, profile):
    return safe_destination(Path(instance)/'redirect-data'/'local'/'KojimaProductions'/'DeathStrandingDC', profile)


def leftovers_only(root):
    """An existing destination root is acceptable only when it holds nothing but earlier probe folders."""
    if not root.exists(): return True
    if root.is_symlink() or not root.is_dir(): return False
    return all(e.name.casefold() == PROBE_LEFTOVER and e.is_dir(follow_symlinks=False) for e in os.scandir(root))


def _copy_file(source, target):
    with Path(source).open('rb') as inp, Path(target).open('xb') as out:
        while True:
            block = inp.read(1024*1024)
            if not block: break
            out.write(block)
    stat = Path(source).stat()
    os.utime(target, ns=(stat.st_atime_ns, stat.st_mtime_ns))


def _verify_copy(source_inventory, root, source_root):
    for entry in source_inventory['files']:
        target = root/entry['path']
        if target.is_symlink() or not target.is_file(): raise ValueError('copy missing/link: '+entry['path'])
        stat = target.stat()
        if stat.st_nlink != 1: raise ValueError('copy shares data with another file (link): '+entry['path'])
        if stat.st_size != entry['size'] or digest(target) != entry['sha256']: raise ValueError('copy differs: '+entry['path'])
        if target.samefile(Path(source_root)/entry['path']): raise ValueError('copy is the source file: '+entry['path'])


def _remove(created):
    for path in reversed(created):
        try:
            path.rmdir() if path.is_dir() and not path.is_symlink() else path.unlink()
        except OSError:
            pass


def seed(profile, instance, mode, source=None, account=None):
    instance = safe_destination(instance, profile)
    if not instance.is_dir(): raise ValueError('instance missing')
    load_state(instance)  # only a prepared slot
    record_path = safe_destination(instance/SEED_RECORD, profile)
    if record_path.exists(): raise ValueError('instance already seeded')
    root = instance_root(instance, profile)
    if not leftovers_only(root): raise ValueError('destination exists: '+str(root))
    before = snapshot(profile)
    created = []; warnings = []
    try:
        for part in (root.parent.parent.parent, root.parent.parent, root.parent, root):
            if not part.exists():
                safe_destination(part, profile).mkdir(); created.append(part)
        if mode == 'empty':
            acct = account_id(profile, account)
            skeleton = safe_destination(root/acct, profile)
            if skeleton.exists(): raise ValueError('destination exists: '+str(skeleton))
            for part in (skeleton, skeleton/'profile'):
                part.mkdir(); created.append(part)
            detail = {'account': acct, 'directories': [acct, acct+'/profile']}
        elif mode == 'copy':
            _, roots = paths(profile)
            source = Path(source) if source else roots['kojima_dc']
            if not source.is_dir(): raise ValueError('source tree missing')
            if within(source, instance) or within(instance, source): raise ValueError('source overlaps the instance')
            inv = inventory(source)   # raises on links/special files and files that change while hashed
            for rel in inv['directories']:
                if rel == '.': continue
                target = safe_destination(root/rel, profile)
                target.mkdir(); created.append(target)
            for entry in inv['files']:
                target = safe_destination(root/entry['path'], profile)
                _copy_file(source/entry['path'], target); created.append(target)
            _verify_copy(inv, root, source)
            if inventory(source) != inv: raise ValueError('source changed during the copy')
            detail = {'source': str(Path(source).resolve()), 'files': len(inv['files']),
                      'bytes': sum(f['size'] for f in inv['files']),
                      'tree_sha256': hashlib.sha256(json.dumps(inv, sort_keys=True).encode()).hexdigest()}
        else:
            raise ValueError('mode must be empty or copy')
        after = compare_now(profile, before)
        # The real saves are not protected: a change is reported, never fatal.
        if not after['ok']: warnings.append('real saves changed while seeding: '+json.dumps(after['changes'][:20]))
        write_json(record_path, {'schema': 1, 'mode': mode, **detail}, profile)
    except BaseException:
        _remove(created)
        raise
    return {'ok': True, 'mode': mode, 'destination': str(root), **detail, **({'warnings': warnings} if warnings else {})}


def main():
    p = parser(__doc__)
    p.add_argument('--instance', required=True, type=Path)
    p.add_argument('--mode', required=True, choices=('empty', 'copy'))
    p.add_argument('--from', dest='source', type=Path, help='copy mode: an evidence copy instead of the real save folder')
    p.add_argument('--account', help='empty mode: the account folder name (default: discovered read-only)')
    a = p.parse_args()
    if a.source and a.mode != 'copy': raise ValueError('--from requires --mode copy')
    return seed(load_profile(a.profile), a.instance, a.mode, a.source, a.account)


if __name__ == '__main__': run(main)
