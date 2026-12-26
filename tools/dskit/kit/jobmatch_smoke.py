#!/usr/bin/env python3
"""Two copies in the two kinds of job Strandbox makes from the air (docs/reference/features/strandbox.md; mod feature
jobs). Usage: jobmatch_smoke.py TAG [--dry|--plan] (dskit smoke jobmatch TAG). JOBMATCH_PARTS=match,delivery,online,find picks (wild: the wild things); teams alone: three copies.

match     a race with one capture zone 40 m east of the start, first to 40 points, in a storm, a shelter and a truck
          placed: s0 alone in the zone scores and s1 sees his points; s1 in it too: neither scores; s1 out again: s0 gets
          to 40, both games end and place s0 first, s1 second. Each game has the shelter, the truck and the storm.
delivery  a convoy with two crates and a delivery point: the host's game makes them; s0 carries one there, then the other;
          both games finish and the crates are gone.
online    the server's part: a hostile match published by s0 and fetched by both with their job tokens; s0 shoves s1 in the zone; s1
          is knocked out by a real fall in the middle of it, stands at the start again in seconds and scores; s0 wins; the server takes both
          results and its ladder says one win for s0 and none for s1.
find      the job finder: s0 finds the match and is taken to its start, s1 is asked by name and joins with one key, both play.
events    the server invites both to its job by itself (rule job_events), and both come.
trial     a draft tried with others: s0 builds a match and takes Try it with others; s1 is asked, joins with one key, both play; nothing is published; F6 brings s0 back to building.
under     a run under way: s0 begins a match alone and scores; s1, far away, finds it under Right now, joins with Enter and is in it, with s0's points and clock.
change    a published job changed from the finder: s1 opens s0's as a copy of his own and publishes it as a new job; s0 opens his own, publishes its next version and
          brings the version before back.
far       a job's crates by their number: one lies 350 m off, and s1, who comes to it first, makes it, once for both; set down in the finish it counts for whoever stands
          there, another one counts on s0's truck, the last on s1's back.
late      a convoy: s1 is 350 m away when s0 sets off a group, and gets its own copy later, once near: one.
chain     a convoy: a second group waits until the first is beaten (by s0) and somebody was in the area (s1), and comes 10 s later, once in each game.
rival     a match: s0 comes into the zone first, and the group it brings stands in s1's game and not in his own; s1 comes there too, and s0 gets one.
publish   a match built from the air and published there, as a player without the debug menu does it.
starters  the jobs of a new server (STARTERS: their folder): put on the real ground, started, nothing refused.
wild      a convoy with a truck that has jets, wings and five wagons, and a titan to ride: s1 sees s0's truck with all of it; s0 climbs on the titan and
          walks it, and s1's titan goes where it goes; its strike throws s1; s1 rides along, and has the titan when s0 gets off.
shoot     two sides who shoot each other: a base for each, rounds judged by the game of who is hit, a knock-out and its points;
trikes    a race with two trikes: s0 rides one and leaves it; s1 sees it, both keep their own two until the job is over, and nobody is offered the one he left (DSKIT_PLAYER=1: with vehicles shared through the server).
night     a job at night: both games get dark and its lamps shine in both; dawn comes for the one who walks into the area; it is day again for both once it is over.
moves     scenery that moves: at the same place in both games; s0 rides on it, and s1 sees him there; a lift that an area tells to go, a beam that throws whoever is in its way.
people    somebody to talk to: stands there in both games; s0 hears them out and gives the first answer, enemies come in both games and only s0 sees what the camera shows; nobody is asked again, and s1 can still hear the rest.
picks     things to pick up: in a convoy what one takes is gone for both and counts for both, what hangs on a colour comes once it is collected, and one who is a giant is seen as one; in a
          race each has their own, but for one that is for whoever is first; in a match whoever takes one has its points, and it comes back.
opening   the same job published and fetched by both: whoever stands at its start sees the opening its builder made, once.
giant     a race that s0 starts, so s0 is the giant and s1 small: both games draw both so; s0 walks over s1, who is thrown and loses blood until s1 is out;
          s0 is the last one standing, and both are their own size again.
powers    a server with the rule powers=on: both leap 80 m without any job, and neither is hurt.
party     they catch each other: s0 catches s1 once the head start is over, and s1 him again; s0 shoves s1 away; s0 goes through a portal and hangs on a strand, and s1 sees both; then hide and seek, over when both are found.
editor    the Strandbox pages on the ground: a patrol recorded by walking it, kept in the draft; the pages make way for whoever types.
escort    a truck along a route that only goes with somebody beside it: with s0, with both quicker, not alone; as far on its way in both games, and at the end of it the job is done for both.
crates    a job's crates: s1 sees all three from the start, with nobody near them. A race: each takes one, s0 is home first, and s1 still has theirs and the third; with s1 home too nothing
          is left in either game or at the server. A convoy: s1 leaves with one on the back; it lies where s1 stood, s0 takes it up, it counts; s1 comes back into the run and
          there is no second set of them; all is gone when it is over. Then s0, who began it, leaves: s1 has them all still; s0 comes back in, and again nobody gets others.
stages    a convoy with two stages: a message for whoever comes first, for each and once all are there; the second stage says so in both games and alarms the camps; a case that is
          gone sets off its trigger, and not before somebody had one.
routes    two MULEs on routes, both porters over 50 m away: one goes to the end of its way and stays there, the other turns back there and comes the same way; neither minds a porter
          further off than it was told, and one turns on whoever comes that near.
limits    a server with job_actions=enemies (for the whole run): a job with a boss is neither published nor played there, a second job within a minute is not taken, and one its author takes
          back is on nobody's list any more.
give      everybody begins with three crates of their own: both have theirs on the back, and neither sees the other's; one that is destroyed lies at the start again; the convoy waits
          until both have brought theirs, and all of them are gone when it is over; in a race whoever brings theirs first has won.
homes     a home that stays (docs/reference/features/places.md): s0 puts a draft with a shelter, scenery, a sign, somebody who talks and enemies into the world; all but the enemies stands in both
          games without a job, s1 travels to it from the finder and hears the one who lives there out, hides it and shows it again; s0 changes it, s1 gets the new one; taken down it is gone in both.
passers   people on the way (docs/reference/features/passers.md): on a path the server knows somebody walks, at the same place in both games; s1 stops and asks them, and the list opens. s0 walks
          a way of his own, which goes to the server without his name.
storm     a world event: a job that grows is on the server's timetable (job_events); s0 signs up at its card, s1 with the key once it is near; both are taken there, it begins by itself, its camp is
          as large as two make it, and both have the points of one.
level     the porter level: F11, Porters begins with one's own; six deliveries told to the server make it level 2, which is told once and stands on the card and on the name tag.
battle    a match between the sides of the server as a world event: each plays for the one they are on, begins in its base, and has the points of the event and twice those of the match;
ready     the world that is ready (docs/hosting/ready-world.md): on a server nobody published anything to there are quest lines, an event on its timetable and a hub, which stands in both games.
sides     a side joined at its card, points for it, a job that opens after another one: told, and offered next.
doors     portals that stay in a home and in the hub (places.md): through the home, to the hub, and from there to a home.
crewhome  a home its maker opens to the crew: the other changes it, and its maker brings back what was there (places.md).
crews     a crew (docs/reference/features/crews.md): s0 begins one with a name typed, asks s1 along from their card; s1 is told, joins under Right now; its mark is on both names, a job done counts for it.
lab       a part from a file of one's own (JOBMATCH_LAB=FILE), run each time the file changes until it sets `over = True`; JOBMATCH_AS=PARTS: set up as for these.
three     three copies (dskit trio deploy TAG first): a world event all three sign up for is as large as three make it, and a boss of a job for a group is one for all.
teams     three copies, two sides: a mate's points count for both, two mates in the zone score once, the other side stops them,
          one mate is knocked out and comes back, and the two win. dskit trio deploy TAG first.
PASS: every check of the parts run; both alive. Saves compared and slots verified by the standard ending."""
from feature_smoke import entry
entry('jobmatch', __doc__, __file__)
import json, math, os, re, subprocess, sys, time, traceback
from pathlib import Path
import kitenv, smokelib, storyplay
from group_live import Live, in_world, until
from group_play_route import challenge
PARTS = [x for x in os.environ.get('JOBMATCH_PARTS', 'match,delivery,online').split(',') if x]
CLASH = {('find', 'events'): 'the server would invite to the match in the middle of it', ('under', 'match'): 'its match goes to 250 points', ('under', 'online'): 'its match goes to 250 points',
         **{('limits', x): 'its server takes no bosses' for x in ('boss', 'wild', 'giant', 'starters')}}
for (one, other), why in CLASH.items():
    if one in PARTS and other in PARTS: sys.exit(f'{one} and {other} need runs of their own: {why}')
if 'starters' in PARTS and not os.environ.get('STARTERS'): sys.exit('starters needs STARTERS=FOLDER, the jobs of a new server')
AS = set(PARTS) | set(filter(None, os.environ.get('JOBMATCH_AS', '').split(',')))   # (lab: set up as for these parts)
PLAYER = os.environ.get('DSKIT_PLAYER') == '1'       # with all that a player has switched on (addconfig.py): its job finder needs a job token
ALL = (0, 1, 2) if {'teams', 'three'} & set(PARTS) else (0, 1)     # these take a third copy (deployed with dskit trio deploy)
live = Live('jobmatch', sys.argv[1], 47987, slots=ALL)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, log = live.check, live.report, live.since
X, Y, Z = 1145.0, 295.0, 149.0                       # the regressions' open ground by Lake Knot, game axes


SENT = {}   # slot: where its log was when it got its last pad script


def over(slot, seconds=25):
    """The pad script sent last is through."""
    if slot in SENT: until(lambda: re.search(r'^PAD script (finished|FAILED|refused)', log(slot)[SENT[slot]:], re.M), seconds, .3); del SENT[slot]


def ds(slot, *args):
    """live.ds. A pad script waits for the one before it, which it would end where it is."""
    if args[0] == 'pad': over(slot); SENT[slot] = len(log(slot))
    return live.ds(slot, *args)


def at(dx, dy, up=0):
    return [X + dx, Z + up, Y + dy]                   # a job's axes: x, height, y


def job(name, **more):
    d = dict(format=4, name=name, start=dict(at=at(0, 0), radius=15, countdown=True), team=dict(min=1, max=8), modes=['coop'])
    d.update(more); return d


JOBS = {
    'match': job('Smoke match', modes=['race', 'coop'], areas=[dict(id='z1', circle=dict(at=at(40, 0), radius=12), capture=True)],
                 objects=[dict(id='o1', asset='shelter', at=at(-25, 0), yaw=90), dict(id='o2', asset='truck', at=at(0, -25), yaw=0),
                          dict(id='o3', asset='storm', at=at(20, 0), radius=150)],
                 stages=[dict(id='s1', objectives=[dict(points=dict(to=250 if 'under' in PARTS else 40, seconds=600 if 'under' in PARTS else 300))])]),
    'delivery': job('Smoke delivery', finish=dict(at=at(-40, 0), radius=12),
                    objects=[dict(id='o1', asset='resins_small', at=at(15, 10)), dict(id='o2', asset='metals', at=at(15, 20))],
                    stages=[dict(id='s1', objectives=[dict(deliver=dict(cases=2, to='finish'))])]),
}


ACCOUNTS = ('hostsam', 'visitsam', 'thirdsam')
JOBS['teams'] = job('Smoke team match', modes=['race'], areas=JOBS['match']['areas'], stages=[dict(id='s1', objectives=[dict(points=dict(to=60, seconds=600, teams=2, back=6))])])
JOBS['chain'] = job('Smoke chain', checkpoints=[dict(id='c1', name='End', at=at(0, 200), radius=10)], areas=[dict(id='z1', circle=dict(at=at(0, 65), radius=10))],
                    objects=[dict(id='o1', asset='mule', count=2, at=at(20, -25), options=dict(aware='calm', formation='line')), dict(id='o2', asset='mule', count=3, at=at(-25, 25), spread=5, options=dict(aware='calm', formation='line', wait=10))],
                    triggers=[dict(id='t1', when=dict(near=200), do=[dict(place=['o1'])]), dict(id='t2', when=dict(enter='z1'), also=[dict(cleared='t1')], do=[dict(place=['o2'])])],
                    stages=[dict(id='s1', objectives=[dict(reach=['c1'], order=True, by='any')])])
JOBS['rival'] = job('Smoke trouble', modes=['race'], areas=JOBS['match']['areas'], stages=[dict(id='s1', objectives=[dict(points=dict(to=600, seconds=900))])],
                    objects=[dict(id='o1', asset='mule', count=3, at=at(-25, 25), spread=5, options=dict(aware='calm', formation='line', games='rival'))], triggers=[dict(id='t1', when=dict(enter='z1'), do=[dict(place=['o1'])])])
JOBS['wild'] = job('Smoke wild', format=5, powers=dict(leap=80, again=1, glide=True), checkpoints=[dict(id='c1', name='End', at=at(0, 900), radius=10)],
                   objects=[dict(id='o1', asset='truck', at=at(14, 0), yaw=180, machine=dict(jets=30, wings=True, train=5)),
                            dict(id='o2', asset=os.environ.get('WILD_MONSTER', 'titan'), count=1, at=at(0, 32), behaviour='roam', options=dict(lead='ride', games='all'))],
                   triggers=[dict(id='t1', when=dict(near=25), do=[dict(place=['o2'])])]   # (its tar would have the truck: it comes once that is done with)
                   , stages=[dict(id='s1', objectives=[dict(reach=['c1'], order=True, by='any')])])
JOBS['crates'] = job('Smoke crates', modes=['coop', 'race'], finish=dict(at=at(-40, 0), radius=12), restrictions=[dict(rule='no_fast_travel', on='warn')],   # (set down from place to place: a race would fail them for it)
                     objects=[dict(id='o1', asset='resins_small', at=at(42, 8)), dict(id='o2', asset='metals', at=at(38, -30)), dict(id='o3', asset='ceramics', at=at(-30, -34))],
                     stages=[dict(id='s1', objectives=[dict(deliver=dict(cases=1, to='finish'))])])
JOBS['far'] = job('Smoke far crates', format=5, finish=dict(at=at(-40, 0), radius=14), checkpoints=[dict(id='c1', name='Lookout', at=at(40, 0), radius=10)],   # o2 is 352 m from the start (measured ground)
                  objects=[dict(id='o1', asset='resins_small', at=at(-10, 6)), dict(id='o2', asset='metals', at=[X - 40, 144.5, Y - 350]), dict(id='o3', asset='ceramics', at=at(-30, -34)), dict(id='o4', asset='truck', at=at(-14, 0), yaw=270)],
                  triggers=[dict(id='t1', when=dict(stage='s2'), do=[dict(message='Now the crates.', where='team')])], stages=[dict(id='s1', objectives=[dict(reach=['c1'], order=True, by='any')]), dict(id='s2', objectives=[dict(deliver=dict(cases=3, to='finish'))])])
JOBS['trikes'] = job('Smoke trikes', format=5, modes=['race'], checkpoints=[dict(id='c1', name='End', at=at(0, 900), radius=10)], objects=[dict(id='o1', asset='trike', at=at(12, 0), yaw=180), dict(id='o2', asset='trike', at=at(12, 6), yaw=180)],
                     stages=[dict(id='s1', objectives=[dict(reach=['c1'], order=True, by='any')])])
JOBS['night'] = job('Smoke night', format=6, checkpoints=[dict(id='c1', name='End', at=at(0, 900), radius=10)], areas=[dict(id='z1', circle=dict(at=at(0, 60), radius=9))],
                    objects=[dict(id='l1', asset='scenery:mnmd_lght_p004', at=at(-8, 6)), dict(id='l2', asset='scenery:assh_lght_b101_c001', at=at(9, 6), shine='red'), dict(id='l3', asset='scenery:assh_cntn_b101_c001', at=at(0, 18), yaw=20, shine='violet')],
                    triggers=[dict(id='t1', when=dict(stage='s1'), do=[dict(light=dict(to='night', seconds=2))]), dict(id='t2', when=dict(enter='z1'), do=[dict(light=dict(to='dawn', seconds=2))])],
                    stages=[dict(id='s1', objectives=[dict(reach=['c1'], order=True, by='any')])])
SLAB = 'scenery:mnmd_road_p012'                       # ten metres of road, 40 cm thick
JOBS['moves'] = job('Smoke moves', format=6, checkpoints=[dict(id='c1', name='End', at=at(0, 900), radius=10)], areas=[dict(id='z1', circle=dict(at=at(0, 60), radius=9))],
                    objects=[dict(id='p1', asset=SLAB, at=at(22, 4), lift=40, moves={'as': 'slide', 'on': 160, 'seconds': 5, 'wait': 2}), dict(id='p2', asset=SLAB, at=at(-22, 4), lift=30, moves={'as': 'slide', 'up': 80, 'seconds': 4}),
                             dict(id='b1', asset='scenery:mnmd_beam_b009_c005', at=at(0, -34), lift=-8, moves={'as': 'round', 'seconds': 5}),
                             dict(id='p3', asset='scenery:mnmd_road_b006_c002', at=at(-60, 10), lift=20, moves={'as': 'slide', 'on': 150, 'seconds': 8, 'wait': 4, 'after': 25}), dict(id='car', asset='truck', at=at(-60, 10, 3), yaw=90)],
                    triggers=[dict(id='t1', when=dict(enter='z1'), once=False, every=1, do=[dict(move=['p2'])])], stages=[dict(id='s1', objectives=[dict(reach=['c1'], order=True, by='any')])])
JOBS['giant'] = job('Smoke giant', format=5, modes=['race'], powers=dict(leap=0, size=60, giant=500), checkpoints=[], restrictions=[dict(rule='no_death', on='fail')],
                    stages=[dict(id='s1', objectives=[dict(outlast=True)])])
JOBS['boss'] = job('Smoke boss', format=5, objects=[dict(id='o1', asset='titan', count=1, at=at(0, 32), behaviour='roam', options=dict(lead='boss', games='all'))],
                   triggers=[dict(id='t1', when=dict(near=200), do=[dict(place=['o1'])])], stages=[dict(id='s1', objectives=[dict(defeat='t1')])])
JOBS['tar'] = job('Smoke tar', format=5, modes=['race'], checkpoints=[], objects=[dict(id='o1', asset='scenery:natr_rock_lugh_b003_c001', at=at(-7, 0), yaw=0)], tar=dict(ground=True, wait=16),
                  stages=[dict(id='s1', objectives=[dict(outlast=True)])])
JOBS['arms'] = job('Smoke arms', format=5, checkpoints=[dict(id='c1', name='End', at=at(0, 900), radius=10)], stages=[dict(id='s1', objectives=[dict(reach=['c1'], order=True, by='any')])],
                   objects=[dict(id='o1', asset='hematic_grenades', at=at(6, 0), count=4, back=15), dict(id='o2', asset='rocket_launcher', at=at(-6, 0)), dict(id='o3', asset='resins_small', at=at(0, 8))])
WAY = [(0, 0), (42, 8), (38, -30), (-30, -34)]        # a race over three checkpoints, on the flat ground
JOBS['best'] = job('Smoke ridge run', modes=['race'], checkpoints=[dict(id=f'c{i}', name=n, at=at(*WAY[i]), radius=7) for i, n in ((1, 'Halfway'), (2, 'The bend'), (3, 'The end'))],
                   stages=[dict(id='s1', objectives=[dict(reach=['c1', 'c2', 'c3'], order=True, by='any')])])
JOBS['late'] = job('Smoke late', checkpoints=[dict(id='c1', name='End', at=at(0, 900), radius=10)],
                   objects=[dict(id='o1', asset='mule', count=3, at=at(0, 200), spread=5, options=dict(aware='calm', formation='line'))], triggers=[dict(id='t1', when=dict(near=60), do=[dict(place=['o1'])])],
                   stages=[dict(id='s1', objectives=[dict(reach=['c1'], order=True, by='any')])])
JOBS['online'] = job('Smoke online match', modes=['hostile', 'race'], pvp=dict(actions=['shove'], friendly_fire=False), areas=JOBS['match']['areas'],
                     stages=[dict(id='s1', objectives=[dict(points=dict(to=50, seconds=600))])])

# Two sides who shoot each other: a base each, 60 m apart, a rifle and a handgun in both.
JOBS['shoot'] = job('Smoke shoot-out', format=6, modes=['hostile'], pvp=dict(actions=['shoot']), areas=[dict(id='b1', circle=dict(at=at(-30, 0), radius=9), side=1), dict(id='b2', circle=dict(at=at(30, 0), radius=9), side=2)],
                    objects=[dict(id='o1', asset='rifle', at=at(-27, 0)), dict(id='o2', asset='rifle', at=at(27, 0)), dict(id='o3', asset='handgun', at=at(-27, 3)), dict(id='o4', asset='handgun', at=at(27, 3))],
                    stages=[dict(id='s1', objectives=[dict(points=dict(to=60, seconds=600, teams=2, back=6))])])
# The same two bases, and in each a crate that the other side wants.
JOBS['raid'] = job('Smoke steal the crate', format=6, modes=['hostile'], pvp=dict(actions=['shoot']), areas=JOBS['shoot']['areas'], stages=[dict(id='s1', objectives=[dict(points=dict(to=100, seconds=900, teams=2, back=5, crate=50))])])

# Guards at their posts, each turned another way, and a gun: far enough off that nobody hears the players.
FACES = {'o1': 90, 'o2': 180, 'o3': 90, 'o4': 0}
JOBS['posts'] = job('Smoke posts', checkpoints=[dict(id='c1', name='End', at=at(0, 900), radius=10)], stages=[dict(id='s1', objectives=[dict(reach=['c1'], order=True, by='any')])], objects=[dict(id='o1', asset='mule', count=2, at=at(55, 30), spread=3, behaviour='hold', options=dict(yaw=90, formation='line')), dict(id='o2', asset='soldier', count=1, at=at(-50, 40), behaviour='hold', options=dict(yaw=180, aware='calm')),
                    dict(id='o3', asset='gun_ww1', count=1, at=at(20, 60), options=dict(yaw=90)), dict(id='o4', asset='mule', count=1, at=at(-20, 70), behaviour='hold')], triggers=[dict(id=f't{i}', when=dict(near=200), do=[dict(place=[f'o{i}'])]) for i in (1, 2, 3, 4)])


# Somebody by the start with a question: the first answer brings enemies and shows them, the second only a message. One more camera is the opening.
JOBS['walkers'] = job('Smoke walkers', format=6, finish=dict(at=at(0, -60, -3), radius=10),
                      objects=[dict(id='p1', asset='person:prepper', at=at(4, -12), yaw=180, pose='ground', name='Old Marta', talk=dict(lines=['Will you take me home?'], answers=['Come along', 'Not now'], call='Over here!'), walks=dict(**{'as': 'along'}, answer=1)),
                               dict(id='p2', asset='person:guard', at=at(-12, -10), yaw=90, walks=dict(**{'as': 'about'}, within=5))],
                      stages=[dict(id='s1', objectives=[dict(bring='p1', to='finish')])], triggers=[dict(id='t1', when=dict(arrived='p1'), who='each', do=[dict(message='Home, both of you.')])])
JOBS['people'] = job('Smoke people', format=6, checkpoints=[dict(id='c1', name='End', at=at(0, 900), radius=10)],
                     objects=[dict(id='p1', asset='person:prepper', at=at(3, 12), yaw=180, pose='folded', name='Marta', talk=dict(lines=['You made it.', 'Will you go in?'], answers=['Now', 'Not yet'], call='Over here!')),
                              dict(id='o1', asset='mule', count=2, at=at(0, 70), spread=4, options=dict(aware='calm', formation='line')), dict(id='k1', asset='camera', at=at(-6, 42, 9), yaw=12, tilt=-14, seconds=5, move='nearer', text='There they are.'),
                              dict(id='k2', asset='camera', at=at(-12, -14, 6), yaw=32, tilt=-10, seconds=4, move='right', text='Marta waits.')],
                     triggers=[dict(id='t1', when=dict(talk='p1', answer=1), do=[dict(place=['o1'])]), dict(id='t2', when=dict(talk='p1', answer=1), do=[dict(show=['k1'])]), dict(id='t3', when=dict(talk='p1', answer=2), once=False, every=10, do=[dict(message='Take your time.')])],
                     stages=[dict(id='s1', objectives=[dict(talk='p1'), dict(reach=['c1'], order=True, by='any')])])


# What lies about: three red crystals and a blue one in a convoy; a race for two of one's own; a match for their points.
lies = lambda n, dx, dy, kind='crystal', **more: dict(id=n, asset='pick:' + kind, at=at(dx, dy, -.4), **more)
JOBS['picks'] = job('Smoke picks', format=6, objects=[lies('x1', -10, -11, tint='red'), lies('x2', -6.5, -11, tint='red'), lies('x3', -3, -11, tint='red'), lies('x4', .5, -11, tint='blue'), lies('b1', 4, -11, 'leap'), lies('b2', 7.5, -11, 'giant')],
                    triggers=[dict(id='t1', when=dict(crystals='red'), who='each', do=[dict(message='All the red ones.')])], stages=[dict(id='s1', objectives=[dict(collect='any')])])
JOBS['picksrace'] = job('Smoke picks race', format=6, modes=['race'], objects=[lies('x1', -10, -11), lies('x2', -3, -11), lies('b1', 4, -11, 'shield', back=0, first=True)], stages=[dict(id='s1', objectives=[dict(collect='any')])])
JOBS['pickspoints'] = job('Smoke picks points', format=6, modes=['race'], objects=[lies('x1', -10, -11, worth=25, back=8), lies('x2', -3, -11, worth=10), lies('x3', 4, -11, worth=25)], stages=[dict(id='s1', objectives=[dict(points=dict(to=60, seconds=300))])])


# They catch each other; two portals, a piece of road over their heads for a strand, and everybody can shove. And a truck that only goes with somebody beside it.
JOBS['party'] = job('Smoke catch', format=7, modes=['race'], powers=dict(strand=120, shove=12, leap=40), objects=[dict(id='in', asset='portal', at=at(-16, 0, -1.2), yaw=90, radius=3, to='out'), dict(id='out', asset='portal', at=at(34, 6, 1), yaw=90, radius=3, to='in'),
                    dict(id='o1', asset='scenery:mnmd_road_b006_c002', at=at(0, 34, 36), yaw=0)], stages=[dict(id='s1', objectives=[dict(points=dict(to=10000, seconds=600, catch='tag', lead=12))])])
JOBS['rope'] = job('Smoke rope', format=8, powers=dict(tied=10, pain=50), objects=[dict(id='o1', asset='scenery:mnmd_road_b006_c002', at=at(0, 32, 24), yaw=0)], checkpoints=[dict(id='c1', name='End', at=at(0, 900), radius=10)], stages=[dict(id='s1', objectives=[dict(reach=['c1'], order=True, by='any')])])
JOBS['hide'] = job('Smoke hide and seek', format=7, modes=['race'], stages=[dict(id='s1', objectives=[dict(points=dict(to=10000, seconds=600, catch='spread', hide=True, lead=14))])])
JOBS['escort'] = job('Smoke escort', format=7, objects=[dict(id='w1', name='Big Blue', asset='scenery:gmrl_vhcl_b002_c002', at=at(14, 0), yaw=90, moves={'as': 'route', 'path': 'r1', 'pace': 9, 'with': 12})],
                     paths=[dict(id='r1', mode='once', points=challenge('Path', [at(14, 0), at(40, 4), at(64, 0)]))], stages=[dict(id='s1', objectives=[dict(escort='w1')])])


# Two stages, and a trigger of every kind of who; cargo that may be lost. And two ways to walk: to an end, and there and back round a corner.
JOBS['stages'] = job('Smoke stages', checkpoints=[dict(id='c1', name='The first stop', at=at(0, -40), radius=9), dict(id='c2', name='The second stop', at=at(-40, 0), radius=9)], areas=[dict(id='z1', circle=dict(at=at(40, 0), radius=9))],
                     objects=[dict(id='o1', asset='resins_small', at=at(15, 10)), dict(id='o2', asset='metals', at=at(15, 20))],
                     triggers=[dict(id='t1', when=dict(enter='z1'), who='first', do=[dict(message='One is here.', where='team')]), dict(id='t2', when=dict(enter='z1'), who='each', do=[dict(message='You are here.')]),
                               dict(id='t3', when=dict(enter='z1'), who='all', do=[dict(message='All are here.', where='team')]), dict(id='t4', when=dict(stage='s2'), do=[dict(message='Now the second one.', where='team'), dict(alarm=True)]),
                               dict(id='t5', when=dict(cases_below=1), who='each', do=[dict(message='A case is gone.')])],
                     stages=[dict(id='s1', objectives=[dict(reach=['c1'], order=True, by='any')]), dict(id='s2', objectives=[dict(reach=['c2'], order=True, by='any')])])
JOBS['give'] = job('Smoke load', format=8, modes=['coop', 'race'], restrictions=[dict(rule='no_fast_travel', on='warn')], finish=dict(at=at(-45, 0), radius=10), stages=[dict(id='s1', objectives=[dict(deliver=dict(cases=3, to='finish', each=True))])])
JOBS['give']['start']['give'] = [dict(item='resins_small', count=3)]
# A world event: a camp that grows by its whole size for each player after the first.
JOBS['storm'] = job('Smoke storm', format=8, checkpoints=[dict(id='c1', name='End', at=at(0, 60), radius=10)], stages=[dict(id='s1', objectives=[dict(reach=['c1'], order=True, by='any')])],
                    objects=[dict(id='o1', asset='mule', count=2, at=at(30, -30), spread=6, options=dict(aware='calm', crowd=100))], triggers=[dict(id='t1', when=dict(near=200), do=[dict(place=['o1'])])])
# A boss of a job for a group, with nothing said about it: it is everybody's (docs/reference/features/jobs.md).
JOBS['whose'] = job('Smoke whose', format=5, objects=[dict(id='o1', asset='titan', count=1, at=at(0, 32), behaviour='roam')],
                    triggers=[dict(id='t1', when=dict(near=200), do=[dict(place=['o1'])])], stages=[dict(id='s1', objectives=[dict(defeat='t1')])])
# A home (docs/reference/features/places.md): what of it stays by itself, and enemies, which do not.
JOBS['errand'] = job('Smoke errand', checkpoints=[dict(id='c1', name='Post', at=at(40, 0), radius=12)], stages=[dict(id='s1', objectives=[dict(reach=['c1'], order=True, by='any')])])
JOBS['errand']['start']['region'] = 200   # known, so that what is done there counts for its land (common/lands.h: the Junk Dealer is the nearest)
JOBS['sequel'] = {**JOBS['errand'], 'name': 'Smoke sequel', 'format': 8}
JOBS['home'] = job('Smoke home', format=8, checkpoints=[dict(id='c1', name='End', at=at(0, 60), radius=10)], stages=[dict(id='s1', objectives=[dict(reach=['c1'], order=True, by='any')])],
                   objects=[dict(id='h1', asset='shelter', at=at(-20, 14)), dict(id='h2', asset='scenery:mnmd_tent_p017', at=at(16, 14, -1), yaw=180), dict(id='h3', asset='scenery:assh_cntn_b101_c001', at=at(24, 2), yaw=30),
                            dict(id='h4', asset='sign', at=at(0, 20), yaw=180, text='Smoke home', size=9), dict(id='h5', asset='person:prepper', at=at(6, 12), yaw=180, pose='folded', name='Marta', talk=dict(lines=['You made it.', 'Stay as long as you like.'], call='Over here!')),
                            dict(id='h6', asset='mule', count=2, at=at(30, 40))], triggers=[dict(id='t1', when=dict(near=100), do=[dict(place=['h6'])])])
JOBS['battle'] = job('Smoke battle', format=8, modes=['race'], areas=[dict(id='z1', circle=dict(at=at(40, 0), radius=12), capture=True), *(dict(id=f'b{n}', circle=dict(at=at(dx, dy), radius=9), side=n) for n, dx, dy in ((1, -40, 30), (2, -40, -30), (3, -60, 0)))],
                     stages=[dict(id='s1', objectives=[dict(points=dict(to=20, seconds=200, teams=3, factions=True, back=6))])])
END = dict(checkpoints=[dict(id='c1', name='End', at=at(0, 900), radius=10)], stages=[dict(id='s1', objectives=[dict(reach=['c1'], order=True, by='any')])])
JOBS['gates'] = job('Smoke gates', format=8, **END, objects=[dict(id='in', asset='portal', at=at(-16, 0), yaw=90, to='out'), dict(id='out', asset='portal', at=at(-30, 26), yaw=180, to='in'), dict(id='on', asset='portal', at=at(16, -18), yaw=180),
                                                             dict(id='h1', asset='scenery:mnmd_tent_p017', at=at(24, 14, -1), yaw=180)])
JOBS['meeting'] = job('Smoke meeting', format=8, **END, objects=[dict(id='on', asset='portal', at=at(0, -294), yaw=180), dict(id='h1', asset='scenery:mnmd_tent_p017', at=at(16, -300, -1), yaw=180)])
JOBS['meeting']['start']['at'] = at(0, -300)
ONCE, TURN = [(55, -30), (55, -10), (62, 10)], [(75, -20), (75, 10), (95, 10)]
JOBS['routes'] = job('Smoke routes', checkpoints=[dict(id='c1', name='End', at=at(0, 900), radius=10)], stages=[dict(id='s1', objectives=[dict(reach=['c1'], order=True, by='any')])],
                     paths=[dict(id='r1', mode='once', points=challenge('Path', [at(*p) for p in ONCE])), dict(id='r2', mode='pingpong', points=challenge('Path', [at(*p) for p in TURN]))],
                     objects=[dict(id=f'o{i}', asset='mule', count=1, at=at(*way[0]), options=dict(move=dict(mode='route', route=f'r{i}', engage=20))) for i, way in ((1, ONCE), (2, TURN))], triggers=[dict(id='t1', when=dict(near=200), do=[dict(place=['o1', 'o2'])])])


TOKENS = {}                                           # slot: the job token of its account


def configure(c, slot):
    c.update(jobs=True, job_actions='boss', virtual_pad=True, puppet_probe=True)
    if {'people', 'opening', 'walkers', 'homes', 'crewhome', 'doors', 'passers', 'sides', 'crews', 'ready'} & AS: c.update(overlay=True, passenger_key=0x4a, job_tour=True)
    if PLAYER or {'shoot', 'online', 'opening', 'find', 'publish', 'events', 'trial', 'under', 'change', 'together', 'best', 'limits', 'party', 'rope', 'editor', 'escort', 'crates', 'storm', 'three', 'level', 'battle', 'homes', 'crewhome', 'doors', 'passers', 'sides', 'crews', 'ready'} & AS:   # the server listens by now: a job token for this copy's account, as hostile_smoke (the rules of the server come with it)
        c.update(hostile=True)
        token = live.http('POST', '/coop/job-token', {'player': ACCOUNTS[slot], 'publish': True}, header='X-Coop-Job-Token').get('token', '')
        check(f'job_token_s{slot}', bool(token)); TOKENS[slot] = token
        c.update(online_server=f'http://127.0.0.1:{live.port}/{live.key}/k/{ACCOUNTS[slot]}/auth/ds', job_token=token)
    if {'wild', 'trikes', 'giant', 'boss', 'three', 'tar', 'arms', 'powers', 'starters'} & AS: c.update(passenger_key=0x4a, others_vehicles=True, rider_pose=True, job_arena_bosses=True)   # as the launcher sets them for whoever may play jobs with bosses
    if 'shoot' in AS: c.update(hostile=True, hostile_damage='job', overlay=True)   # (as for whoever joins a server that has it: what the job says)
    if 'powers' in AS: c.update(powers=True)   # (the launcher writes it for whoever joins a server with that rule)
    if {'publish', 'trial', 'change', 'together', 'best', 'homes', 'crewhome', 'doors', 'passers', 'sides', 'crews'} & AS: c.update(strandbox=True)
    if {'find', 'publish', 'events', 'trial', 'under', 'change', 'together', 'best', 'limits', 'crates', 'storm', 'three', 'battle', 'homes', 'crewhome', 'doors', 'passers', 'sides', 'crews', 'ready'} & AS: c.update(job_finder=True, hostile_key=0x55)


def write_jobs():
    for m in mods:
        folder = Path(m).parent / 'jobs'; folder.mkdir(exist_ok=True)
        for name, doc in JOBS.items():
            tmp = folder / 'jobmatch.tmp'; tmp.write_text(json.dumps(doc)); tmp.replace(folder / (name + '.dsjob.json'))


def goto(slot, dx, dy, up=16, yaw=None):
    ds(slot, 'cmd', 'puppet.ride', 'goto', f'{X + dx:g}', f'{Y + dy:g}', f'{Z + up:g}', *([] if yaw is None else [f'{yaw:g}']))


def both(pattern, seconds, marks=(0, 0, 0)):
    return until(lambda: all(re.search(pattern, log(s)[marks[s]:], re.M) for s in ALL), seconds)


def points(slot, mark=0):
    found = re.findall(r'^JOB points (\d+), best rival (\d+)', log(slot)[mark:], re.M); return tuple(map(int, found[-1])) if found else (0, 0)


def on_the_server(name):
    """The job published by s0, as a player does it (one a minute): its id there."""
    for _ in range(5):
        mark = len(log(0)); ds(0, 'cmd', 'puppet.job', 'publish', name)
        got = until(lambda: re.search(r'^JOB (?:published ([0-9a-z]{12}) v|server publish\S*: \d)', log(0)[mark:], re.M), 20)
        if got and got.group(1): return got.group(1)
        time.sleep(16)
    live.require(name + '_published', False)


def counts(what, marks):
    """The run is in the server's books for everyone: it refuses a report that has anything it does not know."""
    check(what, bool(both(r'^JOB verdict (track-only|verified)', 30, marks))); report[what + '_lines'] = [re.findall(r'^JOB (?:verdict|run not|report).*$', log(s)[marks[s]:], re.M)[-3:] for s in ALL]


PUBLISHED = {}


def begin(name, mode, listed=False):
    """listed: from the server's list, so that the run is reported to it."""
    for s in ALL: goto(s, 4 * s, 4 * s)
    time.sleep(8); ident = PUBLISHED.get(name) or on_the_server(name) if listed else None; PUBLISHED[name] = ident
    marks = [len(log(s)) for s in ALL]
    for s in ALL: ds(s, 'cmd', 'puppet.job', *(('fetch', ident, mode) if ident else ('load', name, mode)))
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
    check('scoreboard_drawn', bool(both(r'^CARD match', 5)))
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


def fetch(name, m, s=0, where=None, got=None):
    """A crate of the job (where its maker's game says it lies, or at a place) onto that copy's back, with the game's own key. got: it is there (else s0's game says so)."""
    if not where:
        until(lambda: crate(name, m), 12); time.sleep(4); where = crate(name, m) or crate(name, (0, 0))   # (said once for a place: where the run before had it, it is not said again)
        if not where: return False
        report.setdefault('crates', {})[name] = where
    times = lambda: len(re.findall(r'^JOBCARGO \d of \d there, [1-9] carried', log(s)[m[s]:], re.M)); had = times(); got = got or (lambda: times() > had)
    # The teleport stands him up: E held at once; on the next sides after C twice, for a Sam who sat down again.
    for k, (dx, dy, h) in enumerate(((-.9, 0, 0), (.9, 0, 180), (0, -.9, 90), (0, .9, 270)) * 2):
        ds(s, 'cmd', 'puppet.ride', 'place', f'{where[0] + dx:g}', f'{where[1] + dy:g}', f'{where[2] + .1:g}', str(h)); time.sleep(3)
        if not k: live.pictures('at-' + name)
        live.pad_done(s, ['key E 1500', 'wait 3500'] if k % 2 == 0 else ['tap C', 'wait 1500', 'tap C', 'wait 3500', 'key E 1000', 'wait 3500'])
        if until(got, 4, 1): return True
    return False


CRATES = dict(o1=0x0782598d, o2=0x485b9f46, o3=0x09e6bb84)     # what the job's crates are (mod/cargokinds.h)


def held(s, had=None):
    """How many of those kinds that copy's Sam carries (more than HAD)."""
    load = {int(h): n for h, n in (runtime.reader(s, 'groupstate.py', 'carry') or {}).items()}; return {o: load.get(h, 0) - (had or {}).get(o, 0) for o, h in CRATES.items()}


def lying(s):
    """The crates of those kinds on the ground around there in that game: (id, x, y)."""
    k = len(log(s)); ds(s, 'cmd', 'puppet.cargo', 'list', '0'); rows = until(lambda: re.search(r'^CARGO list \d+ records[^\n]*', log(s)[k:], re.M), 15, .5)
    found = re.findall(r'i=\d+ slot=\w+ h=0x\w+ s=0x(\w+) item=0x(\w+) at=([-\d.e+]+),([-\d.e+]+),', rows.group(0) if rows else '')
    return sorted((o, round(float(x), 1), round(float(y), 1)) for state, item, x, y in found for o, h in CRATES.items() if int(item, 16) == h and int(state, 16) >> 8 & 0xff == 1 and math.hypot(float(x) - X, float(y) - Y) < 120)


def delivery():
    had = [held(s) for s in (0, 1)]; m = begin('delivery', 'coop')
    live.require('host_made_both', until(lambda: re.search(r'^JOBCARGO 2 of 2 there', log(0)[m[0]:], re.M), 25))
    check('visitor_made_none', 'asked for' not in ''.join(l for l in log(1)[m[1]:].splitlines(True) if l.startswith('JOBCARGO')))
    time.sleep(8); live.pictures('crates')
    report['visitor_cases'] = re.findall(r'^(?:CASE|LEDGER|CARGO).*$', log(1)[m[1]:], re.M)[-6:]
    live.require('first_crate', fetch('o1', m)); live.require('second_crate', fetch('o2', m), essential=False); live.pictures('carried')
    goto(0, -40, 0)
    check('both_delivered', bool(both(r'^JOB state running -> finished', 40, m)))
    check('crates_gone', bool(until(lambda: not any(any(held(s, had[s]).values()) or lying(s) for s in (0, 1)), 20, 1))); live.pictures('delivered')


def crates():
    """A job's crates belong to whoever plays it (docs/design/case-ledger.md, "A job's crates")."""
    had = [held(s) for s in (0, 1)]; on_back = lambda s: held(s, had[s]); ended = lambda s, m: bool(re.search(r'^JOB state running -> finished', log(s)[m[s]:], re.M))
    kinds = lambda s: sorted(o for o, *_ in lying(s)); before = [lying(s) for s in (0, 1)]
    listed = lambda: [c for c in live.http('GET', f'/coop/cases?area=200&r=3000&x={X:g}&z={Y:g}', token=live.tokens[0], header='X-Coop-Token')['cases'] if c.get('job') and c['where'] != 'gone']
    nothing = lambda: all(lying(s) == before[s] and not any(on_back(s).values()) for s in (0, 1)) and not listed(); report['crates_before'] = before; live.require('none_there_before', not any(before) and not listed())
    made = lambda m: bool(until(lambda: re.search(r'^JOBCARGO 3 of 3 there', log(0)[m[0]:], re.M), 25)) and bool(until(lambda: len(re.findall(r'^CASES create c\w+ item', log(1)[m[1]:], re.M)) >= 3, 20))
    # Everybody for themselves.
    m = begin('crates', 'race'); live.require('seen_from_the_start', made(m)); time.sleep(4); report['crates_seen'] = [lying(s) for s in (0, 1)]; check('all_three_in_both', kinds(0) == kinds(1) == ['o1', 'o2', 'o3']); check('three_at_the_server', len(listed()) == 3)
    live.require('s1_takes_one', fetch('o1', m, 1, got=lambda: on_back(1)['o1'] == 1)); check('gone_for_s0', bool(until(lambda: kinds(0) == ['o2', 'o3'], 20, 1))); live.require('s0_takes_one', fetch('o2', m, got=lambda: on_back(0)['o2'] == 1)); check('gone_for_s1', bool(until(lambda: kinds(1) == ['o3'], 20, 1))); live.pictures('crates-taken')
    goto(0, -40, 0); check('s0_home_first', bool(until(lambda: ended(0, m), 30))); time.sleep(12); report['crates_first_home'] = [(lying(s), on_back(s)) for s in (0, 1)]
    check('s1_goes_on_with_theirs', not ended(1, m) and on_back(1)['o1'] == 1 and 'o3' in kinds(1)); check('none_left_with_s0', lying(0) == before[0] and not any(on_back(0).values())); live.pictures('crates-first-home')
    goto(1, -40, 3); check('s1_home', bool(until(lambda: ended(1, m), 30))); check('all_gone_after_the_race', bool(until(nothing, 40, 2))); live.pictures('crates-race-over')
    # Together, and one of them leaves with a crate.
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')
    m = begin('crates', 'coop', listed=True); live.require('seen_again', made(m)); live.require('s1_takes_one_again', fetch('o1', m, 1, got=lambda: on_back(1)['o1'] == 1)); stand(1, 24, 6); time.sleep(6); ds(1, 'cmd', 'puppet.job', 'abandon')
    near = lambda: [(x, y) for o, x, y in lying(0) if o == 'o1' and math.hypot(x - X - 24, y - Y - 6) < 6]; check('lies_where_s1_left_it', bool(until(near, 25, 1))); check('none_left_with_s1', bool(until(lambda: lying(1) == before[1] and not any(on_back(1).values()), 15, 1))); live.pictures('crates-left')
    found = near(); k = len(log(0)); ds(0, 'cmd', 'puppet.cargo', 'groundz', *[f'{v:.2f}' for v in found[0]]) if found else None; z = until(lambda: re.findall(r'^GROUNDZ \S+ \S+ (-?[\d.]+)', log(0)[k:], re.M), 5) if found else None
    live.require('s0_takes_it_up', bool(z) and fetch('o1', m, 0, (*found[0], float(z[-1])), lambda: on_back(0)['o1'] == 1)); check('counts_for_s0', on_back(0)['o1'] == 1 and bool(re.search(r'^JOBCARGO 3 of 3 there, 1 carried', log(0)[m[0]:], re.M)))
    # And in again: whoever comes later makes none of them anew.
    k = len(log(1)); back_into('crates'); live.require('s1_in_it_again', bool(until(lambda: re.search(r'^JOB state held -> running', log(1)[k:], re.M), 70))); check('sees_what_is_left', bool(until(lambda: kinds(1) == ['o2', 'o3'], 30, 2)))
    time.sleep(10); report['crates_joined'] = [listed(), [lying(s) for s in (0, 1)], re.findall(r'^(?:JOBCARGO|CASES (?:create|gone|make)).*$', log(1)[k:], re.M)[-20:]]; check('no_second_set', len(listed()) == 3 and kinds(0) == kinds(1) == ['o2', 'o3'] and not re.search(r'^JOBCARGO \S+ asked for', log(1)[k:], re.M)); live.pictures('crates-joined')
    goto(0, -40, 0); check('home_with_it', bool(until(lambda: ended(0, m), 30))); check('all_gone_after_the_convoy', bool(until(nothing, 40, 2))); k = [len(log(s)) for s in (0, 1)]; time.sleep(10); check('and_stays_gone', nothing() and not any('CASES create' in log(s)[k[s]:] for s in (0, 1)))
    # The one who began it leaves: the crates stay with whoever goes on, and coming back brings no others.
    m = begin('crates', 'coop', listed=True); live.require('there_once_more', made(m)); ds(0, 'cmd', 'puppet.job', 'abandon'); time.sleep(12); check('they_stay_without_the_starter', kinds(1) == ['o1', 'o2', 'o3'] and lying(0) == before[0] and len(listed()) == 3)
    live.require('s1_takes_one_alone', fetch('o1', m, 1, got=lambda: on_back(1)['o1'] == 1)); k = len(log(0)); back_into('crates', 0); live.require('s0_in_it_again', bool(until(lambda: re.search(r'^JOB state held -> running', log(0)[k:], re.M), 70)))
    check('the_starter_sees_what_is_left', bool(until(lambda: kinds(0) == ['o2', 'o3'], 30, 2))); time.sleep(10); report['crates_starter_back'] = [listed(), [lying(s) for s in (0, 1)], re.findall(r'^(?:JOBCARGO|CASES (?:create|gone|make)).*$', log(0)[k:], re.M)[-20:]]
    check('no_third_set', len(listed()) == 3 and kinds(0) == kinds(1) == ['o2', 'o3'] and not re.search(r'^JOBCARGO \S+ asked for', log(0)[k:], re.M)); live.pictures('crates-starter-back')
    goto(1, -40, 0); check('home_for_both', bool(until(lambda: ended(1, m) and re.search(r'^JOB state running -> finished', log(0)[k:], re.M), 30))); check('all_gone_after_that_too', bool(until(nothing, 40, 2)))
    report['crates_lines'] = [re.findall(r'^(?:JOBCARGO|CASES (?:create|gone|make|take|put|delete)|JOB state).*$', log(s)[m[s]:], re.M)[-40:] for s in (0, 1)]


def far():
    """Crates by their number: whoever comes near one makes it, once for everybody, and it counts once: set down in the finish, driven there, or carried."""
    had = [held(s) for s in (0, 1)]; on_back = lambda s: held(s, had[s]); asked = lambda s: sorted(re.findall(r'^JOBCARGO (\S+) asked for', log(s)[m[s]:], re.M)); brought = lambda s: (re.findall(r'^JOB brought (\d+) of 3 to finish, (\d+) by him', log(s)[m[s]:], re.M) or [None])[-1]
    listed = lambda: [c for c in live.http('GET', f'/coop/cases?area=200&r=3000&x={X:g}&z={Y:g}', token=live.tokens[0], header='X-Coop-Token')['cases'] if c.get('job') and c['where'] != 'gone']
    def records(s):   # of those kinds in that game, wherever they are: also on a vehicle
        k = len(log(s)); ds(s, 'cmd', 'puppet.cargo', 'list', '0'); rows = until(lambda: re.search(r'^CARGO list \d+ records[^\n]*', log(s)[k:], re.M), 15, .5); return sorted(i for i in re.findall(r'item=0x(\w+)', rows.group(0) if rows else '') if int(i, 16) in CRATES.values())
    before = [records(s) for s in (0, 1)]; m = begin('far', 'coop'); check('two_are_near', bool(until(lambda: asked(0) == ['o1', 'o3'], 25))); check('its_truck_in_both', bool(both(r'^JOBVEHICLE o4 stands there', 30, m))); time.sleep(12)
    check('the_far_one_waits', asked(0) == ['o1', 'o3'] and not asked(1) and len(listed()) == 2)
    # Whoever comes to it makes it, and brings it.
    live.require('s1_is_there', travel(1, -36, -350, 144.5)); live.require('s1_makes_the_far_one', bool(until(lambda: asked(1) == ['o2'], 60))); lies = lambda: re.findall(r'^JOBCARGO o2 lies at (\S+) (\S+) (\S+)', log(1)[m[1]:], re.M); check('once', bool(until(lambda: len(listed()) == 3, 20)) and asked(0) == ['o1', 'o3']); live.pictures('far-one')
    live.require('s1_takes_it', bool(until(lies, 20)) and fetch('o2', m, 1, [float(v) for v in lies()[-1]], lambda: on_back(1)['o2'] == 1)); check('s0_knows_who_has_it', bool(until(lambda: re.search(r'^JOBCARGO 2 of 3 there, 0 carried, 1 with others', log(0)[m[0]:], re.M), 20)))
    # Set down in the finish, before that is asked for: it counts as soon as somebody of the run stands there.
    live.require('s1_is_back', travel(1, -46, 8, Z - 2)); time.sleep(6); live.require('s1_sets_it_down', storyplay.offload(live.tag, 1, 'Metals') and bool(until(lambda: on_back(1)['o2'] == 0, 15, 1))); live.pictures('far-set-down'); goto(1, 40, 0); live.require('the_second_goal', bool(both(r'^JOB Now the crates\.', 25, m))); time.sleep(3); check('nobody_there_yet', brought(0) is None and brought(1) is None)
    stand(0, -40, -8); check('counts_for_who_stands_there', bool(until(lambda: brought(0) == ('1', '1') and brought(1) == ('1', '0'), 20))); live.pictures('far-counted')
    # Driven there.
    ds(0, 'cmd', 'puppet.ride', 'place', f'{X - 12:g}', f'{Y + 4:g}', f'{Z + .6:g}', '180'); time.sleep(4); k = len(log(0)); ds(0, 'cmd', 'puppet.environment', 'labels', 'load'); live.require('on_the_truck', bool(until(lambda: re.search(r'^LABELS load: 1 onto the truck', log(0)[k:], re.M), 10))); time.sleep(4)
    for dy, h in ((2.4, 270), (-2.4, 90)):
        ds(0, 'cmd', 'puppet.ride', 'place', f'{X - 14.8:.2f}', f'{Y + dy:.2f}', f'{Z + .6:g}', str(h)); time.sleep(2); live.pad_done(0, ('key F 300', 'wait 9000'))
        if re.search(r'^RIDE local kind=2', log(0)[k:], re.M): break
    live.require('s0_drives', bool(re.search(r'^RIDE local kind=2', log(0)[k:], re.M))); check('not_yet', brought(0) == ('1', '1')); live.pictures('far-truck')
    for _ in range(8):
        live.pad_done(0, ('key W 1300', 'wait 500'))
        if until(lambda: brought(0) == ('2', '2'), 1.5): break
    ds(0, 'pad', 'key S 1500'); check('counts_on_the_truck', brought(0) == ('2', '2') and bool(until(lambda: brought(1) == ('2', '0'), 10))); time.sleep(2); live.pictures('far-driven'); check('s0_gets_off_again', get_off(0))
    # And on his back.
    live.require('s1_takes_the_last', fetch('o3', m, 1, got=lambda: on_back(1)['o3'] == 1)); goto(1, -40, 5); check('done_for_both', bool(both(r'^JOB state running -> finished', 30, m))); report['far'] = [re.findall(r'^(?:JOBCARGO|JOB (?:brought|state|stage|result)|CASES (?:create|gone|make|take|put|delete)|LABELS).*$', log(s)[m[s]:], re.M)[-60:] for s in (0, 1)]
    check('one_each_by_who', brought(0) == ('3', '2') and brought(1) == ('3', '1')); check('nothing_left', bool(until(lambda: [records(s) for s in (0, 1)] == before and not listed(), 40, 2))); live.pictures('far-over')


def online():
    until(lambda: all('JOBS server policy' in log(s) for s in (0, 1)), 40, 2)
    mark = len(log(0)); ds(0, 'cmd', 'puppet.job', 'publish', 'online')
    pub = until(lambda: re.search(r'^JOB published ([0-9a-z]{12}) v(\d+) digest ([0-9a-f]{32})', log(0)[mark:], re.M), 20)
    live.require('published', bool(pub)); ident, _, digest = pub.groups(); report['published'] = [ident, digest]
    goto(0, 0, 0); goto(1, 4, 4); time.sleep(8); m = [len(log(s)) for s in (0, 1)]
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'fetch', ident, 'hostile')
    live.require('online_both_ready', both(r'^JOB state loaded -> ready', 40, m)); time.sleep(3)
    ds(0, 'cmd', 'puppet.job', 'go'); live.require('online_both_running', both(r'^JOB state held -> running', 30, m))
    goto(0, 40, 0); goto(1, 41, 1); time.sleep(6)
    ds(0, 'cmd', 'puppet.job', 'shove'); check('shove_landed', bool(until(lambda: re.search(r'^JOB hostile shove from .* landed', log(1)[m[1]:], re.M), 12))); live.pictures('shove')
    # A real fall, 80 m, away from the zone: knocked out, not dead (comeback.h); at the start again and playing in seconds.
    ds(1, 'cmd', 'puppet.ride', 'place', f'{X - 30:g}', f'{Y:g}', f'{Z + 80:g}', '0'); t = time.time()
    goto(0, 0, 0)   # nobody holds the zone, so the match stays open
    check('visitor_knocked_out', bool(until(lambda: re.search(r'^JOBBACK out ', log(1)[m[1]:], re.M), 40, .3))); report['fell_after'] = round(time.time() - t, 1)
    live.pictures('out'); died = []
    def up():
        vitals = runtime.reader(1, 'groupstate.py', 'vitals') or {}; died.append(vitals.get('dead')); return re.search(r'^JOBBACK plays on', log(1)[m[1]:], re.M)
    check('visitor_plays_on', bool(until(up, 30, .5))); report['away_seconds'] = round(time.time() - t, 1)
    report['jobback'] = re.findall(r'^JOBBACK.*$', log(1)[m[1]:], re.M); report['ui_after'] = live.ui(1)[:120]
    check('never_dead', True not in died); check('dead_hold_nothing', points(1, m[1])[0] == 0); check('visitor_back_in_the_world', bool(in_world(live.ui(1)))); live.pictures('back')
    goto(1, 40, 0); check('visitor_scores_after_death', bool(until(lambda: points(1, m[1])[0] >= 5, 40))); live.pictures('scores')
    goto(1, 0, 0); goto(0, 40, 0)
    check('still_in_the_match', not re.search(r'^JOB state running -> (failed|abandoned)', log(1)[m[1]:], re.M))
    check('online_both_finished', bool(both(r'^JOB state running -> finished', 90, m)))
    check('online_both_recorded', bool(both(r'^JOB verdict (track-only|verified)', 30, m)))
    report['verdicts'] = [re.findall(r'^JOB (?:verdict|run not|report|hostile).*$', log(s)[m[s]:], re.M)[-5:] for s in (0, 1)]
    board = live.http('GET', f'/coop/job-board?id={ident}&digest={digest}'); report['ladder'] = board.get('ladder')
    rows = board.get('ladder') or []
    check('ladder_right', len(rows) == 2 and rows[0]['wins'] == 1 and rows[0]['best'] >= 50 and rows[1]['wins'] == 0 and rows[1]['best'] >= 5 and all(r['played'] == 1 for r in rows))
    ds(0, 'cmd', 'puppet.job', 'board', ident, digest); check('ladder_in_the_game', bool(until(lambda: re.search(r'^JOB ladder 1\. .* 1 win of 1', log(0)[m[0]:], re.M), 12)))


def side(slot, mark):
    found = re.findall(r'^JOB side (\d) of 2 has (\d+), best other (\d+)', log(slot)[mark:], re.M); return tuple(map(int, found[-1])) if found else None


def state(slot):
    """What the job finder says now: its state line."""
    mark = len(log(slot)); ds(slot, 'cmd', 'puppet.job', 'find', 'state')
    found = until(lambda: re.search(r'^FINDER state (.*)$', log(slot)[mark:], re.M), 12, .5); return found.group(1) if found else ''


def find():
    """The finder: s0 looks for the match by name and is taken to its start 300 m away; s1, 500 m off, is asked and joins with the real key;
    s0 begins, both play, and s1 goes back to where he was."""
    until(lambda: all('JOBS server policy' in log(s) for s in (0, 1)), 40, 2)
    if {'publish', 'change'} & set(PARTS): time.sleep(60)   # one publish a minute per player
    mark = len(log(0)); ds(0, 'cmd', 'puppet.job', 'publish', 'online')
    live.require('find_published', bool(until(lambda: re.search(r'^JOB published ', log(0)[mark:], re.M), 20)))
    goto(0, 300, 0, 40); goto(1, -500, 0, 60); time.sleep(12); m = [len(log(s)) for s in (0, 1)]
    ds(0, 'pad', 'tap F11', 'wait 1500'); time.sleep(3); report['find_open'] = state(0); live.pictures('find')
    check('finder_opens_with_the_job', 'open' in report['find_open'] and ('Smoke online match' in report['find_open'] or 'Today' in report['find_open']))   # with others on the server, the one of the day
    ds(0, 'cmd', 'puppet.job', 'find', 'type', 'online'); ds(0, 'cmd', 'puppet.job', 'find', 'key', 'enter')
    live.require('find_loaded', bool(until(lambda: re.search(r'^JOB loaded ', log(0)[m[0]:], re.M), 15)))
    report['find_hint'] = state(0); check('told_to_go', 'Go to the start' in report['find_hint'])
    asked = until(lambda: 'wants to play' in state(1), 40, 3); report['find_asked'] = state(1); check('other_is_asked_by_name', bool(asked) and 'Host Sam wants to play' in report['find_asked']); live.pictures('asked')
    ds(1, 'cmd', 'puppet.job', 'find', 'press'); ds(0, 'pad', 'tap F11', 'wait 1000')   # the real key reaches only the game in front
    live.require('both_at_the_start', both(r'^JOB state loaded -> ready', 60, m)); until(lambda: '2 players here' in state(0), 30, 3)
    report['moved'] = [re.findall(r'^FINDER .*$', log(s)[m[s]:], re.M)[-6:] for s in (0, 1)]; report['find_ready'] = state(0)
    check('sees_both_there', '2 players here' in report['find_ready']); live.pictures('ready')
    ds(0, 'pad', 'tap F11', 'wait 1000'); live.require('find_running', both(r'^JOB state held -> running', 30, m))
    goto(0, 40, 0); check('find_finished', bool(both(r'^JOB state running -> finished', 110, m))); time.sleep(3)
    ds(1, 'cmd', 'puppet.job', 'find', 'press'); time.sleep(1); report['find_after'] = state(1); check('offers_the_way_back', 'on Play again' in report['find_after'])   # again, a like, then the way back
    ds(1, 'cmd', 'puppet.job', 'find', 'key', 'right'); ds(1, 'cmd', 'puppet.job', 'find', 'key', 'enter')
    check('liked', bool(until(lambda: re.search(r'^JOB liked', log(1)[m[1]:], re.M), 12))); live.pictures('next')
    for _ in range(3):   # a like put him back on Play again
        if 'on Go back' in state(1): break
        ds(1, 'cmd', 'puppet.job', 'find', 'key', 'right'); time.sleep(.4)
    report['find_back'] = state(1); check('way_back_beside_it', 'on Go back' in report['find_back'])
    ds(1, 'cmd', 'puppet.job', 'find', 'key', 'enter'); check('went_back', bool(until(lambda: re.search(r'^FINDER back to where he was', log(1)[m[1]:], re.M), 10))); time.sleep(10); live.pictures('back')
    report['finder_lines'] = [re.findall(r'^FINDER (?!state).*$', log(s)[m[s]:], re.M)[-12:] for s in (0, 1)]


def events():
    """The rule job_events: nobody asks for anything, and the server itself invites both to its job; both take it with their key and stand at its start."""
    until(lambda: all('JOBS server policy' in log(s) for s in (0, 1)), 40, 2); mark = len(log(0)); ds(0, 'cmd', 'puppet.job', 'publish', 'online')
    live.require('event_published', bool(until(lambda: re.search(r'^JOB published ', log(0)[mark:], re.M), 20)))
    goto(0, 200, 0, 40); goto(1, -200, 0, 40); m = [len(log(s)) for s in (0, 1)]
    said = until(lambda: all('starts now' in state(s) for s in (0, 1)), 200, 6); report['events'] = [state(s) for s in (0, 1)]; live.pictures('event')
    live.require('both_invited_by_the_server', bool(said))
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'find', 'press')
    check('both_came', both(r'^JOB state loaded -> ready', 60, m))
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'unload')


def zones(said):
    """The match with one zone, set down in flight. By its name: which card is where under "Begin with" changes with every game that is added."""
    ds(0, 'pad', 'key F6 250', 'wait 3000', 'press B 120', 'wait 300', 'key E 2500', 'wait 500'); live.require('flies', said(r'^STRANDBOX flying', 20)); over(0)
    ds(0, 'cmd', 'puppet.flycam', 'make', 'start:capture', str(X), str(Y), str(Z)); live.require('built', said(r'^STRANDBOX set minutes 10', 25)); time.sleep(1)


def trial():
    until(lambda: all('JOBS server policy' in log(s) for s in (0, 1)), 40, 2); goto(0, 0, 0); goto(1, -200, 0, 40); time.sleep(8); m = [len(log(s)) for s in (0, 1)]
    said = lambda rx, seconds, s=0: bool(until(lambda: re.search(rx, log(s)[m[s]:], re.M), seconds))
    ds(0, 'cmd', 'puppet.job', 'edit', 'new'); time.sleep(1); ds(0, 'cmd', 'puppet.job', 'edit', 'write', 'Ridge'); time.sleep(1)
    zones(said)
    ds(0, 'pad', 'key P 120', 'wait 800', 'press RIGHT 120', 'wait 500'); time.sleep(2); live.pictures('trial-shelf'); ds(0, 'pad', 'press A 150', 'wait 800')
    live.require('sent', said(r'^STRANDBOX the draft is tried with others', 15)); live.require('at_its_start', said(r'^JOB state loaded -> ready', 40))
    live.require('other_is_asked', bool(until(lambda: 'and wants to try it' in state(1), 60, 5))); report['trial_ask'] = state(1); live.pictures('trial-ask')
    ds(1, 'cmd', 'puppet.job', 'find', 'press'); live.require('other_came', said(r'^JOB state loaded -> ready', 60, 1)); time.sleep(5); report['trial_ready'] = [state(s) for s in (0, 1)]; live.pictures('trial-ready')
    ds(0, 'cmd', 'puppet.job', 'find', 'press'); live.require('both_play', bool(both(r'^JOB state held -> running', 40, m))); time.sleep(6); live.pictures('trial-playing')
    check('nothing_published', not any('JOB published' in log(s)[m[s]:] for s in (0, 1)))
    ds(0, 'pad', 'key F6 200', 'wait 6000'); check('back_to_building', said(r'^STRANDBOX the player ended the dry run', 5) and len(re.findall(r'^STRANDBOX flying', log(0)[m[0]:], re.M)) == 2); live.pictures('trial-back')
    ds(1, 'cmd', 'puppet.job', 'unload'); ds(0, 'pad', 'key F6 150', 'wait 3000')


def together():
    # One job built by two at the same time: opened from the shelf, found in the finder, each sees what the other places and where he looks from.
    until(lambda: all('JOBS server policy' in log(s) for s in (0, 1)), 40, 2); goto(0, 0, 0); goto(1, -200, 0, 40); time.sleep(8); m = [len(log(s)) for s in (0, 1)]
    said = lambda rx, seconds, s=0: bool(until(lambda: re.search(rx, log(s)[m[s]:], re.M), seconds))
    draft = lambda s: (re.findall(r'^STRANDBOX together: the draft is (\S+), (\d+) things', log(s)[m[s]:], re.M) or [None])[-1]
    edit = lambda s, *line: ds(s, 'cmd', 'puppet.job', 'edit', *line)
    edit(0, 'new'); time.sleep(1); edit(0, 'write', 'Ridge'); time.sleep(1); ds(0, 'pad', 'key F6 250', 'wait 3000', 'press B 120', 'wait 300', 'key E 1500', 'wait 500'); live.require('flying', said(r'^STRANDBOX flying', 20)); time.sleep(8)
    edit(0, 'put', 'checkpoint', '1165', '149', '262'); time.sleep(1); edit(0, 'sel', 'none')
    ds(0, 'pad', 'key P 120', 'wait 800', 'press RIGHT 120', 'wait 250', 'press RIGHT 120', 'wait 500'); time.sleep(2); live.pictures('together-shelf'); ds(0, 'pad', 'press A 150', 'wait 800')
    live.require('open', said(r'^STRANDBOX together: Open:', 20))
    ds(1, 'cmd', 'puppet.job', 'find', 'press'); time.sleep(6)
    for _ in range(12):   # under Right now, behind the jobs of the day
        if 'on Build with' in state(1): break
        ds(1, 'cmd', 'puppet.job', 'find', 'key', 'right'); time.sleep(1)
    report['together_card'] = state(1); live.pictures('together-card'); live.require('offered', 'on Build with' in state(1)); ds(1, 'cmd', 'puppet.job', 'find', 'key', 'enter')
    live.require('along', said(r'^STRANDBOX together: You build along with', 40, 1) and said(r'^STRANDBOX flying', 40, 1)); live.require('told', said(r'^STRANDBOX together: \S.* builds along', 20)); time.sleep(3); live.pictures('together-both')
    edit(1, 'put', 'mule', '1172', '149', '270', '3'); edit(0, 'put', 'truck', '1150', '149', '275'); edit(0, 'put', 'shelter', '1140', '149', '268')
    edit(0, 'put', 'scenery:mnmd_tent_p017', '1185', '148', '290', '180'); time.sleep(1); edit(1, 'put', 'scenery:assh_cntn_b101_c001', '1160', '149', '285', '30')
    same = lambda n: bool(until(lambda: draft(0) and draft(0) == draft(1) and draft(0)[1] == str(n), 30)); live.require('both_have_all', same(7)); check('scenery_stands_for_both', all(said(r'^SCENERY \S+ stands: \S*/' + piece + ',', 20, s) for s in (0, 1) for piece in ('mnmd_tent_p017', 'assh_cntn_b101_c001'))); time.sleep(8); live.pictures('together-placed')
    edit(1, 'undo'); check('his_undo_is_his', same(6)); edit(1, 'redo'); check('and_back', same(7)); edit(0, 'sel', 'next'); time.sleep(3); live.pictures('together-chosen')
    report['together_draft'] = [draft(s) for s in (0, 1)]
    ds(1, 'pad', 'key P 120', 'wait 900'); time.sleep(2); live.pictures('together-with'); ds(1, 'pad', 'press B 120', 'wait 300', 'key F6 150', 'wait 3000'); ds(0, 'pad', 'key F6 150', 'wait 3000')
    for s in (0, 1): over(s); edit(s, 'close')


def run_pid(slot): return json.loads((Path(__import__('kitenv').N + '-live') / f'run-{live.tag}{"-s1" if slot else ""}.json').read_text())['pid']


def face(slot, want):
    # The camera turned to a heading (degrees from north, clockwise), by the right stick.
    import camyaw
    for _ in range(7):
        off = (want - camyaw.cam(run_pid(slot))[2][1] + 540) % 360 - 180
        if abs(off) < 10: return
        ds(slot, 'pad', f'look {1 if off > 0 else -1} 0 {int(min(1200, max(120, abs(off) * 7)))}', 'wait 200'); time.sleep(1.2)


def best():
    # The best run is run against: s0 sets it, s1 sees its light beside him and hears at each checkpoint how far behind he is, s0 then runs against himself.
    until(lambda: all('JOBS server policy' in log(s) for s in (0, 1)), 40, 2); mark = len(log(0)); ds(0, 'cmd', 'puppet.job', 'publish', 'best')
    live.require('race_published', bool(until(lambda: re.search(r'^JOB published ', log(0)[mark:], re.M), 20)))
    ident = re.findall(r'^JOB published (\S+)', log(0)[mark:], re.M)[-1]; goto(0, 0, 0); goto(1, 0, -200, 40); time.sleep(8)
    def run(slot, name, metres, pause, shots=()):
        m = len(log(slot)); said = lambda rx, secs: bool(until(lambda: re.search(rx, log(slot)[m:], re.M), secs))
        goto(slot, 0, 0); time.sleep(5); ds(slot, 'cmd', 'puppet.job', 'fetch', ident, 'race'); live.require(name + '_ready', said(r'^JOB state loaded -> ready', 40)); time.sleep(4)
        if shots: live.pictures(name + '-flight'); until(lambda: re.search(r'^TOUR over', log(slot)[m:], re.M), 12); time.sleep(1); live.pictures(name + '-before')
        if shots:   # the camera along the way, for the pictures
            face(slot, math.degrees(math.atan2(WAY[1][0], WAY[1][1])) % 360)
        ds(slot, 'cmd', 'puppet.job', 'go'); live.require(name + '_running', said(r'^JOB state held -> running', 30)); n = 0
        for (ax, ay), (bx, by) in zip(WAY, WAY[1:]):
            steps = max(1, int(((bx - ax) ** 2 + (by - ay) ** 2) ** .5 / metres + .99))
            for i in range(1, steps + 1):
                goto(slot, ax + (bx - ax) * i / steps, ay + (by - ay) * i / steps, 6); time.sleep(pause); n += 1
                if n in shots: ds(slot, 'shot', f'{name}-{n}')
            time.sleep(.6)
            if shots: ds(slot, 'shot', f'{name}-gap')
        live.require(name + '_finished', said(r'^JOB state running -> finished', 20)); time.sleep(3)
        if shots: ds(slot, 'shot', f'{name}-end')
        lines = re.findall(r'^(?:RIVAL|JOB (?:result|Smoke ridge)).*$', log(slot)[m:], re.M); report[name] = lines; ds(slot, 'cmd', 'puppet.job', 'unload'); goto(slot, 0, -200, 40); time.sleep(4); return '\n'.join(lines)
    first = run(0, 'first', 5, .45); check('nobody_before_him', 'RIVAL best run' not in first)
    second = run(1, 'second', 3, .4, (2, 6, 11, 16, 24, 32, 40)); check('he_runs_against_the_best', bool(re.search(r'^RIVAL best run of ', second, re.M))); check('behind_at_each', len(re.findall(r'^RIVAL checkpoint \d: .* behind ', second, re.M)) >= 2)
    third = run(0, 'third', 5, .45, (4, 10)); check('his_own_best', bool(re.search(r'^RIVAL best run \(his own\)', third, re.M)))
    # Both at once: the places while they run, and everyone's time at the end.
    m = [len(log(s)) for s in (0, 1)]
    for s in (0, 1): goto(s, 3 * s, 3 * s); time.sleep(2); ds(s, 'cmd', 'puppet.job', 'fetch', ident, 'race')
    live.require('both_ready', bool(both(r'^JOB state loaded -> ready', 40, m))); time.sleep(12); ds(0, 'cmd', 'puppet.job', 'go'); live.require('both_run', bool(both(r'^JOB state held -> running', 30, m)))
    way = [(a[0] + (b[0] - a[0]) * i / 8, a[1] + (b[1] - a[1]) * i / 8) for a, b in zip(WAY, WAY[1:]) for i in range(1, 9)]; at_ = [0, 0]; step = 0
    while min(at_) < len(way):
        step += 1
        for s in (0, 1):
            if at_[s] < len(way) and (s == 0 or step % 3): goto(s, *way[at_[s]], 6); at_[s] += 1
        time.sleep(.35)
        if step in (2, 14): live.pictures('both-level' if step == 2 else 'both-way')
    check('both_finished', bool(both(r'^JOB state running -> finished', 25, m))); time.sleep(2.5); live.pictures('both-end')
    # What the finder says after it: the job of the day, and who did most this week.
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'unload')
    time.sleep(25); ds(0, 'cmd', 'puppet.job', 'find', 'press'); time.sleep(2); report['finder_now'] = state(0); live.pictures('best-finder')
    for _ in range(7):
        if 'Porters of the week' in state(0): break
        ds(0, 'cmd', 'puppet.job', 'find', 'key', 'pgup'); time.sleep(1.5)
    report['finder_week'] = state(0); live.pictures('best-week'); check('week_shelf', 'Porters of the week' in report['finder_week']); ds(0, 'cmd', 'puppet.job', 'find', 'key', 'esc')


def back_into(name, s=1):
    """That copy gives the job up, goes away, and into the run under way from the finder's list, as a player does it."""
    tag = name if s else name + '_for_s0'
    ds(s, 'cmd', 'puppet.job', 'unload'); goto(s, -200, 0, 40); time.sleep(8); ds(s, 'cmd', 'puppet.job', 'find', 'press'); time.sleep(3)
    for _ in range(5):
        if 'shelf Right now' in state(s): break
        ds(s, 'cmd', 'puppet.job', 'find', 'key', 'pgup'); time.sleep(1)
    live.require(tag + '_is_listed', bool(until(lambda: '(Join' in state(s), 40, 3))); report[tag + '_state'] = state(s); live.pictures(tag.replace('_', '-') + '-list'); ds(s, 'cmd', 'puppet.job', 'find', 'key', 'enter')


def under():
    until(lambda: all('JOBS server policy' in log(s) for s in (0, 1)), 40, 2); mark = len(log(0)); ds(0, 'cmd', 'puppet.job', 'publish', 'match')
    live.require('match_published', bool(until(lambda: re.search(r'^JOB published ', log(0)[mark:], re.M), 20)))
    ident = re.findall(r'^JOB published (\S+)', log(0)[mark:], re.M)[-1]; goto(0, 0, 0); goto(1, -200, 0, 40); time.sleep(8); m = [len(log(s)) for s in (0, 1)]
    ds(0, 'cmd', 'puppet.job', 'fetch', ident, 'race'); live.require('alone_ready', bool(until(lambda: re.search(r'^JOB state loaded -> ready', log(0)[m[0]:], re.M), 40))); ds(0, 'cmd', 'puppet.job', 'go')
    live.require('alone_running', bool(until(lambda: re.search(r'^JOB state held -> running', log(0)[m[0]:], re.M), 30))); goto(0, 40, 0); time.sleep(12)
    ran = lambda n: bool(until(lambda: len(re.findall(r'^JOB state held -> running', log(1)[m[1]:], re.M)) >= n, 70))
    def in_it(name):
        time.sleep(12); a, b = points(0, m[0]), points(1, m[1]); report[name] = [a, b]; check(name, b[1] >= 10 and abs(b[1] - a[0]) <= 10); live.pictures(name)
    # He answers a wish that is no wish any more: taken to the start, told that it is under way, and in with one more press.
    ds(1, 'cmd', 'puppet.job', 'find', 'press'); live.require('told_under_way', bool(until(lambda: 'is under way' in state(1), 60, 3))); report['under_hint'] = state(1); live.pictures('under-hint')
    ds(1, 'cmd', 'puppet.job', 'find', 'press'); live.require('in_it', ran(1)); in_it('has_the_others_points'); check('s0_is_told', bool(re.search(r'^JOB .*joins\.', log(0)[m[0]:], re.M)))
    # He leaves, and comes back from the list.
    back_into('under'); live.require('in_it_again', ran(2)); in_it('has_them_again')
    check('both_finished', bool(both(r'^JOB state running -> finished', 240, m))); report['under_ends'] = [re.findall(r'^JOB (?:result|Smoke match).*$', log(s)[m[s]:], re.M)[-3:] for s in (0, 1)]


def earlier():
    """Still in the air over the version just published: the one before comes back, what was open is kept beside it."""
    m = len(log(0)); ds(0, 'pad', 'key P 120', 'wait 1200'); time.sleep(2); live.pictures('change-earlier-card'); ds(0, 'pad', 'press RIGHT 150', 'wait 600', 'press A 150', 'wait 1500')
    check('version_before_is_back', bool(until(lambda: re.search(r'^STRANDBOX the version before: Version 1 is back', log(0)[m:], re.M), 15))); live.pictures('change-earlier')
    kept = list((live.mods[0].parent / 'jobs').glob('draft-*-v2.dsjob.json')); report['kept_beside'] = [p.name for p in kept]; check('what_was_open_is_kept', len(kept) == 1)
    for p in kept: p.unlink()


def change():
    until(lambda: all('JOBS server policy' in log(s) for s in (0, 1)), 40, 2); mark = len(log(0)); ds(0, 'cmd', 'puppet.job', 'publish', 'match')
    live.require('match_published', bool(until(lambda: re.search(r'^JOB published ', log(0)[mark:], re.M), 20))); began = time.time()
    ident = re.findall(r'^JOB published (\S+)', log(0)[mark:], re.M)[-1]
    for s in (0, 1): goto(s, 4 * s, 4 * s)
    time.sleep(8)
    def opened(s, says):
        m = len(log(s)); ds(s, 'cmd', 'puppet.job', 'find', 'press'); time.sleep(4)
        for _ in range(5):   # another part's job may stand before it
            if 'on Smoke match' in state(s): break
            ds(s, 'cmd', 'puppet.job', 'find', 'key', 'right'); time.sleep(1)
        ds(s, 'cmd', 'puppet.job', 'find', 'key', 'enter')
        live.require(f'loaded_s{s}', bool(until(lambda: re.search(r'^JOB loaded ' + ident, log(s)[m:], re.M), 30))); time.sleep(3); ds(s, 'cmd', 'puppet.job', 'unload'); time.sleep(2); ds(s, 'cmd', 'puppet.job', 'find', 'press'); time.sleep(2)
        for _ in range(5):
            if 'shelf Right now' in state(s): break
            ds(s, 'cmd', 'puppet.job', 'find', 'key', 'pgup'); time.sleep(1)
        for _ in range(4):
            if 'on Change it' in state(s): break
            ds(s, 'cmd', 'puppet.job', 'find', 'key', 'right'); time.sleep(1)
        live.pictures(f'change-card-s{s}'); ds(s, 'cmd', 'puppet.job', 'find', 'key', 'enter')
        live.require(f'opened_s{s}', bool(until(lambda: re.search(r'^STRANDBOX opened Smoke match ' + says, log(s)[m:], re.M) and re.search(r'^STRANDBOX flying', log(s)[m:], re.M), 40))); time.sleep(3); live.pictures(f'change-open-s{s}')
        ds(s, 'pad', 'key P 120', 'wait 1200'); time.sleep(2); live.pictures(f'change-publish-s{s}'); k = len(log(s)); ds(s, 'pad', 'press A 150', 'wait 1500')
        return lambda: (re.findall(r'^JOB published (\S+) v(\d+)', log(s)[k:], re.M) or [None])[-1]
    time.sleep(max(0, 62 - (time.time() - began))); got = opened(0, 'for its next version'); live.require('next_published', bool(until(got, 20))); report['next'] = got(); check('own_is_its_next_version', got() == (ident, '2')); earlier(); ds(0, 'pad', 'key F6 150', 'wait 3000')
    got = opened(1, 'as a copy of his own'); live.require('copy_published', bool(until(got, 20))); report['copy'] = got(); check('copy_is_a_new_job', got()[0] != ident and got()[1] == '1'); ds(1, 'pad', 'key F6 150', 'wait 3000')


def late():
    m = begin('late', 'coop'); made = lambda s: len(re.findall(r'^SPAWNREG group \d+ mule ready in', log(s)[m[s]:], re.M))
    goto(1, 0, -150); time.sleep(8); goto(0, 0, 185, 62)   # (a hillside, 50 m above the start: any lower and he is put into it, and dies)
    live.require('there_for_s0', bool(until(lambda: made(0) == 1, 60))); live.require('told_but_far', bool(until(lambda: re.search(r'^JOB trap spawn .*not made here', log(1)[m[1]:], re.M), 20)))
    time.sleep(20); check('none_while_far', made(1) == 0); goto(1, 4, 180, 62)
    check('there_once_near', bool(until(lambda: made(1) == 1, 60))); time.sleep(10); check('only_one', made(1) == 1 and made(0) == 1); live.pictures('late')
    report['late_lines'] = re.findall(r'^JOB trap spawn.*$', log(1)[m[1]:], re.M)
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')


def enemies(s):
    """Those a job brought, as this game reads them (mstate.h)."""
    k = len(log(s)); ds(s, 'cmd', 'puppet.cargo', 'spawnmembers', 'all'); line = until(lambda: re.search(r'^SPAWNMEMBERS (\{.*\})$', log(s)[k:], re.M), 8, .3); return json.loads(line.group(1))['members'] if line else []


def camps(s):
    """How alarmed each camp is in this game (3 and more: alarmed), the nearest to the smoke's place first."""
    out = subprocess.run([*kitenv.WINPY, smokelib.win(Path(kitenv.TOOLS) / 'actors.py'), str(run_pid(s))], capture_output=True, text=True, errors='replace', timeout=90).stdout
    return [p for _, p in sorted((math.hypot(float(x) - X, float(y) - Y), int(p)) for x, y, p in re.findall(r'^MuleCP .* at (-?[\d.]+),(-?[\d.]+),.* phase (\d+)', out, re.M))]


def stages():
    had = sum(runtime.reader(0, 'groupstate.py', 'carry').values()); report['carries'] = had; JOBS['stages']['triggers'][-1]['when'] = dict(cases_below=had + 1); write_jobs()   # one more than he has: he never had so many, until he takes one of the job's
    m = begin('stages', 'coop'); told = lambda s, what: len(re.findall(r'^JOB ' + re.escape(what), log(s)[m[s]:], re.M)); both_told = lambda what, n=1: all(told(s, what) == n for s in (0, 1))
    time.sleep(3); check('nothing_lost_yet', not told(0, 'A case is gone.') and not told(1, 'A case is gone.'))
    goto(0, 40, 0); check('first_told_to_both', bool(until(lambda: both_told('One is here.'), 20))); time.sleep(3); check('each_only_him', [told(s, 'You are here.') for s in (0, 1)] == [1, 0]); check('not_all_yet', both_told('All are here.', 0))
    goto(1, 42, 2); check('all_told_to_both', bool(until(lambda: both_told('All are here.'), 20))); time.sleep(3); check('each_once', both_told('You are here.')); check('first_once', both_told('One is here.')); live.pictures('all-there')
    goto(1, 4, 4); live.require('case_on_his_back', fetch('o1', m), essential=False); report['camps_before'] = [camps(s) for s in (0, 1)]
    k = len(log(0)); ds(0, 'cmd', 'puppet.cargo', 'list', '0'); rows = until(lambda: re.search(r'^CARGO list \d+ records[^\n]*', log(0)[k:], re.M), 15, .5)
    mine = [int(i) for i, state, item in re.findall(r'i=(\d+) slot=\w+ h=0x\w+ s=0x(\w+) item=0x(\w+)', rows.group(0) if rows else '') if int(item, 16) == 0x0782598d and int(state, 16) >> 8 & 0xff != 1]; report['on_his_back'] = mine
    for i in mine[-1:]: ds(0, 'cmd', 'puppet.cargo', 'delete', str(i))
    check('a_lost_case_is_told', bool(until(lambda: told(0, 'A case is gone.') == 1, 15))); check('only_to_him', told(1, 'A case is gone.') == 0)
    goto(0, 0, -40); check('second_stage_in_both', bool(until(lambda: both_told('Now the second one.'), 25))); time.sleep(6); report['camps_after'] = [camps(s) for s in (0, 1)]; live.pictures('second-stage')
    check('camps_alarmed', all(c and max(c) < 3 for c in report['camps_before']) and all(c and min(c[:4]) >= 3 and sum(p >= 3 for p in c) >= len(c) - 1 for c in report['camps_after']))   # (one far away the game leaves calm)
    check('not_done_yet', all(not re.search(r'^JOB state running -> finished', log(s)[m[s]:], re.M) for s in (0, 1))); goto(1, -40, 0); check('done_after_the_second', bool(both(r'^JOB state running -> finished', 40, m)))


SMALL = 0x0782598d                                    # the small crate of resins


def mine(s):
    """The records of small crates on this copy's own back."""
    k = len(log(s)); ds(s, 'cmd', 'puppet.cargo', 'list', '0'); rows = until(lambda: re.search(r'^CARGO list \d+ records[^\n]*', log(s)[k:], re.M), 15, .5)
    return [int(i) for i, state, item in re.findall(r'i=(\d+) slot=\w+ h=0x\w+ s=0x(\w+) item=0x(\w+)', rows.group(0) if rows else '') if int(item, 16) == SMALL and int(state, 16) >> 8 & 0xff != 1]


def give():
    carried = lambda s: {int(h): n for h, n in (runtime.reader(s, 'groupstate.py', 'carry') or {}).items()}.get(SMALL, 0); had = [carried(s) for s in (0, 1)]; report['give_had'] = had
    loaded = lambda s: until(lambda: re.search(r'^JOBGIVEN (\d) of 3 on his back', log(s)[m[s]:], re.M), 40)
    made = lambda s: len(re.findall(r'^JOBGEAR \+\d is there', log(s)[m[s]:], re.M)); ended = lambda s: re.search(r'^JOB state running -> finished', log(s)[m[s]:], re.M)
    m = begin('give', 'coop'); live.require('both_are_given_theirs', all([loaded(s) for s in (0, 1)])); report['give_on_back'] = [loaded(s).group(1) for s in (0, 1)]; time.sleep(3); live.pictures('given')
    report['give_carried'] = [carried(s) for s in (0, 1)]; check('on_both_backs', all(carried(s) == had[s] + 3 for s in (0, 1))); check('only_ones_own', made(0) == made(1) == 3)
    # One of the second's is destroyed: another lies where they began, and theirs are not all there without it.
    k = len(log(1)); gone = mine(1)[-1:]; ds(1, 'cmd', 'puppet.cargo', 'delete', str(gone[0])) if gone else None
    check('another_one_lies_there', bool(gone) and bool(until(lambda: re.search(r'^JOBGEAR \+\d is used up or gone', log(1)[k:], re.M) and re.search(r'^JOBGEAR \+\d is there', log(1)[k:], re.M), 25))); check('the_others_stay', carried(1) == had[1] + 2)
    goto(0, -45, 0); time.sleep(10); check('waits_for_the_other', not ended(0) and not ended(1)); live.pictures('waits'); goto(1, -45, 3); time.sleep(8); check('two_are_not_enough', not ended(0) and not ended(1))
    ds(1, 'cmd', 'puppet.job', 'abandon'); check('done_for_who_brought_theirs', bool(until(lambda: ended(0), 30)))   # (whoever leaves is waited for no longer)
    check('taken_away', bool(until(lambda: all(carried(s) == had[s] for s in (0, 1)), 40, 2))); live.pictures('given-over'); time.sleep(6)
    m = begin('give', 'race'); live.require('given_in_the_race', all([loaded(s) for s in (0, 1)])); time.sleep(3)
    goto(1, -45, 0); check('first_there', bool(until(lambda: ended(1), 30))); time.sleep(3); check('the_other_is_not', not ended(0)); goto(0, -45, 3); check('second_there', bool(until(lambda: ended(0), 30)))
    report['give_ends'] = [re.findall(r'^JOB (?:result|finished|Smoke load|place).*$', log(s)[m[s]:], re.M)[-3:] for s in (0, 1)]; check('gone_after_the_race', bool(until(lambda: all(carried(s) == had[s] for s in (0, 1)), 40, 2)))


JOBS['care'] = job('Smoke care', format=8, modes=['coop'], objects=[dict(id='o1', asset='resins', at=at(12, 0)), dict(id='o2', asset='metals', at=at(18, 6))], finish=dict(at=at(-45, 0), radius=10),
                   stages=[dict(id='s1', objectives=[dict(deliver=dict(cases=1, to='finish', condition=90))])])


def care():
    """Handle with care (docs/reference/features/jobs.md#handle-with-care): a crate that fell too often does not count, in either game; one that is whole does."""
    left = lambda s: [float(v) for v in re.findall(r'^JOBCARGO crate 1: ([\d.]+) percent', log(s)[m[s]:], re.M)][-1:]
    m = begin('care', 'coop'); live.require('care_crate_taken', fetch('o1', m)); falls = 0; mine_ = lambda: (re.findall(r'^JOBCARGO \d of \d there, (\d) carried', log(0)[m[0]:], re.M) or ['0'])[-1] != '0'
    for falls in range(1, 13):   # let go in the air: the container goes first, then what is in it
        if not mine_(): live.require('care_crate_back', fetch('o1', m), essential=False)
        ds(0, 'cmd', 'puppet.ride', 'place', f'{X:g}', f'{Y:g}', f'{Z + 6 + min(falls, 6):g}', '0'); time.sleep(7)
        if left(0) and left(0)[0] < 85: break
    report['care_falls'] = [falls, left(0)]; check('a_fall_harms_it', bool(left(0)) and left(0)[0] < 90); live.pictures('care-damaged')
    check('he_is_told', bool(until(lambda: re.search(r'^JOB (?:caption |warning: )?This crate is too damaged to count', log(0)[m[0]:], re.M), 10)))
    check('the_other_game_knows', bool(until(lambda: left(1) and abs(left(1)[0] - left(0)[0]) < 6, 25, 1))); report['care_left'] = [left(0), left(1)]
    goto(0, -45, 0); time.sleep(12); check('it_does_not_count', not any(re.search(r'^JOB state running -> finished', log(s)[m[s]:], re.M) for s in (0, 1))); live.pictures('care-not-enough')
    live.require('care_second_crate', fetch('o2', m, 1)); goto(1, -45, 3); check('a_whole_one_does', bool(both(r'^JOB state running -> finished', 40, m))); live.pictures('care-over')
    report['care'] = [re.findall(r'^(?:JOB (?:result|warning|They|This|brought)|JOBCARGO crate).*$', log(s)[m[s]:], re.M)[-14:] for s in (0, 1)]


# A save written while a job's crates are on his back and its generator stands there; loaded with the job, and without it.
JOBS['saves'] = json.loads(json.dumps(JOBS['give'])); JOBS['saves'].update(name='Smoke parcel', objects=[dict(id='g1', asset='generator', at=at(6, 14), yaw=0)])


def saves():
    small = lambda: ({int(h): n for h, n in (runtime.reader(1, 'groupstate.py', 'carry') or {}).items()}).get(SMALL, 0)
    all_of_it = lambda: sum((runtime.reader(1, 'groupstate.py', 'carry') or {}).values())
    stands = lambda: sum(math.hypot(p[1] - X - 6, p[2] - Y - 14) < 6 for p in (runtime.reader(1, 'structure_places.py') or {}).get('places', []))
    def settle(k):   # the game has written it: nothing asked for, and a newer save than before
        old = lambda: re.search(r'^STORY test: asking for a checkpoint; before: .*? newest=(.*)$', log(1)[k:], re.M); new = lambda: re.findall(r'^STORY watch: .*?requests=0 pending_type=255 .*?newest=(autosave(\d+) .*)$', log(1)[k:], re.M)[-1:]
        return until(lambda: old() and new() and new()[0][0] != old().group(1) and (new()[0][1],), 60, 2)   # (before the first save of all there is none)
    def load(slot):
        k = len(log(1)); ds(1, 'cmd', 'puppet.story', 'load', str(400 + slot)); asked = until(lambda: re.search(r'^STORY test: load (?:result|not asked).*$', log(1)[k:], re.M), 20); report.setdefault('saves_load', []).append(asked and asked.group(0)[:120])
        time.sleep(12); live.require('back_in_the_world', bool(until(lambda: re.findall(r'^STORY watch: porter=(\d) event=(\d)', log(1)[k:], re.M)[-1:] == [('1', '0')], 150, 3))); time.sleep(10); return k
    had, total, stood = small(), all_of_it(), stands(); m = begin('saves', 'coop'); live.require('given_theirs', bool(until(lambda: re.search(r'^JOBGIVEN 3 of 3 on his back', log(1)[m[1]:], re.M), 40)))
    report['generator'] = until(lambda: stands() == stood + 1 and stands(), 40, 2); check('the_generator_stands', bool(report['generator'])); check('three_more', small() == had + 3)
    k = len(log(1)); ds(1, 'cmd', 'puppet.story', 'save', '1'); left = until(lambda: re.search(r'^JOBSAVES a save was written without (\d+) of', log(1)[k:], re.M), 60); check('left_out_of_the_save', bool(left) and left.group(1) == '3')
    slot = settle(k); live.require('saved', bool(slot)); slot = int(slot[0]); check('still_on_his_back', small() == had + 3)
    # The job goes on: what the save does not have comes again.
    k = load(slot); check('they_come_again', bool(until(lambda: re.search(r"^JOBCARGO \d+ of the job's are not in the save", log(1)[k:], re.M) and small() == had + 3, 60, 3))); live.pictures('saves-again'); report['saves_carried'] = [had, small()]
    # Without the job the save has nothing of it, and all that is his.
    ds(1, 'cmd', 'puppet.job', 'abandon'); ds(1, 'cmd', 'puppet.job', 'unload'); check('taken_back', bool(until(lambda: small() == had, 40, 2))); load(slot)
    report['saves_after'] = [had, small(), total, all_of_it(), stood, stands()]; check('no_crate_of_it_in_the_save', small() == had); check('his_own_are_all_there', all_of_it() == total); check('no_generator_in_the_save', stands() == stood); live.pictures('saves-after')
    ds(0, 'cmd', 'puppet.job', 'abandon')


def routes():
    m = begin('routes', 'coop'); live.require('both_walk', bool(until(lambda: len(enemies(0)) == 2, 45, 2))); live.pictures('walkers'); t0 = time.time(); seen = []
    away = lambda r, p: math.hypot(r['position'][0] - X - p[0], r['position'][1] - Y - p[1])
    while time.time() - t0 < 120: rows = [r for r in enemies(0) if r.get('position')]; seen.append((round(time.time() - t0, 1), rows)) if len(rows) == 2 else None; time.sleep(1.5)
    first = {min(((away(r, way[0]), r['group']) for r in seen[0][1]))[1]: way for way in (ONCE, TURN)}; report['routes_of'] = {str(g): ('once', 'pingpong')[w is TURN] for g, w in first.items()}
    track = lambda way: [(t, r) for t, rows in seen for r in rows if first.get(r['group']) is way]; one, two = track(ONCE), track(TURN); say = lambda tr: [(t, round(r['position'][0] - X), round(r['position'][1] - Y), r.get('patrol'), r.get('visited')) for t, r in tr[::4]]
    report['once'], report['pingpong'] = say(one), say(two)
    check('once_ends_there', len(one) > 20 and all(away(r, ONCE[-1]) <= 6 for t, r in one if t > one[-1][0] - 25))
    near = lambda p, since=0: next((t for t, r in two if t >= since and away(r, p) <= 6), None); end = near(TURN[2]); corner = end and near(TURN[1], end); report['turned'] = [end, corner, corner and near(TURN[0], corner)]
    check('comes_the_same_way_back', bool(corner) and min(away(r, (85, -5)) for t, r in two) > 6)
    check('minds_nobody_so_far_off', all(r.get('patrol') != 'engaged' for _, rows in seen for r in rows) and min(r['porter_m'] for _, rows in seen for r in rows) > 20)
    other = {r['group']: r for r in enemies(1)}; report['apart'] = [round(min(math.dist(r['position'], o['position']) for o in other.values()), 1) if other else None for r in enemies(0)]; check('there_in_both', len(other) == 2 and max(report['apart']) < 6)
    goto(0, 50, 10, 4); check('turns_on_who_comes_near', bool(until(lambda: any(r.get('patrol') == 'engaged' for r in enemies(0)), 30, 1))); live.pictures('engaged'); goto(0, -60, 0)
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')


def limits():
    until(lambda: all('JOBS server policy' in log(s) for s in (0, 1)), 40, 2)
    def asked(rx, *line, seconds=20): k = len(log(0)); ds(0, 'cmd', 'puppet.job', *line); return until(lambda: re.search(rx, log(0)[k:], re.M), seconds)
    check('no_boss_job_taken', bool(asked(r"^JOB server publish: 403 job exceeds this server's job_actions tier", 'publish', 'boss')))
    pub = asked(r'^JOB published (\S+)', 'publish', 'match'); live.require('match_published', bool(pub)); ident = pub.group(1)
    check('one_a_minute', bool(asked(r'^JOB server publish: 429 one publish a minute', 'publish', 'best')))
    check('no_boss_job_played', bool(asked(r'^JOB (?:not loaded: .*boss|unloaded: not on this server)', 'load', 'boss', 'coop')))
    ds(1, 'cmd', 'puppet.job', 'find', 'press'); listed = until(lambda: 'Smoke match' in state(1) and state(1), 60, 4); report['listed'] = listed; check('the_other_finds_it', bool(listed)); live.pictures('limits-listed')
    report['removed'] = live.http('POST', '/coop/job-remove', {'player': ACCOUNTS[0], 'id': ident}, TOKENS[0], 'X-Coop-Job-Token')
    gone = until(lambda: 'Smoke match' not in state(1) and state(1), 90, 5); report['after'] = gone; check('gone_from_his_list', bool(gone)); live.pictures('limits-gone'); ds(1, 'cmd', 'puppet.job', 'find', 'press')
    def fetched(s): k = len(log(s)); ds(s, 'cmd', 'puppet.job', 'fetch', ident, 'race'); return until(lambda: re.search(r'^JOB (?:server fetch\S*: .*|fetched .*|not fetched.*)$', log(s)[k:], re.M), 20)
    report['fetch_after'] = [r and r.group(0) for r in map(fetched, (1, 0))]; check('nor_to_be_fetched', '404 job is hidden' in (report['fetch_after'][0] or '')); check('its_author_still_has_it', 'fetched' in (report['fetch_after'][1] or ''))


def rival():
    m = begin('rival', 'race'); ready = lambda s: len(re.findall(r'^SPAWNREG group \d+ mule ready in', log(s)[m[s]:], re.M)); told = lambda s: bool(re.search(r'sent you trouble', log(s)[m[s]:]))
    goto(0, 40, 0); live.require('comes_to_the_other', bool(until(lambda: ready(1) == 1, 40))); time.sleep(6)
    check('not_to_him', ready(0) == 0 and not told(0)); check('other_is_told', told(1)); live.pictures('sent')
    goto(1, 42, 2); check('and_back', bool(until(lambda: ready(0) == 1, 40))); time.sleep(4); check('once_each', ready(0) == 1 and ready(1) == 1 and told(0)); live.pictures('both')
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')


def chain():
    m = begin('chain', 'coop'); calls = lambda s: re.findall(r'^JOB action spawn .*spawn mule (\d) .* tag (\d+)', log(s)[m[s]:], re.M); ready = lambda s: len(re.findall(r'^SPAWNREG group \d+ mule ready in', log(s)[m[s]:], re.M))
    live.require('first_in_both', bool(until(lambda: all(ready(s) == 1 for s in (0, 1)), 60))); time.sleep(4); live.pictures('first')
    ds(0, 'cmd', 'puppet.cargo', 'killgroup', 'tag', calls(0)[0][1])
    live.require('beaten_in_both', both(r'^JOB They are beaten', 45, m)); time.sleep(8)
    check('beaten_alone_calls_nobody', all(len(calls(s)) == 1 for s in (0, 1)))
    goto(1, 0, 65)   # the other one, who did not beat them
    t0 = until(lambda: all(len(calls(s)) == 2 for s in (0, 1)) and time.time(), 30); live.require('second_called_in_both', bool(t0)); early = [ready(s) for s in (0, 1)]
    done = until(lambda: all(ready(s) == 2 for s in (0, 1)) and time.time(), 30); report['chain_wait_s'] = round(done - t0, 1) if done else None; report['chain_early'] = early
    check('second_comes_later_in_both', bool(done) and early == [1, 1] and 6 <= done - t0 <= 14); time.sleep(12); live.pictures('second')
    check('once_in_each', all(len(calls(s)) == 2 and ready(s) == 2 for s in (0, 1))); report['chain_calls'] = [calls(s) for s in (0, 1)]
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')


def publish():
    """As a player on the main server: a match built from the air, P, its name, published; the other one finds it, the link is copied, and it is saved."""
    until(lambda: all('JOBS server policy' in log(s) for s in (0, 1)), 40, 2); goto(0, 0, 0); time.sleep(8); m = [len(log(s)) for s in (0, 1)]
    said = lambda rx, seconds, s=0: bool(until(lambda: re.search(rx, log(s)[m[s]:], re.M), seconds))
    ds(0, 'cmd', 'puppet.job', 'edit', 'new'); time.sleep(1)
    zones(said)
    ds(0, 'pad', 'key P 120', 'wait 800'); time.sleep(3); live.pictures('publish-shelf')
    ds(0, 'pad', 'press A 150', 'wait 800'); live.require('its_name_is_asked', said(r'^STRANDBOX writing: Name of the job', 10)); live.pictures('publish-name')
    os.environ['DS_REAL_KEYS'] = '1'
    try: report['typed'] = str(ds(0, 'keys', 'focus', *(f'tap:{ord(c):x}:60' for c in 'RIDGE'), 'wait:400', 'tap:ENTER:60'))[-120:]
    finally: os.environ.pop('DS_REAL_KEYS', None)
    check('published', said(r'^JOB published \S+ v1 .*\(Strandbox\)', 20)); time.sleep(1); live.pictures('published')
    check('saved_too', any((Path(mods[0]).parent / 'jobs').glob('draft-ridge*.dsjob.json')))
    right, down = ('press RIGHT 120', 'wait 200'), ('press DOWN 120', 'wait 200')   # Publish, Try it with others, Build it together, Let it stay here | Save, Copy as text, New job, Open copied text
    ds(0, 'pad', 'key P 120', 'wait 800', *down, *right, 'press A 150', 'wait 1500'); check('copied_as_text', said(r'^STRANDBOX copied DSJ1-', 10))
    ds(0, 'pad', 'key P 120', 'wait 800', *down, *right * 3, 'press A 150', 'wait 1500'); check('opened_from_the_text', said(r'^STRANDBOX opened ridge from the clipboard', 10)); live.pictures('publish-pasted')
    ds(0, 'pad', 'key ENTER 150', 'wait 1000'); check('played_as_a_race', said(r'^JOB loaded .* as race$', 60)); report['played'] = re.findall(r'^(?:JOB|STRANDBOX) .*$', log(0)[m[0]:], re.M)[-14:]; time.sleep(4); live.pictures('publish-played')
    ds(0, 'pad', 'key F6 150', 'wait 4000')
    ds(1, 'cmd', 'puppet.job', 'find', 'press'); check('the_other_finds_it', bool(until(lambda: 'ridge' in state(1).lower(), 60, 5))); report['found'] = state(1); check('its_finder_is_open', not report['found'].startswith('closed')); live.pictures('publish-found'); time.sleep(3); live.pictures('publish-plan'); check('its_plan_is_asked', said(r'^FINDER plan of [0-9a-z]{12}: [2-9]', 10, 1))
    ds(0, 'pad', 'key F6 150', 'wait 3000')


def places(doc):
    """Every place of a job document, as the lists that hold it (x, height, y)."""
    out = [doc['start']['at']] + [o['at'] for k in ('checkpoints', 'objects') for o in doc.get(k) or []] + [a['circle']['at'] for a in doc.get('areas') or [] if a.get('circle')]
    return out + ([doc['finish']['at']] if doc.get('finish') else [])


def starters():
    """The jobs a server begins with (STARTERS: their folder): every place is put on the ground of the real map (written back to
    STARTERS/ground), then each is loaded, started and looked at for half a minute: nothing in it may be refused."""
    folder = Path(os.environ['STARTERS']); done = folder / 'ground'; done.mkdir(exist_ok=True); report['starters'] = {}
    for file in sorted(folder.glob('*.dsjob.json')):
        name = file.name.split('.')[0]; doc = json.loads(file.read_text()); at0 = doc['start']['at']
        for s in ALL: ds(s, 'cmd', 'puppet.ride', 'goto', f'{at0[0] + 3 * s:g}', f'{at0[2] + 3 * s:g}', f'{at0[1] + 16:g}')
        time.sleep(10); moved = 0.0; missing = 0
        for p in places(doc):
            mark = len(log(0)); ds(0, 'cmd', 'puppet.cargo', 'groundz', f'{p[0]:g}', f'{p[2]:g}', f'{p[1]:g}')
            got = until(lambda: re.search(r'^GROUNDZ \S+ \S+ (-?[\d.]+) ', log(0)[mark:], re.M), 8)
            if not got: missing += 1; continue
            z = round(float(got.group(1)), 2); moved = max(moved, abs(z - p[1])); p[1] = z
        steep = [round((p[1] - at0[1]) / max(1.0, ((p[0] - at0[0]) ** 2 + (p[2] - at0[2]) ** 2) ** .5), 2) for p in places(doc)[1:]]
        text = json.dumps(doc)
        (done / file.name).write_text(text)
        for m in mods: (Path(m).parent / 'jobs' / (name + '.dsjob.json')).write_text(text)
        marks = [len(log(s)) for s in ALL]
        for s in ALL: ds(s, 'cmd', 'puppet.job', 'load', name, doc['modes'][0])
        ready = both(r'^JOB state loaded -> ready', 30, marks); time.sleep(3)
        if ready: ds(0, 'cmd', 'puppet.job', 'go')
        running = ready and both(r'^JOB state held -> running', 30, marks); time.sleep(30); live.pictures('starter-' + name)
        lines = [[l for l in log(s)[marks[s]:].splitlines() if re.match(r'(JOB|STAGE|SPAWN|VEHICLE)', l) and ' sample:' not in l] for s in ALL]
        refused = [l for part in lines for l in part if re.search(r'refused|could not|unavailable|no ground', l)]
        report['starters'][name] = dict(ready=bool(ready), running=bool(running), moved=round(moved, 1), missing=missing, steep=max([abs(x) for x in steep], default=0), refused=refused[:12], lines=[x[-25:] for x in lines])
        check('starter_' + name, bool(running) and not refused and not missing and report['starters'][name]['steep'] < 0.25)
        for s in ALL: ds(s, 'cmd', 'puppet.job', 'abandon')
        time.sleep(2)
        for s in ALL: ds(s, 'cmd', 'puppet.job', 'unload')
        time.sleep(3)


def look_at(s, x, y, name, back=75, up=16):
    """A picture of that place from a free camera in one game, from the south-east; the other game's own view beside it."""
    ds(s, 'cmd', 'puppet.flycam', 'on'); time.sleep(1); ds(s, 'cmd', 'puppet.flycam', 'goto', f'{x + back * .6:.1f}', f'{y - back * .8:.1f}', f'{Z + up:.1f}', '323', '2'); time.sleep(2)
    live.pictures(name); ds(s, 'cmd', 'puppet.flycam', 'off'); time.sleep(3)


def get_off(s):
    """He gets off what he drives, if he does: brakes and presses the key, a few times over."""
    riding = lambda: (re.findall(r'^RIDE local kind=(\d)', log(s), re.M) or ['0'])[-1] != '0'
    for brake in (0, 900, 0, 900, 0):
        if not riding(): break
        live.pad_done(s, (f'key S {brake}', 'key F 300', 'wait 4000') if brake else ('key F 300', 'wait 4000'))
    return not riding()


def machine(m, said, place):
    """One drives the job's truck with jets; the other game is told of it."""
    check('truck_in_both', bool(both(r'^JOBVEHICLE o1 stands there', 30, m)))
    place(1, X + 34, Y - 25, 270)
    for dx, h in ((2.4, 180), (-2.4, 0)):
        place(0, X + 14 + dx, Y - .8, h); time.sleep(2); live.pad_done(0, ('key F 300', 'wait 9000'))
        if said(0, r'^RIDE local kind=2', 1): break
    check('s0_drives', bool(said(0, r'^RIDE local kind=2', 1))); live.pictures('wild-in')
    check('s1_told_of_the_machine', bool(said(1, r"^WILD another player's machine: jets wings, 5 wagons", 10)))
    ds(0, 'pad', 'key W 900', 'key W+SHIFT 250', 'key S 3000', 'wait 100'); time.sleep(1.05); live.pictures('wild-jets'); time.sleep(6)   # (the canyon is 80 m that way; over 65 km/h the wings go out, S no longer brakes but climbs, and he is gone)
    check('s0_gets_off', get_off(0))
    # With DSKIT_PLAYER=1 vehicles that are left are shared through the server. The job's own are not among them: they stay in both games, and nobody is offered this one.
    lines = [re.findall(r'^PARKED (?!the server|reads).*$', log(s)[m[s]:], re.M) for s in (0, 1)]; report['parked'] = [x[-6:] for x in lines]
    check('truck_is_the_jobs_alone', not any('yjob-' in l or 'left their vehicle' in l for x in lines for l in x))


def trikes():
    """One rides a trike of the job and leaves it. The other game shows him on one and off it again, both keep their own two, and nobody is offered the one he left."""
    m = begin('trikes', 'race'); said = lambda s, rx, seconds, at0=0: until(lambda: re.search(rx, log(s)[max(m[s], at0):], re.M), seconds)
    check('two_in_both', bool(both(r'^JOBVEHICLE o1 stands there', 30, m)) and bool(both(r'^JOBVEHICLE o2 stands there', 30, m))); exact(1, 20, -14, 330)
    def gets_on(y=0):
        for dx, h in ((1.1, 270), (-1.1, 90)):
            k = len(log(0)); exact(0, 12 + dx, y, h, .5); time.sleep(2); live.pad_done(0, ('key F 300', 'wait 7000'))
            if said(0, r'^RIDE local kind=1', 1, k): return True
        return False
    gets_on(); check('s0_rides', bool(said(0, r'^RIDE local kind=1', 1))); live.pictures('trikes-on'); ds(0, 'pad', 'key W 1500', 'wait 300', 'key S 900', 'wait 100'); time.sleep(1); live.pictures('trikes-rides'); time.sleep(4)
    check('s1_sees_him_ride', bool(said(1, r'^VEHICLES player \d+ rides', 5)))
    # The builder's key in the middle of a job with others: that job, to leave it or to go on, not the view from the air.
    k = len(log(0)); live.pad_done(0, ('key F6 250', 'wait 1500')); ds(0, 'cmd', 'puppet.job', 'find', 'state'); time.sleep(1.5); live.pictures('trikes-f6'); x = log(0)[k:]
    check('f6_shows_the_job', 'STRANDBOX not from the air' in x and 'FINDER state open' in x and 'STRANDBOX flying' not in x); ds(0, 'cmd', 'puppet.job', 'find', 'key', 'back'); time.sleep(1)
    live.pad_done(0, ('key F 300', 'wait 9000')); live.pictures('trikes-left')
    kept = [re.findall(r'^(?:JOBVEHICLE|PARKED (?!the server|reads)|VEHICLES|VEHICLE-DRIVE (?:attached|removed|gave|let)).*$', log(s)[m[s]:], re.M) for s in (0, 1)]; report['trikes'] = [x[-14:] for x in kept]
    check('they_stay_the_jobs', not any('yjob-' in l and l.startswith('PARKED') or 'left their vehicle' in l or 'taken away' in l for x in kept for l in x) and all(sum('asked for as' in l for l in x) == 2 for x in kept))
    # Alone in it and on a trike: the view opens by itself once he is off, and until then a line says so; no older menu, which would take the key he gets off with.
    ds(1, 'cmd', 'puppet.job', 'abandon'); time.sleep(5); again = gets_on(6); check('on_the_other_one', again)
    if again:
        k = len(log(0)); live.pad_done(0, ('key F6 250', 'wait 2500')); live.pictures('trikes-waits'); x = log(0)[k:]
        check('waits_until_he_is_off', 'STRANDBOX the view opens once he is off the vehicle' in x and 'STRANDBOX flying' not in x and 'cannot leave Sam' not in x)
        menu = seen(0).get('strandbox', {}); report['trikes_menu'] = menu; check('no_older_menu', menu.get('active') is True and menu.get('shown') is False)
        live.pad_done(0, ('key F 300', 'wait 6000')); check('flies_once_he_is_off', bool(said(0, r'^STRANDBOX flying', 5, k))); live.pictures('trikes-flies'); live.pad_done(0, ('key F6 150', 'wait 4000'))
    ds(0, 'cmd', 'puppet.job', 'abandon')
    check('gone_with_the_job', bool(both(r'^JOBVEHICLE o1 taken away', 15, m)) and bool(both(r'^JOBVEHICLE o2 taken away', 15, m)))


def wild():
    """One plays, the other watches: a machine and a monster of the job in both games (docs/design/wild.md)."""
    m = begin('wild', 'coop'); said = lambda s, rx, seconds, at0=0: until(lambda: re.search(rx, log(s)[max(m[s], at0):], re.M), seconds)
    place = lambda s, x, y, h, z=.6: ds(s, 'cmd', 'puppet.ride', 'place', f'{x:.2f}', f'{y:.2f}', f'{Z + z:.2f}', f'{h:g}')
    if os.environ.get('WILD_MONSTER', 'titan') == 'titan': machine(m, said, place)
    # The monster.
    led = lambda s: re.findall(r'^BEAST led at (\S+) (\S+) (\S+) yaw (\S+)', log(s)[m[s]:], re.M); near = lambda s: re.findall(r'^WILD beast list .*?catcher type \d+ .*? at (-?[\d.]+) (-?[\d.]+) ', log(s)[m[s]:], re.M)
    goto(0, 0, 14); goto(1, 26, 20); check('monster_in_both', bool(both(r'^SPAWNREG group \d+ \w+ ready', 60, m))); time.sleep(17); goto(0, 0, dict(quad=22, octopus=18, whale=24).get(os.environ.get('WILD_MONSTER'), 16)); time.sleep(4); j = 'key J 200'; ds(0, 'pad', j)   # (a whale pushes him off as it comes)
    live.require('s0_leads_it', bool(said(0, r'^BEAST led: ', 10)))
    ds(0, 'cmd', 'puppet.wild', 'beast', 'watch', '120000'); ds(1, 'pad', 'mouse -260 -80 500'); time.sleep(2); live.pictures('wild-on-it')   # (s1 looks at it)
    ds(0, 'pad', 'key W 4000', 'key W+D 3000', 'wait 100'); time.sleep(3); live.pictures('wild-walks'); time.sleep(7)
    for s in (0, 1): ds(s, 'cmd', 'puppet.wild', 'beast', 'list')
    time.sleep(2); a, b = near(0), near(1); report['monster_at'] = [a[-1:], b[-1:]]
    check('s1_has_it_there', bool(a and b) and math.dist([float(v) for v in a[-1]], [float(v) for v in b[-1]]) < 3)
    look_at(1, *(float(v) for v in b[-1]), 'wild-seen')
    x, y, z, yaw = (float(v) for v in led(0)[-1]); r = math.radians(yaw); kind = os.environ.get('WILD_MONSTER', 'titan'); far = dict(quad=6, whale=6, octopus=7).get(kind, 9)   # where its quick strike lands (beast.cpp)
    hit = (x + math.sin(r) * far, y + math.cos(r) * far)
    if kind == 'titan':   # it aims: a look down to the ground before it, and the other stands there
        ds(0, 'pad', 'look 0 -0.6 600'); time.sleep(2.5); aims = re.findall(r'^BEAST led at .* aim (\S+) (\S+) ', log(0)[m[0]:], re.M); check('s0_aims', bool(aims)); hit = tuple(float(v) for v in aims[-1]) if aims else hit
        d = math.dist(hit, (x, y)); k = min(1, 58 / max(d, 1)); hit = (x + (hit[0] - x) * k, y + (hit[1] - y) * k)   # no farther than it reaches
    place(1, *hit, yaw + 180, z - Z + .5); time.sleep(3); mark = len(log(1))
    ds(0, 'pad', 'click L'); check('its_strike_throws_s1', bool(said(1, r'^BEAST its strike throws him', 8, mark))); live.pictures('wild-strike'); time.sleep(6)
    x, y, z, yaw = (float(v) for v in led(0)[-1]); place(1, x + 9, y, 270, z - Z + .5); time.sleep(3); ds(1, 'pad', j); check('s1_rides_along', bool(said(1, r'^BEAST rides along: ', 10))); time.sleep(1)
    ds(0, 'pad', 'key W+SHIFT 4000'); time.sleep(1.6)
    for s in (0, 1): ds(s, 'cmd', 'puppet.wild', 'beast', 'list')
    time.sleep(.4); live.pictures('wild-two'); time.sleep(4)
    seats = lambda s: [(float(b), float(q)) for b, q in re.findall(r' \| rider \d+ body (-?[\d.]+) m from his seat, where he says he is (-?[\d.]+) m', log(s)[m[s]:])]; report['riders'] = [seats(0), seats(1)]
    check('each_on_its_back_for_the_other', all(q and 0 <= q[-1][0] < 1 for q in (seats(0), seats(1))))   # his body, by his seat on the copy here
    ds(0, 'pad', j); check('s1_has_it_now', bool(said(1, r'^BEAST led: ', 10))); time.sleep(2); live.pictures('wild-taken-over')
    ds(1, 'pad', j); time.sleep(4); report['wild'] = [re.findall(r'^(?:BEAST|WILD) (?!led at|sam|truck).*$', log(s)[m[s]:], re.M)[-40:] for s in (0, 1)]
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')


def boss():
    """One of them is the titan: it strikes the other, who brings it down; both games end the job, and who was the titan stands there unhurt."""
    m = begin('boss', 'coop', listed=True); said = lambda s, rx, seconds, at0=0: until(lambda: re.search(rx, log(s)[max(m[s], at0):], re.M), seconds); place = lambda s, x, y, z, h: ds(s, 'cmd', 'puppet.ride', 'place', *(f'{v:.2f}' for v in (x, y, z, h)))
    goto(0, 0, 14); goto(1, 26, 20); check('titan_in_both', bool(both(r'^SPAWNREG group \d+ \w+ ready', 60, m))); time.sleep(17); goto(0, 0, 16); time.sleep(4); ds(0, 'pad', 'key J 200'); live.require('s0_is_the_titan', bool(said(0, r'^BEAST led: ', 10)))
    ds(0, 'cmd', 'puppet.wild', 'beast', 'watch', '60000'); ds(0, 'pad', 'key W 3000', 'wait 100'); time.sleep(4); at_ = lambda: tuple(float(v) for v in re.findall(r'^BEAST led at (\S+) (\S+) (\S+) yaw (\S+)', log(0)[m[0]:], re.M)[-1]); x, y, z, yaw = at_()
    look_at(1, x, y, 'boss-seen'); ds(0, 'pad', 'look 0 -0.6 600'); time.sleep(2.5); aims = re.findall(r'^BEAST led at .* aim (\S+) (\S+) ', log(0)[m[0]:], re.M); hit = tuple(float(v) for v in aims[-1]) if aims else (x, y + 20)
    d = math.dist(hit, (x, y)); k = min(1, 58 / max(d, 1)); hit = (x + (hit[0] - x) * k, y + (hit[1] - y) * k); place(1, *hit, z + .5, yaw + 180); time.sleep(3); mark = len(log(1)); ds(1, 'cmd', 'puppet.wild', 'under')
    ds(0, 'pad', 'click L'); check('strike_throws_s1', bool(said(1, r'^BEAST its strike throws him', 8, mark))); time.sleep(5); ds(1, 'cmd', 'puppet.wild', 'under'); live.pictures('boss-struck')
    # What s1 does to it counts in both games, and once it is beaten in one it is in the other.
    tag = re.findall(r'^JOB (?:posted|action \S+ ->) .*?spawn titan .*? tag (\d+)', log(1)[m[1]:], re.M); ds(1, 'cmd', 'puppet.cargo', 'traplife', tag[-1] if tag else '1', '0', '64')
    lives = lambda s: re.findall(r'^TRAPSYNC traplife .*?-> (\d+)%', log(s)[m[s]:], re.M); check('its_life_is_one', bool(until(lambda: lives(0) and int(lives(0)[-1]) <= 65, 10))); time.sleep(1.5); live.pictures('boss-hurt')
    ds(1, 'cmd', 'puppet.cargo', 'killgroup', 'trap', 't1')
    report['boss'] = dict(hits=re.findall(r'^(?:BOSSSTATE|BOSSHIT|TRAPSYNC|KILLGROUP).*$', log(1)[m[1]:], re.M)[-8:], s0=lives(0), lines=[re.findall(r'^(?:BEAST (?!led at|at )|JOB (?:state|result|warning)|WILD (?!sam)).*$', log(s)[m[s]:], re.M)[-24:] for s in (0, 1)])
    check('brought_down', bool(both(r'^JOB state running -> finished', 20, m))); counts('boss_counts', m); check('titan_let_him_go', bool(said(0, r'^BEAST (?:it is gone|let go)', 10))); time.sleep(4); live.pictures('boss-over')
    check('s0_lives', not (runtime.reader(0, 'groupstate.py', 'vitals') or {}).get('dead'))
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')


def arms():
    """Arms lie there for everyone: each game has its own and says nothing of them to the others; one taken comes back, and all of it goes with the job."""
    m = begin('arms', 'coop'); there = lambda s: re.findall(r'^JOBGEAR (\S+) is there', log(s)[m[s]:], re.M)
    def census(s):
        mark = len(log(s)); ds(s, 'cmd', 'puppet.cargo', 'wcargo', 'census', 'used', 'near', '20'); until(lambda: re.search(r'^WCARGO row=end', log(s)[mark:], re.M), 8)
        return [(h, loc) for loc, h in re.findall(r'^WCARGO row=rec .*? loc=(\d) .*? hash=(0x[0-9a-f]+) ', log(s)[mark:], re.M) if int(h, 16) in (0x22de3832, 0x36da0d49)]
    check('each_has_their_own', bool(until(lambda: all(len(there(s)) >= 5 for s in (0, 1)), 40))); time.sleep(10); live.pictures('arms-there')   # (a case the ledger wants to share is shared after a second)
    a, b = census(0), census(1); report['arms'] = [a, b]; check('no_more_than_their_own', len(a) == 5 and len(b) == 5)
    for h in (0, 90, 180, 270):   # what he takes is what he faces
        ds(0, 'cmd', 'puppet.ride', 'place', f'{X + 4.9:.2f}', f'{Y - .8:.2f}', f'{Z + .3:.2f}', str(h)); time.sleep(3); ds(0, 'pad', 'key E 250'); time.sleep(2.5)
        if any(loc == '2' for _, loc in census(0)): break
    check('s0_takes_one', any(loc == '2' for _, loc in census(0))); check('another_comes', bool(until(lambda: len(there(0)) >= 6, 30))); check('s1_has_all_of_its_own', sum(loc == '1' for _, loc in census(1)) == 5)
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')
    time.sleep(6); left = [census(0), census(1)]; report['arms_left'] = left; check('all_of_it_goes', left == [[], []])


def night():
    """Dark for both, dawn for whoever gets there, and day again: each game has the light of its own player."""
    m = begin('night', 'coop'); check('night_for_both', bool(both(r'^LIGHT .*the job: night', 12, m))); check('its_lamps_shine', bool(both(r'^LAMP 5 shining', 20, [0, 0]))); time.sleep(3); live.pictures('night-both')
    stand(1, 0, 60); check('dawn_for_who_came', bool(until(lambda: re.search(r'^LIGHT .*the job: dawn', log(1)[m[1]:], re.M), 20)) and not re.search(r'^LIGHT .*the job: dawn', log(0)[m[0]:], re.M)); time.sleep(4); live.pictures('night-dawn')
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')
    check('day_again', bool(both(r'^LIGHT stops 0 day 1 .*the run is over', 15, m)) and bool(both(r'^LAMP 0 shining', 15, m))); time.sleep(5); live.pictures('night-over')
    report['night'] = [re.findall(r'^(?:LIGHT|LAMP).*$', log(s)[m[s]:], re.M)[-10:] for s in (0, 1)]


def moves():
    """Scenery that moves (docs/design/moving.md): both games have it at the same place in the same moment; who stands on it goes with it, for himself and in the other's eyes; an area tells a lift to go, for
    both; who is in the way of a beam is thrown."""
    m = begin('moves', 'coop'); env = lambda s, *w: ds(s, 'cmd', 'puppet.environment', *map(str, w)); said = lambda s, rx, seconds: until(lambda: re.search(rx, log(s)[m[s]:], re.M), seconds)
    check('stands_in_both', bool(both(r'^SCENERY b1 stands', 40, m))); stand = lambda s, dx, dy, up, h=0: ds(s, 'cmd', 'puppet.ride', 'place', f'{X + dx:.2f}', f'{Y + dy:.2f}', f'{Z + up:.2f}', str(h))
    stand(0, 22, 4, 6.5); stand(1, 36, 12, 1.5, 270); check('s0_on_it', bool(said(0, r'^MOVES he stands on p1', 20))); time.sleep(4)
    for s in (0, 1): env(s, 'scenery', 'watch', 9000)
    time.sleep(.5); look_at(1, X + 22, Y + 12, 'moves-seen', 26, 5); time.sleep(9)
    way = {s: [tuple(float(v) for v in q) for q in re.findall(r'^MOVES at N run \S+ sam N N N .*? p1 N N N'.replace('N', r'(-?\d[\d.]*)'), log(s)[m[s]:], re.M)] for s in (0, 1)}
    apart = [abs(a[5] - min(way[1], key=lambda b: abs(b[0] - a[0]))[5]) for a in way[0] if min(abs(b[0] - a[0]) for b in way[1]) < .02] if way[1] else []
    ride = [a[2] - a[5] for a in way[0]]; went = max(a[5] for a in way[0]) - min(a[5] for a in way[0]) if way[0] else 0
    report['moves'] = dict(went=round(went, 2), apart=[round(max(apart), 3), len(apart)] if apart else None, slipped=round(max(ride) - min(ride), 3) if ride else None)
    check('it_goes', went > 14); check('at_the_same_place', len(apart) > 3 and max(apart) < .5); check('he_goes_with_it', bool(ride) and max(ride) - min(ride) < .3)
    # He jumps while it goes, and comes down on it again.
    mark = len(log(0)); env(0, 'scenery', 'watch', 3500); time.sleep(.4); ds(0, 'pad', 'key SPACE 120', 'wait 60'); time.sleep(3.6)
    over = [(float(a[0]) - float(a[2]), a[1]) for a in re.findall(r'^MOVES at \S+ run \S+ sam \S+ \S+ (\S+) on \S+ ground (\d) .*? p1 -?[\d.]+ -?[\d.]+ (-?[\d.]+)', log(0)[mark:], re.M)]
    report['jump'] = [round(v, 2) for v, g in over]; check('he_jumps_on_it', bool(over) and max(v for v, g in over) > min(v for v, g in over) + .08 and any(g == '0' for v, g in over) and over[-1][1] == '1' and abs(over[-1][0] - over[0][0]) < .08)
    # A truck on a ferry goes with it, in both games.
    check('truck_on_it', bool(both(r'^MOVES a vehicle stands on it', 40, m)))
    for s in (0, 1): env(s, 'scenery', 'watch', 30000)
    time.sleep(6); look_at(1, X - 60, Y + 18, 'moves-ferry', 40, 9); time.sleep(20); num = r'(-?\d[\d.]*)'
    car = {s: [tuple(float(v) for v in q) for q in re.findall(rf'^MOVES at {num} .*? p3 {num} {num} {num}.*? car {num} {num} {num}', log(s)[m[s]:], re.M)] for s in (0, 1)}; report['ferry'] = [[round(f(a[5] - a[2] for a in car[s]), 2) for f in (min, max)] + [round(max(a[5] for a in car[s]) - min(a[5] for a in car[s]), 1)] if car[s] else None for s in (0, 1)]
    check('truck_goes_with_it', all(r and r[1] - r[0] < 1.2 and r[2] > 13 for r in report['ferry']))
    stand(0, -22, 4, 4.4); time.sleep(5); goto(1, 0, 60, 4); check('told_in_both', bool(both(r'^MOVES p2 is told to go', 25, m))); time.sleep(1.5); look_at(1, X - 22, Y + 4, 'moves-lift', 30, 6); time.sleep(4)
    for s in (0, 1): env(s, 'scenery', 'watch', 600)
    time.sleep(1.5); up = [re.findall(r'^MOVES at .*? sam \S+ \S+ (\S+) .*? p2 -?\d\S+ \S+ (\S+)', log(s)[m[s]:], re.M)[-1] for s in (0, 1)]; report['lift'] = up; check('up_in_both', abs(float(up[0][1]) - float(up[1][1])) < .05 and float(up[0][0]) > Z + 9)
    mark = len(log(0)); goto(0, 7, -30); check('beam_throws_him', bool(until(lambda: re.search(r'^MOVES b1 throws him', log(0)[mark:], re.M), 20))); live.pictures('moves-beam')
    report['moves_lines'] = [re.findall(r'^MOVES (?!at).*$', log(s)[m[s]:], re.M)[-14:] for s in (0, 1)]
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')


def people():
    m = begin('people', 'coop'); said = lambda s, rx, seconds, at0=0: until(lambda: re.search(rx, log(s)[max(m[s], at0):], re.M), seconds); marks = lambda: [len(log(s)) for s in (0, 1)]
    check('stands_in_both', bool(both(r'^PEOPLE 1 of 1 shown', 40, m))); goto(0, 3, 10.2, .6); goto(1, 6.5, 8.5, .6); time.sleep(7); live.pictures('people-both')
    ds(0, 'pad', 'key J 150'); live.require('s0_talks', bool(said(0, r'^PEOPLE he talks to p1', 6))); time.sleep(2.2); live.pictures('people-talk'); ds(0, 'pad', 'key ENTER 120'); time.sleep(2.4); ds(0, 'pad', 'key 2 120')
    check('second_answer', bool(said(0, r'^PEOPLE p1 was heard out, answer 2', 5))); check('only_a_message', bool(said(0, r'^JOB Take your time', 6))); time.sleep(3); check('nobody_came', not any(re.search(r'^SPAWNREG group \d+ mule ready', log(s)[m[s]:], re.M) for s in (0, 1)))
    at_ = marks(); ds(0, 'pad', 'key J 150'); check('asked_again', bool(said(0, r'^PEOPLE he talks to p1', 6, at_[0]))); time.sleep(2.2); ds(0, 'pad', 'key ENTER 120'); time.sleep(2.4); ds(0, 'pad', 'key 1 120'); check('first_answer', bool(said(0, r'^PEOPLE p1 was heard out, answer 1', 5, at_[0])))
    check('enemies_in_both', bool(both(r'^SPAWNREG group \d+ mule ready', 25, at_))); check('s0_sees_them', bool(said(0, r'^FILM told: 1 camera', 8, at_[0]))); time.sleep(1.8); live.pictures('people-film'); time.sleep(5); check('s1_does_not', not re.search(r'^FILM told', log(1)[at_[1]:], re.M)); check('over_by_itself', bool(said(0, r'^FILM over', 6, at_[0])))
    at_ = marks(); goto(1, 3, 10.2, .6); time.sleep(6); ds(1, 'pad', 'key J 150'); check('s1_hears_the_rest', bool(said(1, r'^PEOPLE he talks to p1', 6, at_[1]))); time.sleep(2.2); live.pictures('people-rest'); ds(1, 'pad', 'key ENTER 120'); check('and_is_not_asked', bool(said(1, r'^PEOPLE p1 was heard out$', 5, at_[1])))
    report['people'] = [re.findall(r'^(?:PEOPLE (?!CHARACTER)|FILM|SPAWNREG group|JOB (?:state|result|Take)).*$', log(s)[m[s]:], re.M)[-40:] for s in (0, 1)]
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')
    time.sleep(3); check('gone_with_the_job', bool(both(r'^PEOPLE 0 of 0 shown|^PEOPLE CHARACTER removed', 10, at_)))


def stand(s, dx, dy, yaw=None):
    """On the ground there, whatever its height: a height of one's own ends under a hill."""
    m = len(log(s)); ds(s, 'cmd', 'puppet.cargo', 'groundz', f'{X + dx:.2f}', f'{Y + dy:.2f}'); got = until(lambda: re.findall(r'^GROUNDZ \S+ \S+ (-?[\d.]+)', log(s)[m:], re.M), 5); goto(s, dx, dy, float(got[-1]) - Z + .4 if got else .6, yaw)


def folk(s, who):
    """Where somebody of the job is in that game: x, y, z, on their way, with whom."""
    v = runtime.reader(s, 'group_play_read.py', 'status', f"{runtime.run(s)['created']:x}")['status']
    p = next((x for x in v.get('people', []) if x['id'] == who), None); return p and (*p['at'], p['walks'], p['with'])


def walkers():
    """Somebody who comes along (docs/design/people.md): behind the one who leads them in both games, taken over by the other, there for both; and one who walks about is at the same place in both."""
    m = begin('walkers', 'coop', listed=True); said = lambda s, rx, seconds, at0=0: until(lambda: re.search(rx, log(s)[max(m[s], at0):], re.M), seconds); marks = lambda: [len(log(s)) for s in (0, 1)]; report['walkers_at'] = []
    apart = lambda who: (lambda a, b: math.hypot(a[0] - b[0], a[1] - b[1]) if a and b else 99)(folk(0, who), folk(1, who)); note = lambda what: report['walkers_at'].append([what, *[folk(s, 'p1') for s in (0, 1)], round(apart('p1'), 2), round(apart('p2'), 2)])
    check('stand_in_both', bool(both(r'^PEOPLE 2 of 2 shown', 40, m))); note('start'); time.sleep(4); far = []
    for _ in range(8): far.append(round(apart('p2'), 2)); time.sleep(1.5)
    report['walkers_about'] = far; check('about_the_same_in_both', max(far) < 2.5 and folk(0, 'p2')[3]); live.pictures('walkers-about')
    stand(0, 4, -13.6); stand(1, 9, -9); time.sleep(6); ds(0, 'pad', 'key J 150'); live.require('walkers_s0_talks', bool(said(0, r'^PEOPLE he talks to p1', 6))); time.sleep(3); at_ = marks(); ds(0, 'pad', 'key 1 120')
    check('they_come_along', bool(said(0, r'^PEOPLE p1 was heard out, answer 1', 5, at_[0]))); time.sleep(1.2); live.pictures('walkers-up'); time.sleep(3); note('up')
    check('with_s0_in_both', bool(until(lambda: folk(0, 'p1')[4] and folk(0, 'p1')[4] == folk(1, 'p1')[4], 5))); stand(0, 4, -30); time.sleep(12); note('led by s0'); live.pictures('walkers-led'); check('behind_s0_in_both', all(folk(s, 'p1')[1] < Y - 24 for s in (0, 1)) and apart('p1') < 3)
    # The other one takes them over, and brings them home.
    lx, ly = folk(1, 'p1')[:2]; stand(1, lx - X + .6, ly - Y - 1.2, 334); time.sleep(6); at_ = marks(); ds(1, 'pad', 'key J 150'); check('s1_takes_over', bool(said(1, r'^PEOPLE p1 comes along', 6, at_[1]))); check('with_s1_in_both', bool(until(lambda: folk(0, 'p1')[4] and folk(0, 'p1')[4] == folk(1, 'p1')[4], 5)))
    ds(1, 'pad', 'key J 150'); time.sleep(1); stand(1, 0, -44); time.sleep(8); note('told to wait'); live.pictures('walkers-wait'); at_ = marks(); stand(1, *[a - b for a, b in zip(folk(1, 'p1')[:2], (X - .6, Y + 1.2))], 334); time.sleep(5); ds(1, 'pad', 'key J 150'); said(1, r'^PEOPLE p1 comes along', 6, at_[1])
    stand(1, 0, -55); check('walkers_done_in_both', bool(both(r'^JOB state running -> finished', 40, m))); counts('walkers_count', m); time.sleep(1); note('there'); live.pictures('walkers-done'); check('told_both', all(re.search(r'^JOB Home, both of you', log(s)[m[s]:], re.M) for s in (0, 1))); check('said_once', sum(len(re.findall(r'^PEOPLE p1 is there', log(s)[m[s]:], re.M)) for s in (0, 1)) == 1)
    report['walkers'] = [re.findall(r'^(?:PEOPLE (?!CHARACTER)|JOB (?:state|result|Home)).*$', log(s)[m[s]:], re.M)[-40:] for s in (0, 1)]
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')


def picks():
    """Things to pick up (docs/design/picks.md): for both in a convoy, each their own in a race, for whoever is there in a match."""
    said = lambda s, rx, seconds, at0: until(lambda: re.search(rx, log(s)[at0:], re.M), seconds); marks = lambda: [len(log(s)) for s in (0, 1)]; has = lambda n, of, all_: rf'^PICKS he has {n} \(pick:\w+\), {of} of {all_} crystals'
    other = lambda n, of, all_: rf'^PICKS player \d+ has {n} \(pick:\w+\), {of} of {all_} crystals'; at_now = {0: (0, 0), 1: (4, 4)}
    def hop(s, *way):   # not in one jump: that would be fast travel in a race, and it would take whatever lies between
        for x, y in way:
            x0, y0 = at_now[s]; n = max(1, math.ceil(math.hypot(x - x0, y - y0) / 10))
            for i in range(1, n + 1): goto(s, x0 + (x - x0) * i / n, y0 + (y - y0) * i / n); time.sleep(.7)
            at_now[s] = (x, y)
    clear = lambda: [at_now.update({0: (0, 0), 1: (4, 4)}), hop(0, (-20, 0), (-20, -20), (-14, -20)), hop(1, (4, 6), (-24, 6), (-24, -26), (-14, -26)), time.sleep(3)]
    m = begin('picks', 'coop'); clear(); at_ = marks(); hop(0, (-10, -11)); check('s0_takes_one', bool(said(0, has(0, 1, 4), 10, at_[0]))); check('gone_for_both', bool(said(1, other(0, 1, 4), 4, at_[1]))); time.sleep(3)
    at_ = marks(); hop(1, (-6.5, -11)); check('s1_takes_one', bool(said(1, has(1, 2, 4), 10, at_[1])) and bool(said(0, other(1, 2, 4), 4, at_[0]))); time.sleep(3); look_at(1, X - 3, Y - 11, 'picks-lie', 7, 2)
    at_ = marks(); hop(1, (-10, -11)); time.sleep(5); check('not_twice', not re.search(r'^PICKS he has 0 ', log(1)[at_[1]:], re.M)); hop(0, (-3, -11))
    check('red_for_both', all(bool(said(s, r'^JOB All the red ones', 12, at_[s])) for s in (0, 1))); time.sleep(3)
    at_ = marks(); hop(0, (-3, -17), (7.5, -17), (7.5, -11)); check('s0_is_a_giant', bool(said(0, r'^PICKS he has 5 \(pick:giant\)', 10, at_[0])) and bool(said(1, r'^JOB .* is a giant for 12 s', 5, at_[1]))); time.sleep(1.2); look_at(1, X + 7.5, Y - 11, 'picks-giant', 11, 2)
    time.sleep(12); at_ = marks(); hop(1, (.5, -11)); check('picks_done_in_both', bool(both(r'^JOB state running -> finished', 15, m))); time.sleep(2); live.pictures('picks-done')
    report['picks'] = [re.findall(r'^(?:PICKS|CUE|JOB (?:state|result|All|Visiting|Host|Big|Giant)).*$', log(s)[m[s]:], re.M)[-30:] for s in (0, 1)]
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')
    # Each their own, but for one.
    m = begin('picksrace', 'race'); clear(); at_ = marks(); hop(0, (-10, -11)); said(0, has(0, 1, 2), 10, at_[0]); hop(0, (-10, -17), (4, -17), (4, -11)); check('first_has_it', bool(said(0, r'^PICKS he has 2 \(pick:shield\)', 10, at_[0]))); time.sleep(3)
    hop(1, (4, -11)); time.sleep(6); check('second_has_not', not re.search(r'^PICKS he has 2 ', log(1)[at_[1]:], re.M)); hop(1, (4, -17), (-10, -17), (-10, -11)); check('each_their_own', bool(said(1, has(0, 1, 2), 10, at_[1])))
    hop(0, (-3, -11)); check('s0_done', bool(said(0, r'^JOB state running -> finished', 12, m[0]))); check('s1_goes_on', not re.search(r'^JOB state running -> finished', log(1)[m[1]:], re.M)); time.sleep(3); hop(1, (-3, -11)); check('s1_done', bool(said(1, r'^JOB state running -> finished', 12, m[1])))
    report['picksrace'] = [re.findall(r'^(?:PICKS|JOB (?:state|result)).*$', log(s)[m[s]:], re.M)[-20:] for s in (0, 1)]
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')
    # For their points.
    m = begin('pickspoints', 'race', listed=True); clear(); at_ = marks(); hop(0, (-10, -11)); said(0, has(0, 1, 3), 10, at_[0]); hop(0, (-10, -18)); hop(1, (-10, -11)); time.sleep(1.5);   # out of the way: two who stand there when it is back both have it
    a = points(1, m[1]); report['picks_points'] = [a]; check('points_to_the_taker', a == (0, 25))   # each log says what the other has as soon as it changes, his own only when there is something to say
    check('back_again', bool(until(lambda: points(0, m[0])[1] == 25, 14))); hop(0, (-3, -11)); time.sleep(5); live.pictures('picks-points'); hop(0, (4, -11)); check('won_by_points', bool(both(r'^JOB state running -> finished', 20, m))); counts('points_count', m)
    report['picks_points'].append([points(s, m[s]) for s in (0, 1)]); time.sleep(2); live.pictures('picks-won')
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')


def opening():
    until(lambda: all('JOBS server policy' in log(s) for s in (0, 1)), 40, 2)
    mark = len(log(0)); ds(0, 'cmd', 'puppet.job', 'publish', 'people'); pub = until(lambda: re.search(r'^JOB published ([0-9a-z]{12}) v(\d+) digest ([0-9a-f]{32})', log(0)[mark:], re.M), 20)
    live.require('published', bool(pub)); ident = pub.group(1); goto(0, 0, 0); goto(1, 4, 4); time.sleep(8); m = [len(log(s)) for s in (0, 1)]
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'fetch', ident, 'coop')
    live.require('both_ready', both(r'^JOB state loaded -> ready', 40, m)); check('both_see_it', bool(both(r'^FILM opening: 1 camera', 20, m))); time.sleep(1.6); live.pictures('opening'); check('it_ends', bool(both(r'^FILM over', 10, m)))
    time.sleep(6); check('once', all(len(re.findall(r'^FILM opening', log(s)[m[s]:], re.M)) == 1 for s in (0, 1))); report['opening'] = [re.findall(r'^(?:FILM|TOUR).*$', log(s)[m[s]:], re.M) for s in (0, 1)]
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')


def tar():
    """The floor is tar: s0 stands on a rock, s1 on the ground, and is the first one out."""
    m = begin('tar', 'race'); ds(0, 'cmd', 'puppet.ride', 'place', f'{X - 7:.2f}', f'{Y:.2f}', '152.60', '180'); goto(1, 14, 0); time.sleep(8); live.pictures('tar-before')
    check('s1_taken', bool(until(lambda: re.search(r'^JOB warning: .*taken by the tar', log(1)[m[1]:], re.M), 25))); live.pictures('tar-taken'); check('tar_s0_last_one_standing', bool(until(lambda: re.search(r'^JOB state running -> finished', log(0)[m[0]:], re.M), 10)))
    time.sleep(3); live.pictures('tar-over'); report['tar'] = [re.findall(r'^(?:TAR|SEA|JOB (?:state|result|warning)).*$', log(s)[m[s]:], re.M)[-12:] for s in (0, 1)]


def powers():
    """The server's rule powers=on: leaps everywhere, no job needed."""
    m = [0, 0]; check('both_told', bool(both(r'^WILD the server gives everyone leaps', 30, m)))
    for s in (0, 1): goto(s, 0, 6 * s)
    time.sleep(8); marks = [len(log(s)) for s in ALL]
    for s in (0, 1): ds(s, 'cmd', 'puppet.wild', 'trace', '14000'); ds(s, 'cmd', 'puppet.wild', 'press', '1100', '250', '5')
    time.sleep(2.6); live.pictures('powers-up'); time.sleep(6)
    way = lambda s: [tuple(float(v) for v in q) for q in re.findall(r'^WILD sam (\S+) (\S+) (\S+) ', log(s)[marks[s]:], re.M)]
    far = [round(math.dist(w[0][:2], w[-1][:2]), 1) if len(w) > 1 else 0 for w in (way(0), way(1))]; report['powers'] = far
    check('both_leap', all(55 < f < 130 for f in far)); check('both_land', bool(both(r'^WILD lands at', 5, marks)))


def giant():
    """One is a giant, because it was he who started it; the other is small, and gets trodden on (docs/design/wild.md)."""
    m = begin('giant', 'race'); said = lambda s, rx, seconds, at0=0: until(lambda: re.search(rx, log(s)[max(m[s], at0):], re.M), seconds)
    check('s0_is_the_giant', bool(said(0, r'^GIANT player \d+ \(this one\), 500 percent', 10))); check('s1_knows', bool(said(1, r'^GIANT player \d+, 500 percent', 5)))
    check('s0_sees_as_one', bool(said(0, r'^GIANT .*pushed camera', 10)))
    goto(0, -16, 6); goto(1, 14, 0); time.sleep(6); live.pictures('giant-near')   # (before s1, whose camera looks that way)
    ds(0, 'cmd', 'puppet.wild', 'trace', '20000'); ds(0, 'pad', 'key W 2500', 'wait 100'); time.sleep(1.2); live.pictures('giant-walks'); time.sleep(3)
    where = lambda s: [tuple(float(v) for v in q) for q in re.findall(r'^WILD sam (\S+) (\S+) (\S+) ', log(s)[m[s]:], re.M)]
    look_at(1, *(where(0)[-1][:2] if where(0) else (X, Y)), 'giant-seen', 30, 6)
    way = where(0); report['giant_metres'] = round(math.dist(way[0][:2], way[-1][:2]), 1) if len(way) > 1 else 0; check('his_steps_are_long', report['giant_metres'] > 12)
    # Trodden on until it is over for him: each time the giant is back where he began, and s1 stands on the way he went.
    out = lambda: re.search(r'^JOB state running -> failed', log(1)[m[1]:], re.M); throws = lambda: re.findall(r'^GIANT player \d+ (?:treads on|lands beside) him, part (\S+)', log(1)[m[1]:], re.M)
    a = way[0]; b = min(way, key=lambda p: abs(math.dist(p[:2], a[:2]) - 9)); yaw = math.degrees(math.atan2(b[0] - a[0], b[1] - a[1])) % 360
    for n in range(12):   # (a road of his own each time: s1 stands where he went the time before)
        if out(): break
        w = way[-60:] if n == 0 else [p for p in where(0)[seen:] if math.dist(p[:2], a[:2]) < 40]; near = [p for p in w if 6 < math.dist(p[:2], a[:2]) < 12]
        if n and near: b = min(near, key=lambda p: abs(math.dist(p[:2], a[:2]) - 9))
        seen = len(where(0)); ds(0, 'cmd', 'puppet.wild', 'trace', '7000')
        ds(0, 'cmd', 'puppet.ride', 'place', *(f'{v:.2f}' for v in (a[0], a[1], a[2] + .1, yaw))); ds(1, 'cmd', 'puppet.ride', 'place', *(f'{v:.2f}' for v in (b[0], b[1], b[2] + .3, yaw))); time.sleep(2)
        ds(0, 'pad', 'key W 1000', 'wait 100'); time.sleep(1.1)
        if n == 0: live.pictures('giant-treads')
        time.sleep(3)
    report['throws'] = throws(); check('s1_thrown', len(throws()) >= 2); check('s1_out_in_the_end', bool(out() and re.search(r'^WILD he is out of the run: trampled', log(1)[m[1]:], re.M))); check('s0_last_one_standing', bool(said(0, r'^JOB state running -> finished', 10)))
    time.sleep(3); live.pictures('giant-over'); check('both_themselves_again', all(re.search(r'^GIANT .*(?:popped|own size)', log(s)[m[s]:], re.M) for s in (0,)))
    report['giant'] = [re.findall(r'^(?:GIANT|JOB (?:state|result|warning)).*$', log(s)[m[s]:], re.M)[-30:] for s in (0, 1)]
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')


def shoot():
    """Two sides shoot each other (docs/design/shootout.md): each begins in a base of its own, a round that is well aimed costs blood and one beside him none, nobody is hurt in a base, whoever is knocked out is back in his, and the points go to who did it."""
    m = begin('shoot', 'hostile'); said = lambda s, rx, seconds, at0=0: until(lambda: re.search(rx, log(s)[max(m[s], at0):], re.M), seconds); judged = lambda s, at0=0: re.findall(r'^SHOTAT round of \d+, weapon \d+: ([a-z ]+),', log(s)[max(m[s], at0):], re.M)
    check('each_in_a_base', all(said(s, r'^JOBBASE b\d: he begins there', 10) for s in (0, 1)) and {re.findall(r'^JOBBASE (b\d): he begins', log(s)[m[s]:], re.M)[-1] for s in (0, 1)} == {'b1', 'b2'}); time.sleep(6); live.pictures('shoot-bases')
    fire = lambda s, what: ds(s, 'cmd', 'puppet.cargo', 'shotat', str(what))
    fire(0, 1005); time.sleep(2); check('safe_in_his_base', bool(judged(1)) and set(judged(1)) == {'in a base'})
    goto(0, -8, 4); goto(1, 8, 4); time.sleep(8); live.pictures('shoot-met'); mark = [len(log(s)) for s in (0, 1)]
    fire(0, 1504); time.sleep(2); check('beside_him_is_nothing', bool(judged(1, mark[1])) and set(judged(1, mark[1])) == {'beside him'}); mark = [len(log(s)) for s in (0, 1)]
    fire(0, 1006); time.sleep(.6); live.pictures('shoot-hurt'); check('a_hit_costs_blood', 'hit' in judged(1, mark[1]) and bool(said(1, r'^SHOTAT blood \d+ -> \d+', 3, mark[1])))
    for n in range(8):
        if re.search(r'^JOBBACK out', log(1)[mark[1]:], re.M): break
        fire(0, 1012); time.sleep(1.2)
    live.pictures('shoot-out'); check('s1_knocked_out', bool(said(1, r'^JOBBACK out', 3, mark[1]))); check('s0_has_the_points', bool(said(0, r'^JOB You knocked out .*: \+20 points', 6))); check('s1_told_by_whom', bool(said(1, r'^JOB .* knocked you out', 6)))
    check('back_in_his_base', bool(said(1, r'^JOBBACK plays on', 14, mark[1]))); time.sleep(1); live.pictures('shoot-back'); report['shoot_score'] = [points(s, m[s]) for s in (0, 1)]
    report['shoot'] = [re.findall(r'^(?:SHOTAT|SHOTTEST|JOBBASE|JOBBACK|JOB (?:You|Host|Visiting|state|result|points)).*$', log(s)[m[s]:], re.M)[-40:] for s in (0, 1)]
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')


def raid():
    """Two sides steal each other's crate (docs/design/raid.md): one is taken, seen over its carrier in both games and brought home for the points; the other's carrier is shot, it lies there, and one of its side sends it home; then the match is won."""
    m = begin('raid', 'hostile', listed=True); said = lambda s, rx, seconds, at0=0: until(lambda: re.search(rx, log(s)[max(m[s], at0):], re.M), seconds); marks = lambda: [len(log(s)) for s in (0, 1)]
    in_both = lambda rx, seconds, at: all([bool(said(s, rx, seconds, at[s])) for s in (0, 1)]); blow = lambda s, what: ds(s, 'cmd', 'puppet.cargo', 'shotat', str(what))
    check('each_in_a_base', all(said(s, r'^JOBBASE b\d: he begins there', 10) for s in (0, 1))); base = {s: re.findall(r'^JOBBASE (b\d): he begins', log(s)[m[s]:], re.M)[-1] for s in (0, 1)}; way = {s: 30 if base[s] == 'b2' else -30 for s in (0, 1)}; own = {s: 1 if base[s] == 'b2' else 0 for s in (0, 1)}
    check('crates_at_home', in_both(r'^RAID crate 0 at home', 10, m) and in_both(r'^RAID crate 1 at home', 10, m)); goto(0, way[0] + (6 if way[0] < 0 else -6), 5); goto(1, way[1] + (6 if way[1] < 0 else -6), 5); time.sleep(8); live.pictures('raid-homes')
    at = marks(); goto(0, way[1], 0); check('s0_has_it_in_both', in_both(rf'^RAID crate {own[1]} carried by', 12, at)); time.sleep(2); live.pictures('raid-taken'); goto(0, 0, 6); goto(1, 8, 14); time.sleep(7); live.pictures('raid-carried')
    goto(0, way[0], 0); check('brought_home_in_both', in_both(rf'^RAID crate {own[1]} at home', 12, at)); check('s0_has_the_points', bool(said(0, r'^JOB The \w+ crate is yours: \+50 points', 5, at[0]))); check('s1_is_told', bool(said(1, r'^JOB .* got away with your crate: \+50 points', 5, at[1]))); time.sleep(1); live.pictures('raid-brought')
    at = marks(); goto(0, 0, 40); goto(1, way[0], 0); check('s1_has_it_in_both', in_both(rf'^RAID crate {own[0]} carried by', 12, at)); goto(0, 0, 12); goto(1, 4, 0); time.sleep(6); live.pictures('raid-thief')
    for n in range(10):
        if re.search(r'^JOBBACK out', log(1)[at[1]:], re.M): break
        blow(0, 1012); time.sleep(1.2)
    check('it_lies_in_both', in_both(rf'^RAID crate {own[0]} lies', 6, at)); live.pictures('raid-lies'); goto(0, 4, 0); check('sent_home_in_both', in_both(rf'^RAID crate {own[0]} at home[^\n]*', 12, [at[s] + log(s)[at[s]:].rfind(f'RAID crate {own[0]} lies') for s in (0, 1)]))
    at = marks(); goto(0, way[1], 0); in_both(rf'^RAID crate {own[1]} carried by', 12, at); goto(0, way[0], 0); check('won_in_both', bool(both(r'^JOB state running -> finished', 20, m))); counts('raid_counts', m); time.sleep(2); live.pictures('raid-won')
    report['raid'] = [re.findall(r'^(?:RAID|JOBBASE|JOBBACK|JOB (?:You|The|Your|Host|Visiting|state|result|points)).*$', log(s)[m[s]:], re.M)[-60:] for s in (0, 1)]
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')


def posts():
    """Whoever stands at a post faces the way the job says, and so does a gun: as they are made, and half a minute later."""
    m = begin('posts', 'coop'); spots = {o['id']: o['at'] for o in JOBS['posts']['objects']}
    def placed():   # each one's tag, by the point it is made at
        t = {min(spots, key=lambda o: math.dist((spots[o][0], spots[o][2]), (float(x), float(y)))): g for x, y, g in re.findall(r'^JOB action spawn -> puppet.cargo spawn \S+ \d+ (\S+) (\S+) .*? tag (\d+)', log(0)[m[0]:], re.M)}
        return t if len(t) == 4 else None
    tags = until(placed, 40) or {}
    report['posts'] = {'tags': tags, 'said': re.findall(r'^JOB action spawn.*$', log(0)[m[0]:], re.M)[:6]}
    def ways():
        k = len(log(0)); [ds(0, 'cmd', 'puppet.cargo', 'lifestate', 'tag', t) for t in tags.values()]; time.sleep(2); keys = {}
        for g, y in re.findall(r'^LIFESTATE row=member key=(\d+).*? yaw=(\S+)', log(0)[k:], re.M): keys.setdefault(g, []).append(y)
        named = dict(re.findall(r'^LIFESTATE row=group key=(\d+) .*?owner=tag:(\d+)', log(0)[k:], re.M)); back = {t: o for o, t in tags.items()}
        return {back[named[g]]: v for g, v in keys.items() if named.get(g) in back}
    right = lambda w: len(w) == 4 and all(y != '-' and abs((float(y) - FACES[o] + 180) % 360 - 180) <= 8 for o, v in w.items() for y in v)
    check('they_face_the_way_asked', bool(until(lambda: (report['posts'].update(first=ways()), right(report['posts']['first']))[1], 90, 5))); goto(0, 45, 6, .6, 20); time.sleep(5); live.pictures('posts-mules'); exact(0, 14, 44, 20, .6); time.sleep(4); live.pictures('posts-gun')
    # Whoever is awake looks about after that; who was told to be calm, and a gun, stay as they are.
    goto(0, 0, 0); time.sleep(25); report['posts']['later'] = ways(); check('the_calm_and_the_gun_stay', all(report['posts']['later'].get(o) == [str(FACES[o])] for o in ('o2', 'o3')))
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')


def seen(s):
    """What one game says of itself."""
    return runtime.reader(s, 'group_play_read.py', 'status', f"{runtime.run(s)['created']:x}")['status']


def travel(s, dx, dy, height, seconds=40):
    """Far away, where no ground is loaded yet: held a little above its known height until there is some, and set down on it."""
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        k = len(log(s)); ds(s, 'cmd', 'puppet.ride', 'place', f'{X + dx:g}', f'{Y + dy:g}', f'{height + 1.5:g}', '0'); ds(s, 'cmd', 'puppet.cargo', 'groundz', f'{X + dx:g}', f'{Y + dy:g}', f'{height + 6:g}')
        got = until(lambda: re.findall(r'^GROUNDZ \S+ \S+ (-?[\d.]+)', log(s)[k:], re.M), 1.5, .2)
        if got and abs(float(got[-1]) - height) < 6: goto(s, dx, dy, float(got[-1]) - Z + .4); return True
    return False


def exact(s, dx, dy, yaw, up=.3):
    """There, on the ground, his camera that way (degrees from north): what he runs to and shoves is where it looks."""
    m = len(log(s)); ds(s, 'cmd', 'puppet.cargo', 'groundz', f'{X + dx:.2f}', f'{Y + dy:.2f}'); got = until(lambda: re.findall(r'^GROUNDZ \S+ \S+ (-?[\d.]+)', log(s)[m:], re.M), 5); z = float(got[-1]) if got else Z
    ds(s, 'cmd', 'puppet.ride', 'place', f'{X + dx:.2f}', f'{Y + dy:.2f}', f'{z + up:.2f}', f'{90 - yaw:g}'); time.sleep(.4); ds(s, 'cmd', 'puppet.flycam', 'behind', f'{yaw:g}')


def party():
    """Catching each other, shoving, a portal and a strand (docs/design/party.md), and hide and seek."""
    m = begin('party', 'race'); said = lambda s, rx, seconds, at0=0: until(lambda: re.search(rx, log(s)[max(m[s], at0):], re.M), seconds); marks = lambda: [len(log(s)) for s in (0, 1)]; pair = lambda s, at0: (re.findall(r'^PARTY (\d+) caught (\d+)', log(s)[at0:], re.M) or [None])[-1]
    in_both = lambda rx, seconds, at_: all([bool(said(s, rx, seconds, at_[s])) for s in (0, 1)])
    # He throws whoever stands before him, still within the head start.
    exact(1, 0, 6, 0); exact(0, 0, 3.4, 0); time.sleep(2.2); at_ = marks(); ds(0, 'pad', 'key W 160', 'wait 120', 'key V 150'); check('s0_shoves', bool(said(0, r'^PARTY he shoves 1 player', 5, at_[0]))); check('s1_is_thrown', bool(said(1, r'^PARTY shoved by', 5, at_[1]))); time.sleep(.6); live.pictures('party-shove')
    time.sleep(9); at_ = marks(); exact(1, 10, -12, 0); time.sleep(2.5); exact(0, 10, -13.2, 0); check('s0_catches_in_both', in_both(r'^PARTY \d+ caught \d+', 10, at_)); one = pair(0, at_[0]); check('the_same_two', bool(one) and one == pair(1, at_[1])); live.pictures('party-caught'); exact(0, -8, -12, 0); time.sleep(9)
    at_ = marks(); exact(1, -8, -13.2, 0); check('s1_catches_in_both', in_both(r'^PARTY \d+ caught \d+', 12, at_)); check('the_other_way_round', bool(one) and pair(0, at_[0]) == one[::-1] == pair(1, at_[1])); time.sleep(1); exact(1, 30, -6, 0); time.sleep(3)
    # Through a portal, seen from where it ends; and on a strand.
    exact(1, 38, 14, 200); time.sleep(1); check('set_down_is_no_passage', seen(1)['party']['passed'] == 0); exact(0, -10, 0, 270); time.sleep(2); at_ = marks(); ds(0, 'pad', 'key W 2600', 'wait 60'); check('s0_through_the_portal', bool(said(0, r'^PARTY through portal in out of out', 8, at_[0]))); time.sleep(.5); live.pictures('party-portal')
    time.sleep(3); exact(0, 0, 14, 0); exact(1, 16, 26, 243); time.sleep(3); ds(0, 'cmd', 'puppet.wild', 'grab', '5000', '0', '58'); check('s0_hangs', bool(said(0, r'^WILD a strand of', 5, at_[0]))); time.sleep(1.2); report['party_strands'] = [seen(s).get('party') for s in (0, 1)]; live.pictures('party-strand')
    check('s1_sees_the_strand', report['party_strands'][1] and report['party_strands'][1]['strands'] == 1); time.sleep(5); check('and_that_it_is_gone', seen(1)['party']['strands'] == 0)
    report['party'] = [re.findall(r'^(?:PARTY|JOB (?:state|result|You|.*caught|points)).*$', log(s)[m[s]:], re.M)[-40:] for s in (0, 1)]
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')
    time.sleep(3); m = begin('hide', 'race', listed=True); time.sleep(4); live.pictures('party-hide'); exact(1, 14, 10, 0); time.sleep(13); live.pictures('party-seek'); at_ = marks(); exact(0, 14, 8.8, 0)
    check('found_in_both', in_both(r'^PARTY \d+ caught \d+', 12, at_)); check('hide_over_in_both', bool(both(r'^JOB state running -> finished', 20, m))); counts('hide_counts', m); time.sleep(2); live.pictures('party-over')
    report['hide'] = [re.findall(r'^(?:PARTY|JOB (?:state|result|You|.*caught|points)).*$', log(s)[m[s]:], re.M)[-20:] for s in (0, 1)]
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')


def editor():
    """The Strandbox pages on the ground (docs/players/strandbox.md): a patrol recorded by walking it, and the pages out of the way of whoever types."""
    said = lambda rx, k, seconds=10: bool(until(lambda: re.search(rx, log(0)[k:], re.M), seconds)); edit = lambda *w: ds(0, 'cmd', 'puppet.job', 'edit', *w)
    keys = lambda *w: (k := len(log(0)), ds(0, 'pad', *w), said(r'^PAD script finished', k, 30))  # the kit sends keys and does not wait for them
    goto(0, -20, 0, yaw=90); time.sleep(6); keys('key C 200', 'wait 3500', 'key C 200', 'wait 2500'); edit('new'); time.sleep(1); edit('write', 'Patrol'); k = len(log(0)); edit('rec', 'path'); live.require('records', said(r'^STRANDBOX rec path: recording a patrol route', k))
    keys('key W 16000', 'wait 500'); k = len(log(0)); edit('rec', 'stop'); got = until(lambda: re.search(r'^STRANDBOX rec stop: recorded patrol route r1: (\d+) m, (\d+) points', log(0)[k:], re.M), 10)
    report['patrol'] = got and got.groups(); check('patrol_by_walking', bool(got) and int(got[1]) >= 25 and int(got[2]) >= 2); edit('cp', '10'); time.sleep(1)
    edit('save'); time.sleep(2); folder = Path(mods[0]).parent / 'jobs'; doc = json.loads(max(folder.glob('*.dsjob.json'), key=lambda p: p.stat().st_mtime).read_text()); check('kept_in_the_draft', [p['id'] for p in doc.get('paths', [])] == ['r1'])
    edit('show'); time.sleep(2); live.pictures('editor-pages'); k = len(log(0)); ds(0, 'cmd', 'puppet.chat', 'open'); check('away_while_he_types', said(r'^STRANDBOX pages away', k)); live.pictures('editor-typing'); ds(0, 'cmd', 'puppet.chat', 'esc'); time.sleep(1); edit('close')


def rope():
    """Tied together (docs/design/party.md): whoever walks off the edge hangs from the other, climbs back up, and is pulled back on the ground."""
    m = begin('rope', 'coop'); said = lambda s, rx, seconds, k: until(lambda: re.search(rx, log(s)[k:], re.M), seconds); top = []
    check('road_in_both', bool(both(r'^SCENERY o1 stands', 40, m))); ds(0, 'cmd', 'puppet.wild', 'trace', '240000')
    way = lambda k=0: [tuple(map(float, q)) for q in re.findall(r'^WILD sam (\S+) (\S+) (\S+) phase', log(0)[k:], re.M)]
    def up(s, dx, dy, yaw):   # on the road in the sky, which is found from right above it
        k = len(log(s)); ds(s, 'cmd', 'puppet.cargo', 'groundz', f'{X + dx:.2f}', f'{Y + dy:.2f}', f'{Z + 32:.2f}'); got = until(lambda: re.findall(r'^GROUNDZ \S+ \S+ (-?[\d.]+)', log(s)[k:], re.M), 5); z = float(got[-1]) if got else Z + 25; top.append(round(z - Z, 1))
        ds(s, 'cmd', 'puppet.ride', 'place', f'{X + dx:.2f}', f'{Y + dy:.2f}', f'{z + .3:.2f}', f'{90 - yaw:g}'); time.sleep(.4); ds(s, 'cmd', 'puppet.flycam', 'behind', f'{yaw:g}')
    up(0, 0, 37, 0); up(1, 2.5, 34, 20); time.sleep(3)
    for s in (0, 1): ds(s, 'pad', 'key C 200', 'wait 3500', 'key C 200', 'wait 2500')   # whoever nobody plays falls asleep, and a sleeper does not walk
    report['rope_top'] = top; high = Z + top[0]; live.pictures('rope-stand'); report['rope_tied'] = [(seen(s).get('party') or {}) for s in (0, 1)]; check('tied_in_both', all(p.get('tied') == 2 for p in report['rope_tied']))
    k = len(log(0)); held = None
    for _ in range(9):   # in short steps: W held on while he hangs would take him back up at once
        ds(0, 'pad', 'key W 700', 'wait 60'); held = held or said(0, r'^WILD the rope holds him', 1.5, k)
        if held: break
    check('the_rope_holds', bool(held)); time.sleep(3.5); live.pictures('rope-hangs'); low = way(k)[-1:]; report['rope_low'] = low and round(low[0][2] - high, 1)
    check('hangs_under_the_edge', bool(low) and -10.5 < low[0][2] - high < -1.5); check('still_on_it', (seen(0).get('party') or {}).get('rope') is True)
    k = len(log(0))   # up it with his face to the open, the way he hangs; no longer than until he stands, or he walks off again
    for _ in range(16):
        ds(0, 'pad', 'key W 500', 'wait 40')
        if said(0, r'^WILD lands', .9, k): break
    check('climbs_back_up', bool(said(0, r'^WILD lands', 3, k))); time.sleep(2.5); live.pictures('rope-up'); now = way(k)[-1:]; report['rope_up'] = now and round(now[0][2] - high, 1); check('stands_on_the_road', bool(now) and abs(now[0][2] - high) < .8 and not (seen(0).get('party') or {}).get('rope'))
    up(1, 0, 24, 0); up(0, 0, 32, 0); time.sleep(3); k = len(log(0)); ds(0, 'pad', 'key W 1700', 'wait 60'); check('is_pulled_back', bool(said(0, r'^WILD the rope (?:pulls him back|holds him)', 8, k))); time.sleep(7)   # more than one pull; what hurts him in the air is taken for his landing
    ks = [len(log(s)) for s in (0, 1)]; ds(0, 'cmd', 'puppet.wild', 'hurt', '0.3'); lost = said(0, r'^PARTY he lost (\d+) thousandths', 8, ks[0]); cost = said(1, r'^PARTY the pain of \d+ costs him (\d+) thousandths', 8, ks[1]); time.sleep(3)
    report['pain'] = [lost and int(lost.group(1)), cost and int(cost.group(1))]; check('one_is_hurt', bool(lost) and 250 < int(lost.group(1)) < 350); check('the_other_half_as_much', bool(lost and cost) and abs(int(cost.group(1)) - int(lost.group(1)) / 2) < 8); check('and_nothing_comes_back', len(re.findall(r'^PARTY he lost', log(0)[ks[0]:] + log(1)[ks[1]:], re.M)) == 1); live.pictures('rope-pain')
    report['rope'] = [re.findall(r'^(?:PARTY .*(?:rope|lost|pain)|WILD (?!sam)).*$', log(s)[m[s]:], re.M)[-30:] for s in (0, 1)]; report['rope_way'] = [tuple(round(v, 1) for v in q) for q in way(m[0])[::8]][-60:]
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')


def escort():
    """What only goes on with somebody beside it (docs/design/party.md, moving.md): as far on its way in both games, and done for both."""
    m = begin('escort', 'coop', listed=True); rolls = lambda s: ((seen(s).get('party') or {}).get('rolls') or [{}])[0]; way = report['escort'] = []; note = lambda what: way.append([what, *[rolls(s) for s in (0, 1)]]) or way[-1]
    check('truck_in_both', bool(both(r'^SCENERY w1 stands', 40, m))); goto(0, -8, -8); goto(1, -10, -4); time.sleep(6); a = note('nobody near'); time.sleep(4); b = note('still nobody'); check('it_waits', a[1].get('metres') == b[1].get('metres') and b[1].get('with') == 0)
    exact(0, 14, 5, 90); time.sleep(3); ds(0, 'pad', 'key W 1500', 'wait 60'); time.sleep(3); c = note('s0 beside it'); live.pictures('escort-one'); check('it_goes_with_s0', c[1].get('metres', 0) > b[1].get('metres', 0) + 3); check('as_far_in_both', abs(c[1].get('metres', 0) - c[2].get('metres', 99)) < 2.5)
    x = c[1].get('metres', 0); exact(1, 14 + x + 2, 7, 90); exact(0, 14 + x, 5, 90); time.sleep(2.5); d = note('both beside it'); live.pictures('escort-two'); check('two_are_with_it', d[1].get('with') == 2 and d[2].get('with') == 2)
    for s in (0, 1): goto(s, -10 - 3 * s, -8)
    time.sleep(5); e = note('left alone'); time.sleep(3); f = note('still alone'); check('it_stands_again', abs(e[1].get('metres', 0) - f[1].get('metres', 9)) < .1 and abs(f[1].get('metres', 0) - f[2].get('metres', 99)) < 2)
    for _ in range(14):
        got = rolls(1)
        if not got or got.get('left', 0) < .5: break
        exact(1, 14 + got['metres'] + 4, 6, 90); time.sleep(3)
    check('escort_done_in_both', bool(both(r'^JOB state running -> finished', 25, m))); counts('escort_counts', m); note('there'); time.sleep(1); live.pictures('escort-done')
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'abandon')


def lab():
    """A part from a file of one's own (JOBMATCH_LAB=FILE), run each time the file changes until it sets `over`: for finding out how a part has to go, with both copies up."""
    path, seen, env = Path(os.environ['JOBMATCH_LAB']), None, dict(globals(), over=False)   # the kit has a helper of that name
    while not env.get('over'):
        if path.exists() and path.stat().st_mtime != seen:
            seen = path.stat().st_mtime
            try: exec(compile(path.read_text(), str(path), 'exec'), env)
            except Exception: print(traceback.format_exc()[-1500:], flush=True)
            print('lab: ran', flush=True)
        time.sleep(1)


def teams():
    """Three players, two sides: two of them are mates."""
    m = begin('teams', 'race')
    live.require('sides_known', until(lambda: all(side(s, m[s]) for s in ALL), 15))
    of = {s: side(s, m[s])[0] for s in ALL}; report['sides'] = of
    live.require('two_against_one', sorted(of.values()) in ([0, 0, 1], [0, 1, 1]))
    foe = next(s for s in ALL if list(of.values()).count(of[s]) == 1); a, b = [s for s in ALL if s != foe]
    score = lambda: [side(s, m[s])[1:] for s in ALL]
    goto(a, 38, 0); time.sleep(16); one = score(); live.pictures('one')          # one mate in the zone: both have the points
    check('a_mates_points_count_for_both', one[a][0] >= 5 and one[b][0] >= 5 and one[foe] [1] >= 5 and one[foe][0] == 0)
    goto(b, 42, 2); time.sleep(4); was = score(); time.sleep(12); two = score()   # both: still one a second
    check('a_side_scores_once', 5 <= two[a][0] - was[a][0] <= 20); live.pictures('two')
    goto(foe, 40, -2); time.sleep(4); held = score(); time.sleep(12); stopped = score(); live.pictures('contested')
    check('the_other_side_stops_them', stopped[a][0] - held[a][0] <= 5 and stopped[foe][0] == 0)
    report['scores'] = dict(one=one, before=was, two=two, held=held, stopped=stopped)
    # A mate is knocked out by a fall, and the foe leaves: the other mate holds on for the side.
    ds(b, 'cmd', 'puppet.ride', 'place', f'{X - 30:g}', f'{Y:g}', f'{Z + 80:g}', '0'); goto(foe, 0, 0)
    check('mate_back', bool(until(lambda: re.search(r'^JOBBACK plays on', log(b)[m[b]:], re.M), 40)))
    check('all_finished', bool(both(r'^JOB state running -> finished', 90, m))); live.pictures('over')
    report['captions'] = {s: re.findall(r'^JOB (?:caption|result|side).*$', log(s)[m[s]:], re.M)[-3:] for s in ALL}
    check('the_mates_won', side(a, m[a])[1] >= 55 and side(foe, m[foe])[2] >= 55 and side(foe, m[foe])[1] == 0)


def shelf(slot, name):
    """The finder open on the shelf NAME."""
    if not state(slot).startswith('open'): ds(slot, 'cmd', 'puppet.job', 'find', 'list')
    for _ in range(9):
        now = state(slot)
        if f'shelf {name},' in now: return now
        ds(slot, 'cmd', 'puppet.job', 'find', 'key', 'pgdn')
    return ''


def level():
    until(lambda: all('JOBS server policy' in log(s) for s in (0, 1)), 40, 2); goto(0, 0, 0); goto(1, 4, 6, yaw=210); time.sleep(6); m = len(log(0))
    shown = until(lambda: ' on Level 1, Newcomer' in shelf(0, 'Porters') and state(0), 60, 5); report['level_before'] = shown; check('level_one_first', bool(shown)); live.pictures('level-one')
    for i in range(6): live.http('POST', '/coop/events', dict(kind='order', key=990001 + i, value=2, party=990001 + i), token=live.tokens[0], header='X-Coop-Token')
    check('told_when_reached', bool(until(lambda: re.search(r'^PORTER Porter level 2$', log(0)[m:], re.M), 70))); live.pictures('level-two')
    after = until(lambda: ' on Level 2, Newcomer' in shelf(0, 'Porters') and state(0), 30, 5); report['level_after'] = after; check('and_on_the_card', bool(after))
    for s in (0, 1): ds(s, 'cmd', 'puppet.job', 'find', 'key', 'back')
    time.sleep(3); live.pictures('level-tag')
    check('no_level_told_twice', len(re.findall(r'^PORTER ', log(0)[m:], re.M)) == 1 and 'PORTER ' not in log(1))


def storm():
    """A world event (rule job_events, a job that grows): one signs up at its card, the other with the key as it comes near; both are taken there, it begins by itself, its camp is as large as two make it, and
    who saw it through has the points of one."""
    until(lambda: all('JOBS server policy' in log(s) for s in (0, 1)), 40, 2); on_the_server('storm'); goto(0, 200, 0, 40); goto(1, -200, 0, 40); time.sleep(6)
    seen = until(lambda: 'on Smoke storm (' in shelf(0, 'Right now') and state(0), 60, 5); report['storm_card'] = seen; live.require('on_the_list', bool(seen)); live.pictures('storm-card')
    ds(0, 'cmd', 'puppet.job', 'find', 'key', 'enter'); time.sleep(3); report['storm_signed'] = state(0); live.pictures('storm-signed')
    if state(0).startswith('open'): ds(0, 'cmd', 'puppet.job', 'find', 'key', 'back')
    asked = until(lambda: 'World event for everyone' in state(1) and state(1), 260, 4); report['storm_asked'] = asked; live.require('the_other_is_told', bool(asked)); live.pictures('storm-asked')
    check('who_signed_up_is_told', 'You are signed up' in state(0)); m = [len(log(s)) for s in (0, 1)]
    ds(1, 'cmd', 'puppet.job', 'find', 'press')
    live.require('taken_there', both(r'^JOB state loaded -> ready', 120, m)); time.sleep(4); live.pictures('storm-there')
    live.require('begins_by_itself', both(r'^JOB state held -> running', 90, m)); time.sleep(8); calls = [re.findall(r'^JOB action spawn .*spawn mule (\d+) ', log(s)[m[s]:], re.M) for s in (0, 1)]
    report['storm_calls'] = calls; check('as_large_as_two_make_it', calls == [['4'], ['4']]); live.pictures('storm-on')
    for s in (0, 1): goto(s, 4 * s, 60)
    check('seen_through', both(r'^JOB state running -> finished', 40, m)); check('its_points', bool(until(lambda: all(re.search(r'^PORTER Porter level 2$', log(s)[m[s]:], re.M) for s in (0, 1)), 70))); live.pictures('storm-over')


def three():
    """Three players: a world event that all of them sign up for is as large as three make it, and a boss of a job for a group is one and the same for all three."""
    until(lambda: all('JOBS server policy' in log(s) for s in ALL), 40, 2); on_the_server('storm')
    for s in ALL: goto(s, 200 * (s - 1), 40, 40)
    time.sleep(6); m = [len(log(s)) for s in ALL]
    for s in ALL:
        live.require('on_the_list', bool(until(lambda: re.search(r'on Smoke storm \(Sign up' + ('' if s else ', in [1-9]:'), shelf(s, 'Right now')), 300, 5))); ds(s, 'cmd', 'puppet.job', 'find', 'key', 'enter'); time.sleep(3)
        if state(s).startswith('open'): ds(s, 'cmd', 'puppet.job', 'find', 'key', 'back')
    check('three_signed_up', bool(until(lambda: '3 ' in state(0) and state(0), 40, 4))); report['three_signed'] = [state(s) for s in ALL]; live.pictures('three-signed')
    live.require('taken_there', both(r'^JOB state loaded -> ready', 300, m)); time.sleep(4); live.pictures('three-there')
    live.require('begins_by_itself', both(r'^JOB state held -> running', 120, m)); time.sleep(8); calls = [re.findall(r'^JOB action spawn .*spawn mule (\d+) ', log(s)[m[s]:], re.M) for s in ALL]
    report['three_calls'] = calls; check('as_large_as_three_make_it', calls == [['6']] * 3); live.pictures('three-on')
    for s in ALL: goto(s, 4 * s, 60)
    check('seen_through', both(r'^JOB state running -> finished', 40, m)); check('its_points', both(r'^PORTER Porter level 2$', 70, m)); live.pictures('three-over')
    for s in ALL: ds(s, 'cmd', 'puppet.job', 'unload')
    m = begin('whose', 'coop', listed=True)
    for s in ALL: goto(s, 14 * (s - 1), -6, yaw=90)
    check('boss_in_all', both(r'^SPAWNREG group \d+ \w+ ready', 60, m)); time.sleep(17); live.pictures('three-boss')
    tag = re.findall(r'^JOB (?:posted|action \S+ ->) .*?spawn titan .*? tag (\d+)', log(1)[m[1]:], re.M); ds(1, 'cmd', 'puppet.cargo', 'traplife', tag[-1] if tag else '1', '0', '64')
    lives = lambda s: re.findall(r'^TRAPSYNC traplife .*?-> (\d+)%', log(s)[m[s]:], re.M); check('one_life_for_three', bool(until(lambda: all(lives(s) and int(lives(s)[-1]) <= 65 for s in (0, 2)), 15))); report['three_lives'] = [lives(s) for s in ALL]
    ds(2, 'cmd', 'puppet.cargo', 'killgroup', 'trap', 't1'); check('beaten_for_all', both(r'^JOB state running -> finished', 30, m)); counts('three_counts', m); time.sleep(3); live.pictures('three-beaten')
    report['three_boss'] = [re.findall(r'^(?:BOSSSTATE|TRAPSYNC|KILLGROUP|JOB (?:result|warning|caption)).*$', log(s)[m[s]:], re.M)[-10:] for s in ALL]


def battle():
    """The sides of the server against each other, as a world event (docs/reference/features/factions.md, world-events.md)."""
    until(lambda: all('JOBS server policy' in log(s) for s in (0, 1)), 40, 2); ask = lambda s, call, **body: live.http('POST', '/coop/' + call, body, TOKENS[s], 'X-Coop-Job-Token'); standing = lambda s: live.http('GET', '/coop/jobs', None, TOKENS[s], 'X-Coop-Job-Token')['porters']['me']['side']['standing']
    on_the_server('battle')
    for s, side_ in ((0, 'drowned'), (1, 'mules')): ask(s, 'job-faction', faction=side_)
    had = [standing(0), standing(1)]   # (the part `sides` may have left them some)
    goto(0, 200, 0, 40); goto(1, -200, 0, 40); time.sleep(6); m = [len(log(s)) for s in (0, 1)]
    for s in (0, 1):
        live.require('on_the_list', bool(until(lambda: re.search(r'on Smoke battle \(Sign up' + ('' if s else ', in [1-9]:'), shelf(s, 'Right now')), 300, 5))); live.pictures('battle-card') if not s else None; ds(s, 'cmd', 'puppet.job', 'find', 'key', 'enter'); time.sleep(3)
        if state(s).startswith('open'): ds(s, 'cmd', 'puppet.job', 'find', 'key', 'back')
    check('both_signed_up', all(re.search(r'^FINDER world event: signs up', log(s)[m[s]:], re.M) for s in (0, 1)))
    live.require('taken_there', both(r'^JOB state loaded -> ready', 300, m)); time.sleep(3); live.pictures('battle-there')
    live.require('begins_by_itself', both(r'^JOB state held -> running', 120, m)); of = lambda s: (re.findall(r'^JOB side (\d) of 3 has (\d+), best other (\d+)', log(s)[m[s]:], re.M) or [None])[-1]
    check('each_for_the_side_they_are_on', bool(until(lambda: of(0) and of(1) and (of(0)[0], of(1)[0]) == ('2', '1'), 20))); time.sleep(3)
    check('each_begins_in_its_base', [re.findall(r'^JOBBASE (b\d): he begins', log(s)[m[s]:], re.M)[-1:] for s in (0, 1)] == [['b3'], ['b2']]); live.pictures('battle-bases')
    goto(0, 40, 0); time.sleep(9); live.pictures('battle-zone'); report['battle_sides'] = [of(0), of(1)]
    check('fought_to_the_end', both(r'^JOB state running -> finished', 90, m)); time.sleep(3); live.pictures('battle-over')
    check('its_points', bool(until(lambda: [standing(0), standing(1)] == [had[0] + 40 + 2 * (10 + 15), had[1] + 40 + 2 * 10], 40, 3))); report['battle_standing'] = [standing(0), standing(1)]
    report['battle'] = [re.findall(r'^(?:JOB (?:result|caption|side|He|They|You)|JOBBASE|FINDER world).*$', log(s)[m[s]:], re.M)[-16:] for s in (0, 1)]


def homes():
    """A home that stays in the server's world (docs/reference/features/places.md)."""
    until(lambda: all('HOMES this server keeps' in log(s) for s in (0, 1)), 60, 2); goto(0, 0, 0); goto(1, 700, 0, 40); time.sleep(8); m = [len(log(s)) for s in (0, 1)]
    said = lambda rx, seconds, s=0, at0=0: bool(until(lambda: re.search(rx, log(s)[max(m[s], at0):], re.M), seconds)); marks = lambda: [len(log(s)) for s in (0, 1)]
    cards = lambda s: [ds(s, 'cmd', 'puppet.job', 'find', 'key', k) for k in ('more', 'enter')]
    ds(0, 'cmd', 'puppet.job', 'edit', 'open', 'home'); time.sleep(2); ds(0, 'pad', 'key F6 250', 'wait 3000', 'key E 2000', 'wait 500'); live.require('home_flies', said(r'^STRANDBOX flying', 20)); time.sleep(10); live.pictures('home-draft')
    put = lambda: ds(0, 'pad', 'key P 120', 'wait 800', *(['press RIGHT 120', 'wait 250'] * 3), 'wait 1500', 'press A 150', 'wait 800')   # Publish, Try it with others, Build it together, Let it stay here
    ds(0, 'pad', 'key P 120', 'wait 800', *(['press RIGHT 120', 'wait 250'] * 3)); over(0); time.sleep(1); live.pictures('home-shelf'); ds(0, 'pad', 'press A 150', 'wait 800')
    live.require('home_sent', said(r'^HOMES sends Smoke home, 5 things, 1 left out$', 15)); live.require('home_kept', said(r'^HOMES "Smoke home" stays here now', 15)); ds(0, 'pad', 'key F6 200', 'wait 3000'); over(0); ds(0, 'cmd', 'puppet.job', 'edit', 'close')
    stands = r'^SCENERY \S+ stands: \S*/mnmd_tent_p017,'; live.require('stands_in_both', bool(both(r'^HOMES 1 of 1 here, [5-9] things', 60, m)))
    # The other goes there from the finder.
    live.require('homes_shelf', bool(until(lambda: 'on Smoke home (' in shelf(1, 'Homes'), 30, 3))); report['home_card'] = state(1); live.pictures('home-card'); ds(1, 'cmd', 'puppet.job', 'find', 'key', 'enter'); check('taken_to_it', said(r'^HOMES to p\d+ Smoke home', 10, 1))
    check('tent_in_both', all(said(stands, 40, s) for s in (0, 1))); check('somebody_lives_there', bool(both(r'^PEOPLE [1-9]\d* of \d+ shown', 40, m))); goto(0, 9, 4, .6); goto(1, 6.2, 10.2, .6); time.sleep(8); live.pictures('home-both')
    ds(1, 'pad', 'key J 150'); live.require('talks_without_a_job', said(r'^PEOPLE he talks to p\d+/h5', 8, 1)); time.sleep(2.2); live.pictures('home-talk'); ds(1, 'pad', 'key ENTER 120', 'wait 2400', 'key ENTER 120'); check('heard_out', said(r'^PEOPLE p\d+/h5 was heard out', 10, 1))
    check('no_enemies_of_it', not re.search(r'^SPAWNREG group \d+ mule ready', log(1)[m[1]:], re.M))
    # Not in his game any more, and in it again.
    k = marks(); live.require('homes_shelf_again', bool(shelf(1, 'Homes'))); cards(1); check('hidden_for_him', said(r'^HOMES 0 of 1 here', 15, 1, k[1])); ds(1, 'cmd', 'puppet.job', 'find', 'key', 'back'); time.sleep(5); live.pictures('home-hidden'); check('not_for_the_other', not re.search(r'^HOMES 0 of', log(0)[k[0]:], re.M))
    k = marks(); live.require('homes_shelf_third', bool(shelf(1, 'Homes'))); cards(1); check('shown_again', said(r'^HOMES 1 of 1 here', 15, 1, k[1]))
    if state(1).startswith('open'): ds(1, 'cmd', 'puppet.job', 'find', 'key', 'back')
    # Changed by whoever made it.
    k = marks(); live.require('his_shelf', bool(shelf(0, 'Homes'))); cards(0); live.require('opened_to_change', said(r'^HOMES 0 of 1 here', 25, 0, k[0]) and said(r'^STRANDBOX flying', 25, 0, k[0])); time.sleep(8); live.pictures('home-change')
    ds(0, 'cmd', 'puppet.job', 'edit', 'put', 'scenery:mnmd_tent_p017', f'{X - 30:g}', f'{Z - 1:g}', f'{Y + 4:g}', '90'); time.sleep(1); ds(0, 'cmd', 'puppet.job', 'edit', 'sel', 'none'); put()
    live.require('sent_again', said(r'^HOMES sends Smoke home, 6 things, 0 left out, in the place of p\d+$', 15, 0, k[0])); check('the_other_has_the_new_one', said(r'^HOMES 1 of 1 here, [6-9] things', 50, 1, k[1])); time.sleep(6); live.pictures('home-new')
    ds(0, 'pad', 'key F6 200', 'wait 3000'); over(0); ds(0, 'cmd', 'puppet.job', 'edit', 'close'); check('his_own_again', said(r'^HOMES 1 of 1 here, [6-9] things', 30, 0, k[0]))
    # Taken down.
    k = marks(); live.require('his_shelf_again', bool(shelf(0, 'Homes'))); ds(0, 'cmd', 'puppet.job', 'find', 'key', 'more'); ds(0, 'cmd', 'puppet.job', 'find', 'key', 'right'); ds(0, 'cmd', 'puppet.job', 'find', 'key', 'enter')
    check('gone_in_both', bool(both(r'^HOMES 0 of 0 here', 50, k))); time.sleep(6); live.pictures('home-gone'); report['homes'] = [re.findall(r'^HOMES .*$', log(s)[m[s]:], re.M)[-30:] for s in (0, 1)]


def doors():
    """Portals that stay in a home and in the hub: a pair leads through the home, one alone to the hub, and one there to somebody's home."""
    until(lambda: all('HOMES this server keeps' in log(s) for s in (0, 1)), 60, 2); goto(0, 6, 2); goto(1, 8, -4); [ds(s, 'pad', 'key C 200', 'wait 4000', 'key C 200', 'wait 4000') for s in (0, 1)]; time.sleep(6); m = [len(log(s)) for s in (0, 1)]; ask = lambda call, **body: live.http('POST', '/coop/' + call, body, TOKENS[0], 'X-Coop-Job-Token')
    said = lambda rx, seconds, s=0, at0=0: bool(until(lambda: re.search(rx, log(s)[max(m[s], at0):], re.M), seconds)); walk = lambda s=0: ds(s, 'pad', 'key W 2600', 'wait 60')
    def grounded(doc):   # each thing on the ground that is there, as whoever builds it puts it
        doc = json.loads(json.dumps(doc))
        for o in [doc['start'], *doc['objects']]:
            k = len(log(0)); ds(0, 'cmd', 'puppet.cargo', 'groundz', f"{o['at'][0]:g}", f"{o['at'][2]:g}"); got = until(lambda: re.findall(r'^GROUNDZ \S+ \S+ (-?[\d.]+)', log(0)[k:], re.M), 6); live.require('ground_of_the_places', bool(got)); o['at'][1] = float(got[-1])
        return doc
    home = ask('place-put', job=grounded(JOBS['gates'])); time.sleep(6)   # one place in five seconds (world/places.h PlaceEveryMs)
    meet = ask('place-put', job=grounded(JOBS['meeting']), hub=True); report['doors_places'] = [home, meet]; live.require('doors_stand', bool(home.get('id')) and bool(meet.get('id')) and bool(both(r'^PARTY [34] portals in the places here', 60, m)))
    exact(0, -4, -6, 300); exact(1, 9, -28, 20); time.sleep(6); live.pictures('doors-home')
    exact(0, -10, 0, 270); time.sleep(2); k = len(log(0)); walk(); check('through_the_home', said(r'^PARTY through portal p\d+/in out of p\d+/out', 8, 0, k)); time.sleep(3); live.pictures('doors-out')
    exact(0, 16, -25, 0); time.sleep(3); live.pictures('doors-alone'); k = len(log(0)); walk(); check('on_to_the_hub', said(r'^PARTY through portal p\d+/on to another place\nHOMES to p\d+ Smoke meeting', 8, 0, k) and said(r'^FINDER he stands there', 25, 0, k)); time.sleep(8); live.pictures('doors-hub')
    exact(0, 0, -302, 0); time.sleep(3); live.pictures('doors-hub-gate'); k = len(log(0)); walk(); check('and_to_a_home', said(r'^HOMES to p\d+ Smoke gates', 8, 0, k) and said(r'^FINDER he stands there', 25, 0, k)); time.sleep(4); live.pictures('doors-again')
    for p in (home, meet): ask('place-remove', id=p['id'])
    check('doors_gone', bool(both(r'^HOMES 0 of 0 here', 50, m))); report['doors'] = [re.findall(r'^(?:PARTY|HOMES|FINDER he) .*$', log(s)[m[s]:], re.M)[-30:] for s in (0, 1)]


def ready():
    """What comes with a server (docs/hosting/ready-world.md): jobs by OpenStrand on the shelves, an event to sign up for, and the hub in both games."""
    until(lambda: all('HOMES this server keeps' in log(s) for s in (0, 1)), 60, 2); got = live.http('GET', '/coop/jobs', None, TOKENS[0], 'X-Coop-Job-Token'); jobs = [j for j in got['jobs'] if j.get('by') == 'OpenStrand' or str(j.get('id', '')).startswith('ready')]
    report['ready_jobs'] = [(j['id'], j['name'], j.get('faction'), j.get('locked')) for j in jobs]; check('quest_lines_for_three', {j.get('faction') for j in jobs} >= {'bridges', 'mules', 'drowned'}); check('a_side_has_its_own', sum(j.get('locked') == 'faction' for j in jobs) == 9)
    live.require('on_the_shelf', bool(shelf(0, 'Everything'))); time.sleep(2); report['ready_shelf'] = state(0); live.pictures('ready-everything')
    event = until(lambda: '(Sign up' in shelf(0, 'Right now') and state(0), 300, 5); report['ready_event'] = event; check('an_event_by_itself', bool(event)); check('one_for_everybody', bool(event and re.search(r'on (MULE storm|Night of the whale|The titan.s guard) \(Sign up', event))); live.pictures('ready-event')
    m = [len(log(s)) for s in (0, 1)]
    for s in (0, 1):
        live.require('the_hub_is_there', bool(until(lambda: 'on The meeting place (' in shelf(s, 'Homes'), 40, 3))); ds(s, 'cmd', 'puppet.job', 'find', 'key', 'enter'); time.sleep(1)
        if state(s).startswith('open'): ds(s, 'cmd', 'puppet.job', 'find', 'key', 'back')
    check('it_stands_in_both', both(r'^HOMES 1 of 1 here, \d+ things', 60, [0, 0])); check('somebody_is_there', both(r'^PEOPLE [1-9]\d* of \d+ shown', 60, m)); time.sleep(10); live.pictures('ready-hub')
    report['ready'] = [re.findall(r'^(?:HOMES|FINDER|PEOPLE \d+ of) .*$', log(s)[m[s]:], re.M)[-20:] for s in (0, 1)]


def sides():
    """A side to play for, and a quest line (docs/reference/features/factions.md)."""
    until(lambda: all('JOBS server policy' in log(s) for s in (0, 1)), 40, 2); goto(0, 0, 0); goto(1, 5, 4, yaw=210); time.sleep(6); enter = lambda s: ds(s, 'cmd', 'puppet.job', 'find', 'key', 'enter')
    first = on_the_server('errand'); JOBS['sequel']['after'] = first; write_jobs(); at0 = time.time()
    live.require('porters_shelf', bool(until(lambda: 'shelf Porters, ' in shelf(1, 'Porters') and '0 cards' not in state(1), 60, 5)))
    for _ in range(2): ds(1, 'cmd', 'puppet.job', 'find', 'key', 'right')
    report['side_card'] = state(1); check('a_card_for_each', 'on MULEs (Join' in state(1)); live.pictures('sides-cards'); k = len(log(1)); enter(1)
    live.require('joined', bool(until(lambda: re.search(r'^FINDER side: 200', log(1)[k:], re.M), 15))); time.sleep(4); live.pictures('sides-joined'); ds(1, 'cmd', 'puppet.job', 'find', 'key', 'back')
    mine_ = lambda: live.http('GET', '/coop/jobs', None, TOKENS[1], 'X-Coop-Job-Token'); check('kept_by_the_server', mine_()['porters']['me']['side']['faction'] == 'mules')
    time.sleep(max(0, 64 - (time.time() - at0))); second = on_the_server('sequel'); rows = {r['id']: r for r in mine_()['jobs']}; check('closed_until_then', rows[second].get('locked') == 'after' and rows[second].get('after_name') == 'Smoke errand'); time.sleep(50)
    live.require('all_of_them', bool(shelf(1, 'Everything'))); report['closed_card'] = [state(1), (ds(1, 'cmd', 'puppet.job', 'find', 'key', 'right'), state(1))[1]]; live.pictures('sides-closed'); ds(1, 'cmd', 'puppet.job', 'find', 'key', 'back')
    # The first part, by the second player alone: the next one opens, and is what the key offers.
    m = len(log(1)); ds(1, 'cmd', 'puppet.job', 'find', 'press'); ds(1, 'cmd', 'puppet.job', 'find', 'type', 'errand'); time.sleep(1); enter(1); live.require('fetched', bool(until(lambda: re.search(r'^JOB state loaded -> ready', log(1)[m:], re.M), 40))); ds(1, 'cmd', 'puppet.job', 'go')
    live.require('begun', bool(until(lambda: re.search(r'^JOB state held -> running', log(1)[m:], re.M), 40))); goto(1, 40, 0); live.require('done', bool(until(lambda: re.search(r'^JOB state running -> finished', log(1)[m:], re.M), 40)))
    check('told_it_is_open', bool(until(lambda: re.search(r'^PORTER Open now: Smoke sequel$', log(1)[m:], re.M), 30))); check('offered_next', bool(until(lambda: 'Next: Smoke sequel' in state(1), 20, 2))); live.pictures('sides-next')
    # What everybody does together: the errand counts for the goal of the week, on the card after the sides.
    live.require('porters_again', bool(shelf(1, 'Porters')))
    for k in ('down', 'right', 'right', 'right'):   # (it is in the second row; right from the end of a row is the next shelf)
        if 'on Everyone together' in state(1): break
        ds(1, 'cmd', 'puppet.job', 'find', 'key', k)
    time.sleep(1); report['goal_card'] = state(1); check('goal_of_the_week', bool(re.search(r'on Everyone together \(Find a job, [1-9]\d* %', state(1)))); live.pictures('sides-goal'); ds(1, 'cmd', 'puppet.job', 'find', 'key', 'back')
    me = mine_()['porters']['me']['side']; report['side'] = me; check('points_for_the_side', me['standing'] == 10); m = len(log(1)); ds(1, 'cmd', 'puppet.job', 'find', 'press'); time.sleep(1); report['next_card'] = state(1); live.pictures('sides-next-card')
    goto(1, 0, 0); time.sleep(4); enter(1) if state(1).startswith('open') else None; check('and_it_can_be_played', bool(until(lambda: re.search(r'^JOB state loaded -> ready', log(1)[m:], re.M), 60))); ds(1, 'cmd', 'puppet.job', 'unload'); goto(0, -6, 0, .6, 90); goto(1, 0, 1, .6, 90); time.sleep(12); live.pictures('sides-tag')


def crewhome():
    """A home its maker opens to the crew: the other changes it in the Strandbox, both see it, and its maker brings back what was there."""
    until(lambda: all('HOMES this server keeps' in log(s) for s in (0, 1)), 60, 2); goto(0, 6, 2); goto(1, 8, -4); time.sleep(6); m = [len(log(s)) for s in (0, 1)]; key = lambda s, *ks: [ds(s, 'cmd', 'puppet.job', 'find', 'key', k) for k in ks]
    said = lambda rx, seconds, s, at0=0: bool(until(lambda: re.search(rx, log(s)[max(m[s], at0):], re.M), seconds)); marks = lambda: [len(log(s)) for s in (0, 1)]; ask = lambda s, call, **body: live.http('POST', '/coop/' + call, body, TOKENS[s], 'X-Coop-Job-Token')
    made = ask(0, 'job-crew', do='make', name='Homebuilders'); report['crewhome_crew'] = made; mine = live.http('GET', '/coop/jobs', None, TOKENS[0], 'X-Coop-Job-Token')['crews']['mine']; ask(1, 'job-crew', do='join', id=mine['id'])
    place = ask(0, 'place-put', job=JOBS['home']); report['crewhome_place'] = place.get('id'); live.require('crewhome_stands', bool(both(r'^HOMES 1 of 1 here, [5-9] things', 60, m)))
    card = lambda s, words: until(lambda: words in shelf(s, 'Homes'), 45, 4)
    live.require('crewhome_card', bool(card(0, 'on Smoke home ('))); key(0, 'more', 'right'); report['crewhome_choices'] = state(0); live.pictures('crewhome-open'); key(0, 'enter'); live.require('opened_to_them', said(r'^HOMES Your crew may build on it now', 15, 0)); key(0, 'back')
    who = lambda s: [p for p in live.http('GET', '/coop/places', None, TOKENS[s], 'X-Coop-Job-Token')['places'] if p['id'] == place['id']][0]; check('the_other_may', who(1).get('may') is True and not who(1)['mine'])
    # The other builds on.
    time.sleep(25); k = marks(); live.require('crewhome_other_card', bool(card(1, 'on Smoke home ('))); report['crewhome_text'] = state(1); live.pictures('crewhome-card'); key(1, 'more', 'enter'); live.require('opened_by_the_other', said(r'^STRANDBOX flying', 30, 1, k[1])); time.sleep(7)
    ds(1, 'cmd', 'puppet.job', 'edit', 'put', 'scenery:mnmd_tent_p017', f'{X - 30:g}', f'{Z - 1:g}', f'{Y + 4:g}', '90'); time.sleep(1); ds(1, 'cmd', 'puppet.job', 'edit', 'sel', 'none'); ds(1, 'pad', 'key P 120', 'wait 800', *(['press RIGHT 120', 'wait 250'] * 3)); over(1); time.sleep(1); live.pictures('crewhome-shelf'); ds(1, 'pad', 'press A 150', 'wait 800')
    live.require('sent_by_the_other', said(r'^HOMES sends Smoke home, 6 things, 0 left out, in the place of p\d+$', 15, 1, k[1])); check('its_maker_sees_it', said(r'^HOMES 1 of 1 here, [6-9] things', 50, 0, k[0])); ds(1, 'pad', 'key F6 200', 'wait 3000'); over(1); ds(1, 'cmd', 'puppet.job', 'edit', 'close'); now = who(0); check('says_who_did', bool(now.get('last')) and now['mine'])
    # And back.
    k = marks(); live.require('crewhome_card_again', bool(card(0, 'on Smoke home ('))); live.pictures('crewhome-last'); key(0, 'more', 'right'); report['crewhome_back'] = state(0); live.pictures('crewhome-back'); key(0, 'enter'); check('as_it_was', said(r'^HOMES It stands there as you left it', 15, 0, k[0]) and len(live.http('GET', '/coop/place?id=' + place['id'])['job']['objects']) == 5)
    check('back_in_both', bool(both(r'^HOMES 1 of 1 here, 5 things', 50, k))); report['crewhome'] = [re.findall(r'^(?:HOMES|FINDER) .*$', log(s)[m[s]:], re.M)[-24:] for s in (0, 1)]
    for s in (0, 1):
        if state(s).startswith('open'): key(s, 'back')
    ask(0, 'place-remove', id=place['id']); [ask(s, 'job-crew', do='leave') for s in (1, 0)]


def crews():
    """A crew begun, joined and worked for (docs/reference/features/crews.md)."""
    until(lambda: all('JOBS server policy' in log(s) for s in (0, 1)), 40, 2); goto(0, 0, 0); goto(1, 5, 4, yaw=210); time.sleep(6); key = lambda s, k: ds(s, 'cmd', 'puppet.job', 'find', 'key', k)
    told = lambda s, m, rx, seconds=20: bool(until(lambda: re.search(rx, log(s)[m:], re.M), seconds)); view = lambda s: live.http('GET', '/coop/jobs', None, TOKENS[s], 'X-Coop-Job-Token')
    known = {j['name'] for j in view(0)['jobs']}; task = 'sequel' if 'Smoke sequel' in known else 'errand'   # the one the part `sides` leaves undone: a job counts once a day
    if task == 'errand' and 'Smoke errand' not in known: on_the_server('errand')
    live.require('crews_shelf', bool(until(lambda: 'shelf Crews, ' in shelf(0, 'Crews'), 60, 5))); check('nobody_has_one', 'on Begin a crew' in state(0)); live.pictures('crews-none'); key(0, 'enter')
    ds(0, 'cmd', 'puppet.job', 'find', 'type', 'Nightowls'); time.sleep(1); live.pictures('crews-name'); m = [len(log(s)) for s in (0, 1)]; key(0, 'enter'); live.require('begun_a_crew', told(0, m[0], r'^FINDER crew: 200')); time.sleep(3); live.pictures('crews-mine')
    mine = view(0)['crews']['mine']; report['crew'] = mine; check('kept_with_its_mark', mine['name'] == 'Nightowls' and mine['mark'] == 'NGH' and mine['leads'] and len(mine['members']) == 1)
    # Everybody here is without an account of their own, so "Who is here" is empty (its card asks the same of the server).
    other = [x['id'] for x in view(0)['porters']['here'] if x['id'] != mine['members'][0]['id']]; live.require('sees_the_other', len(other) == 1); m = [len(log(s)) for s in (0, 1)]
    sent = live.http('POST', '/coop/job-crew', {'do': 'invite', 'who': other[0]}, TOKENS[0], 'X-Coop-Job-Token'); report['asked'] = sent; live.require('asked_along', 'mine' in sent); key(0, 'back')
    live.require('told_of_it', told(1, m[1], r'^PORTER .* asks you into the crew Nightowls', 90)); live.pictures('crews-told'); live.require('card_right_now', 'on Nightowls (Join' in shelf(1, 'Right now')); live.pictures('crews-invited'); m = [len(log(s)) for s in (0, 1)]; key(1, 'enter')
    live.require('joined_the_crew', told(1, m[1], r'^FINDER crew: 200')); time.sleep(3); live.pictures('crews-joined'); key(1, 'back')
    # Its mark on both names, and a job done for it.
    check('both_have_the_mark', bool(until(lambda: [x.get('crew') for x in view(0)['porters']['here']] == ['NGH', 'NGH'], 30, 2))); goto(0, -6, 0, .6, 90); goto(1, 0, 1, .6, 90); time.sleep(50); live.pictures('crews-tag')
    m = len(log(1)); ds(1, 'cmd', 'puppet.job', 'find', 'press'); ds(1, 'cmd', 'puppet.job', 'find', 'type', task); time.sleep(1); key(1, 'enter'); live.require('crew_fetched', told(1, m, r'^JOB state loaded -> ready', 40)); ds(1, 'cmd', 'puppet.job', 'go')
    live.require('crew_begun', told(1, m, r'^JOB state held -> running', 40)); goto(1, 40, 0); live.require('crew_done', told(1, m, r'^JOB state running -> finished', 40)); check('counts_for_the_crew', bool(until(lambda: view(0)['crews']['mine']['points'] == 10, 20, 2)))
    if 'sides' in PARTS:   # two jobs done there for the MULEs, and nobody else did any: it is theirs
        land = lambda: view(0)['week']['lands']; check('their_land', bool(until(lambda: [(l['id'], l['side'], l['points']) for l in land()] == [('junk', 'mules', 20)], 20, 2))); report['land'] = land()
        check('told_whose_land', bool(until(lambda: 'Junk Dealer - Held by MULEs' in state(0), 60, 1))); live.pictures('land-told'); shelf(0, 'Porters'); ds(0, 'cmd', 'puppet.job', 'find', 'key', 'right'); live.pictures('land-side')
        report['land_card'] = [state(0) for _ in range(3) if not ds(0, 'cmd', 'puppet.job', 'find', 'key', 'right') or True]; key(0, 'back')
    shelf(0, 'Crews'); report['crew_card'] = state(0); live.pictures('crews-points'); key(0, 'back'); m = len(log(1)); shelf(1, 'Crews'); key(1, 'more'); time.sleep(.5); key(1, 'enter'); check('left_it', told(1, m, r'^FINDER crew: 200') and bool(until(lambda: len(view(0)['crews']['mine']['members']) == 1, 10, 1)))
    if state(1).startswith('open'): key(1, 'back')


def passers():
    """People on the way (docs/reference/features/passers.md)."""
    def path(s, xs, y):
        out = []
        for x in xs: k = len(log(s)); ds(s, 'cmd', 'puppet.cargo', 'groundz', f'{X + x:g}', f'{Y + y:g}'); z = until(lambda: re.findall(r'^GROUNDZ \S+ \S+ (-?[\d.]+)', log(s)[k:], re.M), 5); out.append([X + x, float(z[-1]) if z else Z, Y + y])
        return out
    ways = lambda: {w['id']: w['points'] for w in live.http('GET', f'/coop/walks?x={X:g}&z={Y:g}&region=0')['walks']}
    def there(p): return next((k for k, w in ways().items() if min(math.dist(w[0][::2], q[::2]) for q in (p[0], p[-1])) < 2), None)   # the one that is kept, also from an earlier run
    def level(s, xs, sides):   # no cliff in it: somebody has to be able to walk it
        return min((path(s, xs, y) for y in sides), key=lambda p: max(abs(a[1] - b[1]) for a, b in zip(p, p[1:])))
    # Another path further off, at whose ends somebody can wait for a parcel.
    goto(1, -340, 0, 40); time.sleep(8); far = level(1, range(-420, -259, 10), (24, -40, 90, 0)); report['second_way'] = far
    live.http('POST', '/coop/walk-put', dict(region=0, points=far), TOKENS[1], 'X-Coop-Job-Token'); check('second_path', bool(there(far)))
    def across(s, ys, sides):   # the same along the other axis
        out = []
        for x in sides:
            p = []
            for y in ys: k = len(log(s)); ds(s, 'cmd', 'puppet.cargo', 'groundz', f'{X + x:g}', f'{Y + y:g}'); z = until(lambda: re.findall(r'^GROUNDZ \S+ \S+ (-?[\d.]+)', log(s)[k:], re.M), 5); p.append([X + x, float(z[-1]) if z else Z, Y + y])
            out.append(p)
        return min(out, key=lambda p: max(abs(a[1] - b[1]) for a, b in zip(p, p[1:])))
    steep = lambda p: max(abs(a[1] - b[1]) for a, b in zip(p, p[1:])); way = min((level(0, range(-70, 87, 12), (-23, -10, 0)), across(0, range(-130, 27, 12), (-60, -40, -20, 0, 20)), across(0, range(-60, 97, 12), (-60, -40, -20, 0))), key=steep); report['passers_way'] = way; report['passers_steepest'] = steep(way)
    live.http('POST', '/coop/walk-put', dict(region=0, points=way), TOKENS[0], 'X-Coop-Job-Token'); live.require('path_kept', bool(there(way))); who = there(way) + '/p'
    live.require('path_known_in_both', bool(both(r'^PASSERS [1-9]\d* paths near him', 150, [0, 0]))); goto(0, -20, 0, .6); goto(1, 20, 0, .6)
    live.require('somebody_walks_in_both', bool(until(lambda: all(folk(s, who) and folk(s, who)[3] for s in (0, 1)), 40, 2))); seen = []
    for _ in range(8): a, b = folk(0, who), folk(1, who); seen.append((a[:3], b[:3], round(math.hypot(a[0] - b[0], a[1] - b[1]), 2))); time.sleep(4)
    report['passers_seen'] = seen; check('at_the_same_place', max(x[2] for x in seen) < 3.5); check('they_walk', math.dist(seen[0][0][:2], seen[-1][0][:2]) > 8 or math.dist(seen[2][0][:2], seen[5][0][:2]) > 8)
    for s in (0, 1): ds(s, 'pad', 'key C 200', 'wait 4000', 'key C 200', 'wait 4000')   # a Sam nobody plays sits down and falls asleep
    over(0); over(1); goto(1, 20, 0, .6); time.sleep(2)
    def before_him():
        a = folk(1, who); b = (time.sleep(1), folk(1, who))[1]; l = math.hypot(b[0] - a[0], b[1] - a[1]) or 1; ahead = [(b[i] - a[i]) / l * 5 for i in (0, 1)]
        stand(1, b[0] + ahead[0] - X, b[1] + ahead[1] - Y); goto(0, b[0] - X + 6, b[1] - Y - 7, .8); to = [b[i] + ahead[i] for i in (0, 1)]
        report.setdefault('met_at', []).append(until(lambda: (lambda p: p and math.dist(p[:2], to) < 2.2 and round(math.dist(p[:2], to), 2))(folk(1, who)), 9, .25))   # they come to him at their own pace
    before_him(); live.pictures('passers-meet'); m = [len(log(s)) for s in (0, 1)]
    ds(1, 'pad', 'key J 150'); check('he_talks', bool(until(lambda: re.search(r'^PEOPLE he talks to ' + who, log(1)[m[1]:], re.M), 8))); time.sleep(2.2); live.pictures('passers-talk')
    ds(1, 'pad', 'key ENTER 120', 'wait 2400', 'key ENTER 120', 'wait 2400'); over(1); live.pictures('passers-asked'); ds(1, 'pad', 'key 1 120', 'wait 1500'); over(1)
    if not state(1).startswith('open'): ds(1, 'pad', 'key ENTER 120', 'wait 1500'); over(1)
    check('the_list_opens', state(1).startswith('open')); live.pictures('passers-list')
    if state(1).startswith('open'): ds(1, 'cmd', 'puppet.job', 'find', 'key', 'back')
    # Something to take along: the crate is on his back, somebody waits for it, and it is a delivery more.
    before_him(); m = [len(log(s)) for s in (0, 1)]; ds(1, 'pad', 'key J 150', 'wait 2400'); over(1)
    for _ in range(4):   # one to three lines, then what one can say to them
        if re.search(r'^PEOPLE \S+ was heard out', log(1)[m[1]:], re.M): break
        ds(1, 'pad', 'key 2 120', 'wait 900'); over(1)
        if not re.search(r'^PEOPLE \S+ was heard out', log(1)[m[1]:], re.M): live.pictures('passers-asks'); ds(1, 'pad', 'key ENTER 120', 'wait 2400'); over(1)
    took = until(lambda: re.search(r'^FAVOUR from (\S+) to (\S+), (\d+) m', log(1)[m[1]:], re.M), 10); check('takes_it_along', bool(took))
    if took:
        check('it_begins', bool(until(lambda: re.search(r'^JOB state held -> running', log(1)[m[1]:], re.M), 40))); time.sleep(8); live.pictures('passers-parcel')
        to = took.group(2); report['favour'] = took.group(0); end = ways()[to[:-1]][0 if to[-1] == 'a' else -1]
        stand(1, end[0] - X, end[2] - Y - 1.8); time.sleep(10); live.pictures('passers-waits'); ds(1, 'pad', 'key J 150', 'wait 2400', 'key ENTER 120', 'wait 2400', 'key ENTER 120', 'wait 1500'); over(1); live.pictures('passers-thanks')
        check('brought', bool(until(lambda: re.search(r'^FAVOUR done', log(1)[m[1]:], re.M), 20))); check('server_counts_it', bool(until(lambda: re.search(r'^FAVOUR server: 200', log(1)[m[1]:], re.M), 10))); report['favour_lines'] = re.findall(r'^(?:FAVOUR|JOB (?!posted|digest)).*$', log(1)[m[1]:], re.M)[-30:]; ds(1, 'cmd', 'puppet.job', 'unload')
    # His own way.
    stand(0, -60, -10); time.sleep(3); ds(0, 'pad', 'key C 200', 'wait 3000', 'key W 3000'); over(0); time.sleep(1); m = len(log(0)); went = []
    feet = lambda: (ds(0, 'cmd', 'puppet.wild', 'trace', '300'), time.sleep(.8), [round(float(v)) for v in (re.findall(r'^WILD sam (\S+) (\S+) (\S+) phase', log(0)[m:], re.M) or [(0, 0, 0)])[-1]])[2]
    ds(0, 'pad', *['key W 19000', 'wait 60'] * 6)
    for i in range(11): time.sleep(10); went.append((lambda: (live.pictures('passers-walks') if i == 3 else None, feet())[1])())
    report['he_went'] = went; over(0, 100); got = until(lambda: re.findall(r'^PASSERS he walked a path of (\d+) m, (\d+) points', log(0)[m:], re.M), 60, 2)
    report['his_way'] = got or folk(0, who); check('his_own_way_becomes_a_path', bool(got)); time.sleep(6); report['walks'] = len(live.http('GET', f'/coop/walks?x={X:g}&z={Y:g}&region=0')['walks']); check('the_server_has_both', report['walks'] >= 2)


def tidy(stopped):
    """After every part, and one that stopped in the middle: nobody flies or looks into a list, nothing is loaded, the pads are let go."""
    if not live.alive(): raise SystemExit('a game is gone')
    for s in ALL:
        over(s); ds(s, 'cmd', 'puppet.job', 'abandon'); ds(s, 'cmd', 'puppet.job', 'edit', 'close'); ds(s, 'cmd', 'puppet.flycam', 'off')
        get_off(s)
        if state(s).startswith('open'): ds(s, 'cmd', 'puppet.job', 'find', 'key', 'back')
        ds(s, 'cmd', 'puppet.job', 'unload')
        if stopped: goto(s, 4 * s, 4 * s)
    if stopped: time.sleep(8)


try:
    on = lambda rule, *parts: ('--policy-set', rule) if set(parts) & AS else ()
    live.setup(configure, ('--host-account', ACCOUNTS[0], '--policy-set', 'job_events=0', *(() if 'ready' in AS else ('--policy-set', 'ready_world=off')), *on('job_actions=enemies', 'limits'), *on('open_play=on', 'limits'), *on('hostile=on', 'shoot', 'online', 'find', 'publish', 'events', 'trial', 'under', 'change'), *on('open_play=on', 'level', 'storm', 'three', 'battle', 'homes', 'crewhome', 'doors', 'passers', 'sides', 'crews', 'ready', 'find', 'publish', 'events', 'trial', 'under', 'change', 'best', 'crates'), *on('job_events=2', 'events'), *on('job_events=4', 'storm', 'three', 'battle', 'ready'), *on('powers=on', 'powers')), before_launch=write_jobs)
    for slot in ALL: ds(slot, 'cmd', 'puppet.ride', 'on')
    time.sleep(3)
    for part in PARTS:
        try: globals()[part]()
        except RuntimeError as e:   # a check this part could not go on without (it counts as failed): the others are run all the same
            report.setdefault('stopped', {})[part] = str(e); live.pictures('stopped-' + part)
        tidy(part in report.get('stopped', {}))
        for s in ALL: check(f'{part}_s{s}_lives', bool(until(lambda: re.findall(r'^VITALS known=1 dead=(\d)', log(s), re.M)[-1:] != ['1'], 40)))   # whoever lies dead spoils the next part
    check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    try: report['job_lines'] = [[l for l in log(s).splitlines() if l.startswith(('JOB', 'STAGE', 'VEHICLEBODY')) and ' sample:' not in l][-60:] for s in ALL]
    except Exception: pass
    runtime.cleanup(mods, originals, check)
    live.finish()
