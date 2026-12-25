#!/usr/bin/env python3
"""Strandbox from the air on one copy, by the player's own buttons: F6 leaves Sam's body, the view flies up and looks down,
A places checkpoints where the view meets the ground, one is picked up and dragged, taken back, B returns to Sam.
Usage: probe_strandfly.py TAG [--dry] | --list."""
import math
import os
from probekit import Probe, OUTDOORS

FLY = r'^(STRANDBOX|FLYCAM|PAD) '

# The catalogue by its buttons: open, the shelf, the card, take it. An empty draft opens it by itself: B closes it.
TAKE_PATROL = ('press BACK 120', 'wait 400', 'press LEFT 120', 'wait 300', 'press A 120', 'wait 500')      # from the MULE's own card: the one before it
TAKE_AREA = ('press B 120', 'wait 300', 'key 1 120', 'wait 200', 'press BACK 120', 'wait 400', 'press RIGHT 120', 'wait 200', 'press RIGHT 120', 'wait 200', 'press A 120', 'wait 500')

def start(p):
    p.ride('goto', *OUTDOORS)
    p.shot('before')
    p.command('a new draft (the last one is kept over a restart)', 'puppet.job', ['edit', 'new'], r'^STRANDBOX new', capture=FLY, kind='native', stop=True)
    p.pad('F6: out of the body', 'key F6 250', 'wait 3000', expect=r'^STRANDBOX flying', bad=r'cannot leave Sam|not flying', capture=FLY, stop=True)
    p.shot('flying')

def up(p):
    p.pad('up and look down', 'key E 2500', 'look 0 -1 450', 'wait 1500', capture=FLY)
    p.command('where the view is', 'puppet.flycam', ['status'], r'^FLYCAM status', capture=FLY)
    p.shot('above')

def build(p):
    p.pad('A: a checkpoint', 'press A 150', 'wait 600', expect=r'^STRANDBOX put checkpoint', capture=FLY, stop=True)
    p.pad('on, and another', 'key W 2000', 'press A 150', 'wait 600', expect=r'^STRANDBOX put checkpoint', capture=FLY)
    p.shot('two')
    p.pad('hold A on it and move: a drag', 'hold A 500', 'stick 1 0 1500 A', 'wait 500', expect=r'^STRANDBOX drag end', capture=FLY)
    p.pad('the left stick pressed: undo', 'press LS 150', 'wait 600', expect=r'^STRANDBOX undo', capture=FLY)
    p.pad('area in the hand, placed', 'press RIGHT 150', 'key D 1500', 'press A 150', 'wait 600', expect=r'^STRANDBOX put area', capture=FLY)
    p.shot('built')

def back(p):
    p.pad('F6: back to Sam', 'key F6 150', 'wait 3000', expect=r'^FLYCAM stopped \(back to Sam\)', capture=FLY, stop=True)
    p.sleep(3)
    p.command('Sam after it', 'puppet.flycam', ['status'], r'^FLYCAM status', capture=FLY)
    p.shot('back')
    p.pad('he walks', 'key W 1500', 'wait 500', capture=FLY); p.shot('walks')

def play(p):
    p.pad('F6 again: the same draft from the air', 'key F6 250', 'wait 3000', expect=r'^STRANDBOX flying', capture=FLY)
    p.pad('START: play it, and back to the same view', 'press START 150', 'wait 14000', expect=r'^STRANDBOX dry run: the countdown', capture=r'^(STRANDBOX|FLYCAM|JOB) ')
    p.shot('playing')
    p.command('stop it: back to the same view', 'puppet.job', ['edit', 'back'], r'^STRANDBOX (back|dry run stopped|flying)', capture=r'^(STRANDBOX|JOB) ', kind='native')

def far(p):
    p.pad('F6: up again', 'key F6 250', 'wait 2500', expect=r'^STRANDBOX flying', capture=FLY)
    p.pad('fast and far', 'key E 2000', 'key W+SHIFT 20000', 'wait 4000', capture=FLY)
    p.command('far from Sam, the world loaded there', 'puppet.flycam', ['status'], r'^FLYCAM status', capture=FLY); p.shot('far')
    p.pad('F6: back over all that way', 'key F6 150', 'wait 24000', expect=r'^FLYCAM sam released: the ground under him is back',
          bad=r'^UI state: loading|no longer held', capture=r'^(STRANDBOX|FLYCAM|UI state) ')
    p.command('Sam where he was', 'puppet.flycam', ['status'], r'^FLYCAM status', capture=FLY); p.shot('back-far')

def near(p):
    # A MULE 300 m east of the start, with no trigger of its own: nothing while Sam is at the start, there once he is near.
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=r'^(STRANDBOX|JOB) ', kind='native', **k)
    p.ride('goto', *OUTDOORS)
    job('a new draft', 'new', expect=r'^STRANDBOX new')
    job('a checkpoint behind him', 'put', 'checkpoint', '1145', '149', '395', expect=r'placed checkpoint')
    job('a MULE 300 m east', 'put', 'mule', '1445', '149', '295', expect=r'placed mule')
    job('the dry run', 'dry', expect=r'^JOB state .* -> running', secs=25)
    p.observe('no MULE while he is far', 8, r'^(JOB|SPAWNREG) ', bad=r'spawn mule', idle_ok=True)
    offset = p.mark()
    p.ride('goto', '1290', '295', '165')
    p.observe('near it: the MULE comes', 20, r'^(JOB|SPAWNREG) ', until=r'^SPAWNREG group .* mule ready in', offset=offset)
    p.shot('mule')
    job('the dry run stopped', 'back', expect=r'^STRANDBOX (back|dry run stopped)')

STAGE = r'^(STAGE|STRANDBOX|FLYCAM) '
def stage(p):
    # Structures are really there while the draft is edited: built, copied, turned and deleted by the buttons, gone when the draft closes.
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=STAGE, kind='native', **k)
    p.ride('goto', *OUTDOORS)
    job('a new draft', 'new', expect=r'^STRANDBOX new')
    job('a shelter', 'put', 'shelter', '1150', '149', '275', expect=r'^STAGE o\d+ type 19 asked')
    job('a generator', 'put', 'generator', '1160', '149', '270', expect=r'^STAGE o\d+ type 16 asked')
    job('a watchtower', 'put', 'watchtower', '1140', '149', '265', expect=r'^STAGE o\d+ type 10 asked')
    p.sleep(4)
    p.pad('F6: up', 'key F6 250', 'wait 2500', 'press B 120', 'wait 400', 'key E 1200', 'look 0 -1 150', 'wait 1500', expect=r'^STRANDBOX flying', capture=STAGE); p.shot('stage')
    job('choose the shelter', 'sel', 'o1')
    p.pad('RB: turned', 'press RB 120', 'wait 2500', expect=r'^STAGE o1 type 19 asked', capture=STAGE)
    p.pad('Y: a copy where the view points', 'press Y 120', 'wait 2500', expect=r'^STAGE o\d+ type 19 asked', capture=STAGE); p.shot('copy')
    p.pad('X: the copy deleted', 'press X 120', 'wait 2500', expect=r'^STAGE record \d+ taken down', capture=STAGE)
    p.pad('Back: the next shelf', 'press BACK 120', 'wait 1500', capture=STAGE); p.shot('shelf')
    p.pad('F6: back', 'key F6 150', 'wait 2500', capture=STAGE); p.shot('stage-ground')
    job('the draft closed: all of it gone', 'close', expect=r'^STAGE record \d+ taken down'); p.sleep(4); p.shot('stage-gone')

CARGO = r'^(JOBCARGO|STRANDBOX|JOB) '
def cargo(p):
    # The whole of a delivery made from the air: a delivery point and a crate placed by the buttons, played, picked up, brought there, gone.
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=CARGO, kind='native', **k)
    def placed(rec):
        import re
        m = re.search(r'put \S+ (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)', '\n'.join(rec['lines'])); return m.groups() if m else ('0', '0', '0')
    p.ride('goto', *OUTDOORS)
    job('a new draft', 'new', expect=r'^STRANDBOX new')
    p.pad('F6: up, looking down', 'key F6 250', 'wait 2500', 'press B 120', 'wait 400', 'key E 1500', 'look 0 -1 450', 'wait 1500', expect=r'^STRANDBOX flying', capture=CARGO, stop=True)
    end, _ = p.pad('right: the delivery point, placed', 'key D 1500', 'key 2 120', 'wait 400', 'press A 150', 'wait 800', expect=r'^STRANDBOX put finish', capture=CARGO, stop=True)
    crate, _ = p.pad('Back: the cargo shelf; a crate placed', 'key W 1500', 'key 3 120', 'wait 400', 'press A 150', 'wait 800', expect=r'^STRANDBOX put resins_small', capture=CARGO, stop=True)
    p.shot('cargo-air')
    p.pad('F6: back to Sam', 'key F6 150', 'wait 3000', capture=CARGO)
    offset = p.mark(); job('the dry run: the crate comes', 'dry', expect=r'^JOBCARGO 1 of 1 there', secs=30)
    p.observe('under way', 15, CARGO, until=r'^JOB state held -> running', offset=offset)
    import re
    p.sleep(3); m = re.findall(r'^JOBCARGO o1 lies at (\S+) (\S+) (\S+)', p.log()[offset:], re.M); x, y, z = m[-1] if m else ('0', '0', '0')
    for k, (dx, dy, h) in enumerate(((-.9, 0, 0), (.9, 0, 180), (0, -.9, 90), (0, .9, 270))):   # the hand-over run's four sides
        p.ride('place', str(float(x) + dx), str(float(y) + dy), str(float(z) + .1), str(h)); p.sleep(3)
        p.command('where Sam is', 'puppet.flycam', ['status'], r'^FLYCAM status', capture=FLY); p.shot('cargo-crate%d' % k)
        rec, _ = p.pad('E: picked up', 'tap C', 'wait 1500', 'tap C', 'wait 2500', 'tap E 200', 'wait 3000', expect=r'^JOBCARGO 1 of 1 there, 1 carried', capture=CARGO)
        if rec['verdict'] == 'ok': break
    p.shot('cargo-carried')
    offset = p.mark(); x, y, z = placed(end); p.ride('goto', x, z, str(float(y) + 1))
    p.observe('brought there: the job is done and the crate is gone', 15, CARGO, until=r'^JOBCARGO record \d+ taken away', offset=offset); p.shot('cargo-done')

def car(p):
    # A truck placed from the air stands there when the job runs; he gets in, drives, gets out, and it goes with the job.
    import re
    show = r'^(JOBVEHICLE|STRANDBOX|JOB|RIDE) '
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    p.ride('goto', *OUTDOORS)
    job('a new draft', 'new', expect=r'^STRANDBOX new')
    p.pad('F6: up, looking down', 'key F6 250', 'wait 2500', 'press B 120', 'wait 400', 'key E 1500', 'look 0 -1 450', 'wait 1500', expect=r'^STRANDBOX flying', capture=show, stop=True)
    p.pad('a checkpoint', 'key D 2500', 'press A 150', 'wait 800', expect=r'^STRANDBOX put checkpoint', capture=show, stop=True)
    rec, _ = p.pad('Back twice: vehicles; the truck', 'key W 3500', 'key 7 120', 'wait 400', 'press A 150', 'wait 800', expect=r'^STRANDBOX put truck', capture=show, stop=True)
    p.shot('car-air')
    p.pad('F6: back to Sam', 'key F6 150', 'wait 3000', capture=show)
    job('the dry run: the truck comes', 'dry', expect=r'^JOBVEHICLE o\d+ stands there', secs=40); p.shot('car-there')
    m = re.search(r'put truck (\S+) (\S+) ([\d.-]+)', '\n'.join(rec['lines'])); x, z, y = (float(v) for v in m.groups()) if m else (0, 0, 0)
    for dx, h in ((-2.4, 0), (2.4, 180)):
        p.ride('place', str(x + dx), str(y + .8), str(z + .5), str(h)); p.sleep(2)
        got, _ = p.pad('F: in', 'key F 300', 'wait 9000', expect=r'^RIDE local kind=2', capture=show)
        if got['verdict'] == 'ok': break
    p.shot('car-in')
    p.pad('driven', 'key W 5000', 'key S 1500', 'wait 1500', capture=show); p.shot('car-driven')
    p.pad('F: out', 'key F 300', 'wait 6000', expect=r'^RIDE local kind=0', capture=show)
    job('the job stopped: the truck goes', 'back', expect=r'^JOBVEHICLE o\d+ taken away', secs=20); p.sleep(2); p.shot('car-gone')

def loop(p):
    # Fly, build, play it to its end, and be back in the same view; the shelter stands all along, once.
    import re
    show = r'^(STAGE|FLYCAM|STRANDBOX|JOB) '
    p.ride('goto', *OUTDOORS)
    p.command('a new draft', 'puppet.job', ['edit', 'new'], r'^STRANDBOX new', capture=show, kind='native')
    p.command('a shelter', 'puppet.job', ['edit', 'put', 'shelter', '1160', '149', '275'], r'^STAGE o\d+ type 19 asked', capture=show, kind='native')
    p.pad('F6: up', 'key F6 250', 'wait 2500', 'press B 120', 'wait 400', 'key E 1500', 'look 0 -1 450', 'wait 1500', expect=r'^STRANDBOX flying', capture=show, stop=True)
    rec, _ = p.pad('a checkpoint', 'key D 3000', 'press A 150', 'wait 800', expect=r'^STRANDBOX put checkpoint', capture=show, stop=True); p.shot('loop-air')
    p.command('the view before', 'puppet.flycam', ['status'], r'^FLYCAM status', capture=FLY)
    offset = p.mark(); p.pad('START: play', 'press START 150', 'wait 12000', expect=r'^JOB state held -> running', capture=show); p.shot('loop-playing')
    m = re.search(r'put checkpoint (\S+) (\S+) ([\d.-]+)', '\n'.join(rec['lines'])); x, z, y = m.groups() if m else ('0', '0', '0')
    offset = p.mark(); p.ride('goto', x, y, str(float(z) + 1))
    p.observe('finished: back in the air by itself', 25, show, until=r'^STRANDBOX flying', offset=offset); p.sleep(3); p.shot('loop-back')
    p.command('the view after', 'puppet.flycam', ['status'], r'^FLYCAM status', capture=FLY)
    p.pad('F6: down', 'key F6 150', 'wait 4000', capture=show); p.shot('loop-down')
    p.command('closed: the shelter goes', 'puppet.job', ['edit', 'close'], r'^STAGE record \d+ taken down', capture=show, kind='native')

def link(p):
    # An area chosen, an enemy pointed at, Y: the enemy comes when he enters the area, not when he is near.
    show = r'^(STRANDBOX|JOB|SPAWNREG) '
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    p.ride('goto', *OUTDOORS)
    job('a new draft', 'new', expect=r'^STRANDBOX new')
    job('a checkpoint', 'put', 'checkpoint', '1145', '149', '395', expect=r'placed checkpoint')
    p.pad('F6: up, looking down', 'key F6 250', 'wait 2500', 'press B 120', 'wait 400', 'key E 2500', 'look 0 -1 450', 'wait 1500', expect=r'^STRANDBOX flying', capture=show, stop=True)
    p.pad('the shelf of enemies: a MULE placed', 'key W 1500', 'key 8 120', 'wait 300', 'press A 150', 'wait 800', expect=r'^STRANDBOX put ', capture=show, stop=True)
    area, _ = p.pad('back to the job shelf: an area', 'key D 2500', *TAKE_AREA, 'press A 150', 'wait 800', expect=r'^STRANDBOX put area', capture=show, stop=True)
    p.pad('over the enemy again', 'key A 2500', 'wait 800', capture=show); p.shot('link-aim')
    p.pad('Y: linked', 'press Y 150', 'wait 1200', expect=r'^STRANDBOX link \S+: it comes when someone gets here', capture=show); p.shot('linked')
    p.pad('F6: down', 'key F6 150', 'wait 3000', capture=show)
    import re
    m = re.search(r'put area (\S+) (\S+) ([\d.-]+)', '\n'.join(area['lines'])); x, z, y = m.groups() if m else ('0', '0', '0')
    job('the dry run', 'dry', expect=r'^JOB state .* -> running', secs=25)
    p.observe('no MULE while he is outside, though it is near', 8, show, bad=r'spawn mule|SPAWNREG group', idle_ok=True)
    offset = p.mark(); p.ride('goto', x, y, str(float(z) + 1))
    p.observe('in the area: the MULE comes', 20, show, until=r'^SPAWNREG group .* mule ready in', offset=offset); p.shot('link-came')
    job('the dry run stopped', 'back', expect=r'^STRANDBOX (back|dry run stopped)')
    job('closed', 'close')

def real_keys(p, *steps):
    # The text box reads the window's own messages, as a player's keyboard sends them: SendInput, only with the game in front.
    import os
    if p.dry: return
    os.environ['DS_REAL_KEYS'] = '1'
    try: print('   keys:', str(p.ds('keys', *steps))[-160:])
    finally: os.environ.pop('DS_REAL_KEYS', None)

def words(p):
    # A patrol route drawn from a MULE, a message placed and typed, the job named; he walks the route, the message is shown, the job is saved.
    show = r'^(STRANDBOX|JOB|SPAWNREG) '
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    p.ride('goto', *OUTDOORS)
    job('a new draft', 'new', expect=r'^STRANDBOX new')
    p.pad('F6: up, looking down', 'key F6 250', 'wait 2500', 'press B 120', 'wait 400', 'key E 2500', 'look 0 -1 450', 'wait 1500', expect=r'^STRANDBOX flying', capture=show, stop=True)
    p.pad('a MULE', 'key W 1200', 'key 8 120', 'wait 300', 'press A 150', 'wait 800', expect=r'^STRANDBOX put mule', capture=show, stop=True)
    p.pad('the patrol point in the hand, three of them', *TAKE_PATROL, 'key D 700', 'press A 150', 'wait 500', 'key W 700', 'press A 150', 'wait 500', 'key A 700', 'press A 150', 'wait 800',
          expect=r'^STRANDBOX put patrol .*r1\.3', capture=show); p.shot('words-route')
    p.pad('a message where the view is', 'key 5 120', 'wait 300', 'key S 2500', 'press A 150', 'wait 800', expect=r'^STRANDBOX writing: Message', capture=show)
    real_keys(p, 'tap:W:60', 'tap:A:60', 'tap:S:60', 'tap:D:60', 'wait:400'); p.shot('words-typing')
    offset = p.mark(); real_keys(p, 'tap:ENTER:60', 'wait:600'); p.observe('Enter keeps it', 6, show, until=r'^STRANDBOX write: message: wasd', offset=offset); p.shot('words-message')
    job('a checkpoint', 'put', 'checkpoint', '1145', '149', '395'); job('the job named', 'name', 'Probe', 'walk'); p.pad('F6: down, saved', 'key F6 150', 'wait 3000', expect=r'^STRANDBOX save: ', capture=show)
    job('the dry run', 'dry', expect=r'^SPAWNREG group .* mule ready in', secs=30); p.sleep(12); p.shot('words-walks')
    job('stopped', 'back'); job('closed', 'close')

def match(p):
    # A match made from the air: a storm over a capture zone, first to a number of points.
    show = r'^(STRANDBOX|JOB|JOBSKY|ENVIRONMENT) '
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    look = lambda what: p.command(what, 'puppet.environment', ['read'], r'^ENVIRONMENT ', capture=show)
    p.ride('goto', *OUTDOORS); look('the hour and weather before'); p.shot('match-before')
    job('a new draft', 'new', expect=r'^STRANDBOX new')
    p.pad('F6: up, looking down', 'key F6 250', 'wait 2500', 'press B 120', 'wait 400', 'key E 2500', 'look 0 -1 450', 'wait 1500', expect=r'^STRANDBOX flying', capture=show, stop=True)
    zone, _ = p.pad('the next shelf: a capture zone', 'key D 2500', 'key 4 120', 'wait 300', 'press A 150', 'wait 800', expect=r'^STRANDBOX put capture', capture=show, stop=True); p.shot('match-zone')
    job('a storm over it', 'put', 'storm', '1145', '149', '295', expect=r'^JOBSKY storm')
    p.sleep(8); p.shot('match-storm'); look('the hour and weather now')
    p.pad('F6: down', 'key F6 150', 'wait 4000', capture=show); p.shot('match-ground')
    job('the match', 'dry', expect=r'^JOB state held -> running', secs=30)
    import re
    m = re.search(r'put capture (\S+) (\S+) ([\d.-]+)', '\n'.join(zone['lines'])); x, z, y = m.groups() if m else ('0', '0', '0')
    p.ride('goto', x, y, str(float(z) + 1)); p.sleep(12); p.shot('match-holding'); p.command('the points', 'puppet.job', ['status'], r'^JOB ', capture=show)
    offset = p.mark(); p.observe('first to 100: it ends', 110, show, until=r'^JOB state running -> finished', offset=offset); p.shot('match-won'); p.sleep(4)
    job('closed', 'close'); p.sleep(3); look('the weather after'); p.shot('match-after')

def boss(p):
    # A titan placed from the air in a points match: it comes when Sam is near, fights, and goes with the job.
    show = r'^(STRANDBOX|JOB|SPAWNREG) '
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    p.ride('goto', *OUTDOORS)
    job('a new draft', 'new', expect=r'^STRANDBOX new'); job('a points match', 'put', 'points')
    p.pad('F6: up, looking down', 'key F6 250', 'wait 2500', 'press B 120', 'wait 400', 'key E 2500', 'look 0 -1 450', 'wait 1500', expect=r'^STRANDBOX flying', capture=show, stop=True)
    p.pad('the last shelf: a titan', 'key W 3000', 'key 9 120', 'wait 300', 'press A 150', 'wait 800', expect=r'^STRANDBOX put titan', capture=show, stop=True); p.shot('boss-air')
    p.pad('F6: down', 'key F6 150', 'wait 3000', capture=show)
    offset = p.mark(); job('the match', 'dry', expect=r'^JOB state held -> running', secs=30)
    p.observe('the titan comes', 90, show, until=r'^SPAWNREG group .* titan ready in', offset=offset); p.sleep(3); p.shot('boss-there'); p.sleep(8); p.shot('boss-fight')
    job('stopped: it goes', 'back'); p.sleep(4); p.shot('boss-gone'); job('closed', 'close')

def ui(p):
    # The creator's screens in the game: the catalogue that opens on an empty draft, a whole job placed, settings, rules, search.
    show = r'^(STRANDBOX|OVERLAY|JOB) '
    p.ride('goto', *OUTDOORS)
    p.command('a new draft', 'puppet.job', ['edit', 'new'], r'^STRANDBOX new', capture=show, kind='native')
    p.pad('F6: the catalogue by itself', 'key F6 250', 'wait 3000', expect=r'^STRANDBOX flying', capture=show, stop=True); p.shot('ui-begin')
    p.pad('along the cards and the shelves', 'press RIGHT 120', 'wait 200', 'press RIGHT 120', 'wait 300', capture=show); p.shot('ui-capture')
    p.pad('the capture match taken', 'press A 150', 'wait 600', 'key E 2500', 'look 0 -1 330', 'key W 1500', 'wait 1000', capture=show); p.shot('ui-ghost')
    p.pad('placed, all of it', 'press A 150', 'wait 3500', expect=r'^STRANDBOX set minutes 10', bad=r': refused', capture=show, stop=True); p.shot('ui-placed')
    p.pad('the rules', 'press UP 150', 'wait 300', 'press DOWN 150', 'wait 800', capture=show); p.shot('ui-rules')
    p.pad('two teams', 'press DOWN 150', 'wait 300', 'press RIGHT 150', 'wait 600', expect=r'^STRANDBOX set teams 2', capture=show)
    p.pad('done; the bosses by shelf', 'press B 120', 'wait 300', 'press BACK 120', 'wait 300', *['press LB 120', 'wait 200'] * 2, 'wait 500', capture=show); p.shot('ui-bosses')
    p.pad('closed; a MULE', 'press B 120', 'wait 300', 'key 8 120', 'key D 1500', 'press A 150', 'wait 600', expect=r'^STRANDBOX put mule', capture=show)
    p.pad('its settings: more of them, tougher', 'press RIGHT 120', 'wait 200', 'press RIGHT 120', 'wait 200', *['press DOWN 120', 'wait 150'] * 3, *['press RIGHT 120', 'wait 150'] * 3, 'wait 600', expect=r'^STRANDBOX set opt.', capture=show); p.shot('ui-mule')
    p.pad('undo, three times', *['press LS 120', 'wait 300'] * 3, expect=r'^STRANDBOX undo', capture=show)
    offset = p.mark(); p.pad('played', 'press B 120', 'wait 300', 'press START 150', 'wait 14000', expect=r'^JOB state held -> running', capture=show); p.shot('ui-playing')
    p.command('stopped', 'puppet.job', ['edit', 'back'], r'^STRANDBOX (back|dry run stopped|flying)', capture=show, kind='native')
    p.command('closed', 'puppet.job', ['edit', 'close'], r'^STRANDBOX close', capture=show, kind='native'); p.sleep(2); p.shot('ui-hud-back')

def mouse(p):
    # The catalogue as a player with a mouse has it: letters search, the pointer finds a card, a click takes it (real input).
    show = r'^(STRANDBOX|OVERLAY) '
    p.ride('goto', *OUTDOORS)
    p.command('a new draft', 'puppet.job', ['edit', 'new'], r'^STRANDBOX new', capture=show, kind='native')
    p.pad('F6', 'key F6 250', 'wait 3000', expect=r'^STRANDBOX flying', capture=show, stop=True)
    real_keys(p, 'tap:W:60', 'tap:A:60', 'wait:700'); p.shot('mouse-search')
    real_keys(p, 'tap:BACK:60', 'tap:BACK:60', 'wait:300', 'look:-150:-230', 'wait:500'); p.shot('mouse-pointer')
    real_keys(p, 'click:L:80', 'wait:700'); p.shot('mouse-taken')
    offset = p.mark(); real_keys(p, 'look:0:260', 'wait:500', 'click:L:80', 'wait:1500'); p.observe('the race placed by a click', 5, show, until=r'^STRANDBOX set mode race', bad=r'placed checkpoint \(c7\)', offset=offset); p.shot('mouse-race')
    offset = p.mark(); real_keys(p, 'tap:TAB:60', 'wait:500', 'tap:54:60', 'tap:49:60', 'tap:54:60', 'wait:300', 'tap:ENTER:300', 'wait:900'); p.observe('Enter takes the titan, and does not play', 3, show, bad=r'^STRANDBOX (dry|put)', offset=offset, idle_ok=True); p.shot('mouse-enter')
    p.pad('up, looking down', 'key E 2000', 'look 0 -1 330', 'wait 800', capture=show); p.shot('mouse-before-digits')
    real_keys(p, 'tap:34:80', 'wait:900', 'tap:33:80', 'wait:900', 'tap:31:80', 'wait:900'); p.shot('mouse-digits')
    p.pad('the same digits by the pad script', 'key 4 80', 'wait 900', 'key 3 80', 'wait 900', 'key 1 80', 'wait 900', capture=show); p.shot('mouse-digits-script')
    offset = p.mark(); real_keys(p, 'click:L:80', 'wait:1200'); p.observe('a click places it', 5, show, until=r'^STRANDBOX put ', offset=offset); p.shot('mouse-placed')
    p.command('closed', 'puppet.job', ['edit', 'close'], r'^STRANDBOX close', capture=show, kind='native')

def own(p):
    # Several things chosen at once and joined, kept as a thing of the player's own, taken from its shelf and put down elsewhere, forgotten.
    show = r'^(STRANDBOX|STAGE) '
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    p.ride('goto', *OUTDOORS)
    job('a new draft', 'new', expect=r'^STRANDBOX new')
    job('two MULEs', 'put', 'mule', '1150', '149', '305', '2', expect=r'placed mule'); job('a shelter', 'put', 'shelter', '1160', '149', '300', expect=r'placed shelter'); job('nothing chosen', 'sel', 'none')
    p.pad('F6: up, looking down', 'key F6 250', 'wait 2500', 'key E 2500', 'look 0 -1 450', 'wait 1500', expect=r'^STRANDBOX flying', capture=show, stop=True); p.shot('own-air')
    p.pad('V, further and further: all around is chosen', *['key V 120', 'wait 500'] * 3, expect=r'^STRANDBOX selnear .*2 chosen', capture=show); p.shot('own-chosen')
    p.pad('J: joined', 'key J 120', 'wait 600', expect=r'^STRANDBOX group: grouped 2 things', capture=show)
    p.pad('K: a name is asked', 'key K 120', 'wait 800', capture=show); p.shot('own-name')
    offset = p.mark(); real_keys(p, *(f'tap:{ord(c):x}:60' for c in 'CAMP'), 'wait:300', 'tap:ENTER:60', 'wait:800'); p.observe('kept', 6, show, until=r'^STRANDBOX kept camp', offset=offset)
    p.pad('done with it; elsewhere', 'press B 120', 'wait 300', 'key D 3000', 'wait 500', 'press BACK 120', 'wait 700', capture=show)
    real_keys(p, *(f'tap:{ord(c):x}:60' for c in 'CAMP'), 'wait:500'); p.shot('own-shelf')
    p.pad('taken and put down', 'press A 150', 'wait 700', 'press A 150', 'wait 2500', expect=r'^STRANDBOX put kit:camp .*placed camp', bad=r': refused', capture=show); p.shot('own-placed')
    p.pad('forgotten', 'press B 120', 'wait 300', 'press BACK 120', 'wait 700', 'press X 150', 'wait 400', 'press X 150', 'wait 700', expect=r'^STRANDBOX forgot camp', capture=show)
    p.pad('F6: down', 'press B 120', 'wait 300', 'key F6 150', 'wait 3000', capture=show); job('closed', 'close')

def view(p):
    # From above over the whole job and back; one thing after another; a test in which nothing hurts him.
    show = r'^(STRANDBOX|JOB|GODMODE) '
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    p.ride('goto', *OUTDOORS)
    job('a new draft', 'new', expect=r'^STRANDBOX new')
    for what, x, y in (('checkpoint', '1145', '205'), ('capture', '1195', '245'), ('mule', '1105', '165'), ('truck', '1155', '285')): job(what, 'put', what, x, '146', y, expect=r'placed ')
    job('nothing chosen', 'sel', 'none')
    p.pad('F6: up', 'key F6 250', 'wait 2500', 'key E 1200', 'wait 500', expect=r'^STRANDBOX flying', capture=show, stop=True); p.shot('view-before')
    p.pad('M: from above', 'key M 120', 'wait 6000', expect=r'^STRANDBOX view from above', capture=show); p.shot('view-above')
    p.pad('M: back', 'key M 120', 'wait 2500', expect=r'^STRANDBOX view back', capture=show); p.shot('view-back')
    job('the truck chosen', 'sel', 'o2')
    p.pad('PgUp: the one before', 'key PGUP 120', 'wait 2500', expect=r'^STRANDBOX view to ', capture=show); p.shot('view-thing')
    job('nothing chosen', 'sel', 'none'); job('unhurt while he tries it', 'set', 'unhurt', '1', expect=r'nothing hurts you')
    p.pad('Enter: tried', 'press START 200', 'wait 14000', expect=r'^STRANDBOX unhurt: yes', capture=show); p.shot('view-unhurt')
    p.pad('F6: over', 'key F6 200', 'wait 5000', expect=r'^STRANDBOX unhurt over: ', capture=show)
    p.pad('F6: down', 'key F6 150', 'wait 3000', capture=show); job('closed', 'close')

def here(p):
    # Ctrl and Enter: the test begins at the point aimed at, with what lies before it done; F6 ends it at once and he is back in the same view.
    show = r'^(STRANDBOX|JOB|FLYCAM) '
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    p.ride('goto', *OUTDOORS)
    job('a new draft', 'new', expect=r'^STRANDBOX new')
    for i, y in enumerate(('345', '395', '205')): job(f'checkpoint {i + 1}', 'put', 'checkpoint', '1145', '149', y, expect=r'placed checkpoint')
    job('nothing chosen', 'sel', 'none')
    p.pad('F6: up, over the way', 'key F6 250', 'wait 2500', 'key E 2500', 'look 0 -1 450', 'key D 3000', 'wait 1500', expect=r'^STRANDBOX flying', capture=show, stop=True); p.shot('here-air')
    p.pad('Ctrl and Enter: from here', 'key CTRL+ENTER 200', 'wait 15000', expect=r'^JOB state held -> running', capture=show); p.shot('here-playing')
    p.command('where Sam is', 'puppet.flycam', ['status'], r'^FLYCAM status', capture=FLY)
    offset = p.mark(); p.pad('F6: the test ends', 'key F6 200', 'wait 6000', expect=r'^STRANDBOX the player ended the dry run', capture=show)
    p.observe('back in the air', 8, show, until=r'^STRANDBOX flying', offset=offset); p.shot('here-back')
    p.pad('F6: down', 'key F6 150', 'wait 3000', capture=show); job('closed', 'close')

def edits(p):
    # Undo and redo, a thing's own name, a point of a route moved, only the chosen enemies tried in a job that is not ready, and a new job with nothing left of the old one.
    show = r'^(STRANDBOX|JOB|SPAWNREG|SCENERY|STAGE) '
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    p.ride('goto', *OUTDOORS)
    job('a new draft', 'new', expect=r'^STRANDBOX new')
    job('a MULE', 'put', 'mule', '1145', '149', '235', expect=r'placed ')
    for i, (x, y) in enumerate((('1165', '235'), ('1165', '255'))): job(f'point {i + 1} of its route', 'put', 'patrol', x, '149', y, expect=r'put patrol|placed ')
    job('a point of the route chosen', 'sel', 'r1.2'); job('and moved', 'moveto', '1130', '149', '262')
    job('a titan far off', 'put', 'titan', '1245', '149', '330', expect=r'placed '); job('the MULE chosen', 'sel', 'o1'); job('its own name', 'write', 'Night watch')
    p.pad('F6: up', 'key F6 250', 'wait 2500', 'key E 1500', 'look 0 -1 250', 'wait 800', expect=r'^STRANDBOX flying', capture=show, stop=True); p.shot('edits-route')
    p.pad('undo', 'key BACK 120', 'wait 500', expect=r'^STRANDBOX undo', capture=show); p.pad('redo', 'key CTRL+Y 150', 'wait 500', expect=r'^STRANDBOX redo', capture=show)
    job('the MULE chosen again', 'sel', 'o1')
    offset = p.mark(); p.pad('Ctrl and Enter: only this one', 'key CTRL+ENTER 200', 'wait 9000', expect=r'^JOB state held -> running', capture=show)
    p.observe('the MULE comes, the titan does not', 25, show, until=r'^SPAWNREG group .* mule ready in', bad=r'titan', offset=offset); p.sleep(5); p.shot('edits-only')
    p.pad('F6: over, back in the air', 'key F6 200', 'wait 6000', expect=r'^STRANDBOX (flying|the player ended)', capture=show); p.shot('edits-back')
    p.pad('F6: down', 'key F6 150', 'wait 3500', capture=show)
    job('a new job', 'new', expect=r'^STRANDBOX new'); p.sleep(6); p.shot('edits-empty')
    job('closed', 'close', stop=False)

def pad(p):
    # A controller only: a whole job placed, the shelf Save and share, a name chosen among the ready ones, saved under it.
    show = r'^(STRANDBOX|FLYCAM) '
    p.ride('goto', *OUTDOORS)
    p.command('a new draft', 'puppet.job', ['edit', 'new'], r'^STRANDBOX new', capture=FLY, kind='native', stop=True)
    p.pad('both sticks pressed: the catalogue is open by itself', 'hold LS+RS 250', 'wait 3000', expect=r'^STRANDBOX flying', capture=show, stop=True); p.shot('pad-open')
    p.pad('the capture match taken and placed', 'press RIGHT 120', 'wait 200', 'press RIGHT 120', 'wait 300', 'press A 150', 'wait 600', 'key E 2500', 'look 0 -1 330', 'wait 1000', 'press A 150', 'wait 3000',
          expect=r'^STRANDBOX set minutes 10', capture=show, stop=True)
    p.pad('Back, LB: the last shelf', 'press BACK 120', 'wait 500', *('press LB 120', 'wait 300') * 2, 'wait 400', capture=show); p.shot('pad-shelf')
    p.pad('the third card: save', 'press RIGHT 120', 'wait 200', 'press RIGHT 120', 'wait 300', 'press A 150', 'wait 900', expect=r'^STRANDBOX writing: Name of the job', capture=show, stop=True); p.shot('pad-name')
    p.pad('two names further, and keep it', 'press DOWN 120', 'wait 300', 'press DOWN 120', 'wait 500', capture=show); p.shot('pad-another')
    p.pad('A keeps it', 'press A 150', 'wait 1500', expect=r'^STRANDBOX write: the job is named \w+ battle', capture=show); p.shot('pad-saved')
    p.pad('to the last of the saved ones, X once: nothing goes', 'press BACK 120', 'wait 500', *('press LB 120', 'wait 300') * 2, *('press DOWN 120', 'wait 200') * 6, 'press X 120', 'wait 700', capture=show, bad=r'^STRANDBOX deleted'); p.shot('pad-once')
    p.pad('X again: it is gone from the shelf', 'press X 120', 'wait 900', expect=r'^STRANDBOX deleted draft-', capture=show); p.shot('pad-gone')
    p.pad('B twice: the catalogue, then down', 'press B 150', 'wait 600', 'press B 150', 'wait 3000', expect=r'^FLYCAM stopped \(back to Sam\)', capture=show); p.command('closed', 'puppet.job', ['edit', 'close'], r'^STRANDBOX close', capture=FLY, kind='native')

def stand(p):
    # Where the members of a group stand: five MULEs side by side 4 m apart, six on a circle of 12 m (their distance was ignored once), six soldiers in rows.
    import json, math, re
    show = r'^(STRANDBOX|JOB) '
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    p.ride('goto', *OUTDOORS)
    job('a new draft', 'new', expect=r'^STRANDBOX new'); job('a checkpoint far off', 'put', 'checkpoint', '1145', '149', '495', expect=r'placed checkpoint')
    groups = (('mule', 5, 4, 'line', '1100', '340'), ('mule', 6, 12, None, '1145', '360'), ('soldier', 6, 5, 'grid', '1190', '340'))
    for kind, count, size, how, x, y in groups:
        job(f'{count} {kind}, {how or "circle"} {size}', 'put', kind, x, '149', y, expect=rf'placed {kind}')
        for line in (('count', count), ('size', size), ('behaviour', 'hold'), ('opt.aware', 'calm'), *((('opt.formation', how),) if how else ())): job(' '.join(map(str, line)), 'set', *line)
    job('nothing chosen', 'sel', 'none')
    p.pad('F6: over them', 'key F6 250', 'wait 2500', 'key E 2500', 'look 0 -1 250', 'wait 1500', expect=r'^STRANDBOX flying', capture=show); p.shot('stand-air')
    p.pad('F6: down', 'key F6 150', 'wait 3000', capture=show)
    job('the dry run', 'dry', expect=r'^JOB state .* -> running', secs=25); p.sleep(12)
    def judged(text):
        rows = re.findall(r'^SPAWNMEMBERS (\{.*\})$', text, re.M); members = json.loads(rows[-1])['members'] if rows else []
        by = {}; [by.setdefault(m['group'], []).append(m['position'][:2]) for m in members if m.get('position')]
        gaps = lambda v: [round(math.dist(a, b), 1) for a, b in zip(v, v[1:])]; mid = lambda v: [sum(q[i] for q in v) / len(v) for i in (0, 1)]
        found = [dict(n=len(v), gaps=gaps(v), out=[round(math.dist(q, mid(v)), 1) for q in v], y=round(max(q[1] for q in v) - min(q[1] for q in v), 1)) for v in by.values()]
        p.report['stand'] = found; print('stand', json.dumps(found))
        line = any(f['n'] == 5 and all(3 <= g <= 5 for g in f['gaps']) and f['y'] <= 2 for f in found)
        circle = any(f['n'] == 6 and all(11 <= r <= 13 for r in f['out']) for f in found)
        rows_ = any(f['n'] == 6 and sorted(f['gaps'])[1] >= 4 and sorted(f['gaps'])[3] <= 6 and max(f['out']) < 8 for f in found)
        return 'ok' if line and circle and rows_ else f'unexpected: line {line}, circle {circle}, rows {rows_}'
    p.command('where each one stands', 'puppet.cargo', ['spawnmembers'], r'^SPAWNMEMBERS ', secs=20, judge=judged); p.shot('stand')
    job('the dry run stopped', 'back'); job('closed', 'close')

def enemykill(p):
    # Two MULEs of a points match killed: 25 points for the group, and with them the match; the same path gives a boss its 100.
    import re
    show = r'^(STRANDBOX|JOB|SPAWNREG|GODMODE|KILL) '
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    p.ride('goto', *OUTDOORS)
    job('a new draft', 'new', expect=r'^STRANDBOX new'); job('two MULEs', 'put', 'mule', '1165', '149', '270', '2', expect=r'placed mule'); job('for points', 'set', 'points', '20')
    mark = p.mark(); job('played', 'dry', expect=r'^JOB state held -> running', secs=30)
    p.observe('they come', 60, show, until=r'^SPAWNREG group .* mule ready in', offset=mark); p.sleep(4); p.shot('kill-before')
    tag = (re.findall(r'^JOB action spawn .* tag (\d+)', p.log()[mark:], re.M) or ['1'])[-1]
    p.command('killed', 'puppet.cargo', ['killgroup', 'tag', tag], r'killgroup|KILL|^SPAWNREG', capture=show, stop=False)
    p.observe('beaten: the points and the end', 45, show, until=r'^JOB state running -> finished', offset=mark); p.shot('kill-end')
    p.sleep(5); job('closed', 'close', stop=False)

def chain(p):
    # One group after another: the second waits until the first is beaten AND someone was in the area, and comes 10 s after that.
    import re
    show = r'^(STRANDBOX|JOB|SPAWNREG|KILL) '
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    ident = lambda text: (re.findall(r'placed \S+ \(?([aoc]\d+)', text) or re.findall(r'\b([ao]\d+)\b', text) or ['?'])[-1]
    p.ride('goto', *OUTDOORS)
    job('a new draft', 'new', expect=r'^STRANDBOX new'); job('a checkpoint far off', 'put', 'checkpoint', '1145', '149', '495', expect=r'placed checkpoint')
    a = ident(job('the first', 'put', 'mule', '1165', '149', '270', expect=r'placed mule')[1]); job('calm', 'set', 'opt.aware', 'calm')
    b = ident(job('the second', 'put', 'mule', '1120', '149', '320', expect=r'placed mule')[1]); job('calm', 'set', 'opt.aware', 'calm'); job('10 s later', 'set', 'opt.wait', '10')
    area = ident(job('an area', 'put', 'area', '1145', '149', '360', expect=r'placed area')[1]); job('small', 'set', 'size', '10')
    job('with the area', 'link', b, expect=r'link .*it comes when someone gets here'); job('the first chosen', 'sel', a); job('after the first', 'link', b, expect=r'once the others are beaten')
    job('the second chosen', 'sel', b); job('both', 'set', 'together', '1', expect=r'once all of them have happened')
    p.pad('F6: seen from the air', 'key F6 250', 'wait 2500', 'key E 1500', 'wait 1500', expect=r'^STRANDBOX flying', capture=show); p.shot('chain-air')
    mark = p.mark(); p.pad('Enter: played from the air', 'key ENTER 150', 'wait 14000', expect=r'^JOB state held -> running', capture=show, stop=True); p.observe('the first comes', 60, show, until=r'^SPAWNREG group .* mule ready in', offset=mark); p.sleep(3)
    tag = (re.findall(r'^JOB action spawn .* tag (\d+)', p.log()[mark:], re.M) or ['1'])[-1]
    at = p.mark(); p.command('the first beaten', 'puppet.cargo', ['killgroup', 'tag', tag], r'killgroup|KILL|^SPAWNREG', capture=show, stop=False)
    p.observe('and it was told why it came', 1, show, until=r'^STRANDBOX set off \S+: MULE: you are near', offset=mark)
    p.observe('beaten alone: nobody else comes', 14, show, bad=r'JOB action spawn', offset=at, idle_ok=True)
    import time
    def when(pattern, secs):   # seconds until the log has it, None: not in time
        t0 = time.time()
        while time.time() - t0 < secs and not p.dry:
            if re.search(pattern, p.log()[at:], re.M): return time.time()
            time.sleep(.2)
    at = p.mark(); p.dry or p.ds('cmd', 'puppet.ride', 'goto', '1145', '360', '165')
    called = when(r'^JOB action spawn', 25); p.sleep(1); p.shot('chain-told'); came = when(r'^SPAWNREG group .* mule ready in', 30); waited = round(came - called, 1) if called and came else None
    p.report['chain_waited_s'] = waited; print('chain waited', waited, 's')
    p.command('it came 10 s after it was called', 'puppet.cargo', ['spawnmembers'], r'^SPAWNMEMBERS ', secs=20, judge=lambda text: 'ok' if waited and 9 <= waited <= 12.5 else f'unexpected: waited {waited} s'); p.shot('chain-came')
    job('the dry run stopped', 'back'); job('closed', 'close')

def ambush(p):
    # A MULE a while after the start and 60 m ahead of Sam on his way to the checkpoint, wherever its place in the job is; then two groups around him.
    import re
    show = r'^(STRANDBOX|JOB|SPAWNREG) '
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    here = [float(v) for v in OUTDOORS[:2]]
    def came(mark, kind):   # where the job put it, metres from Sam and from the way to the checkpoint
        m = re.findall(r'^JOB action spawn.* spawn ' + kind + r' \d+ (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)', p.log()[mark:], re.M)
        if not m: return None
        x, y = float(m[-1][0]) - here[0], float(m[-1][1]) - here[1]
        return round(math.hypot(x, y), 1), round(math.degrees(math.atan2(x, y)))
    p.ride('goto', *OUTDOORS)
    job('a new draft', 'new', expect=r'^STRANDBOX new'); job('a checkpoint 200 m north', 'put', 'checkpoint', str(here[0]), '149', str(here[1] + 200), expect=r'placed checkpoint')
    job('a MULE, placed far behind', 'put', 'mule', str(here[0]), '149', str(here[1] - 250), expect=r'placed mule'); job('calm', 'set', 'opt.aware', 'calm')
    job('12 s after the start', 'set', 'after', '12', expect=r'12 s after the start'); job('60 m ahead', 'set', 'opt.near', '60')
    mark = p.mark(); job('played', 'dry', expect=r'^JOB state held -> running', secs=30)
    p.observe('it comes', 60, show, until=r'^SPAWNREG group .* mule ready in', offset=mark); p.sleep(2)
    got = came(mark, 'mule'); p.report['ambush_ahead'] = got; print('ambush: metres and degrees from north', got)
    p.command('60 m ahead, to the north', 'puppet.cargo', ['spawnmembers'], r'^SPAWNMEMBERS ', secs=20, judge=lambda text: 'ok' if got and 55 <= got[0] <= 65 and abs(got[1]) <= 15 else f'unexpected: {got}'); p.shot('ambush-ahead')
    p.observe('and it was told why it came', 1, show, until=r'^STRANDBOX set off \S+: MULE: 12 s are over', offset=mark)
    job('stopped', 'back'); job('chosen', 'sel', 'next'); job('a new draft', 'new', expect=r'^STRANDBOX new')
    job('a checkpoint', 'put', 'checkpoint', str(here[0]), '149', str(here[1] + 200), expect=r'placed checkpoint'); job('six MULEs', 'put', 'mule', str(here[0]), '149', str(here[1] - 250), '6', expect=r'placed mule')
    job('calm', 'set', 'opt.aware', 'calm'); job('25 m wide', 'set', 'size', '25'); job('5 s after the start', 'set', 'after', '5'); job('around him', 'set', 'opt.near', '0')
    mark = p.mark(); job('played', 'dry', expect=r'^JOB state held -> running', secs=30); p.observe('they come', 60, show, until=r'^SPAWNREG group .* mule ready in', offset=mark); p.sleep(3)
    got = came(mark, 'mule'); p.report['ambush_around'] = got
    p.command('around him', 'puppet.cargo', ['spawnmembers'], r'^SPAWNMEMBERS ', secs=20, judge=lambda text: 'ok' if got and got[0] <= 3 else f'unexpected: {got}'); p.shot('ambush-around')
    for n in 'abc': p.pad('a quarter further round', 'look 1 0 700', 'wait 1200', capture=show); p.shot('ambush-around-' + n)
    p.command('and still there', 'puppet.cargo', ['spawnmembers'], r'^SPAWNMEMBERS ', secs=20)
    job('the dry run stopped', 'back'); job('closed', 'close')

def caught(p):
    # BTs catch Sam (he walks into them, as probe_huntertar does), and once he is free four soldiers stand around him.
    import probe_huntertar as ht, re, time
    show = r'^(STRANDBOX|JOB|SPAWNREG|VITALS|WEATHER|GODMODE) '
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    ht.step_area(p); x, y = ht.O['bt_at'][:2]
    # No god mode here: it ends a catch in the frame it begins (live ca1), and nobody was ever caught.
    job('a new draft', 'new', expect=r'^STRANDBOX new'); job('a checkpoint 300 m north', 'put', 'checkpoint', str(x), '175', str(y + 300), expect=r'placed checkpoint')
    job('four soldiers, placed far off', 'put', 'soldier', str(x + 200), '175', str(y), '4', expect=r'placed soldier'); job('25 m wide', 'set', 'size', '25'); job('when BTs catch someone', 'set', 'comes', 'caught', expect=r'when BTs catch someone'); job('around him', 'set', 'opt.near', '0')
    mark = p.mark(); job('played', 'dry', expect=r'^JOB state held -> running', secs=30)
    if not p.dry:
        been, end = set(), time.time() + 240
        while time.time() < end and not re.search(r'^VITALS known=1 dead=0 caught=1', p.log()[mark:], re.M):
            seen = [g['pos'] for g in ht.parse_bt(p.reader('bt.py'))['lod2_gazers']]; fresh = [g for g in seen if (round(g[0]), round(g[1])) not in been] or seen
            if not fresh: p.sleep(3); continue
            been.add((round(fresh[0][0]), round(fresh[0][1]))); ht._stand_up(p); walker, leg = ht._start_walker(p, *fresh[0][:2]), time.time() + 40
            while time.time() < leg and walker.poll() is None and not re.search(r'^VITALS known=1 dead=0 caught=1', p.log()[mark:], re.M): p.sleep(.3)
            ht._stop_walker(walker)
    p.observe('BTs catch him', 5, show, until=r'^VITALS known=1 dead=0 caught=1', offset=mark); p.shot('caught-held')
    p.observe('they wait until he is up', 5, show, until=r'^JOB trap spawn: waits until he is up', offset=mark)
    p.pad('he struggles', *['press X 90', 'wait 60'] * 60, capture=show); p.observe('he is up, and they come', 90, show, until=r'^JOB trap spawn: he is up now', offset=mark)
    p.observe('they are there', 60, show, until=r'^SPAWNREG group .* soldier ready in', offset=mark); p.sleep(2); p.shot('caught-soldiers')
    p.command('how far from him', 'puppet.cargo', ['spawnmembers'], r'^SPAWNMEMBERS ', secs=20)
    job('stopped', 'back'); job('closed', 'close')

def comes(p):
    # A MULE 100 m away, a Demens and a soldier 70 m away, set to Comes for you: each walks there, put nowhere, and fights on his own from 30 m on.
    import json, re, time
    show = r'^(STRANDBOX|JOB|SPAWNREG|VITALS) '
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    x, y = (float(v) for v in OUTDOORS[:2])
    def members(what, judge=None):   # metres from the porter, and what the member does
        text = p.command(what, 'puppet.cargo', ['spawnmembers'], r'^SPAWNMEMBERS ', secs=20, judge=judge)[1]
        found = re.findall(r'^SPAWNMEMBERS (\{.*\})', text or '', re.M)
        return [(m['porter_m'], m['ai'], m['patrol'], m['ai_alert'], m['ai_target'], m['kind'], m['puts'], m['walks']) for m in (json.loads(found[-1])['members'] if found else []) if m['state'] == 'alive']
    p.report['comes'] = {}
    for kind, away in ((k, m) for k, m in (('mule', 100), ('demens', 70), ('soldier', 70)) if k in os.environ.get('COMES', 'mule,demens,soldier')):
        p.ride('goto', *OUTDOORS); job('a new draft', 'new', expect=r'^STRANDBOX new'); job('a checkpoint far off', 'put', 'checkpoint', str(x), '149', str(y - 300), expect=r'placed checkpoint')
        job(f'{kind}, {away} m east', 'put', kind, str(x + away), '149', str(y), expect=r'placed ' + kind); job('comes for you', 'set', 'behaviour', 'follow', expect=r'comes for you')
        mark = p.mark(); job('played', 'dry', expect=r'^JOB state held -> running', secs=30); p.observe('in the world', 60, show, until=r'^SPAWNREG group .* ' + kind + ' ready in', offset=mark)
        seen, began = [], time.time()
        while not p.dry and time.time() - began < 120:
            now = members(f'{kind}: where he is'); seen.append((round(time.time() - began), *now[0]) if now else None); print('   comes', seen[-1])
            if now and now[0][0] is not None and now[0][0] <= 28: break
            p.sleep(6)
        p.shot(f'comes-{kind}'); p.sleep(20)
        after = members(f'{kind}: he walked here, nobody put him, and then', lambda text: 'ok' if seen and seen[-1] and seen[-1][1] <= 30 and seen[-1][7] == 0 and seen[-1][0] > 20 else f'unexpected: {seen}')
        p.report['comes'][kind] = dict(way=seen, then=after); p.shot(f'comes-{kind}-then'); job('stopped', 'back')
    job('closed', 'close')

def cover(p):
    # A ring round Sam, seen from low behind him, from his side, from above and while he plays: it goes behind him, not over him.
    import re
    show = r'^(STRANDBOX|JOB|FLYCAM) '; x, _, y = (float(v) for v in (OUTDOORS[0], 0, OUTDOORS[1]))
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    fly = lambda what, *line, **k: p.command(what, 'puppet.flycam', list(line), r'^FLYCAM ', capture=show, kind='native', stop=False, **k)
    shapes = lambda text: 'ok' if re.search(r' solid (?:\(.*\) )?[1-9]\d* bodies, [1-9]\d+ parts, 0 without joints', text or '') else 'unexpected: no shape of him'
    p.ride('goto', *OUTDOORS); job('a new draft', 'new', expect=r'^STRANDBOX new')
    job('a checkpoint far off', 'put', 'checkpoint', str(x), '149', str(y - 300), expect=r'placed checkpoint'); job('a zone round him', 'put', 'capture', str(x), '149', str(y), expect=r'placed capture'); job('6 m', 'set', 'radius', '6')
    job('nothing chosen', 'sel', 'none')
    p.pad('F6: up', 'key F6 250', 'wait 2500', expect=r'^STRANDBOX flying', capture=show, stop=True)
    text = fly('where he is', 'status')[1]; sam = re.search(r' sam (\S+) (\S+) (\S+)', text or ''); sx, sy, sz = (float(v) for v in sam.groups()) if sam else (x, y, 149.)
    p.sleep(6)
    for name, at in (('front', (0, -4, 1.5, 0, 4)), ('side', (-4, 0, 1.5, 90, 4)), ('back', (0, 4, 1.7, 180, 4)), ('above', (0, -4, 6, 0, 52))):
        fly(f'the view: {name}', 'goto', f'{sx + at[0]:.2f}', f'{sy + at[1]:.2f}', f'{sz + at[2]:.2f}', str(at[3]), str(at[4])); p.sleep(1.5); p.shot(f'cover-{name}')
        fly('the shapes, drawn', 'outline', 'on'); p.sleep(.7); p.shot(f'cover-{name}-outline'); fly('and gone', 'outline', 'off')
    fly('his shape is known', 'status', judge=shapes)
    p.pad('F6: back to him', 'key F6 250', 'wait 4000', capture=show)
    job('played', 'dry', expect=r'^JOB state held -> running', secs=30); p.sleep(3); p.shot('cover-play'); fly('the shapes, drawn', 'outline', 'on'); p.sleep(.7); p.shot('cover-play-outline'); fly('and gone', 'outline', 'off'); fly('his shape while he plays', 'status', judge=shapes)
    fly('the shapes stay on him', 'outline', 'on'); p.pad('awake', 'tap C', 'wait 900', 'tap C', 'wait 900')
    where = lambda what: (re.findall(r' sam (\S+) (\S+) ', fly(what, 'status')[1] or '') or [(0, 0)])[-1]
    was = where('before he runs'); p.pad('he runs', 'key W 9000', wait=False); p.sleep(3); p.shot('cover-run-outline'); fly('and gone', 'outline', 'off'); p.sleep(.3); p.shot('cover-run'); now = where('while he runs')
    p.report['ran'] = round(math.dist([float(v) for v in was], [float(v) for v in now]), 1); print('   ran', p.report['ran'], 'm'); p.sleep(6)
    job('stopped', 'back'); job('closed', 'close')

def walkup(p):
    # A measurement: how those who walk come to the porter from 80 m away. a: alerted, nothing else; r: alerted, on a route laid to him; n: that route, not alerted.
    import json, re, time
    x, y, z = (float(v) for v in OUTDOORS); show = r'^(SPAWNREG|PATROLPATH) '; p.report['walkup'] = {}
    p.ride('goto', *OUTDOORS); p.command('nothing kills him', 'puppet.cargo', ['godmode', 'on'], r'^GODMODE ', capture=r'^GODMODE ', stop=False)
    at = {'a': (x + 80, y), 'r': (x - 80, y), 'n': (x, y - 80)}
    for round_, kind in enumerate(('mule', 'demens', 'soldier')):
        tags = {}
        for i, (how, (sx, sy)) in enumerate(at.items()):
            tags[how] = 700 + 10 * round_ + i
            route = [] if how == 'a' else ['move.mode=route', 'move.route=r1', 'move.engage=30', 'route.mode=once', f'route.points={sx:g},{sy:g},{z:g}/{x:g},{y:g},{z:g}']
            p.command(f'{kind} {how}', 'puppet.cargo', ['spawn', kind, '1', f'{sx:g}', f'{sy:g}', *([] if how == 'n' else ['aware=alert']), *route, 'tag', str(tags[how])], r'^SPAWNREG ', capture=show, stop=False)
        rows, began = [], time.time()
        while not p.dry and time.time() - began < 65:
            text = p.command(f'{kind}: where they are', 'puppet.cargo', ['spawnmembers'], r'^SPAWNMEMBERS ', secs=20)[1]; found = re.findall(r'^SPAWNMEMBERS (\{.*\})', text or '', re.M)
            groups = [m for m in (json.loads(found[-1])['members'] if found else []) if m['state'] == 'alive' and m['kind'] == kind]
            rows.append((round(time.time() - began), [(m['group'], m['porter_m'], m['patrol'], m['visited'], m['puts'], m['ai_target']) for m in groups])); print('  ', kind, rows[-1]); p.sleep(4)
        p.report['walkup'][kind] = rows; p.shot(f'walkup-{kind}')
        for t in tags.values(): p.command('away', 'puppet.cargo', ['despawn', 'tag', str(t)], r'^SPAWNREG ', capture=show, stop=False)
        p.sleep(3)

def enough(p):
    # "One is beaten" is enough: the first of two waves falls, and the others come while the second wave is still to come.
    import re
    show = r'^(STRANDBOX|JOB|SPAWNREG|KILL) '
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    ident = lambda text: (re.findall(r'placed \S+ \(?([aoc]\d+)', text) or ['?'])[-1]
    p.ride('goto', *OUTDOORS)
    job('a new draft', 'new', expect=r'^STRANDBOX new'); job('a checkpoint far off', 'put', 'checkpoint', '1145', '149', '495', expect=r'placed checkpoint')
    a = ident(job('the first', 'put', 'mule', '1165', '149', '270', expect=r'placed mule')[1]); [job(' '.join(l), 'set', *l) for l in (('opt.aware', 'calm'), ('opt.wave.count', '2'), ('opt.wave.every', '120'))]
    b = ident(job('the second', 'put', 'mule', '1120', '149', '320', expect=r'placed mule')[1]); job('calm', 'set', 'opt.aware', 'calm')
    job('the first chosen', 'sel', a); job('after the first', 'link', b, expect=r'once the others are beaten'); job('the second chosen', 'sel', b); job('one is enough', 'set', 'enough', '1', expect=r'once 1 of them are beaten')
    p.pad('F6: its settings', 'key F6 250', 'wait 2500', 'key E 1500', 'wait 1500', expect=r'^STRANDBOX flying', capture=show); p.shot('enough-air')
    mark = p.mark(); p.pad('Enter: played', 'key ENTER 150', 'wait 14000', expect=r'^JOB state held -> running', capture=show, stop=True); p.observe('the first wave', 60, show, until=r'^SPAWNREG group .* mule ready in', offset=mark); p.sleep(6)
    p.report['enough_early'] = len(re.findall(r'^JOB action spawn', p.log()[mark:], re.M)); at = p.mark()
    p.command('it is beaten', 'puppet.cargo', ['killgroup', 'tag', '1'], r'killgroup|KILL|^SPAWNREG', capture=show, stop=False)
    p.observe('the others come, the trap is not cleared', 25, show, until=r'^SPAWNREG group .* mule ready in', bad=r'They are beaten', offset=at); p.shot('enough-came')
    p.observe('and why', 1, show, until=r'^STRANDBOX set off \S+: MULE: 1 of the others is beaten', offset=at); print('enough early:', p.report['enough_early'])
    job('the dry run stopped', 'back'); job('closed', 'close')

def goals(p):
    # The goal is to beat them and to stay alive for a minute: beaten alone does not end it, the minute does.
    import re
    show = r'^(STRANDBOX|JOB|SPAWNREG|KILL) '
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    p.ride('goto', *OUTDOORS)
    job('a new draft', 'new', expect=r'^STRANDBOX new'); job('two MULEs', 'put', 'mule', '1165', '149', '270', '2', expect=r'placed mule'); job('calm', 'set', 'opt.aware', 'calm')
    job('to be beaten', 'set', 'goal', '1', expect=r'done only once they are beaten')
    p.pad('F6: their settings', 'key F6 250', 'wait 2500', 'key E 1500', 'wait 1500', expect=r'^STRANDBOX flying', capture=show); p.shot('goals-enemy')
    job('nothing chosen', 'sel', 'none'); job('a minute', 'set', 'survive', '1', expect=r'stay alive for 1 min'); p.pad('the rules', 'press UP 120', 'wait 700', capture=show); p.shot('goals-rules')
    mark = p.mark(); p.pad('Enter: played', 'press B 120', 'wait 400', 'key ENTER 150', 'wait 14000', expect=r'^JOB state held -> running', capture=show, stop=True); p.observe('they come', 60, show, until=r'^SPAWNREG group .* mule ready in', offset=mark); p.sleep(4); p.shot('goals-beat')
    at = p.mark(); p.command('beaten', 'puppet.cargo', ['killgroup', 'tag', '1'], r'killgroup|KILL|^SPAWNREG', capture=show, stop=False); p.observe('beaten, not done yet', 8, show, bad=r'JOB state running -> finished', offset=at, idle_ok=True); p.shot('goals-alive')
    p.observe('the minute is over: done', 70, show, until=r'^JOB state running -> finished', offset=at); p.sleep(8); job('closed', 'close', stop=False)

def shown(p):
    # A group stands there while he builds, follows a change, and goes; of three groups one comes when it is played.
    import re
    show = r'^(STRANDBOX|JOB|SPAWNREG) '
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    p.ride('goto', *OUTDOORS)
    job('a new draft', 'new', expect=r'^STRANDBOX new'); job('four MULEs', 'put', 'mule', '1165', '149', '262', '4', expect=r'placed mule')
    p.pad('F6: their settings', 'key F6 250', 'wait 2500', 'key E 1500', 'wait 1500', expect=r'^STRANDBOX flying', capture=show)
    job('nothing by itself', 'sel', 'none'); job('off', 'set', 'shown', '0', expect=r'nothing is shown'); job('the MULEs', 'selnear', '1165', '149', '262', '10')
    at = p.mark(); job('shown', 'set', 'shown', '1', expect=r'there to look at'); p.observe('they stand there', 60, show, until=r'^SPAWNREG group .* mule ready in', offset=at); p.sleep(5); p.shot('shown')
    at = p.mark(); job('in rows', 'set', 'opt.formation', 'grid'); job('six', 'set', 'count', '6'); p.observe('they come again as they are now', 60, show, until=r'^SPAWNREG group .* mule ready in', offset=at); p.sleep(5); p.shot('shown-grid')
    new = re.findall(r'^JOB posted|^COMMAND.*spawn mule|^SPAWNREG queued group \d+: (\d+) mule', p.log()[at:], re.M); print('queued:', new)
    job('nothing chosen', 'sel', 'none'); p.sleep(1); p.shot('shown-rules')
    at = p.mark(); job('all away', 'set', 'shown', '0', expect=r'nothing is shown'); p.observe('gone', 10, show, until=r'^SPAWNREG 1 group\(s\) of tag \d+ to release', offset=at); p.sleep(3); p.shot('shown-none')
    job('soldiers', 'put', 'soldier', '1175', '149', '262', expect=r'placed soldier'); job('Demens', 'put', 'demens', '1160', '149', '262', expect=r'placed demens')
    job('all of them', 'selnear', '1165', '149', '262', '30'); job('one of these comes', 'set', 'pick', '1', expect=r'only one of them comes'); p.sleep(1); p.shot('pick'); job('a checkpoint', 'put', 'checkpoint', '1200', '149', '330', expect=r'placed checkpoint')
    at = p.mark(); p.pad('Enter: played', 'press B 120', 'wait 400', 'key ENTER 150', 'wait 14000', expect=r'^JOB state held -> running', capture=show, stop=True)
    p.observe('one comes', 60, show, until=r'^STRANDBOX set off \S+: This time ', offset=at); p.sleep(8); p.shot('picked')
    p.report['picked'] = re.findall(r'^SPAWNREG queued group \d+: (\d+ \w+)', p.log()[at:], re.M); print('came:', p.report['picked'])
    if len(p.report['picked']) != 1: raise SystemExit('FAIL shown: one of the three should come, came %s' % p.report['picked'])
    job('stopped', 'back'); job('closed', 'close')

def songs(p):
    # The game's songs: looked through and heard in the catalogue, placed as a zone, one for the start, and played as the job is
    # (what is heard: DS_AUDIO_RECORD=1, audio.wav next to the proxy's log).
    import time
    show = r'^(STRANDBOX|MUSIC|JOB) '
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    p.ride('goto', *OUTDOORS)
    p.command('the songs', 'puppet.environment', ['sky', 'music', 'list'], r'^MUSIC \d+ song', capture=r'^MUSIC \d+ song', kind='native')
    job('a new draft', 'new', expect=r'^STRANDBOX new'); job('a checkpoint', 'put', 'checkpoint', '1160', '149', '240', expect=r'placed checkpoint'); job('nothing chosen', 'sel', 'none')
    p.pad('F6', 'key F6 250', 'wait 2500', expect=r'^STRANDBOX flying', capture=show)
    print('looked at', time.strftime('%H:%M:%S')); p.pad('the shelf of songs: the first is heard', 'press BACK 120', 'wait 500', *(('press RB 120', 'wait 220') * 6), 'wait 7000', expect=r'^MUSIC \d+ .*to listen to it', capture=show); p.shot('songs-heard')
    p.pad('three further', *(('press RIGHT 120', 'wait 220') * 3), 'wait 6000', expect=r'^MUSIC \d+ .*to listen to it', capture=show); p.shot('songs-third')
    p.pad('taken and placed', 'press A 120', 'wait 500', 'key D 1500', 'key S 700', 'look 0 -1 250', 'wait 500', 'press A 150', 'wait 2500', expect=r'^STRANDBOX put song:\d+', capture=show); p.shot('songs-placed')
    p.pad('nothing chosen, the rules', 'press B 120', 'wait 400', 'press UP 120', 'wait 700', capture=show); job('one for the start', 'set', 'song', '22', expect=r'a song begins here'); p.sleep(1); p.shot('songs-rules')
    print('played', time.strftime('%H:%M:%S')); at = p.mark(); p.pad('Enter: played', 'press B 120', 'wait 400', 'key ENTER 150', 'wait 1500', expect=r'^STRANDBOX', capture=show, stop=True); p.observe('it begins with the job', 45, show, until=r'^MUSIC 22 .*the job', offset=at); p.sleep(1); p.shot('songs-played')
    p.sleep(6); at = p.mark(); job('stopped', 'back'); p.observe('silence', 10, show, until=r'^MUSIC silence', offset=at); print('over', time.strftime('%H:%M:%S')); job('closed', 'close')

def light(p):
    # The light of a job: the world shows it while he looks at its card, keeps it when he takes it, plays the job in it, and has its own again when the job is over.
    show = r'^(STRANDBOX|LIGHT|JOB) '
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    shelf = lambda n: ['press BACK 120', 'wait 500', *(('press RB 160', 'wait 340') * n)]   # (letters reach the search only as real keys)
    p.ride('goto', *OUTDOORS)
    job('a new draft', 'new', expect=r'^STRANDBOX new'); job('a checkpoint', 'put', 'checkpoint', '1160', '149', '240', expect=r'placed checkpoint'); job('nothing chosen', 'sel', 'none')
    p.pad('F6', 'key F6 250', 'wait 2500', expect=r'^STRANDBOX flying', capture=show); p.shot('light-day')
    p.pad('the shelf of lights', *shelf(17), 'wait 400', capture=show); p.shot('light-shelf'); p.pad('he looks at Night', *(('press RIGHT 160', 'wait 340') * 3), 'wait 1800', expect=r'^LIGHT .*building', capture=show); p.shot('light-card')
    p.pad('takes it', 'press A 120', 'wait 1800', expect=r'^STRANDBOX taken: light night', capture=show); p.shot('light-taken')
    p.pad('looks at Alarm and leaves it', *shelf(17), *(('press RIGHT 160', 'wait 340') * 5), 'wait 1800', expect=r'^LIGHT .*building', capture=show); p.shot('light-alarm'); p.pad('back', 'press B 120', 'wait 1800', expect=r'^LIGHT .*building', capture=show)
    at = p.mark(); p.pad('Enter: played', 'key ENTER 150', 'wait 1500', expect=r'^STRANDBOX', capture=show, stop=True); p.observe('it begins with the job', 45, show, until=r'^LIGHT .*the job: night', offset=at); p.sleep(6); p.shot('light-played')
    at = p.mark(); job('stopped', 'back'); p.observe('and is over with it', 15, show, until=r'^LIGHT stops 0 .*(the run is over|building)', offset=at); p.sleep(5); p.shot('light-over'); job('closed', 'close')

def night(p):
    """"Night delivery", found by its name and placed: its lamps shine while it is built by its own light, and he walks from the first lamp into the dark."""
    import re
    from pathlib import Path
    show = r'^(STRANDBOX|LIGHT|LAMP|JOB|JOBCARGO|GODMODE) '; which = re.findall(r'\{"(start:\w+)",', (Path(__file__).resolve().parents[3] / 'mod/creator.cpp').read_text()).index('start:night')
    p.ride('goto', *OUTDOORS); p.command('nobody dies on this one', 'puppet.cargo', ['godmode', 'on'], r'^GODMODE', capture=show, stop=False)
    p.command('a new draft', 'puppet.job', ['edit', 'new'], r'^STRANDBOX new', capture=show, kind='native')
    p.pad('F6: the catalogue', 'key F6 250', 'wait 4500', *(('press RIGHT 150', 'wait 330') * which), 'wait 400', expect=r'^STRANDBOX flying', capture=show, stop=True); p.shot('night-card')
    p.pad('in the hand', 'press A 150', 'wait 700', 'key E 2500', 'look 0 -1 420', 'wait 1500'); p.shot('night-hand')
    p.pad('placed', 'press A 150', 'wait 6000', expect=r'^STRANDBOX put start ', bad=r': refused', capture=show, stop=True); p.shot('night-air')
    p.pad('played', 'press START 150', 'wait 16000', expect=r'^JOB state held -> running', capture=show, stop=True); p.shot('night-start')
    p.pad('on his way', 'key W+SHIFT 9000', 'wait 500'); p.shot('night-way')
    p.command('stopped', 'puppet.job', ['edit', 'back'], r'^STRANDBOX ', capture=show, kind='native'); p.command('closed', 'puppet.job', ['edit', 'close'], r'^STRANDBOX ', capture=show, kind='native')

def course(p):
    """"Obstacle course": made, looked at from the side while its parts move, then played: up with the lift, and on from there on his feet as far as he gets."""
    import re
    show = r'^(STRANDBOX|MOVES (?:he|b|\S+ throws)|JOB state|GODMODE|RETURNS|FLYCAM made) '
    fly = lambda what, *line, expect=r'^FLYCAM ': p.command(what, 'puppet.flycam', [str(v) for v in line], expect, capture=show, kind='native', stop=False); x, y, z = 1150, 235, 149
    p.ride('goto', *OUTDOORS); p.command('nobody dies on this one', 'puppet.cargo', ['godmode', 'on'], r'^GODMODE', capture=show, stop=False)
    p.command('a new draft', 'puppet.job', ['edit', 'new'], r'^STRANDBOX new', capture=show, kind='native')
    p.pad('F6', 'key F6 250', 'wait 2500', 'press B 120', 'wait 500', expect=r'^STRANDBOX flying', capture=show, stop=True); fly('north', 'look', 0, 10)
    fly('made', 'make', 'start:course', x, y, z, expect=r'^FLYCAM made'); p.sleep(3); fly('all of it from the side', 'goto', x + 78, y + 10, z + 38, 295, 20); p.sleep(1); p.shot('course-side'); p.sleep(2); p.shot('course-side2'); fly('along it', 'goto', x - 4, y - 16, z + 20, 4, 9); p.sleep(1); p.shot('course-along')
    at = p.mark(); p.pad('played', 'press START 150', 'wait 16000', expect=r'^JOB state held -> running', capture=show, stop=True); p.shot('course-start')
    p.pad('to the lift', 'key W 3400', 'wait 300'); p.shot('course-lift'); p.observe('he is on it', 20, show, until=r'^MOVES he stands on o\d+', offset=at)
    for n in range(4): p.sleep(1.6); p.shot(f'course-up{n}')
    # Off the edge: he does not land down there, but stands where he was after the last checkpoint (none yet: at the start), the way he has to go.
    up = float((re.findall(r'RETURNS he comes back to \S+ \S+ (\S+)', p.log()) or [z])[-1]) + 6.8; p.ride('place', x, y + 29, f'{up:.2f}', 0); p.sleep(4); at = p.mark(); p.pad('off the edge', 'key W 2600', 'wait 100'); p.observe('he is back', 12, r'^(RETURNS|JOB state|JOB .*failed) ', until=r'^RETURNS he fell', offset=at); p.sleep(.1); p.shot('course-fell0'); p.sleep(1.2); p.shot('course-fell1')
    p.command('stopped', 'puppet.job', ['edit', 'back'], r'^STRANDBOX ', capture=show, kind='native'); p.command('closed', 'puppet.job', ['edit', 'close'], r'^STRANDBOX ', capture=show, kind='native')

def whole(p):
    """A ready job as a whole (STRANDFLY_JOB, start:raid unless said), made on flat ground and looked at from the air, from one end and from its middle."""
    import os
    show = r'^(STRANDBOX|FLYCAM made) '; job = os.environ.get('STRANDFLY_JOB', 'start:raid'); name = job.split(':')[-1]
    fly = lambda what, *line, expect=r'^FLYCAM ': p.command(what, 'puppet.flycam', [str(v) for v in line], expect, capture=show, kind='native', stop=False); x, y, z = 1150, 240, 149
    p.ride('goto', *OUTDOORS); p.command('a new draft', 'puppet.job', ['edit', 'new'], r'^STRANDBOX new', capture=show, kind='native')
    p.pad('F6', 'key F6 250', 'wait 2500', 'press B 120', 'wait 500', expect=r'^STRANDBOX flying', capture=show, stop=True); fly('north', 'look', 0, 10); fly('made', 'make', job, x, y, z, expect=r'^FLYCAM made'); p.sleep(6)
    for shot, line in (('air', (x + 95, y - 60, z + 60, 305, 28)), ('end', (x, y - 118, z + 16, 0, 8)), ('middle', (x + 4, y - 40, z + 9, 350, 12))): fly(shot, 'goto', *line); p.sleep(3); p.shot(f'{name}-{shot}')
    p.command('closed', 'puppet.job', ['edit', 'close'], r'^STRANDBOX ', capture=show, kind='native')

def talk(p):
    """"A favour", made and played: a porter sits by a truck and looks at him, he hears them out and gives the second answer, night falls and two MULEs wait where six would have."""
    import re
    show = r'^(STRANDBOX|PEOPLE|LIGHT|JOB|SPAWNREG|FLYCAM made|GODMODE) '; x, y, z = 1150, 240, 149
    fly = lambda what, *line, expect=r'^FLYCAM ': p.command(what, 'puppet.flycam', [str(v) for v in line], expect, capture=show, kind='native', stop=False)
    p.ride('goto', *OUTDOORS); p.command('nobody dies on this one', 'puppet.cargo', ['godmode', 'on'], r'^GODMODE', capture=show, stop=False)
    p.command('a new draft', 'puppet.job', ['edit', 'new'], r'^STRANDBOX new', capture=show, kind='native')
    at = p.mark(); p.pad('F6', 'key F6 250', 'wait 2500', 'press B 120', 'wait 500', expect=r'^STRANDBOX flying', capture=show, stop=True); fly('north', 'look', 0, 10); fly('made', 'make', 'start:favour', x, y, z, expect=r'^FLYCAM made'); p.sleep(6)
    put = re.findall(r'STRANDBOX put person:porter (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)', p.log()[at:]); px, pz, py = (float(v) for v in put[-1]) if put else (x + 4, z, y - 9)
    fly('the start from the air', 'goto', px + 9, py - 17, pz + 8, 332, 20); p.sleep(3); p.shot('talk-air'); fly('close to them', 'goto', px - 2.2, py - 2.6, pz + 1.5, 42, 12); p.sleep(2); p.shot('talk-sits')
    p.pad('played', 'press START 150', 'wait 16000', expect=r'^JOB state held -> running', capture=show, stop=True); p.shot('talk-start')
    p.ride('goto', f'{px - 1.1:.2f}', f'{py - 1.1:.2f}', f'{pz + .3:.2f}'); p.sleep(3); p.shot('talk-near')
    p.pad('J: they talk', 'key J 150', 'wait 1900', expect=r'^PEOPLE he talks to', capture=show, stop=True); p.shot('talk-line')
    for n in (2, 3, 4): p.pad(f'line {n}', 'wait 2600', 'key ENTER 120', 'wait 1500'); p.shot(f'talk-line{n}')
    at = p.mark(); p.pad('the second answer', 'wait 800', 'key DOWN 120', 'wait 500'); p.shot('talk-asks'); p.pad('given', 'key ENTER 120', 'wait 350', expect=r'^PEOPLE \S+ was heard out, answer 2', capture=show, stop=True); p.shot('talk-nod'); p.sleep(2); p.shot('talk-answered')
    p.observe('and what follows from it', 25, show, until=r'^LIGHT .*night', offset=at); p.sleep(16); p.shot('talk-night'); p.pad('J again: the same without the question', 'key J 150', 'wait 2400', expect=r'^PEOPLE he talks to', capture=show); p.shot('talk-again'); p.pad('he walks away', 'key ESC 120', 'wait 1500', expect=r'^PEOPLE he walked away', capture=show)
    put = re.findall(r'STRANDBOX put person:doctor_f (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)', p.log()); dx, dz, dy = (float(v) for v in put[-1]) if put else (x - 13, z, y + 211)
    p.ride('goto', f'{dx - 1.2:.2f}', f'{dy - .8:.2f}', f'{dz + .3:.2f}'); p.sleep(7); p.shot('talk-doctor-near'); p.pad('J: the doctor', 'key J 150', 'wait 2600', expect=r'^PEOPLE he talks to', capture=show); p.shot('talk-doctor')
    p.pad('to the end', 'key ENTER 120', 'wait 2400', 'key ENTER 120', 'wait 2400', expect=r'^PEOPLE \S+ was heard out', capture=show); p.shot('talk-doctor-done')
    p.command('stopped', 'puppet.job', ['edit', 'back'], r'^STRANDBOX ', capture=show, kind='native'); p.command('closed', 'puppet.job', ['edit', 'close'], r'^STRANDBOX ', capture=show, kind='native')

def walks(p):
    """"Bring them home", made and played: a guard goes his round; somebody sits out there, gets up with the first answer and comes along, waits, comes on, comes after a jump, and home, and the job is done. Then "Follow the light" at night."""
    import re
    show = r'^(STRANDBOX|PEOPLE|LIGHT|JOB|FLYCAM made|GODMODE) '; x, y, z = 1125, 255, 146
    fly = lambda what, *line, expect=r'^FLYCAM ': p.command(what, 'puppet.flycam', [str(v) for v in line], expect, capture=show, kind='native', stop=False)
    job = lambda what, *line, expect=r'^STRANDBOX ': p.command(what, 'puppet.job', ['edit', *[str(v) for v in line]], expect, capture=show, kind='native', stop=False)
    at_ground = lambda east, north, yaw: p.ride('goto', f'{east:.2f}', f'{north:.2f}', f'{float(ground(p, round(east, 2), round(north, 2))) + .4:.2f}', yaw)
    p.ride('goto', *OUTDOORS); p.command('nobody dies on this one', 'puppet.cargo', ['godmode', 'on'], r'^GODMODE', capture=show, stop=False); job('a new draft', 'new')
    at = p.mark(); p.pad('F6', 'key F6 250', 'wait 2500', 'press B 120', 'wait 500', expect=r'^STRANDBOX flying', capture=show, stop=True); fly('east', 'look', 90, 10); fly('made', 'make', 'start:home', x, y, z, expect=r'^FLYCAM made'); p.sleep(6)
    log = p.log()[at:]; spot = lambda what: tuple(float(v) for v in re.findall(rf'STRANDBOX put {what} (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)', log)[-1]); ids = dict(re.findall(r'placed (person:\w+) \((\w+)\)', log))
    lx, lz, ly = spot('person:porter_plain'); hx, hz, hy = spot('finish'); gx, gz, gy = spot('person:guard')
    job('the guard chosen: he goes his round', 'sel', ids['person:guard']); fly('the house', 'goto', gx - 9, gy + 4, gz + 4.5, 80, 14)
    for n in range(4): p.sleep(1.6); p.shot(f'walks-guard{n}')
    job('nobody chosen', 'sel', 'none'); fly('who waits out there', 'goto', lx - 6, ly - 4, lz + 2.4, 58, 11); p.sleep(3); p.shot('walks-lost')
    p.pad('played', 'press START 150', 'wait 16000', expect=r'^JOB state held -> running', capture=show, stop=True); p.shot('walks-start')
    at_ground(lx - 1.7, ly + .3, 95); p.sleep(3); p.shot('walks-near'); p.pad('J: they talk', 'key J 150', 'wait 1900', expect=r'^PEOPLE he talks to', capture=show, stop=True); p.shot('walks-line')
    for n in (2, 3): p.pad(f'line {n}', 'wait 2600', 'key ENTER 120', 'wait 1500')
    p.shot('walks-asks'); p.pad('the first answer', 'wait 800', 'key 1 120', 'wait 200', expect=r'^PEOPLE \S+ was heard out, answer 1', capture=show, stop=True)
    for n in range(4): p.sleep(.35); p.shot(f'walks-up{n}')
    p.pad('he stands up himself', 'key C 400', 'wait 1500'); at_ground(lx - 5, ly, 270); p.pad('he goes, they come along', 'key W 4500', 'wait 100'); p.shot('walks-behind'); p.pad('he comes back past them', 'key S 1800', 'wait 600'); p.shot('walks-along'); p.sleep(1.2)
    p.pad('J: wait here', 'key J 150', 'wait 700', expect=r'^PEOPLE \S+ waits here', capture=show); p.shot('walks-wait'); p.pad('J: come on', 'wait 600', 'key J 150', 'wait 700', expect=r'^PEOPLE \S+ comes along', capture=show)
    at = p.mark(); at_ground(hx + 60, hy, 270); p.observe('they come after him', 14, show, until=r'^PEOPLE \S+ comes after him', offset=at); p.sleep(4); p.shot('walks-after')
    p.observe('and duck where the enemies are', 12, show, until=r'^PEOPLE \S+ is afraid of an enemy', offset=at); p.sleep(1); p.shot('walks-afraid')
    at = p.mark(); at_ground(hx + 6, hy, 270); p.observe('home', 40, show, until=r'^JOB state running -> finished', offset=at); p.sleep(2); p.shot('walks-home'); p.sleep(9); job('closed', 'close')
    # A guide at night.
    p.ride('goto', *OUTDOORS); job('a new draft', 'new'); at = p.mark(); p.pad('F6', 'key F6 250', 'wait 2500', 'press B 350', 'wait 500', expect=r'^STRANDBOX flying', capture=show, stop=True); fly('east', 'look', 90, 10); fly('made', 'make', 'start:guide', x, y, z, expect=r'^FLYCAM made'); p.sleep(6)
    log = p.log()[at:]; gx, gz, gy = spot('person:porter'); p.pad('played', 'press START 150', 'wait 16000', expect=r'^JOB state held -> running', capture=show, stop=True); at_ground(gx + 1.5, gy - .4, 285); p.sleep(3); p.pad('J: they talk', 'key J 150', 'wait 1900', expect=r'^PEOPLE he talks to', capture=show, stop=True); p.pad('the next line', 'wait 2600', 'key ENTER 120', 'wait 2500'); p.shot('walks-guide')
    p.pad('Lead the way', 'key 1 120', 'wait 200', expect=r'^PEOPLE \S+ was heard out, answer 1', capture=show, stop=True); p.pad('he stands up himself', 'wait 1500', 'key C 400', 'wait 9000'); p.shot('walks-dark'); at_ground(gx + 9, gy + 1, 80); p.sleep(1)
    at = p.mark()
    for n in range(4): p.pad('after the light', 'key W 2200', 'wait 300'); p.shot(f'walks-light{n}')
    p.observe('a hand over the mouth where the BTs are', 20, show, until=r'^PEOPLE \S+ is afraid of a BT', offset=at); p.sleep(1.2); p.shot('walks-hush'); job('stopped', 'back'); job('closed', 'close')

def film(p):
    """The cameras of "A favour": seen while it is built, shown from there, the opening, and what follows the first answer when it is played."""
    import re
    show = r'^(STRANDBOX|PEOPLE|FILM|LIGHT|JOB|SPAWNREG|FLYCAM made|GODMODE) '; x, y, z = 1150, 240, 149
    fly = lambda what, *line, expect=r'^FLYCAM ': p.command(what, 'puppet.flycam', [str(v) for v in line], expect, capture=show, kind='native', stop=False)
    job = lambda what, *line, expect=r'^STRANDBOX ': p.command(what, 'puppet.job', ['edit', *[str(v) for v in line]], expect, capture=show, kind='native', stop=False)
    p.ride('goto', *OUTDOORS); p.command('nobody dies on this one', 'puppet.cargo', ['godmode', 'on'], r'^GODMODE', capture=show, stop=False); job('a new draft', 'new')
    at = p.mark(); p.pad('F6', 'key F6 250', 'wait 2500', 'press B 120', 'wait 500', expect=r'^STRANDBOX flying', capture=show, stop=True); fly('north', 'look', 0, 10); fly('made', 'make', 'start:favour', x, y, z, expect=r'^FLYCAM made'); p.sleep(6)
    cams = re.findall(r'STRANDBOX put camera (-?[\d.]+) (-?[\d.]+) (-?[\d.]+) \d+: placed camera \((\w+)\)', p.log()[at:]); put = re.findall(r'STRANDBOX put person:porter (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)', p.log()[at:]); px, pz, py = (float(v) for v in put[-1]) if put else (x + 4, z, y - 9)
    print('cameras', cams); fly('the opening cameras from the side', 'goto', x + 40, y - 45, z + 14, 290, 14); p.sleep(3); p.shot('film-cameras')
    job('the camera at the camp', 'sel', cams[0][3]); p.sleep(1); p.shot('film-rows'); p.pad('Show it', 'press RIGHT 120', 'wait 900', expect=r'^FILM whoever builds', capture=show); p.shot('film-show0'); p.sleep(2.4); p.shot('film-show1'); p.observe('over', 12, show, until=r'^FILM over'); p.sleep(1.2); p.shot('film-back')
    p.pad('its words', 'press DOWN 120', 'wait 400', 'press DOWN 120', 'wait 400', 'press DOWN 120', 'wait 400', 'press DOWN 120', 'wait 700'); p.shot('film-rows2'); job('nothing chosen', 'sel', 'none')
    p.pad('the camera in the hand', 'press BACK 120', 'wait 700', 'press RB 120', 'wait 600', 'press RIGHT 150', 'wait 300', 'press RIGHT 150', 'wait 300'); p.shot('film-shelf'); p.pad('closed', 'press B 120', 'wait 600')
    p.pad('played', 'press START 150', 'wait 16000', expect=r'^JOB state held -> running', capture=show, stop=True); p.ride('goto', f'{px - 1.1:.2f}', f'{py - 1.1:.2f}', f'{pz + .3:.2f}'); p.sleep(3)
    p.pad('J: they talk', 'key J 150', 'wait 1900', expect=r'^PEOPLE he talks to', capture=show, stop=True)
    for n in (2, 3, 4): p.pad(f'line {n}', 'wait 2600', 'key ENTER 120', 'wait 1500')
    at = p.mark(); p.pad('the first answer', 'wait 800', 'key 1 120', 'wait 2600', expect=r'^PEOPLE \S+ was heard out, answer 1', capture=show, stop=True); p.observe('what the camera at the camp sees', 10, show, until=r'^FILM told', offset=at)
    for n in range(4): p.sleep(1.1); p.shot(f'film-camp{n}')
    p.observe('and back', 12, show, until=r'^FILM over', offset=at); p.sleep(1); p.shot('film-after'); job('stopped', 'back'); job('closed', 'close')

def picks(p):
    """Things to pick up: one of each and the crystals' colours seen while building, their rows and their shelf; then played: collected, a leap, quicker, unhurt, blood, large, and what follows once all are collected."""
    import re
    show = r'^(STRANDBOX|PICKS|CUE|SCENERY|JOB|LAMP|GIANT|WILD|GODMODE|FLYCAM made) '; x, y = 1145, 284
    fly = lambda what, *line, expect=r'^FLYCAM ': p.command(what, 'puppet.flycam', [str(v) for v in line], expect, capture=show, kind='native', stop=False)
    job = lambda what, *line, expect=r'^STRANDBOX ': p.command(what, 'puppet.job', ['edit', *[str(v) for v in line]], expect, capture=show, kind='native', stop=False)
    wild = lambda what, *line, expect=r'^WILD ': p.command(what, 'puppet.wild', [str(v) for v in line], expect, capture=show, kind='native', stop=False)
    p.ride('goto', *OUTDOORS); job('a new draft', 'new', expect=r'^STRANDBOX new')
    p.pad('F6', 'key F6 250', 'wait 2500', 'press B 120', 'wait 500', expect=r'^STRANDBOX flying', capture=show, stop=True)
    kinds = ('crystal', 'leap', 'speed', 'shield', 'blood', 'giant', 'surprise'); ground = 148.6; at = {}
    for i, k in enumerate(kinds): at[k] = (x - 10.5 + 3.5 * i, y); job(k, 'put', 'pick:' + k, at[k][0], ground, y, expect=r'placed pick:' + k)
    for i, tint in enumerate(('gold', 'blue', 'green', 'red', 'violet', 'white')): job(tint, 'put', 'pick:crystal', x - 9 + 3.5 * i, ground, y - 9, expect=r'placed pick:crystal'); job(tint, 'set', 'tint', tint)
    job('the dear one', 'put', 'pick:crystal', x, ground, y - 16, expect=r'placed pick:crystal'); job('in its colour', 'set', 'tint', 'gold'); job('nothing chosen', 'sel', 'none')
    p.sleep(4); fly('before them', 'goto', x, y + 9, 151.4, 180, 11); p.sleep(3); p.shot('picks-row'); p.sleep(.8); p.shot('picks-row2'); fly('near', 'goto', at['speed'][0] + .5, y + 3.4, 150.2, 180, 6); p.sleep(2); p.shot('picks-near')
    job('the first crystal chosen', 'sel', 'o1'); p.sleep(1); p.shot('picks-rows'); job('nothing chosen', 'sel', 'none'); p.pad('their shelf', 'press BACK 120', 'wait 700', 'press RB 120', 'wait 250', 'press RB 120', 'wait 250', 'press RB 120', 'wait 700'); p.shot('picks-shelf'); p.pad('closed', 'press B 120', 'wait 600')
    p.pad('the rules', 'press UP 120', 'wait 900'); p.shot('picks-rules'); p.pad('closed', 'press B 120', 'wait 500')
    mark = p.mark(); p.pad('played', 'press START 150', 'wait 14000', expect=r'^JOB state held -> running', capture=show, stop=True); p.shot('picks-start')
    def go(k, what=None):
        spot = at.get(k, k); offset = p.mark(); p.ride('goto', f'{spot[0]:.2f}', f'{spot[1]:.2f}', f'{ground + .4:.2f}'); p.observe(what or k, 6, show, until=r'^PICKS he has', offset=offset, bad=None); return offset
    go('crystal'); p.shot('picks-one'); wild('watched', 'trace', 9000); go('speed'); p.shot('picks-quick'); p.pad('he runs', 'stick 0 1 2600', 'wait 300'); p.shot('picks-runs')
    go('shield'); p.command('nothing hurts him', 'puppet.cargo', ['godmode', 'state'], r'^GODMODE', capture=show, stop=False); p.shot('picks-shield'); go('blood')
    go('leap'); p.sleep(.6); wild('a leap', 'press', 900, 200, -28); p.sleep(1.6); p.shot('picks-leaps'); p.sleep(5); go('giant'); p.sleep(2.4); p.shot('picks-giant'); p.pad('he walks', 'stick 0 1 2200', 'wait 200'); p.shot('picks-giant2'); go('surprise'); p.shot('picks-surprise'); p.sleep(12)
    for i in range(6): go((x - 9 + 3.5 * i, y - 9), f'crystal {i + 2}')
    p.shot('picks-seven'); offset = p.mark(); p.ride('goto', f'{x:.2f}', f'{y - 16:.2f}', f'{ground + .4:.2f}'); p.observe('all of them: done', 10, show, until=r'^JOB state running -> finished', offset=offset); p.sleep(2.5); p.shot('picks-done')
    print('PICKS', re.findall(r'^PICKS .*', p.log()[mark:], re.M)[-20:]); print('CUE', re.findall(r'^CUE .*', p.log()[mark:], re.M)[-10:]); job('stopped', 'back'); job('closed', 'close')

def signs(p):
    """Words in the world: each look while building, from before, from behind, large and far, chosen with its rows, one in the hand and written with the keyboard; then as whoever plays sees them, with Sam before them; and the ready jobs that have some."""
    show = r'^(STRANDBOX|JOB|GODMODE|FLYCAM made) '; x, y, ground = 1145, 284, 148.6
    fly = lambda what, *line, expect=r'^FLYCAM ': p.command(what, 'puppet.flycam', [str(v) for v in line], expect, capture=show, kind='native', stop=False)
    job = lambda what, *line, expect=r'^STRANDBOX ': p.command(what, 'puppet.job', ['edit', *[str(v) for v in line]], expect, capture=show, kind='native', stop=False)
    def sign(text, east, north, yaw, *settings):
        job(text, 'put', 'sign', east, ground, north, yaw, expect=r'placed sign'); job('it says', 'write', text, expect=r'the sign says')
        for k, v in settings: job(k, 'set', k, v)
    p.ride('goto', *OUTDOORS); job('a new draft', 'new', expect=r'^STRANDBOX new'); p.pad('F6', 'key F6 250', 'wait 2500', 'press B 120', 'wait 500', expect=r'^STRANDBOX flying', capture=show, stop=True)
    for name, ahead in (('rush', 70), ('course', 26), ('hunt', 60), ('tar', 26), ('cannon', 20)):
        job('a new draft', 'new', expect=r'^STRANDBOX new'); p.sleep(.5); fly('the way it will face', 'look', 0, 10); fly(name, 'make', 'start:' + name, x, y - 60, ground, expect=r'^FLYCAM made'); job('nothing chosen', 'sel', 'none'); fly('looked at', 'goto', x + 5, y - 60 - ahead, ground + (22 if name == 'rush' else 6), 0, 6); p.sleep(4); p.shot(f'signs-{name}')
    job('a new draft', 'new', expect=r'^STRANDBOX new')
    job('where it goes', 'put', 'checkpoint', x + 150, ground, y); sign('Down here|and mind the tar', x, y, 180); sign('PORTERS ONLY', x - 9, y + 2, 160, ('look', 'board'), ('tint', 'gold'), ('stands', 1)); sign('This way', x + 9, y, 180, ('look', 'arrow'), ('tint', 'green'), ('yaw', 90))
    sign('THE PIT', x + 14, y + 95, 180, ('look', 'light'), ('tint', 'red'), ('letters', 60), ('lift', 200)); sign('Read me from behind', x - 3, y - 7, 0, ('look', 'board'), ('tint', 'white'), ('letters', 3), ('lift', 12), ('stands', 1)); job('nothing chosen', 'sel', 'none')
    p.sleep(2); fly('before them', 'goto', x, y - 14, 152.4, 0, 4); p.sleep(3); p.shot('signs-row'); fly('from the side', 'goto', x - 12, y - 9, 151.4, 50, 4); p.sleep(2); p.shot('signs-side'); fly('from behind', 'goto', x, y + 13, 152, 180, 5); p.sleep(2); p.shot('signs-behind')
    fly('before the first', 'goto', x, y - 8, 151.2, 0, 2); job('the first chosen', 'pick', x, 151.2, y - 8, x, 151.1, y); p.sleep(1.5); p.shot('signs-rows'); job('nothing chosen', 'sel', 'none')
    p.pad('the shelf', 'press BACK 120', 'wait 700'); p.shot('signs-shelf'); p.pad('closed', 'press B 120', 'wait 600')
    p.pad('played', 'press START 150', 'wait 14000', expect=r'^JOB state held -> running', capture=show, stop=True); p.shot('signs-start'); p.ride('goto', f'{x:.2f}', f'{y - 9:.2f}', f'{ground + .4:.2f}', 0); p.sleep(2); p.shot('signs-sam'); p.ride('goto', f'{x - 8:.2f}', f'{y - 4:.2f}', f'{ground + .4:.2f}', 0); p.sleep(2); p.shot('signs-board'); job('stopped', 'back')
    job('closed', 'close')

def moving(p):
    """The shelf Moving: everything on it made on its own and looked at from the side three times, a moment apart, so that one sees it move (STRANDFLY_CARDS=gate,sweeper: only these)."""
    import os, re
    from pathlib import Path
    show = r'^(STRANDBOX|MOVES|FLYCAM made) '; src = (Path(__file__).resolve().parents[3] / 'mod/creator.cpp').read_text(); cards = re.findall(r'\{"scene:(\w+)",[^\n]*"Moving"\}', src); only = os.environ.get('STRANDFLY_CARDS', '').split(','); cards = [c for c in cards if only == [''] or c in only]
    fly = lambda what, *line, expect=r'^FLYCAM ': p.command(what, 'puppet.flycam', [str(v) for v in line], expect, capture=show, kind='native', stop=False); x, y, z = 1160, 240, 149
    p.ride('goto', *OUTDOORS); p.command('a new draft', 'puppet.job', ['edit', 'new'], r'^STRANDBOX new', capture=show, kind='native')   # (with nothing in it F6 opens the catalogue, which B closes)
    p.pad('F6', 'key F6 250', 'wait 2500', 'press B 120', 'wait 500', expect=r'^STRANDBOX flying', capture=show, stop=True)
    for card in cards:
        p.command('a new draft', 'puppet.job', ['edit', 'new'], r'^STRANDBOX new', capture=show, kind='native'); fly('the way it will face', 'look', 0, 10)
        fly(card, 'make', 'scene:' + card, x, y, z, expect=r'^FLYCAM made'); fly('from the side', 'goto', x + 24, y - 30, z + 13, 322, 14)
        for k in range(3): p.sleep(1.4); p.shot(f'moving-{card}{k}')
    p.command('closed', 'puppet.job', ['edit', 'close'], r'^STRANDBOX ', capture=show, kind='native')

def everything(p):
    # All of the job stands there while it is built: enemies asleep, cargo, a vehicle; one moved goes along; off, and all of it is gone.
    import re
    show = r'^(STRANDBOX|JOB|JOBCARGO|JOBVEHICLE|SPAWNREG) '
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    p.ride('goto', *OUTDOORS)
    job('a new draft', 'new', expect=r'^STRANDBOX new'); job('a checkpoint', 'put', 'checkpoint', '1175', '149', '250', expect=r'placed checkpoint')
    job('three MULEs', 'put', 'mule', '1168', '149', '262', expect=r'placed mule'); job('three', 'set', 'count', '3')
    job('cargo', 'put', 'resins', '1160', '149', '268', expect=r'placed resins'); job('a truck', 'put', 'truck', '1172', '149', '272', expect=r'placed truck')
    at = p.mark(); p.pad('F6: out of the body', 'key F6 250', 'wait 2500', 'key E 1200', 'wait 1000', expect=r'^STRANDBOX flying', capture=show); job('nothing chosen', 'sel', 'none')
    p.observe('the MULEs', 60, show, until=r'^SPAWNREG group .* mule ready in', offset=at); p.observe('the truck', 60, show, until=r'^JOBVEHICLE \S+ stands there', offset=at); p.observe('the cargo', 30, show, until=r'^JOBCARGO \S+ lies at', offset=at); p.sleep(4); p.shot('all-on')
    ids = re.findall(r'^JOBCARGO (\S+) asked for', p.log()[at:], re.M); at = p.mark(); job('the cargo chosen', 'sel', ids[0]); job('and moved', 'moveto', '1158', '149', '258'); p.observe('it goes along', 30, show, until=r'^JOBCARGO \S+ lies at', offset=at); p.sleep(2); p.shot('all-moved')
    job('nothing chosen', 'sel', 'none'); at = p.mark(); job('all away', 'set', 'shown', '0', expect=r'nothing is shown'); p.observe('the truck goes', 20, show, until=r'^JOBVEHICLE \S+ taken away', offset=at); p.sleep(4); p.shot('all-gone'); job('closed', 'close')

KINDS = (('shelter', 19), ('generator', 16), ('postbox', 7), ('watchtower', 10), ('zipline', 23), ('jump_ramp', 45), ('bridge_30', 32), ('bridge_45', 35), ('chiral_bridge', 42))
def buildings(p):
    """Every kind of building there is, each on its own ground, looked at one by one from the air and from below, and gone with the draft."""
    import re
    show = r'^(STAGE|STRANDBOX|JOB|GODMODE) '; p.ride('goto', *OUTDOORS)
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    p.command('nobody dies on this one', 'puppet.cargo', ['godmode', 'on'], r'^GODMODE', capture=show, stop=False); job('a new draft', 'new', expect=r'^STRANDBOX new')
    p.pad('F6: up', 'key F6 250', 'wait 4000', 'press B 120', 'wait 400', 'key E 2500', 'wait 800', expect=r'^STRANDBOX flying', capture=show, stop=True)
    mark = p.mark(); at = {}
    for group, x0, y0, step, apart in ((KINDS[:6], 1160, 262, 6, '16'), (KINDS[6:], 1120, 235, 12, '48')):
        ids = []
        for i, (kind, _) in enumerate(group):
            rec, _t = job(kind, 'put', kind, f'{x0 + step * i}', '149', f'{y0}', expect=r'placed '); got = re.findall(r'placed \S+ \((o\d+)\)', '\n'.join(rec['lines'])); ids += got
            if got: at[kind] = got[0]
        job('the first of them', 'sel', ids[0])
        for i in ids[1:]: job('and one more', 'seladd', i)
        job('in rows, each on its ground', 'set', 'arrange', 'grid' if len(ids) > 3 else 'line', expect=r'in (rows|a line)'); job('far enough apart', 'set', 'apart', apart)
    p.sleep(14); log = p.log()[mark:]; asked = {int(t) for t in re.findall(r'^STAGE o\d+ type (\d+) asked for as record [1-9]', log, re.M)}
    p.record('every kind was taken by the game', None, sorted(set(re.findall(r'^STAGE o\d+ type \d+ asked for as record \d+', log, re.M))), 'ok' if asked == {t for _, t in KINDS} else 'unexpected', missing=[k for k, t in KINDS if t not in asked])
    job('nothing chosen', 'sel', 'none'); p.pad('M: from above', 'key M 120', 'wait 5000', expect=r'^STRANDBOX view from above', capture=show); p.shot('build-above'); p.pad('M: back', 'key M 120', 'wait 2000')
    for kind, _ in KINDS:
        if kind not in at: continue
        job(kind + ': the one before it', 'sel', at[kind]); p.pad(kind + ': looked at', 'key PGDN 120', 'wait 700', 'key PGUP 120', 'wait 2200', expect=r'^STRANDBOX view to ', capture=show); p.shot('build-' + kind)
    p.pad('F6: down', 'key F6 150', 'wait 4000', capture=show); p.shot('build-ground')
    p.command('the draft closed', 'puppet.job', ['edit', 'close'], r'^STRANDBOX close', capture=show, kind='native', stop=False); rec, new = p.observe('all of it taken down', 20, show, until=r'^STAGE record \d+ taken down'); p.sleep(6); p.shot('build-gone')
    down = len(set(re.findall(r'^STAGE record (\d+) taken down', p.log()[mark:], re.M))); up = len(set(re.findall(r'asked for as record ([1-9]\d*)', p.log()[mark:]))); p.record(f'{up} built, {down} taken down', None, [], 'ok' if up == down else 'unexpected')


# Raw scenery of the game: (id, Location, UUID, x, y, yaw, how far back and how high the view stands).
SCENERY = (('tent', 'ds/models/building_blocks/assh/tent/assh_tent_b101/components/assh_tent_b101_c001', '3abd776db9c433118212b48c92102311', 1160, 268, 20, 13, 7),
           ('camp', 'ds/models/compound_blocks/manmade/tent/mnmd_tent_p017/base/mnmd_tent_p017', '74e66b9feceb3649ac46efa5e24a7778', 1186, 246, 0, 22, 11),
           ('ruin', 'ds/models/compound_blocks/ruin/building/ruin_buld_p005/base/ruin_buld_p005', 'f508bbfa7fb3303c90ad5ff245a747cf', 1125, 240, 45, 40, 22),
           ('wreck', 'ds/models/compound_blocks/assh/vehicle/assh_vhcl_p001/base/assh_vhcl_p001', 'f429b07d039d3cf3b5f210fcc7eac549', 1150, 278, 120, 9, 4))
def scenery(p):
    """The game's own scenery put where it never stood: loaded, seen, solid, moved, taken away."""
    import re, math
    show = r'^(SCENERY|FLYCAM|RIDE) '; p.ride('goto', *OUTDOORS); lab = lambda what, *line, **k: p.command(what, 'puppet.environment', ['scenery', *line], k.pop('expect', r'^SCENERY \d+ asked for'), capture=show, kind='native', **k)
    fly = lambda what, *line: p.command(what, 'puppet.flycam', list(line), r'^FLYCAM ', capture=show, kind='native', stop=False)
    top = lambda: next(iter(re.findall(r'hit (?:at )?' + r'(-?[\d.]+)[ ,]+' * 2 + r'(-?[\d.]+)', p.log()[-3000:])[-1:]), None)
    at = {}
    for name, where, uuid, x, y, yaw, back, high in SCENERY:
        mark = p.mark(); rec, _ = lab(name, 'put', name, where, uuid, x, y, 'g', yaw, expect=r'^SCENERY ' + name + r' wanted at', bad=r'no such place|unknown line', stop=True)
        got = re.findall(r'^SCENERY \S+ wanted at (\S+) (\S+) (\S+)', '\n'.join(rec['lines']), re.M); at[name] = tuple(map(float, got[0])) if got else (x, y, 149)
        p.observe(name + ' stands', 45, show, until=r'^SCENERY ' + name + r' stands', bad=r'not tried again|SCENERY unavailable', offset=mark, stop=True)
        if name == 'tent': p.sleep(2); p.shot('scenery-first')
    fly('out of the body', 'on'); p.sleep(2)
    for name, _w, _u, x, y, _yaw, back, high in SCENERY:
        z = at[name][2]; fly(name + ' looked at', 'goto', x - back * .7071, y - back * .7071, z + high, 45, math.degrees(math.atan2(high - 2, back))); p.sleep(4); p.shot('scenery-' + name)
        fly(name + ' from right above', 'goto', x, y, z + 40, 0, 89); p.sleep(1); fly(name + ': what is under the view', 'aim', '100')
    lab('the tent moved', 'move', 'tent', 1166, 274, 'g', 110); p.sleep(3); z = at['tent'][2]
    fly('where it was', 'goto', 1160 - 9, 268 - 9, z + 7, 45, 20); p.sleep(3); p.shot('scenery-moved'); fly('back to Sam', 'off'); p.sleep(3)
    p.ride('goto', '1186', '228', '165'); p.shot('scenery-camp-before'); p.pad('he runs into the camp tent', 'key W 6000', 'wait 500'); p.command('where he is', 'puppet.ride', ['status'], r'^RIDE', capture=show, stop=False); p.shot('scenery-camp-after')
    mark = p.mark(); lab('all of it away', 'clear'); p.observe('the last file let go', 30, show, until=r'^SCENERY file \S*ruin\S* let go', offset=mark); p.sleep(3); p.shot('scenery-gone')


# A MULE camp and a dead street, piece by piece: what, x, y, facing, raised by (dm), tilted by.
CAMP = (('mnmd_tent_p017', 1176, 262, 0, 0, 0), ('mnmd_tent_p028', 1196, 262, 90, 0, 0), ('assh_tent_b103_c001', 1186, 280, 180, 0, 0), ('mnmd_fenc_p011', 1168, 274, 90, 0, 0), ('assh_sdbg_b001_c001', 1172, 278, 45, 0, 0),
        ('assh_sdbg_b001_c001', 1175, 280, 0, 0, 0), ('mnmd_brcd_b001_c001', 1202, 274, 30, 0, 0), ('assh_vhcl_p001', 1192, 288, 60, 0, 0), ('assh_vhcl_p004', 1164, 288, 120, 0, 0))
STREET = (('ruin_buld_p005', 1120, 230, 0, 0, 0), ('ruin_buld_p009', 1160, 215, 270, 0, 0), ('a02_ruin_buld_p011', 1135, 262, 90, 0, 0), ('ruin_wall_p002', 1105, 262, 180, 0, 0), ('mnmd_rbbl_b104_c001', 1140, 245, 0, 0, 0), ('assh_vhcl_p001', 1130, 250, 200, 0, 0), ('mnmd_rbbl_b104_c001', 1125, 252, 80, 5, 20))
def party(p):
    """"The short way", "On a strand", "Off the island" and "Hide and seek", made and played alone: through both pairs of portals, on three strands one after another, on the island as the ground turns to tar, and in the dark as the one who seeks."""
    import re
    show = r'^(STRANDBOX|PARTY|WILD|JOB|FLYCAM made|GODMODE) '; x, y, z = 1125, 255, 146
    fly = lambda what, *line, expect=r'^FLYCAM ': p.command(what, 'puppet.flycam', [str(v) for v in line], expect, capture=show, kind='native', stop=False)
    job = lambda what, *line, expect=r'^STRANDBOX ': p.command(what, 'puppet.job', ['edit', *[str(v) for v in line]], expect, capture=show, kind='native', stop=False)
    at_ground = lambda east, north, yaw: (p.ride('goto', f'{east:.2f}', f'{north:.2f}', f'{float(ground(p, round(east, 2), round(north, 2))) + .4:.2f}', yaw), fly('the camera that way', 'behind', yaw), p.sleep(1))   # he runs where it looks

    def made(what, view):
        p.ride('goto', *OUTDOORS); job('a new draft', 'new'); at = p.mark(); p.pad('F6', 'key F6 250', 'wait 2500', 'press B 350', 'wait 500', expect=r'^STRANDBOX flying', capture=show, stop=True); fly('east', 'look', 90, 10)
        fly('made', 'make', what, x, y, z, expect=r'^FLYCAM made'); p.sleep(7); log = p.log()[at:]; fly('all of it', 'goto', *view); p.sleep(4); p.shot('party-' + what[6:] + '-air')
        p.pad('played', 'press START 150', 'wait 16000', expect=r'^JOB state held -> running', capture=show, stop=True); p.shot('party-' + what[6:] + '-start'); return log
    p.command('nobody dies on this one', 'puppet.cargo', ['godmode', 'on'], r'^GODMODE', capture=show, stop=False)
    log = made('start:portals', (x + 40, y + 70, z + 34, 160, 14)); doors = [tuple(float(v) for v in m) for m in re.findall(r'STRANDBOX put portal (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)', log)]; p.check('five doors less one', len(doors) == 4, str(doors)) if hasattr(p, 'check') else None
    at_ground(doors[0][0] - 5, doors[0][2], 90); p.sleep(1.5); p.shot('party-portal-before'); at = p.mark(); p.pad('into the first', 'key W 2600', 'wait 60', expect=r'^PARTY through portal', capture=show, stop=True); p.shot('party-portal-out')
    p.sleep(2); p.pad('over the edge', 'key W 6500', 'wait 60'); p.shot('party-portal-fall'); p.observe('out of the last one', 8, show, until=r'^PARTY through portal \S+ out of \S+, \d\d+ km/h', offset=at); p.sleep(.8); p.shot('party-portal-shot'); p.sleep(4); p.shot('party-portal-down')
    job('stopped', 'back'); job('closed', 'close')
    made('start:strands', (x + 120, y - 120, z + 30, 0, 12)); at_ground(x, y, 90); p.command('he swings by himself', 'puppet.wild', ['swing', '70'], r'^WILD swing', capture=show, kind='native', stop=False)   # strandbot.h
    for k in range(9): p.sleep(1.6); p.shot(f'party-strand-{k}')
    p.observe('through every gate and home', 60, show, until=r'^JOB state running -> finished', bad=r'^WILD he was put')
    job('stopped', 'back'); job('closed', 'close')
    made('start:sumo', (x + 10, y - 40, z + 26, 40, 24)); p.ride('goto', f'{x + 44:.1f}', f'{y:.1f}', f'{z + 4:.1f}', '90'); p.sleep(20); p.shot('party-sumo'); job('stopped', 'back'); job('closed', 'close')
    made('start:hide', (x - 40, y - 30, z + 40, 60, 22)); p.shot('party-blind'); p.sleep(30); p.shot('party-seeks'); job('stopped', 'back'); job('closed', 'close')


def onto(p, piece, up, lead=.5):
    """Sam put on top of a piece of the job that is on its way, by where the last seconds took it."""
    import re, math
    _, new = p.command('where it goes', 'puppet.environment', ['scenery', 'watch', '2500'], r'^MOVES at ', capture=r'^MOVES he', kind='native', stop=False); at = p.mark(); p.sleep(1.4)
    rows = [tuple(map(float, m)) for m in re.findall(r'^MOVES at (\S+) .*?\b' + piece + r' (\S+) (\S+) (\S+)', p.log()[at:], re.M)]
    if len(rows) < 6: return
    a, b = rows[-6], rows[-1]; dt = b[0] - a[0]; v = [(b[k] - a[k]) / dt for k in (1, 2, 3)]; h = math.degrees(math.atan2(v[1], v[0]))
    p.ride('place', *[f'{b[k + 1] + v[k] * lead + (up if k == 2 else 0):.2f}' for k in range(3)], f'{h:.0f}'); p.command('the camera that way', 'puppet.flycam', ['behind', f'{90 - h:.0f}'], r'^FLYCAM ', capture=r'^FLYCAM', kind='native', stop=False)
def rides(p):
    """Scenery along a route: the ferry and the train of the shelf Moving with Sam on them, "Big Blue" walked with, left alone and held up, and the freighter in the sky with Sam on deck."""
    import json, re
    show = r'^(STRANDBOX|MOVES|PARTY|JOB|FLYCAM made|GODMODE|PICKS) '; x, y, z = 1125, 255, 146
    fly = lambda what, *line, expect=r'^FLYCAM ': p.command(what, 'puppet.flycam', [str(v) for v in line], expect, capture=show, kind='native', stop=False)
    job = lambda what, *line, expect=r'^STRANDBOX ': p.command(what, 'puppet.job', ['edit', *[str(v) for v in line]], expect, capture=show, kind='native', stop=False)
    at_ground = lambda east, north, yaw, up=.4: (p.ride('goto', f'{east:.2f}', f'{north:.2f}', f'{float(ground(p, round(east, 2), round(north, 2))) + up:.2f}', yaw), fly('the camera that way', 'behind', yaw), p.sleep(1))

    def made(what, view, *more):
        p.ride('goto', *OUTDOORS); job('a new draft', 'new'); at = p.mark(); p.pad('F6', 'key F6 250', 'wait 2500', 'press B 350', 'wait 500', expect=r'^STRANDBOX flying', capture=show, stop=True); fly('east', 'look', 90, 10)
        fly('made', 'make', what, x, y, z, expect=r'^FLYCAM made'); p.sleep(5)
        for line in more: job(line, *line.split(' '))
        fly('all of it', 'goto', *view); p.sleep(5); p.shot('rides-' + what[6:] + '-air'); p.sleep(3); p.shot('rides-' + what[6:] + '-air2')
        p.pad('played', 'press START 150', 'wait 16000', expect=r'^JOB state held -> running', capture=show, stop=True); return p.log()[at:]
    p.command('nobody dies on this one', 'puppet.cargo', ['godmode', 'on'], r'^GODMODE', capture=show, stop=False)
    for what, view in (('scene:ferry', (x + 40, y - 60, z + 30, 10, 20)), ('scene:train', (x, y - 90, z + 60, 5, 24))):
        made(what, view, 'put checkpoint 1300 146 300', 'put finish 1330 146 300', 'sel none'); at = p.mark(); at_ground(x + (0 if 'ferry' in what else -8), y, 90, 5 if 'train' in what else 1.8); p.sleep(2.5); p.shot('rides-' + what[6:] + '-on'); onto(p, 'o1', 4.6 if 'train' in what else 1.4)
        for i in range(3): p.sleep(3); p.shot(f'rides-{what[6:]}-on{i}')
        p.observe('he stands on it', 3, show, until=r'^MOVES he stands on ', offset=at); job('stopped', 'back'); job('closed', 'close')
    made('start:escort', (x + 60, y - 70, z + 46, 20, 24)); at_ground(x + 22, y + 5, 90); p.sleep(4); p.shot('rides-escort-0')
    for i in range(1, 4): p.pad('beside it', 'key W 2600', 'wait 200'); p.shot(f'rides-escort-{i}')
    p.sleep(14); p.shot('rides-escort-alone'); job('stopped', 'back'); job('closed', 'close')
    made('start:ship', (x - 40, y - 300, z + 150, 10, 16)); p.shot('rides-ship-start'); p.ride('goto', f'{x - 60:.1f}', f'{y + 70:.1f}', f'{z + 95:.1f}', '90'); p.sleep(4); p.shot('rides-ship-deck'); p.sleep(12)
    for i in range(3): p.sleep(6); p.shot(f'rides-ship-{i}')
    job('stopped', 'back'); job('closed', 'close')


def ground(p, x, y):
    import re
    rec, new = p.command('the ground there', 'puppet.cargo', ['groundz', x, y], r'^GROUNDZ ', capture=r'^GROUNDZ ', stop=False); got = re.findall(r'^GROUNDZ \S+ \S+ (-?[\d.]+)', new, re.M)
    return got[0] if got else '149'
def pieces(p):
    """The scenery by its cards: seen in the hand, another look, placed, moved, a camp and a street of it, played in, and all of it gone."""
    import re
    show = r'^(SCENERY|STRANDBOX|JOB|GODMODE|FLYCAM AIM) '; p.ride('goto', *OUTDOORS)
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    p.command('nobody dies on this one', 'puppet.cargo', ['godmode', 'on'], r'^GODMODE', capture=show, stop=False); job('a new draft', 'new', expect=r'^STRANDBOX new')
    p.pad('F6: up', 'key F6 250', 'wait 4000', 'press B 120', 'wait 400', 'key E 1500', 'look 0 -1 300', 'wait 1200', expect=r'^STRANDBOX flying', capture=show, stop=True)
    p.pad('the catalogue: Camps', 'press BACK 120', 'wait 500', *['press RB 120', 'wait 250'] * 7, 'wait 500'); p.shot('pieces-shelf'); mark = p.mark()
    p.pad('the camp tent in the hand', 'press A 150', 'wait 2500', expect=r'^SCENERY in the hand stands', capture=show, stop=True); p.shot('pieces-hand')
    for i in range(3): p.pad('another look', 'press RIGHT 120', 'wait 2500', expect=r'^SCENERY in the hand stands', capture=show); p.shot(f'pieces-look-{i}')
    p.pad('it goes where the view goes', 'look 1 0 500', 'wait 1200'); p.shot('pieces-follows')
    p.pad('placed', 'press A 150', 'wait 1500', expect=r'^STRANDBOX put scenery:', capture=show, stop=True); p.shot('pieces-placed')
    p.pad('another one in its place', 'press RIGHT 120', 'wait 2500', expect=r'^STRANDBOX set look scenery:', capture=show); p.pad('higher', 'press DOWN 120', 'wait 200', 'press DOWN 120', 'wait 200', *['press RIGHT 120', 'wait 150'] * 8, 'wait 800', expect=r'^STRANDBOX set lift ', capture=show); p.shot('pieces-raised')
    p.pad('held and moved', 'hold A 400', 'stick 1 0 1200 A', 'wait 300', expect=r'^STRANDBOX drag end', capture=show); p.shot('pieces-dragged'); p.pad('back a few steps', 'press B 120', 'wait 200', *['press LS 120', 'wait 200'] * 3, 'wait 800')
    for what, group in (('camp', CAMP), ('street', STREET)):
        ids = []
        for piece, x, y, yaw, lift, tilt in group:
            rec, _t = job(piece, 'put', 'scenery:' + piece, x, ground(p, x, y), y, yaw, expect=r'placed '); ids += re.findall(r'placed \S+ \((o\d+)\)', '\n'.join(rec['lines']))
            if lift: job('raised', 'set', 'lift', lift)
            if tilt: job('tilted', 'set', 'tilt', tilt)
        p.sleep(3)
    p.command('what stands', 'puppet.environment', ['scenery', 'list'], r'^SCENERY \d+ asked for', capture=show); job('MULEs at the tents', 'put', 'mule', '1186', '149', '270'); job('five of them', 'set', 'count', '5')
    fly = lambda what, *line: p.command(what, 'puppet.flycam', list(line), r'^FLYCAM ', capture=show, kind='native', stop=False); job('nothing chosen', 'sel', 'none')
    fly('the camp', 'goto', 1160, 240, 163, 40, 22); p.sleep(4); p.shot('pieces-camp'); fly('the street', 'goto', 1150, 280, 166, 205, 16); p.sleep(4); p.shot('pieces-street')
    p.pad('F6: back to Sam', 'key F6 150', 'wait 5000', capture=show); p.awake(); p.ride('goto', '1140', '272', '165'); p.shot('pieces-sam'); p.ride('place', '1176', '248', ground(p, 1176, 248), '0'); p.awake(); p.shot('pieces-tent-before'); p.pad('he runs at the camp tent', 'key W 5000', 'wait 500'); p.shot('pieces-tent-after')
    p.ride('place', '1192', '282', ground(p, 1192, 282), '0'); p.pad('and at the car', 'key W 3000', 'wait 500'); p.shot('pieces-car')
    p.command('the draft closed', 'puppet.job', ['edit', 'close'], r'^STRANDBOX close', capture=show, kind='native', stop=False); p.observe('all of it gone', 30, show, until=r'^SCENERY file \S*ruin\S* let go'); p.shot('pieces-gone')


def town(p):
    """How much of it a game holds: the camp and the street copied until about 140 pieces stand, the pictures a second before and after."""
    import re, time
    show = r'^(SCENERY|STRANDBOX|GODMODE) '; p.ride('goto', *OUTDOORS)
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    fly = lambda what, *line: p.command(what, 'puppet.flycam', list(line), r'^FLYCAM ', capture=r'^FLYCAM ', kind='native', stop=False)
    def pace(what):
        rows = []
        for _ in range(2):
            new = fly('pictures so far', 'status')[1]; m = re.search(r'^FLYCAM status .*?frames (\d+)', new, re.M); rows += [(time.time(), int(m[1]))] if m else []; p.sleep(6)
        got = (rows[1][1] - rows[0][1]) / (rows[1][0] - rows[0][0]) if len(rows) == 2 else 0
        stands = p.command('what stands', 'puppet.environment', ['scenery', 'list'], r'^SCENERY \d+ asked for', capture=show)[0]['lines'][-1:]; p.record(f'{what}: {got:.0f} pictures a second', None, stands, 'ok' if got else 'no line', pictures=round(got))
    p.command('nobody dies on this one', 'puppet.cargo', ['godmode', 'on'], r'^GODMODE', capture=show, stop=False); job('a new draft', 'new', expect=r'^STRANDBOX new')
    p.pad('F6: up', 'key F6 250', 'wait 4000', 'press B 120', 'wait 400', expect=r'^STRANDBOX flying', capture=show, stop=True); fly('over it', 'goto', 1150, 190, 215, 0, 35); pace('nothing yet')
    for piece, x, y, yaw, lift, tilt in CAMP + STREET: job(piece, 'put', 'scenery:' + piece, x, ground(p, x, y), y, yaw, expect=r'placed ')
    pace('one'); p.shot('town-1'); size, dx = 17, 0
    for k, (x, y) in enumerate(((1255, 262), (1176, 380), (1176, 500))):
        job('all of it', 'selnear', '1176', '149', '262', str(150 if not k else 260 if k == 1 else 420)); job('and as much again', 'dup', x, ground(p, x, y), y, expect=r'copied '); p.sleep(8); pace(f'copied {k + 1} times'); p.shot(f'town-{k + 2}')
    job('nothing chosen', 'sel', 'none'); fly('from far', 'goto', 1150, 60, 330, 0, 35); p.sleep(4); pace('from far'); p.shot('town-far')
    p.pad('F6: back to Sam', 'key F6 150', 'wait 5000', capture=show); p.shot('town-sam'); mark = p.mark()
    p.command('the draft closed', 'puppet.job', ['edit', 'close'], r'^STRANDBOX close', capture=show, kind='native', stop=False); p.observe('all of it gone', 30, show, until=r'^SCENERY file \S*ruin\S* let go', offset=mark); p.shot('town-gone')


def scenes(p):
    """The ready-made scenes, each from its card: seen whole in the hand, placed in one press, looked at from the air and by Sam, and taken away in one."""
    show = r'^(SCENERY|STRANDBOX|GODMODE) '; p.ride('goto', *OUTDOORS)
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    fly = lambda what, *line: p.command(what, 'puppet.flycam', list(line), r'^FLYCAM ', capture=r'^FLYCAM aim', kind='native', stop=False)
    p.command('nobody dies on this one', 'puppet.cargo', ['godmode', 'on'], r'^GODMODE', capture=show, stop=False); job('a new draft', 'new', expect=r'^STRANDBOX new')
    p.pad('F6: up', 'key F6 250', 'wait 4000', 'press B 120', 'wait 400', expect=r'^STRANDBOX flying', capture=show, stop=True)
    for name in ('MULE camp', 'Dead street', 'Container yard', 'Roadblock', 'Trench', 'Bombed square'):
        tag = name.lower().replace(' ', '-'); fly('over the field', 'goto', 1180, 238, 172, 0, 38); p.sleep(1)
        p.pad(name + ': its card', 'press BACK 120', 'wait 500', *(['press RB 120', 'wait 250', 'press RB 120', 'wait 250'] if tag == 'mule-camp' else ['press RIGHT 120', 'wait 250']), 'wait 400', 'press A 150', 'wait 2500', capture=show); p.shot(f'scene-{tag}-hand')
        p.pad(name + ': placed', 'press A 150', 'wait 3500', expect=r'^STRANDBOX group', bad=r': refused', capture=show); job('nothing chosen', 'sel', 'none'); fly('looked at', 'goto', 1180 - 34, 250 - 30, 178, 45, 30); p.sleep(2); p.shot(f'scene-{tag}-air')
        fly('from the ground', 'goto', 1180, 243, float(ground(p, 1180, 243)) + 1.8, 0, 2); p.sleep(2); p.shot(f'scene-{tag}-ground'); job('all of it', 'undo'); p.sleep(3)
    job('closed', 'close')


def sights(p):
    """Sam on foot in the scenes: what they look like to a player, and that he cannot walk through a container or a wall of sandbags."""
    import re
    show = r'^(SCENERY|STRANDBOX|GODMODE|FLYCAM) '; p.ride('goto', *OUTDOORS)
    job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    fly = lambda what, *line: p.command(what, 'puppet.flycam', list(line), r'^FLYCAM ', capture=r'^FLYCAM aim', kind='native', stop=False)
    def sam():
        m = re.search(r' sam (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)', p.command('where Sam is', 'puppet.flycam', ['status'], r'^FLYCAM status', capture=r'^FLYCAM ')[1]); return tuple(map(float, m.groups())) if m else (0, 0, 0)
    p.command('nobody dies on this one', 'puppet.cargo', ['godmode', 'on'], r'^GODMODE', capture=show, stop=False)
    # The scenes stand the way his camera looks after a fresh start (157 degrees); a spot is so far behind its middle, and to its right.
    look = math.radians(157); mid = (1192, 262)
    for k, (name, spots) in enumerate((('MULE camp', ((-26, 0), (-5, 6))), ('Dead street', ((-22, 0), (14, -14))), ('Container yard', ((-12, 0), (-4, 12))), ('Trench', ((-13, 0),)))):
        job('a new draft', 'new', expect=r'^STRANDBOX new'); p.awake()
        p.pad('F6: up', 'key F6 250', 'wait 4000', 'press B 120', 'wait 400', expect=r'^STRANDBOX flying', capture=show, stop=True); fly('over the field', 'goto', mid[0] - 31 * math.sin(look), mid[1] - 31 * math.cos(look), 172, 157, 38); p.sleep(1)
        go = (['press RB 120', 'wait 250'] * 2, ['press RIGHT 120', 'wait 250'], ['press RIGHT 120', 'wait 250'], ['press RIGHT 120', 'wait 250'] * 2)[k]   # from the checkpoint two shelves on, then from the last card
        p.pad(name + ': its card', 'press BACK 120', 'wait 500', *go, 'press A 150', 'wait 2500', capture=show)
        p.pad(name + ': placed', 'press A 150', 'wait 3500', expect=r'^STRANDBOX group', bad=r': refused', capture=show); p.shot(f'sight-{k}-air'); p.pad('back to Sam', 'key F6 150', 'wait 5000', capture=show); p.awake()
        for i, (ahead, aside) in enumerate(spots):
            x, y = round(mid[0] + ahead * math.sin(look) + aside * math.cos(look), 1), round(mid[1] + ahead * math.cos(look) - aside * math.sin(look), 1)
            p.ride('place', x, y, ground(p, x, y), 157, wait=4); p.awake(); p.shot(f'sight-{k}-sam-{i}'); a = sam(); p.pad('he runs straight ahead', 'key W 4000', 'wait 400', capture=show); b = sam()
            p.record(f'{name} {i}: he came {math.dist(a, b):.1f} m', None, [f'{a} -> {b}'], 'ok'); p.shot(f'sight-{k}-ran-{i}')
        job('closed', 'close'); p.sleep(3)


def paths(p):
    """Whether enemies find their way: three MULEs come for Sam over open ground, then with a wall of six containers between them and him."""
    import re, json, time
    show = r'^(STRANDBOX|JOB|SPAWNREG|GODMODE|SCENERY) '; job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    p.command('nobody dies on this one', 'puppet.cargo', ['godmode', 'on'], r'^GODMODE', capture=show, stop=False); took = {}
    for wall in (False, True):
        p.ride('place', '1180', '240', ground(p, 1180, 240), '0'); job('a new draft', 'new', expect=r'^STRANDBOX new'); job('somewhere to go', 'put', 'checkpoint', '1180', '149', '480', expect=r'placed checkpoint')
        if wall: job('a container', 'put', 'scenery:assh_cntn_b101_c001', '1165', ground(p, 1165, 258), '258', '0', expect=r'placed '); job('six in a row', 'set', 'row', '6', expect=r'6 in a row')
        job('MULEs beyond', 'put', 'mule', '1180', ground(p, 1180, 290), '290', '3', expect=r'placed mule'); job('their way leads to him', 'put', 'patrol', '1180', ground(p, 1180, 246), '246', expect=r'walks here'); job('and stay there', 'set', 'route', 'once')
        p.awake(); mark = p.mark(); job('played', 'dry', expect=r'^JOB state held -> running', secs=30); p.observe('they come', 60, show, until=r'^SPAWNREG group .* mule ready in', offset=mark)
        tag = (re.findall(r'^JOB action spawn .* tag (\d+)', p.log()[mark:], re.M) or ['1'])[-1]; start = time.time(); near = None; way = []
        for k in range(22):
            new = p.command('where they are', 'puppet.cargo', ['spawnmembers', 'tag', tag], r'^SPAWNMEMBERS ', capture=r'^SPAWNMEMBERS none', settle=.3)[1]; m = re.search(r'^SPAWNMEMBERS (\{.*\})', new, re.M)
            d = [round(float(x['porter_m']), 1) for x in (json.loads(m[1])['members'] if m else []) if x.get('porter_m') is not None]; way.append((round(time.time() - start), d))
            if k in (3, 8): p.shot(f'paths-{"wall" if wall else "open"}-{k}')
            if d and min(d) < 9: near = near or round(time.time() - start); break
            p.sleep(3)
        took[wall] = near; p.record(f'{"round the wall" if wall else "in the open"}: the first of them there after {near} s', None, [str(way)], 'ok' if near else 'unexpected'); p.shot(f'paths-{"wall" if wall else "open"}-end')
        job('closed', 'close', stop=False); p.sleep(6)
    print('paths', took)


def nearest(p, tag, reach=9, tries=22):
    """How long until one of the group is within `reach` metres of Sam, and how near they were every few seconds."""
    import json, re, time
    start, way = time.time(), []
    for _ in range(tries):
        new = p.command('where they are', 'puppet.cargo', ['spawnmembers', 'tag', tag], r'^SPAWNMEMBERS ', capture=r'^SPAWNMEMBERS none', settle=.3)[1]; m = re.search(r'^SPAWNMEMBERS (\{.*\})', new, re.M)
        d = [round(float(x['porter_m']), 1) for x in (json.loads(m[1])['members'] if m else []) if x.get('porter_m') is not None]; way.append((round(time.time() - start), d))
        if d and min(d) < reach: return round(time.time() - start), way
        p.sleep(3)
    return None, way


def row(p):
    """A fence of forty from one piece, over uneven ground, seen from the air and from beside it."""
    show = r'^(STRANDBOX|SCENERY|JOB state) '; job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    p.ride('goto', *OUTDOORS); job('a new draft', 'new', expect=r'^STRANDBOX new')
    fly = lambda what, *line: p.command(what, 'puppet.flycam', list(line), r'^FLYCAM ', capture=r'^FLYCAM aim', kind='native', stop=False)
    for k, (piece, n) in enumerate((('mnmd_fenc_p013', 40), ('assh_cntn_b101_c001', 12))):
        y = 262 + 30 * k; job('one of it', 'put', f'scenery:{piece}', '1150', ground(p, 1150, y), y, '0', expect=r'placed '); job(f'{n} in a row', 'set', 'row', n, expect=rf'{n} in a row')
    p.sleep(6); fly('out of the body', 'on')
    for name, at in (('air', (1165, 215, 185, 0, 28)), ('along', (1146, 252, 156, 35, 6))): fly(name, 'goto', *at); p.sleep(3.5); p.shot(f'row-{name}')
    fly('back', 'off'); job('closed', 'close', stop=False); p.sleep(4)


def first_steps_again(p):
    # The list for who has not built before (mod/firststeps.h): the lab's copy has jobs of its own, so its file says that nothing was tried yet.
    if p.dry: return
    try: (p.M.parent / 'firststeps.txt').write_text('0 0\n')
    except Exception as e: print('   first steps not reset:', e)


def rowto(p):
    """Ctrl and click where a row ends: checkpoints evenly between two places, a fence end to end to where the view goes; each one step of undo."""
    show = r'^(STRANDBOX|SCENERY|JOB state) '; job = lambda what, *line, **k: p.command(what, 'puppet.job', ['edit', *line], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
    first_steps_again(p); p.ride('goto', *OUTDOORS); job('a new draft', 'new', expect=r'^STRANDBOX new')
    p.pad('F6: up, looking down', 'key F6 250', 'wait 2500', 'press B 120', 'wait 400', 'key E 2500', 'look 0 -1 450', 'wait 1500', expect=r'^STRANDBOX flying', capture=show, stop=True)
    p.pad('Ctrl and click with nothing chosen', 'key CTRL+LMB 150', 'wait 900', capture=show); p.shot('rowto-nothing')
    p.pad('the first checkpoint', 'key 1 120', 'wait 200', 'press A 150', 'wait 800', expect=r'^STRANDBOX put checkpoint', capture=show, stop=True)
    p.pad('Ctrl and click where the row ends', 'key D 3500', 'key CTRL+LMB 150', 'wait 900', expect=r'^STRANDBOX row .* in a row', capture=show, stop=True); p.shot('rowto-checkpoints')
    p.pad('more of them: the setting', 'key RIGHT 120', 'wait 500', 'key RIGHT 120', 'wait 900', expect=r'^STRANDBOX set row', capture=show); p.shot('rowto-more')
    p.pad('the row to somewhere else', 'key W 1500', 'key CTRL+LMB 150', 'wait 900', expect=r'^STRANDBOX row .* in a row', capture=show); p.shot('rowto-elsewhere'); p.pad('away from it', 'key D 1500', 'wait 300', capture=show)
    job('one piece of fence', 'put', 'scenery:mnmd_fenc_p013', '1150', ground(p, 1150, 262), 262, '0', expect=r'placed ')
    p.pad('to where the view is', 'key CTRL+LMB 150', 'wait 3500', expect=r'^STRANDBOX row .* in a row', capture=show); p.shot('rowto-fence')
    p.pad('one step back', 'key BACK 120', 'wait 2500', expect=r'^STRANDBOX undo', capture=show); p.shot('rowto-undone')
    p.pad('F6: down', 'key F6 150', 'wait 3000', expect=r'^FLYCAM stopped', capture=FLY); job('closed', 'close', stop=False); p.sleep(3)


def letters(p):
    """Which letters the game's own feed and caption can write, the list of keys, the catalogue and the finder in the game's language."""
    for k, line in enumerate(('Привет,_мир_Ёж', '你好，世界_配达员', '日本語のテスト_かな', '한국어_시험', 'Grüße,_ça_va,_señor,_ação,_Łódź', 'You_keep_your_cargo.')):
        p.command(f'in the feed and as a caption: {line}', 'puppet.environment', ['sky', 'say', line], r'^SAY ', capture=r'^(SAY|OVERLAY language) ', kind='native', stop=False); p.sleep(2.5); p.shot(f'letters-{k}'); p.sleep(3.5)
    p.sleep(8); p.command('the list of keys', 'puppet.help', ['show'], r'^HELP shown', capture=r'^HELP ', kind='native', stop=False); p.sleep(1); p.shot('letters-keys'); p.command('away', 'puppet.help', ['hide'], r'^HELP hidden', capture=r'^HELP ', kind='native', stop=False)
    first_steps_again(p)
    p.command('a new draft', 'puppet.job', ['edit', 'new'], r'^STRANDBOX new', capture=FLY, kind='native', stop=False)
    p.pad('F6: up', 'key F6 250', 'wait 3000', expect=r'^STRANDBOX flying', capture=FLY); p.shot('letters-catalogue')
    p.pad('close it, look down', 'press B 120', 'wait 400', 'key E 1500', 'look 0 -1 450', 'wait 1500', capture=FLY); p.shot('letters-building')
    p.pad('one thing, chosen and set', 'key W 900', 'key 1 120', 'wait 200', 'press A 150', 'wait 600', 'press RIGHT 120', 'wait 900', capture=FLY); p.shot('letters-steps')
    p.pad('every key', 'key H 150', 'wait 900', capture=FLY); p.shot('letters-allkeys'); p.pad('F6: down', 'key F6 150', 'wait 3000', expect=r'^FLYCAM stopped', capture=FLY)


def gallery(p):
    """Every piece of every card once, in rows in the air, from the smallest to the largest: a picture a page. GALLERY=card,card: only those."""
    import os, re
    from pathlib import Path
    text = open(Path(__file__).resolve().parents[3] / 'mod/scenerykinds_data.h').read(); cards = [(a, int(n)) for a, n in re.findall(r'^\{"(\w+)","[^"]+","\w+",\d+,(\d+),\d+\},$', text, re.M)]
    only = [c for c in os.environ.get('GALLERY', '').split(',') if c]; show = r'^(SCENERY show|GODMODE) '; p.ride('goto', *OUTDOORS)
    fly = lambda what, *line: p.command(what, 'puppet.flycam', list(line), r'^FLYCAM ', capture=r'^FLYCAM aim', kind='native', stop=False); fly('out of the body', 'on')
    for card, count in cards:
        if only and card not in only: continue
        at, page = 0, 0
        while at < count:
            rec, new = p.command(f'{card} from {at}', 'puppet.environment', ['scenery', 'show', card, at, '1150', '262', '230'], r'^SCENERY show ', capture=show, kind='native')
            m = re.search(r'^SCENERY show \S+ (\d+) to (\d+) of \d+, (\S+) by (\S+) m, (\S+) m high', new, re.M)
            if not m: break
            w, d, h = float(m[3]), float(m[4]), float(m[5]); far = max(w * .7, d * .95, h * 1.25, 1.6) + d / 2
            fly('looked at', 'goto', 1150 + w / 2, 262 + d / 2 - far * .87, 230 + h / 2 + far * .5, 0, 30); p.sleep(3.5); p.shot(f'gallery-{card}-{page}'); at = int(m[2]) + 1; page += 1
    p.command('all of it away', 'puppet.environment', ['scenery', 'clear'], r'^SCENERY 0 asked', capture=show, kind='native'); fly('back', 'off')


def surprise(p):
    """"Surprise me" three times: each another job, seen before it is placed, playable as it comes; the last one's things set out in a circle."""
    import re
    show = r'^(STRANDBOX|JOB|JOBCARGO|JOBVEHICLE|SPAWNREG|TRAPSYNC|GODMODE) '; p.ride('goto', *OUTDOORS); names = []
    p.command('nobody dies on this one', 'puppet.cargo', ['godmode', 'on'], r'^GODMODE', capture=show, stop=False)
    for i in range(3):
        p.command('a new draft', 'puppet.job', ['edit', 'new'], r'^STRANDBOX new', capture=show, kind='native')
        p.pad('the catalogue', 'key F6 250', 'wait 4500', *['press RIGHT 120', 'wait 250'] * 9, 'wait 300', expect=r'^STRANDBOX flying', capture=show, stop=True); p.shot(f'surprise-card-{i}') if not i else None
        p.pad('in the hand', 'press A 150', 'wait 500', 'key E 3000', 'look 0 -1 420', 'wait 1500'); p.shot(f'surprise-hand-{i}')
        rec, _ = p.pad('placed', 'press A 150', 'wait 5000', expect=r'^STRANDBOX put start ', bad=r': refused', capture=show, stop=True); p.shot(f'surprise-air-{i}')
        names += re.findall(r'^STRANDBOX write ([^:]+):', '\n'.join(rec['lines']), re.M)
        mark = p.mark(); p.pad('played', 'press START 150', 'wait 14000', expect=r'^JOB state held -> running', capture=show, stop=True); p.shot(f'surprise-play-{i}')
        p.pad('back', 'key F6 200', 'wait 5000')
        if i == 2:
            job = lambda n, *a, **k: p.command(n, 'puppet.job', ['edit', *a], k.pop('expect', r'^STRANDBOX '), capture=show, kind='native', **k)
            for k in range(6): job('a checkpoint', 'put', 'checkpoint', f'{1165 + 9 * k}', '149', f'{262 + (k * 37) % 23}')
            job('chosen', 'selnear', '1187', '149', '273', '34')
            for how in ('ring', 'line', 'grid'): job(how, 'set', 'arrange', how, expect=r'in (a circle|a line|rows)'); p.sleep(2); p.shot(f'surprise-{how}')
            job('nothing chosen', 'sel', 'none'); p.pad('the shelf of everything in it', 'key P 120', 'wait 700', 'press LB 120', 'wait 700', 'press RIGHT 120', 'wait 700'); p.shot('surprise-placed-shelf')
            p.pad('go to it', 'press A 150', 'wait 1500', expect=r'^STRANDBOX taken: see ', capture=show); p.shot('surprise-placed-there')
        p.command('closed', 'puppet.job', ['edit', 'close'], r'^STRANDBOX close', capture=show, kind='native', stop=False); p.sleep(3)
    print('names', names)


def whole_job(which, name):
    """One of the catalogue's whole jobs, taken and placed by the buttons, played from the air and finished as a player would."""
    def step(p):
        import re, time
        show = r'^(STRANDBOX|JOB|JOBCARGO|JOBVEHICLE|SPAWNREG|TRAPSYNC|GODMODE) '
        p.ride('goto', *OUTDOORS)
        p.command('nobody dies on this one', 'puppet.cargo', ['godmode', 'on'], r'^GODMODE', capture=show, stop=False)
        p.command('a new draft', 'puppet.job', ['edit', 'new'], r'^STRANDBOX new', capture=show, kind='native')
        p.pad('F6: the catalogue', 'key F6 250', 'wait 3000', *['press RIGHT 120', 'wait 200'] * which, 'press A 150', 'wait 500', expect=r'^STRANDBOX flying', capture=show, stop=True)
        rec, _ = p.pad(f'{name}: placed', 'key E 2500', 'look 0 -1 420', 'wait 1200', 'press A 150', 'wait 3000', expect=r'^STRANDBOX put start ', bad=r': refused', capture=show, stop=True); p.shot(f'whole-{name}-air')
        put = [(m[0], float(m[1]), float(m[3]), float(m[2])) for l in rec['lines'] for m in re.findall(r'^STRANDBOX put (\S+) (\S+) (\S+) ([\d.-]+)', l)]   # what, x, y, z of the game
        where = lambda what: [q[1:] for q in put if q[0] == what]
        mark = p.mark(); p.pad('played', 'press START 150', 'wait 16000', expect=r'^JOB state held -> running', capture=show, stop=True); p.shot(f'whole-{name}-start')
        go = lambda x, y, z: p.ds('cmd', 'puppet.ride', 'goto', f'{x:g}', f'{y:g}', f'{z + 1:g}')
        said = lambda rx: re.findall(rx, p.log()[mark:], re.M)
        if name == 'delivery':
            carried = lambda: int((said(r'^JOBCARGO \d of \d there, (\d) carried') or ['0'])[-1])
            for crate in ('o1', 'o2', 'o3'):
                at = said(rf'^JOBCARGO {crate} lies at (\S+) (\S+) (\S+)')
                if not at: continue
                x, y, z = map(float, at[-1]); had = carried()
                for k, (dx, dy, h) in enumerate(((-.9, 0, 0), (.9, 0, 180), (0, -.9, 90), (0, .9, 270)) * 2):
                    p.ds('cmd', 'puppet.ride', 'place', f'{x + dx:g}', f'{y + dy:g}', f'{z + .1:g}', str(h)); p.sleep(3)
                    p.pad(f'{crate}: picked up', *(['key E 1500', 'wait 3500'] if k % 2 == 0 else ['tap C', 'wait 1500', 'tap C', 'wait 3500', 'key E 1000', 'wait 3500']), capture=show)
                    if carried() > had: break
            p.shot('whole-delivery-carried'); go(*where('finish')[0])
        if name == 'race':   # no teleports in a race: 15 m at a time, as fast as a trike
            x, y, z = where('start')[0]
            for cx, cy, cz in where('checkpoint'):
                n = max(1, int(((cx - x) ** 2 + (cy - y) ** 2) ** .5 / 15) + 1)
                for i in range(1, n + 1): go(x + (cx - x) * i / n, y + (cy - y) * i / n, z + (cz - z) * i / n); p.sleep(.8)
                x, y, z = cx, cy, cz; p.sleep(1)
        if name == 'capture': go(*where('capture')[0]); p.sleep(60)
        if name == 'ambush':
            go(*where('area')[0]); p.observe('the ambush', 25, show, until=r'^SPAWNREG group .* mule ready in', offset=mark); p.sleep(5); p.shot('whole-ambush-sprung'); go(*where('checkpoint')[0])
        if name == 'waves':
            p.observe('the first of them', 60, show, until=r'^SPAWNREG group .* mule ready in', offset=mark); tag = (said(r'^JOB action spawn .* tag (\d+)') or ['1'])[-1]
            near, way = nearest(p, tag); p.record(f'they are at him after {near} s', None, [str(way)], 'ok' if near else 'unexpected'); p.shot('whole-waves-near'); p.command('closed', 'puppet.job', ['edit', 'close'], r'^STRANDBOX close', capture=show, kind='native', stop=False); p.sleep(6); return
        if name == 'boss':
            p.observe('the titan', 60, show, until=r'^SPAWNREG group .* titan ready in', offset=mark); p.sleep(12); p.shot('whole-boss-fight')
            for life in ('50', '1', '0'): p.command(f'the titan at {life} %', 'puppet.cargo', ['traplife', (said(r'tag (\d+)') or ['1'])[-1], '0', life], r'TRAPSYNC traplife|traplife', capture=r'TRAPSYNC|traplife', stop=False); p.sleep(6)
        p.observe('its end', 90, show, until=r'^JOB state running -> (finished|failed)', bad=r'^JOB state running -> failed', offset=mark); p.shot(f'whole-{name}-end')
        p.sleep(6); p.command('closed', 'puppet.job', ['edit', 'close'], r'^STRANDBOX close', capture=show, kind='native', stop=False); p.sleep(3)
    return step

def clear(p):
    # Nothing of the game's own HUD while he builds: the overlay has the picture, the notices and every key on H; all of it is back with Sam.
    hud = r'^(HUD |NOTICE test|STRANDBOX (flying|new)|FLYCAM)'
    p.ride('goto', *OUTDOORS); p.sleep(3); p.shot('clear-before')
    p.command('a new draft', 'puppet.job', ['edit', 'new'], r'^STRANDBOX new', capture=hud, kind='native', stop=True)
    p.pad('F6: the HUD goes', 'key F6 250', 'wait 3000', expect=r'^HUD out of the way', capture=hud, stop=True); p.shot('clear-flying')
    p.pad('a few things', 'key E 1800', 'look 0 -1 350', 'wait 600', 'press A 150', 'wait 500', 'key 8 120', 'wait 200', 'key W 1200', 'press A 150', 'wait 700', 'press B 120', 'wait 400', capture=hud)
    p.command('a notice', 'puppet.ride', ['notice'], r'^NOTICE test shown', capture=hud, kind='native'); p.sleep(1); p.shot('clear-notice')
    p.pad('H: every key', 'key H 120', 'wait 700', capture=hud); p.shot('clear-keys')
    p.pad('larger words', 'key PLUS 120', 'wait 900', expect=r'^OVERLAY size 125', capture=hud+r'|^OVERLAY'); p.shot('clear-larger')
    p.pad('and as they were', 'key MINUS 120', 'wait 500', expect=r'^OVERLAY size 100', capture=hud+r'|^OVERLAY')
    p.pad('H: away again', 'key H 120', 'wait 700', capture=hud); p.shot('clear-again')
    p.pad('F6: back to Sam, the HUD is back', 'key F6 150', 'wait 4000', expect=r'^HUD back', capture=hud); p.sleep(2); p.shot('clear-after')
    p.command('a notice in the game\'s own log', 'puppet.ride', ['notice'], r'^NOTICE test shown', capture=hud, kind='native'); p.sleep(1); p.shot('clear-log')
    p.command('closed', 'puppet.job', ['edit', 'close'], r'^STRANDBOX close', capture=hud, kind='native', stop=False)

STEPS = [('clear', 'native', 'the game\'s HUD gone while he builds, its notices and all keys in the overlay', clear), ('start', 'native', 'F6: Strandbox opens and the camera leaves Sam', start), ('up', 'native', 'up, and look down', up),
         ('build', 'native', 'place, drag, undo, an area', build), ('back', 'native', 'back to Sam, who walks', back), ('far', 'native', 'over a kilometre away and back', far),
         ('play', 'native', 'play the job from the air', play),
         ('near', 'native', 'an enemy placed with no trigger comes when Sam is near', near),
         ('stage', 'native', 'structures really there, copied, turned, deleted and gone', stage),
         ('cargo', 'native', 'a delivery made from the air, played to its end', cargo),
         ('car', 'native', 'a truck placed from the air, driven, gone with the job', car),
         ('loop', 'native', 'fly, build, play to the end, back in the same view', loop),
         ('link', 'native', 'an area linked with an enemy from the air', link),
         ('words', 'native', 'a patrol route, a message and a name from the air', words),
         ('match', 'native', 'a capture match in a storm, from the air to its end', match),
         ('boss', 'native', 'a titan placed from the air, met and gone with the job', boss),
         ('ui', 'native', 'the creator: catalogue, a whole job, rules, settings, undo, play', ui),
         ('mouse', 'native', 'the catalogue by keyboard and mouse', mouse),
         ('own', 'native', 'several things joined, kept as one of his own, placed again and forgotten', own),
         ('view', 'native', 'from above, thing by thing, and a test in which nothing hurts', view),
         ('here', 'native', 'a test from the point looked at, ended with F6', here),
         ('edits', 'native', 'redo, a name, a point of a route moved, only the chosen enemies, and everything gone with a new job', edits),
         ('pad', 'native', 'built, named and saved with a controller only', pad),
         ('stand', 'native', 'where the members of a group stand: side by side, on a circle, in rows', stand),
         ('chain', 'native', 'a group that waits for an area and for another group to be beaten, and 10 s more', chain),
         ('ambush', 'native', 'enemies that come to the porter: 60 m ahead of him, and around him', ambush),
         ('caught', 'native', 'BTs catch the porter, and soldiers stand around him once he is free', caught),
         ('cover', 'native', 'a ring round Sam goes behind him, not over him', cover),
         ('comes', 'native', 'a MULE, a Demens and a soldier that come for the porter on foot', comes),
         ('walkup', 'native', 'a measurement: how MULEs, Demens and soldiers come to the porter from 80 m away', walkup),
         ('enough', 'native', 'others that come once one of two waves is beaten', enough),
         ('goals', 'native', 'enemies that have to be beaten and a minute to stay alive', goals),
         ('everything', 'native', 'enemies, cargo and a vehicle stand there while he builds', everything),
         ('songs', 'native', 'the songs, heard in the catalogue, placed, and played with the job', songs),
         ('light', 'native', 'the light of a job: seen on its card, taken, played in, and gone with the job', light),
         ('night', 'native', 'a whole job at night: lamps that shine while it is built and while it is played', night),
         ('picks', 'native', 'things to pick up: seen while building, then played', picks),
         ('course', 'native', 'the obstacle course: placed, seen moving from the air, and played: he rides up with the lift', course),
         ('whole', 'native', 'a ready job as a whole (STRANDFLY_JOB, start:raid unless said), from the air, from one end and from its middle', whole),
         ('talk', 'native', 'a favour: somebody asks, he answers, and what waits for him is another thing with every answer', talk),
         ('walks', 'native', 'somebody to bring home, and a guide with a lantern', walks),
         ('party', 'native', 'portals, strands, the island and hide and seek, each placed and played alone', party), ('rides', 'native', 'scenery along a route: a ferry, a train, a ship in the sky, and a truck that only goes with somebody', rides),
         ('film', 'native', 'cameras of a job: while it is built, shown from there, and told by an answer', film),
         ('moving', 'native', 'everything on the shelf Moving, each looked at twice', moving),
         ('buildings', 'native', 'every kind of building, each on its ground, looked at and taken down', buildings),
         ('scenery', 'native', 'the game\'s own ruins, tents and wrecks at will', scenery),
         ('pieces', 'native', 'the scenery by its cards: seen in the hand, placed, moved, a camp and a street', pieces),
         ('town', 'native', 'how many pieces a game holds, and how fast it still is', town),
         ('scenes', 'native', 'the ready-made scenes: a camp, a street, a yard, a roadblock, a trench, a square', scenes),
         ('sights', 'native', 'Sam on foot in a camp, a street, a yard and a trench, and against their walls', sights),
         ('paths', 'native', 'enemies and a wall of containers between them and Sam', paths),
         ('row', 'native', 'forty pieces of fence and twelve containers from one piece each', row),
         ('rowto', 'native', 'Ctrl and click: a row from what is chosen to there', rowto),
         ('letters', 'native', 'which letters the game writes, and its pages in its own language', letters),
         ('signs', 'native', 'words in the world, while building and while playing', signs),
         ('gallery', 'native', 'a picture of every piece of scenery there is', gallery),
         ('surprise', 'native', 'three surprises, each seen, placed and played, and things set out in a circle, a line and rows', surprise),
         ('shown', 'native', 'a group to look at while he builds, and one of three that comes', shown),
         ('enemykill', 'native', 'placed enemies killed for their points', enemykill),
         *((f'whole-{n}', 'native', f'the whole job {n}, placed and played to its end', whole_job(i, n)) for i, n in ((0, 'delivery'), (1, 'race'), (3, 'capture'), (4, 'ambush'), (5, 'waves'), (8, 'boss')))]
def config(selected): return dict(puppet_probe=True, help_page=True, jobs=True, strandbox=True, virtual_pad=True, job_actions='boss', job_arena_bosses=True)
PROBE = Probe('strandfly', __doc__, STEPS, 'ep3-28h', config)
if __name__ == '__main__': raise SystemExit(PROBE.main())
