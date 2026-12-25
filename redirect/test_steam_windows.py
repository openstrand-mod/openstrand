#!/usr/bin/env python3
"""Native Windows, game-free: what the players' own server receives of a player's Steam account (steam_private.h).

net_probe.exe runs with the real proxy in a new fixture folder and sends what the game sends when it signs in and asks for its Steam friends, through
Windows' own HTTP client, to a stand-in on this PC that reads the bytes from the wire: no ticket by either kind of address, no friends' ids where the server
knows its players by name, and everything else as the game wrote it. For the game's own service only a handle is asked for; nothing is sent to it.
Never launches ds.exe or touches a game or save root. --work-dir must be an existing disposable drive folder; the fixture folders stay in it.
"""
import argparse
import json
from pathlib import Path
import sys
from proxy_case import run_case


def look(a, proxy, **env):
    case = run_case(a.work_dir, a.probe, proxy, args=('avrt.dll', 'steam'), extra_env=env)
    lines = case['stdout'].strip().splitlines()
    case['report'] = json.loads(lines[-1]) if lines and lines[-1].startswith('{') else {}
    case['ok'] = case['exit'] == 0 and case['report'].get('ok') is True
    return case


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--work-dir', type=Path, required=True)
    p.add_argument('--probe', type=Path, required=True)
    p.add_argument('--proxy', type=Path, required=True)
    p.add_argument('--mutant', type=Path, action='append', default=[])
    a = p.parse_args()
    problems = []
    # As every co-op start has it, and with the game's own service on (where the group's server may still be asked over plain HTTP by the stand-in's rules).
    case = look(a, a.proxy)
    if not case['ok']:
        problems.append(f'{case["exit"]} {case["report"]} {case["stderr"]}')
    for need in ('STEAM_PRIVATE\tsign-in\tticket kept here; the server knows the player by name', 'STEAM_PRIVATE\tsign-in\tticket kept here; the Steam id alone is sent',
                 'STEAM_PRIVATE\tfriends\tids blanked'):
        if need not in case['log']:
            problems.append(f'the log lacks {need!r}')
    if '7777' in case['log'] or '7656119' in case['log']:
        problems.append('the log has a ticket or a Steam id')
    online = look(a, a.proxy, COOP_GAME_SERVICE='1')
    if not online['ok'] or online['report'].get('own_service_whole_ticket') is not True:
        problems.append(f'service on: {online["exit"]} {online["report"]} {online["stderr"]}')
    for m in a.mutant:
        if look(a, m)['ok']:
            problems.append(f'SURVIVED: {m.name}')
    print('FAIL: ' + '; '.join(problems) if problems else
          "PASS: what the players' own server receives of a Steam account, read from the wire: no ticket, no friends' ids")
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
