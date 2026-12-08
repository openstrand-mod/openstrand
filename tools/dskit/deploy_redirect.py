#!/usr/bin/env python3
"""Plan or deploy the private static-import proxy. Never writes a linked DLL."""
from common import load_profile, parser, run
from pathlib import Path
from redirect_support import VARIANTS, deploy, deployment_plan, load_state, switch_variant, upgrade_proxy
from common import digest


def main():
    p = parser(__doc__)
    p.add_argument('--instance', type=Path, required=True)
    p.add_argument('--proxy', type=Path, required=True)
    p.add_argument('--peer-instance', type=Path, action='append', default=[])
    p.add_argument('--upgrade', action='store_true', help='stopped instance: replace an already private proxy and its hash record')
    p.add_argument('--variant', choices=sorted(VARIANTS), default='d3dcompiler_47',
                   help='proxy layout: d3dcompiler_47 (renames the game DLL) or avrt (release name, game DLL untouched)')
    p.add_argument('--switch', action='store_true',
                   help='stopped deployed instance: switch to --variant; --proxy is the target variant\'s proxy')
    p.add_argument('--apply', action='store_true')
    a = p.parse_args()
    if a.switch: return switch_variant(load_profile(a.profile), a.instance, a.proxy, a.variant, a.peer_instance, a.apply)
    if a.upgrade: return upgrade_proxy(load_profile(a.profile), a.instance, a.proxy, a.peer_instance, a.apply)
    if a.apply: return deploy(load_profile(a.profile), a.instance, a.proxy, a.peer_instance, a.variant)
    return {'ok': True, 'plan': deployment_plan(load_state(a.instance), digest(a.proxy), a.variant)}


if __name__ == '__main__': run(main)
