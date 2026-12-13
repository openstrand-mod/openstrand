#!/usr/bin/env python3
"""Another player's body that fails to be placed or made comes back by itself (mod/retry.h, mod/double.h, mod/others.h).

Usage: bodyrecover_smoke.py TAG [--dry|--plan] (dskit smoke bodyrecover TAG).

Two group-play copies (ep3-28h, the standard group setup, nothing else on) that show each other's body. s0 is the viewer: the lab verbs
`puppet.double failplace N` and `failcreate N` are sent to it and fail the next placements or creations of the bodies it shows (s1's).
Judged from process state: the mod's status (`others`: `shown` bodies driven, `bodies` made, `troubled` bodies missing for now; the status is
read out of the running game), the body entity `puppet.cargo gear 9` names (GEARBODY line) with its pose read from memory, and the UI state
line of the pause; the log lines are read too, never alone.

Stages:
 see       both copies show each other: s0 `shown` 1, `troubled` 0, the body's entity address and a finite pose in memory.
 place     `failplace 1` to s0: within BODYRECOVER_GONE_S (10) the status says `shown` 0 and `troubled` 1 and the log has `BODY placement failed
           (...); trying again in 5 s`; within BODYRECOVER_BACK_S (15) of that the status says `shown` 1, `troubled` 0, the log has `BODY placement works
           again`, the body entity is read again with a finite pose, and nothing was said twice (one failed line, one recovered line).
 create    `failcreate 3` to s0 (the body that exists is removed, so its next creation is the refused one): `BODY own body removed`, three refusals,
           `BODY creation refused; giving up for now ... trying again in 5 s`, status `shown` 0 `troubled` 1; within BODYRECOVER_MAKE_S (40) the body is
           made again (`BODY creation works again`, `shown` 1, `troubled` 0).
 long      (opt-in, BODYRECOVER_LONG=1) `failcreate 4`: the retry is refused too, so the second wait is the next one, `trying again in 30 s`,
           and the body comes back within BODYRECOVER_LONG_S (60) after it.
 pause     `failplace 1` again; when the status says it is missing, s0's pause menu is opened (pad ESC; the UI state line must say PauseMenu), kept
           BODYRECOVER_PAUSE_S (14, longer than the 5 s wait) and closed. During the pause the body must stay missing and the log must not say
           `works again` (time in a pause does not count); after it the body comes back within BODYRECOVER_BACK_S. Skipped with the reason when the
           pause menu does not open.
 clean     both copies alive, no crash record (the standard ending).
Pictures are not taken. Every wait has a timeout. Not proven live before this run: the status fields `troubled` and the lab verbs.
"""
from feature_smoke import entry
entry('bodyrecover', __doc__, __file__)
import json
import math
import os
import re
import sys
import time
import traceback
from group_live import Live, until
import bodyrecover_rules as rules

live = Live('bodyrecover', sys.argv[1], 48094)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log

PLAYER_OF_S1 = 202
GONE_S = float(os.environ.get('BODYRECOVER_GONE_S', '10'))
BACK_S = float(os.environ.get('BODYRECOVER_BACK_S', '15'))
MAKE_S = float(os.environ.get('BODYRECOVER_MAKE_S', '40'))
LONG_S = float(os.environ.get('BODYRECOVER_LONG_S', '60'))
PAUSE_S = float(os.environ.get('BODYRECOVER_PAUSE_S', '14'))
LONG = os.environ.get('BODYRECOVER_LONG', '0').strip().lower() not in ('', '0', 'off', 'false', 'no')


def configure(c, slot):
    pass   # the standard group setup shows the bodies; the lab verbs need puppet_probe, which it sets


def status(slot):
    r = runtime.run(slot)
    return runtime.reader(slot, 'group_play_read.py', 'status', f"{r['created']:x}")['status']


def body_state(slot=0):
    """(address or None, pose or None): the other player's body entity from a fresh `gear 9` line, and its pose from memory."""
    since = len(log(slot))
    ds(slot, 'cmd', 'puppet.cargo', 'gear', '9')
    row = until(lambda: re.findall(rf'^GEARBODY player {PLAYER_OF_S1} body (\d+)$', log(slot)[since:], re.M), 15, 0.5)
    if not row:
        return None, None
    entity = f'{int(row[-1]):x}'
    pose = runtime.reader(slot, 'vehicles2_read.py', 'rider', entity).get('entities', {}).get(entity)
    return entity, pose


def finite(pose):
    return bool(pose) and all(math.isfinite(v) for v in (pose.get('pos') or [math.nan]))


def settled(pred, seconds):
    return until(lambda: pred(status(0)), seconds, 0.5)


try:
    live.setup(configure)
    with live.stage('see'):
        shown = status(0)
        report['status_start'] = rules.bodies(shown)
        check('see_each_other', rules.is_back(shown) and rules.bodies(shown)[1] >= 1)
        entity, pose = body_state()
        report['body_start'] = dict(entity=entity, pose=pose)
        check('body_entity_read', bool(entity) and finite(pose))

    # place: one refused placement, back by itself
    with live.stage('place'):
        mark = len(log(0))
        ds(0, 'cmd', 'puppet.double', 'failplace', '1')
        check('place_verb_taken', bool(until(lambda: rules.LAB_PLACE.search(rules.clean(log(0)[mark:])), 10, 0.5)))
        check('place_gone', bool(settled(rules.is_gone, GONE_S)))
        gone_at = time.monotonic()
        failed = rules.placement_failures(log(0)[mark:])
        report['place_failed'] = failed
        check('place_failed_said_once_with_5s', failed and len(failed) == 1 and failed[0][1] == rules.wait_for(1))
        check('place_back', bool(settled(rules.is_back, BACK_S + 5)))
        report['place_back_after_s'] = round(time.monotonic() - gone_at, 1)
        check('place_back_said_once', len(rules.PLACE_AGAIN.findall(rules.clean(log(0)[mark:]))) == 1)
        entity, pose = body_state()
        check('place_body_read_again', bool(entity) and finite(pose))
        report['body_after_place'] = dict(entity=entity, pose=pose)

    with live.stage('create'):
        mark = len(log(0))
        ds(0, 'cmd', 'puppet.double', 'failcreate', '3')
        check('create_verb_taken', bool(until(lambda: rules.LAB_CREATE.search(rules.clean(log(0)[mark:])), 10, 0.5)))
        check('create_gone', bool(settled(rules.is_gone, GONE_S + 20)))
        text = log(0)[mark:]
        report['create_refusals'] = rules.creation_refusals(text)
        check('create_removed_then_refused', bool(rules.BODY_REMOVED.search(rules.clean(text))) and len(report['create_refusals']) >= 3)
        check('create_giving_up_with_5s', rules.wait_for(1) in [s for s in report['create_refusals'] if s])
        check('create_made_again', bool(settled(rules.is_back, MAKE_S)))
        check('create_back_said_once', len(rules.CREATE_AGAIN.findall(rules.clean(log(0)[mark:]))) == 1)
        entity, pose = body_state()
        check('create_body_read_again', bool(entity) and finite(pose))

    if LONG:
        with live.stage('long'):
            mark = len(log(0))
            ds(0, 'cmd', 'puppet.double', 'failcreate', '4')
            check('long_gone', bool(settled(rules.is_gone, GONE_S + 20)))
            check('long_second_wait_30s', bool(until(lambda: rules.wait_for(2) in [s for s in rules.creation_refusals(log(0)[mark:]) if s], 40, 1)))
            check('long_back', bool(settled(rules.is_back, LONG_S)))
    else:
        live.skip('long', 'BODYRECOVER_LONG=1 runs the second (30 s) wait')

    with live.stage('pause'):
        mark = len(log(0))
        ds(0, 'cmd', 'puppet.double', 'failplace', '1')
        check('pause_gone', bool(settled(rules.is_gone, GONE_S)))
        ds(0, 'pad', 'key ESC 120', 'wait 600')
        opened = until(lambda: rules.paused(rules.last_ui(log(0)[mark:])), 8, 0.5)
        report['pause_ui'] = rules.last_ui(log(0)[mark:])
        if not opened:
            live.skip('pause_wait', 'the pause menu did not open (UI state: %s)' % report['pause_ui'])
        else:
            during_mark = len(log(0))
            time.sleep(PAUSE_S)
            try:
                during = status(0)
            except Exception as exc:   # a game that answers nothing while paused is reported, never a failure of the wait
                during = None; report['pause_status_error'] = str(exc)[-200:]
            ok, why = rules.pause_verdict(log(0)[mark:], during, during)
            report['pause_verdict'] = why
            check('pause_wait_does_not_run', ok)
            started = time.monotonic()
            ds(0, 'pad', 'key ESC 120', 'wait 600')
            check('pause_closed', bool(until(lambda: not rules.paused(rules.last_ui(log(0)[during_mark:])), 8, 0.5)))
            check('pause_back_after_resume', bool(settled(rules.is_back, BACK_S + 5)))
            report['pause_back_after_resume_s'] = round(time.monotonic() - started, 1)
    with live.stage('clean'):
        check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
