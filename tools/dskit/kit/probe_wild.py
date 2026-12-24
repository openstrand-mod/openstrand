#!/usr/bin/env python3
"""The wild things on one copy (mod/mod_runtime_wild.cpp, `puppet.wild`): Sam's weight, his leaps, and a truck with enormous wheels,
jets and wings. Measurements first: what the game does with each number, then a picture of it.
Usage: probe_wild.py TAG [--dry] [--steps NAME,..] | --list."""
import json
import math
import os
import re
from probekit import Probe, OUTDOORS

WILD = r'^WILD '
SAM = re.compile(r'^WILD sam (\S+) (\S+) (\S+) phase (\d) at (\S+) (\S+) (\S+) held (\d) mover (-?\d+)', re.M)
TRUCK = re.compile(r'^WILD truck (\S+) (\S+) (\S+) kmh (\S+) v (\S+) (\S+) (\S+) gap (\S+) wings (\S+) flame (\S+) carried (\S+) nose (\S+) (\S+) (\S+) up (\S+)', re.M)

def alive(p):
    """He is in the world again: a step after one he died in waits for the way back from the Seam."""
    if p.dry: return
    for _ in range(60):
        rec, _new = p.command('is he in the world', 'puppet.ui', ['state'], r'^UI state: ', capture=r'^UI state: ', kind='native', stop=False)
        if any(l.startswith('UI state: gameplay') for l in rec['lines'][-1:]): return
        p.sleep(5)

def wild(p, what, *line, **k): return p.command(what, 'puppet.wild', [str(x) for x in line], k.pop('expect', WILD), capture=WILD, kind='native', stop=False, **k)
def rows(p, mark, pattern): return [tuple(float(v) for v in m) for m in pattern.findall('' if p.dry else p.log()[mark:])]

def sam(p):
    # His own jump, as it is, with a quarter of his weight, and with a quarter of everybody's.
    p.ride('goto', *OUTDOORS); wild(p, 'as it is', 'status'); p.report['jumps'] = {}
    for name, line in (('usual', None), ('own weight 0.25', ('weight', 0.25)), ('own weight 0', ('weight', 0)), ('world 0.25', ('world', 0.25))):
        if line: wild(p, name, *line)
        p.pad('awake', 'tap C', 'wait 900', 'tap C', 'wait 900'); mark = p.mark(); wild(p, 'watched', 'trace', 5000); p.pad(f'{name}: he runs and jumps', 'key W 900', 'wait 50', wait=False); p.sleep(.7)
        p.pad(f'{name}: jump', 'key SPACE 150', 'wait 3500'); p.shot('sam-' + name.replace(' ', '-').replace('.', '')); p.sleep(1.5)
        z = [r[2] for r in rows(p, mark, SAM)]; p.report['jumps'][name] = dict(rise=round(max(z) - z[0], 2), looks=len(z)) if z else None; print('  ', name, p.report['jumps'][name])
        wild(p, 'as before', 'off'); p.sleep(2)
        wild(p, 'its numbers', 'status')

def leap(p):
    # 80 m from standing, held and moved the whole way, unhurt; a picture on the way up, at the top and down again.
    alive(p)
    p.ride('goto', *OUTDOORS); wild(p, 'he may leap', 'leap', 80, 0, 1); p.pad('awake', 'tap C', 'wait 900', 'tap C', 'wait 900'); p.command('his blood', 'puppet.cargo', ['godmode', 'status'], r'^GODMODE ', capture=r'^GODMODE ', stop=False)
    for name, yaw, pitch in (('flat', 180, 0), ('high', 180, 35)):
        mark = p.mark(); wild(p, 'watched', 'trace', 14000); wild(p, f'{name}: a whole charge', 'press', 1100, yaw, pitch); p.sleep(1.5); p.shot(f'leap-{name}-up'); p.sleep(.9); p.shot(f'leap-{name}-top'); p.sleep(1.2); p.shot(f'leap-{name}-down'); p.sleep(8); p.shot(f'leap-{name}-landed')
        r = rows(p, mark, SAM); air = [x for x in r if x[3] >= 2]
        got = dict(metres=round(math.dist(r[0][:2], r[-1][:2]), 1), top=round(max(x[2] for x in r) - r[0][2], 1), seconds=round(len(air) / 10, 1), off=round(max((math.dist(x[:3], x[4:7]) for x in air), default=0), 2)) if r else None
        p.report.setdefault('leaps', {})[name] = got; print('  ', name, got); p.sleep(3); alive(p)
    wild(p, 'enough', 'off')

def on_foot(p):
    """Out of the vehicle, if he is in one, and nothing of a job or its menu left: every step begins like this."""
    alive(p); rec, _ = p.command('does he drive', 'puppet.wild', ['status'], WILD, capture=WILD, kind='native', stop=False)
    if any('vehicle' in l for l in rec['lines'][-1:]): p.pad('F: out', 'key F 300', 'wait 5000')
    p.command('no job', 'puppet.job', ['abandon'], r'.', capture=r'^JOB ', kind='native', stop=False); p.command('no menu', 'puppet.job', ['edit', 'close'], r'.', capture=r'^STRANDBOX ', kind='native', stop=False)

def into_truck(p, *has):
    """In a truck of a job of its own; has: more edit lines for the truck (its machine)."""
    x, y = (float(v) for v in OUTDOORS[:2]); show = r'^(JOBVEHICLE|STRANDBOX|JOB|RIDE) '; on_foot(p)
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    p.ride('goto', *OUTDOORS); job('a new draft', 'new', expect=r'^STRANDBOX new'); job('a checkpoint far off', 'put', 'checkpoint', str(x), '149', str(y + 900), expect=r'placed checkpoint')
    job('a truck', 'put', 'truck', str(x + 8), '149', str(y), expect=r'placed truck'); job('turned to the plain', 'set', 'yaw', '180')
    for line in has: job('its machine: ' + line, *line.split())
    mark = p.mark(); job('played', 'dry', expect=r'^JOB state held -> running', secs=30)
    p.observe('it stands there', 40, show, until=r'^JOBVEHICLE o\d+ ', offset=mark); p.sleep(4); at = re.findall(r'JOBVEHICLE o\d+ .*? (-?\d[\d.]*) (-?\d[\d.]*) (-?\d[\d.]*)', '' if p.dry else p.log()[mark:])
    tx, ty, tz = (float(v) for v in at[-1]) if at else (x + 8, y, 149.); p.report['truck_at'] = (tx, ty, tz)
    for dx, h in ((2.4, 180), (-2.4, 0)):
        p.ride('place', f'{x + 8 + dx:.2f}', f'{y - .8:.2f}', '149.6', str(h)); p.sleep(2)
        got, _ = p.pad('F: in', 'key F 300', 'wait 9000', expect=r'^RIDE local kind=2', capture=show)
        if got['verdict'] == 'ok': break

def drive(p, what, *keys, trace=8000):
    mark = p.mark(); wild(p, 'watched', 'trace', trace); p.pad(what, *keys); r = rows(p, mark, TRUCK)
    got = dict(kmh=max(x[3] for x in r), start=r[0][:3], end=r[-1][:3], metres=round(math.dist(r[0][:2], r[-1][:2]), 1), rise=round(max(x[2] for x in r) - r[0][2], 1), gap=round(sorted(x[7] for x in r)[len(r) // 2], 2)) if r else None
    p.report.setdefault('drives', {})[what] = got; print('  ', what, got); return got

def numbers(p):
    alive(p)
    into_truck(p); p.shot('truck-in'); wild(p, 'its own numbers', 'status'); drive(p, 'as it is', 'key W 6000', 'key S 1500', 'wait 800')
    for k in (2, 3.5):
        wild(p, f'wheels {k} times', 'truck', 'wheels', k, 1, 1.5); p.sleep(3); p.shot(f'truck-wheels-{str(k).replace(".", "")}'); wild(p, 'its numbers now', 'status'); drive(p, f'wheels {k}', 'key W 6000', 'key S 1500', 'wait 800'); p.shot(f'truck-wheels-{str(k).replace(".", "")}-driven')
    wild(p, 'its own again', 'truck', 'off'); p.sleep(2); wild(p, 'its numbers after', 'status')

def jets(p):
    # The driver's own keys: the booster burns the jets, on the plain by the lake.
    alive(p)
    if not p.report.get('truck_at'): into_truck(p)
    wild(p, 'its own wheels', 'truck', 'off'); wild(p, 'jets', 'truck', 'jets', 'on', 26); mark = p.mark(); wild(p, 'watched', 'trace', 14000)
    p.pad('W and the booster', 'key W 1500', 'key W+SHIFT 6000', 'wait 100', wait=False); p.sleep(3.5); p.shot('truck-jets-3s'); p.sleep(3); p.shot('truck-jets-6s'); p.sleep(6)
    r = rows(p, mark, TRUCK); p.report['jets'] = dict(kmh=max(x[3] for x in r), metres=round(math.dist(r[0][:2], r[-1][:2])), up=min(x[14] for x in r)) if r else None; print('   jets', p.report['jets']); wild(p, 'its numbers', 'status')

def wings(p):
    # The driver's own keys again: full speed at the edge of the gorge, the wings go out by themselves, S pulls it up; over the gorge, level, a bank to each side.
    alive(p)
    if not p.report.get('truck_at') or p.report.get('jets'): p.report.pop('truck_at', None); into_truck(p)
    wild(p, 'jets', 'truck', 'jets', 'on', 26); wild(p, 'wings', 'truck', 'wings', 'on'); mark = p.mark(); wild(p, 'watched', 'trace', 60000)
    p.pad('off and up', 'key W 1000', 'key W+SHIFT 1500', 'key S+SHIFT 900', 'wait 6000', 'key D 700', 'wait 2500', 'key A 1400', 'wait 2500', 'key D 700', 'wait 2500', 'key W 500', 'wait 5000', wait=False)
    for name, after in (('start', 2.4), ('up', 1.6), ('level', 4.5), ('bank', 2.4), ('other', 3.6), ('later', 7)): p.sleep(after); p.shot('wings-' + name)
    p.sleep(6); r = rows(p, mark, TRUCK); air = [k for k in r if k[7] > 3 or k[7] < 0]
    p.report['flight'] = dict(kmh=max(x[3] for x in r), top=round(max(x[2] for x in r) - r[0][2]), metres=round(math.dist(r[0][:2], r[-1][:2])), looks=len(r), in_air=len(air), wings=max(x[8] for x in r)) if r else None; print('   flight', p.report['flight']); wild(p, 'its numbers', 'status')

def shapes(p):
    # One truck, one button: on the road, on giant wheels, on air, with wings; a picture of each, and some metres on each.
    alive(p); into_truck(p, 'set jets 26', 'set wings 1', 'set hover 1', 'set wheels 30', 'set changes 1'); p.shot('shape-road'); mark = p.mark(); wild(p, 'watched', 'trace', 60000)
    for name in ('climber', 'cushion', 'wings'):
        p.pad('M: ' + name, 'key M 150', 'wait 1500'); p.sleep(.5); p.shot('shape-' + name); p.pad('it goes', 'key W 3500', 'wait 100', wait=False); p.sleep(2.6); p.shot(f'shape-{name}-goes'); p.sleep(1.2); p.pad('it stops', 'key S 2500', 'wait 500')
    r = rows(p, mark, TRUCK); p.report['shapes'] = dict(gaps=sorted({round(k[7], 1) for k in r})[-6:], kmh=max(k[3] for k in r), wings=max(k[8] for k in r)) if r else None; print('   shapes', p.report['shapes'])

def train(p):
    # Ten wagons behind it, on a straight and round a bend, looked back at.
    alive(p); into_truck(p, 'set train 10'); p.sleep(4); p.pad('he looks back', 'mouse 1500 0 700', 'wait 500'); p.shot('train-stands')
    p.pad('a straight and a bend', 'key W 7000', 'key W+D 3500', 'wait 100', wait=False); p.sleep(5); p.shot('train-straight'); p.sleep(3.5); p.shot('train-bend'); p.sleep(3)

def places(p):
    # What is placed: a pad that throws, a well that pulls, a wind, and a hop where there is little weight; each at his feet.
    on_foot(p); p.ride('goto', *OUTDOORS); p.pad('awake', 'tap C', 'wait 900', 'tap C', 'wait 900'); wild(p, 'he may leap', 'leap', 80, 1, 1); p.report['places'] = {}
    for kind, more, keys in (('launch_pad', (4, 120, 180, 50), ()), ('well', (30, 14, 0, 0), ()), ('slipstream', (15, 25, 180, 0), ()), ('low_gravity', (40, 17, 0, 0), ('key W 900', 'key SPACE 150', 'wait 3000')), ('updraft', (12, 12, 0, 0), ('key SPACE 1500', 'wait 100'))):
        wild(p, 'where he is', 'trace', 600); p.sleep(1); x, y, z = here(p); wild(p, kind, 'field', 'off'); mark = p.mark(); wild(p, 'watched', 'trace', 12000)
        wild(p, kind, 'field', kind, x if kind != 'well' else x + 18, y, z, *more)
        if keys: p.pad(kind, *keys, wait=False)
        p.sleep(1.2); p.shot('place-' + kind.replace('_', '-')); p.sleep(9); r = rows(p, mark, SAM)
        got = dict(phases=sorted({int(k[3]) for k in r}), metres=round(math.dist(r[0][:2], r[-1][:2]), 1), top=round(max(k[2] for k in r) - r[0][2], 1)) if r else None; p.report['places'][kind] = got; print('  ', kind, got); wild(p, 'gone', 'field', 'off'); p.sleep(2)
    wild(p, 'enough', 'off')

def gates(p):
    # A run through two gates by leaps, and tar that rises over the plain: does he count as through, is it drawn, is he out in the end?
    on_foot(p); x, y = (float(v) for v in OUTDOORS[:2]); show = r'^(STRANDBOX|JOB|WILD) '; p.ride('goto', *OUTDOORS)
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    job('a new draft', 'new', expect=r'^STRANDBOX new'); job('a gate', 'put', 'gate', str(x), '155', str(y - 30), '180'); job('a higher one', 'put', 'gate', str(x), '160', str(y - 75), '180')
    for line in ('sel none', 'set leap 80', 'set again 2', 'set tar 1', 'set tarfrom -2', 'set tarrise 12', 'set tarwait 20'): job(line, *line.split())
    mark = p.mark(); job('played', 'dry', expect=r'^JOB state held -> running', secs=30); p.sleep(2); p.shot('gates-ahead'); wild(p, 'watched', 'trace', 60000)
    wild(p, 'a leap through them', 'press', 1100, 180, 12); p.sleep(1.6); p.shot('gates-first'); p.sleep(8); p.shot('tar-begins'); p.sleep(14); p.shot('tar-knee'); p.sleep(12); p.shot('tar-over')
    lines = [l for l in ('' if p.dry else p.log()[mark:]).splitlines() if l.startswith('JOB ') and ' sample:' not in l]; p.report['gates'] = lines[-14:]; print('   gates', *lines[-8:], sep='\n      ')

def pieces(p):
    # What the rising tar could be made of: a flat piece of it around him, ten times as large, and up in small steps; and the one large piece there is.
    alive(p)
    x, y = (float(v) for v in OUTDOORS[:2]); p.ride('goto', *OUTDOORS); show = r'^SCENERY '
    lab = lambda what, *line, **k: p.command(what, 'puppet.environment', ['scenery', *[str(v) for v in line]], k.pop('expect', r'^SCENERY \d+ asked for'), capture=show, kind='native', stop=False, **k)
    lab('nothing of it', 'clear'); wild(p, 'he may leap', 'leap', 80, 0, 0); wild(p, 'where he is', 'trace', 600); p.sleep(1); x, y, z = here(p); p.pad('awake', 'tap C', 'wait 900', 'tap C', 'wait 900')
    lab('a flat piece', 'piece', 'flat', 'natr_tarr_b004_c001', x, y, z + .5); p.sleep(4); p.shot('tar-flat-1')
    lab('ten times', 'grow', 'flat', 10); p.sleep(3); p.shot('tar-flat-10')
    for k in range(1, 6): lab(f'up {k}', 'move', 'flat', x, y, z + .5 + k * .2); lab('as large', 'grow', 'flat', 10); p.sleep(.4)
    p.shot('tar-flat-up'); lab('away', 'drop', 'flat')
    lab('the large one', 'piece', 'large', 'natr_tarr_p001', x, y, z - 6); p.sleep(5); p.shot('tar-large'); lab('all of it away', 'clear'); wild(p, 'enough', 'off')

def here(p):
    """Where he stands, as the mod's last line of him says."""
    r = rows(p, 0, SAM); return r[-1][:3] if r else tuple(float(v) for v in OUTDOORS)

def cannon(p):
    # A cannon under his feet: he is in it at once; aimed by the look, fired with the jump key.
    alive(p)
    p.ride('goto', *OUTDOORS); wild(p, 'nothing yet', 'off'); p.pad('awake', 'tap C', 'wait 900', 'tap C', 'wait 900'); wild(p, 'he may leap', 'leap', 80, 0, 0); wild(p, 'where he is', 'trace', 600); p.sleep(1); x, y, z = here(p)
    mark = p.mark(); wild(p, 'watched', 'trace', 40000); wild(p, 'a cannon under him', 'field', 'cannon', x, y, z, 3, 200, 0, 50); p.sleep(2); p.shot('cannon-in'); p.pad('looks up', 'mouse 0 -260 700', 'wait 1200'); p.shot('cannon-aimed')
    p.pad('fire', 'key SPACE 150', 'wait 100'); p.sleep(.2); p.shot('cannon-fired'); p.sleep(1.1); p.shot('cannon-flying'); p.sleep(8); p.shot('cannon-landed')
    r = rows(p, mark, SAM); air = [k for k in r if k[3] in (2, 3)]; p.report['cannon'] = dict(phases=sorted({int(k[3]) for k in r}), metres=round(math.dist(air[0][:2], air[-1][:2]), 1), top=round(max(k[2] for k in air) - z, 1), off=round(max(math.dist(k[:3], k[4:7]) for k in air), 2)) if air else dict(phases=sorted({int(k[3]) for k in r}))
    print('   cannon', p.report['cannon']); wild(p, 'enough', 'off')

def stand(p):
    # Nothing but him on the plain, unhurt: what a run by hand (--keep) begins with.
    on_foot(p); p.ride('goto', *OUTDOORS); p.command('nothing hurts him', 'puppet.cargo', ['godmode', 'on'], r'^GODMODE ', capture=r'^GODMODE ', stop=False); p.pad('awake', 'tap C', 'wait 900', 'tap C', 'wait 900')

def sizes(p):
    # He himself drawn small and large: does all of him follow his root, and what he wears and carries?
    stand(p)
    for k in (.35, 3, 6): wild(p, f'{k} times his size', 'size', k); p.sleep(2); p.shot(f'size-{str(k).replace(".", "")}'); p.pad('a few steps', 'key W 1500', wait=False); p.sleep(.8); p.shot(f'size-{str(k).replace(".", "")}-walks'); p.sleep(1.5)
    wild(p, 'as he is', 'size', 1); p.sleep(1); p.shot('size-1')

def edited(p):
    """A draft of its own, with a checkpoint far off; the function that sends its lines."""
    on_foot(p); x, y = (float(v) for v in OUTDOORS[:2]); p.ride('goto', *OUTDOORS)
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=r'^(STRANDBOX|JOB|WILD|GIANT) ', kind='native', **k)
    job('a new draft', 'new', expect=r'^STRANDBOX new'); job('a checkpoint far off', 'put', 'checkpoint', str(x), '149', str(y + 900), expect=r'placed checkpoint'); job('nothing chosen', 'sel', 'none'); return job

def giant(p):
    # Five times his size: does he see and walk like one, and does he stand when the key is let go? Then himself again; then tiny.
    job = edited(p); job('a giant', 'set', 'giant', '500'); p.report['giant'] = {}
    mark = p.mark(); job('played', 'dry', expect=r'^JOB state held -> running', secs=30); p.sleep(3); p.shot('giant-stands')
    wild(p, 'watched', 'trace', 20000); p.pad('he walks', 'key W 2500', 'wait 100', wait=False); p.sleep(1.6); p.shot('giant-walks'); p.sleep(2.5); a = here(p); p.sleep(3); b = here(p); r = rows(p, mark, SAM)
    p.report['giant'] = dict(metres=round(math.dist(r[0][:2], a[:2]), 1), drifts=round(math.dist(a[:2], b[:2]), 1)) if r else None; print('   giant', p.report['giant'])
    p.command('no job', 'puppet.job', ['abandon'], r'.', capture=r'^(JOB|GIANT) ', kind='native', stop=False); p.sleep(3); p.shot('giant-himself')
    job = edited(p); job('all tiny', 'set', 'body', '35'); job('played', 'dry', expect=r'^JOB state held -> running', secs=30); p.sleep(3); p.shot('tiny'); p.command('no job', 'puppet.job', ['abandon'], r'.', capture=r'^(JOB|GIANT) ', kind='native', stop=False)

def tar(p):
    # All bare ground is tar: safe on a rock, taken when he steps off it.
    job = edited(p); x, y = (float(v) for v in OUTDOORS[:2]); job('a rock', 'put', 'scenery:natr_rock_lugh_b003_c001', str(x - 7), '149', str(y)); job('nothing chosen', 'sel', 'none')
    job('the ground', 'set', 'tar', 'ground'); job('soon', 'set', 'tarwait', '10'); mark = p.mark(); job('played', 'dry', expect=r'^JOB state held -> running', secs=30)
    p.ride('place', x - 7, y, 152.6, 180); p.sleep(14); p.shot('tar-on-a-rock'); alone = 'taken by the tar' not in ('' if p.dry else p.log()[mark:])
    p.ride('goto', x + 12, y, 160); p.sleep(5); p.shot('tar-taken'); taken = 'taken by the tar' in ('' if p.dry else p.log()[mark:]); p.report['tar'] = dict(safe_on_a_rock=alone, taken_off_it=taken); print('   tar', p.report['tar'])

def monster(p):
    # A monster on the plain: what its own mind does with its controls, then asleep and led with the real keys (WILD_MONSTER: titan, whale, octopus, quad, ghost).
    kind = os.environ.get('WILD_MONSTER', 'titan'); stand(p); wild(p, 'he may leap', 'leap', 80, 0, 0); wild(p, 'where he is', 'trace', 600); p.sleep(1); x, y, z = here(p); wild(p, 'on foot', 'off')
    p.command(f'a {kind}', 'puppet.cargo', ['spawn', kind, '1', f'{x:.1f}', f'{y - 60:.1f}', f'{z:.1f}', 'roam'], r'^SPAWNREG ', capture=r'^(SPAWNREG|SPAWN|ARENA)', stop=False)
    p.observe('it comes', 90, r'^SPAWNREG ', until=r'^SPAWNREG group \d+ ' + kind + r' ready'); p.sleep(6); wild(p, 'which there are', 'beast', 'list'); wild(p, 'this one', 'beast', 'take'); wild(p, 'its joints', 'beast', 'joints')
    wild(p, 'its own mind', 'beast', 'watch', 26000); p.sleep(10); p.shot(f'{kind}-own-1'); p.sleep(8); p.shot(f'{kind}-own-2'); p.sleep(9)
    wild(p, 'its mind sleeps', 'beast', 'sleep'); wild(p, 'watched', 'beast', 'watch', 40000); p.sleep(3); p.shot(f'{kind}-asleep')
    wild(p, 'he leads it', 'beast', 'lead'); p.sleep(1.5); p.shot(f'{kind}-led'); p.pad('forward, a bend, a strike', 'key W 4000', 'key W+D 3000', 'click L', 'wait 2500', 'key W+SHIFT 4000', wait=False)
    for name, after in (('walks', 2.5), ('turns', 3.2), ('strikes', 2.2), ('runs', 4)): p.sleep(after); p.shot(f'{kind}-{name}')
    p.sleep(3); wild(p, 'let go', 'beast', 'off')

STEPS = [('stand', 'native', 'on the plain, unhurt', stand),
         ('shapes', 'native', 'one truck that changes: road, giant wheels, cushion, wings', shapes),
         ('train', 'native', 'ten wagons, a straight and a bend', train),
         ('places', 'native', 'a pad, a well, a wind, little weight, an updraft', places),
         ('gates', 'native', 'through two gates by a leap, and the tar that rises', gates),
         ('size', 'native', 'his own body small and large', sizes),
         ('giant', 'native', 'a job that makes him a giant, then all tiny: view, steps, himself again', giant),
         ('tar', 'native', 'all bare ground is tar: safe on a rock, taken off it', tar),
         ('monster', 'native', 'a monster, its own mind, then led', monster),
         ('sam', 'native', 'his jump with a quarter of his weight, with none, and with a quarter of the world\'s', sam),
         ('leap', 'native', '80 m from standing, flat and high', leap),
         ('cannon', 'native', 'into a cannon, aimed and fired', cannon),
         ('pieces', 'native', 'scenery drawn larger than it is, and moved a little at a time', pieces),
         ('numbers', 'native', 'a truck\'s own numbers, then wheels two and three and a half times as large', numbers),
         ('jets', 'native', 'jets for seven seconds', jets),
         ('wings', 'native', 'wings: off the ground, level, banked, level', wings)]
# passenger_key to job_arena_bosses: as the launcher sets them for a player (without rider_pose his seat is another one, and what is wrong with a player's was not seen: 2026-12-24).
def config(selected): return dict(puppet_probe=True, jobs=True, strandbox=True, virtual_pad=True, job_actions='boss', others=4, passenger_key=0x4a, others_vehicles=True, rider_pose=True, job_arena_bosses=True)
PROBE = Probe('wild', __doc__, STEPS, 'ep3-28h', config)
if __name__ == '__main__': raise SystemExit(PROBE.main())
