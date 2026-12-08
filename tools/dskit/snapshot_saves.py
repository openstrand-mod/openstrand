#!/usr/bin/env python3
"""Hash original save/config roots before, after, and after Steam has settled."""
import json
import math
from pathlib import Path
import time
from common import base, inventory, load_profile, parser, paths, run, write_json


def snapshot(profile):
    _, roots = paths(profile)
    # The whole Kojima folder catches unexpected users/settings. Steam's whole userdata folder
    # (every game, every account, constantly changing) is not hashed: only this app's cloud folder.
    roots.update({'kojima_root': base(profile, 'kojima_root')})
    return {'schema': 1, 'roots': {name: {'path': str(root.resolve()), **inventory(root)}
                                  for name, root in sorted(roots.items())}}


def compare(before, after):
    changes = []
    for name in sorted(set(before['roots']) | set(after['roots'])):
        a, b = before['roots'].get(name), after['roots'].get(name)
        if a is None or b is None:
            changes.append({'root': name, 'kind': 'root added/removed'})
            continue
        for key in ('path', 'exists'):
            if a[key] != b[key]:
                changes.append({'root': name, 'kind': key+' changed'})
        for kind in ('directories', 'files'):
            left = ({x['path']: x for x in a[kind]} if kind == 'files'
                    else {x: x for x in a[kind]})
            right = ({x['path']: x for x in b[kind]} if kind == 'files'
                     else {x: x for x in b[kind]})
            for path in sorted(set(left) | set(right)):
                change = ('added' if path not in left else 'removed' if path not in right
                          else 'changed' if left[path] != right[path] else None)
                if change:
                    changes.append({'root': name, 'path': path, 'kind': kind+' '+change})
    return changes


def compare_now(profile, baseline, settle_seconds=None):
    if settle_seconds is not None and (not math.isfinite(settle_seconds) or settle_seconds < 0 or settle_seconds > 3600):
        raise ValueError('settle-seconds must be between 0 and 3600')
    changes = compare(baseline, snapshot(profile))
    report = {'ok': not changes, 'changes': changes}
    if settle_seconds is not None:
        time.sleep(settle_seconds)
        settled = compare(baseline, snapshot(profile))
        report.update({'settled_changes': settled, 'settle_seconds': settle_seconds,
                       'ok': not changes and not settled})
    return report


def main():
    p = parser(__doc__)
    p.add_argument('--output', type=Path, help='new manifest file (never overwritten)')
    p.add_argument('--compare', type=Path, help='baseline manifest')
    p.add_argument('--settle-seconds', type=float)
    args = p.parse_args()
    profile = load_profile(args.profile)
    if args.compare:
        report = compare_now(profile, json.loads(args.compare.read_text()), args.settle_seconds)
    else:
        if args.settle_seconds is not None:
            raise ValueError('--settle-seconds requires --compare')
        report = {'ok': True, 'snapshot': snapshot(profile)}
    if args.output:
        write_json(args.output, report.get('snapshot', report), profile)
    return report


if __name__ == '__main__':
    run(main)
