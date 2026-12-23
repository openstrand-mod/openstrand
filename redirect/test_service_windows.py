#!/usr/bin/env python3
"""Native Windows, game-free: what a co-op start may ask of the game's own online service (game_service.h, COOP_GAME_SERVICE).

net_probe.exe runs with the real proxy in a new fixture folder and asks the way the game does (an asynchronous WinHTTP session): a small stand-in on this
PC gets the calls on the list and none of the others, and an answer that points elsewhere is not followed. Of the service itself only handles are asked
for; nothing is sent to it. With --outside HOST (make service-outside-probe, by hand) a build of the proxy whose service is that host sends it one request.
Never launches ds.exe or touches a game or save root. --work-dir must be an existing disposable drive folder; the fixture folders stay in it.
"""
import argparse
import json
from pathlib import Path
import sys
from test_proxy_windows import run_case


def look(a, proxy, how, outside=None):
    args = ('avrt.dll', outside) if outside else ('avrt.dll',)
    case = run_case(a.work_dir, a.probe, proxy, args=args, extra_env=dict(COOP_GAME_SERVICE=how))
    lines = case['stdout'].strip().splitlines()
    case['report'] = json.loads(lines[-1]) if lines and lines[-1].startswith('{') else {}
    case['ok'] = case['exit'] == 0 and case['report'].get('ok') is True
    return case


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--work-dir', type=Path, required=True)
    p.add_argument('--probe', type=Path, required=True)
    p.add_argument('--proxy', type=Path, required=True)
    p.add_argument('--mutant', type=Path)
    p.add_argument('--outside')
    a = p.parse_args()
    problems = []
    if a.outside:
        case = look(a, a.proxy, '1', a.outside)
        print(json.dumps(case['report']))
        print('\n'.join(l for l in case['log'].splitlines() if l.startswith(('NET_', 'SERVICE_', 'NETWORK'))))
        return 0 if case['ok'] else 1
    for how, word in (('loopback', 'loopback'), ('1', 'open')):
        case = look(a, a.proxy, how)
        if not case['ok']:
            problems.append(f'{how}: {case["exit"]} {case["report"]} {case["stderr"]}')
        for need in (f'game service={word}', 'SERVICE_CALL\tcreateObject\town', 'SERVICE_CALL\tauth\tread',
                     'SERVICE_REFUSED\tputRankingRecords\trefused', 'SERVICE_REFUSED\tnewCall\trefused'):
            if need not in case['log']:
                problems.append(f'{how}: the log lacks {need!r}')
    # Off, the filter reads nothing (this PC is always allowed) and the service stays closed.
    closed = look(a, a.proxy, '0')
    if 'SERVICE_' in closed['log'] or 'game service=' in closed['log'] or closed['report'].get('service_own') != -1:
        problems.append(f'0: {closed["report"]}')
    for word in ('yes', 'open', '2'):
        if look(a, a.proxy, word)['exit'] == 0:
            problems.append(f'COOP_GAME_SERVICE={word} did not refuse the start')
    if a.mutant and look(a, a.mutant, '1')['ok']:
        problems.append('SURVIVED: the proxy that lets every call pass')
    print('FAIL: ' + '; '.join(problems) if problems else
          "PASS: the game's own online service through the real proxy: the list, the stand-in, the closed door")
    return 1 if problems else 0


if __name__ == '__main__':
    sys.exit(main())
