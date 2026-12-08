#!/usr/bin/env python3
"""Death Stranding live harness. One entry point:
  python3 tools/dskit/live/run.py <solo_smoke|peer_free|own_ab|keys|idle> --tag TAG
      [--mod DLL] [--proxy DLL] [--slots 0,1] [--watch-s N] [--env K=V ...] [--mode peer|own|own8|owna]
      [--partner EXE] [--replay FILE] [--steps FILE] [--allow-focus]
Settings come from dsconfig (DSKIT_CONFIG, DSKIT_SESSION). Output: <state>/runs/<session>-live/<tag>/ with verdict.json.
Stdout: that verdict as JSON. Exit 0 only when it passes (1 = ran and failed, 2 = refused before launching)."""
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))   # the gate modules (common, launch_instance, ...)
sys.path.insert(0, str(HERE))


def main(argv=None, host=None, services=None):
    import cli
    import liveenv
    import runner
    import scenarios
    table = scenarios.build()
    try:
        args = cli.parse(sys.argv[1:] if argv is None else argv, table)
        from common import load_profile
        profile = load_profile()
        env = liveenv.Env.load(args.tag, profile)
        if env.evidence.exists(): raise ValueError(f'run folder exists, pick a new --tag: {env.evidence}')
    except (ValueError, FileNotFoundError, SystemExit) as e:
        if isinstance(e, SystemExit) and e.code in (0, None): raise
        err = {'pass': False, 'error': str(e) if not isinstance(e, SystemExit) else 'bad arguments', 'refused_before_launch': True}
        print(json.dumps(err)); return 2
    if host is None:
        from host import Host
        host = Host()
    v = runner.execute(args, env, host, profile, table[args.scenario], services)
    print(v.dumps())
    return 0 if v.ok else 1


if __name__ == '__main__':
    sys.exit(main())
