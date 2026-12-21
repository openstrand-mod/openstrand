#!/usr/bin/env python3
"""Players drawn as other characters move in every frame, like the game around them: no jerking, no second backpack.

Usage: smooth_smoke.py TAG [--dry|--plan] (dskit smoke smooth TAG).

Two group-play copies (ep3-28h, standard group setup) at their real frame rate; s0 plays as Fragile, s1 as plain Sam, with cargo. Both run in
circles at the same time while a reader takes the places of everything from memory, many thousand times a second (kit/smooth_read.py), so a
movement in every frame and one in every third frame are told apart by count, not by eye (kit/smooth_rules.py).

Stages:
 place     both copies load the save at the same spot, one body inside the other, on a walkway where the camera can face a railing
           (movement follows the camera): both go to open ground at Lake Knot (1145,295,165, `puppet.ride goto`), and s1 is set down
           3 m to s0's right, facing his way, so the same circle keeps them 3 m apart. Each place is reported.
 bodies    s0 draws its own player as Fragile and the other player as Sam, s1 the other player as Fragile (the mod logs), with the cases on
           both backs.
 own       in s0, per frame: the player's own character, the backpack on it and every case move as often as the hidden Sam (90 %),
           the character is at most 2.5 frames behind him, pack and cases do not swing against him, and Sam's own backpack is hidden
           again in every frame (else it floats beside the copy).
 other     in each copy, per frame: the other player's body (Sam in s0, the character in s1), its backpack and its cases move in as many
           frames as the copy draws.
           A picture of each copy is taken while they run (for the record, not judged).
 clean     all copies alive, no crash record (the standard ending).
A copy that draws fewer than 40 frames a second FAILS as `too slow to tell`: the mod's tick runs about 20 times a second, and at that frame
rate a body moved only by the tick looks smooth. So does a player who did not run, and one who fell under his load says nothing (his backpack
nearer to him than 0.8 m). One more sample is taken then; never when something jerked.
"""
from feature_smoke import entry
entry('smooth', __doc__, __file__)
import json
import math
import os
import re
import subprocess
import sys
import time
import traceback
from concurrent.futures import ThreadPoolExecutor
from group_live import Live, until
import smooth_rules as rules

live = Live('smooth', sys.argv[1], 48097)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log

PICKS = ('fragile', 'sam')   # s1 is the other player drawn as Sam (s0) and the one who sees a character (s1)
SECONDS = 4
OTHER = (202, 201)   # the other copy's player id, as each copy sees it
OPEN_AT = (1145.0, 295.0, 165.0)   # open ground at Lake Knot (vehdrive_smoke's and the jobs smoke's)


def configure(c, slot):
    c.update(my_character=PICKS[slot], self_character=True, show_characters=True, character_gear=True, others_gear=True, others_carry=4,
             partner_animation=True, partner_skeleton=True)


def other(slot, text):
    return rules.sam_body(text) if PICKS[1 - slot] == 'sam' else rules.other(text, OTHER[slot])


def ready(slot):
    """The copy draws its own character with its cases (plain Sam: the game's own, nothing logged) and the other player with theirs."""
    text = log(slot)
    own = PICKS[slot] == 'sam' or bool(rules.body(text) and rules.cases(text))
    return bool(own and other(slot, text) and rules.cases(text, OTHER[slot]))


def rider(slot):
    return runtime.reader(slot, 'vehicles2_read.py', 'rider')


def where(name):
    """Each copy's porter place (game axes, metres), into the report under NAME: where a player stood when he did not run."""
    out = []
    for slot in (0, 1):
        try:
            out.append([round(v, 2) for v in rider(slot)['pos']])
        except Exception as e:
            out.append('unread: ' + str(e)[-120:])
    report.setdefault('where', {})[name] = out


def beside(pos, rot, metres):
    """(x, y, z, heading degrees): METRES to the right of a porter at POS with rotation ROT (rows right, forward, up), facing his way."""
    right, forward = rot[0:3], rot[3:6]
    return (pos[0] + right[0] * metres, pos[1] + right[1] * metres, pos[2], math.degrees(math.atan2(forward[1], forward[0])))


def goto(slot, at):
    """puppet.ride goto (the game's own teleport, onto the ground), asked again while the game refuses it; True when done."""
    for _ in range(4):
        mark = len(log(slot))
        ds(slot, 'cmd', 'puppet.ride', 'goto', *(f'{v:g}' for v in at))
        answer = until(lambda: re.search(r'^RIDE goto (done|refused)', log(slot)[mark:], re.M), 60, 0.5)
        if answer and answer.group(1) == 'done':
            return True
        time.sleep(5)
    return False


def place():
    """Both copies load the save at the same spot, one body inside the other, on a walkway where the camera can face a railing 2 m
    away (movement follows the camera): both go to open ground, and s1 is set down 3 m to s0's right, facing his way, so running
    the same circle keeps them 3 m apart."""
    where('start')
    check('both_on_open_ground', all(goto(slot, OPEN_AT) for slot in (0, 1)))
    time.sleep(6)
    s0 = rider(0)
    x, y, z, heading = beside(s0['pos'], s0['rot'], 3.0)
    ds(1, 'cmd', 'puppet.ride', 'place', f'{x:.2f}', f'{y:.2f}', f'{z:.2f}', f'{heading:.1f}')
    time.sleep(4)
    where('placed')


def sample(slot):
    text = log(slot)
    porter = runtime.reader(slot, 'groupstate.py', 'porter')
    raw = os.environ.get('SMOOTH_RAW')   # a folder: every reading of each sample kept there (for looking into a failure)
    extra = []
    if raw:
        path = os.path.join(raw, f'{sys.argv[1]}-s{slot}-{int(time.time())}.json')
        extra = ['--raw', subprocess.check_output(['wslpath', '-w', path], text=True).strip()]
    answer = runtime.reader(slot, 'smooth_read.py', porter, rules.body(text) or porter, str(SECONDS), *rules.cases(text),
                          '--other', other(slot, text), *rules.cases(text, OTHER[slot]), *extra)
    after = log(slot)
    answer['let_go'] = (rules.let_go(answer, rules.cases(text), rules.cases(after))
                        + rules.let_go(answer['other'], rules.cases(text, OTHER[slot]), rules.cases(after, OTHER[slot]), 'other_case'))
    return answer


def run_and_sample():
    for slot in (0, 1):
        ds(slot, 'pad', f'key W+SHIFT+A {(SECONDS + 4) * 1000}', 'wait 100')
    time.sleep(1.5)
    with ThreadPoolExecutor(2) as pool:
        answers = list(pool.map(sample, (0, 1)))
    live.pictures('running')
    where('ran')
    time.sleep(3)   # the keys are let go before the next stage
    return answers


def own_wrong(slot, s):
    return rules.judge(s) if PICKS[slot] != 'sam' else []   # plain Sam is the game's own: nothing of the mod's to judge


def untold(slot, s):
    """The sample says nothing: too few frames, nobody ran, the character was not standing in, or a Sam fell under his load."""
    words = ('too slow to tell', 'did not run', 'stood in for only', 'fell or stumbled')
    return rules.fell(s['away'], 'own_pack') or any(w for w in own_wrong(slot, s) + rules.judge_other(s) if any(x in w for x in words))


try:
    live.setup(configure)
    with live.stage('place'):
        place()
    with live.stage('bodies'):
        for slot in (0, 1):
            check(f's{slot}_draws_both_characters_with_cargo', bool(until(lambda: ready(slot), 90, 1)))
        time.sleep(3)
    with live.stage('own'):
        answers = run_and_sample()
        report['first_sample'] = answers
        if any(untold(slot, s) for slot, s in enumerate(answers)):
            answers = run_and_sample()
        report['sample'] = answers
        own = [own_wrong(slot, s) for slot, s in enumerate(answers)]
        report['own_wrong'] = own
        check('own_character_moves_in_every_frame_s0', not own[0])
    with live.stage('other'):
        others = [rules.judge_other(s) for s in answers]
        report['other_wrong'] = others
        check('other_sam_moves_in_every_frame_s0', not others[0])
        check('other_character_moves_in_every_frame_s1', not others[1])
    with live.stage('clean'):
        check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
