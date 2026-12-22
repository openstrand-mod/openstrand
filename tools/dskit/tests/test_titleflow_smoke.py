"""The titleflow smoke game-free: its plan, and the two-copy Continue/Load gate scenario on bsmoke_fake's fake games.

The smoke is run exactly as dskit would (argv TAG) with group_live.Live replaced by FakeLive: no Windows, no slot, no
sleeping. A passing world writes the mod's real log lines (the UI state reader, `titleflow status`, the gate install, the
refusal and the synchronized load) and the server's policy answer; mutants remove or break one answer and the smoke must
fail with the check that names it. The gate itself is C++ (mod/titleflow.cpp, its own tests); this proves the kit scenario
drives the supported commands, reads the title state, and judges refusal and world entry.
"""
import json
import os
import subprocess
import sys
import unittest
from dataclasses import replace
import smoketestenv  # noqa: F401  (a temporary DSKIT_CONFIG, before any kit module)
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from bsmoke_fake import World, run_smoke

KIT = Path(__file__).resolve().parents[1] / 'kit'
sys.path.insert(0, str(KIT))
import feature_smoke
import titleflow_ui

import modref
MOD_CONFIG = modref.mod_checkout() / 'mod/config.cpp'

TITLE = 'UI state: frontend flags=- next=- page=8:TitleMenu phase=0 layers=0/0 world=0 item=unknown'
LOADING = 'UI state: frontend flags=- next=Loading+SystemPause page=7:ui_loading_screen_menu_view phase=2 layers=4/4 world=0 item=unknown'
WORLD = 'UI state: gameplay flags=- next=- page=none phase=0 layers=0/0 world=1 item=unknown'
SDR = ('UI state: paused flags=Setup+SystemPause page=14:ui_sdr_config_menu_view phase=2 layers=6/0 '
       'world=1 item=unknown menu=- focus=lst_item_sdr_config_sdr#0 text="Screen Brightness|Screen Brightness|5" dialog=none')
SDR_CONFIRM = SDR.replace('lst_item_sdr_config_sdr#0 text="Screen Brightness|Screen Brightness|5"',
                          'pnl_config_menu_decide_panel#1 text="Confirm"')
BIRTHDAY_MONTH = SDR.replace('14:ui_sdr_config_menu_view', '11:ui_birthday_menu_view').replace(
    'lst_item_sdr_config_sdr#0 text="Screen Brightness|Screen Brightness|5"', 'itm_birthday_list_month#3 text="1|1"')
BIRTHDAY_DAY = BIRTHDAY_MONTH.replace('list_month', 'list_date')
BIRTHDAY_CONFIRM = BIRTHDAY_MONTH.replace('itm_birthday_list_month#3 text="1|1"',
                                          'pnl_birthday_menu_confirmation#2 text="Is this your birthday?"')
BIRTHDAY_CONTINUE = BIRTHDAY_MONTH.replace('itm_birthday_list_month#3 text="1|1"',
                                           'pnl_birthday_menu_decided#3 text="Higher levels of DOOMS abilities have been observed"')
# The state both same-tag live logs settle in after the DOOMS panel (the opening cinematic, not a gameplay UI).
CUTSCENE = 'UI state: cutscene flags=Cutscene+Movie page=unknown world=1 item=unknown menu=unknown focus=unknown dialog=unknown'
SDR_UNPINNED = SDR.replace('focus=lst_item_sdr_config_sdr#0 text="Screen Brightness|Screen Brightness|5"',
                           'focus=lst_item_sdr_config_sdr#1 text="Color Space"')
# The live frame before the brightness list takes focus (page 14, layers 0/0, focus=none): a transition, not input.
SDR_SETTLING = SDR.replace('layers=6/0', 'layers=0/0').replace(
    'focus=lst_item_sdr_config_sdr#0 text="Screen Brightness|Screen Brightness|5"', 'focus=none')
GATE = 'TITLEFLOW Continue/Load gate detour installed'
HELD = 'TITLEFLOW Continue is held before the title fades'
CARDS = ('CARD title: You host this story', 'CARD title: You joined Sam (waits)')
REFUSE = 'TITLEFLOW refused title load slot 15 255: waiting for the host to release Continue/Load'
RELEASE = 'TITLEFLOW synchronized load nonce 2 slot 15 255: asked the game to load'
FLOW_ON = 'TITLEFLOW on: shared-story title flow (session 1, apply on)'
HOST_RELEASE = 'TITLEFLOW the host loads slot 15 255: the guests are released (nonce 2, their games continue too)'
HOST_NEWGAME = ("TITLEFLOW the host started a New Game: the guests' Continue/Load is held (nonce 7) "
                'so they start New Game too')
GUEST_NEWGAME = ('TITLEFLOW host started synchronized New Game (nonce 7 difficulty 2); Continue/Load gated: '
                 'start New Game too (or ready, or the host cancels)')
REFUSE_NEWGAME = 'TITLEFLOW refused title load slot 15 255: synchronized New Game is active'

# The title menu's panels as the mod's UI reader shows them (live focus=itm_continue#0 text="Continue|Continue").
TITLE_CONTINUE = ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 '
                  'item=unknown menu=- focus=itm_continue#0 text="Continue|Continue" dialog=none')
TITLE_NEWGAME = ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 '
                 'item=unknown menu=- focus=itm_new_game#1 text="New Game|New Game" dialog=none')
TITLE_LOAD = ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 '
              'item=unknown menu=- focus=itm_load_game#2 text="Load Game|Load Game" dialog=none')
DIALOG_START_CANCEL = ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 '
                       'item=unknown menu=- focus=itm_title_dialog_cancel#1 text="Cancel" '
                       'dialog=dlg_start_new_game dialogtext="Start a new game?|OK|Cancel"')
DIALOG_START_OK = ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 '
                   'item=unknown menu=- focus=itm_title_dialog_ok#0 text="OK" '
                   'dialog=dlg_start_new_game dialogtext="Start a new game?|OK|Cancel"')
DIALOG_START_MESSAGE = ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 '
                        'item=unknown menu=- focus=itm_title_dialog_message#0 text="Start a new game?" '
                        'dialog=dlg_start_new_game dialogtext="Start a new game?|OK|Cancel"')
DIFFICULTY = ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 '
              'item=unknown menu=- focus=itm_difficulty_normal#2 text="Normal" dialog=none')
DIALOG_CONFIRM_CANCEL = ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 '
                         'item=unknown menu=- focus=itm_difficulty_dialog_cancel#1 text="Cancel" '
                         'dialog=dlg_difficulty_confirm dialogtext="Start on Normal?|OK|Cancel"')
DIALOG_CONFIRM_OK = ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 '
                     'item=unknown menu=- focus=itm_difficulty_dialog_ok#0 text="OK" '
                     'dialog=dlg_difficulty_confirm dialogtext="Start on Normal?|OK|Cancel"')
TEXT_SIZE = ('UI state: unknown flags=unknown page=8:ui_title_menu_view phase=2 layers=5/0 world=0 '
             'item=unknown menu=- focus=itm_font_size_normal#0 text="Normal" dialog=none')
UI_UNKNOWN = 'UI state: unknown flags=unknown page=unknown world=0 item=unknown'


def status_line(directive=None, leader=0, owner_seen=1):
    line = (f'TITLEFLOW status: phase=waiting session=1 nonce=0 leader={leader} owner_seen={owner_seen} on_title=1 '
            'in_world=0 peers=1 ready=0')
    return line + (f' directive={directive}' if directive else '')


def titleflow_world(mode='auto', *, flow_on=True, leader=True, owner_seen=True, stale_config=None, host_release=True,
                    host_nonce=2, host_refused=False, guest_world=True, together=False, host_newgame_line=True,
                    guest_newgame_line=True, ng_refusal=REFUSE_NEWGAME, ng_refuses=True, mod_starts_guest=False,
                    mod_direct_dispatch=False, gate_installed=True, start_state=TITLE, refuse=True, refusal=REFUSE,
                    release_load=True, world_entry=True, preset='friends', story_save='on', cargo='on', stale_observation=False,
                    newgame=False, ng_accept=True, ng_same=True, ng_lock=True, ng_world=True,
                    start_dialog=True, difficulty_confirm=True, dialog_default='cancel', unknown_dialog_focus=False,
                    break_after=None, row_name=True, direct=False, guest_directive=True, paired=False,
                    paired_guest_ready=True, paired_guest_diff=None, paired_unready_dispatches=False,
                    paired_world=(True, True), paired_sdr=(None, None), cards=True, lit=110.9):
    """A fake title screen and server. Mutants switch one keyword argument off.

    The New Game panels follow titleflow_ui.stage_plan: the plain title, the start dialog, the difficulty list, the
    difficulty confirm, the text-size list, then the accept. `dialog_default` is the focused button on both dialogs
    ('cancel' is the game's last-button default); `break_after` replaces the screen after that new stage with an
    unreadable one, so the smoke must stop before the next input. PAIRED stages both copies and gives each its own
    title state, accept latch and world; its mutants are an unready guest that dispatches anyway, a guest panel of a
    different difficulty, a guest that never readies and a slot whose world never arrives.
    """
    w = World()
    w.ui_state = start_state
    if stale_config:
        w.base_config = dict(stale_config)
    newgame = newgame or together
    stage_slots = (0, 1) if paired or together else (0,)
    if newgame and start_state == TITLE:
        for slot in stage_slots:
            w.ui_states[slot] = TITLE_CONTINUE
    state = {'gated': False, 'allowed': False, 'host_loaded': False, 'ng_started': False}
    ngs = {slot: {'accepted': False, 'reads': 0, 'stage': 'continue', 'directed': False,
                  'ready': False, 'dispatched': False, 'world': False}
           for slot in stage_slots}

    def launch(w, slot, args):
        if gate_installed:
            w.log(slot, GATE)
            w.log(slot, HELD)
        if flow_on:
            w.log(slot, FLOW_ON)
        if cards:
            w.log(slot, CARDS[slot])
        return ''

    observers = set()

    def observe(w, slot, args):
        if args[-1] == 'on':
            observers.add(slot)
        else:
            observers.discard(slot)
        return ''

    def status(w, slot, args):
        ng = ngs.get(slot)
        directive = 'allow_load#2(Host Sam)' if state['allowed'] else 'gate_load#1(Host Sam)' if state['gated'] else None
        if direct and slot == 1 and (ngs.get(0) or {}).get('directed') and guest_directive:
            directive = 'start_newgame#7(Host Sam)'
        if together and slot == 1 and state['ng_started'] and guest_directive:
            directive = 'start_newgame#7(Host Sam)'
        if slot not in observers:
            observation = 'ng_observe=0 ng_instance=0 ng_accept=0 ng_world=0'
        elif ng and ng['accepted'] and ng_accept:
            # The latch survives the title-to-world transition. The second read after the accept is the flow end's
            # world module (the same count the single-copy mode used); PAIRED_WORLD can hold one slot's world back.
            ng['reads'] += 1
            if ng_world and ng['reads'] >= 2 and paired_world[slot if paired or together else 0] and not ng['world']:
                ng['world'] = True
                if together and slot == 0:
                    # The host reached its own world with no title load: the coordinator announces its New Game.
                    state['ng_started'] = True
                    if host_newgame_line:
                        w.log(0, HOST_NEWGAME)
                    if guest_newgame_line:
                        w.log(1, GUEST_NEWGAME)
                    if mod_starts_guest:
                        ngs[1]['accepted'] = True
                    if mod_direct_dispatch:
                        w.log(1, 'TITLEFLOW direct dispatched (ready): accepted')
                w.ui_states[slot] = {'unknown': SDR.replace('world=1', 'world=0'), 'confirm': SDR_CONFIRM,
                                     'slider': SDR, 'first_run': SDR, 'stuck': SDR, 'wrong': SDR}.get(
                                         paired_sdr[slot], WORLD)
            this = '0x10000' if ng_same else '0xdead00'
            tokens = (f'ng_accept=1 ng_accept_this={this} ng_start_type=1 ng_fade=0x1a2b ng_fade_owner=0x3c4d '
                      f'ng_accept_age_ms=5 ng_same_instance={1 if ng_same else 0} '
                      f'ng_lock={1 if ng_lock else 0} ng_lock_seen={1 if ng_lock else 0}')
            if ng['world']:
                observation = (f'ng_observe=1 ng_instance=0 ng_instance_why=world loaded {tokens} '
                               'ng_world=1 ng_flow_ms=800')
            else:
                observation = f'ng_observe=1 ng_instance=1 ng_this=0x10000 ng_ticks=3 ng_age_ms=1 {tokens} ng_world=0'
        elif slot == 1 and w.ui(slot) == WORLD and not stale_observation:
            observation = 'ng_observe=1 ng_instance=0 ng_instance_why=world loaded ng_accept=0 ng_world=0'
        else:
            observation = 'ng_observe=1 ng_instance=1 ng_this=0x10000 ng_ticks=3 ng_age_ms=1 ng_accept=0 ng_world=0'
        head = status_line(directive, leader=int(bool(leader and slot == 0)), owner_seen=int(owner_seen))
        host_directed = (ngs.get(0) or {}).get('directed')
        if paired and ng:
            if slot == 0:
                head = ('TITLEFLOW status: phase=start_newgame session=1 nonce=7 leader=1 owner_seen=1 on_title=1 '
                        f'in_world=0 peers=1 ready={2 if (ngs.get(1) or {}).get("ready") else 1}') if host_directed else \
                       head.replace('leader=0 owner_seen=0', 'leader=1 owner_seen=1')
            else:
                head = ('TITLEFLOW status: phase=ready_newgame session=1 nonce=7 leader=0 owner_seen=1 on_title=1 '
                        'in_world=0 peers=1 ready=2') if ng['ready'] else \
                       ('TITLEFLOW status: phase=waiting session=1 nonce=0 leader=0 owner_seen=1 on_title=1 '
                        f'in_world=0 peers=1 ready={1 if host_directed else 0}')
                if host_directed:
                    head += ' directive=start_newgame#7(Host Sam)'
        elif direct and slot == 0:
            head = head.replace('leader=0 owner_seen=0', 'leader=1 owner_seen=1')
        w.log(slot, head + ' ' + observation)
        return ''

    def direct_command(w, slot, args):
        ng = ngs.get(slot)
        if args[-2] == 'newgame':
            ng['directed'] = True
            w.log(0, 'TITLEFLOW lab newgame: phase=start_newgame session=1 nonce=7 leader=1 owner_seen=1')
        elif args[-2] == 'ready' and paired and slot == 1 and paired_guest_ready:
            ng['ready'] = True
            w.log(slot, 'TITLEFLOW lab ready: phase=ready_newgame session=1 nonce=7 leader=0 owner_seen=1 '
                        'on_title=1 in_world=0 peers=1 ready=1')
        elif args[-1] == '7':
            if ng['dispatched']:
                w.log(slot, 'TITLEFLOW direct aborted (lab_proof_used): refused')
            elif paired and slot == 1 and not ng['ready']:
                if paired_unready_dispatches:
                    ng['accepted'] = ng_accept
                    ng['dispatched'] = True
                    w.log(slot, 'TITLEFLOW direct dispatched (ready): accepted')
                else:
                    w.log(slot, 'TITLEFLOW direct aborted (local_not_ready): refused')
            elif ng['stage'] == 'text_size' or paired:
                ng['accepted'] = ng_accept
                ng['dispatched'] = True
                w.log(slot, 'TITLEFLOW direct dispatched (ready): accepted')
            else:
                w.log(slot, 'TITLEFLOW direct aborted (not_text_size_panel): refused')
        else:
            w.log(slot, 'TITLEFLOW direct aborted (malformed_nonce): refused')
        return ''

    def gate(w, slot, args):
        state['gated'] = True
        w.log(0, 'TITLEFLOW lab gate: phase=gate_load session=1 nonce=1 leader=0 owner_seen=0 on_title=1 in_world=0 peers=1 ready=0')
        return ''

    def allow(w, slot, args):
        state['allowed'] = True
        w.log(0, 'TITLEFLOW lab allow: phase=allow_load session=1 nonce=2 leader=0 owner_seen=0 on_title=1 in_world=0 peers=1 ready=0')
        if mode == 'lab-continue' and release_load:
            w.log(1, RELEASE)
            if world_entry:
                w.ui_state = WORLD
        return ''

    def focused_ok(state):
        return 'focus=itm_title_dialog_ok' in state or 'focus=itm_difficulty_dialog_ok' in state

    def pad(w, slot, args):
        text = ' '.join(args)
        ng = ngs.get(slot)
        if newgame and ng:
            stage = ng['stage']
            if ng['world'] and paired_sdr[slot]:
                sdr_mode = paired_sdr[slot]
                if sdr_mode == 'stuck':
                    return ''                       # a page that never changes: the driver must stop, not keep pressing
                if 'tap ENTER' in text:
                    ui = w.ui_states[slot]
                    first_run = sdr_mode == 'first_run'
                    following = {SDR_CONFIRM: BIRTHDAY_MONTH if first_run else CUTSCENE,
                                 BIRTHDAY_MONTH: BIRTHDAY_DAY, BIRTHDAY_DAY: BIRTHDAY_CONFIRM,
                                 BIRTHDAY_CONFIRM: BIRTHDAY_CONTINUE, BIRTHDAY_CONTINUE: CUTSCENE}
                    w.ui_states[slot] = following.get(ui, ui)
                elif 'tap DOWN' in text and w.ui_states[slot] == SDR:
                    # 'wrong' lands on a screen the pin does not accept, proving the next press is refused.
                    w.ui_states[slot] = SDR_UNPINNED if sdr_mode == 'wrong' else SDR_CONFIRM
                return ''
            if together and slot == 1 and stage == 'continue' and 'tap ENTER' in text:
                # The guest's Continue on the title while the host's New Game is active.
                if state['ng_started'] and ng_refuses:
                    w.log(1, ng_refusal)
                return ''
            if 'tap DOWN' in text:
                if stage == 'continue':
                    ng['stage'] = 'newgame'
                    w.ui_states[slot] = TITLE_NEWGAME if row_name else TITLE_NEWGAME.replace(
                        'focus=itm_new_game#1 text="New Game|New Game"', 'focus=lst_item#1 text="Item 2"')
                elif stage == 'newgame':
                    ng['stage'] = 'load'
                    w.ui_states[slot] = TITLE_LOAD
            elif 'tap LEFT' in text:
                if stage == 'start_dialog':
                    w.ui_states[slot] = DIALOG_START_OK
                elif stage == 'confirm':
                    w.ui_states[slot] = DIALOG_CONFIRM_OK
            elif 'tap ENTER' in text:
                if stage == 'newgame':
                    if start_dialog:
                        ng['stage'] = 'start_dialog'
                        w.ui_states[slot] = (DIALOG_START_MESSAGE if unknown_dialog_focus else
                                             DIALOG_START_OK if dialog_default == 'ok' else DIALOG_START_CANCEL)
                    else:
                        ng['stage'] = 'difficulty'
                        w.ui_states[slot] = DIFFICULTY
                elif stage == 'start_dialog':
                    if unknown_dialog_focus:
                        pass                        # ENTER on a message-only focus is not an OK
                    elif focused_ok(w.ui_states[slot]):
                        ng['stage'] = 'difficulty'
                        w.ui_states[slot] = DIFFICULTY
                    else:
                        ng['stage'] = 'newgame'     # ENTER on a focused Cancel cancels the dialog
                        w.ui_states[slot] = TITLE_NEWGAME
                elif stage == 'difficulty':
                    if difficulty_confirm:
                        ng['stage'] = 'confirm'
                        w.ui_states[slot] = DIALOG_CONFIRM_OK if dialog_default == 'ok' else DIALOG_CONFIRM_CANCEL
                    else:
                        ng['stage'] = 'text_size'
                        w.ui_states[slot] = TEXT_SIZE
                elif stage == 'confirm':
                    if focused_ok(w.ui_states[slot]):
                        ng['stage'] = 'text_size'
                        w.ui_states[slot] = TEXT_SIZE
                elif stage == 'text_size':
                    ng['accepted'] = ng_accept
                    ng['stage'] = 'starting'
                    w.ui_states[slot] = LOADING
            if break_after and ng['stage'] == break_after:
                w.ui_states[slot] = UI_UNKNOWN
            return ''
        if mode == 'auto':
            if 'tap ENTER' not in text:
                return ''
            if slot == 1:
                if not state['host_loaded'] and refuse:   # the host is on the title too: the automatic gate
                    w.log(1, refusal)
                return ''
            state['host_loaded'] = True                    # the host's own Continue, no lab verb
            if host_release:
                w.log(0, HOST_RELEASE.replace('nonce 2', f'nonce {host_nonce}'))
            if host_refused:
                w.log(0, refusal)
            if release_load:
                w.log(1, RELEASE)
            if world_entry:
                w.ui_states[0] = WORLD
                if guest_world:
                    w.ui_states[1] = WORLD
            return ''
        if slot != 1 or 'tap ENTER' not in text:
            return ''
        if state['allowed']:            # mode lab-any: the game's own Continue passes the gate
            if mode == 'lab-any' and world_entry:
                w.ui_state = WORLD
        elif state['gated'] and refuse:  # the host holds the gate
            w.log(1, refusal)
        return ''

    def policy(w, body, token):
        return {'preset': preset, 'settings': [{'key': 'story_save', 'value': story_save}, {'key': 'cargo', 'value': cargo}]}

    w.on_ds(r'^launch$', launch)
    w.on_ds(r'titleflow status', status)
    w.on_ds(r'titleflow observe (on|off)', observe)
    w.on_ds(r'titleflow gate', gate)
    w.on_ds(r'titleflow allow', allow)
    def adapter(w, slot, args):
        diff = paired_guest_diff if paired and slot == 1 and paired_guest_diff is not None else 2
        w.log(slot, 'TITLEFLOW adapter: ng_adapter=disposable_no_auto ng_panel_fontsize=1 '
                    f'ng_start_type_now=-1 ng_diff_byte={diff} ng_cue=0x1a2b ng_fade_cb=0x3c4d ng_lock_now=0')
        return ''

    if direct or paired:
        w.on_ds(r'titleflow (newgame|direct|ready)', direct_command)
        w.on_ds(r'titleflow adapter', adapter)
    w.on_ds(r'^pad ', pad)
    w.on_ds(r'^shot ', lambda w, slot, args: f'{{"width":1280,"height":720,"mean":{lit}}}')
    w.route('GET', r'/coop/policy', policy)
    return w


CONTINUE_CHECKS = ['server_friends', 'story_save_on', 'cargo_on', 'on_title_s0', 'on_title_s1', 'gate_installed_s0',
                   'gate_installed_s1', 'host_coord_on_title', 'guest_coord_on_title', 'host_gate_sent', 'guest_hears_gate',
                   'guest_continue_refused', 'refusal_is_continue_slot', 'refusal_waits_for_leader',
                   'guest_not_in_world_after_refusal', 'guest_still_on_title_after_refusal', 'host_card', 'guest_card_waits',
                   'held_before_the_fade_s0', 'held_before_the_fade_s1', 'guest_title_not_black', 'host_allow_sent',
                   'guest_release_load', 'release_is_continue_slot', 'guest_in_world_after_allow', 'alive',
                   'crash_records_clean', 'saves_unchanged', 'slots_verified', 'servers_stopped']
ANY_CHECKS = ['server_friends', 'story_save_on', 'cargo_on', 'on_title_s0', 'on_title_s1', 'gate_installed_s0',
              'gate_installed_s1', 'host_coord_on_title', 'guest_coord_on_title', 'host_gate_sent', 'guest_hears_gate',
              'guest_continue_refused', 'refusal_is_continue_slot', 'refusal_waits_for_leader',
              'guest_not_in_world_after_refusal', 'guest_still_on_title_after_refusal', 'host_allow_sent',
              'guest_hears_allow', 'guest_in_world_after_allow', 'alive', 'crash_records_clean', 'saves_unchanged',
              'slots_verified', 'servers_stopped']
# TITLEFLOW_NEWGAME=1 (the opt-in native New Game observation): the shared title/setup checks and the new evidence.
NEWGAME_CHECKS = ['server_friends', 'story_save_on', 'cargo_on', 'on_title_s0', 'on_title_s1', 'gate_installed_s0',
                  'gate_installed_s1', 'host_coord_on_title', 'guest_coord_on_title', 'title_menu_instance_s0',
                  'title_menu_instance_s1', 'title_observe_before_s0', 'title_no_accept_before_s0', 'title_instance_before_s0',
                  'title_observe_before_s1', 'title_no_accept_before_s1', 'title_instance_before_s1',
                  'newgame_title_continue', 'newgame_stage_title_continue', 'newgame_stage_title_row_1',
                  'newgame_row_selected', 'newgame_stage_dialog', 'newgame_start_dialog', 'newgame_stage_dialog_ok',
                  'newgame_difficulty_seen', 'newgame_stage_difficulty_accept', 'newgame_stage_confirm_ok',
                  'newgame_text_size_seen', 'newgame_accept', 'newgame_start_type',
                  'newgame_same_instance', 'newgame_lock_seen', 'newgame_world', 'newgame_flow_ms',
                  'newgame_lock_seen_final', 'guest_no_newgame_accept', 'guest_still_on_title',
                  'title_observation_disarmed_s0', 'title_observation_disarmed_s1', 'alive', 'crash_records_clean',
                  'saves_unchanged', 'slots_verified', 'servers_stopped']
# TITLEFLOW_NEWGAME_PAIRED=1: both copies walk to the text-size panel and accept one nonce through the lab direct call.
PAIRED_CHECKS = ['server_friends', 'story_save_on', 'cargo_on', 'on_title_s0', 'on_title_s1', 'gate_installed_s0',
                 'gate_installed_s1', 'host_coord_on_title', 'guest_coord_on_title', 'title_menu_instance_s0',
                 'title_menu_instance_s1',
                 'newgame_paired_both_fontsize', 'newgame_paired_matching_difficulty', 'newgame_paired_panels_ready',
                 'newgame_paired_host_authority', 'newgame_paired_directive_sent', 'newgame_paired_guest_heard',
                 'newgame_paired_guest_unready', 'newgame_paired_unready_refusal', 'newgame_paired_unready_no_accept',
                 'newgame_paired_guest_ready', 'newgame_paired_ready_same_directive', 'newgame_paired_host_same_nonce',
                 'newgame_paired_direct_s0', 'newgame_paired_direct_s1', 'newgame_paired_repeat_s0',
                 'newgame_paired_repeat_s1', 'alive', 'crash_records_clean', 'saves_unchanged', 'slots_verified',
                 'servers_stopped']
for _slot in (0, 1):
    PAIRED_CHECKS += [f'newgame_s{_slot}_observe_before', f'newgame_s{_slot}_no_accept_before',
                      f'newgame_s{_slot}_instance_before', f'newgame_s{_slot}_stage_title_continue',
                      f'newgame_s{_slot}_title_continue', f'newgame_s{_slot}_stage_title_row_1',
                      f'newgame_s{_slot}_row_selected', f'newgame_s{_slot}_stage_dialog',
                      f'newgame_s{_slot}_start_dialog', f'newgame_s{_slot}_stage_dialog_ok',
                      f'newgame_s{_slot}_difficulty_seen', f'newgame_s{_slot}_stage_difficulty_accept',
                      f'newgame_s{_slot}_stage_confirm_ok', f'newgame_s{_slot}_text_size_seen',
                      f'newgame_s{_slot}_preaccept_read', f'newgame_s{_slot}_preaccept_sentinel',
                      f'newgame_paired_accept_s{_slot}', f'newgame_paired_start_type_s{_slot}',
                      f'newgame_paired_same_instance_s{_slot}', f'newgame_paired_lock_s{_slot}',
                      f'newgame_paired_world_s{_slot}', f'newgame_paired_flow_ms_s{_slot}',
                      f'newgame_paired_lock_final_s{_slot}', f'newgame_paired_reached_s{_slot}',
                      f'newgame_paired_no_extra_enter_s{_slot}', f'newgame_paired_no_text_size_accept_s{_slot}',
                      f'newgame_s{_slot}_observation_disarmed']


# What every mode proves first: the default config (story_shared, no title_flow key) turned the flow and gate on, on the
# owned server (the host leader, the guest sees the owner).
DEFAULT_ON = ['default_config_s0', 'default_config_s1', 'title_flow_on_s0', 'title_flow_on_s1', 'host_is_leader',
              'guest_owner_seen']
for _checks in (CONTINUE_CHECKS, ANY_CHECKS, NEWGAME_CHECKS, PAIRED_CHECKS):
    _checks += [c for c in DEFAULT_ON if c not in _checks]
AUTO_CHECKS = ['server_friends', 'story_save_on', 'cargo_on', 'on_title_s0', 'on_title_s1', 'gate_installed_s0',
               'gate_installed_s1', 'host_coord_on_title', 'guest_coord_on_title', *DEFAULT_ON,
               'guest_continue_refused', 'refusal_is_continue_slot', 'refusal_waits_for_leader',
               'guest_not_in_world_after_refusal', 'guest_still_on_title_after_refusal', 'host_release_logged',
               'host_release_is_continue_slot', 'host_continue_not_refused', 'guest_synchronized_load',
               'guest_load_is_continue_slot', 'release_nonce_matches', 'in_world_s0', 'in_world_s1', 'alive',
               'crash_records_clean', 'saves_unchanged', 'slots_verified', 'servers_stopped']
# TITLEFLOW_NEWGAME_TOGETHER=1: the host's native New Game, the guest held and then its own native New Game.
TOGETHER_CHECKS = [c for c in NEWGAME_CHECKS if c not in ('guest_no_newgame_accept', 'guest_still_on_title')]
TOGETHER_CHECKS += ['host_newgame_logged', 'guest_hears_newgame', 'guest_newgame_line', 'guest_newgame_nonce_matches',
                    'guest_not_started_by_host', 'guest_continue_refused_newgame', 'refusal_newgame_is_continue_slot',
                    'refusal_newgame_reason', 'guest_not_in_world_after_newgame_refusal',
                    'guest_still_on_title_after_newgame_refusal', 'no_mod_started_newgame']
TOGETHER_CHECKS += ['guest_' + c for c in NEWGAME_CHECKS if c.startswith('newgame_')]
LAB = {'TITLEFLOW_RELEASE': 'lab-continue'}


def lab_world(*args, **kwargs):
    return titleflow_world('lab-continue', *args, **kwargs)


def offline_env():
    return {k: v for k, v in os.environ.items() if not k.startswith(('COOP_', 'DS_')) and k not in ('W', 'T', 'EV')}


def dry(extra_env=None):
    env = offline_env()
    env.update(extra_env or {})
    out = subprocess.run([sys.executable, '-B', str(KIT / 'titleflow_smoke.py'), 'example', '--dry'],
                         env=env, cwd=str(KIT.parent), capture_output=True, text=True, timeout=60)
    return out.returncode, (json.loads(out.stdout) if out.returncode == 0 else out.stderr)


def titleflow_commands(world):
    """The mod's titleflow commands, in call order: 'status', 'gate', 'allow continue', 'allow any'."""
    out = []
    for call in world.calls:
        if call[0] == 'ds' and call[2][:3] == ('cmd', 'puppet.cargo', 'titleflow'):
            out.append(' '.join(call[2][2:]))
    return out


def pads(world):
    """Every pad.script sent. Both pad_done and the staged flow's press reach the game through a ds('pad', ...) call,
    so that call is the one record per script (the fake's own ('pad', ...) marker would double it)."""
    return [('pad', call[1], call[2][1:]) for call in world.calls
            if call[0] == 'ds' and call[2] and call[2][0] == 'pad']


def pad_text(call):
    return ' '.join(call[2])


class TitleflowUi(unittest.TestCase):
    """The pure reader the staged flow judges with (tools/dskit/kit/titleflow_ui.py)."""

    def test_live_title_line_parses_focus_and_dialog(self):
        ui = titleflow_ui.parse_ui(TITLE_CONTINUE)
        self.assertEqual((ui.page_id, ui.page_name), (8, 'ui_title_menu_view'))
        self.assertEqual((ui.focus_name, ui.focus_index, ui.focus_text), ('itm_continue', 0, 'Continue|Continue'))
        self.assertEqual(ui.dialog_name, 'none')
        self.assertTrue(titleflow_ui.title_continue(ui))
        self.assertFalse(titleflow_ui.title_row(ui, 1))
        self.assertEqual(titleflow_ui.stage_of(TITLE_CONTINUE), 'title')

    def test_rows_dialogs_and_panels_are_classified(self):
        self.assertTrue(titleflow_ui.title_row(titleflow_ui.parse_ui(TITLE_NEWGAME), 1))
        # A generic element name is still the New Game row by its list index (the static row order).
        generic = TITLE_NEWGAME.replace('focus=itm_new_game#1 text="New Game|New Game"',
                                        'focus=lst_item#1 text="Item 2"')
        self.assertTrue(titleflow_ui.title_row(titleflow_ui.parse_ui(generic), 1))
        self.assertEqual(titleflow_ui.stage_of(DIALOG_START_CANCEL), 'dialog')
        self.assertEqual(titleflow_ui.stage_of(DIFFICULTY), 'difficulty')
        self.assertEqual(titleflow_ui.stage_of(TEXT_SIZE), 'fontsize')
        self.assertEqual(titleflow_ui.stage_of(WORLD), 'world')
        self.assertEqual(titleflow_ui.stage_of(UI_UNKNOWN), 'unknown')

    def test_dialog_button_focus_is_read_from_the_focused_tag_only(self):
        self.assertEqual(titleflow_ui.button_kind(titleflow_ui.parse_ui(DIALOG_START_CANCEL)), 'cancel')
        self.assertEqual(titleflow_ui.button_kind(titleflow_ui.parse_ui(DIALOG_START_OK)), 'ok')
        # The message says "Start a new game?" but the other button's OK/Start words must not make it an OK focus.
        self.assertEqual(titleflow_ui.button_kind(titleflow_ui.parse_ui(DIALOG_START_MESSAGE)), 'unknown')

    def test_difficulty_options_are_exact_and_ignore_the_font_size_panel(self):
        self.assertEqual(titleflow_ui.difficulty_option(titleflow_ui.parse_ui(DIFFICULTY)), 2)
        hard = DIFFICULTY.replace('focus=itm_difficulty_normal#2 text="Normal"',
                                  'focus=itm_difficulty_hard#3 text="Hard"')
        self.assertEqual(titleflow_ui.difficulty_option(titleflow_ui.parse_ui(hard)), 3)
        very_hard = DIFFICULTY.replace('focus=itm_difficulty_normal#2 text="Normal"',
                                       'focus=itm_difficulty_very_hard#4 text="Very Hard"')
        self.assertEqual(titleflow_ui.difficulty_option(titleflow_ui.parse_ui(very_hard)), 4)
        # The later text-size panel's focused row also says Normal; it is not a difficulty option.
        self.assertIsNone(titleflow_ui.difficulty_option(titleflow_ui.parse_ui(TEXT_SIZE)))
        # A generic or ambiguous row is never guessed by index, order or a substring.
        generic = DIFFICULTY.replace('focus=itm_difficulty_normal#2 text="Normal"',
                                     'focus=lst_item#2 text="Item 3"')
        self.assertIsNone(titleflow_ui.difficulty_option(titleflow_ui.parse_ui(generic)))
        ambiguous = DIFFICULTY.replace('focus=itm_difficulty_normal#2 text="Normal"',
                                       'focus=itm_difficulty#2 text="Hard|Very Hard"')
        self.assertIsNone(titleflow_ui.difficulty_option(titleflow_ui.parse_ui(ambiguous)))

    def test_difficulty_moves_are_bounded_exact_steps(self):
        self.assertEqual(titleflow_ui.difficulty_moves(2, 3), ['DOWN'])
        self.assertEqual(titleflow_ui.difficulty_moves(3, 2), ['UP'])
        self.assertEqual(titleflow_ui.difficulty_moves(1, 4), ['DOWN', 'DOWN', 'DOWN'])
        self.assertEqual(titleflow_ui.difficulty_moves(2, 2), [])
        self.assertEqual(titleflow_ui.difficulty_moves(None, 2), [])
        self.assertEqual(titleflow_ui.difficulty_moves(2, 5), [])
        self.assertEqual(titleflow_ui.difficulty_move(2, 3), 'DOWN')
        self.assertIsNone(titleflow_ui.difficulty_move(3, 3))
        # The same static difficulty order on the other axis (a horizontal list).
        self.assertEqual(titleflow_ui.difficulty_moves(2, 4, 'horizontal'), ['RIGHT', 'RIGHT'])
        self.assertEqual(titleflow_ui.difficulty_moves(3, 1, 'horizontal'), ['LEFT', 'LEFT'])
        self.assertEqual(titleflow_ui.difficulty_move(2, 1, 'horizontal'), 'LEFT')

    def test_stage_plan_has_the_static_panel_order(self):
        stages = titleflow_ui.stage_plan(1)
        self.assertEqual([s['stage'] for s in stages],
                         ['title_continue', 'title_row', 'dialog', 'dialog_ok', 'difficulty', 'confirm_ok', 'text_size'])
        self.assertIn('confirm', ' '.join(s['expect'] for s in stages).lower())
        self.assertEqual(sum('tap ENTER' in s['input'] for s in stages), 5)


class FirstRunDriver(unittest.TestCase):
    """The shared observed first-run driver (titleflow_ui.complete_first_run) on the real UI lines.

    The scripted read/send callbacks stand in for the kit. The mutants are the failure paths the live smoke must
    never mistake for progress: a press that lands on an unpinned screen, a screen that never changes, a screen the
    pin does not know, and (the reverse) a press the game did not take while the same pinned page stays up, which the
    driver must re-send rather than call stuck.
    """

    def drive(self, initial, following, *, plan=None, send_ok=True, ignored=0, **kwargs):
        """A scripted screen: each accepted press moves to the next FOLLOWING line; a settling line is waited out.

        IGNORED presses are delivered as a finished pad script but leave the screen exactly as it was (the game has
        not taken the page into its input loop yet), which is the live case this driver must survive. The callbacks
        never sleep: a read returns the current screen if the predicate accepts it, or advances past a settling
        screen; a lost press consumes nothing from FOLLOWING.
        """
        upcoming = list(following)
        current = initial
        sent = []

        def read(predicate, timeout):
            nonlocal current
            while True:
                if predicate(current):
                    return current
                if upcoming and titleflow_ui.first_run_transient(current):
                    current = upcoming.pop(0)
                    continue
                return None

        def send(key):
            nonlocal current
            sent.append(key)
            if not send_ok:
                return ''
            if len(sent) <= ignored:
                return 'PAD script finished'
            if upcoming:
                current = upcoming.pop(0)
            return 'PAD script finished'

        outcome = titleflow_ui.complete_first_run(initial, read, send, plan=plan, **kwargs)
        return outcome, sent

    def test_real_sequence_ends_in_the_opening_cutscene(self):
        outcome, sent = self.drive(SDR, [SDR_CONFIRM, BIRTHDAY_MONTH, BIRTHDAY_DAY, BIRTHDAY_CONFIRM,
                                         BIRTHDAY_CONTINUE, LOADING, CUTSCENE])
        self.assertTrue(outcome.done, outcome)
        self.assertEqual(outcome.reached, 'cutscene')
        self.assertEqual(sent, ['DOWN', 'ENTER', 'ENTER', 'ENTER', 'ENTER', 'ENTER'])
        self.assertEqual([step['stage'] for step in outcome.steps],
                         ['brightness', 'brightness_confirm', 'birthday_month', 'birthday_day', 'birthday_confirm',
                          'birthday_decided'])
        self.assertEqual(outcome.steps[0]['before'], SDR)
        self.assertEqual(outcome.steps[-1]['after'], LOADING)

    def test_the_focusless_settling_frame_is_waited_out_without_input(self):
        outcome, sent = self.drive(SDR_SETTLING, [SDR, SDR_CONFIRM, BIRTHDAY_MONTH, BIRTHDAY_DAY, BIRTHDAY_CONFIRM,
                                                  BIRTHDAY_CONTINUE, CUTSCENE])
        self.assertTrue(outcome.done, outcome)
        self.assertEqual(outcome.reached, 'cutscene')
        self.assertEqual(sent, ['DOWN', 'ENTER', 'ENTER', 'ENTER', 'ENTER', 'ENTER'])

    def test_a_gameplay_world_is_also_a_positive_read(self):
        outcome, sent = self.drive(WORLD, [])
        self.assertTrue(outcome.done)
        self.assertEqual(outcome.reached, 'gameplay')
        self.assertEqual(sent, [])

    def test_an_unknown_page_sends_no_input(self):
        outcome, sent = self.drive(BIRTHDAY_MONTH.replace('world=1', 'world=0'), [])
        self.assertFalse(outcome.done)
        self.assertEqual(outcome.skip_kind, 'first_run_page_unpinned')
        self.assertEqual(sent, [])

    def test_a_lost_first_press_on_the_drawn_page_is_resent(self):
        """The live case: the pinned brightness line was up but the first DOWN over the native accept was lost.

        The exact evidence line is ``SDR``; the game ignored one DOWN and then took the next one. The driver must
        re-send the same pinned key (not declare the page stuck, and not press a second, different key) and finish.
        """
        outcome, sent = self.drive(SDR, [SDR_CONFIRM, BIRTHDAY_MONTH, BIRTHDAY_DAY, BIRTHDAY_CONFIRM,
                                         BIRTHDAY_CONTINUE, LOADING, CUTSCENE], ignored=1)
        self.assertTrue(outcome.done, outcome)
        self.assertEqual(outcome.reached, 'cutscene')
        self.assertEqual(sent[:2], ['DOWN', 'DOWN'])
        self.assertEqual(sent[2:], ['ENTER'] * 5)
        self.assertEqual(outcome.steps[0]['attempts'], 2)
        self.assertEqual(outcome.steps[0]['before'], SDR)
        self.assertEqual(outcome.steps[0]['after'], SDR_CONFIRM)

    def test_mutant_without_the_resend_the_same_lost_press_is_stuck(self):
        """Mutant: the pre-fix one-send behaviour (``resends=0``) must fail the lost-press fixture above."""
        outcome, sent = self.drive(SDR, [SDR_CONFIRM, BIRTHDAY_MONTH, BIRTHDAY_DAY, BIRTHDAY_CONFIRM,
                                         BIRTHDAY_CONTINUE, LOADING, CUTSCENE], ignored=1, resends=0)
        self.assertFalse(outcome.done)
        self.assertEqual(outcome.skip_kind, 'first_run_page_stuck')
        self.assertEqual(sent, ['DOWN'])

    def test_a_page_that_never_changes_stops_after_bounded_resends(self):
        outcome, sent = self.drive(SDR, [])
        self.assertFalse(outcome.done)
        self.assertEqual(outcome.skip_kind, 'first_run_page_stuck')
        self.assertEqual(sent, ['DOWN'] * (titleflow_ui.FIRST_RUN_RESENDS + 1))
        self.assertEqual(outcome.steps[0]['attempts'], titleflow_ui.FIRST_RUN_RESENDS + 1)

    def test_a_wrong_press_that_lands_off_the_pin_sends_no_second_input(self):
        wrong = replace(titleflow_ui.FIRST_RUN_PLAN['brightness'], key='ENTER')
        plan = dict(titleflow_ui.FIRST_RUN_PLAN, brightness=wrong)
        outcome, sent = self.drive(SDR, [SDR_UNPINNED], plan=plan)
        self.assertFalse(outcome.done)
        self.assertEqual(outcome.skip_kind, 'first_run_page_unpinned')
        self.assertEqual(sent, ['ENTER'])
        self.assertEqual(len(outcome.steps), 1)

    def test_a_pad_script_that_does_not_finish_stops(self):
        outcome, sent = self.drive(SDR, [], send_ok=False)
        self.assertFalse(outcome.done)
        self.assertEqual(outcome.skip_kind, 'first_run_pad_failed')
        self.assertEqual(sent, ['DOWN'])

    def test_a_loading_screen_is_waited_out_but_bounded(self):
        outcome, sent = self.drive(LOADING, [])
        self.assertFalse(outcome.done)
        self.assertEqual(outcome.skip_kind, 'first_run_transient_timeout')
        self.assertEqual(sent, [])


class Plan(unittest.TestCase):
    def test_plan_is_game_free_and_uses_the_supported_commands(self):
        code, plan = dry()
        self.assertEqual(code, 0, plan)
        self.assertEqual(plan['feature'], 'titleflow')
        self.assertFalse(plan['live_verified'])
        # The default config: story_shared, and no title_flow key of any kind (the flow is on by default).
        self.assertTrue({'auto_continue', 'auto_load', 'skip_logos', 'story_shared'} <= set(plan['config_keys']))
        self.assertFalse({'title_flow', 'title_flow_apply', 'title_flow_session'} & set(plan['config_keys']))
        self.assertIn("c.update(auto_continue=False, auto_load='', skip_logos=True, story_shared=True)",
                      plan['configuration'])
        commands = ' | '.join(plan['commands'])
        self.assertIn("'titleflow', 'gate'", commands)             # the lab scenarios stay available
        self.assertIn("'titleflow', 'allow', 'continue'", commands)
        self.assertIn("'titleflow', 'allow', 'any'", commands)
        # The lab titleload bypasses the detour, and the lab New Game verbs are never called (the opt-in mode presses
        # New Game through pad.script only).
        self.assertNotIn('titleload', commands)
        self.assertNotIn("'titleflow', 'newgame'", commands)
        self.assertNotIn("'ready'", commands)
        self.assertIn("'guest_continue_refused'", plan['assertions'])
        for name in ('host_release_logged', 'guest_synchronized_load', 'release_nonce_matches', 'host_is_leader',
                     'guest_owner_seen'):
            self.assertIn(f"'{name}'", plan['assertions'])
        self.assertTrue(any('title_flow_on_s' in a for a in plan['assertions']), plan['assertions'])
        self.assertTrue(any('default_config_s' in a for a in plan['assertions']), plan['assertions'])
        self.assertNotIn('newgame', plan)   # the New Game modes are opt-in and their evidence plan is absent by default
        self.assertEqual(plan['scenario']['mode'], 'auto')
        steps = ' | '.join(plan['scenario']['steps'])
        self.assertIn("host's own pad Continue", steps)
        self.assertIn('synchronized load', steps)
        self.assertIn('story_shared', plan['scenario']['config'])

    def test_lab_release_plans_are_named_lab_continue_and_lab_any(self):
        for value in ('lab-continue', 'lab-any'):
            code, plan = dry({'TITLEFLOW_RELEASE': value})
            self.assertEqual(code, 0, plan)
            self.assertEqual(plan['scenario']['mode'], value)
            self.assertIn('titleflow gate', ' '.join(plan['scenario']['steps']))
        # The old names are refused loudly instead of silently running the automatic flow.
        for old in ('continue', 'any'):
            code, out = dry({'TITLEFLOW_RELEASE': old})
            self.assertNotEqual(code, 0)
            self.assertIn('lab-continue', str(out))

    def test_together_plan_describes_the_host_new_game_and_the_guests_own(self):
        code, plan = dry({'TITLEFLOW_NEWGAME_TOGETHER': '1'})
        self.assertEqual(code, 0, plan)
        self.assertEqual(plan['scenario']['mode'], 'newgame-together')
        steps = ' | '.join(plan['scenario']['steps'])
        for word in ('native Enter', 'Continue/Load is held', 'synchronized New Game is active', 'guest_newgame',
                     'no lab verb'):
            self.assertIn(word, steps)
        stages = plan['newgame_together']['stages']
        self.assertEqual(sum('tap ENTER' in s['input'] for s in stages), 5)    # every Enter is native, on both copies
        self.assertFalse({'title_flow', 'title_flow_apply', 'title_flow_session'} & set(plan['config_keys']))
        for name in ('host_newgame_logged', 'guest_hears_newgame', 'guest_newgame_line', 'guest_continue_refused_newgame',
                     'refusal_newgame_reason', 'no_mod_started_newgame'):
            self.assertIn(f"'{name}'", plan['assertions'])
        self.assertNotIn("'titleflow', 'newgame'", ' | '.join(plan['commands']))

    def test_together_is_a_separate_opt_in(self):
        for other in ('TITLEFLOW_NEWGAME', 'TITLEFLOW_NEWGAME_DIRECT', 'TITLEFLOW_NEWGAME_PAIRED'):
            code, out = dry({'TITLEFLOW_NEWGAME_TOGETHER': '1', other: '1'})
            self.assertNotEqual(code, 0, other)
            self.assertIn('separate opt-in', str(out))

    def test_newgame_plan_lists_the_staged_press(self):
        code, plan = dry({'TITLEFLOW_NEWGAME': '1', 'TITLEFLOW_NEWGAME_ROW': '1'})
        self.assertEqual(code, 0, plan)
        self.assertEqual(plan['newgame']['row'], 1)
        stages = plan['newgame']['stages']
        self.assertEqual([s['stage'] for s in stages],
                         ['title_continue', 'title_row', 'dialog', 'dialog_ok', 'difficulty', 'confirm_ok', 'text_size'])
        inputs = ' | '.join(s['input'] for s in stages)
        self.assertIn('tap DOWN x1', inputs)
        # Five ENTERs in all after the DOWN: the row, the start dialog OK, the difficulty accept, the difficulty confirm
        # OK and the text-size accept.
        self.assertEqual(sum('tap ENTER' in s['input'] for s in stages), 5)
        self.assertTrue(all(s['expect'] for s in stages))
        self.assertNotIn('pad', plan['newgame'])          # no blind token list any more
        self.assertIn("f'{p}_accept'", plan['assertions'])   # the shared accept evidence, named by the walk's prefix
        self.assertIn("f'{p}_world'", plan['assertions'])
        self.assertNotIn("'titleflow', 'newgame'", ' | '.join(plan['commands']))

    def test_newgame_preflight_plan_states_the_exact_preaccept_expectation(self):
        code, plan = dry({'TITLEFLOW_NEWGAME': '1', 'TITLEFLOW_NEWGAME_PREFLIGHT': '1'})
        self.assertEqual(code, 0, plan)
        self.assertTrue(plan['newgame']['preflight'])
        self.assertIn('start type -1', plan['newgame']['preaccept'])
        self.assertIn('input lock', plan['newgame']['preaccept'])

    def test_paired_plan_stops_both_copies_at_the_text_size_panel(self):
        code, plan = dry({'TITLEFLOW_NEWGAME': '1', 'TITLEFLOW_NEWGAME_PAIRED': '1'})
        self.assertEqual(code, 0, plan)
        self.assertTrue(plan['newgame']['preflight'])
        self.assertIn('one lab direct call per copy', plan['newgame']['accept'])
        self.assertEqual(plan['newgame']['paired']['both_slots'], [0, 1])
        self.assertIn('must match', plan['newgame']['paired']['difficulty'])
        stages = plan['newgame']['stages']
        self.assertEqual([s['stage'] for s in stages],
                         ['title_continue', 'title_row', 'dialog', 'dialog_ok', 'difficulty', 'confirm_ok', 'text_size'])
        # The fifth Enter is replaced by the direct call on both copies.
        self.assertEqual(sum('tap ENTER' in s['input'] for s in stages), 4)
        self.assertIn('both copies', stages[-1]['input'])
        commands = plan['newgame']['accept_commands']
        self.assertIn('titleflow newgame DIFF (host leader)', commands)
        self.assertIn('titleflow ready DIFF (guest)', commands)
        self.assertIn('titleflow direct NONCE (guest)', commands)
        self.assertIn('titleflow direct NONCE (host)', commands)
        self.assertIn("'newgame_paired_matching_difficulty'", plan['assertions'])
        self.assertIn("'newgame_paired_unready_refusal'", plan['assertions'])
        # Per-slot checks are f-strings in the plan's AST listing.
        self.assertTrue(any('no_extra_enter' in a for a in plan['assertions']), plan['assertions'])

    def test_paired_and_direct_opt_ins_are_mutually_exclusive(self):
        code, out = dry({'TITLEFLOW_NEWGAME': '1', 'TITLEFLOW_NEWGAME_DIRECT': '1',
                         'TITLEFLOW_NEWGAME_PAIRED': '1'})
        self.assertNotEqual(code, 0)
        self.assertIn('separate opt-ins', str(out))

    def test_config_keys_are_in_the_mods_guard(self):
        for env in ({}, {'TITLEFLOW_NEWGAME_TOGETHER': '1'}, {'TITLEFLOW_NEWGAME': '1', 'TITLEFLOW_NEWGAME_PAIRED': '1'}):
            code, plan = dry(env)
            self.assertEqual(code, 0, plan)
            guard = feature_smoke.config_keys(MOD_CONFIG.read_text())
            self.assertFalse(set(plan['config_keys']) - guard, set(plan['config_keys']) - guard)


class Scenario(unittest.TestCase):
    def verdict(self, world, checks, env=None, failing=None):
        report, code = run_smoke('titleflow', world, env=env)
        if failing is None:
            self.assertEqual(code, 0, report.get('error') or {k: v for k, v in report.items() if v is False})
            self.assertTrue(report['pass'])
            for name in checks:
                self.assertIs(report.get(name), True, name)
        else:
            self.assertEqual(code, 1, (failing, report.get('error')))
            self.assertIs(report.get(failing), False, (failing, report))
        return report

    def test_continue_release_passes_and_drives_the_gate_with_pad(self):
        w = lab_world()
        report = self.verdict(w, CONTINUE_CHECKS, env=LAB)
        commands = titleflow_commands(w)
        self.assertLess(commands.index('titleflow gate'), commands.index('titleflow allow continue'))
        self.assertIn('titleflow status', commands)
        # One pad.script Continue, pressed while gated; the lab titleload verb is never used.
        self.assertEqual(len(pads(w)), 1)
        self.assertIn('tap ENTER', ' '.join(pads(w)[0][2]))
        self.assertNotIn('titleload', ' '.join(' '.join(c[2]) for c in w.calls if c[0] == 'ds'))
        self.assertEqual((report['refusal'], report['release']), (REFUSE, RELEASE))

    def test_title_observation_lifetime_and_disarm(self):
        checks = CONTINUE_CHECKS + ['title_menu_instance_s0', 'title_menu_instance_s1',
                                     'title_observation_invalidated', 'title_observation_disarmed_s0',
                                     'title_observation_disarmed_s1']
        self.verdict(lab_world(), checks, env={**LAB, 'TITLEFLOW_OBSERVE': '1'})
        self.verdict(lab_world(stale_observation=True), checks,
                     env={**LAB, 'TITLEFLOW_OBSERVE': '1'}, failing='title_observation_invalidated')

    def test_any_release_lets_the_guests_own_continue_through_pad(self):
        w = titleflow_world('lab-any')
        self.verdict(w, ANY_CHECKS, env={'TITLEFLOW_RELEASE': 'lab-any'})
        self.assertEqual(len(pads(w)), 2)                                  # the refused one, then the allowed one
        self.assertEqual(w.ui_state, WORLD)
        self.assertIn('titleflow allow any', titleflow_commands(w))

    def test_a_copy_not_on_the_title_sends_no_input(self):
        w = lab_world(start_state=LOADING)
        report, code = run_smoke('titleflow', w, env=LAB)
        self.assertEqual(code, 1)
        self.assertIs(report.get('on_title_s1'), False)
        self.assertFalse(pads(w), w.calls)

    def test_a_gate_that_is_not_installed_fails(self):
        self.verdict(lab_world(gate_installed=False), CONTINUE_CHECKS, env=LAB, failing='gate_installed_s0')

    def test_a_title_without_its_card_or_gone_black_fails(self):
        self.verdict(lab_world(cards=False), CONTINUE_CHECKS, env=LAB, failing='guest_card_waits')
        self.verdict(lab_world(lit=2.1), CONTINUE_CHECKS, env=LAB, failing='guest_title_not_black')

    def test_a_continue_that_is_not_refused_fails(self):
        self.verdict(lab_world(refuse=False), CONTINUE_CHECKS, env=LAB, failing='guest_continue_refused')

    def test_a_refusal_for_another_reason_fails_the_reason_check(self):
        self.verdict(lab_world(refusal='TITLEFLOW refused title load slot 15 255: already in the world'),
                     CONTINUE_CHECKS, env=LAB, failing='refusal_waits_for_leader')

    def test_a_refusal_for_another_slot_fails_the_slot_check(self):
        self.verdict(lab_world(refusal='TITLEFLOW refused title load slot 1 0: waiting for the host to release Continue/Load'),
                     CONTINUE_CHECKS, env=LAB, failing='refusal_is_continue_slot')

    def test_no_release_load_fails(self):
        self.verdict(lab_world(release_load=False), CONTINUE_CHECKS, env=LAB, failing='guest_release_load')

    def test_no_world_after_the_release_fails(self):
        self.verdict(lab_world(world_entry=False), CONTINUE_CHECKS, env=LAB, failing='guest_in_world_after_allow')

    def test_the_server_rules_are_required(self):
        self.verdict(lab_world(story_save='off'), CONTINUE_CHECKS, env=LAB, failing='story_save_on')
        self.verdict(lab_world(cargo='off'), CONTINUE_CHECKS, env=LAB, failing='cargo_on')
        self.verdict(lab_world(preset='solo'), CONTINUE_CHECKS, env=LAB, failing='server_friends')

    def test_a_failed_ending_is_reported_by_the_standard_cleanup(self):
        w = lab_world(); w.ending_ok = False
        report, code = run_smoke('titleflow', w, env=LAB)
        self.assertEqual(code, 1)
        self.assertIs(report.get('saves_unchanged'), False)

    # The default scenario: the automatic flow a player gets (no lab verb at all).
    def test_default_flow_refuses_the_guest_then_the_hosts_own_continue_releases_it(self):
        w = titleflow_world()
        report = self.verdict(w, AUTO_CHECKS)          # no env: the default scenario
        self.assertEqual((report['refusal'], report['release']), (REFUSE, RELEASE))
        self.assertEqual(report['host_release'], HOST_RELEASE)
        # No lab verb: only status reads; the guest's pad Continue first, then the host's own.
        commands = titleflow_commands(w)
        self.assertEqual({c for c in commands}, {'titleflow status'}, commands)
        scripts = [(c[1], pad_text(c)) for c in pads(w)]
        self.assertEqual([slot for slot, _ in scripts], [1, 0], scripts)
        self.assertTrue(all('tap ENTER' in text for _, text in scripts))
        self.assertNotIn('titleload', ' '.join(' '.join(c[2]) for c in w.calls if c[0] == 'ds'))
        self.assertEqual((w.ui(0), w.ui(1)), (WORLD, WORLD))

    def test_default_flow_with_the_observation_armed(self):
        checks = AUTO_CHECKS + ['title_menu_instance_s0', 'title_menu_instance_s1', 'title_observation_invalidated',
                                'title_observation_disarmed_s0', 'title_observation_disarmed_s1']
        self.verdict(titleflow_world(), checks, env={'TITLEFLOW_OBSERVE': '1'})
        self.verdict(titleflow_world(stale_observation=True), checks, env={'TITLEFLOW_OBSERVE': '1'},
                     failing='title_observation_invalidated')

    def test_default_flow_mutants(self):
        self.verdict(titleflow_world(refuse=False), AUTO_CHECKS, failing='guest_continue_refused')
        self.verdict(titleflow_world(refusal='TITLEFLOW refused title load slot 15 255: already in the world'),
                     AUTO_CHECKS, failing='refusal_waits_for_leader')
        self.verdict(titleflow_world(refusal='TITLEFLOW refused title load slot 1 0: ' + 'waiting for the host to '
                                     'release Continue/Load'), AUTO_CHECKS, failing='refusal_is_continue_slot')
        self.verdict(titleflow_world(host_release=False), AUTO_CHECKS, failing='host_release_logged')
        self.verdict(titleflow_world(release_load=False), AUTO_CHECKS, failing='guest_synchronized_load')
        self.verdict(titleflow_world(host_nonce=9), AUTO_CHECKS, failing='release_nonce_matches')
        self.verdict(titleflow_world(world_entry=False), AUTO_CHECKS, failing='in_world_s0')
        self.verdict(titleflow_world(guest_world=False), AUTO_CHECKS, failing='in_world_s1')

    def test_default_flow_host_continue_must_not_be_refused(self):
        # The host's own Continue refused (the guests' reason shown on the host) is not a release.
        self.verdict(titleflow_world(host_refused=True), AUTO_CHECKS, failing='host_continue_not_refused')

    def test_the_default_config_must_turn_the_flow_on_by_itself(self):
        self.verdict(titleflow_world(flow_on=False), AUTO_CHECKS, failing='title_flow_on_s0')
        for key, value in (('title_flow', True), ('title_flow_apply', True), ('title_flow_session', 'x')):
            report = self.verdict(titleflow_world(stale_config={key: value}), AUTO_CHECKS, failing='default_config_s0')
            self.assertEqual(report['config_title_flow_keys_s0'], [key])
        # Only the lab New Game switch may be in a config, and only in the lab New Game modes.
        for mode in (titleflow_world(newgame=True, direct=True, paired=True),):
            self.verdict(mode, PAIRED_CHECKS, env={'TITLEFLOW_NEWGAME': '1', 'TITLEFLOW_NEWGAME_PAIRED': '1'})

    def test_the_owner_must_be_seen(self):
        self.verdict(titleflow_world(leader=False), AUTO_CHECKS, failing='host_is_leader')
        self.verdict(titleflow_world(owner_seen=False), AUTO_CHECKS, failing='guest_owner_seen')

    # TITLEFLOW_NEWGAME_TOGETHER=1: the host's native New Game holds the guest, which then starts its own.
    def together_env(self):
        return {'TITLEFLOW_NEWGAME_TOGETHER': '1'}

    def test_together_host_new_game_holds_the_guest_until_its_own_new_game(self):
        w = titleflow_world(together=True)
        report = self.verdict(w, TOGETHER_CHECKS, env=self.together_env())
        self.assertEqual(report['guest_newgame_log'], GUEST_NEWGAME)
        self.assertEqual(report['refusal_newgame'], REFUSE_NEWGAME)
        self.assertEqual(report['together_nonce'], 7)
        self.assertIn('directive=start_newgame#7(', report['guest_newgame_directive_status'])
        self.assertIn('ng_world=1', report['newgame_world_status'])
        self.assertIn('ng_world=1', report['guest_newgame_world_status'])
        # No lab verb anywhere, and every Enter is a pad Enter: five on each copy's walk, one more on the guest's
        # refused Continue.
        self.assertNotIn('titleflow newgame', ' '.join(titleflow_commands(w)))
        self.assertNotIn('titleflow direct', ' '.join(titleflow_commands(w)))
        host = [pad_text(c) for c in pads(w) if c[1] == 0]
        guest = [pad_text(c) for c in pads(w) if c[1] == 1]
        self.assertEqual(sum('tap ENTER' in t for t in host), 5, host)
        self.assertEqual(sum('tap ENTER' in t for t in guest), 6, guest)
        # Order: the guest's refused Continue comes before the guest's own walk (its first DOWN).
        self.assertIn('tap ENTER', guest[0])
        self.assertNotIn('tap DOWN', guest[0])
        self.assertTrue(any('tap DOWN' in t for t in guest[1:]))
        stages = [r['stage'] for r in report['guest_newgame_stages']]
        for name in ('title_continue', 'title_row_1', 'dialog', 'dialog_ok', 'difficulty_accept', 'confirm_ok',
                     'text_size_accept_pad'):
            self.assertIn(name, stages)

    def test_together_mutants(self):
        env = self.together_env()
        self.verdict(titleflow_world(together=True, host_newgame_line=False), TOGETHER_CHECKS, env=env,
                     failing='host_newgame_logged')
        self.verdict(titleflow_world(together=True, guest_directive=False), TOGETHER_CHECKS, env=env,
                     failing='guest_hears_newgame')
        self.verdict(titleflow_world(together=True, guest_newgame_line=False), TOGETHER_CHECKS, env=env,
                     failing='guest_newgame_line')
        # The guest's Continue not refused during the host's New Game, or refused for the wrong reason.
        self.verdict(titleflow_world(together=True, ng_refuses=False), TOGETHER_CHECKS, env=env,
                     failing='guest_continue_refused_newgame')
        self.verdict(titleflow_world(together=True, ng_refusal=REFUSE), TOGETHER_CHECKS, env=env,
                     failing='refusal_newgame_reason')
        self.verdict(titleflow_world(together=True, ng_refusal=REFUSE_NEWGAME.replace('15 255', '1 0')), TOGETHER_CHECKS,
                     env=env, failing='refusal_newgame_is_continue_slot')
        # The mod must not start anyone's New Game.
        self.verdict(titleflow_world(together=True, mod_starts_guest=True), TOGETHER_CHECKS, env=env,
                     failing='guest_not_started_by_host')
        self.verdict(titleflow_world(together=True, mod_direct_dispatch=True), TOGETHER_CHECKS, env=env,
                     failing='no_mod_started_newgame')
        # The host's own native evidence still has to hold.
        self.verdict(titleflow_world(together=True, ng_same=False), TOGETHER_CHECKS, env=env,
                     failing='newgame_same_instance')
        self.verdict(titleflow_world(together=True, ng_world=False), TOGETHER_CHECKS, env=env, failing='newgame_world')
        self.verdict(titleflow_world(together=True, paired_world=(True, False)), TOGETHER_CHECKS, env=env,
                     failing='guest_newgame_world')

    def test_together_unknown_stage_on_the_guests_walk_sends_no_further_input(self):
        w = titleflow_world(together=True, break_after='newgame')
        report, code = run_smoke('titleflow', w, env=self.together_env())
        self.assertEqual(code, 1)
        self.assertEqual(report['newgame_failed_stage'], 'title_row_1')     # the host's walk fails closed first
        self.assertFalse([c for c in pads(w) if c[1] == 1])                 # the guest was never touched

    # TITLEFLOW_NEWGAME=1: a normal pad New Game observed on s0. The guest presses nothing.
    def test_newgame_staged_walk_proves_accept_lock_and_world(self):
        w = titleflow_world(newgame=True)
        report = self.verdict(w, NEWGAME_CHECKS, env={'TITLEFLOW_NEWGAME': '1'})
        # The fake's UI line is the guest's (still on the title); s0's world is the status's ng_world.
        self.assertIn('ng_world=1', report['newgame_world_status'])
        scripts = [pad_text(c) for c in pads(w)]
        self.assertEqual(sum('tap DOWN' in s for s in scripts), 1)       # one row move
        self.assertEqual(sum('tap ENTER' in s for s in scripts), 5)      # row, dialog OK, difficulty, confirm OK, accept
        self.assertEqual(sum('tap LEFT' in s for s in scripts), 2)       # both dialogs open on Cancel here
        stages = [r['stage'] for r in report['newgame_stages']]
        for name in ('title_continue', 'title_row_1', 'dialog', 'dialog_ok', 'difficulty_accept', 'confirm_ok',
                     'text_size_accept_pad'):
            self.assertIn(name, stages)
        # The lab verbs (titleflow newgame/ready) and the native start are never used.
        self.assertNotIn('titleflow newgame', ' '.join(titleflow_commands(w)))
        self.assertNotIn('titleflow ready', ' '.join(titleflow_commands(w)))
        self.assertTrue(report['newgame_accept_this'] == report['newgame_instances_before']['0'],
                        (report['newgame_accept_this'], report['newgame_instances_before']))

    def test_newgame_preflight_records_native_fields_before_accept(self):
        w = titleflow_world(newgame=True)
        def adapter(world, slot, args):
            # The exact 2026-12-11 text-size-panel values (the pinned -1 sentinel, Normal 2, nonzero cue/fade, lock 0).
            world.log(slot, 'TITLEFLOW adapter: ng_adapter=off ng_launch_ready=0 ng_launch_why=runtime_proof_missing '
                             'ng_panel_fontsize=1 ng_start_type_now=-1 ng_diff_byte=2 '
                             'ng_cue=0x2c2c5804a00 ng_fade_cb=0x2c2c8a558e0 ng_lock_now=0')
            return ''
        w.on_ds(r'titleflow adapter', adapter)
        report = self.verdict(w, [*NEWGAME_CHECKS, 'newgame_preaccept_read', 'newgame_preaccept_sentinel'],
                              env={'TITLEFLOW_NEWGAME': '1', 'TITLEFLOW_NEWGAME_PREFLIGHT': '1'})
        self.assertEqual(report['newgame_preaccept']['ng_start_type_now'], '-1')
        self.assertEqual(report['newgame_preaccept']['ng_diff_byte'], '2')
        self.assertEqual(report['newgame_preaccept']['ng_lock_now'], '0')

    def test_direct_newgame_requires_guest_receipt_and_replaces_the_last_pad_input(self):
        env = {'TITLEFLOW_NEWGAME': '1', 'TITLEFLOW_NEWGAME_DIRECT': '1'}
        for guest_directive in (True, False):
            with self.subTest(guest_directive=guest_directive):
                w = titleflow_world(newgame=True, direct=True, guest_directive=guest_directive)
                report, code = run_smoke('titleflow', w, env=env)
                self.assertEqual(code, 0 if guest_directive else 1, report.get('error', report))
                commands = ' '.join(titleflow_commands(w))
                self.assertIn('titleflow newgame 2', commands)
                self.assertEqual('titleflow direct 7' in commands, guest_directive)
                self.assertFalse(any(r['stage'] == 'text_size_accept_pad' for r in report['newgame_stages']))

    def test_newgame_preflight_refuses_an_actual_accept_as_the_sentinel(self):
        # A start type 1 at the preflight means the native start already happened: the dry fixture must fail closed
        # before the text-size accept input is sent.
        w = titleflow_world(newgame=True)
        def adapter(world, slot, args):
            world.log(slot, 'TITLEFLOW adapter: ng_adapter=off ng_launch_ready=0 ng_panel_fontsize=1 '
                             'ng_start_type_now=1 ng_diff_byte=2 ng_cue=0x1a2b ng_fade_cb=0x3c4d ng_lock_now=1')
            return ''
        w.on_ds(r'titleflow adapter', adapter)
        report, code = run_smoke('titleflow', w, env={'TITLEFLOW_NEWGAME': '1', 'TITLEFLOW_NEWGAME_PREFLIGHT': '1'})
        self.assertEqual(code, 1)
        self.assertEqual(report['newgame_failed_stage'], 'preaccept_sentinel')
        self.assertFalse(any(r['stage'] == 'text_size_accept_pad' for r in report['newgame_stages']))

    def test_newgame_preflight_stops_before_accept_when_fields_are_missing(self):
        w = titleflow_world(newgame=True)
        report, code = run_smoke('titleflow', w, env={'TITLEFLOW_NEWGAME': '1', 'TITLEFLOW_NEWGAME_PREFLIGHT': '1'})
        self.assertEqual(code, 1)
        self.assertEqual(report['newgame_failed_stage'], 'preaccept_read')
        self.assertFalse(any(r['stage'] == 'text_size_accept_pad' for r in report['newgame_stages']))

    def test_newgame_unknown_stage_stops_before_the_next_input(self):
        w = titleflow_world(newgame=True, break_after='newgame')
        report, code = run_smoke('titleflow', w, env={'TITLEFLOW_NEWGAME': '1'})
        self.assertEqual(code, 1)
        self.assertEqual(report['newgame_failed_stage'], 'title_row_1')
        self.assertIn('UI state: unknown', report['newgame_last_observation'])
        scripts = [pad_text(c) for c in pads(w)]
        self.assertEqual(len(scripts), 1, scripts)                       # only the DOWN; the unknown screen got no ENTER
        self.assertIn('tap DOWN', scripts[0])

    def test_newgame_accept_timeout_saves_the_last_observation(self):
        w = titleflow_world(newgame=True, ng_accept=False)
        report, code = run_smoke('titleflow', w, env={'TITLEFLOW_NEWGAME': '1'})
        self.assertEqual(code, 1)
        self.assertEqual(report['newgame_failed_stage'], 'accept')
        self.assertIs(report.get('newgame_accept'), False)
        self.assertIn('ng_accept=0', report['newgame_last_status'])
        self.assertTrue(report['newgame_last_observation'].startswith('UI state:'),
                        report['newgame_last_observation'])
        # The text-size panel itself is in the stage log, so a timed-out accept still says which screen it saw.
        self.assertTrue(any('itm_font_size' in r.get('ui', '') for r in report['newgame_stages']))

    def test_newgame_ok_focused_dialogs_need_no_left_move(self):
        w = titleflow_world(newgame=True, dialog_default='ok')
        self.verdict(w, NEWGAME_CHECKS, env={'TITLEFLOW_NEWGAME': '1'})
        self.assertEqual([s for s in (pad_text(c) for c in pads(w)) if 'tap LEFT' in s], [])

    def test_newgame_unknown_dialog_focus_fails_closed(self):
        w = titleflow_world(newgame=True, unknown_dialog_focus=True)
        report, code = run_smoke('titleflow', w, env={'TITLEFLOW_NEWGAME': '1'})
        self.assertEqual(code, 1)
        self.assertEqual(report['newgame_failed_stage'], 'dialog_ok')
        self.assertIn('Start a new game?', report['newgame_last_observation'])
        scripts = [pad_text(c) for c in pads(w)]
        self.assertEqual(sum('tap ENTER' in s for s in scripts), 1, scripts)  # no blind ENTER on an unknown focus

    def test_newgame_without_a_start_dialog_still_walks_the_rest(self):
        checks = [c for c in NEWGAME_CHECKS if c not in ('newgame_stage_dialog_ok', 'newgame_start_dialog')]
        report = self.verdict(titleflow_world(newgame=True, start_dialog=False), checks,
                              env={'TITLEFLOW_NEWGAME': '1'})
        self.assertIs(report.get('newgame_start_dialog'), False)

    def test_newgame_row_with_a_generic_name_is_found_by_index(self):
        self.verdict(titleflow_world(newgame=True, row_name=False), NEWGAME_CHECKS, env={'TITLEFLOW_NEWGAME': '1'})

    def test_newgame_on_another_instance_fails(self):
        self.verdict(titleflow_world(newgame=True, ng_same=False), NEWGAME_CHECKS,
                     env={'TITLEFLOW_NEWGAME': '1'}, failing='newgame_same_instance')

    def test_newgame_without_the_input_lock_fails(self):
        self.verdict(titleflow_world(newgame=True, ng_lock=False), NEWGAME_CHECKS,
                     env={'TITLEFLOW_NEWGAME': '1'}, failing='newgame_lock_seen')

    def test_newgame_without_a_world_fails(self):
        self.verdict(titleflow_world(newgame=True, ng_world=False), NEWGAME_CHECKS,
                     env={'TITLEFLOW_NEWGAME': '1'}, failing='newgame_world')

    # TITLEFLOW_NEWGAME_PAIRED=1: both copies reach their own text-size panel and accept one synchronized nonce.
    def paired_env(self):
        return {'TITLEFLOW_NEWGAME': '1', 'TITLEFLOW_NEWGAME_PAIRED': '1'}

    def test_paired_both_copies_accept_the_same_nonce_and_reach_their_own_world(self):
        w = titleflow_world(newgame=True, direct=True, paired=True)
        report = self.verdict(w, PAIRED_CHECKS, env=self.paired_env())
        commands = titleflow_commands(w)
        self.assertIn('titleflow newgame 2', commands)
        self.assertIn('titleflow ready 2', commands)
        # The guest's blind call, then one call per copy, then one refused repeat per copy.
        self.assertEqual(commands.count('titleflow direct 7'), 5, commands)
        directs = [i for i, command in enumerate(commands) if command == 'titleflow direct 7']
        ready_at = commands.index('titleflow ready 2')
        self.assertLess(directs[0], ready_at)          # the blind call comes before the explicit Ready
        self.assertGreater(directs[1], ready_at)       # the first accepting call comes after it
        self.assertEqual(report['newgame_paired_nonce'], 7)
        self.assertEqual(report['newgame_paired_difficulties'], {'0': 2, '1': 2})
        self.assertEqual(report['newgame_paired_pad_enters_s0'], 4)
        self.assertEqual(report['newgame_paired_pad_enters_s1'], 4)
        self.assertIn('ng_world=1', report['newgame_paired_world_status_s0'])
        self.assertIn('ng_world=1', report['newgame_paired_world_status_s1'])
        self.assertIn('local_not_ready', report['newgame_paired_unready_receipt'])
        self.assertIn('lab_proof_used', report['newgame_paired_repeat_receipt_s0'])
        self.assertIn('lab_proof_used', report['newgame_paired_repeat_receipt_s1'])
        # Four ENTER pads and two LEFT moves on each copy; the fifth ENTER is never sent.
        for slot in (0, 1):
            scripts = [pad_text(c) for c in pads(w) if c[1] == slot]
            self.assertEqual(sum('tap ENTER' in s for s in scripts), 4, scripts)
            self.assertEqual(sum('tap LEFT' in s for s in scripts), 2, scripts)
            self.assertFalse(any(r['stage'] == 'text_size_accept_pad' for r in report[f'newgame_s{slot}_stages']))

    def test_paired_unready_guest_that_dispatches_fails_the_refusal(self):
        self.verdict(titleflow_world(newgame=True, direct=True, paired=True, paired_unready_dispatches=True),
                     PAIRED_CHECKS, env=self.paired_env(), failing='newgame_paired_unready_refusal')

    def test_paired_different_panel_difficulties_fail(self):
        self.verdict(titleflow_world(newgame=True, direct=True, paired=True, paired_guest_diff=3),
                     PAIRED_CHECKS, env=self.paired_env(), failing='newgame_paired_matching_difficulty')

    def test_paired_guest_that_never_readies_fails(self):
        self.verdict(titleflow_world(newgame=True, direct=True, paired=True, paired_guest_ready=False),
                     PAIRED_CHECKS, env=self.paired_env(), failing='newgame_paired_guest_ready')

    def test_paired_one_copy_without_its_world_fails(self):
        self.verdict(titleflow_world(newgame=True, direct=True, paired=True, paired_world=(True, False)),
                     PAIRED_CHECKS, env=self.paired_env(), failing='newgame_paired_world_s1')

    def test_paired_first_run_calibration_follows_the_exact_screen_after_accept(self):
        world = titleflow_world(newgame=True, direct=True, paired=True, paired_sdr=('confirm', 'slider'))
        result = self.verdict(world, PAIRED_CHECKS, env=self.paired_env())
        self.assertEqual([step['key'] for step in result['newgame_paired_setup_s0']], ['ENTER'])
        self.assertEqual([step['key'] for step in result['newgame_paired_setup_s1']], ['DOWN', 'ENTER'])
        self.assertEqual(result['newgame_paired_pad_enters_s1'], 4)

    def test_paired_unknown_calibration_state_never_sends_input(self):
        world = titleflow_world(newgame=True, direct=True, paired=True, paired_sdr=(None, 'unknown'))
        result = self.verdict(world, PAIRED_CHECKS, env=self.paired_env(), failing='newgame_paired_reached_s1')
        self.assertEqual(result['newgame_paired_setup_s1'], [])
        self.assertEqual(result['newgame_paired_first_run_skip_s1']['kind'], 'first_run_page_unpinned')

    def test_paired_first_run_uses_the_default_birthday_after_native_accept(self):
        world = titleflow_world(newgame=True, direct=True, paired=True, paired_sdr=('first_run', 'first_run'))
        result = self.verdict(world, PAIRED_CHECKS, env=self.paired_env())
        steps = ['brightness', 'brightness_confirm', 'birthday_month', 'birthday_day', 'birthday_confirm',
                 'birthday_decided']
        for slot in (0, 1):
            self.assertEqual([step['stage'] for step in result[f'newgame_paired_setup_s{slot}']], steps)
            self.assertEqual(result[f'newgame_paired_pad_enters_s{slot}'], 4)
            self.assertEqual(result[f'newgame_paired_reached_state_s{slot}'], 'cutscene')

    def test_paired_a_first_run_page_that_never_changes_stops_before_the_next_press(self):
        world = titleflow_world(newgame=True, direct=True, paired=True, paired_sdr=('stuck', 'first_run'))
        result = self.verdict(world, PAIRED_CHECKS, env=self.paired_env(), failing='newgame_paired_reached_s0')
        self.assertEqual([step['key'] for step in result['newgame_paired_setup_s0']], ['DOWN'])
        self.assertEqual(result['newgame_paired_first_run_skip_s0']['kind'], 'first_run_page_stuck')

    def test_paired_a_wrong_first_run_press_that_lands_off_the_pin_fails(self):
        world = titleflow_world(newgame=True, direct=True, paired=True, paired_sdr=('wrong', 'first_run'))
        result = self.verdict(world, PAIRED_CHECKS, env=self.paired_env(), failing='newgame_paired_reached_s0')
        self.assertEqual(result['newgame_paired_first_run_skip_s0']['kind'], 'first_run_page_unpinned')


# TITLEFLOW_LAUNCHER=1: the launchers' own group (keylessgroup.Pair is replaced by FakePair; its answer is scripted).
HOST_ACCOUNT = '76561198000000001'
SERVER_ID = 'abc123def'


def launcher_group():
    command = ('"C:\\Games\\launcher-test\\openstrand-server.exe" "--port" "49100" "--bind" "0.0.0.0" "--prefix" "w123456" '
               '"--data" "world.json" "--idle-exit" "21600" "--policy" "friends" "--relay-port" "49100" "--relay-key" "w123456" '
               '"--default-name" "Porter" "--owner" "' + 'a' * 64 + '" "--host-account" "' + HOST_ACCOUNT + '"')
    return {'port': 49100, 'key': 'w123456', 'session': 123456, 'host_exit': 0, 'join_exit': 0,
            'server': {'running': 1, 'pid': 42, 'command': command},
            'join_report': {'start': True, 'account': 'p555', 'policy': {'server': SERVER_ID, 'preset': 'friends'}},
            'configs': {0: {'online_server': 'http://127.0.0.1:49100/w123456/auth/ds', 'player_id': 777, 'story_shared': True},
                        1: {'online_server': 'http://127.0.0.1:49100/w123456/k/p555/auth/ds', 'player_id': 555, 'story_shared': True}},
            'configs_changed': {0: True, 1: True},
            'joiner_before': {'active': 'own1', 'playthroughs': [{'id': 'own1', 'kind': 'own', 'server_id': ''}]},
            'joiner_after': {'active': 'sh1', 'playthroughs': [{'id': 'own1', 'kind': 'own', 'server_id': ''},
                                                               {'id': 'sh1', 'kind': 'shared', 'server_id': SERVER_ID}]}}


class FakePair:
    group, players_, stopped, restored, made = None, [], True, True, []

    def __init__(self, live, mod, lab, run, session):
        FakePair.made.append(session)

    def start(self, switches, baseline=('ep3-28h',), host_saves=True):
        import copy
        FakePair.switches, FakePair.host_saves = dict(switches), host_saves
        return copy.deepcopy(FakePair.group)

    def players(self):
        return list(FakePair.players_)

    def stop(self):
        return FakePair.stopped

    def restore(self):
        return FakePair.restored


LAUNCHER_ENV = {'TITLEFLOW_LAUNCHER': '1'}
LAUNCHER_CHECKS = ['host_launcher_ran', 'launcher_started_one_server', 'server_default_rules', 'server_owner_key',
                   'server_host_account_steam', 'join_launcher_ran', 'host_signs_in_as_steam', 'joiner_signs_in_by_name',
                   'joiner_account_reported', 'joiner_first_time', 'joiner_plays_the_groups_story', 'server_without_keys',
                   'server_knows_host_game_as_host_account', 'server_knows_joiner_by_name', 'launcher_server_stopped',
                   'launcher_state_restored'] + AUTO_CHECKS


class LauncherGroup(unittest.TestCase):
    """The default scenario on the group the launchers make: a keyless server whose host the launcher names by the
    Steam account (the host leads), and a first-time joiner who plays the group's story (story_shared)."""

    def run_launcher(self, *, change=None, players=None, identity='none', failing=None, **world):
        import keylessgroup
        from unittest import mock
        group = launcher_group()
        if change:
            change(group)
        FakePair.group, FakePair.made = group, []
        FakePair.players_ = [(HOST_ACCOUNT, 'Porter'), ('p555', 'Porter')] if players is None else players
        w = titleflow_world(**world)
        w.http_rules.insert(0, ('GET', __import__('re').compile(r'/coop/policy'), lambda w, body, token: {
            'preset': 'friends', 'settings': [{'key': 'story_save', 'value': 'on'}, {'key': 'cargo', 'value': 'on'},
                                              {'key': 'identity', 'value': identity}]}))
        with mock.patch.object(keylessgroup, 'Pair', FakePair), \
                mock.patch.object(keylessgroup, 'wait_players', lambda pair, count, seconds=60: pair.players()):
            report, code = run_smoke('titleflow', w, env=LAUNCHER_ENV)
        if failing is None:
            self.assertEqual(code, 0, report.get('error') or {k: v for k, v in report.items() if v is False})
            for name in LAUNCHER_CHECKS:
                self.assertIs(report.get(name), True, name)
        else:
            self.assertEqual(code, 1, (failing, report.get('error')))
            self.assertIs(report.get(failing), False, (failing, report))
        return report, w

    def test_the_launchers_group_passes_and_adds_only_the_test_switches(self):
        report, w = self.run_launcher()
        self.assertEqual(FakePair.switches, {'auto_continue': False, 'auto_load': '', 'skip_logos': True, 'virtual_pad': True,
                                             'puppet_probe': True})
        self.assertEqual(report['host_account'], HOST_ACCOUNT)
        self.assertEqual(len(FakePair.made), 1)
        self.assertEqual((w.ui(0), w.ui(1)), (WORLD, WORLD))
        self.assertFalse([c for c in w.calls if c[0] == 'setup'], 'the kit server is not used')

    def newjoin(self, *, saved=0, shared=True, change=None, failing=None):
        """TITLEFLOW_NEWJOIN: the host has no save on the server (a New Game together); the joiner still plays the group's story."""
        import keylessgroup
        from unittest import mock
        def empty(g):
            g['joiner_after']['playthroughs'][1].update({'new_together': '1', 'title': '', 'host_fingerprint': ''})
            if change:
                change(g)
        group = launcher_group()
        empty(group)
        FakePair.group, FakePair.made = group, []
        FakePair.players_ = [(HOST_ACCOUNT, 'Porter'), ('p555', 'Porter')]
        w = titleflow_world()
        w.http_rules.insert(0, ('GET', __import__('re').compile(r'/coop/policy'), lambda w, body, token: {
            'preset': 'friends', 'settings': [{'key': 'story_save', 'value': 'on'}, {'key': 'cargo', 'value': 'on'},
                                              {'key': 'identity', 'value': 'none'}]}))
        w.http_rules.insert(0, ('GET', __import__('re').compile(r'/coop/story-save\?player=p555'), lambda w, body, token: {
            'generation': saved, 'next_generation': saved + 1, 'host_shared': shared}))
        with mock.patch.object(keylessgroup, 'Pair', FakePair), \
                mock.patch.object(keylessgroup, 'wait_players', lambda pair, count, seconds=60: pair.players()):
            report, code = run_smoke('titleflow', w, env=dict(LAUNCHER_ENV, TITLEFLOW_NEWJOIN='1'))
        if failing is None:
            self.assertEqual(code, 0, report.get('error') or {k: v for k, v in report.items() if v is False})
            for name in ('server_has_no_host_save', 'server_knows_host_shares_story', 'joiner_playthrough_empty_new_together'):
                self.assertIs(report.get(name), True, name)
            self.assertIs(FakePair.host_saves, False)
        else:
            self.assertEqual(code, 1, (failing, report.get('error')))
            self.assertIs(report.get(failing), False, (failing, report))
        return report

    def test_a_new_game_together_joiner_plays_the_groups_empty_playthrough(self):
        self.newjoin()
        self.assertEqual(json.loads(subprocess.run([sys.executable, str(KIT / 'titleflow_smoke.py'), 't1', '--plan'], capture_output=True, text=True,
                                                   env=dict(os.environ, TITLEFLOW_LAUNCHER='1', TITLEFLOW_NEWJOIN='1')).stdout or '{}').get('scenario', {}).get('mode'),
                         'launcher-newjoin')

    def test_a_new_game_together_fails_without_what_it_needs(self):
        self.newjoin(saved=3, failing='server_has_no_host_save')                      # the host had a save after all: not this scenario
        self.newjoin(shared=False, failing='server_knows_host_shares_story')          # the server was never told the host plays the shared story
        def own(g):
            g['joiner_after']['active'] = 'own1'
        self.newjoin(change=own, failing='joiner_plays_the_groups_story')            # the joiner kept their own story
        def taken(g):
            g['joiner_after']['playthroughs'][1]['host_fingerprint'] = 'abc'
        self.newjoin(change=taken, failing='joiner_playthrough_empty_new_together')   # it took a host save
        def plain(g):
            g['joiner_after']['playthroughs'][1].pop('new_together')
        self.newjoin(change=plain, failing='joiner_playthrough_empty_new_together')

    def test_the_plan_names_the_launcher_mode(self):
        plan = json.loads(subprocess.run([sys.executable, str(KIT / 'titleflow_smoke.py'), 't1', '--plan'], capture_output=True,
                                         text=True, env=dict(os.environ, TITLEFLOW_LAUNCHER='1')).stdout or '{}')
        self.assertEqual(plan.get('scenario', {}).get('mode'), 'launcher', plan)

    def test_without_a_host_account_nobody_leads(self):
        # The bug of v0.4.2: the launcher named its server's owner by its key only; under identity none nobody led.
        def drop(g):
            g['server']['command'] = g['server']['command'].replace('"--host-account" "' + HOST_ACCOUNT + '"', '')
        self.run_launcher(change=drop, failing='server_host_account_steam')
        self.run_launcher(leader=False, owner_seen=False, failing='host_is_leader')

    def test_a_first_time_joiner_without_shared_story_fails(self):
        def plain(g):
            del g['configs'][1]['story_shared']
        self.run_launcher(change=plain, failing='default_config_s1')
        def own(g):
            g['joiner_after']['active'] = 'own1'
        self.run_launcher(change=own, failing='joiner_plays_the_groups_story')
        def returning(g):
            g['joiner_before']['playthroughs'].append({'id': 'old', 'kind': 'shared', 'server_id': SERVER_ID})
        self.run_launcher(change=returning, failing='joiner_first_time')

    def test_the_server_must_be_the_default_one(self):
        self.run_launcher(identity='keys', failing='server_without_keys')
        def policy_set(g):
            g['server']['command'] += ' "--policy-set" "identity=keys"'
        self.run_launcher(change=policy_set, failing='server_default_rules')
        def two(g):
            g['server']['running'] = 2
        self.run_launcher(change=two, failing='launcher_started_one_server')

    def test_sign_ins_and_launcher_runs_are_judged(self):
        self.run_launcher(players=[('p777', 'Porter'), ('p555', 'Porter')], failing='server_knows_host_game_as_host_account')
        def keyed(g):
            g['configs'][0]['online_server'] = 'http://127.0.0.1:49100/w123456/k/p777/auth/ds'
        self.run_launcher(change=keyed, failing='host_signs_in_as_steam')
        def host_failed(g):
            g['host_exit'] = 3
        self.run_launcher(change=host_failed, failing='host_launcher_ran')
        def join_failed(g):
            g['join_report']['start'] = False
        self.run_launcher(change=join_failed, failing='join_launcher_ran')

    def test_the_ending_stops_the_server_and_restores_the_launchers(self):
        try:
            FakePair.stopped = False
            self.run_launcher(failing='launcher_server_stopped')
            FakePair.stopped, FakePair.restored = True, False
            self.run_launcher(failing='launcher_state_restored')
        finally:
            FakePair.stopped = FakePair.restored = True

    def test_launcher_mode_runs_the_default_scenario_only(self):
        report, code = run_smoke('titleflow', titleflow_world(), env=dict(LAUNCHER_ENV, TITLEFLOW_NEWGAME_TOGETHER='1'))
        self.assertEqual(code, 1)


if __name__ == '__main__':
    unittest.main()
