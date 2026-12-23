#!/usr/bin/env python3
"""The labels over loaded cargo (config cargo_labels) on one copy: a truck filled with crates in front of Sam, the game's labels as they
are, one of a kind, none, and what each costs: milliseconds a picture from the mod's FRAMES lines, some seconds each and back again.
Take the copy's vsync off first (settings.cfg: wait_vsync 0), or the screen's rate hides the cost.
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
    x, y = float(OUTDOORS[0]), float(OUTDOORS[1]); p.ride('goto', str(round(x + 30 * math.sin(LOOK), 1)), str(round(y + 30 * math.cos(LOOK), 1)), OUTDOORS[2]); p.sleep(4)
    for show in ('all', 'none'): lab(p, show, show); got[f'{show}, truck behind him'] = [pace(p, f'{show}, the truck behind him', 2)]; p.shot(f'labels-behind-{show}')
    print('labels', got)


def paired(p):
    """The game's own camera turns with the mouse (0.07 degrees a count); the pad's stick does not turn it while the game is on keys."""
    still, swing = ['mouse 60 0 100', 'mouse -60 0 100', 'wait 2800'] * 8, ['mouse 700 0 300', 'mouse -700 0 300'] * 40   # without a key he sits down and the view goes with him
    def run(what, turn, pairs):
        mark = p.mark(); lab(p, f'{what}: all and none in turn', 'pace', str(pairs), expect=r'^LABELS pace begun')
        for _ in range(math.ceil(pairs * 8.4 / 24.5)): p.pad(what, *turn)
        p.observe(what, 60, r'^LABELS pace: ', until=r'^LABELS pace: ', offset=mark)
    p.pad('a swing to the side', 'mouse 700 0 300', 'wait 300'); p.shot('pace-swung'); p.pad('and back', 'mouse -700 0 300', 'wait 300'); p.shot('pace-still')
    run('the view swinging over the truck', swing, 20); run('a still view', still, 10)
    p.pad('he looks away', 'mouse 1500 0 1200', 'wait 800'); p.shot('pace-away'); run('the truck behind him', still, 10); p.shot('pace-away-end')


STEPS = [('fill', 'native', 'a truck in front of Sam, filled with crates he has carried', fill), ('cost', 'native', 'all, one of a kind and none, and what a picture takes', cost), ('pace', 'native', 'all and none in turn, 3 s each, with the view swinging, still, and away from the truck', paired)]
def config(selected): return dict(puppet_probe=True, jobs=True, strandbox=True, virtual_pad=True, job_actions='boss')
PROBE = Probe('labels', __doc__, STEPS, 'ep3-28h', config)
if __name__ == '__main__': raise SystemExit(PROBE.main())
