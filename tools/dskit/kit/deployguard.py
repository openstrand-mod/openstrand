#!/usr/bin/env python3
"""dskit's deploy guard: a probe that launches a copy runs the mod checkout's build, never a stale one by accident.

Usage (dskit's probe() calls it after the build, under the live lock):
  deployguard.py SLOTS_ROOT CHECKOUT NAME TAG [--slot N] [--warm]
Compares the copy's deployed binaries (SLOTS_ROOT/sN/redirect-data/mod/mod.dll and sN/d3dcompiler_47.dll, the hashes
`dskit status` prints as `slot sN mod .. proxy ..`) with the checkout's built ones (`built mod .. proxy ..`). When they
differ, DSKIT_PROBE_DEPLOY says what happens:
  deploy (default)  `dskit deploy TAG-NAME` first (no build: dskit built already), one line saying so; checked again after
  refuse            exit 2 with the exact command to run (`DS_MOD=CHECKOUT dskit deploy TAG`)
  asis              the probe runs what is deployed; the line says so and the report records it
A checkout with uncommitted changes (git status --short) is flagged in one line: the run tests a build that is no commit.
--warm (a probe on a kept game): nothing is deployed or refused (deploy refuses while ds.exe runs); a difference is one
warning line (the game runs what was deployed at its launch; `dskit reload` swaps the feature module only).
Prints the record (one JSON line) on stdout for the probe's report (DSKIT_PROBE_BUILD); every message goes to stderr.
Exit 0 run the probe, 2 refused (nothing was changed), 1 the deploy failed."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys

KIT = Path(__file__).resolve().parent
MODES = ('deploy', 'refuse', 'asis')


def sha16(path):
    """The first 16 hex digits of the file's sha256 (as dskit's sha()), None when it is missing."""
    try:
        h = hashlib.sha256()
        with open(path, 'rb') as f:
            for block in iter(lambda: f.read(1 << 20), b''):
                h.update(block)
        return h.hexdigest()[:16]
    except OSError:
        return None


def deployed(slots_root, slot):
    s = Path(slots_root) / f's{slot}'
    return dict(mod=sha16(s / 'redirect-data' / 'mod' / 'mod.dll'), proxy=sha16(s / 'd3dcompiler_47.dll'))


def built(checkout):
    w = Path(checkout)
    return dict(mod=sha16(w / 'mod' / 'build' / 'mod.dll'), proxy=sha16(w / 'redirect' / 'build' / 'd3dcompiler_47.dll'))


def git_state(checkout, run=subprocess.run):
    """(commit, changed lines of `git status --short`); (None, None) when the checkout is no git checkout."""
    try:
        head = run(['git', '-C', str(checkout), 'rev-parse', '--short', 'HEAD'], capture_output=True, text=True, timeout=30)
        if head.returncode:
            return None, None
        st = run(['git', '-C', str(checkout), 'status', '--short'], capture_output=True, text=True, timeout=60)
        return head.stdout.strip() or None, (len(st.stdout.splitlines()) if st.returncode == 0 else None)
    except (OSError, subprocess.SubprocessError):
        return None, None


def differs(a, b):
    """The binaries whose hashes differ (a missing one always differs)."""
    return [k for k in ('mod', 'proxy') if a.get(k) is None or a.get(k) != b.get(k)]


def short(h):
    return h or 'missing'


def dskit_deploy(tag, checkout):
    """dskit deploy TAG under the live lock this probe already holds, with the binaries dskit just built."""
    env = dict(os.environ, DSKIT_LOCKED='1', DSKIT_NO_BUILD='1', DS_MOD=str(checkout))
    r = subprocess.run([str(KIT / 'dskit'), 'deploy', tag], capture_output=True, text=True, env=env, timeout=1800)
    return r.returncode, (r.stdout + r.stderr).strip()


def guard(slots_root, checkout, name, tag, slot=0, warm=False, mode=None, deploy=dskit_deploy, say=None, git=None):
    """(exit code, record). deploy(tag, checkout) -> (code, output) is called only when the copy is stale and mode is deploy."""
    say = say or (lambda line: print(line, file=sys.stderr, flush=True))
    mode = (mode if mode is not None else os.environ.get('DSKIT_PROBE_DEPLOY', '')).strip() or 'deploy'
    rec = dict(slot=f's{slot}', checkout=str(checkout), mode='warm' if warm else mode)
    if mode not in MODES and not warm:
        say(f'dskit: probe {name}: DSKIT_PROBE_DEPLOY={mode!r} (one of {", ".join(MODES)})'); return 2, rec
    commit, changed = (git or git_state)(checkout)
    rec.update(commit=commit, changed=changed)
    if changed:
        say(f'dskit: probe {name}: DS_MOD has {changed} uncommitted change(s) ({checkout} at {commit}): '
            f'this run tests a build that is no commit')
    have, want = deployed(slots_root, slot), built(checkout)
    rec.update(deployed=have, built=want)
    if want['mod'] is None or want['proxy'] is None:
        if warm:
            rec['action'] = 'warm-unknown'; return 0, rec
        say(f'dskit: probe {name}: {checkout} has no built mod.dll or proxy: dskit build first'); return 2, rec
    bad = differs(have, want)
    if not bad:
        rec['action'] = 'warm-same' if warm else 'same'; return 0, rec
    what = ', '.join(f"{k} {short(have[k])} (built {short(want[k])})" for k in bad)
    if warm:
        rec['action'] = 'warm-differs'
        say(f'dskit: probe {name}: WARNING the warm game runs s{slot} {what}: it runs what was deployed at its launch '
            f'(dskit reload swaps the feature module only; a new mod.dll needs dskit warm down, then a new launch)')
        return 0, rec
    if mode == 'asis':
        rec['action'] = 'asis'
        say(f'dskit: probe {name}: DSKIT_PROBE_DEPLOY=asis: running what s{slot} has deployed, {what}, not the checkout\'s build')
        return 0, rec
    if mode == 'refuse':
        rec['action'] = 'refused'
        say(f'dskit: probe {name}: refused: s{slot} runs {what}, not {checkout}\'s build. Run first: '
            f'DS_MOD={checkout} dskit deploy {tag}-deploy   (or DSKIT_PROBE_DEPLOY=asis to run what is deployed)')
        return 2, rec
    dtag = f'{tag}-{name}-guard'
    say(f'dskit: probe {name}: s{slot} runs {what}: deploying the checkout\'s build first (dskit deploy {dtag})')
    code, out = deploy(dtag, checkout)
    rec.update(action='deployed', deploy_tag=dtag, deploy_exit=code, deploy_line=(out.splitlines() or [''])[-1][:300])
    if code:
        say(f'dskit: probe {name}: the deploy failed (exit {code}): {out[-600:]}'); return 1, rec
    after = deployed(slots_root, slot); rec['deployed_after'] = after
    if differs(after, want):
        say(f'dskit: probe {name}: s{slot} still differs from the build after the deploy ({after}): refused'); return 1, rec
    say(f'dskit: probe {name}: {rec["deploy_line"]}')
    return 0, rec


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    warm = '--warm' in argv; argv = [a for a in argv if a != '--warm']
    slot = 0
    if '--slot' in argv:
        i = argv.index('--slot'); slot = int(argv[i + 1]); del argv[i:i + 2]
    if len(argv) != 4:
        print(__doc__.splitlines()[3], file=sys.stderr); return 2
    code, rec = guard(argv[0], argv[1], argv[2], argv[3], slot=slot, warm=warm)
    print(json.dumps(rec, sort_keys=True))
    return code


if __name__ == '__main__':
    sys.exit(main())
