#!/usr/bin/env python3
"""Two copies in the two kinds of job Strandbox makes from the air (docs/reference/features/strandbox.md; mod feature
jobs). Usage: jobmatch_smoke.py TAG [--dry|--plan] (dskit smoke jobmatch TAG). JOBMATCH_PARTS=match,delivery picks.

match     a race with one capture zone 40 m east of the start, first to 40 points, in a storm, a shelter and a truck
          placed: s0 alone in the zone scores and s1 sees his points; s1 in it too: neither scores; s1 out again: s0 gets
          to 40, both games end and place s0 first, s1 second. Each game has the shelter, the truck and the storm.
delivery  a convoy with two crates and a delivery point: the host's game makes them; s0 carries one there, then the other;
          both games finish and the crates are gone.
PASS: every check of the parts run; both alive. Saves compared and slots verified by the standard ending."""
from feature_smoke import entry
entry('jobmatch', __doc__, __file__)
import json, os, re, sys, time, traceback
from pathlib import Path
from group_live import Live, until
live = Live('jobmatch', sys.argv[1], 47987)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.since
PARTS = [x for x in os.environ.get('JOBMATCH_PARTS', 'match,delivery').split(',') if x]
X, Y, Z = 1145.0, 295.0, 149.0                       # the regressions' open ground by Lake Knot, game axes


def at(dx, dy, up=0):
    return [X + dx, Z + up, Y + dy]                   # a job's axes: x, height, y


def job(name, **more):
    d = dict(format=4, name=name, start=dict(at=at(0, 0), radius=15, countdown=True), team=dict(min=1, max=8), modes=['coop'])
    d.update(more); return d


JOBS = {
    'match': job('Smoke match', modes=['race', 'coop'], areas=[dict(id='z1', circle=dict(at=at(40, 0), radius=12), capture=True)],
                 objects=[dict(id='o1', asset='shelter', at=at(-25, 0), yaw=90), dict(id='o2', asset='truck', at=at(0, -25), yaw=0),
                          dict(id='o3', asset='storm', at=at(20, 0), radius=150)],
                 stages=[dict(id='s1', objectives=[dict(points=dict(to=40, seconds=300))])]),
    'delivery': job('Smoke delivery', finish=dict(at=at(-40, 0), radius=12),
                    objects=[dict(id='o1', asset='resins_small', at=at(15, 10)), dict(id='o2', asset='metals', at=at(15, 20))],
                    stages=[dict(id='s1', objectives=[dict(deliver=dict(cases=2, to='finish'))])]),
}


def configure(c, slot):
    c.update(jobs=True, job_actions='boss', virtual_pad=True, puppet_probe=True)


def write_jobs():
    for m in mods:
        folder = Path(m).parent / 'jobs'; folder.mkdir(exist_ok=True)
        for name, doc in JOBS.items():
            tmp = folder / 'jobmatch.tmp'; tmp.write_text(json.dumps(doc)); tmp.replace(folder / (name + '.dsjob.json'))


def goto(slot, dx, dy, up=16):
    ds(slot, 'cmd', 'puppet.ride', 'goto', f'{X + dx:g}', f'{Y + dy:g}', f'{Z + up:g}')


def both(pattern, seconds, marks=(0, 0)):
    return until(lambda: all(re.search(pattern, log(s)[marks[s]:], re.M) for s in (0, 1)), seconds)


def points(slot, mark=0):
    found = re.findall(r'^JOB points (\d+), best rival (\d+)', log(slot)[mark:], re.M); return tuple(map(int, found[-1])) if found else (0, 0)


def begin(name, mode):
    goto(0, 0, 0); goto(1, 4, 4); time.sleep(8)
    marks = [len(log(s)) for s in (0, 1)]
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'load', name, mode)
    live.require(name + '_both_ready', both(r'^JOB state loaded -> ready', 30, marks))
    time.sleep(3)   # JobJoin every 2 s: s0 counts s1 at the start
    ds(0, 'cmd', 'puppet.job', 'go')
    live.require(name + '_both_running', both(r'^JOB state held -> running', 30, marks))
    return marks


def match():
    m = begin('match', 'race')
    check('truck_in_both', bool(both(r'^JOBVEHICLE o2 stands there', 25, m)))
    check('shelter_in_both', bool(both(r'^STAGE o1 type 19 asked', 5, m)))
    check('storm_in_both', bool(both(r'^JOBSKY storm', 12, m)))
    goto(0, 40, 0); time.sleep(14)
    a, b = points(0, m[0]), points(1, m[1]); report['alone'] = [a, b]
    check('alone_scores', a[0] >= 5 and b[0] == 0); live.pictures('alone')
    goto(1, 42, 2); time.sleep(4)
    before = points(0, m[0]); time.sleep(12); after, rival = points(0, m[0]), points(1, m[1])
    report['contested'] = [before, after, rival]
    check('contested_stops_both', after[0] - before[0] <= 5 and rival[0] == 0); live.pictures('contested')
    goto(1, 0, 0)
    check('both_finished', bool(both(r'^JOB state running -> finished', 70, m))); live.pictures('over')
    report['ends'] = [re.findall(r'^JOB (?:result|points|Smoke match).*$', log(s)[m[s]:], re.M)[-4:] for s in (0, 1)]
    check('s0_won_by_points', points(0, m[0])[0] >= 35)
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')


def crate(name, m):
    found = re.findall(r'^JOBCARGO %s lies at (\S+) (\S+) (\S+)' % name, log(0)[m[0]:], re.M); return [float(v) for v in found[-1]] if found else None


def fetch(name, m):
    if not until(lambda: crate(name, m), 15): return False
    time.sleep(4); where = crate(name, m); report.setdefault('crates', {})[name] = where
    had = len(re.findall(r'^JOBCARGO \d of 2 there, [12] carried', log(0)[m[0]:], re.M))
    # The teleport stands him up: E held at once; on the next sides after C twice, for a Sam who sat down again.
    for k, (dx, dy, h) in enumerate(((-.9, 0, 0), (.9, 0, 180), (0, -.9, 90), (0, .9, 270)) * 2):
        ds(0, 'cmd', 'puppet.ride', 'place', f'{where[0] + dx:g}', f'{where[1] + dy:g}', f'{where[2] + .1:g}', str(h)); time.sleep(3)
        if not k: live.pictures('at-' + name)
        live.pad_done(0, ['key E 1500', 'wait 3500'] if k % 2 == 0 else ['tap C', 'wait 1500', 'tap C', 'wait 3500', 'key E 1000', 'wait 3500'])
        if until(lambda: len(re.findall(r'^JOBCARGO \d of 2 there, [12] carried', log(0)[m[0]:], re.M)) > had, 4, 1): return True
    return False


def delivery():
    m = begin('delivery', 'coop')
    live.require('host_made_both', until(lambda: re.search(r'^JOBCARGO 2 of 2 there', log(0)[m[0]:], re.M), 25))
    check('visitor_made_none', 'asked for' not in ''.join(l for l in log(1)[m[1]:].splitlines(True) if l.startswith('JOBCARGO')))
    time.sleep(8); live.pictures('crates')
    report['visitor_cases'] = re.findall(r'^(?:CASE|LEDGER|CARGO).*$', log(1)[m[1]:], re.M)[-6:]
    live.require('first_crate', fetch('o1', m)); live.require('second_crate', fetch('o2', m), essential=False); live.pictures('carried')
    goto(0, -40, 0)
    check('both_delivered', bool(both(r'^JOB state running -> finished', 40, m)))
    check('crates_gone', bool(until(lambda: len(re.findall(r'^JOBCARGO record \d+ taken away', log(0)[m[0]:], re.M)) >= 2, 15))); live.pictures('delivered')


try:
    live.setup(configure, (), before_launch=write_jobs)
    for slot in (0, 1): ds(slot, 'cmd', 'puppet.ride', 'on')
    time.sleep(3)
    for part in PARTS: dict(match=match, delivery=delivery)[part]()
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    try: report['job_lines'] = [[l for l in log(s).splitlines() if l.startswith(('JOB', 'STAGE', 'VEHICLEBODY')) and ' sample:' not in l][-60:] for s in (0, 1)]
    except Exception: pass
    runtime.cleanup(mods, originals, check)
    live.finish()
