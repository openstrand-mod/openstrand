"""Argument and path handling for run.py (game-free, unit-tested)."""
import argparse
import os
import re
from pathlib import Path

PROTECTED_ENV_PREFIXES = ('COOP_REDIRECT_', 'COOP_REAL_', 'COOP_NETWORK_', 'COOP_MODULE_', 'COOP_ISOLATE_')
MODES = ('peer', 'own', 'own8', 'owna')


def parse_env(items):
    out = {}
    for item in items or []:
        if '=' not in item: raise ValueError(f'--env wants K=V, got {item!r}')
        k, v = item.split('=', 1)
        if not re.fullmatch(r'[A-Z][A-Z0-9_]*', k): raise ValueError(f'bad --env name {k!r}')
        if k.startswith(PROTECTED_ENV_PREFIXES): raise ValueError(f'--env {k}: set by the isolation layer, not overridable')
        out[k] = v
    return out


def parse_slots(text):
    try: slots = [int(x) for x in text.split(',') if x.strip() != '']
    except ValueError: raise ValueError(f'--slots wants numbers like 0,1, got {text!r}')
    if not slots or len(set(slots)) != len(slots) or any(s not in (0, 1) for s in slots):
        raise ValueError('--slots must be distinct values from 0,1 (the two provisioned copies)')
    return slots


def parser(scenario_names):
    p = argparse.ArgumentParser(prog='run.py', description='Death Stranding live harness: one scenario, one JSON verdict (exit 0 only on pass).')
    p.add_argument('scenario', choices=sorted(scenario_names))
    p.add_argument('--tag', required=True, help='unique run name; output goes to <state>/runs/<session>-live/<tag>/')
    p.add_argument('--mod', type=Path, help='mod DLL to deploy into both stopped slots first (backups kept)')
    p.add_argument('--proxy', type=Path, help='proxy DLL to deploy first; its folder must hold the probe tools; probes are re-run')
    p.add_argument('--slots', help='comma list of slots to launch (default: the scenario default)')
    p.add_argument('--watch-s', type=float, dest='watch_s', help='watch time with detectors running (scenario default otherwise)')
    p.add_argument('--env', nargs='+', action='extend', default=[], metavar='K=V', help='extra environment for the game launch (isolation variables refused)')
    p.add_argument('--mode', default='peer', choices=MODES, help='double mode for solo_smoke / peer_free / own_ab')
    p.add_argument('--partner', help='coop-partner.exe, built from mod/ (default: $PARTNER_EXE)')
    p.add_argument('--replay', type=Path, help='own_ab: the walk the partner replays')
    p.add_argument('--steps', type=Path, help='keys: step file, one keys.py invocation per line')
    p.add_argument('--settle-s', type=float, default=0, dest='settle_s', help='save settle wait after stop (default 0: the real saves only warn)')
    p.add_argument('--allow-focus', action='store_true', dest='allow_focus', help='permit keys.py `focus` (raises the copy window; unattended)')
    return p


def parse(argv, scenarios):
    a = parser(scenarios).parse_args(argv)
    sc = scenarios[a.scenario]
    a.env_map = parse_env(a.env)
    a.slots = parse_slots(a.slots) if a.slots else list(sc.slots)
    if any(s not in sc.allowed_slots for s in a.slots):
        raise ValueError(f'{a.scenario} supports slots {list(sc.allowed_slots)}')
    if a.watch_s is not None and not 0 <= a.watch_s <= 3600: raise ValueError('--watch-s must be 0..3600')
    if not 0 <= a.settle_s <= 3600: raise ValueError('--settle-s must be 0..3600')
    for name in ('mod', 'proxy', 'replay', 'steps'):
        v = getattr(a, name)
        if v is not None and not Path(v).is_file(): raise ValueError(f'--{name} {v}: not a file')
    if a.scenario == 'own_ab' and not a.replay: raise ValueError('own_ab needs --replay FILE')
    if a.scenario == 'keys' and not a.steps: raise ValueError('keys needs --steps FILE')
    if sc.needs_partner:
        exe = a.partner or os.environ.get('PARTNER_EXE')
        if not exe or not Path(exe).is_file(): raise ValueError(f'{a.scenario} needs the partner exe: --partner or $PARTNER_EXE')
    return a
