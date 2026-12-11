#!/usr/bin/env python3
"""Guarded, suspended launch from a disposable slot; never start the real install.

steam_appid.txt MUST be a new private file containing 1850570. Without it, SteamAPI_RestartAppIfNecessary may relaunch
the REAL install through Steam and break isolation. Steam Cloud is no launch condition; this process cannot redirect
Steam's own userdata writes. A passed probe is necessary, not proof of game compatibility.

Before a launch the slot must have: verified sources (prepare_instances.py --verify, in both directions with its peers),
a deployed proxy (deploy_redirect.py), a passing redirect probe (run_probe.py) and a passing network probe
(run_net_probe.py) of THIS proxy under the slot's current policy. A refusal is a stop condition; never start ds.exe by
hand. The run file records the process identity (pid, creation time, image); stop_instance.py --run-file RUN.json stops
only that process and checks the identity again. Never kill by image name or terminate a peer's process.
"""
import json
from pathlib import Path
import dsconfig
from common import digest, load_profile, parser, run, safe_destination, write_json
from prepare_instances import verify_sources
from redirect_support import (Bridge, DEPLOY, load_state, proxy_name, variant_of, redirect_env,
                              verify_deployment, win, module_mode, network_policy)
from snapshot_saves import compare_now


def validate_probe_evidence(profile, instance, dep):
    """Require isolation and network evidence for the current proxy and policies."""
    proxy_hash = digest(instance/proxy_name(dep))
    proof = json.loads((instance/'.ds-probe.json').read_text())
    if not proof.get('ok') or proof.get('proxy_sha256') != proxy_hash:
        raise ValueError('matching successful probe required')
    if proof.get('instance') != str(instance.resolve()): raise ValueError('probe instance mismatch')
    # Probes from before reads/queries were redirected prove writes only; the game would see the real tree.
    if proof.get('query_redirect') is not True or 'decoy_read_error' not in (proof.get('report') or {}):
        raise ValueError('probe predates query redirection (decoy read, readback, enumeration); run a fresh probe')
    if proof.get('module_policy', 'strict') != module_mode(profile, instance):
        raise ValueError('probe policy differs from instance config')
    if module_mode(profile, instance) != 'strict' and proof.get('module_matrix') is not True:
        raise ValueError('non-strict policy requires six-case module probe')
    # The modded instance must stay off the game's online service (redirect/network_policy.h): a launch needs a
    # network probe of THIS proxy, in THIS slot, under the slot's current policy and peers (run_net_probe.py).
    net = network_policy(profile, instance)
    net_proof_file = instance/'.ds-net-probe.json'
    if not net_proof_file.exists(): raise ValueError('network probe proof required (run_net_probe.py)')
    net_proof = json.loads(net_proof_file.read_text())
    if not net_proof.get('ok') or net_proof.get('proxy_sha256') != proxy_hash:
        raise ValueError('matching successful network probe required')
    if net_proof.get('instance') != str(instance.resolve()): raise ValueError('network probe instance mismatch')
    if net_proof.get('network_policy') != net['mode'] or net_proof.get('peers') != net['peers']:
        raise ValueError('network probe policy differs from instance config')
    return net


def launch(profile, instance, peers, baseline, run_file, bridge=None):
    instance = safe_destination(instance, profile)
    if not instance.is_dir(): raise ValueError('instance missing')
    state = load_state(instance)
    if Path(state['destination']).resolve() != instance.resolve(): raise ValueError('instance state path mismatch')
    peer_states = [load_state(p) for p in peers]
    verify_sources(state, profile, peer_states)
    dep = state.get('redirect_deployment')
    if not dep: raise ValueError('proxy not deployed')
    verify_deployment(instance, dep)
    # Existing evidence must match current originals, rather than just exist.
    # The real saves are not protected (the copies' saves are redirected): a missing
    # baseline or a mismatch with it is a warning in the run record, not a refusal.
    warnings = []
    try:
        saves = compare_now(profile, json.loads(Path(baseline).read_text()))
        if not saves['ok']: warnings.append('save baseline mismatch before launch: '+json.dumps(saves['changes'][:20]))
    except (OSError, ValueError) as e:
        warnings.append('no usable real-save baseline before launch: '+str(e)[:200])
    net = validate_probe_evidence(profile, instance, dep)
    run_file = safe_destination(run_file, profile)
    pid_file = run_file.with_suffix('.pid')
    config_file = run_file.with_suffix('.start.json')
    for path in (run_file, pid_file, config_file):
        safe_destination(path, profile)
        if path.exists(): raise ValueError('run output exists')
    config = {'exe': win(instance/'ds.exe'), 'cwd': win(instance), 'env': redirect_env(profile, instance)}
    write_json(config_file, config, profile)
    bridge = bridge or Bridge()
    child, record = bridge.start(config_file)
    try:
        record.update({'session': dsconfig.SESSION,
                       'proxy_variant': variant_of(dep), 'network_policy': net['mode'], 'network_peers': net['peers'],
                       'instance': str(instance), 'baseline': str(Path(baseline).resolve()),
                       'peers': [str(Path(p).resolve()) for p in peers],
                       **({'warnings': warnings} if warnings else {})})
        write_json(run_file, record, profile)
        with pid_file.open('x') as f: f.write(str(record['pid'])+'\n')
        bridge.resume(child)
    except Exception:
        bridge.abort(child)
        # If ResumeThread succeeded but acknowledgement was lost, kill only this
        # process using the captured creation-time/image identity.
        cleanup = run_file.with_suffix('.cleanup.json')
        write_json(cleanup, record, profile)
        bridge.stop(cleanup)
        raise
    return {'ok': True, 'run_file': str(run_file), **record}


def main():
    p = parser(__doc__)
    p.add_argument('--instance', required=True, type=Path)
    p.add_argument('--peer-instance', action='append', type=Path, default=[])
    p.add_argument('--baseline', required=True, type=Path)
    p.add_argument('--run-file', required=True, type=Path)
    a = p.parse_args()
    return launch(load_profile(a.profile), a.instance, a.peer_instance, a.baseline,
                  a.run_file)


if __name__ == '__main__': run(main)
