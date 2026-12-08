#!/usr/bin/env python3
"""Validate declared per-client paths and original hashes; runtime redirection UNPROVEN.

No launch option/environment variable has been established for this build.
A later per-process path hook (including known-folder and file APIs), a verified
launch option, or an isolated per-instance Windows user profile must actually
redirect writes. A declaration here is not evidence that the game respects it.
"""
import json
from pathlib import Path
from common import (load_profile, overlaps, parser, paths, protected, run,
                    safe_destination, within)
from snapshot_saves import compare_now


def validate_destinations(instances, originals):
    """Pure comparison of canonical absolute path strings; no filesystem I/O.

Callers must resolve symlinks/junctions first. Casefold matches Windows semantics.
Reject overlapping directories, not merely identical strings.
"""
    def canonical(p):
        p = str(p).replace('\\', '/').rstrip('/').casefold()
        if not (p.startswith('/') or (len(p) > 2 and p[1:3] == ':/')):
            raise ValueError('paths must be canonical absolute paths')
        if any(part in ('.', '..') for part in p.split('/')):
            raise ValueError('paths must be normalized')
        return p
    def overlap(a, b):
        return a == b or a.startswith(b+'/') or b.startswith(a+'/')
    originals = [canonical(p) for p in originals]
    used = []
    if len(instances) < 2:
        raise ValueError('at least two clients required to prove distinct destinations')
    folders = [canonical(c['instance']) for c in instances]
    for index, instance in enumerate(instances):
        folder = folders[index]
        if any(overlap(folder, x) for x in originals+folders[:index]):
            raise ValueError('instance overlaps original or another instance')
        if not instance.get('save') or not instance.get('config'):
            raise ValueError('save and config destinations required')
        # Save/config may share a directory within ONE client; never across clients.
        destinations = [canonical(instance[key]) for key in ('save', 'config')]
        for dst in destinations:
            if any(overlap(dst, original) for original in originals):
                raise ValueError('destination overlaps original')
            if any(overlap(dst, other) for other in used):
                raise ValueError('shared destination between clients')
            if any(overlap(dst, other) for j, other in enumerate(folders) if j != index):
                raise ValueError('destination overlaps another instance')
        used.extend(destinations)
    return {'ok': True, 'status': 'declared paths distinct; runtime redirection UNPROVEN'}


def verify(profile, config, baseline, settle_seconds=None):
    instances = []
    for item in config['instances']:
        if not Path(item['instance']).is_dir():
            raise ValueError('instance directory missing')
        resolved = {}
        for key in ('instance', 'save', 'config'):
            p = Path(item[key])
            if not p.is_absolute():
                raise ValueError('absolute paths required')
            # File destinations and aliased paths are not valid writable roots.
            safe_destination(p, profile)
            if p.exists() and not p.is_dir():
                raise ValueError('write destination must be a directory')
            resolved[key] = str(p.resolve())
        if item.get('method') not in ('path-hook', 'launch-option', 'environment', 'user-profile'):
            raise ValueError('declare intended redirection method')
        instances.append(resolved)
    declaration = validate_destinations(instances, [str(p.resolve()) for p in protected(profile)])
    hashes = compare_now(profile, baseline, settle_seconds)
    return {'ok': declaration['ok'] and hashes['ok'], 'paths': declaration,
            'originals': hashes, 'live_redirection': 'UNPROVEN',
            'required_live_evidence': 'trace all file writes in both real clients; confirm redirected destinations and unchanged originals after exit and Steam settles'}


def main():
    p = parser(__doc__)
    p.add_argument('--config', type=Path, required=True)
    p.add_argument('--baseline', type=Path, required=True)
    p.add_argument('--settle-seconds', type=float)
    args = p.parse_args()
    return verify(load_profile(args.profile), json.loads(args.config.read_text()),
                  json.loads(args.baseline.read_text()), args.settle_seconds)


if __name__ == '__main__':
    run(main)
