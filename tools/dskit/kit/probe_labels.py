#!/usr/bin/env python3
"""The labels over loaded cargo (config cargo_labels) on one copy: a truck filled with crates in front of Sam, the game's labels as they
are, one of a kind, none, and what each costs: milliseconds a picture from the mod's FRAMES lines, some seconds each and back again.
Usage: probe_labels.py TAG [--dry] | --list."""
import math
import re
from probekit import Probe, OUTDOORS

SHOW = r'^(LABELS|FRAMES|JOBVEHICLE|STRANDBOX|JOB state) '
LOOK = math.radians(157)   # the way Sam's camera looks after a fresh start


def lab(p, what, *line, **k): return p.command(what, 'puppet.environment', ['labels', *line], k.pop('expect', r'^LABELS '), capture=SHOW, kind='native', **k)


def fill(p):
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=SHOW, kind='native', **k)
    p.ride('goto', *OUTDOORS); x, y = float(OUTDOORS[0]), float(OUTDOORS[1]); at = (round(x + 9 * math.sin(LOOK), 1), round(y + 9 * math.cos(LOOK), 1))
    job('a job', 'new', expect=r'^STRANDBOX new'); job('with an end', 'put', 'checkpoint', x, '149', y + 300, expect=r'placed '); job('and a truck in front of him', 'put', 'truck', *map(str, (at[0], 149, at[1])), expect=r'placed '); job('side on', 'set', 'yaw', '60', stop=False)
    mark = p.mark(); job('played', 'dry', expect=r'^JOB state held -> running', secs=30); p.observe('the truck stands there', 40, SHOW, until=r'^JOBVEHICLE \S+ stands there', offset=mark); p.sleep(4)
    lab(p, 'counting on', 'all')
    for _ in range(3): lab(p, 'crates', 'crates', '14'); p.sleep(4); lab(p, 'onto the truck', 'load', expect=r'^LABELS load: '); p.sleep(4)
    p.shot('labels-filled')


def pace(p, what, windows=3):
    """Milliseconds a picture over `windows` of the mod's 15 s lines; the first one, begun before, does not count."""
    at = p.mark(); p.sleep(15 * windows + 16); rows = [int(n) for n in re.findall(r'^FRAMES (\d+) game frames in the last 15 s', p.log()[at:], re.M)][1:]
    ms = round(15000 / (sum(rows) / len(rows)), 2) if rows and sum(rows) else None
    said = re.findall(r'^LABELS \w+: .*$', p.log()[at:], re.M)[-1:]; p.record(f'{what}: {ms} ms a picture', None, said + [str(rows)], 'ok' if ms else 'no line', ms=ms); return ms


def cost(p):
    got = {}
    for k, show in enumerate(('all', 'none', 'all', 'few', 'all', 'none')):
        lab(p, show, show); p.sleep(2); got.setdefault(show, []).append(pace(p, f'{show}, looking at the truck', 2))
        if k in (0, 1, 3): p.shot(f'labels-{show}')
    lab(p, 'all', 'all'); p.pad('he looks away', 'look 1 0 1200', 'wait 800'); got['away'] = [pace(p, 'looking away', 2)]; p.shot('labels-away')
    print('labels', got)


STEPS = [('fill', 'native', 'a truck in front of Sam, filled with crates he has carried', fill), ('cost', 'native', 'all, one of a kind and none, and what a picture takes', cost)]
def config(selected): return dict(puppet_probe=True, jobs=True, strandbox=True, virtual_pad=True, job_actions='boss')
PROBE = Probe('labels', __doc__, STEPS, 'ep3-28h', config)
if __name__ == '__main__': raise SystemExit(PROBE.main())
