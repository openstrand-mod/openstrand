#!/usr/bin/env python3
"""The shared-story title flow on the DEFAULT config (title_flow default; docs/reference/features/title-flow.md).

Usage: titleflow_smoke.py TAG [--dry|--plan].

Two disposable copies (s0 Host Sam the host, s1 Visiting Sam the guest) on the checkout's own owned keys server (the
host's key is the server owner, as in a launcher-hosted group) with the friends preset plus explicit `story_save=on` and
`cargo=on` rules. The copies get `story_shared: true` and NO `title_flow`, `title_flow_apply` or `title_flow_session`
key in any mode: that is what the launcher writes in a group that plays one shared story, and the mod turns the flow and
the Continue/Load gate on by itself (the session key is its default, 1). `auto_continue` is off and `auto_load` is empty,
so both stop on the title screen with no save loaded; `skip_logos` (a test-copy switch) shortens the boot. The copies are
launched one after the other and each is required to report the title menu (the mod's `UI state:` line, page 8
TitleMenu) before any input is sent.

Every mode first requires that the default config turned the flow on: both logs show `TITLEFLOW on: shared-story title
flow (session 1, apply on)` and `TITLEFLOW Continue/Load gate detour installed`, the configs written for both copies have
no title_flow key (title_flow_newgame_lab only in the lab New Game modes), the host's `titleflow status` says
`leader=1` and the guest's `owner_seen=1`.

The default scenario (no env) is the automatic flow a player gets, no lab verb at all. Every Continue is pressed through
`pad.script` (`ENTER` on the title's first row) -- never the lab `titleload` verb, a mod-initiated load that passes the
detour through the thread-local Bypass:

 1 the guest presses Continue while the host is on the title too: the detour refuses it, the guest logs
   `TITLEFLOW refused title load slot 15 255: waiting for the host to release Continue/Load`, and it stays on the title;
 2 the HOST presses Continue itself: the host logs `TITLEFLOW the host loads slot 15 255: the guests are released (nonce
   N, their games continue too)` (and its own Continue is not refused), the guest's coordinator logs `TITLEFLOW
   synchronized load nonce N slot 15 255: asked the game to load` with the same nonce, and both copies reach the world
   (`UI state: gameplay ... world=1`).

`TITLEFLOW_LAUNCHER=1` runs the default scenario on the group a player's launcher makes, not on the kit's own server: the
checkout's launcher hosts on s0 (`--group-host`, its server started by the launcher with its DEFAULT rules: the Friends
preset, no player keys, the launcher's key the owner's and the host's game named by the Steam account it signs in as) and
s1 joins it for the first time (`--group-join 127.0.0.1:49100`: no playthrough of that server yet, so its launcher takes the
host's save into a new shared playthrough); keylessgroup.py. The configs are the launchers' own, with only the test
switches added (auto_continue off, skip_logos, virtual_pad, puppet_probe). Checks before any game starts: both launchers
ran; one server runs from the launcher's folder with `--policy friends`, `--owner` and `--host-account` = a Steam id;
the server has identity none, story_save and cargo on; the host signs in as its Steam account (no /k/, no /t/) and the
joiner as /k/pN; BOTH configs have story_shared (the first-time joiner too) and no title_flow key; the joiner had no
playthrough of the server and now plays a new shared one of it. Once both are on the title: the server's players are the
host account and pN, the host's status says leader=1 and the guest's owner_seen=1; then the default scenario. The ending
stops the launcher's server by its exact path and puts each copy's launcher state back.

`TITLEFLOW_NEWJOIN=1` (with TITLEFLOW_LAUNCHER=1) is a New Game together: s0 has no save first (the empty baseline `nosave` in the
save baselines folder), so the host's launcher has nothing to share and only tells the server the host plays the shared story.
Checks: the server's story-save says generation 0 and `host_shared`; the joiner plays a new, EMPTY shared playthrough of the
server (`new_together`, no title, no host fingerprint) beside its own; both configs story_shared; both games reach the title with
the flow on, the host leads and the guest sees the owner. The scenario stops there (the host has no save to Continue).

`TITLEFLOW_RELEASE=lab-continue` / `lab-any` keep the older lab-verb scenario (renamed from continue/any): the host sends
`titleflow gate` (the guest's `titleflow status` reports `directive=gate_load#N`), the guest's pad Continue is refused,
then `titleflow allow continue` makes the guest's coordinator log the synchronized load and reach the world; `lab-any`
sends `titleflow allow any` and presses Continue again through `pad.script`, so the game's own Continue call is what the
gate lets through (and no synchronized load is triggered).

`TITLEFLOW_NEWGAME_TOGETHER=1` is the automatic synchronized New Game (never together with TITLEFLOW_NEWGAME/_DIRECT/
_PAIRED; it arms the same title-instance observation). The host walks its own native New Game panels (the staged walk
below) and accepts with the native Enter; with its accept and world evidence it must log `TITLEFLOW the host started a
New Game: the guests' Continue/Load is held (nonce N) so they start New Game too`. The guest's `titleflow status` then
shows `directive=start_newgame#N(`, its log `TITLEFLOW host started synchronized New Game (nonce N difficulty D);
Continue/Load gated: start New Game too (or ready, or the host cancels)`, a guest pad Continue is refused with
`TITLEFLOW refused title load slot 15 255: synchronized New Game is active` and it stays on the title; then the guest walks
its own native panels (a second staged walk, prefix guest_newgame) and accepts with its native Enter, with its own
`ng_accept=1` / `ng_world=1` evidence. Nobody's New Game is started by the mod (no lab verb, no `TITLEFLOW direct
dispatched`). Both copies disarm the observation at the end.

The default and lab scenarios start no New Game (`titleflow ready/newgame` are not used). `TITLEFLOW_NEWGAME=1` is the opt-in native
New Game observation mode (title-flow.md "Not yet"): both copies arm `titleflow observe on` on the title, then s0 walks
the game's own New Game panels **one input at a time**. After every `pad.script` it reads the actual UI state (page,
focused row and its text, open dialog) and only sends the next input when the observation is a stage the static panel
path expects. The path (build 13300582; partner notes and OpenStrand's pinned `mod/titleflow.h`):
title row -> the "start a new game?" dialog -> its OK -> difficulty list -> difficulty accept -> the difficulty's
confirm OK -> text-size list -> text-size accept (`OnPressAcceptFontSize` 0x3279dd0, the native New Game start). That
is five ENTERs after the DOWN (the row itself, then four more). The four-press run did not observe the native accept. Each
observation is kept in `newgame_stages`; the last UI line and `titleflow status` are saved even when a stage or the
accept times out. An unknown stage fails closed: no further input is sent.

It requires `ng_accept=1 ng_start_type=1` on s0 with `ng_accept_this` equal to the title instance observed before the
press, `ng_lock_seen=1` (the input lock the accept takes, latched by the mod's opt-in observation callback while the
title is up so it is still reported after the world starts), then `ng_world=1` (the flow end starts the world). The guest,
which presses nothing, must report `ng_accept=0` and stay on the title. Both copies disarm at the end. The standard
ending stops the games, restores their configs, checks fault records, compares the real saves (`saves_unchanged`, the
original-save isolation), verifies both copies and restores ep1.

`TITLEFLOW_NEWGAME_DIRECT=1` with `TITLEFLOW_NEWGAME=1` replaces the host's last Enter with the one-shot
disposable lab call. It requires the same native pre-accept fields, host authority, and the guest's receipt
of the host's nonce. The guest remains unready and stays on title. This is the unready single-host control.

`TITLEFLOW_NEWGAME_PAIRED=1` (with `TITLEFLOW_NEWGAME=1`, never together with `..._DIRECT`) is the separate paired
acceptance. Both copies walk the same staged native panels to their own text-size panel and must read the same
difficulty byte. The host (leader) directs `titleflow newgame DIFF`; the guest hears the authenticated nonce but stays
unready, and its first `titleflow direct NONCE` is refused (`local_not_ready`) without spending its one-shot proof.
The guest then readies explicitly for that nonce, and each copy spends exactly one bounded direct call on the same
nonce (a second same-nonce call on either is refused). The direct call replaces the fifth Enter on both copies, so
neither sends it. Each copy's own status must report start type 1 on the instance observed before the walk, the input
lock it took and its own world with a nonzero flow time. After both calls, the shared observed first-run driver
(`titleflow_ui.complete_first_run`) leaves one input on each pinned screen: Screen Brightness row -> its Confirm ->
birthday month "1|1" -> birthday day "1|1" -> "Is this your birthday?" -> the DOOMS text. The exit the game shows is
its opening cutscene (`UI state: cutscene flags=Cutscene+Movie ... world=1`), not a gameplay UI, so the run proves
that state on both copies (`newgame_paired_reached_state_sN` names gameplay or cutscene); an unpinned screen sends no
further input and is reported with its UI line. Release and automatic dispatch stay off.

Tuning: `TITLEFLOW_NEWGAME_ROW` (default 1), `TITLEFLOW_NEWGAME_STEP_SECONDS` (default 25 per stage),
`TITLEFLOW_NEWGAME_DIALOG_TRIES` (default 2 focus moves) and `TITLEFLOW_NEWGAME_DIALOG_KEY` (default LEFT; the game's
dialogs focus the last button, so an OK is reached from a Cancel focus by moving left).

Not proven here: the live automatic flows (release by the host's own Continue, synchronized New Game) have not been run
from this kit (game-free plan and fake-game tests only); the exact dialog button names are read live and reported; the row
and panel order are static RE only. Port: 48023; the server's own loopback port pair.
"""
from feature_smoke import entry, parallel
import os
import re
import sys
import time
import traceback
from functools import partial

from titleflow_ui import (button_kind, complete_first_run, first_run_reached, first_run_transient, focus_id, parse_ui,
                          stage_of, stage_plan, title_continue, title_row)


RELEASES = ('', 'auto', 'lab-continue', 'lab-any')
LAUNCHER_SWITCHES = dict(auto_continue=False, auto_load='', skip_logos=True, virtual_pad=True, puppet_probe=True)   # the only additions


def release_mode():
    """TITLEFLOW_RELEASE: empty/auto (the automatic flow), lab-continue or lab-any (the older lab-verb scenario)."""
    value = os.environ.get('TITLEFLOW_RELEASE', '').strip()
    if value not in RELEASES:
        raise ValueError(f'TITLEFLOW_RELEASE={value!r}: use lab-continue or lab-any (renamed from continue/any); '
                         'unset for the automatic flow')
    return 'auto' if value in ('', 'auto') else value


def together_mode():
    """TITLEFLOW_NEWGAME_TOGETHER=1: the automatic synchronized New Game; separate from every lab New Game mode."""
    if os.environ.get('TITLEFLOW_NEWGAME_TOGETHER') != '1':
        return False
    others = [k for k in ('TITLEFLOW_NEWGAME', 'TITLEFLOW_NEWGAME_DIRECT', 'TITLEFLOW_NEWGAME_PAIRED')
              if os.environ.get(k) == '1']
    if others:
        raise ValueError('TITLEFLOW_NEWGAME_TOGETHER is a separate opt-in; it never runs together with ' + ', '.join(others))
    return True


def newgame_plan():
    """The optional modes' dry plan (game-free): read before the rest of this module runs on --dry.

    The plan is the staged walk in titleflow_ui.stage_plan: one input per stage, the actual UI observation reported
    after each, and no input after an observation that is not an expected stage."""
    release = release_mode()
    together = together_mode()
    row = int(os.environ.get('TITLEFLOW_NEWGAME_ROW', '1') or 1)
    common = ['both logs show `TITLEFLOW on:` and the gate detour installed (the default config turned the flow on)',
              'the written configs have story_shared and no title_flow/title_flow_apply/title_flow_session key',
              'host status leader=1, guest status owner_seen=1']
    if together:
        return {'scenario': {
            'mode': 'newgame-together', 'config': 'story_shared, no title_flow keys, owned keys server',
            'steps': common + [
                'both copies arm the title-instance observation',
                'the host walks its native New Game panels (staged, fail-closed) and accepts with the native Enter',
                'host accept (start type 1, same instance, input lock) and world evidence',
                'host logs: the host started a New Game: the guests\' Continue/Load is held (nonce N)',
                'guest status directive=start_newgame#N( and its log: host started synchronized New Game (nonce N)',
                'guest pad Continue refused: synchronized New Game is active; the guest stays on the title',
                'the guest walks its own native panels (prefix guest_newgame) and accepts with its native Enter',
                'guest accept and world evidence of its own; both observations disarmed',
                'no lab verb and no mod-started New Game'],
            'proves': 'the host\'s native New Game holds the guest\'s Continue/Load and the guest then starts its own '
                      'native New Game'},
            'newgame_together': {'row': row, 'stages': stage_plan(row), 'accept': 'native pad Enter on both copies'}}
    if os.environ.get('TITLEFLOW_NEWGAME') != '1':
        if release == 'auto':
            steps = common + ['the guest\'s pad Continue is refused (waiting for the host) and it stays on the title',
                              'the host\'s own pad Continue (no lab verb): host release line (slot 15 255, nonce N)',
                              'the guest logs the synchronized load with the same nonce (slot 15 255)',
                              'both copies reach the world']
        else:
            steps = common + ['the host sends titleflow gate; the guest\'s pad Continue is refused',
                              'titleflow allow ' + release.split('-')[1] + ' releases it: '
                              + ('the guest\'s synchronized load' if release == 'lab-continue'
                                 else 'the guest\'s own Continue passes the gate'),
                              'the guest reaches the world']
        if os.environ.get('TITLEFLOW_LAUNCHER') == '1' and os.environ.get('TITLEFLOW_NEWJOIN') == '1':
            return {'scenario': {'mode': 'launcher-newjoin', 'config': "the launchers' own configs (s0 --group-host with NO save, s1 a first-time --group-join)",
                                 'server': 'started by the host launcher: Friends preset, no player keys; no story save, host_shared true',
                                 'steps': ['s0 has no save (baseline nosave): nothing for the host launcher to share, it only says it plays the shared story',
                                           'the server has generation 0 and host_shared true',
                                           'the joiner plays a new, empty shared playthrough of the server (new_together), both configs story_shared',
                                           'both games on the title with the flow on, the host leader and the guest seeing the owner']}}
        if os.environ.get('TITLEFLOW_LAUNCHER') == '1' and release == 'auto':
            return {'scenario': {'mode': 'launcher', 'config': "the launchers' own configs (s0 --group-host, s1 a first-time --group-join) plus "
                                 + ', '.join(sorted(LAUNCHER_SWITCHES)),
                                 'server': 'started by the host launcher: Friends preset, no player keys, --owner, --host-account',
                                 'steps': ['both launchers ran; the server command line and rules; host signs in as Steam, joiner as /k/pN',
                                           'both configs story_shared, no title_flow keys; the joiner plays a new shared playthrough of the server']
                                          + common + ['the server players are the host account and pN',
                                                      'guest pad Continue refused; host pad Continue releases; both in the world']}}
        return {'scenario': {'mode': release, 'config': 'story_shared, no title_flow keys, owned keys server',
                             'steps': steps}}
    direct = os.environ.get('TITLEFLOW_NEWGAME_DIRECT') == '1'
    paired = os.environ.get('TITLEFLOW_NEWGAME_PAIRED') == '1'
    if direct and paired:
        raise ValueError('TITLEFLOW_NEWGAME_DIRECT and TITLEFLOW_NEWGAME_PAIRED are separate opt-ins; choose one')
    stages = stage_plan(row)
    if direct:
        accept, accept_commands = 'one-shot lab direct call', ['titleflow newgame DIFF', 'titleflow direct NONCE']
    elif paired:
        accept = 'one lab direct call per copy for one nonce'
        accept_commands = ['titleflow newgame DIFF (host leader)',
                           'titleflow direct NONCE (guest, refused before Ready)',
                           'titleflow ready DIFF (guest)', 'titleflow direct NONCE (guest)',
                           'titleflow direct NONCE (host)']
    else:
        accept, accept_commands = 'native pad Enter', []
    result = {'newgame': {'row': row, 'stages': stages, 'accept': accept, 'accept_commands': accept_commands,
                          'preflight': direct or paired or os.environ.get('TITLEFLOW_NEWGAME_PREFLIGHT') == '1',
                          'preaccept': ('start type -1 (the pinned constructor sentinel), the Normal/coordinated '
                                        'difficulty byte, nonzero cue/fade pointers and a known-clear input lock'),
                          'proves': 'the native New Game accept (start type 1 on the observed title instance), the input '
                                    'lock it takes, and the world the flow end starts'}}
    if direct:
        stages[-1]['input'] = 'titleflow direct NONCE after the guest receives the directive'
    elif paired:
        stages[-1]['input'] = 'stop at the text-size panel on both copies: the paired direct call replaces the last Enter'
        result['newgame']['paired'] = {
            'both_slots': [0, 1],
            'difficulty': 'the native difficulty byte read on both text-size panels; the two must match',
            'commands': ['titleflow newgame DIFF (host leader)', 'titleflow direct NONCE (guest before Ready: refused)',
                         'titleflow ready DIFF (guest)', 'titleflow direct NONCE (guest)', 'titleflow direct NONCE (host)',
                         'titleflow direct NONCE again on each copy (refused)'],
            'requires': 'the guest Ready carries the host directive nonce; each copy reports its own accept, input lock '
                        'and world; neither copy sends the fifth Enter',
            'proves': 'two native start calls on one authenticated synchronized nonce after explicit readiness'}
    return result


entry('titleflow', __doc__, __file__, extra=newgame_plan)
from group_live import Live, until

live = Live('titleflow', sys.argv[1], 48023)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log = live.check, live.report, live.ds, live.log

TITLE_ROW = int(os.environ.get('TITLEFLOW_TITLE_ROW', '0') or 0)
LAUNCHER = os.environ.get('TITLEFLOW_LAUNCHER') == '1'
NEWJOIN = os.environ.get('TITLEFLOW_NEWJOIN') == '1'   # with TITLEFLOW_LAUNCHER: the host has no save on the server (a New Game together)
if NEWJOIN and not LAUNCHER:
    raise SystemExit('TITLEFLOW_NEWJOIN needs TITLEFLOW_LAUNCHER=1')
OBSERVE = os.environ.get('TITLEFLOW_OBSERVE') == '1'
NEWGAME = os.environ.get('TITLEFLOW_NEWGAME') == '1'
TOGETHER = together_mode()
NG_DIRECT = NEWGAME and os.environ.get('TITLEFLOW_NEWGAME_DIRECT') == '1'
NG_PAIRED = NEWGAME and os.environ.get('TITLEFLOW_NEWGAME_PAIRED') == '1'
if LAUNCHER and (NEWGAME or TOGETHER or OBSERVE or release_mode() != 'auto'):
    raise SystemExit('TITLEFLOW_LAUNCHER runs the default scenario only (no New Game, observation or lab release mode)')
if NG_DIRECT and NG_PAIRED:
    raise SystemExit('TITLEFLOW_NEWGAME_DIRECT and TITLEFLOW_NEWGAME_PAIRED are separate opt-ins; choose one')
NEWGAME_ROW = int(os.environ.get('TITLEFLOW_NEWGAME_ROW', '1') or 1)
NG_PREFLIGHT = NG_DIRECT or NG_PAIRED or os.environ.get('TITLEFLOW_NEWGAME_PREFLIGHT') == '1'
NG_STEP_TIMEOUT = float(os.environ.get('TITLEFLOW_NEWGAME_STEP_SECONDS', '25'))
NG_DIALOG_TRIES = int(os.environ.get('TITLEFLOW_NEWGAME_DIALOG_TRIES', '2') or 2)
NG_DIALOG_KEY = (os.environ.get('TITLEFLOW_NEWGAME_DIALOG_KEY', 'LEFT') or 'LEFT').strip().upper()
RELEASE = release_mode()   # auto (the host's own Continue), lab-continue or lab-any (the lab verbs)
TITLE_TIMEOUT = float(os.environ.get('TITLEFLOW_TITLE_SECONDS', '300'))
WORLD_TIMEOUT = float(os.environ.get('TITLEFLOW_WORLD_SECONDS', '300'))
NEWGAME_TIMEOUT = float(os.environ.get('TITLEFLOW_NEWGAME_SECONDS', '120'))
CONTINUE = (15, 255)   # world/orderflags.h TitleSaveContinueType/TitleSaveContinueIndex, the game's Continue call
GATE_INSTALLED = 'TITLEFLOW Continue/Load gate detour installed'
FLOW_ON = 'TITLEFLOW on: shared-story title flow (session 1, apply on)'
TITLE_FLOW_KEYS = ('title_flow', 'title_flow_apply', 'title_flow_session')   # none of them may be in a written config
WAITING_REASON = 'waiting for the host to release Continue/Load'
NEWGAME_REASON = 'synchronized New Game is active'
REFUSED = re.compile(r'TITLEFLOW refused title load slot (\d+) (\d+): (.*)')
RELEASED = re.compile(r'TITLEFLOW synchronized load nonce (\d+) slot (\d+) (\d+): asked the game to load')
HOST_LOADS = re.compile(r'TITLEFLOW the host loads slot (\d+) (\d+): the guests are released \(nonce (\d+), '
                        r'their games continue too\)')
HOST_NEWGAME = re.compile(r"TITLEFLOW the host started a New Game: the guests' Continue/Load is held \(nonce (\d+)\) "
                          r'so they start New Game too')
GUEST_NEWGAME = re.compile(r'TITLEFLOW host started synchronized New Game \(nonce (\d+) difficulty (\d+)\); '
                           r'Continue/Load gated: start New Game too \(or ready, or the host cancels\)')
STATUS = re.compile(r'TITLEFLOW status: (.*)')
ADAPTER = re.compile(r'^TITLEFLOW adapter: ([^\n]+)', re.M)
DIRECT_RECEIPT = re.compile(r'^TITLEFLOW direct (dispatched|aborted) \(([a-z_]+)\): ([^\n]*)', re.M)


def pad_continue():
    """The title's first row is Continue (the latest save); pad.script only, never the lab titleload verb."""
    return ['wait 800'] + ['tap DOWN', 'wait 700'] * TITLE_ROW + ['tap ENTER', 'wait 4000']


CONFIGURED = {}   # slot -> the config dict configure() last saw (judged after setup: the default config proof)


def configure(c, slot):
    # No automatic load: both copies must stop at the title. The server rules are set in setup() and checked from it.
    # No title_flow key at all: story_shared (what the launcher writes) is what turns the flow and the gate on by default.
    c.update(auto_continue=False, auto_load='', skip_logos=True, story_shared=True)
    # The owned keys server (the host is the owner), as a player's launcher-hosted group has it.
    live.keys_configure(c, slot)
    if (NG_DIRECT and slot == 0) or NG_PAIRED:
        c.update(title_flow_newgame_lab=True)
    if os.environ.get('TITLEFLOW_OVERLAY') == '0': c.update(overlay=False)   # the title without the card
    CONFIGURED[slot] = c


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


def wait_for_paired_gameplay(slot):
    """After both native accepts, drive the observed first-run setup to its positive world read.

    The shared driver in titleflow_ui reads the exact pin of every screen before one input, re-reads after it, and
    accepts either gameplay (world=1, no Setup/SystemPause) or the opening cutscene state the game actually shows.
    Anything unpinned stops the walk with a documented reason and no further input.
    """
    def read(predicate, timeout):
        return live.wait_ui(slot, predicate, timeout)

    def send(key):
        result = live.pad_done(slot, [f'tap {key}', 'wait 800'], timeout=15)
        return result if result and result.startswith('PAD script finished') else ''

    state = live.wait_ui(slot, lambda line: bool(first_run_reached(line)) or not first_run_transient(line),
                         WORLD_TIMEOUT)
    if not state:
        report[f'newgame_paired_setup_s{slot}'] = []
        report[f'newgame_paired_first_run_skip_s{slot}'] = dict(
            kind='first_run_unavailable',
            why=f'no first-run setup page or positive world appeared within {WORLD_TIMEOUT} s')
        return ''
    outcome = complete_first_run(state, read, send, step_seconds=NG_STEP_TIMEOUT, settle_seconds=WORLD_TIMEOUT)
    report[f'newgame_paired_setup_s{slot}'] = [dict(step) for step in outcome.steps]
    report[f'newgame_paired_reached_state_s{slot}'] = outcome.reached
    report[f'newgame_paired_gameplay_ui_s{slot}'] = (outcome.last_ui or '')[:200]
    if not outcome.done:
        report[f'newgame_paired_first_run_skip_s{slot}'] = dict(kind=outcome.skip_kind, why=outcome.why)
        return ''
    return outcome.last_ui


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


def press_guest_continue():
    """The guest's Continue through pad.script (never the lab titleload verb); returns the refusal match, if any."""
    mark = len(log(1))
    pad_result = live.pad_done(1, pad_continue(), timeout=40)
    report['pad_continue_gated'] = pad_result[:160]
    return wait_log(1, REFUSED, 20, mark)


def title_pictures(name):
    """Each game's title screen, a file of its own per game; the menu has to be in it (seen by eye)."""
    for slot in (0, 1): report[f'picture_{name}_s{slot}'] = ds(slot, 'shot', f'{name}-s{slot}')[-160:]


def guest_refused_waiting():
    """The guest's Continue is refused while the host holds Continue/Load (the lab gate or the automatic one)."""
    title_pictures('before')
    refused = press_guest_continue()
    live.require('guest_continue_refused', refused)
    if refused:
        check('refusal_is_continue_slot', (int(refused.group(1)), int(refused.group(2))) == CONTINUE)
        check('refusal_waits_for_leader', refused.group(3).strip() == WAITING_REASON)
        report['refusal'] = refused.group(0)[:240]
    after = title_state(1)
    report['after_refusal_s1'] = (after or '')[:200]
    check('guest_not_in_world_after_refusal', not in_world(after))
    check('guest_still_on_title_after_refusal', title_screen(after))
    # The card on the title says it (mod/cards.h): the host hosts, the guest waits for him.
    if os.environ.get('TITLEFLOW_OVERLAY') != '0':
        check('host_card', re.search(r'^CARD title: You host this story$', log(0), re.M) is not None)
        check('guest_card_waits', re.search(r'^CARD title: You joined .* \(waits\)$', log(1), re.M) is not None)
    for wait in (0, 6): time.sleep(wait); title_pictures(f'refused{wait}')
    # The menu is still there: a refusal after the game's own fade left a black screen (live tc4).
    for slot in (0, 1): check(f'held_before_the_fade_s{slot}', 'TITLEFLOW Continue is held before the title fades' in log(slot))
    lit = re.search(r'"mean":([0-9.]+)', report['picture_refused6_s1'])   # the title about 110, a black screen with the card 2
    check('guest_title_not_black', bool(lit) and float(lit.group(1)) > 40)


class StagedNewGame:
    """One input per stage, with the actual UI observation and the last one saved on every timeout.

    The flow never sends the next input from a blind plan: each `press` first waits for its pad script to finish and
    then for the expected screen. A timeout or an unrecognized screen records the last UI/status and raises before the
    next input. SLOT selects the copy; PREFIX names this walk's checks and report keys, so the paired mode can walk both
    copies independently while the single-copy mode keeps its original `newgame_*` names.
    """

    def __init__(self, slot=0, prefix='newgame'):
        self.slot = slot
        self.prefix = prefix
        self.stages = []
        self.last_ui = ''
        self.last_status = ''
        self.seen_lock = False
        report[self.key('stages')] = self.stages

    def key(self, suffix):
        return f'{self.prefix}_{suffix}'

    def note(self, stage, state='', **extra):
        record = {'stage': stage}
        if state:
            record['ui'] = state[:700]
        record.update(extra)
        self.stages.append(record)
        report[self.key('stages')] = self.stages
        if state:
            self.last_ui = state
            report[self.key('last_observation')] = state[:900]
        return record

    def status(self, timeout=8):
        line = read_status(self.slot, timeout=timeout)
        if line:
            self.last_status = line
            report[self.key('last_status')] = line[:900]
            if 'ng_lock_seen=1' in line:
                self.seen_lock = True
        return line

    def fresh_ui(self):
        try:
            return live.ui(self.slot, timeout=3)
        except Exception:
            return ''

    def fail(self, stage, why, state=''):
        # Save the freshest observation before anything raises: a timed-out flow must still leave the screen it saw.
        state = state or self.fresh_ui() or self.last_ui
        self.note('failed_' + stage, state, why=why)
        report[self.key('failed_stage')] = stage
        report[self.key('failure')] = why
        check(self.key('stage_' + stage), False)
        raise RuntimeError(self.key(stage))

    def wait(self, stage, predicate, timeout):
        state = live.wait_ui(self.slot, predicate, timeout)
        if not state:
            self.fail(stage, f'{stage}: no expected UI within {timeout} s')
        self.note(stage, state)
        check(self.key('stage_' + stage), True)
        return state

    def run_pad(self, stage, script):
        """Run one pad script and fail closed when the mod did not finish (or refused) it."""
        result = live.pad_done(self.slot, script, timeout=15)
        self.note(stage + '_pad', pad=' '.join(script), result=result or '')
        if not result or result.startswith('no PAD') or 'FAILED' in result or 'refused' in result:
            self.fail(stage, f'the pad script did not run: {result}', self.fresh_ui())
        return result

    def press(self, tokens, stage, predicate, timeout):
        self.run_pad(stage, ['wait 120'] + list(tokens))
        return self.wait(stage, predicate, timeout)

    def dialog_ok(self, stage, after):
        """Press the dialog's OK, moving off a focused Cancel/No first (the game's dialogs start on the last button).

        Unknown button text fails closed: the last observation is the evidence needed to tune the next run.
        """
        state = self.last_ui
        tries = 0
        while True:
            ui = parse_ui(state)
            kind = button_kind(ui)
            self.note(stage + '_focus', state or self.last_ui, button=kind)
            if kind == 'ok':
                return self.press(['tap ENTER', 'wait 400'], stage, after, NG_STEP_TIMEOUT)
            if kind == 'unknown':
                shown = f'focus={ui.focus_name or "?"} text="{ui.focus_text}"' if ui else 'no readable UI line'
                self.fail(stage, f'the dialog focus is not an OK/Cancel button ({shown})', state or self.last_ui)
            if tries >= NG_DIALOG_TRIES:
                self.fail(stage, f'the dialog focus stayed {kind} after {tries} {NG_DIALOG_KEY} press(es)',
                          state or self.last_ui)
            previous = focus_id(ui)
            state = self.press([f'tap {NG_DIALOG_KEY}', 'wait 300'], f'{stage}_move_{tries + 1}',
                               lambda s, previous=previous: (stage_of(s) == 'dialog' and parse_ui(s) is not None
                                                             and focus_id(parse_ui(s)) != previous),
                               NG_STEP_TIMEOUT)
            tries += 1

    def enter_pads(self):
        """How many pad scripts this walk sent with an ENTER (the direct modes must not send the fifth)."""
        return sum('tap ENTER' in r.get('pad', '') for r in self.stages)

    def finish(self):
        report[self.key('last_observation')] = self.last_ui[:900] if self.last_ui else '(no UI line)'
        report[self.key('last_status')] = self.last_status[:900] if self.last_status else '(no status line)'
        report[self.key('stages')] = self.stages


def _changed(previous, state):
    ui, old = parse_ui(state), parse_ui(previous)
    return ui is not None and (old is None or ui.focus_id != old.focus_id)


def _after_title_move(previous):
    """The plain title after a UP/DOWN: a different focused row, still the title, no dialog."""
    def predicate(state):
        if not _changed(previous, state):
            return False
        ui = parse_ui(state)
        return bool(ui and ui.title_page and not ui.dialog_open and ui.focus_known and ui.focus_text
                    and stage_of(state) == 'title')
    return predicate


def _after_stage(previous, *expected):
    def predicate(state):
        return _changed(previous, state) and stage_of(state) in expected
    return predicate


def read_preaccept(flow, state):
    """The read-only adapter line at the text-size panel (preflight): the documented pre-accept fields or a fail-closed."""
    prefix = flow.prefix
    mark = len(log(flow.slot))
    ds(flow.slot, 'cmd', 'puppet.cargo', 'titleflow', 'adapter')
    observed = until(lambda: ADAPTER.search(log(flow.slot)[mark:]), 15, .5)
    fields = dict(re.findall(r'\b(ng_[a-z_]+)=([^ ]+)', observed[1])) if observed else {}
    report[prefix + '_preaccept'] = fields
    required = {'ng_start_type_now', 'ng_diff_byte', 'ng_cue', 'ng_fade_cb', 'ng_lock_now'}
    if fields.get('ng_panel_fontsize') != '1' or not required <= fields.keys():
        flow.fail('preaccept_read', 'the native text-size panel fields were unreadable', state)
    check(prefix + '_preaccept_read', True)
    # The exact live values documented on 2026-12-11: the pinned constructor/page-init sentinel -1, the
    # Normal difficulty byte, nonzero cue/fade pointers and a clear (known) input lock. The old lockSeen
    # latch is separate evidence and must not be treated as a started flow by the guard.
    try:
        diff = int(fields.get('ng_diff_byte', ''), 0)
    except ValueError:
        diff = -1
    if (fields.get('ng_start_type_now') != '-1' or not 0 <= diff <= 4
            or fields.get('ng_cue') in (None, '0x0', '0') or fields.get('ng_fade_cb') in (None, '0x0', '0')
            or fields.get('ng_lock_now') != '0'):
        flow.fail('preaccept_sentinel',
                  'the text-size panel is not the documented pre-accept state '
                  f'(start type {fields.get("ng_start_type_now")}, difficulty {fields.get("ng_diff_byte")}, '
                  f'cue {fields.get("ng_cue")}, fade {fields.get("ng_fade_cb")}, lock {fields.get("ng_lock_now")})',
                  state)
    check(prefix + '_preaccept_sentinel', True)
    return fields


def walk_to_text_size(flow):
    """Walk one copy's own native New Game panels up to the text-size panel (never the final Enter).

    The stage order and evidence are titleflow_ui.stage_plan; every input waits for the observed next screen, and an
    unknown screen fails closed before the next input. The paired mode calls this for both copies; the single-copy mode
    for s0 only. Returns the final UI line and the preflight's read-only fields (empty without NG_PREFLIGHT).
    """
    prefix = flow.prefix
    # 0. The plain title with Continue focused (live: focus=itm_continue#0 text="Continue|Continue").
    state = flow.wait('title_continue', lambda s: title_continue(parse_ui(s)), NG_STEP_TIMEOUT)
    check(prefix + '_title_continue', True)

    # 1. Move the title list focus to the New Game row, reading the focus after every DOWN.
    for i in range(1, max(1, NEWGAME_ROW) + 1):
        previous = state
        state = flow.press(['tap DOWN', 'wait 350'], f'title_row_{i}', _after_title_move(previous), NG_STEP_TIMEOUT)
    ui = parse_ui(state)
    if not title_row(ui, NEWGAME_ROW):
        flow.fail('title_row', f'the title focus did not reach row {NEWGAME_ROW} (focus={ui.focus_name if ui else "?"} '
                               f'text="{ui.focus_text if ui else ""}")', state)
    check(prefix + '_row_selected', True)
    report[prefix + '_row'] = {'index': ui.focus_index, 'name': ui.focus_name, 'text': ui.focus_text}

    # 2. ENTER on New Game: the "start a new game?" dialog (or, on a build that skips it, the difficulty list).
    previous = state
    state = flow.press(['tap ENTER', 'wait 400'], 'dialog', _after_stage(previous, 'dialog', 'difficulty'), NG_STEP_TIMEOUT)
    report[prefix + '_start_dialog'] = stage_of(state) == 'dialog'
    if stage_of(state) == 'dialog':
        state = flow.dialog_ok('dialog_ok', _after_stage(state, 'difficulty'))
    else:
        flow.note('dialog_ok_skipped', state, why='the row ENTER went straight to a list')
    ui = parse_ui(state)
    flow.note('difficulty', state, kind=stage_of(state), focus=ui.focus_text)
    check(prefix + '_difficulty_seen', True)

    # 3. ENTER accepts the focused difficulty: the difficulty's confirm dialog (kind 2), or the text-size list.
    previous = state
    state = flow.press(['tap ENTER', 'wait 400'], 'difficulty_accept', _after_stage(previous, 'dialog', 'fontsize'), NG_STEP_TIMEOUT)
    if stage_of(state) == 'dialog':
        state = flow.dialog_ok('confirm_ok', _after_stage(state, 'fontsize'))
    else:
        flow.note('confirm_ok_skipped', state, why='the difficulty ENTER went straight to the text-size list')
    ui = parse_ui(state)
    flow.note('text_size', state, kind=stage_of(state), focus=ui.focus_text)
    check(prefix + '_text_size_seen', True)

    fields = read_preaccept(flow, state) if NG_PREFLIGHT else {}
    return state, fields


def observed_titles():
    """Both copies' armed title-instance observation read before any input: {slot: its title instance}."""
    pre = {}
    for slot in (0, 1):
        line = wait_status(slot, 'ng_observe=1 ng_instance=1', 20)
        live.require(f'title_observe_before_s{slot}', line)
        live.require(f'title_no_accept_before_s{slot}', 'ng_accept=0' in (line or ''))
        m = re.search(r'ng_this=(0x[0-9a-f]+)', line or '')
        live.require(f'title_instance_before_s{slot}', m)
        pre[slot] = m.group(1) if m else ''
    return pre


def accept_and_world(flow, instance):
    """One copy's native New Game evidence after its text-size ENTER: the accept (start type 1 on the title INSTANCE read
    before the walk, with the input lock it takes) and then the world the flow end starts. Names follow flow.prefix."""
    p = flow.prefix

    def accepted():
        line = flow.status()
        return line if 'ng_accept=1' in line else None
    accept = until(accepted, NEWGAME_TIMEOUT, .2)
    report[f'{p}_accept_status'] = (accept or '')[:500]
    if not accept:
        check(f'{p}_accept', False)
        flow.fail('accept', f'ng_accept=1 did not appear within {NEWGAME_TIMEOUT} s')
    check(f'{p}_accept', True)
    m = re.search(r'ng_accept_this=(0x[0-9a-f]+)', accept)
    check(f'{p}_start_type', 'ng_start_type=1' in accept)
    check(f'{p}_same_instance', bool(m) and m.group(1) == instance and 'ng_same_instance=1' in accept)
    check(f'{p}_lock_seen', flow.seen_lock or 'ng_lock_seen=1' in accept)
    report[f'{p}_accept_this'] = m.group(1) if m else ''

    def worlded():
        line = flow.status()
        return line if 'ng_world=1' in line else None
    world = until(worlded, WORLD_TIMEOUT, .5)
    report[f'{p}_world_status'] = (world or '')[:500]
    if not world:
        check(f'{p}_world', False)
        flow.fail('world', f'ng_world=1 did not appear within {WORLD_TIMEOUT} s')
    check(f'{p}_world', True)
    check(f'{p}_flow_ms', bool(re.search(r'ng_flow_ms=\d+', world)))
    check(f'{p}_lock_seen_final', flow.seen_lock or 'ng_lock_seen=1' in world)


def run_newgame():
    """TITLEFLOW_NEWGAME=1: a normal pad New Game on s0 while both title instances are observed (no lab verb).

    The game's own panels are walked one input at a time (titleflow_ui.stage_plan); the UI line is read after each
    input and an unknown screen fails closed. `pad.script` runs over the game's own ticks, so the status polls below
    happen between inputs; the accept's input lock is short, so the mod's opt-in observation callback latches it
    (`ng_lock_seen`) while the title is still up and every status poll reports the latch. The guest presses nothing
    and must not report an accept. Direct mode substitutes the guarded lab call for the host's last Enter.
    """
    flow = StagedNewGame()
    try:
        pre = observed_titles()
        report['newgame_instances_before'] = {str(k): v for k, v in pre.items()}

        state, fields = walk_to_text_size(flow)
        try:
            diff = int(fields.get('ng_diff_byte', ''), 0) if NG_PREFLIGHT else 2
        except ValueError:
            diff = -1

        if NG_DIRECT:
            send_title = partial(ds, 0, 'cmd', 'puppet.cargo', 'titleflow')
            live.require('newgame_direct_host_authority', wait_status(0, 'leader=1 owner_seen=1', 30))
            mark = len(log(0))
            send_title('newgame', str(diff))
            directive = until(lambda: re.search(r'TITLEFLOW lab newgame: phase=start_newgame[^\n]*\bnonce=([1-9]\d*)\b',
                                                log(0)[mark:]), 20, .5)
            live.require('newgame_direct_directive_sent', bool(directive))
            nonce = int(directive[1])
            report['newgame_direct_nonce'] = nonce
            live.require('newgame_direct_guest_heard', wait_status(1, f'directive=start_newgame#{nonce}(', 35))
            live.require('newgame_direct_host_still_unaccepted', 'ng_accept=0' in read_status(0))
            mark = len(log(0))
            send_title('direct', str(nonce))
            receipt = until(lambda: re.search(r'^TITLEFLOW direct (dispatched|aborted) \([^\n]*', log(0)[mark:], re.M),
                            20, .5)
            report['newgame_direct_receipt'] = receipt[0] if receipt else ''
            live.require('newgame_direct_dispatched', bool(receipt) and receipt[1] == 'dispatched')
        else:
            flow.run_pad('text_size_accept', ['wait 120', 'tap ENTER', 'wait 400'])
        flow.note('text_size_accept_ui', flow.fresh_ui() or flow.last_ui)

        accept_and_world(flow, pre[0])

        guest = read_status(1)
        report['newgame_guest_status'] = (guest or '')[:300]
        check('guest_no_newgame_accept', 'ng_accept=0' in guest)
        check('guest_still_on_title', title_screen(title_state(1)))
        for slot in (0, 1):
            ds(slot, 'cmd', 'puppet.cargo', 'titleflow', 'observe', 'off')
            check(f'title_observation_disarmed_s{slot}', wait_status(slot, 'ng_observe=0 ng_instance=0', 20))
        check('alive', live.alive())
    finally:
        flow.finish()


def run_newgame_together():
    """TITLEFLOW_NEWGAME_TOGETHER=1: the host's native New Game holds the guest's Continue/Load; the guest starts its own.

    No lab verb and no mod-started New Game anywhere: the host walks its own native panels (walk_to_text_size) and
    accepts with the native Enter, exactly as run_newgame does, and reaches its world without any title load. The
    coordinator then announces the host's New Game: the guest's status shows the start_newgame directive and its log
    line, and its pad Continue is refused because a synchronized New Game is active. The guest then walks its own native
    panels (a second staged walk, prefix guest_newgame) and accepts with its own native Enter; each copy's own accept
    and world evidence is read like the host's.
    """
    host, guest = StagedNewGame(0, 'newgame'), StagedNewGame(1, 'guest_newgame')
    try:
        pre = observed_titles()
        report['newgame_instances_before'] = {str(k): v for k, v in pre.items()}
        mark0, mark1 = len(log(0)), len(log(1))

        walk_to_text_size(host)
        host.run_pad('text_size_accept', ['wait 120', 'tap ENTER', 'wait 400'])
        host.note('text_size_accept_ui', host.fresh_ui() or host.last_ui)
        accept_and_world(host, pre[0])

        started = wait_log(0, HOST_NEWGAME, 60, mark0)
        live.require('host_newgame_logged', started)
        nonce = int(started.group(1))
        report['together_nonce'] = nonce
        heard = wait_status(1, f'directive=start_newgame#{nonce}(', 40)
        live.require('guest_hears_newgame', heard)
        report['guest_newgame_directive_status'] = heard[:240]
        line = wait_log(1, GUEST_NEWGAME, 30, mark1)
        live.require('guest_newgame_line', line)
        check('guest_newgame_nonce_matches', int(line.group(1)) == nonce)
        report['guest_newgame_log'] = line.group(0)[:240]
        # Nobody's New Game is started by the mod: the guest has not accepted anything yet.
        check('guest_not_started_by_host', 'ng_accept=0' in read_status(1))

        # While the host's New Game is active the guest's Continue is refused for that reason and it stays on the title.
        refused = press_guest_continue()
        live.require('guest_continue_refused_newgame', refused)
        if refused:
            check('refusal_newgame_is_continue_slot', (int(refused.group(1)), int(refused.group(2))) == CONTINUE)
            check('refusal_newgame_reason', refused.group(3).strip() == NEWGAME_REASON)
            report['refusal_newgame'] = refused.group(0)[:240]
        after = title_state(1)
        report['after_refusal_newgame_s1'] = (after or '')[:200]
        check('guest_not_in_world_after_newgame_refusal', not in_world(after))
        check('guest_still_on_title_after_newgame_refusal', title_screen(after))

        # The guest then starts its own New Game through its native panels.
        walk_to_text_size(guest)
        guest.run_pad('text_size_accept', ['wait 120', 'tap ENTER', 'wait 400'])
        guest.note('text_size_accept_ui', guest.fresh_ui() or guest.last_ui)
        accept_and_world(guest, pre[1])

        check('no_mod_started_newgame', 'TITLEFLOW direct dispatched' not in log(0) + log(1))
        for slot in (0, 1):
            ds(slot, 'cmd', 'puppet.cargo', 'titleflow', 'observe', 'off')
            check(f'title_observation_disarmed_s{slot}', wait_status(slot, 'ng_observe=0 ng_instance=0', 20))
        check('alive', live.alive())
    finally:
        host.finish()
        guest.finish()


def send_titleflow(slot, *args):
    """One supported `titleflow` lab command on SLOT (the plan lists them in the paired dry plan)."""
    return ds(slot, 'cmd', 'puppet.cargo', 'titleflow', *args)


def run_newgame_paired():
    """TITLEFLOW_NEWGAME_PAIRED=1: both copies accept one synchronized New Game nonce through the lab direct call.

    Both copies walk their own native panels to the text-size panel with the same staged inputs (walk_to_text_size) and
    must read the same difficulty byte there. The host (leader) directs `titleflow newgame DIFF`, which authenticates the
    shared nonce. The guest hears it but is unready: its first `titleflow direct NONCE` is refused `local_not_ready` and
    does not spend its one-shot proof. It then readies explicitly for that same nonce, and each copy spends exactly one
    direct call on the nonce. A second same-nonce call on either copy is refused, so the process's one-shot proof bounds
    it. The guest goes first: once the host's next frame sees its own world it withdraws from the shared title flow, and
    the guest's only directive would disappear with it. Each copy's status is read independently for its own accept
    instance, start type, input lock, world and flow time; neither copy sends the fifth Enter (the direct call replaces
    it). Ordinary/automatic dispatch stays fail-closed (the mod's runtime proof is not set by this lab-only mode).
    """
    flows = {slot: StagedNewGame(slot, f'newgame_s{slot}') for slot in (0, 1)}
    try:
        pre = {}
        for slot in (0, 1):
            prefix = flows[slot].prefix
            line = wait_status(slot, 'ng_observe=1 ng_instance=1', 20)
            live.require(prefix + '_observe_before', line)
            live.require(prefix + '_no_accept_before', 'ng_accept=0' in (line or ''))
            m = re.search(r'ng_this=(0x[0-9a-f]+)', line or '')
            live.require(prefix + '_instance_before', m)
            pre[slot] = m.group(1) if m else ''
        report['newgame_paired_instances_before'] = {str(k): v for k, v in pre.items()}

        panels = {}
        for slot in (0, 1):
            _state, panels[slot] = walk_to_text_size(flows[slot])
        both_fontsize = all(fields.get('ng_panel_fontsize') == '1' for fields in panels.values())
        check('newgame_paired_both_fontsize', both_fontsize)
        try:
            diffs = {slot: int(fields.get('ng_diff_byte', ''), 0) for slot, fields in panels.items()}
        except ValueError:
            diffs = {0: -1, 1: -2}
        report['newgame_paired_difficulties'] = {str(k): v for k, v in diffs.items()}
        check('newgame_paired_matching_difficulty', diffs[0] == diffs[1] and 0 <= diffs[0] <= 4)
        if not (both_fontsize and diffs[0] == diffs[1] and 0 <= diffs[0] <= 4):
            check('newgame_paired_panels_ready', False)
            raise RuntimeError('newgame_paired_panels')
        check('newgame_paired_panels_ready', True)
        diff = diffs[0]

        # The leader directs the panel difficulty; the guest hears the authenticated nonce but has not readied.
        live.require('newgame_paired_host_authority', wait_status(0, 'leader=1 owner_seen=1', 30))
        mark = len(log(0))
        send_titleflow(0, 'newgame', str(diff))
        directive = until(lambda: re.search(r'TITLEFLOW lab newgame: phase=start_newgame[^\n]*\bnonce=([1-9]\d*)\b',
                                            log(0)[mark:]), 20, .5)
        live.require('newgame_paired_directive_sent', bool(directive))
        nonce = int(directive[1])
        report['newgame_paired_nonce'] = nonce
        heard = wait_status(1, f'directive=start_newgame#{nonce}(', 35)
        live.require('newgame_paired_guest_heard', heard)
        live.require('newgame_paired_guest_unready', 'phase=waiting ' in heard and 'owner_seen=1 ' in heard)

        # Blind before Ready: the guest's direct call is refused and its one-shot proof is still unspent.
        mark = len(log(1))
        send_titleflow(1, 'direct', str(nonce))
        blind = until(lambda: DIRECT_RECEIPT.search(log(1)[mark:]), 20, .5)
        report['newgame_paired_unready_receipt'] = blind.group(0) if blind else ''
        live.require('newgame_paired_unready_refusal',
                     bool(blind) and blind.group(1) == 'aborted' and blind.group(2) == 'local_not_ready')
        live.require('newgame_paired_unready_no_accept', 'ng_accept=0' in read_status(1))

        # The explicit Ready carries the leader's nonce; the host is already ready as the directing leader.
        send_titleflow(1, 'ready', str(diff))
        ready = wait_status(1, 'phase=ready_newgame', 20)
        live.require('newgame_paired_guest_ready', ready and f'nonce={nonce} ' in ready)
        live.require('newgame_paired_ready_same_directive', f'directive=start_newgame#{nonce}(' in ready)
        host_same = wait_status(0, 'phase=start_newgame', 20)
        live.require('newgame_paired_host_same_nonce', host_same and f'nonce={nonce} ' in host_same)
        live.require('newgame_paired_host_heard_ready', wait_status(0, 'ready=2 ', 20))

        # One bounded direct call per copy on the same nonce; the guest first (see the docstring).
        for slot in (1, 0):
            mark = len(log(slot))
            send_titleflow(slot, 'direct', str(nonce))
            receipt = until(lambda slot=slot, mark=mark: DIRECT_RECEIPT.search(log(slot)[mark:]), 20, .5)
            report[f'newgame_paired_direct_receipt_s{slot}'] = receipt.group(0) if receipt else ''
            live.require(f'newgame_paired_direct_s{slot}',
                         bool(receipt) and receipt.group(1) == 'dispatched' and receipt.group(2) == 'ready')
        # A second call with the same nonce on each copy is refused: each process spends its one-shot proof once.
        for slot in (1, 0):
            mark = len(log(slot))
            send_titleflow(slot, 'direct', str(nonce))
            again = until(lambda slot=slot, mark=mark: DIRECT_RECEIPT.search(log(slot)[mark:]), 20, .5)
            report[f'newgame_paired_repeat_receipt_s{slot}'] = again.group(0) if again else ''
            live.require(f'newgame_paired_repeat_s{slot}',
                         bool(again) and again.group(1) == 'aborted'
                         and again.group(2) in ('lab_proof_used', 'duplicate_nonce'))

        def read_native_world(slot):
            # Capture both native world starts before waiting for either game's first-run menus or intro.
            flow = flows[slot]

            def accepted(flow=flow):
                line = flow.status()
                return line if 'ng_accept=1' in line else None
            accept = until(accepted, NEWGAME_TIMEOUT, .2)
            report[f'newgame_paired_accept_status_s{slot}'] = (accept or '')[:500]
            live.require(f'newgame_paired_accept_s{slot}', accept)
            check(f'newgame_paired_start_type_s{slot}', 'ng_start_type=1' in accept)
            m = re.search(r'ng_accept_this=(0x[0-9a-f]+)', accept)
            report[f'newgame_paired_accept_this_s{slot}'] = m.group(1) if m else ''
            check(f'newgame_paired_same_instance_s{slot}',
                  bool(m) and m.group(1) == pre[slot] and 'ng_same_instance=1' in accept)
            check(f'newgame_paired_lock_s{slot}', flow.seen_lock or 'ng_lock_seen=1' in accept)

            def worlded(flow=flow):
                line = flow.status()
                return line if 'ng_world=1' in line else None
            world = until(worlded, WORLD_TIMEOUT, .5)
            report[f'newgame_paired_world_status_s{slot}'] = (world or '')[:500]
            live.require(f'newgame_paired_world_s{slot}', world)
            check(f'newgame_paired_flow_ms_s{slot}', bool(re.search(r'\bng_flow_ms=[1-9]\d*\b', world or '')))
            check(f'newgame_paired_lock_final_s{slot}', flow.seen_lock or 'ng_lock_seen=1' in (world or ''))

        parallel(lambda slot=slot: read_native_world(slot) for slot in (0, 1))
        gameplay = parallel(lambda slot=slot: wait_for_paired_gameplay(slot) for slot in (0, 1))
        for slot, state in enumerate(gameplay):
            reached = report.get(f'newgame_paired_reached_state_s{slot}', '')
            # The positive read is gameplay (world=1, no Setup/SystemPause) or the opening cutscene; the exact
            # one this build showed is in newgame_paired_reached_state_sN.
            check(f'newgame_paired_reached_s{slot}', bool(state) and reached in ('gameplay', 'cutscene'))

        # No fifth Enter on either copy: the direct call replaced the text-size accept.
        for slot in (0, 1):
            enters = flows[slot].enter_pads()
            report[f'newgame_paired_pad_enters_s{slot}'] = enters
            check(f'newgame_paired_no_extra_enter_s{slot}', enters == 4)
            check(f'newgame_paired_no_text_size_accept_s{slot}',
                  not any(r['stage'] == 'text_size_accept_pad' for r in flows[slot].stages))

        for slot in (0, 1):
            ds(slot, 'cmd', 'puppet.cargo', 'titleflow', 'observe', 'off')
            check(f'newgame_s{slot}_observation_disarmed', wait_status(slot, 'ng_observe=0 ng_instance=0', 20))
        check('alive', live.alive())
    finally:
        for flow in flows.values():
            flow.finish()


def observation_tail():
    """TITLEFLOW_OBSERVE=1: the guest's title instance is invalidated by the load; both observations are disarmed."""
    after_load = wait_status(1, 'ng_observe=1 ng_instance=0', 20)
    report['title_observation_after_load'] = after_load
    check('title_observation_invalidated', after_load)
    for slot in (0, 1):
        ds(slot, 'cmd', 'puppet.cargo', 'titleflow', 'observe', 'off')
        check(f'title_observation_disarmed_s{slot}', wait_status(slot, 'ng_observe=0 ng_instance=0', 20))


def judge_launcher_group(group):
    """TITLEFLOW_LAUNCHER: what the two launchers did, before any game starts (keylessgroup.Pair.start's answer)."""
    port, key = group['port'], group['key']
    report['launcher_group'] = {k: group.get(k) for k in ('host_exit', 'join_exit', 'server', 'session')}
    live.require('host_launcher_ran', group.get('host_exit') == 0 and group['configs_changed'].get(0))
    server = group.get('server', {})
    live.require('launcher_started_one_server', server.get('running') == 1)
    command = server.get('command', '')
    account = re.search(r'"--host-account" "([^"]*)"', command)
    report['host_account'] = account.group(1) if account else None
    check('server_default_rules', '"--policy" "friends"' in command and '--policy-set' not in command)
    check('server_owner_key', re.search(r'"--owner" "[0-9a-f]{64}"', command) is not None)
    live.require('server_host_account_steam', account is not None and re.fullmatch(r'7656\d{13}', account.group(1)) is not None)
    joined = group.get('join_report', {})
    live.require('join_launcher_ran', group.get('join_exit') == 0 and joined.get('start') is True and group['configs_changed'].get(1))
    host, guest = group['configs'][0], group['configs'][1]
    report['launcher_configs'] = {slot: {k: c.get(k) for k in ('online_server', 'player_id', 'story_shared', 'session', 'title_flow')}
                                  for slot, c in group['configs'].items()}
    check('host_signs_in_as_steam', host.get('online_server') == f'http://127.0.0.1:{port}/{key}/auth/ds')
    check('joiner_signs_in_by_name', guest.get('online_server') == f'http://127.0.0.1:{port}/{key}/k/p{guest.get("player_id")}/auth/ds')
    check('joiner_account_reported', joined.get('account') == f'p{guest.get("player_id")}')
    for slot in (0, 1):
        CONFIGURED[slot] = group['configs'][slot]
    # The first-time joiner: no playthrough of this server before, the new shared one active now.
    before, after = group.get('joiner_before') or {}, group.get('joiner_after') or {}
    server_id = (joined.get('policy') or {}).get('server', '')
    report['joiner_playthroughs'] = {'before': [(p.get('kind'), p.get('server_id')) for p in before.get('playthroughs', [])],
                                     'after': [(p.get('kind'), p.get('server_id'), p.get('id') == after.get('active')) for p in after.get('playthroughs', [])]}
    check('joiner_first_time', bool(server_id) and not any(p.get('server_id') == server_id for p in before.get('playthroughs', [])))
    active = next((p for p in after.get('playthroughs', []) if p.get('id') == after.get('active')), {})
    live.require('joiner_plays_the_groups_story', active.get('kind') == 'shared' and active.get('server_id') == server_id)
    if NEWJOIN:
        # A New Game together: the host had no save to share, the joiner still plays the group's playthrough, empty and marked.
        report['joiner_active_playthrough'] = {k: active.get(k) for k in ('kind', 'server_id', 'new_together', 'title', 'host_fingerprint')}
        live.require('joiner_playthrough_empty_new_together', active.get('new_together') == '1' and not active.get('host_fingerprint')
                     and not active.get('title'))
        check('joiner_has_one_more_playthrough', len(after.get('playthroughs', [])) == len(before.get('playthroughs', [])) + 1)
    return account.group(1) if account else ''


def run_automatic():
    """The default scenario: the flow a player gets, no lab verb. The guest's Continue is refused while the host is on
    the title; the host's own pad Continue releases the guest, whose game then loads by itself; both reach the world."""
    guest_refused_waiting()
    mark0, mark1 = len(log(0)), len(log(1))
    report['pad_continue_host'] = live.pad_done(0, pad_continue(), timeout=40)[:160]
    loads = wait_log(0, HOST_LOADS, 60, mark0)
    live.require('host_release_logged', loads)
    check('host_release_is_continue_slot', (int(loads.group(1)), int(loads.group(2))) == CONTINUE)
    report['host_release'] = loads.group(0)[:240]
    check('host_continue_not_refused', not REFUSED.search(log(0)[mark0:]))
    released = wait_log(1, RELEASED, 60, mark1)
    live.require('guest_synchronized_load', released)
    check('guest_load_is_continue_slot', (int(released.group(2)), int(released.group(3))) == CONTINUE)
    check('release_nonce_matches', released.group(1) == loads.group(3))
    report['release'] = released.group(0)[:240]
    for slot in (0, 1):
        world = live.wait_ui(slot, in_world, WORLD_TIMEOUT)
        report[f'world_s{slot}'] = (world or title_state(slot))[:200]
        live.require(f'in_world_s{slot}', world)
    if OBSERVE:
        observation_tail()
    check('alive', live.alive())


def run_lab_release():
    """TITLEFLOW_RELEASE=lab-continue|lab-any: the host holds the gate and releases it with the lab verbs."""
    # 1. The host holds the gate; the guest hears it and is gated.
    mark0 = len(log(0))
    ds(0, 'cmd', 'puppet.cargo', 'titleflow', 'gate')
    live.require('host_gate_sent', until(lambda: 'TITLEFLOW lab gate:' in log(0)[mark0:], 15, .5))
    gated = wait_status(1, 'directive=gate_load#', 40)
    live.require('guest_hears_gate', gated)
    report['guest_gated_status'] = gated[:200]
    # 2. The guest presses Continue through pad.script: the native detour refuses it and the guest stays on the title.
    guest_refused_waiting()
    # 3. The host releases Continue/Load. The pinned continue slot is loaded by the guest's coordinator;
    #    lab-any instead lets the guest's own pad.script Continue pass the gate.
    mark0, mark1 = len(log(0)), len(log(1))
    if RELEASE == 'lab-any':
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
        observation_tail()
    check('alive', live.alive())


PAIR = None
try:
    if LAUNCHER:
        # The launchers' own group (keylessgroup.py): the host's launcher starts the DEFAULT server, s1 joins it first-time.
        import keylessgroup
        import time
        PAIR = keylessgroup.Pair(live, live.mod, live.lab, live.run, 100000 + int(time.time()) % 800000)
        group = PAIR.start(LAUNCHER_SWITCHES, host_saves=not NEWJOIN)
        host_account = judge_launcher_group(group)
        live.port, live.key = group['port'], group['key']
    else:
        # The owned keys server (identity=keys, the host is the owner): a player's launcher-hosted server has an owner.
        live.start_server = partial(live.start_keys_server, owned=True)
        server_args = ('--policy-set', 'story_save=on', '--policy-set', 'cargo=on', '--policy-set', 'identity=keys')
        live.setup(configure, server_args, launch=False)
    # The default config: story_shared and no title_flow key (the proof that the flow is on by default).
    for slot in (0, 1):
        written = CONFIGURED.get(slot, {})
        stray = sorted(k for k in TITLE_FLOW_KEYS if k in written)
        report[f'config_title_flow_keys_s{slot}'] = stray
        live.require(f'default_config_s{slot}', written.get('story_shared') is True and not stray)
    if NEWJOIN:
        # The server has no save of the host's but knows the host plays the shared story (read as a player reads it).
        described = live.http('GET', f'/coop/story-save?player=p{CONFIGURED[1].get("player_id")}')
        report['server_story_save'] = {k: described.get(k) for k in ('generation', 'host_shared', 'next_generation')}
        live.require('server_has_no_host_save', described.get('generation') == 0)
        live.require('server_knows_host_shares_story', described.get('host_shared') is True)
    # The server is the friends preset, with the two rules titleflow is gated by explicitly on.
    policy = live.http('GET', '/coop/policy')
    rules = {row.get('key'): row.get('value') for row in policy.get('settings', [])}
    report['server_policy'] = {'preset': policy.get('preset'), 'story_save': rules.get('story_save'), 'cargo': rules.get('cargo')}
    check('server_friends', policy.get('preset') == 'friends')
    check('story_save_on', rules.get('story_save') == 'on')
    check('cargo_on', rules.get('cargo') == 'on')
    if LAUNCHER:
        report['server_policy']['identity'] = rules.get('identity')
        live.require('server_without_keys', rules.get('identity') == 'none')
    # Both copies stop on the title before any input (the guest is launched first, as the pair's launcher does).
    live.require('on_title_s1', launch_to_title(1))
    live.require('on_title_s0', launch_to_title(0))
    for slot in (0, 1):
        installed = until(lambda slot=slot: GATE_INSTALLED in log(slot), 60, .5)
        report[f'gate_log_s{slot}'] = '\n'.join(line for line in log(slot).splitlines() if 'TITLEFLOW' in line)[-500:]
        live.require(f'gate_installed_s{slot}', installed)
        live.require(f'title_flow_on_s{slot}', FLOW_ON in log(slot))
    host_status = wait_status(0, 'on_title=1', 20)
    guest_status = wait_status(1, 'on_title=1', 20)
    live.require('host_coord_on_title', host_status)
    live.require('guest_coord_on_title', guest_status)
    report['status_before_gate'] = {'s0': host_status[:200], 's1': guest_status[:200]}
    if LAUNCHER:
        # Both games signed in as the server knows them: the host's game IS the host account, the joiner's its own name.
        players = keylessgroup.wait_players(PAIR, 2)
        report['server_players'] = players
        keys = [k for k, _ in players]
        live.require('server_knows_host_game_as_host_account', host_account in keys)
        check('server_knows_joiner_by_name', f'p{CONFIGURED[1].get("player_id")}' in keys and len(keys) == 2)
    # The owned server (or, without keys, the host account): the host is the leader and the guest has seen the owner.
    live.require('host_is_leader', wait_status(0, 'leader=1', 40))
    live.require('guest_owner_seen', wait_status(1, 'owner_seen=1', 40))
    if OBSERVE or NEWGAME or TOGETHER:
        for slot in (0, 1):
            ds(slot, 'cmd', 'puppet.cargo', 'titleflow', 'observe', 'on')
            observed = wait_status(slot, 'ng_observe=1 ng_instance=1', 20)
            report[f'title_observation_s{slot}'] = observed
            live.require(f'title_menu_instance_s{slot}', observed and re.search(
                r'ng_this=0x[1-9a-f][0-9a-f]* ng_ticks=[1-9][0-9]*', observed))
    if NG_PAIRED:
        run_newgame_paired()
    elif NEWGAME:
        run_newgame()
    elif TOGETHER:
        run_newgame_together()
    elif NEWJOIN:
        check('alive', live.alive())   # the group is made and both games are on the title with the flow on: the host has no save to Continue
    elif RELEASE == 'auto':
        run_automatic()
    else:
        run_lab_release()
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    if PAIR is not None:
        check('launcher_server_stopped', PAIR.stop())
    runtime.cleanup(mods, originals, check)
    if PAIR is not None:
        check('launcher_state_restored', PAIR.restore())
    live.finish()
