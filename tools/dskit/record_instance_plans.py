#!/usr/bin/env python3
"""Adopt reviewed pre-provisioning plans after peer-aware read-only verification.

For slots created by PowerShell, which did not create .ds-instance.json. Never
regenerate a baseline from an already provisioned source's increased link count.
"""
import json
from pathlib import Path
from common import load_profile, parser, run, safe_destination, write_json
from prepare_instances import STATE, verify_sources


def record(profile, plan_files):
    states = [json.loads(Path(p).read_text()) for p in plan_files]
    if not states: raise ValueError('at least one saved plan required')
    for i, state in enumerate(states):
        dest = safe_destination(Path(state['destination'])/STATE, profile)
        if dest.exists(): raise ValueError('instance state already exists')
        verify_sources(state, profile, states[:i]+states[i+1:])
    for state in states: write_json(Path(state['destination'])/STATE, state, profile)
    return {'ok': True, 'instances': [s['destination'] for s in states]}


def main():
    p = parser(__doc__);p.add_argument('--plan', action='append', type=Path, required=True)
    a=p.parse_args();return record(load_profile(a.profile),a.plan)


if __name__ == '__main__': run(main)
