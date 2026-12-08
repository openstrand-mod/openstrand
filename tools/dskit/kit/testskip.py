#!/usr/bin/env python3
"""testskip MOD_CHECKOUT: exit 0 (and print why) when every game-free suite of the checkout already has a full pass for its
exact current tree (tools/test_cache.py keys: file contents including uncommitted edits, tool versions), so prepush can skip
the suite. Exit 1 (printing why) in every other case: any dirty or different tree, no cache tool, FORCE set, an unreadable
plan. Sampled settings (MUTANT_*) are removed, so only full mutant sweeps count."""
import os, subprocess, sys
from pathlib import Path

def decide(plan_text, have_tool=True, force=False):
    """(skip?, reason) from the output of `test_cache.py plan`."""
    if not have_tool: return False, 'no tools/test_cache.py in this checkout'
    if force: return False, 'FORCE is set'
    lines = [l for l in plan_text.splitlines() if l.strip()]
    if not lines: return False, 'empty plan'
    runs = [l for l in lines if l.startswith('RUN')]
    if runs: return False, f'{len(runs)} suite(s) have no recorded pass for this tree: {runs[0][4:].strip()[:80]}'
    if not all(l.startswith('SKIP') for l in lines): return False, 'unreadable plan'
    return True, 'every suite already passed for this exact tree'

def main(argv):
    mod = Path(argv[0]); tool = mod / 'tools' / 'test_cache.py'
    env = {k: v for k, v in os.environ.items() if k not in ('MUTANT_SAMPLE', 'MUTANT_SEED', 'MUTANT_BASE')}
    text = ''
    if tool.is_file():
        r = subprocess.run([sys.executable, '-B', str(tool), 'plan'], cwd=mod, env=env, capture_output=True, text=True)
        text = r.stdout if r.returncode == 0 else ''
    skip, why = decide(text, tool.is_file(), bool(os.environ.get('FORCE')))
    print(why); return 0 if skip else 1

if __name__ == '__main__': sys.exit(main(sys.argv[1:]))
