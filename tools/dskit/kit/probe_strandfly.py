#!/usr/bin/env python3
"""Strandbox from the air on one copy, by the player's own buttons: F6 leaves Sam's body, the view flies up and looks down,
A places checkpoints where the view meets the ground, one is picked up and dragged, taken back, B returns to Sam.
Usage: probe_strandfly.py TAG [--dry] | --list."""
from probekit import Probe, OUTDOORS

FLY = r'^(STRANDBOX|FLYCAM|PAD) '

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
    p.pad('B: back to Sam', 'press B 150', 'wait 3000', expect=r'^FLYCAM stopped \(back to Sam\)', capture=FLY, stop=True)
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
    p.pad('B: back over all that way', 'press B 150', 'wait 24000', expect=r'^FLYCAM sam released: the ground under him is back',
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

STEPS = [('start', 'native', 'F6: Strandbox opens and the camera leaves Sam', start), ('up', 'native', 'up, and look down', up),
         ('build', 'native', 'place, drag, undo, an area', build), ('back', 'native', 'back to Sam, who walks', back), ('far', 'native', 'over a kilometre away and back', far),
         ('play', 'native', 'play the job from the air', play),
         ('near', 'native', 'an enemy placed with no trigger comes when Sam is near', near)]
def config(selected): return dict(puppet_probe=True, jobs=True, strandbox=True, virtual_pad=True)
PROBE = Probe('strandfly', __doc__, STEPS, 'ep3-28h', config)
if __name__ == '__main__': raise SystemExit(PROBE.main())
