#!/usr/bin/env python3
"""actorcensus.py TAG [SLOTS] [--kinds N] [--radius M] [--min-rate R] [--json]   the actor census of N running games and the comparison.

Runs the mod's `actorcensus` verb (mod/actorcensus.h; lab builds, reloadable module: `dskit reload SLOT LAUNCHTAG` first) in each game
(SLOTS, default 0,1,2; comma separated), waits for the census to finish in each log, then compares the games with actorcompare.py
(bots, carts, cargo, enemies; exact keys then keys one grid cell apart). Prints the comparison; exit 0 when every pair has equal CRCs or a
rate of at least R (default 0), 1 otherwise, 2 for usage. The census itself is read-only."""
import re
import sys
import time
import uuid
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import actorcompare


def census_one(tag, slot, ctag, kinds, radius, send=None, read_log=None, timeout=45, sleep=time.sleep, clock=time.monotonic):
    """Runs the verb in one game; returns the new log text holding its `done` line, or None."""
    import storyplay as sp
    read_log = read_log or (lambda: sp._modlog(tag, slot))
    send = send or (lambda w: sp.ds(tag, slot, 'cmd', 'puppet.cargo', *w))
    mark = len(read_log())
    send(['actorcensus', f'kinds={kinds}', f'tag={ctag}'] + ([f'radius={radius}'] if radius else []))
    end = clock() + timeout
    while True:
        text = read_log()[mark:]
        if re.search(rf'ACTORCENSUS done tag={re.escape(ctag)}\b', text) or re.search(r'ACTORCENSUS refused', text):
            return text
        if clock() >= end:
            return None
        sleep(0.5)


def main(argv, census=census_one, out=print):
    if not argv or argv[0] in ('-h', '--help'):
        out(__doc__)
        return 0 if argv else 2
    trio, slots, kinds, radius, rest, i = argv[0], (0, 1, 2), 15, 0, [], 1
    try:
        while i < len(argv):
            a = argv[i]
            if a == '--kinds':
                kinds = int(argv[i + 1]); i += 2
            elif a == '--radius':
                radius = float(argv[i + 1]); i += 2
            elif a in ('--min-rate',):
                rest += [a, argv[i + 1]]; i += 2
            elif a == '--json':
                rest.append(a); i += 1
            elif re.fullmatch(r'\d(,\d)*', a):
                slots = tuple(int(x) for x in a.split(',')); i += 1
            else:
                raise ValueError(a)
        if not 1 <= kinds <= 15 or radius < 0:
            raise ValueError('kinds 1..15, radius >= 0')
    except (ValueError, IndexError) as e:
        out(f'actorcensus: bad arguments ({e})')
        return 2
    ctag, logs = 'c' + uuid.uuid4().hex[:6], {}
    for s in slots:
        text = census(trio + 'a', s, ctag, kinds, radius)
        if text is None or 'ACTORCENSUS refused' in text:
            out(f's{s}: ' + ('no census within the time limit' if text is None else re.search(r'ACTORCENSUS refused[^\n]*', text).group(0)))
            return 1
        logs[f's{s}'] = text
    return actorcompare.main(['--tag', ctag, *rest, *[f'{n}={n}' for n in logs]], read=lambda n: logs[n], out=out)


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
