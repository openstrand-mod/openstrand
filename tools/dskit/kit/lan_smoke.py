#!/usr/bin/env python3
"""Two real copies talking over this PC's LAN address instead of loopback. Usage: lan_smoke.py TAG
The nearest thing to a two-PC session one PC can run: each copy's `peer` is the PC's own non-loopback IPv4 address, and
each copy's private network policy file lists that address as its partner (enforce stays on). Then the ordinary
two-copy check runs (peer_free.py, own-body mode). Pass: peer_free passes, and each mod's log shows it bound and
addressed the LAN address, not 127.0.0.1. The policy files and configs are put back afterwards."""
import json, os, re, subprocess, sys, time
from pathlib import Path
import kitenv
N = kitenv.N; DS = kitenv.DS; TOOLS = Path(kitenv.TOOLS)
LAB = kitenv.LAB; EV = Path(N + '-live')
tag = sys.argv[1]; report = {'tag': tag}; t0 = time.time(); ok = True
def check(name, value):
    global ok
    report[name] = value; ok = ok and bool(value)
out = subprocess.run(['powershell.exe', '-NoProfile', '-Command',
                      "Get-NetIPAddress -AddressFamily IPv4 | Where-Object { $_.PrefixOrigin -in 'Dhcp','Manual' -and $_.IPAddress -notlike '127.*' -and $_.IPAddress -notlike '169.254.*' -and $_.InterfaceAlias -notlike 'vEthernet*' -and $_.InterfaceAlias -notlike 'Tailscale*' } | ForEach-Object { $_.IPAddress }"],
                     capture_output=True, text=True, errors='replace', timeout=60).stdout.split()
ip = next((a for a in out if re.fullmatch(r'\d+\.\d+\.\d+\.\d+', a)), None)
check('lan_address_found', bool(ip)); report['lan_address_class'] = ip.split('.')[0] + '.x.x.x' if ip else None   # the address itself stays out of reports
mods = [LAB / f's{s}/redirect-data/mod/mod.json' for s in (0, 1)]; originals = [m.read_text() for m in mods]
policies = [LAB / f's{s}/.ds-network-policy.json' for s in (0, 1)]; had = [p.read_text() if p.exists() else None for p in policies]
try:
    if not ip: raise SystemExit
    for s in (0, 1):
        c = json.loads(originals[s]); c['peer'] = ip
        tmp = mods[s].with_suffix('.tmp'); tmp.write_text(json.dumps(c)); tmp.replace(mods[s])
        if policies[s].exists(): policies[s].unlink()
        policies[s].write_text(json.dumps({'network_policy': 'enforce', 'peers': [ip]}))
    # The launch gate compares each copy's network probe with its policy: probe again with the partner address listed.
    probes = [subprocess.run(['python3', '-B', str(TOOLS / 'slot-probes.py'), str(s), f'{tag}-lan'], capture_output=True, text=True, timeout=600, cwd=str(TOOLS)) for s in (0, 1)]
    report['probe_tail'] = [(p.stdout + p.stderr).strip().splitlines()[-1][:120] if (p.stdout + p.stderr).strip() else '' for p in probes]
    check('probes_with_partner_address', all(p.returncode == 0 for p in probes))
    r = subprocess.run(['python3', '-B', str(TOOLS / 'peer_free.py'), tag], capture_output=True, text=True, timeout=1200,
                       env=dict(os.environ, PEER_MODE='own', DS_EXTRA_ENV='COOP_CRASH_RECORD=2'))
    try: inner = json.loads(r.stdout[r.stdout.index('{'):])
    except Exception: inner = {'pass': False, 'error': (r.stdout + r.stderr)[-300:]}
    report['peer_free'] = {k: v for k, v in inner.items() if k.startswith(('double_vs', 'visible_s', 'pass', 'error', 'in_world')) or v is False}
    check('two_copies_see_each_other', inner.get('pass') is True)
    for s in (0, 1):
        run = json.loads((EV / (f'run-{tag}.json' if s == 0 else f'run-{tag}-s1.json')).read_text())
        logs = sorted((LAB / f's{s}/redirect-data/mod').glob(f"mod-{run['pid']}-*.log"))
        text = logs[-1].read_text(errors='replace') if logs else ''
        net = re.search(r'^NET local (\S+?):\d+ peer (\S+?):\d+', text, re.M)
        report[f'net_line_s{s}'] = bool(net); check(f'bound_and_addressed_lan_s{s}', bool(net) and net.group(1) == ip and net.group(2) == ip)
        report[f'network_policy_s{s}'] = run.get('network_policy'); check(f'policy_enforced_s{s}', run.get('network_policy') == 'enforce' and run.get('network_peers') == [ip])
except SystemExit: pass
finally:
    for m, o in zip(mods, originals): tmp = m.with_suffix('.tmp'); tmp.write_text(o); tmp.replace(m)
    for p, h in zip(policies, had):
        if p.exists(): p.unlink()
        if h is not None: p.write_text(h)
    back = [subprocess.run(['python3', '-B', str(TOOLS / 'slot-probes.py'), str(s), f'{tag}-back'], capture_output=True, text=True, timeout=600, cwd=str(TOOLS)) for s in (0, 1)]
    check('probes_restored', all(p.returncode == 0 for p in back))
    for s in (0, 1):
        v = subprocess.run(['python3', '-B', 'prepare_instances.py', '--verify', str(LAB / f's{s}'), '--peer-instance', str(LAB / f's{1 - s}')], capture_output=True, cwd=DS)
        check(f'verify_after_restore_s{s}', v.returncode == 0)
report['pass'] = ok; report['seconds'] = round(time.time() - t0)
text = json.dumps(report, indent=1)
print(text.replace(ip, '<lan address>') if ip else text); sys.exit(0 if ok else 1)
