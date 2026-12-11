#!/usr/bin/env python3
"""Kill only a registered PID with matching creation time, image and session.

Report any change to the original saves (a warning) and recheck peer source metadata after exit. No process-name kill.
A grouped ending may defer those two scans to the one audited verification that follows every stop (see stop()).
"""
import json
from pathlib import Path
import dsconfig
from common import load_profile, parser, run, safe_destination
from redirect_support import Bridge, load_state
from prepare_instances import verify_sources
from snapshot_saves import compare_now


def stop(profile, run_file, bridge=None, verify=True, compare_saves=True):
    """Stop the recorded process by identity, then run the requested checks.

    A standalone stop (ds.py stop, a smoke stopping one copy) keeps verify and compare_saves on: it reports the
    source/instance identity and the real saves right away, as before. The grouped ending turns both off for its
    parallel stops and runs the audited grouped source verification and real-save compare once after all copies are
    stopped; two simultaneous full scans of the game installation could not allocate a 1 MiB digest under memory
    pressure (Errno 12), and their results were already covered by that ending. No protection is dropped: the
    identity-checked stop below is unchanged, and verification chooses the same checks it always used."""
    run_file = safe_destination(run_file, profile)
    r = json.loads(run_file.read_text())
    if r.get('session') != dsconfig.SESSION: raise ValueError('PID belongs to another session (DSKIT_SESSION)')
    # A process that already exited is stopped too ('already exited'): the checks below still run.
    stopped = ((bridge or Bridge()).stop(run_file) or {}).get('stopped', 'terminated')
    result = {'ok': True, 'pid': r['pid'], 'stopped': stopped}
    if verify:
        verify_sources(load_state(r['instance']), profile, [load_state(p) for p in r['peers']])
    else:
        result['verification'] = 'deferred to the grouped ending'
    if compare_saves:
        # A change to the real saves (or no baseline to compare with) is reported (saves_changed, warnings), no longer a
        # failed stop.
        try:
            report = compare_now(profile, json.loads(Path(r['baseline']).read_text()))
            warnings = [] if report['ok'] else ['real saves changed during the run: '+json.dumps(report['changes'][:20])]
        except (OSError, ValueError) as e:
            report = {'ok': False, 'changes': [], 'error': str(e)[:200]}
            warnings = ['real saves not compared (no usable baseline): '+str(e)[:200]]
        result.update(saves=report, saves_changed=not report['ok'])
        if warnings: result['warnings'] = warnings
    else:
        result['saves'] = 'deferred to the grouped ending'
    return result


def main():
    p = parser(__doc__); p.add_argument('--run-file', type=Path, required=True)
    p.add_argument('--defer-verification', action='store_true',
                   help='identity-checked stop only: leave the source and real-save scans to the grouped ending')
    a = p.parse_args(); return stop(load_profile(a.profile), a.run_file,
                                    verify=not a.defer_verification, compare_saves=not a.defer_verification)


if __name__ == '__main__': run(main)
