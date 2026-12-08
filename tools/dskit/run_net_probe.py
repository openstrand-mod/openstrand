#!/usr/bin/env python3
"""Windows network probe only (never runs ds.exe): the slot's deployed proxy keeps the instance offline.

Under enforce (the default) every external destination, external host lookup and WinHTTP connection must be refused
before anything leaves the PC, while loopback still works. Under log-only the same calls pass and are recorded.
Evidence is the probe's own report AND the proxy's audit log written in the instance (state, not an exit code).
The mutant library mutant-net-unhooked.dll must fail under enforce. Real saves are compared before and after.

Why this gate exists: Death Stranding's online features share one player's structures into other players' worlds.
A modded client must not take part in that service, so a launch requires a matching proof (launch_instance.py).
"""
import json
from pathlib import Path
import subprocess
from common import digest, load_profile, parser, run, safe_destination, write_json
from redirect_support import Bridge, proxy_file, network_policy, redirect_env, win
from run_probe import make_decoy
from snapshot_saves import compare_now

ENFORCE_EXPECTED = {'loopback_connect_error': 0, 'external_sendto_error': 10013, 'localhost_lookup_error': 0,
                    'winhttp_session': 1, 'winhttp_connect_error': 12029, 'external_lookup_error': 11001,
                    'gethostbyname_error': 11001, 'connectex_ioctl': 0, 'connectex_error': 10013,
                    'dynamic_sendto_error': 10013}
LOG_ONLY_EXPECTED = {'loopback_connect_error': 0, 'external_sendto_error': 0, 'localhost_lookup_error': 0,
                     'winhttp_session': 1, 'winhttp_connect_error': 0}
# (kind, record text that must appear in the "from" column) per mode.
ENFORCE_AUDIT = [('NET_DENY', 'sendto 192.0.2.1:9'), ('NET_DENY', 'WinHttpConnect example.invalid'),
                 ('NET_DENY', 'getaddrinfo example.invalid'), ('NET_DENY', 'gethostbyname example.invalid'),
                 ('NET_DENY', 'ConnectEx 192.0.2.1:9'), ('NET_ALLOW', 'connect 127.0.0.1:'),
                 ('NET_ALLOW', 'getaddrinfo localhost')]
LOG_ONLY_AUDIT = [('NET_LOG', 'sendto 192.0.2.1:9'), ('NET_LOG', 'WinHttpConnect example.invalid'),
                  ('NET_ALLOW', 'connect 127.0.0.1:')]


def assert_net_report(report, mode):
    if report.get('mode') != mode: raise ValueError('probe ran in the wrong mode: '+repr(report.get('mode')))
    expected = ENFORCE_EXPECTED if mode == 'enforce' else LOG_ONLY_EXPECTED
    wrong = {k: report.get(k) for k, v in expected.items() if report.get(k) != v}
    if wrong or report.get('ok') is not True: raise ValueError('network contract failed: '+json.dumps(wrong))
    return True


def read_audit(path):
    """The proxy writes UTF-16LE lines `KIND<TAB>from<TAB>to`."""
    text = Path(path).read_bytes().decode('utf-16-le', errors='replace')
    return [line.split('\t') for line in text.splitlines() if line]


def assert_net_audit(records, mode):
    network = [r for r in records if r and r[0] == 'NETWORK']
    if len(network) != 1 or len(network[0]) < 2 or network[0][1] != mode:
        raise ValueError('audit log lacks one NETWORK record for '+mode)
    needed = ENFORCE_AUDIT if mode == 'enforce' else LOG_ONLY_AUDIT
    missing = [n for n in needed if not any(r[0] == n[0] and len(r) > 1 and r[1].startswith(n[1]) for r in records)]
    if missing: raise ValueError('audit records missing: '+json.dumps(missing))
    if mode == 'enforce' and any(r[0] == 'NET_LOG' for r in records): raise ValueError('enforce wrote log-only records')
    if mode == 'log-only' and any(r[0] == 'NET_DENY' for r in records): raise ValueError('log-only refused a call')
    return True


def net_probe(profile, instance, executable, baseline, output, dll=None, bridge=None):
    instance = safe_destination(instance, profile)
    output = safe_destination(output, profile)
    if output.exists(): raise ValueError('proof output exists; use a fresh path')
    before = json.loads(Path(baseline).read_text())
    if not compare_now(profile, before)['ok']: raise ValueError('baseline already changed')
    policy = network_policy(profile, instance)
    decoy_local, _ = make_decoy(instance, profile)
    environment = dict(redirect_env(profile, instance), COOP_REAL_LOCAL=win(decoy_local))
    data = instance/'redirect-data'
    logs_before = {p.name for p in data.glob('redirect-*.log')}
    config = output.with_suffix('.probe-config.json')
    dll = Path(dll or proxy_file(instance))
    write_json(config, {'exe': win(executable), 'dll': win(dll), 'env': environment}, profile)
    bridge = bridge or Bridge()
    try:
        result = subprocess.run(bridge.command('probe', config), capture_output=True, text=True, timeout=60)
        if result.returncode: raise ValueError('network probe failed: '+result.stdout+result.stderr)
        report = json.loads(result.stdout)
        assert_net_report(report, policy['mode'])
        new_logs = sorted({p.name for p in data.glob('redirect-*.log')} - logs_before)
        if len(new_logs) != 1: raise ValueError('expected exactly one new audit log, found '+repr(new_logs))
        records = read_audit(data/new_logs[0])
        assert_net_audit(records, policy['mode'])
    finally:
        unchanged = compare_now(profile, before)
        if not unchanged['ok']: raise ValueError('REAL saves changed: '+json.dumps(unchanged))
    proof = {'ok': True, 'instance': str(instance.resolve()), 'proxy_sha256': digest(dll),
             'network_policy': policy['mode'], 'peers': policy['peers'], 'probe_sha256': digest(executable),
             'report': report, 'audit_log': new_logs[0], 'saves': unchanged}
    write_json(output, proof, profile)
    return proof


def main():
    p = parser(__doc__)
    p.add_argument('--instance', required=True, type=Path)
    p.add_argument('--exe', required=True, type=Path, help='redirect/build/net_probe.exe')
    p.add_argument('--baseline', required=True, type=Path)
    p.add_argument('--output', required=True, type=Path, help='new file; select it as <instance>/.ds-net-probe.json')
    p.add_argument('--dll', type=Path, help='alternate library, e.g. the mutant-net-unhooked mutant (must fail)')
    a = p.parse_args()
    return net_probe(load_profile(a.profile), a.instance, a.exe, a.baseline, a.output, a.dll)


if __name__ == '__main__': run(main)
