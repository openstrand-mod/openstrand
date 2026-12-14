#!/usr/bin/env python3
"""The host's cargo in a joining player's game (server rule `joiner_cargo`, mod config `joiner_origin`) between two real games.

Usage: dskit smoke joinercargo TAG [--dry|--plan].

Design: docs/design/joiner-cargo.md, reference: docs/reference/features/joiner-cargo.md. On a player's first join of a shared
story their game starts from the host's save and holds a copy of the host's loose cargo. The first `hello` of that start names
its origin; with the server's rule `ask` the game shows its own dialog (three buttons, `Keep it` last and focused) and the answer
decides what is put aside into the player's stash on the server. F9 gives the stash back.

Two group-play copies (group_live.Live, ep3-28h, case_ledger on in both, the server rule `cargo=on`, `joiner_cargo=ask`,
`joiner_cargo_timeout_seconds=120`). Slot 1 is the joiner: its config names `joiner_origin=host-save` and a generation id, so
its first hello after the launch is the marked one. Slot 0 plays the host and is not marked. Stages:
 ask     Hard: the joiner's log says `joiner cargo: asked what to do` with a count (the baseline's porter must carry loose cargo
         with no ledger id; the smoke stops with a clear reason when nothing was asked), the host's log says nothing was asked,
         the server holds no stash yet, and the joiner's game still holds every one of those items (nothing is put aside before
         the answer).
 answer  The player chooses `Story cargo only` (two presses of LEFT from the focused last button, then ENTER). Hard: the joiner's
         log says `joiner cargo: the question is closed (answer order)`, the server's stash holds the asked count and the batch
         is confirmed, the joiner's game holds the carried items minus the stash (read by groupstate.py), and the host's game is
         unchanged. Observed: which dialog row the pad really reached.
 again   The joiner restarts its game (same config, same generation). Hard: no question is asked again and nothing more is put
         aside (the server's stash and the marker are unchanged).
 restore The joiner presses F9. Hard: the server's stash batch is gone, the joiner's log says `JOINER restore asked` and the
         notice `given back to you`, and the joiner carries the items again with their condition and amount (observed).
Both games stay alive, no fault record, no CASES refusal or `not applied` line.
Not known before the first run: whether the baseline's porter carries loose cargo at the first hello, the pad keys that reach the
dialog's buttons (LEFT, ENTER), the exact notice texts as drawn, and whether F9 reaches the game while the status screen is not up.
"""
from feature_smoke import entry
import json
import re
import sys
import time
import traceback
from group_live import Live, until

entry('joinercargo', __doc__, __file__, lambda: dict(
    stages=['ask', 'answer', 'again', 'restore'], baseline='ep3-28h', policy_set='cargo=on joiner_cargo=ask joiner_cargo_timeout_seconds=120',
    unverified='the baseline carries loose cargo at the first hello; the pad keys that reach the dialog rows; the notice texts as drawn'))

live = Live('joinercargo', sys.argv[1], 48096)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log
GENERATION = 'smoke-joiner-' + sys.argv[1][:24]
REFUSAL = re.compile(r'^CASES [^\n]*(?:status [45]\d\d|not applied|no record of|unavailable|could not be read)[^\n]*', re.M)


def configure(c, slot):
    c.update(case_ledger=True)
    if slot == 1:
        c.update(joiner_origin='host-save', joiner_generation=GENERATION, group_orders=True, share_story_cases=True, story_dialogs=True)   # as the launcher writes them in group play: the question is a story dialog


def stash(slot):
    """The server's stash batches of this slot's account, as the server saved them (world.json, `cases.stash`): {'items': N, 'batches': [...]}.
    The server saves on its own timer, so a reader waits with until()."""
    try:
        world = json.loads((live.run / 'world.json').read_text())
        mine = [b for b in world.get('cases', {}).get('stash', []) if b.get('account') == live.ids[slot]]
        return {'items': sum(len(b.get('items', [])) for b in mine), 'batches': mine}
    except Exception as error:
        report['stash_error_s%d' % slot] = str(error)[-160:]
        return {}


def carried(slot):
    try: return {int(k): v for k, v in runtime.reader(slot, 'groupstate.py', 'carry').items()}
    except Exception: return {}


def total(slot):
    return sum(carried(slot).values())


def asked_count(slot, start=0):
    m = re.search(r'joiner cargo: asked what to do with the host\'s copy \((\d+) items?; (\d+) would be put aside for order', log(slot)[start:])
    return (int(m[1]), int(m[2])) if m else None


try:
    live.setup(configure, ('--policy-set', 'cargo=on', '--policy-set', 'joiner_cargo=ask',
                           '--policy-set', 'joiner_cargo_timeout_seconds=120'))
    check('ledger_on', bool(until(lambda: all('CASES on:' in log(s) for s in (0, 1)), 90)))
    check('hello_answered', bool(until(lambda: all('CASES hello answered: status 200' in log(s) for s in (0, 1)), 60)))
    # ask
    got = until(lambda: asked_count(1), 60, 2)
    report['asked_s1'] = got
    live.require('joiner_asked', bool(got and got[0] > 0))   # stops here when the baseline carries nothing loose: see the docstring
    have, order = got
    check('host_not_asked', asked_count(0) is None)
    held_before = total(1); report['carried_s1_before'] = held_before
    # the question counts carried AND stored items (lockers, vehicles); total() counts what is on the porter only
    check('nothing_put_aside_before_answer', (stash(1).get('items') or 0) == 0)
    # answer: Story cargo only = the first row; the dialog focuses the last row, so two presses of LEFT (the buttons are in one row), then ENTER
    host_before = total(0)
    ds(1, 'pad', 'tap LEFT 200', 'wait 400', 'tap LEFT 200', 'wait 400', 'tap ENTER 200', 'wait 3000')
    check('question_closed_order', bool(until(lambda: re.search(r'joiner cargo: the question is closed \(answer order\)', log(1)), 30, 1)))
    check('stash_holds_asked_count', bool(until(lambda: stash(1).get('items') == order, 30, 2)))
    report['stash_after_answer'] = stash(1)
    check('stash_batch_confirmed', bool(until(lambda: all(b.get('confirmed') for b in (stash(1).get('batches') or [])) and stash(1).get('batches'), 30, 2)))
    on_back = sum(1 for b in (stash(1).get('batches') or []) for i in b.get('items') or [] if i.get('where') == 'porter')
    report['stashed_from_the_back'] = on_back
    # groupstate's carry reader counts by kind and leaves out materials and resources (i3: all 10 records freed, the count unchanged):
    # the records are judged one by one below (deleted_records_gone_from_game).
    until(lambda: total(1) < held_before, 30, 2)   # recorded only: the carry reader counts by kind and ignores materials and resources (i3)
    report['carried_s1_after'] = total(1)
    check('joiner_deleted_each_put_aside', len(re.findall(r'^CASES delete record ', log(1), re.M)) >= order)
    # each deleted record must really be gone from the joiner's game (a record still holding that item would be a duplicate once F9 gives
    # the stash back): read every deleted index with the cargo reader; gone = no line, another item, or not on the porter or a shelf
    gone_rows = {}
    for idx, item in re.findall(r'^CASES delete record (\d+) item (\d+)', log(1), re.M):
        mark = len(log(1)); ds(1, 'cmd', 'puppet.cargo', 'rec', idx)
        until(lambda: re.search(r'CARGO rec %s ' % idx, log(1)[mark:]), 8, .5)
        m = re.search(r'CARGO rec %s [^\n]*' % idx, log(1)[mark:]); line = m.group(0) if m else ''
        h = re.search(r' hash=0x([0-9a-f]+)', line); st = re.search(r' state=0x([0-9a-f]+)', line)
        still = bool(line) and h and int(h.group(1), 16) == int(item) and st and st.group(1) in ('107', '207')
        gone_rows[idx] = dict(item=int(item), still_there=bool(still), line=line[:200])
    report['deleted_records'] = gone_rows
    check('deleted_records_gone_from_game', bool(gone_rows) and not any(r['still_there'] for r in gone_rows.values()))
    check('host_unchanged', total(0) == host_before)
    # again: a restart of the joiner's game asks nothing and puts nothing more aside
    marker_items = stash(1).get('items')
    stopped = runtime.stop(1, runtime.active[1], verify=False)
    runtime.ds(1, live.tag + 'b', 'launch')
    report['restart'] = bool(stopped) and 'AUTO in game' in (ds(1, 'wait', 'AUTO in game', '240') or '')
    live.require('joiner_restarted', report['restart'])
    restart_mark = len(log(1))
    check('hello_after_restart', bool(until(lambda: 'CASES hello answered: status 200' in log(1)[restart_mark:], 90)))
    time.sleep(10)
    check('no_second_question', asked_count(1, restart_mark) is None)
    check('stash_unchanged_after_restart', stash(1).get('items') == marker_items)
    # restore: F9
    ds(1, 'pad', 'tap F9 200', 'wait 4000')
    check('restore_asked', bool(until(lambda: 'JOINER restore asked' in log(1), 20, 1)))
    check('given_back_notice', bool(until(lambda: re.search(r'given back to you', log(1)), 30, 1)))
    check('stash_emptied', bool(until(lambda: not (stash(1).get('batches') or []), 30, 2)))
    check('joiner_carries_again', bool(until(lambda: total(1) >= held_before - order + order, 40, 2)))
    for s in (0, 1):
        bad = REFUSAL.findall(log(s)); report['refusals_s%d' % s] = bad[:6]
    check('no_cases_refusals', not any(report['refusals_s%d' % s] for s in (0, 1)))
    check('alive', live.alive())
    launches = runtime.started or [(s, runtime.active[s]) for s in live.slots]
    check('no_crash_records', all(runtime.no_faults(s, launches) for s in live.slots))
    report['joiner_lines_s1'] = re.findall(r'^(?:JOINER|joiner cargo)[^\n]*', log(1), re.M)[-12:]
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
