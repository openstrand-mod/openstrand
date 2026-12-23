#!/usr/bin/env python3
"""The time of day of the open world held at an hour (mod/daylight.h) on one copy: a picture at each of eight hours from the same place, whether the clock stands
still while it is held, and whether the game's own hour, day and pace are back afterwards.
Usage: probe_sky.py TAG [--dry] | --list."""
import re
from probekit import Probe, OUTDOORS

SHOW = r'^DAYLIGHT '
HOURS = (0, 3, 6, 9, 12, 15, 18, 21)


def lab(p, what, *line): return p.command(what, 'puppet.environment', ['sky', 'time', *map(str, line)], SHOW, capture=SHOW, kind='native')
def clock(p, what):
    lab(p, what); got = re.findall(r'^DAYLIGHT hour (\S+) day (\S+) runs (\d) paused (\d)', p.log(), re.M); return tuple(got[-1]) if got else None


def hours(p):
    p.ride('goto', *OUTDOORS); p.sleep(6)
    was = clock(p, 'the clock as the game has it'); p.sleep(10); later = clock(p, 'ten seconds on'); p.shot('sky-own')
    for h in HOURS:
        lab(p, f'held at {h}', h); p.sleep(9); p.shot(f'sky-{h:02d}')
    at = clock(p, 'still held'); lab(p, 'given back', 'back'); p.sleep(3); back = clock(p, 'after'); p.shot('sky-back')
    good = p.dry or (was and at and back and abs(float(at[0]) - HOURS[-1]) < .02 and at[1] == was[1] and abs(float(back[0]) - float(was[0])) < .1 and back[1:] == was[1:])
    p.record('held and given back', None, [str(x) for x in (was, later, at, back)], 'ok' if good else 'unexpected')


STEPS = [('hours', 'native', 'a picture at eight hours of the day, the clock held and given back', hours)]
PROBE = Probe('sky', __doc__, STEPS, 'ep3-28h', dict(puppet_probe=True, virtual_pad=True))
if __name__ == '__main__': raise SystemExit(PROBE.main())
