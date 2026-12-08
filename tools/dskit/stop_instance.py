#!/usr/bin/env python3
"""Kill only a registered PID with matching creation time, image and session.

Report any change to the original saves (a warning) and recheck peer source metadata after exit. No process-name kill.
"""
import json
from pathlib import Path
import dsconfig
from common import load_profile, parser, run, safe_destination
from redirect_support import Bridge, load_state
from prepare_instances import verify_sources
from snapshot_saves import compare_now


def stop(profile, run_file, bridge=None):
    run_file = safe_destination(run_file, profile)
    r = json.loads(run_file.read_text())
    if r.get('session') != dsconfig.SESSION: raise ValueError('PID belongs to another session (DSKIT_SESSION)')
    # A process that already exited is stopped too ('already exited'): the checks below still run.
    stopped = ((bridge or Bridge()).stop(run_file) or {}).get('stopped', 'terminated')
    verify_sources(load_state(r['instance']), profile, [load_state(p) for p in r['peers']])
    # A change to the real saves (or no baseline to compare with) is reported (saves_changed, warnings), no longer a failed
    # stop.
    try:
        report = compare_now(profile, json.loads(Path(r['baseline']).read_text()))
        warnings = [] if report['ok'] else ['real saves changed during the run: '+json.dumps(report['changes'][:20])]
    except (OSError, ValueError) as e:
        report = {'ok': False, 'changes': [], 'error': str(e)[:200]}
        warnings = ['real saves not compared (no usable baseline): '+str(e)[:200]]
    return {'ok': True, 'pid': r['pid'], 'stopped': stopped, 'saves': report, 'saves_changed': not report['ok'],
            **({'warnings': warnings} if warnings else {})}


def main():
    p = parser(__doc__); p.add_argument('--run-file', type=Path, required=True)
    a = p.parse_args(); return stop(load_profile(a.profile), a.run_file)


if __name__ == '__main__': run(main)
