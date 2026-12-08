#!/usr/bin/env python3
"""Windows Firewall outbound block for the Death Stranding test copies (the network policy that keeps a modded copy off the publisher's online service). Never runs ds.exe.

  firewall_block.py check      run the fixture: net_probe.exe copied to <copies>\\fwtest\\ds.exe,
                               loaded with the proxy built WITHOUT network hooks (redirect/build/mutant-net-unhooked.dll) in log-only,
                               so only the firewall can refuse its TCP connect to 192.0.2.1 (TEST-NET-1). Prints the result.
  firewall_block.py control    the same fixture from fwtest-control (no rule): must NOT be blocked.
  firewall_block.py install    one UAC prompt: runs firewall_block.ps1 elevated (peers = union of the slots' configs).
  To remove the rules again (elevated PowerShell): Get-NetFirewallRule -DisplayName 'openstrand-dskit death-stranding *' | Remove-NetFirewallRule

<copies> is dsconfig.COPIES_WIN. Build the fixture programs first: `make -C redirect` in the checkout.

Expected: `check` refuses the external TCP connect with 10013 (WSAEACCES) while loopback still connects, and
`control` (same binary, unruled path) leaves it pending (10060 after 1 s). That pair shows the rule, not the hooks,
blocked it. UDP cannot tell: Windows drops a blocked datagram silently and sendto still reports success.
"""
import json
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import dsconfig  # noqa: E402

REDIRECT = HERE.parents[1]/'redirect'
COPIES_DIR = dsconfig.COPIES
WIN_LAB = dsconfig.COPIES_WIN
FIXTURE = COPIES_DIR/'fwtest'
PYW = dsconfig.WINPY
RULES = 'openstrand-dskit death-stranding *'


def win(p): return subprocess.run(['wslpath', '-w', str(p)], capture_output=True, text=True, check=True).stdout.strip()


def peers():
    found = []
    for policy in sorted(COPIES_DIR.glob('s*/.ds-network-policy.json')):
        for p in json.loads(policy.read_text()).get('peers', []):
            if p not in found: found.append(p)
    return found


def check(control=False):
    """control=True runs the same files from fwtest-control, a folder no rule names: it must NOT be blocked."""
    build = REDIRECT/'build'
    FIXTURE = COPIES_DIR/('fwtest-control' if control else 'fwtest')
    FIXTURE.mkdir(exist_ok=True)
    for sub in ('redirect-data/local', 'redirect-data/roaming', 'redirect-data/documents', 'redirect-data/savedgames',
                'redirect-data/profile', 'steam', 'real/Local', 'real/Roaming', 'real/Documents', 'real/Saved Games'):
        (FIXTURE/sub).mkdir(parents=True, exist_ok=True)
    for src, dst in ((build/'net_probe.exe', FIXTURE/'ds.exe'), (build/'mutant-net-unhooked.dll', FIXTURE/'unhooked.dll')):
        if dst.exists(): dst.unlink()
        shutil.copyfile(src, dst)
    w = WIN_LAB+'\\'+FIXTURE.name
    exe = w+'\\ds.exe'
    env = {'COOP_MODULE_POLICY': 'allowlist', 'COOP_MODULE_INSTANCE': w, 'COOP_REDIRECT_INSTANCE': w+'\\redirect-data',
           'COOP_REDIRECT_STEAM': w+'\\steam', 'COOP_REAL_LOCAL': w+'\\real\\Local', 'COOP_REAL_ROAMING': w+'\\real\\Roaming',
           'COOP_REAL_DOCUMENTS': w+'\\real\\Documents', 'COOP_REAL_SAVEDGAMES': w+'\\real\\Saved Games',
           'COOP_ISOLATE_OBJECTS': '', 'COOP_NETWORK_POLICY': 'log-only', 'COOP_NETWORK_PEERS': ''}
    config = FIXTURE/'probe-config.json'
    config.write_text(json.dumps({'exe': w+'\\ds.exe', 'dll': w+'\\unhooked.dll', 'env': env}))
    r = subprocess.run([*PYW, win(REDIRECT/'windows_runner.py'), 'probe', win(config)],
                       capture_output=True, text=True, timeout=60)
    report = json.loads(r.stdout.strip().splitlines()[-1])
    # A blocked UDP datagram is dropped silently (sendto still returns success), so TCP decides:
    # blocked = refused with WSAEACCES (10013); not blocked = still pending after 1 s (nothing answers TEST-NET-1).
    blocked = report.get('loopback_connect_error') == 0 and report.get('external_tcp_error') == 10013
    result = {'program': exe, 'firewall_blocks_external': blocked, 'loopback_connect_error': report.get('loopback_connect_error'),
              'external_tcp_error': report.get('external_tcp_error'), 'external_sendto_error': report.get('external_sendto_error'),
              'report': report}
    print(json.dumps(result))
    return result


def install():
    script = win(HERE/'firewall_block.ps1')
    args = "'-NoProfile','-ExecutionPolicy','Bypass','-File','%s','-Copies','%s'" % (script, WIN_LAB)
    if peers(): args += ",'-Peers','%s'" % ','.join(peers())
    subprocess.run(['powershell.exe', '-NoProfile', '-Command',
                    'Start-Process powershell.exe -Verb RunAs -Wait -ArgumentList %s' % args], timeout=300, check=True)
    r = subprocess.run(['powershell.exe', '-NoProfile', '-Command',
                        "(Get-NetFirewallRule -DisplayName '%s' -ErrorAction SilentlyContinue | Measure-Object).Count" % RULES],
                       capture_output=True, text=True)
    print(json.dumps({'rules': int(r.stdout.strip() or 0), 'peers': peers()}))


if __name__ == '__main__':
    {'check': check, 'control': lambda: check(True), 'install': install}[sys.argv[1]]()
