#!/usr/bin/env python3
"""Players drawn as other characters move in every frame, like the game around them: no jerking, no second backpack.

Usage: smooth_smoke.py TAG [--dry|--plan] (dskit smoke smooth TAG).

Two group-play copies (ep3-28h, standard group setup) at their real frame rate; s0 plays as Fragile, s1 as plain Sam, with cargo. Both run in
circles at the same time while a reader takes the places of everything from memory, many thousand times a second (kit/smooth_read.py), so a
movement in every frame and one in every third frame are told apart by count, not by eye (kit/smooth_rules.py).

Stages:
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
rate a body moved only by the tick looks smooth. So does a player who did not run. One more sample is taken then; never when something jerked.
"""
from feature_smoke import entry
entry('smooth', __doc__, __file__)
import json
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


def configure(c, slot):
    c.update(my_character=PICKS[slot], self_character=True, show_characters=True, character_gear=True, others_gear=True, others_carry=4,
             partner_animation=True, partner_skeleton=True)


def other(slot, text):
    return rules.sam_body(text) if PICKS[1 - slot] == 'sam' else rules.other(text, OTHER[slot])


def ready(slot):
    text = log(slot)
    own = PICKS[slot] == 'sam' or bool(rules.body(text))
    return bool(own and other(slot, text) and rules.cases(text) and rules.cases(text, OTHER[slot]))


def sample(slot):
    text = log(slot)
    porter = runtime.reader(slot, 'groupstate.py', 'porter')
    answer = runtime.reader(slot, 'smooth_read.py', porter, rules.body(text) or porter, str(SECONDS), *rules.cases(text),
                          '--other', other(slot, text), *rules.cases(text, OTHER[slot]))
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
    time.sleep(3)   # the keys are let go before the next stage
    return answers


def own_wrong(slot, s):
    return rules.judge(s) if PICKS[slot] != 'sam' else []   # plain Sam is the game's own: nothing of the mod's to judge


def untold(slot, s):
    return any('too slow to tell' in w or 'did not run' in w or 'stood in for only' in w for w in own_wrong(slot, s) + rules.judge_other(s))


try:
    live.setup(configure)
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
