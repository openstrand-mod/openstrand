#!/usr/bin/env python3
"""The native Continue/Load gate on the title screen (title_flow_apply; docs/reference/features/title-flow.md).

Usage: titleflow_smoke.py TAG [--dry|--plan].

Two disposable copies (s0 Host Sam the host, s1 Visiting Sam the guest) on the checkout's own server with the friends
preset plus explicit `story_save=on` and `cargo=on` rules, `title_flow` and `title_flow_apply` on in both. `auto_continue`
is off and `auto_load` is empty, so both stop on the title screen with no save loaded; `skip_logos` (a test-copy switch)
shortens the boot. The copies are launched one after the other and each is required to report the title menu (the mod's
`UI state:` line, page 8 TitleMenu) before any input is sent.

The scenario uses only the supported commands `titleflow gate` and `titleflow allow continue` (and, for the optional
`TITLEFLOW_RELEASE=any` mode, `titleflow allow any`). The actual Continue that the gate judges is driven through
`pad.script` (`ENTER` on the title's first row, Continue) -- never the lab `titleload` verb, which is a mod-initiated load
and passes the detour through the thread-local Bypass:

 1 both copies on the title screen, server preset friends with story_save=on and cargo=on, both logs show
   `TITLEFLOW Continue/Load gate detour installed`;
 2 the host sends `titleflow gate`; the guest's `titleflow status` reports `directive=gate_load#N`;
 3 the guest presses Continue through `pad.script`: the detour refuses it, the guest logs
   `TITLEFLOW refused title load slot 15 255: waiting for the host to release Continue/Load`, and it stays on the title;
 4 the host sends `titleflow allow continue`: with `title_flow_apply` the guest's coordinator logs
   `TITLEFLOW synchronized load nonce N slot 15 255: asked the game to load` and reaches the world (`UI state: gameplay
   ... world=1`). `TITLEFLOW_RELEASE=any` instead sends `titleflow allow any` and presses Continue again through
   `pad.script`, so the game's own Continue call is what the gate lets through (and no synchronized load is triggered).

The default mode starts no New Game (`titleflow ready/newgame` are not used). `TITLEFLOW_NEWGAME=1` is the opt-in native
New Game observation mode (title-flow.md "Not yet"): both copies arm `titleflow observe on` on the title; s0 selects New
Game with `pad.script` (row `TITLEFLOW_NEWGAME_ROW`, default 1; `TITLEFLOW_NEWGAME_PAD` overrides the tokens) and the
smoke polls `titleflow status` while the script runs. It requires `ng_accept=1 ng_start_type=1` on s0 with
`ng_accept_this` equal to the title instance observed before the press, `ng_lock_seen=1` (the input lock the accept
takes), then `ng_world=1` (the flow end starts the world). The guest, which presses nothing, must report `ng_accept=0`
and stay on the title. Both copies disarm at the end. The standard ending stops the games, restores their configs,
checks fault records, compares the real saves (`saves_unchanged`, the original-save isolation), verifies both copies
and restores ep1.

Not proven here: the live detour install, the refusal and the released load have not been run from this kit (game-free
plan and fake-game tests only); the default row/pad of the New Game mode (static RE only; tune live); synchronized New
Game; the host's release reaching a guest that does not run the coordinator's own authorized load. Port: 48023; the
server's own loopback port pair.
"""
from feature_smoke import entry
import os
import re
import sys
import traceback


def newgame_pad(row, raw=''):
    """The tokens of a normal New Game on the title menu (row 0 Continue, row 1 New Game, row 2 Load Game: the
    Title_Continue/Title_NewGame/Title_LoadGame data table). The confirm dialog's OK, the difficulty accept and the
    font-size accept are the three ENTERs after the row; TITLEFLOW_NEWGAME_PAD overrides them (';' separated)."""
    raw = raw.strip()
    if raw:
        return [t.strip() for t in raw.split(';') if t.strip()]
    return ['wait 800'] + ['tap DOWN', 'wait 700'] * row + ['tap ENTER', 'wait 1500', 'tap ENTER', 'wait 1500',
                                                             'tap ENTER', 'wait 1500', 'tap ENTER', 'wait 2000']


def newgame_plan():
    """The optional mode's dry plan (game-free): read before the rest of this module runs on --dry."""
    if os.environ.get('TITLEFLOW_NEWGAME') != '1':
        return {}
    row = int(os.environ.get('TITLEFLOW_NEWGAME_ROW', '1') or 1)
    return {'newgame': {'row': row, 'pad': newgame_pad(row, os.environ.get('TITLEFLOW_NEWGAME_PAD', '')),
                        'proves': 'the native New Game accept (start type 1 on the observed title instance), the input '
                                  'lock it takes, and the world the flow end starts'}}


entry('titleflow', __doc__, __file__, extra=newgame_plan)
from group_live import Live, until

live = Live('titleflow', sys.argv[1], 48023)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log

TITLE_ROW = int(os.environ.get('TITLEFLOW_TITLE_ROW', '0') or 0)
OBSERVE = os.environ.get('TITLEFLOW_OBSERVE') == '1'
NEWGAME = os.environ.get('TITLEFLOW_NEWGAME') == '1'   # a normal pad New Game on s0 instead of the Continue gate
NEWGAME_ROW = int(os.environ.get('TITLEFLOW_NEWGAME_ROW', '1') or 1)
NG_PAD = newgame_pad(NEWGAME_ROW, os.environ.get('TITLEFLOW_NEWGAME_PAD', ''))
RELEASE = os.environ.get('TITLEFLOW_RELEASE', 'continue')   # continue (the supported release) or any (pad-allowed)
TITLE_TIMEOUT = float(os.environ.get('TITLEFLOW_TITLE_SECONDS', '300'))
WORLD_TIMEOUT = float(os.environ.get('TITLEFLOW_WORLD_SECONDS', '300'))
NEWGAME_TIMEOUT = float(os.environ.get('TITLEFLOW_NEWGAME_SECONDS', '120'))
CONTINUE = (15, 255)   # world/orderflags.h TitleSaveContinueType/TitleSaveContinueIndex, the game's Continue call
GATE_INSTALLED = 'TITLEFLOW Continue/Load gate detour installed'
REFUSED = re.compile(r'TITLEFLOW refused title load slot (\d+) (\d+): (.*)')
RELEASED = re.compile(r'TITLEFLOW synchronized load nonce (\d+) slot (\d+) (\d+): asked the game to load')
STATUS = re.compile(r'TITLEFLOW status: (.*)')


def pad_continue():
    """The title's first row is Continue (the latest save); pad.script only, never the lab titleload verb."""
    return ['wait 800'] + ['tap DOWN', 'wait 700'] * TITLE_ROW + ['tap ENTER', 'wait 4000']


def configure(c, slot):
    # No automatic load: both copies must stop at the title. The server rules are set in setup() and checked from it.
    c.update(auto_continue=False, auto_load='', skip_logos=True,
             title_flow=True, title_flow_apply=True, title_flow_session='titleflow-smoke')


def title_menu(state):
    """The mod's UI line on the title menu: page 8 TitleMenu (ui.h), not a load, a dialog or the world."""
    return bool(state) and state.startswith('UI state:') and ('page=8' in state or 'TitleMenu' in state or 'ui_title' in state)


def title_screen(state):
    """Still on the title: the menu, the save list a refused pick can show, or a dialog over the title."""
    return title_menu(state) or (bool(state) and state.startswith('UI state:') and
                                 ('page=17' in state or 'SaveDataLoadMenu' in state or 'page=6' in state or 'CommonDialogue' in state))


def in_world(state):
    """The porter is in the world: gameplay with world=1 (the same title state reader, no guessing)."""
    return bool(state) and state.startswith('UI state: gameplay') and 'world=1' in state


def title_state(slot):
    """The current UI line, read on request; a long load (the mod not ticking) is not the title."""
    try:
        return live.ui(slot, timeout=10)
    except Exception:
        return ''


def launch_to_title(slot):
    ds(slot, 'launch')
    state = live.wait_ui(slot, title_menu, TITLE_TIMEOUT)
    report[f'title_s{slot}'] = ((state or title_state(slot)) or '')[:200]
    return state


def read_status(slot, timeout=10):
    """The last `titleflow status:` line of SLOT after asking for one now (the coordinator's own view)."""
    mark = len(log(slot))
    try:
        ds(slot, 'cmd', 'puppet.cargo', 'titleflow', 'status')
    except RuntimeError:
        return ''
    def got():
        lines = STATUS.findall(log(slot)[mark:])
        return lines[-1] if lines else None
    return until(got, timeout) or ''


def wait_status(slot, needle, timeout):
    def got():
        line = read_status(slot)
        return line if needle in line else None
    return until(got, timeout, 1)


def wait_log(slot, pattern, timeout, mark=0):
    return until(lambda: pattern.search(log(slot)[mark:]), timeout)


def run_newgame():
    """TITLEFLOW_NEWGAME=1: a normal pad New Game on s0 while both title instances are observed (no lab verb).

    `pad.script` runs over the game's own ticks, so the status polls below happen while it plays; the accept's input
    lock is short, hence the latch (`ng_lock_seen`) is read on every poll. The guest pressed nothing and must not
    report an accept. Nothing here calls or replays the native start.
    """
    seen_lock = [False]
    pre = {}
    for slot in (0, 1):
        line = wait_status(slot, 'ng_observe=1 ng_instance=1', 20)
        live.require(f'title_observe_before_s{slot}', line)
        live.require(f'title_no_accept_before_s{slot}', 'ng_accept=0' in (line or ''))
        m = re.search(r'ng_this=(0x[0-9a-f]+)', line or '')
        live.require(f'title_instance_before_s{slot}', m)
        pre[slot] = m.group(1) if m else ''
    report['newgame_instances_before'] = {str(k): v for k, v in pre.items()}
    ds(0, 'pad', *NG_PAD)                     # ds.py writes pad.script and returns; the mod plays it over its ticks
    report['newgame_pad'] = ' '.join(NG_PAD)
    def accepted():
        line = read_status(0)
        if 'ng_lock_seen=1' in line:
            seen_lock[0] = True
        return line if 'ng_accept=1' in line else None
    accept = until(accepted, NEWGAME_TIMEOUT, .2)
    report['newgame_accept_status'] = (accept or '')[:400]
    live.require('newgame_accept', accept)
    if accept:
        m = re.search(r'ng_accept_this=(0x[0-9a-f]+)', accept)
        check('newgame_start_type', 'ng_start_type=1' in accept)
        check('newgame_same_instance', bool(m) and m.group(1) == pre[0] and 'ng_same_instance=1' in accept)
        check('newgame_lock_seen', seen_lock[0] or 'ng_lock_seen=1' in accept)
        report['newgame_accept_this'] = m.group(1) if m else ''
    def worlded():
        line = read_status(0)
        if 'ng_lock_seen=1' in line:
            seen_lock[0] = True
        return line if 'ng_world=1' in line else None
    world = until(worlded, WORLD_TIMEOUT, .5)
    report['newgame_world_status'] = (world or '')[:400]
    live.require('newgame_world', world)
    if world:
        check('newgame_flow_ms', bool(re.search(r'ng_flow_ms=\d+', world)))
        check('newgame_lock_seen_final', seen_lock[0] or 'ng_lock_seen=1' in world)
    guest = read_status(1)
    report['newgame_guest_status'] = (guest or '')[:300]
    check('guest_no_newgame_accept', 'ng_accept=0' in guest)
    check('guest_still_on_title', title_screen(title_state(1)))
    for slot in (0, 1):
        ds(slot, 'cmd', 'puppet.cargo', 'titleflow', 'observe', 'off')
        check(f'title_observation_disarmed_s{slot}', wait_status(slot, 'ng_observe=0 ng_instance=0', 20))
    check('alive', live.alive())


try:
    live.setup(configure, ('--policy-set', 'story_save=on', '--policy-set', 'cargo=on'), launch=False)
    # The server is the friends preset, with the two rules titleflow is gated by explicitly on.
    policy = live.http('GET', '/coop/policy')
    rules = {row.get('key'): row.get('value') for row in policy.get('settings', [])}
    report['server_policy'] = {'preset': policy.get('preset'), 'story_save': rules.get('story_save'), 'cargo': rules.get('cargo')}
    check('server_friends', policy.get('preset') == 'friends')
    check('story_save_on', rules.get('story_save') == 'on')
    check('cargo_on', rules.get('cargo') == 'on')
    # Both copies stop on the title before any input (the guest is launched first, as the pair's launcher does).
    live.require('on_title_s1', launch_to_title(1))
    live.require('on_title_s0', launch_to_title(0))
    for slot in (0, 1):
        installed = until(lambda slot=slot: GATE_INSTALLED in log(slot), 60, .5)
        report[f'gate_log_s{slot}'] = '\n'.join(line for line in log(slot).splitlines() if 'TITLEFLOW' in line)[-500:]
        live.require(f'gate_installed_s{slot}', installed)
    host_status = wait_status(0, 'on_title=1', 20)
    guest_status = wait_status(1, 'on_title=1', 20)
    live.require('host_coord_on_title', host_status)
    live.require('guest_coord_on_title', guest_status)
    report['status_before_gate'] = {'s0': host_status[:200], 's1': guest_status[:200]}
    if OBSERVE or NEWGAME:
        for slot in (0, 1):
            ds(slot, 'cmd', 'puppet.cargo', 'titleflow', 'observe', 'on')
            observed = wait_status(slot, 'ng_observe=1 ng_instance=1', 20)
            report[f'title_observation_s{slot}'] = observed
            live.require(f'title_menu_instance_s{slot}', observed and re.search(
                r'ng_this=0x[1-9a-f][0-9a-f]* ng_ticks=[1-9][0-9]*', observed))
    if NEWGAME:
        run_newgame()
    else:
        # 1. The host holds the gate; the guest hears it and is gated.
        mark0 = len(log(0))
        ds(0, 'cmd', 'puppet.cargo', 'titleflow', 'gate')
        live.require('host_gate_sent', until(lambda: 'TITLEFLOW lab gate:' in log(0)[mark0:], 15, .5))
        gated = wait_status(1, 'directive=gate_load#', 40)
        live.require('guest_hears_gate', gated)
        report['guest_gated_status'] = gated[:200]
        # 2. The guest presses Continue through pad.script: the native detour refuses it and the guest stays on the title.
        mark1 = len(log(1))
        pad_result = live.pad_done(1, pad_continue(), timeout=40)
        report['pad_continue_gated'] = pad_result[:160]
        refused = wait_log(1, REFUSED, 20, mark1)
        live.require('guest_continue_refused', refused)
        if refused:
            check('refusal_is_continue_slot', (int(refused.group(1)), int(refused.group(2))) == CONTINUE)
            check('refusal_waits_for_leader', refused.group(3).strip() == 'waiting for the host to release Continue/Load')
            report['refusal'] = refused.group(0)[:240]
        after = title_state(1)
        report['after_refusal_s1'] = (after or '')[:200]
        check('guest_not_in_world_after_refusal', not in_world(after))
        check('guest_still_on_title_after_refusal', title_screen(after))
        # 3. The host releases Continue/Load. With title_flow_apply the pinned continue slot is loaded by the coordinator;
        #    TITLEFLOW_RELEASE=any instead lets the guest's own pad.script Continue pass the gate.
        mark0, mark1 = len(log(0)), len(log(1))
        if RELEASE == 'any':
            ds(0, 'cmd', 'puppet.cargo', 'titleflow', 'allow', 'any')
            live.require('host_allow_sent', until(lambda: 'TITLEFLOW lab allow:' in log(0)[mark0:], 15, .5))
            released = wait_status(1, 'directive=allow_load#', 40)
            live.require('guest_hears_allow', released)
            pad_result = live.pad_done(1, pad_continue(), timeout=40)
            report['pad_continue_allowed'] = pad_result[:160]
        else:
            ds(0, 'cmd', 'puppet.cargo', 'titleflow', 'allow', 'continue')
            live.require('host_allow_sent', until(lambda: 'TITLEFLOW lab allow:' in log(0)[mark0:], 15, .5))
            released = wait_log(1, RELEASED, 60, mark1)
            live.require('guest_release_load', released)
            if released:
                check('release_is_continue_slot', (int(released.group(2)), int(released.group(3))) == CONTINUE)
                report['release'] = released.group(0)[:240]
        world = live.wait_ui(1, in_world, WORLD_TIMEOUT)
        report['world_s1'] = (world or title_state(1))[:200]
        live.require('guest_in_world_after_allow', world)
        if OBSERVE:
            after_load = wait_status(1, 'ng_observe=1 ng_instance=0', 20)
            report['title_observation_after_load'] = after_load
            check('title_observation_invalidated', after_load)
            for slot in (0, 1):
                ds(slot, 'cmd', 'puppet.cargo', 'titleflow', 'observe', 'off')
                check(f'title_observation_disarmed_s{slot}', wait_status(slot, 'ng_observe=0 ng_instance=0', 20))
        check('alive', live.alive())
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
