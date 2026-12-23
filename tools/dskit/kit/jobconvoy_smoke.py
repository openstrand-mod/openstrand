#!/usr/bin/env python3
"""Two copies in one convoy job: a trap set off by s0 reaches s1 (the mod's docs/reference/features/jobs.md, "Traps in
a convoy"; mod feature jobsgaps). Usage: jobconvoy_smoke.py TAG
[--dry|--plan] (dskit smoke jobconvoy TAG).

Both copies: jobs (job_actions boss); s0 host_fights, s1 join_fights; the server with --fight-visitors. The
smoke writes one convoy job (team of 2) into both mod folders (`jobs/convoy.dsjob.json`, presence axes):
- start at JOBS_BT (668,252,175, the BT area; game axes), radius 15; both stand in it, rain 900 makes the area active.
- stage 1: reach `bt` (JOBS_TRAP_AT, 708,252,175, 30 m) and survive JOBS_FIGHT_S (60) s; entering the area there sets
  off a catcher boss trap at JOBS_CATCHER (728,252.5,159.8).
- stage 2: reach `camp` (JOBS_CAMP, 1370,216,150, 40 m) and survive JOBS_MULES_S (60) s; entering the camp's area sets
  off a MULE trap (2 at JOBS_MULES_AT, 1330,216,150).
s0 loads it with `puppet.job load convoy coop`, s1 too; s0 says `go` (the countdown through the relay). s0 goes to the
trap's area, s1 stays at the start (60 m from the catcher). Then both go to the camp, s1 first.

PASS (each a require): both running in one convoy; s0 posts `catcherat` and offers its fight; s1 hears of the trap
(`JOB trap boss_trap (from the convoy)`), posts no `catcherat` and joins s0's fight as a visitor; at stage 1's end both
post `catcherat_end 101` (s0 its fight, s1 the copy it shows); at the camp both post `mulereinforce 2 1330 216 150`
(s1's `(from the convoy)`) and both report `JOB trap mulereinforce ran`; at stage 2's end both post `mulerelease 0`;
both `JOB result finished`; both alive. Saves compared and slots verified by the standard ending."""
from feature_smoke import entry
entry('jobconvoy', __doc__, __file__)
import json
import os
import re
import time
import traceback
from pathlib import Path
from group_live import Live, in_world, until
live = Live('jobconvoy', __import__('sys').argv[1], 47985)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.since


def point(name, default):
    return [float(v) for v in os.environ.get(name, default).split(',')]


BT, TRAP_AT, CATCHER = point('JOBS_BT', '668,252,175'), point('JOBS_TRAP_AT', '708,252,175'), point('JOBS_CATCHER', '728,252.5,159.8')
CAMP, MULES_AT = point('JOBS_CAMP', '1370,216,150'), point('JOBS_MULES_AT', '1330,216,150')
FIGHT_S, MULES_S = int(os.environ.get('JOBS_FIGHT_S', '60')), int(os.environ.get('JOBS_MULES_S', '60'))


def presence(game):
    """A place in the game's axes (x, y on the ground, z up) in the job's presence axes (x, y up, z), quarter metres."""
    q = lambda v: round(v * 4) / 4
    return [q(game[0]), q(game[2]), q(game[1])]


def convoy_job():
    return dict(format=1, name='Smoke convoy traps', text='The kit smoke: a convoy whose traps reach both players.', modes=['coop'],
                team=dict(min=2, max=8), start=dict(at=presence(BT), radius=15, countdown=True),
                checkpoints=[dict(id='bt', at=presence(TRAP_AT), radius=30, name='Trap'), dict(id='camp', at=presence(CAMP), radius=40, name='Camp')],
                areas=[dict(id='a1', circle=dict(at=presence(TRAP_AT), radius=30)), dict(id='a2', circle=dict(at=presence(CAMP), radius=40))],
                stages=[dict(id='s1', objectives=[dict(reach=['bt']), dict(survive=dict(seconds=FIGHT_S))]),
                        dict(id='s2', objectives=[dict(reach=['camp']), dict(survive=dict(seconds=MULES_S))])],
                triggers=[dict(id='t1', when=dict(enter='a1'), do=[dict(message='A catcher is coming.'), dict(boss_trap=dict(boss='catcher', at=presence(CATCHER)))]),
                          dict(id='t2', when=dict(enter='a2'), do=[dict(message='MULEs!'), dict(mule_trap=dict(count=2, at=presence(MULES_AT)))])])


def configure(c, slot):
    c.update(jobs=True, job_actions='boss')
    if slot == 0:
        c.update(host_fights=True)
    else:
        c.update(join_fights=True)


def write_jobs():
    for m in mods:
        folder = Path(m).parent / 'jobs'; folder.mkdir(exist_ok=True)
        tmp = folder / 'convoy.tmp'; tmp.write_text(json.dumps(convoy_job())); tmp.replace(folder / 'convoy.dsjob.json')


def goto(slot, at):
    ds(slot, 'cmd', 'puppet.ride', 'goto', *(f'{v:g}' for v in at))


def both(text, seconds):
    return until(lambda: all(text in log(s) for s in (0, 1)), seconds)


def there(seconds=240):
    """Both games in the world again after a jump across areas: what each of them said on the way, with the seconds. A player who
    travels right after a fight must come out of it, and the next jump is refused until he has."""
    began, said, done = time.monotonic(), [[], []], [None, None]
    while None in done and time.monotonic() - began < seconds:
        for slot in (0, 1):
            if done[slot] is not None:
                continue
            state = live.ui(slot)[:160]; at = round(time.monotonic() - began, 1)
            if not said[slot] or said[slot][-1][1] != state:
                said[slot].append((at, state))
            if at > 5 and in_world(state) and 'Setup' not in state:
                done[slot] = at
        time.sleep(1)
    jump = dict(there_after=done, states=said, waits=[re.findall(r'^SETUP [^\n]*', log(s), re.M)[-8:] for s in (0, 1)])
    if None in done:   # what it looks like, and whether he can walk in it
        jump['pictures'] = live.pictures('stuck')
        place = lambda: (re.findall(r'^UI state: [^\n]*', live.ui(0)) or [''])[0][:80]
        jump['before'] = place(); ds(0, 'pad', 'key W 3000', 'wait 500'); jump['after'] = place()
        jump['walked'] = live.pictures('stuck-walked')
    report.setdefault('jumps', []).append(jump)
    return None not in done


try:
    live.setup(configure, ('--fight-visitors', '8'), before_launch=write_jobs)
    for slot in (0, 1):
        ds(slot, 'cmd', 'puppet.ride', 'on')
    time.sleep(3)
    goto(0, BT); goto(1, (BT[0] + 6, BT[1] + 6, BT[2]))
    time.sleep(20)
    for slot in (0, 1):
        ds(slot, 'cmd', 'puppet.cargo', 'rain', '900')
    live.require('bt_area_active_both', until(lambda: all(live.reader(s, 'bt_areas') > 0 for s in (0, 1)), 90))
    for slot in (0, 1):
        ds(slot, 'cmd', 'puppet.job', 'load', 'convoy', 'coop')
    live.require('both_ready', both('JOB state loaded -> ready', 30))
    time.sleep(3)   # JobJoin every 2 s: s0 counts s1 at the start
    ds(0, 'cmd', 'puppet.job', 'go')
    live.require('both_running', both('-> running', 30))
    # s0 into the trap's area: its catcher fight, offered; s1 joins it as a visitor, makes no fight of its own.
    goto(0, TRAP_AT)
    live.require('owner_trap_posted', until(lambda: 'JOB action boss_trap -> puppet.cargo catcherat' in log(0), 60))
    live.require('visitor_heard_trap', until(lambda: 'JOB trap boss_trap (from the convoy)' in log(1), 20))
    live.require('owner_offers', until(lambda: 'FIGHT a catcher fight runs here' in log(0), 40))
    live.require('visitor_joins', until(lambda: 'FIGHT joining the fight of player' in log(1), 30))
    check('no_second_fight', 'puppet.cargo catcherat ' not in log(1) and 'FIGHT a catcher fight runs here' not in log(1))
    def fights(s):   # a fight just begun has its record before its catcher (bl70): that is a moment, not an answer
        try: return live.reader(s, 'fights')
        except RuntimeError as e:
            if 'has no entity' not in str(e): raise
    report['fights_mid'] = [until(lambda: fights(s), 20) for s in (0, 1)]
    # Stage 1 ends (survive FIGHT_S): each game ends its part of the fight.
    live.require('owner_fight_cleanup', until(lambda: 'JOB posted puppet.cargo catcherat_end 101' in log(0), FIGHT_S + 30))
    live.require('visitor_copy_cleanup', until(lambda: 'JOB posted puppet.cargo catcherat_end 101' in log(1), 20))
    time.sleep(int(os.environ.get('JOBS_AFTER_S', '60')))   # the game's own end of a catcher fight; less of it: the jump comes in the middle of that
    report['fights_after'] = [live.reader(s, 'fights') for s in (0, 1)]
    # Both to the camp, s1 first: the MULE trap's copy in s1's game too.
    # Both wait 150 m out (inside the 300 m copy range, outside the camp's 40 m area) before either enters.
    goto(0, (CAMP[0] + 150, CAMP[1], CAMP[2])); goto(1, (CAMP[0] + 150, CAMP[1] + 10, CAMP[2])); live.require('both_there', there())
    goto(1, (CAMP[0] + 10, CAMP[1] + 10, CAMP[2])); time.sleep(20)
    goto(0, CAMP)
    # Whoever enters the camp first fires the trap; the other gets the convoy's copy.
    own, copy = 'JOB action mule_trap -> puppet.cargo mulereinforce 2', 'JOB action mule_trap (from the convoy) -> puppet.cargo mulereinforce 2'
    live.require('owner_mules_posted', until(lambda: own in log(0) or own in log(1), 60))
    live.require('visitor_mules_posted', until(lambda: (own in log(0) and copy in log(1)) or (own in log(1) and copy in log(0)), 30))
    live.require('mules_made_both', both('JOB trap mulereinforce ran', 20), essential=False)
    live.require('mules_released_both', both('JOB posted puppet.cargo mulerelease 0', MULES_S + 30))
    live.require('finished_both', both('JOB result finished', 30))
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
    try:
        report['job_lines'] = [[l for l in log(s).splitlines() if l.startswith(('JOB', 'SPAWN', 'FIGHT'))][-40:] for s in (0, 1)]
    except Exception:
        pass
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
