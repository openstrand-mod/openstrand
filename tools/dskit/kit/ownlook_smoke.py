#!/usr/bin/env python3
"""A joiner keeps their own look after a start from another player's save (mod keep_own_look, mod/ownlook.h; the launcher writes
`look_player` and `look_from_other` into mod.json, this smoke writes them the same way).

Usage: ownlook_smoke.py TAG [--dry|--plan] (dskit smoke ownlook TAG).

Two group-play copies (ep3-28h, standard group setup). s1 is the player whose look is kept; it is started three times with the keys the launcher
writes, the game's own look read out of its memory each time (`looks_read.py accessories`: the inventory's six outfit bytes at +0x4BDC and
the worn flag of each cosmetic accessory entry). Judged from memory; the `OWNLOOK` log lines say when, and are never the proof alone.

Stages:
 own       s1 starts as the launcher starts an own save (`look_player` set, no `look_from_other`): the mod remembers what the save shows. The
           save's look S is read; within OWNLOOK_FILE_S (40) the player's file `own-look-<look_player>.txt` appears and holds S (bytes and
           the accessory masks); nothing is written to the game (the log has no `restored` line).
 restore   s1 is stopped and its file is replaced with a remembered look R that differs from S in every byte and in the worn flag of the glasses A
           and the cap the save lists (ownlook_rules.remembered_from: the colours come from the save's own other bytes); mod.json gets
           `look_from_other:true` (the start loads another player's save); s1 starts again. Within OWNLOOK_RESTORE_S (60) of the world the log
           has `OWNLOOK ... your look restored` (or `is back`); then the look read from memory equals R in every byte and every listed
           accessory's worn flag (an accessory the save does not list is never judged), and the file still holds R.
 control   s1 is stopped; mod.json gets `keep_own_look:false` (and no look keys, which are refused without it); s1 starts a third time. After
           OWNLOOK_CONTROL_S (30) the look in memory is S again (the save's), the log has no OWNLOOK line, and the file still holds R.
 pictures  (soft, never a failure) a picture of s1 after the restore and after the control: the files are compared byte for byte and both paths
           are in the report; whether the worn flag shows on screen is for the person looking at the two pictures.
 clean     all copies alive, no crash record (the standard ending).
The accessory flags the smoke turns over are only the cap (0x0F) and glasses A (0x0D) where the save lists them; with neither listed the
restore of the colours alone is judged and the report says so. Not proven live before this run: the whole flow. It starts s1 three times, so it is a cold run (no --warm).
"""
from feature_smoke import entry
entry('ownlook', __doc__, __file__)
import json
import os
import re
import sys
import time
import traceback
from pathlib import Path
from group_live import Live, until
import ownlook_rules as rules

live = Live('ownlook', sys.argv[1], 48096)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log

LOOK_PLAYER = int(os.environ.get('OWNLOOK_PLAYER', '4242'))
FILE_S = float(os.environ.get('OWNLOOK_FILE_S', '40'))
RESTORE_S = float(os.environ.get('OWNLOOK_RESTORE_S', '60'))
CONTROL_S = float(os.environ.get('OWNLOOK_CONTROL_S', '30'))
LOOK_FILE = live.lab / 's1/redirect-data/mod' / rules.file_name(LOOK_PLAYER)


def configure(c, slot):
    if slot == 1:
        c.update(look_player=LOOK_PLAYER)   # the launcher writes the account of the player; the start is an own one: no look_from_other


def forget_file():
    LOOK_FILE.unlink(missing_ok=True)   # a stale file of an earlier run would be taken for the player's own look


def look(slot=1):
    return rules.snapshot(runtime.reader(slot, 'looks_read.py', 'accessories'))


def edit_config(slot, **keys):
    """mod.json of SLOT with KEYS set (a None value removes the key): the keys the launcher writes for the start about to be made."""
    path = mods[slot]
    c = json.loads(path.read_text())
    for k, v in keys.items():
        if v is None:
            c.pop(k, None)
        else:
            c[k] = v
    temp = path.with_suffix('.tmp'); temp.write_text(json.dumps(c)); temp.replace(path)


def restart(slot, suffix, before=None, **keys):
    """Stop the copy, set its keys, start it again under a new tag and wait for the world; its log is the new one."""
    stopped = runtime.stop(slot, runtime.active[slot], verify=False)
    edit_config(slot, **keys)
    if before:
        before()
    runtime.ds(slot, live.tag + suffix, 'launch')
    return stopped and 'AUTO in game' in (live.ds(slot, 'wait', 'AUTO in game', '240') or '')


def file_look():
    return rules.parse_file(LOOK_FILE.read_text()) if LOOK_FILE.exists() else None


def picture(name):
    text = live.pictures(name).get('s1', {}).get('picture', '')   # the picture's line ends with its path
    path = Path(text.split()[-1]) if text.split() else None
    return path.read_bytes() if path and path.exists() else None


try:
    live.setup(configure, before_launch=forget_file)
    with live.stage('own'):
        check('own_look_on_s1', bool(until(lambda: rules.ON_LINE.search(log(1)), 30, 0.5)))
        S = look()
        report['save_look'] = S
        check('save_look_read', S is not None and all(b != 0xff for b in S[0]))
        remembered = until(lambda: file_look(), FILE_S, 1)
        report['file_after_own'] = remembered
        check('own_file_written', bool(remembered))
        check('own_file_holds_the_save_look', bool(remembered) and bool(S) and (remembered[0], remembered[1], remembered[2]) == (S[0], S[1], S[2]))
        check('own_start_writes_nothing_to_the_game', rules.restored_round(log(1)) is None)
        check('save_look_unchanged', look() == S)

    R = rules.remembered_from(S)
    report['remembered_look'] = R
    report['accessories_turned_over'] = rules.differs(S, R)
    with live.stage('restore'):
        check('restore_stopped_and_started', restart(1, 'r', before=lambda: LOOK_FILE.write_text(rules.file_text(R)), look_from_other=True))
        check('restore_file_loaded', bool(until(lambda: rules.REMEMBERED.search(log(1)), 30, 0.5)))
        check('restore_said', bool(until(lambda: rules.restored_round(log(1)), RESTORE_S, 1)))
        report['restore_round'] = rules.restored_round(log(1))
        time.sleep(2)
        after = look()
        report['look_after_restore'] = after
        ok, why = rules.judge_restore(R, after) if after else (False, ['unreadable'])
        report['restore_differences'] = why
        check('look_in_memory_is_the_remembered_one', ok)
        check('restore_not_given_up', not rules.NOT_RESTORED.search(log(1)))
        check('file_still_the_remembered_look', file_look() == R)
        before_pic = picture('after-restore')
        report['picture_after_restore'] = before_pic is not None

    with live.stage('control'):
        check('control_stopped_and_started', restart(1, 'c', keep_own_look=False, look_from_other=None, look_player=None))
        time.sleep(CONTROL_S)
        kept = look()
        report['look_after_control'] = kept
        ok, why = rules.judge_kept(S, kept) if kept else (False, ['unreadable'])
        report['control_differences'] = why
        check('control_leaves_the_save_look', ok)
        check('control_says_nothing', not re.search(r'^OWNLOOK ', log(1), re.M))
        check('control_file_untouched', file_look() == R)
        control_pic = picture('control')

    with live.stage('pictures'):
        note = rules.picture_note(before_pic, control_pic)
        report['pictures'] = note
        report.setdefault('optional', {})['pictures_differ'] = {'result': 'passed' if before_pic and control_pic and before_pic != control_pic else 'not shown: ' + note}   # soft: never a failure
    with live.stage('clean'):
        check('alive', live.alive())
        LOOK_FILE.unlink(missing_ok=True)   # the remembered look of this run is not left in the copy's folder
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
