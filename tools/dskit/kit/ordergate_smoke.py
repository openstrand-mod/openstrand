#!/usr/bin/env python3
"""B8 acceptance: two copies, one shared story order, the order gate and the wide lock (docs/reference/features/order-gate.md).

Usage:
  ordergate_smoke.py TAG [--dry|--plan]                                (`dskit smoke ordergate TAG`: Order 14 holder/lease)
  ORDERGATE_APPLY=off ordergate_smoke.py TAG [--dry|--plan]            (Order 14 apply-off control)
  ORDERGATE_MODE=wide ordergate_smoke.py TAG [--dry|--plan]            (Order 16 followed-cutscene wide lock, apply on)
  ORDERGATE_MODE=wide ORDERGATE_APPLY=off ordergate_smoke.py TAG       (Order 16 followed-cutscene wide lock, apply-off control)

Two scenarios:

1. `ORDERGATE_MODE=lease` (default) reuses the established C1 checkpoint and order key: the story order under way in
   `story-20-order14-split` is native mission 120 (0x78), display order 14, at Port Knot City. No order is completed by
   this smoke: it reads the order table with the read-only `ordertimers_read.py`, and the only game-state request it
   sends is the game's own order start/fail request through the supported lab verb `puppet.cargo order` (the default
   run does not even need the start when the checkpoint already has the order under way). It never writes raw memory
   or a save field.
   - `ORDERGATE_APPLY=on`: titleflow Continue/Load gate refusal + release, holder claim (`ORDERGATE claimed order 120`)
     and follower (`... is held by ...`), server `orderclaim` readback, holder stop + 40 s lease expiration to the
     follower (or `ORDERGATE_RELEASE=giveup`), and a read-only wide-lock capture naming the missing trigger on C1.
   - `ORDERGATE_APPLY=off`: both copies enter the world directly, log `ORDERGATE on: ... (the detours are off:
     order_gate_apply)`, still say claims, and log zero refusals.

2a. `ORDERGATE_MODE=wide ORDERGATE_WATCH=fade|move|room` checks the cutscene watching choices (mod/cutwatch.h, mod/movefade.h)
   on the same recipe and checkpoint; `cutscene_watch` is `near` in all three:
   - fade: no cutscene. On the follower `cutwatch fade`, then `cutwatch fade hold N` (ORDERGATE_FADE_HOLD, default 12; the player view reads as
     down for N s). The `MOVEFADE state` lines must show black (1/2) and end at none (0), a `FadeInScreen` line must follow, and with the hold the
     fade in comes only after it; any `NOT faded in` fails.
   - move: the follower waits at ORDERGATE_MOVE_AT (x,y,z; default Capital Knot City's delivery base, 3.6 km from the trigger) instead of 27 m from it. A
     `CUTFOLLOW Sam is moved to the cutscene` line must come with a `MOVEFADE cover ... (a friend's cutscene)` line after it, the state back at 0
     and `the cutscene ... began here`. When no move happened the check is a skip naming the cause (scene loaded there: move farther;
     beyond the distance or in another area: check the point).
   - room: the follower enters its private room (`puppet.cargo privateroom 1`) before the leader walks into the trigger. `CUTWATCH move guard
     on` must be logged, with no pull, no cover and no cutscene begun in the follower. Leaving the room is not driven here (the lab's room exit
     crashed the game); the 10 s after leaving is checked game-free (cutwatch_test).
   ORDERGATE_WATCH_METRES sets `cutscene_watch_metres` (default: the mod's 120; 0, no limit, in the move check).
2. `ORDERGATE_MODE=wide` reuses the proven `order16` recipe (`story-recipes.json`, `storysteps.py`) and B3/B4 follower
   staging on `story-25-order15-done` (order 15 done, mission 130 not started, arrival cutscene `cs02_s03300` at Port KC
   distribution centre DP 107). Both copies run with `share_story_cases`, `case_ledger`, `group_orders`, `cutscene_state`,
   `cutscene_follow` and `order_gate` on, configured `order_gate_wide_s` (default 30 s), on a friends server with
   `story_save=on`, `cargo=on` and `cutscene_skip=players` (never `each`).
   - Preflight guard: before moving either porter, read-only `objectives.py --json`, `ordertimers_read.py` and
     `puppet.cargo ordergate status` verify the checkpoint preconditions (`ldfp_00120_start=1`, `ldfp_00120_success=1`,
     `ldfp_00130_demo_finished_Cs02s03300=0`, `ldfn_00130_demo_playing_Cs02s03300_trigger_once=0`). A mismatch stops
     without running the recipe and skips with the exact checkpoint state needed.
   - Staging & followed cutscene: `storysteps.expand(recipes['order16'], slot=leader, followers=(follower,), skip=...)`
     holds the follower at DP 107 arrival to stream in scenes, places the follower 27 m outside the trigger volume, and
     walks the leader into the trigger volume. The smoke asserts the follower's own trigger stayed 0
     (`follower_trigger_untouched`), `CUTFOLLOW` started the scene on the follower and ended it through its exact local
     completion fact (`ldfp_00130_demo_finished_Cs02s03300`, `def01188-4317-4648-aef4-4b0d10d6bc07`: a false before
     the local follow and a true in the same area/GUID), while the follower's UI still says Cutscene+BossBattle; the
     leader did not open a wide lock, and the follower logged `ORDERGATE wide lock opened for <N> s after followed
     cutscene ...` and closed it.
   - Native story-order call (`ORDERGATE_APPLY=on` vs `off`): with apply on, any native `0x1433B80A0`/`0x1433B82D0`
     call taking a different story order inside the window must log `ORDERGATE refused start|success of order M: the
     wide lock after a followed cutscene` with `wide_refused >= 1` and must not advance that order while locked.
     The same followed order's Available -> Progress transition is shared progress: for cs02_s03300 only, mission
     130/display 16 may start when its exact local completion is proved and the leader also has it in Progress.
     This is reported as `followed_order_allowed`, never as proof of native suppression. A different order advancing
     fails even when another call was refused or ORDERGATE_EXPECT_NATIVE_MISSION selects mission 130.
     With apply off, detours are absent (`installed=0`),
     zero refusal lines may appear, and native order-table transitions prove unblocked passage. If the checkpoint makes
     zero native story-order calls during the wide window, the smoke never fakes a call or uses `Bypass`: it records
     the full read-only diagnostics (`ordergate status`, before/during/after order tables, facts) and ends with
     `outcome: skipped` naming the exact checkpoint state needed.

Ending: the standard checked ending (stop by recorded identity, restore configs, fault records, real-save comparison,
both slots verified, ep1 restored).
"""
import json
import os
import re
import sys
import time
import traceback
from pathlib import Path

import cutwatch_place
import storysteps
from feature_smoke import entry

MISSION_DEFAULT = 120              # 0x78: display order 14 in the story-20-order14-split save (C1 Port Knot)
DISPLAY_DEFAULT = 14
BASELINE_DEFAULT = 'story-20-order14-split'
WORLD_DEFAULT = 'story-22-order14-friends-done'
WIDE_MISSION_DEFAULT = 130         # 0x82: display order 16 (cs02_s03300 Port KC arrival)
WIDE_DISPLAY_DEFAULT = 16
WIDE_BASELINE_DEFAULT = 'story-25-order15-done'
WIDE_RECIPE_DEFAULT = 'order16'
WIDE_CUTSCENE_RULES = ('players', 'all', 'majority', 'host')
WATCH_MODES = ('', 'fade', 'move', 'room')
# Where the follower waits for the `move` check: Capital Knot City's delivery base (data/story/places.txt `ckc`: area 100, the same area as the
# order16 trigger, the delivery point's own transform from the game, so its height is the game's), about 3.6 km from DP 107. Its scene cannot be
# loaded there, so the follow must move Sam (cutscene_watch_metres is 0 in this check: no distance limit). ORDERGATE_MOVE_AT replaces it.
MOVE_AT_DEFAULT = [1431.92, 701.45, 136.46]
PORT = 48088
CONTINUE = (15, 255)               # world/orderflags.h TitleSaveContinueType/TitleSaveContinueIndex

CUT_ON = re.compile(r'^CUTFOLLOW on: .*$', re.M)
CUT_START = re.compile(r'^CUTFOLLOW this game starts (?P<scene>\S+) (?P<how>by its play fact|as an idle network)$', re.M)
CUT_BEGAN = re.compile(r'^CUTFOLLOW the cutscene (?P<scene>\S+) began here$', re.M)
CUT_RESTORED = re.compile(r'^CUTFOLLOW the play fact of (?P<scene>\S+) put back$', re.M)
CUT_DONE = re.compile(r'^CUTFOLLOW the followed cutscene (?P<scene>.+?) is over here$', re.M)
# The one scene whose end has an exact local fact (row 60 cs02_s03300): a false before the local follow starts, then a
# true in the same area while this game's cutscene state still says Cutscene+BossBattle.
COMPLETION_SCENE = 'cs02_s03300'
COMPLETION_FACT = 'ldfp_00130_demo_finished_Cs02s03300'
COMPLETION_GUID = 'def01188-4317-4648-aef4-4b0d10d6bc07'
CUT_COMPLETION = re.compile(
    r'^CUTFOLLOW the scene (?P<scene>\S+) finished by its local fact (?P<fact>\S+) '
    r'\((?P<guid>[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12})\)$', re.M)
CLAIMED = re.compile(r'^ORDERGATE claimed order (?P<mission>\d+)$', re.M)
HELD = re.compile(r'^ORDERGATE order (?P<mission>\d+) is held by (?P<name>.+?): this game follows$', re.M)
RELEASED = re.compile(r'^ORDERGATE let go of order (?P<mission>\d+): it is no longer in progress here$', re.M)
ON = re.compile(r'^ORDERGATE on: (?P<what>.*)$', re.M)
REFUSED = re.compile(r'^ORDERGATE refused (?P<call>start|success) of order (?P<mission>\d+): (?P<why>.*)$', re.M)
WIDE_OPENED = re.compile(r'^ORDERGATE wide lock opened for (?P<seconds>\d+) s after followed cutscene (?P<scene>\S+)(?P<tail>.*)$', re.M)
WIDE_CLOSED = re.compile(r'^ORDERGATE wide lock closed \((?P<detail>[^)]*)\)$', re.M)
OG_STATUS = re.compile(r'^ORDERGATE status: (?P<fields>.*)$', re.M)
TITLE_GATE = 'TITLEFLOW Continue/Load gate detour installed'
TITLE_REFUSED = re.compile(r'^TITLEFLOW refused title load slot (?P<type>\d+) (?P<index>\d+): (?P<why>.*)$', re.M)
TITLE_RELEASE = re.compile(r'^TITLEFLOW synchronized load nonce \d+ slot (?P<type>\d+) (?P<index>\d+): asked the game to load$', re.M)
STATUS = re.compile(r'^TITLEFLOW status: (.*)$', re.M)
BASELINE_RE = re.compile(r'[A-Za-z0-9][A-Za-z0-9_.-]{0,63}')
NAME_RE = re.compile(r'[A-Za-z0-9][A-Za-z0-9_.-]{0,63}')

ORDER16_PRE_FACTS = (
    ('ldfp_00120_start', 1),
    ('ldfp_00120_success', 1),
    ('ldfp_00130_demo_finished_Cs02s03300', 0),
    ('ldfn_00130_demo_playing_Cs02s03300_trigger_once', 0),
)
ORDER16_DIAG_FACTS = (
    'ldfp_00120_start', 'ldfp_00120_success', 'ldfn_00130_is_near_107',
    'ldfn_00130_demo_playing_Cs02s03300_trigger_once', 'ldfn_00130_demo_playing_Cs02s03300',
    'ldfp_00130_demo_finished_Cs02s03300', 'ldfn_00130_spawned_catcher',
    'ldfp_00130_start', 'ldfp_00130_progress', 'ldfp_00130_success',
)
WIDE_CHECKPOINT_NEEDED = (
    'a two-copy checkpoint for the order16 recipe (story-25-order15-done: Episode 2 Port Knot, Order 15 done with '
    'ldfp_00120_start=1 and ldfp_00120_success=1, ldfp_00130_demo_finished_Cs02s03300=0, '
    'ldfn_00130_demo_playing_Cs02s03300_trigger_once=0, and mission 130 not started)'
)
WIDE_NATIVE_CALL_NEEDED = (
    'a checkpoint where a followable story cutscene ends directly into a native mission-graph order start '
    '(0x1433B80A0) or order success (0x1433B82D0) call for a category 0/1 story order in DSMissionSystem+0x108 during '
    'the configured order_gate_wide_s window; order16 (cs02_s03300 on story-25-order15-done) ends through its exact '
    'local completion fact (ldfp_00130_demo_finished_Cs02s03300, def01188-4317-4648-aef4-4b0d10d6bc07) even though '
    'the follower cutscene state stays Cutscene+BossBattle and the catcher spawns (ldfn_00130_spawned_catcher=1); if '
    'no native order start/success fires, the smoke records the exact diagnostics'
)

# Clock/sleep hooks for storysteps.Runner (overridden only in game-free fake tests).
_story_clock = time.monotonic
_story_sleep = time.sleep


def settings(env=os.environ):
    """The scenario's inputs and waits from the environment; invalid values are refused before any live action."""
    scenario = str(env.get('ORDERGATE_MODE', 'lease')).strip().lower()
    if scenario not in ('lease', 'wide'):
        raise ValueError('ORDERGATE_MODE must be lease or wide')
    apply = str(env.get('ORDERGATE_APPLY', 'on')).strip().lower()
    if apply not in ('on', 'off'):
        raise ValueError('ORDERGATE_APPLY must be on or off')
    release = str(env.get('ORDERGATE_RELEASE', 'expiry')).strip().lower()
    if release not in ('expiry', 'giveup'):
        raise ValueError('ORDERGATE_RELEASE must be expiry or giveup')
    recipe = str(env.get('ORDERGATE_RECIPE', WIDE_RECIPE_DEFAULT)).strip()
    if scenario == 'wide':
        recipes = storysteps.load_recipes()
        if recipe not in recipes:
            raise ValueError(f'ORDERGATE_RECIPE must be one of {", ".join(sorted(recipes))}')
    watch = str(env.get('ORDERGATE_WATCH', '')).strip().lower()
    if watch not in WATCH_MODES:
        raise ValueError('ORDERGATE_WATCH must be empty, fade, move or room')
    if watch and scenario != 'wide':
        raise ValueError('ORDERGATE_WATCH needs ORDERGATE_MODE=wide (it reuses the order16 recipe)')
    try:
        raw_metres = str(env.get('ORDERGATE_WATCH_METRES', '')).strip()   # '': the mod's own default (120), except in the move check (0: no limit)
        watch_metres = int(raw_metres) if raw_metres else (0 if watch == 'move' else None)
        fade_hold = int(env.get('ORDERGATE_FADE_HOLD', '12'))          # seconds the player view reads as down in the fade check (0: none)
        move_at = parse_point(env.get('ORDERGATE_MOVE_AT', ''))
    except (TypeError, ValueError):
        raise ValueError('ORDERGATE_WATCH_METRES and ORDERGATE_FADE_HOLD must be numbers, ORDERGATE_MOVE_AT "x,y,z"')
    if watch_metres is not None and not 0 <= watch_metres <= 100000:
        raise ValueError('ORDERGATE_WATCH_METRES must be 0..100000')
    if not 0 <= fade_hold <= 30:
        raise ValueError('ORDERGATE_FADE_HOLD must be 0..30')
    cutscene_rule = str(env.get('ORDERGATE_CUTSCENE_RULE', 'players')).strip().lower()
    if cutscene_rule not in WIDE_CUTSCENE_RULES:
        raise ValueError(f'ORDERGATE_CUTSCENE_RULE must be one of {", ".join(WIDE_CUTSCENE_RULES)} (never each)')
    default_baseline = WIDE_BASELINE_DEFAULT if scenario == 'wide' else BASELINE_DEFAULT
    default_world = '' if scenario == 'wide' else WORLD_DEFAULT
    default_per_slot = '0' if scenario == 'wide' else '1'
    default_mission = WIDE_MISSION_DEFAULT if scenario == 'wide' else MISSION_DEFAULT
    default_display = WIDE_DISPLAY_DEFAULT if scenario == 'wide' else DISPLAY_DEFAULT
    baseline = str(env.get('ORDERGATE_BASELINE', default_baseline)).strip()
    world = str(env.get('ORDERGATE_WORLD', default_world)).strip()
    if not BASELINE_RE.fullmatch(baseline):
        raise ValueError('ORDERGATE_BASELINE must be a test save name')
    if world and not NAME_RE.fullmatch(world):
        raise ValueError('ORDERGATE_WORLD must be a test save name')
    if scenario == 'lease' and not world:
        raise ValueError('ORDERGATE_WORLD must be a test save name in lease mode')
    try:
        mission = int(env.get('ORDERGATE_MISSION', default_mission))
        display = int(env.get('ORDERGATE_DISPLAY', default_display))
        wide_s = int(env.get('ORDERGATE_WIDE_S', '30'))
        start_settle = int(env.get('ORDERGATE_WIDE_START_SETTLE', '40'))
        per_slot = str(env.get('ORDERGATE_PER_SLOT', default_per_slot)).strip()
        wide_skip = str(env.get('ORDERGATE_WIDE_SKIP', '1')).strip()
        leader_slot = int(env.get('ORDERGATE_LEADER_SLOT', '0'))
        expect_raw = str(env.get('ORDERGATE_EXPECT_NATIVE_MISSION', '')).strip()
        expect_mission = int(expect_raw) if expect_raw else None
        title_wait = float(env.get('ORDERGATE_TITLE_WAIT_S', '300'))
        world_wait = float(env.get('ORDERGATE_WORLD_WAIT_S', '300'))
        claim_wait = float(env.get('ORDERGATE_CLAIM_WAIT_S', '60'))
        expiry_wait = float(env.get('ORDERGATE_EXPIRY_WAIT_S', '90'))
        wide_observe_raw = env.get('ORDERGATE_WIDE_OBSERVE_S')
        wide_observe = float(wide_observe_raw) if wide_observe_raw not in (None, '') else float(wide_s + 15)
    except (TypeError, ValueError):
        raise ValueError('ORDERGATE_MISSION/DISPLAY/WIDE_S/LEADER_SLOT and the waits must be numbers')
    if not 1 <= mission < (1 << 20):
        raise ValueError('ORDERGATE_MISSION must be 1..1048575 (native mission id)')
    if expect_mission is not None and not 1 <= expect_mission < (1 << 20):
        raise ValueError('ORDERGATE_EXPECT_NATIVE_MISSION must be 1..1048575')
    if not 1 <= display <= 9999:
        raise ValueError('ORDERGATE_DISPLAY must be 1..9999')
    wide_min = 5 if scenario == 'wide' else 0
    if not wide_min <= wide_s <= 300:
        raise ValueError(f'ORDERGATE_WIDE_S must be {wide_min}..300')
    if not 5 <= start_settle <= 60:
        raise ValueError('ORDERGATE_WIDE_START_SETTLE must be 5..60')
    if per_slot not in ('0', '1'):
        raise ValueError('ORDERGATE_PER_SLOT must be 0 or 1')
    if wide_skip not in ('0', '1'):
        raise ValueError('ORDERGATE_WIDE_SKIP must be 0 or 1')
    if leader_slot not in (0, 1):
        raise ValueError('ORDERGATE_LEADER_SLOT must be 0 or 1')
    for name, value, low, high in (('TITLE_WAIT_S', title_wait, 30, 900), ('WORLD_WAIT_S', world_wait, 30, 900),
                                   ('CLAIM_WAIT_S', claim_wait, 10, 300), ('EXPIRY_WAIT_S', expiry_wait, 45, 300),
                                   ('WIDE_OBSERVE_S', wide_observe, 5, 360)):
        if not low <= value <= high:
            raise ValueError(f'ORDERGATE_{name} must be {low}..{high}')
    return dict(scenario=scenario, apply=apply, release=release, recipe=recipe, cutscene_rule=cutscene_rule,
                watch=watch, watch_metres=watch_metres, fade_hold=fade_hold, move_at=move_at or MOVE_AT_DEFAULT,
                baseline=baseline, world=world, per_slot=per_slot == '1', mission=mission,
                mission_hex=format(mission, 'X'), display=display, wide_s=wide_s, wide_skip=wide_skip == '1',
                leader_slot=leader_slot, follower_slot=1 - leader_slot, expect_mission=expect_mission,
                title_wait_s=title_wait, world_wait_s=world_wait, claim_wait_s=claim_wait,
                expiry_wait_s=expiry_wait, wide_observe_s=wide_observe, wide_start_settle=start_settle)


def baseline_args(s):
    return [s['baseline'], '--per-slot'] if s['per_slot'] else [s['baseline']]


def missing_seeds(state, s):
    base = Path(state) / 'save-baselines'
    needed = [base / s['baseline'], base / (s['baseline'] + '-s1') if s['per_slot'] else None,
              base / s['world'] / 'server-world.json' if s['world'] else None]
    return [str(path) for path in needed if path is not None and not path.exists()]


def parse_point(text):
    """'x,y,z' as three floats; '' is None."""
    text = str(text or '').strip()
    if not text:
        return None
    parts = [float(p) for p in text.split(',')]
    if len(parts) != 3:
        raise ValueError('three numbers')
    return parts


def watch_steps(steps, watch, leader, follower, move_at):
    """The order16 steps for a watching check. move: the follower stays at `move_at` (held there, never placed 27 m from the trigger), so
    its scene is not loaded and the follow has to move it; room: the follower is not in the recipe (it sits in its private room), and
    the steps that wait for everyone wait for the leader alone."""
    out = []
    for step in steps:
        step = dict(step)
        slots = list(step.get('slots') or [])
        if watch == 'move' and slots == [follower]:
            if step['type'] == 'place':
                continue
            if step['type'] == 'hold':
                step['at'] = list(move_at) + [0]
        if watch == 'room' and follower in slots:
            slots = [x for x in slots if x != follower]
            if not slots:
                continue
            step['slots'] = slots
        out.append(step)
    return out


def wide_recipe_steps(s):
    recipe = storysteps.load_recipes()[s['recipe']]
    steps = storysteps.expand(recipe, slot=s['leader_slot'], followers=(s['follower_slot'],), skip=s['wide_skip'])
    if s.get('watch') in ('move', 'room'):
        steps = watch_steps(steps, s['watch'], s['leader_slot'], s['follower_slot'], s['move_at'])
    for step in steps:
        if step['type'] == 'walk_in_trigger' and step.get('load_fact'):
            step['settle_seconds'] = s['wide_start_settle']
            step['load_timeout'] = max(step.get('load_timeout', 90), s['wide_start_settle'] + 60)
    return steps


def plan_extra():
    s = settings()
    seeds = [s['baseline']] + ([s['baseline'] + '-s1'] if s['per_slot'] else [])
    if s['world']:
        seeds.append(s['world'] + '/server-world.json')
    if s['scenario'] == 'wide':
        expanded = wide_recipe_steps(s)
        return dict(copies=2, writes_game=True, live_verified=False,
                    scenario='wide', mode=s['apply'], recipe=s['recipe'], cutscene_rule=s['cutscene_rule'],
                    baseline=' '.join(baseline_args(s)), seed_baselines=seeds,
                    leader_slot=s['leader_slot'], follower_slot=s['follower_slot'],
                    wide_s=s['wide_s'], wide_skip=s['wide_skip'], wide_observe_s=s['wide_observe_s'],
                    watch=s['watch'] or None, watch_metres=s['watch_metres'], fade_hold=s['fade_hold'] if s['watch'] == 'fade' else None,
                    move_at=s['move_at'] if s['watch'] == 'move' else None,
                    server=dict(port=PORT, policy=f'story_save=on cargo=on cutscene_skip={s["cutscene_rule"]}'),
                    order=dict(display=s['display'], mission=s['mission'], mission_hex=s['mission_hex'],
                               source='Order 16 arrival cutscene (cs02_s03300) on story-25-order15-done: order 15 done, mission 130 not started'),
                    recipe_steps=expanded,
                    checkpoint_needed=WIDE_CHECKPOINT_NEEDED,
                    native_call_needed=WIDE_NATIVE_CALL_NEEDED,
                    steps=[
                        'both copies: savebase ' + ' '.join(baseline_args(s)) +
                        '; one loopback openstrand-server with friends rules (story_save=on, cargo=on, cutscene_skip=' + s['cutscene_rule'] + ')',
                        'both: order_gate on with order_gate_apply ' + ('on' if s['apply'] == 'on' else 'off') +
                        f', story_lead one, order_gate_wide_s={s["wide_s"]}, share_story_cases, case_ledger, group_orders, cutscene_state, cutscene_follow',
                        'preflight guard (read-only): ORDERGATE on, CUTFOLLOW on, ordergate status, ordertimers_read.py, and objectives.py --json order16 facts on both copies',
                        f'reuse story-recipes.json {s["recipe"]}: hold follower s{s["follower_slot"]} at DP 107 arrival, place 27 m outside trigger volume (B3/B4 staging), walk leader s{s["leader_slot"]} into cs02_s03300 trigger',
                        'verify follower trigger_once stayed 0, CUTFOLLOW started cs02_s03300 and ended it by its exact completion fact (false baseline before the local follow, true in the same area) while its UI still says Cutscene+BossBattle, leader did not open a wide lock, and follower logged ORDERGATE wide lock opened for ' + str(s['wide_s']) + ' s',
                        ('apply on: verify native refusal and unchanged order, or the exact same followed Order 16 start with matching leader progress (not suppression proof); fail if a different story order slips past; skip if neither is observed'
                         if s['apply'] == 'on' else
                         'apply off control: verify detours absent (installed=0), zero ORDERGATE refusals, and native order-table passage (or skip with exact diagnostics if zero native calls fire)'),
                        'ending: stop, configs restored, fault records, real saves compared, both slots verified, ep1 restored'],
                    findings=['preflight facts and order table before staging (checkpoint guard)',
                              'B3/B4 follower staging (follower trigger_once=0, CUTFOLLOW start/began/restored/ended)',
                              'wide lock lifecycle (ORDERGATE wide lock opened/closed, ordergate status before/active/after)',
                              'exact completion fact (false baseline, GUID and true read, follower still Cutscene+BossBattle)',
                              'native story-order call verdict (apply-on refusal vs apply-off unblocked passage, or exact missing-call diagnostics)'])
    return dict(copies=2, writes_game=True, live_verified=False,
                scenario='lease',
                baseline=' '.join(baseline_args(s)),
                seed_baselines=seeds,
                server=dict(port=PORT, policy='cargo=on'),
                order=dict(display=s['display'], mission=s['mission'], mission_hex=s['mission_hex'],
                           source='C1 Port Knot: story-20-order14-split, native mission 120 (0x78), display 14'),
                mode=s['apply'], release=s['release'], wide_s=s['wide_s'],
                steps=[
                    'both copies: savebase ' + ' '.join(baseline_args(s)) +
                    '; one loopback openstrand-server seeded with ' + s['world'] + '/server-world.json',
                    'both: order_gate on with order_gate_apply ' + ('on' if s['apply'] == 'on' else 'off') +
                    ', share_story_cases, case_ledger, group_orders, cutscene_follow',
                    ('both: launch to the title; title_flow_apply installs the Continue/Load gate in both' if s['apply'] == 'on'
                     else 'both: launch and load the save (no title gate in the apply-off run)'),
                    ('host titleflow gate; guest pad.script Continue refused; host titleflow allow continue; both enter the world'
                     if s['apply'] == 'on' else 'both: wait for AUTO in game and the world'),
                    'read the order table (ordertimers_read.py, read-only) and the ORDERGATE on line in both copies',
                    'wait for one copy to say ORDERGATE claimed order ' + str(s['mission']) +
                    ' and the other to say ORDERGATE order ' + str(s['mission']) + ' is held by NAME: this game follows',
                    ('expiration: stop the holder by its recorded identity only; wait for the follower to claim after the 40 s lease'
                     if s['release'] == 'expiry' else
                     "release: the holder gives the order up through the game's own fail request; wait for the follower to claim"),
                    ('apply off: the log must say the detours are off; claims are still said; no ORDERGATE refusal is possible'
                     if s['apply'] == 'off' else 'capture the wide lock read-only: a followed cutscene and a native order call are the missing proof'),
                    'ending: stop, configs restored, fault records, real saves compared, both slots verified, ep1 restored'],
                findings=['claims (holder copy, follower copy, the exact ORDERGATE lines)',
                          'expiration (the stopped holder, the follower\'s new claim and its delay)',
                          'server claim event in the follower\'s GET /coop/events when it answers',
                          'apply-off state (the exact detour-off line and any refusal lines)',
                          'wide-lock read-only capture (the configured window, any CUTFOLLOW end and ORDERGATE wide refusal, else the exact missing proof)'])


def gate_state(text):
    """The newest ORDERGATE on line: on, whether the detours are installed (None when unavailable)."""
    rows = ON.findall(text or '')
    if not rows:
        return None
    what = rows[-1]
    return dict(what=what, apply='detours installed' in what, off='detours are off' in what)


def parse_kv(text):
    """Parse space-separated `key=int` pairs into a dict of ints (ignoring malformed tokens)."""
    out = {}
    for token in (text or '').split():
        if '=' not in token:
            continue
        k, v = token.split('=', 1)
        try:
            out[k] = int(v)
        except ValueError:
            out[k] = v
    return out


def parse_ordergate_status(text):
    """The newest `ORDERGATE status: ...` line parsed into a dict of ints, or None when absent."""
    matches = list(OG_STATUS.finditer(text or ''))
    if not matches:
        return None
    return parse_kv(matches[-1].group('fields'))


def claim_state(text, mission):
    """What one game's log says about MISSION: claimed, the holder it follows, and the release line."""
    return dict(claimed=any(int(m.group('mission')) == mission for m in CLAIMED.finditer(text or '')),
                held=next((m.group('name') for m in HELD.finditer(text or '') if int(m.group('mission')) == mission), None),
                released=any(int(m.group('mission')) == mission for m in RELEASED.finditer(text or '')))


def judge_claims(texts, mission):
    """The holder and follower slots of MISSION, or None while the claim is not observable in two copies.

    The holder is the copy that logged `claimed` without being the one that logged `is held by`; the follower is the
    copy that logged the held-by line. The two must differ. A copy that both claims and follows is a broken log, not a
    verdict (the Holder drops a claim when it learns of another holder)."""
    states = {slot: claim_state(text, mission) for slot, text in texts.items()}
    followers = [slot for slot, row in states.items() if row['held']]
    claimants = [slot for slot, row in states.items() if row['claimed']]
    if len(followers) != 1 or len(claimants) != 1 or followers[0] == claimants[0]:
        return None
    follower, holder = followers[0], claimants[0]
    return dict(holder=holder, follower=follower, holder_name=states[follower]['held'],
                states={str(slot): row for slot, row in states.items()})


def refusals(text, mission=None):
    """Every ORDERGATE refusal line, filtered to MISSION when given."""
    out = []
    for m in REFUSED.finditer(text or ''):
        if mission is None or int(m.group('mission')) == mission:
            out.append(dict(call=m.group('call'), mission=int(m.group('mission')), why=m.group('why'), line=m.group(0)))
    return out


def stale_cutstate_in_log(text):
    """A UI state line after cs02_s03300 began here still says Cutscene+BossBattle (the stale state the fact must end)."""
    began = CUT_BEGAN.search(text or '')
    if not began:
        return False
    return any('Cutscene' in line and 'BossBattle' in line
               for line in re.findall(r'^UI state: .*$', text[began.end():], re.M))


def wide_events(text):
    """All CUTFOLLOW and ORDERGATE wide-lock lines from one copy's mod log."""
    text = text or ''
    opened = [dict(seconds=int(m.group('seconds')), scene=m.group('scene'),
                   detours_off='detours off' in m.group('tail'), line=m.group(0))
              for m in WIDE_OPENED.finditer(text)]
    closed = [dict(detail=parse_kv(m.group('detail')), line=m.group(0)) for m in WIDE_CLOSED.finditer(text)]
    all_ref = refusals(text)
    return dict(
        started=[dict(scene=m.group('scene'), how=m.group('how'), line=m.group(0)) for m in CUT_START.finditer(text)],
        began=[dict(scene=m.group('scene'), line=m.group(0)) for m in CUT_BEGAN.finditer(text)],
        restored=[dict(scene=m.group('scene'), line=m.group(0)) for m in CUT_RESTORED.finditer(text)],
        ended=[dict(scene=m.group('scene'), line=m.group(0)) for m in CUT_DONE.finditer(text)],
        finished_by_fact=[dict(scene=m.group('scene'), fact=m.group('fact'), guid=m.group('guid'), line=m.group(0))
                          for m in CUT_COMPLETION.finditer(text)],
        opened=opened,
        closed=closed,
        wide_refusals=[r for r in all_ref if 'wide lock' in r['why']],
        all_refusals=all_ref,
    )


def wide_capture(texts, wide_s):
    """Read-only verdict of the wide lock over the run's logs (never a claim that it ran).

    The lock opens when a followed cutscene ends (`CUTFOLLOW the followed cutscene ... is over here`), and a refusal
    names `the wide lock after a followed cutscene`. Without both lines the exact missing proof is returned."""
    ends = [m.group(0) for text in texts.values() for m in CUT_DONE.finditer(text or '')]
    wide = [row for text in texts.values() for row in refusals(text) if 'wide lock' in row['why']]
    if wide:
        return dict(status='observed', cutscene_ends=ends, refusals=wide)
    if ends:
        return dict(status='missing_native_call', cutscene_ends=ends, refusals=[],
                    missing='a native story-order start or success call in the follower\'s game inside the '
                            f'{wide_s} s wide window; the C1 deliver chain is the mod\'s own call (Bypass)')
    return dict(status='missing_trigger', cutscene_ends=[], refusals=[],
                missing=('a followed cutscene end and a native story-order start/success call. This checkpoint '
                         '(story-20-order14-split) has no followed-cutscene trigger; run ORDERGATE_MODE=wide on '
                         'story-25-order15-done (order16 recipe: order 15 done, mission 130 not started) to test the '
                         'followed-cutscene wide lock'))


def order_row(data, mission):
    """The order row of MISSION in an ordertimers_read.py document (None when absent or unreadable)."""
    orders = (data or {}).get('orders') or {}
    return (orders.get('entries') or {}).get(format(mission, 'X'))


def story_orders(data):
    """All category 0/1 (main/sub) story orders from an ordertimers_read.py document, keyed by native mission int."""
    entries = ((data or {}).get('orders') or {}).get('entries') or {}
    out = {}
    for row in entries.values():
        if isinstance(row, dict) and row.get('category') in (0, 1) and row.get('id') is not None:
            out[int(row['id'])] = dict(row)
    return out


def story_order_diffs(before, after, mission=None):
    """Category 0/1 story-order transitions between two ordertimers_read.py snapshots."""
    bmap, amap = story_orders(before), story_orders(after)
    diffs = []
    for mid in sorted(set(bmap) | set(amap)):
        if mission is not None and mid != mission:
            continue
        b, a = bmap.get(mid), amap.get(mid)
        if b is None and a is None:
            continue
        bstate, astate = (b or {}).get('state'), (a or {}).get('state')
        bresult, aresult = (b or {}).get('result'), (a or {}).get('result')
        bflags, aflags = (b or {}).get('flags'), (a or {}).get('flags')
        if (bstate, bresult, bflags) == (astate, aresult, aflags):
            continue
        diffs.append(dict(
            mission=mid,
            display=(a or b).get('display'),
            category=(a or b).get('category'),
            before=dict(state=bstate, state_name=(b or {}).get('state_name'), result=bresult, flags=bflags) if b else None,
            after=dict(state=astate, state_name=(a or {}).get('state_name'), result=aresult, flags=aflags) if a else None,
            started=bool(bstate != 4 and astate == 4),
            succeeded=bool((bstate != 16 and astate == 16) or (bresult != 4 and aresult == 4)),
        ))
    return diffs


# ---- the watching checks (mod/cutwatch.h, mod/movefade.h): what the follower's log says
FADE_STATE = re.compile(r'^MOVEFADE state (-?\d+) \(([^)]*)\)$', re.M)
FADE_COVER = re.compile(r'^MOVEFADE cover #(?P<n>\d+) \((?P<why>[^)]*)\): the screen cut to black(?P<tail>.*)$', re.M)
FADE_IN = re.compile(r'^MOVEFADE cover #(?P<n>\d+) \((?P<why>[^)]*)\): FadeInScreen (?P<s>[\d.]+) s after the move$', re.M)
FADE_WAIT = re.compile(r'^MOVEFADE cover #\d+ \([^)]*\): still black: the player view is down; the fade in waits for it$', re.M)
FADE_BAD = re.compile(r'^MOVEFADE (?:cover #\d+ \([^)]*\): (?:NOT faded in|not faded in by us)|unavailable|no fade|cover given up).*$', re.M)
FADE_REFUSED = re.compile(r'^MOVEFADE (?:no fade here|the UI|the player view|the game\'s own fade|FadeOutScreen).*$', re.M)
FADE_SETTLED = re.compile(r'^MOVEFADE cover #\d+ \([^)]*\): (?:the screen is back \(state none\)|the fade ended in state \d+: the game took it over)', re.M)
FADE_UNSETTLED = re.compile(r'^MOVEFADE cover #\d+ \([^)]*\): NOT settled', re.M)
FADE_AGAIN = re.compile(r'^MOVEFADE cover #\d+ \([^)]*\): still fading in', re.M)
PULL = re.compile(r'^CUTFOLLOW Sam is moved to the cutscene (?P<scene>\S+) so its scene streams in$', re.M)
GUARD_ON = re.compile(r'^CUTWATCH move guard on: (?P<why>.*?); no automatic move$', re.M)
GUARD_OFF = re.compile(r'^CUTWATCH move guard off$', re.M)
HELD_GUARD = re.compile(r'^CUTFOLLOW held: (?P<scene>\S+): no move: a private room\'s guard holds$', re.M)
TOLD = re.compile(r'^CUTFOLLOW told: (?P<line>.*)$', re.M)
FADE_WORDS = {0: 'none', 1: 'fading out', 2: 'black', 3: 'fading in'}


def fade_cycle(text, hold=0, why='a test'):
    """The fade check of `cutwatch fade [hold S]`: judges the MOVEFADE lines in `text` (the follower's log from just before the verb).
    ok: the screen was cut to black (a cover line), the state read black (2) or fading out (1) at some point, the fade in was called (the
    FadeInScreen line) and the last state read is none (0): never left black. With a hold of 12 s or more the 'still black ... waits'
    line must be there too, and the fade in must come only after the hold. Any 'NOT faded in', unavailable or refusal is bad."""
    states = [int(m.group(1)) for m in FADE_STATE.finditer(text)]
    covers = [m for m in FADE_COVER.finditer(text) if m.group('why').startswith(why)]
    ins = [m for m in FADE_IN.finditer(text) if m.group('why').startswith(why)]
    bad = [m.group(0) for m in list(FADE_BAD.finditer(text)) + list(FADE_REFUSED.finditer(text))]
    out = dict(states=states, covers=len(covers), fade_in_s=[float(m.group('s')) for m in ins], bad=bad[:4])
    out['cut_to_black'] = bool(covers) and not any('no fade came up' in c.group('tail') for c in covers)
    out['reached_black'] = any(x in (1, 2) for x in states)
    out['returned'] = bool(states) and states[-1] == 0 and bool(ins)
    out['never_stuck'] = out['returned'] and not bad
    out['wait_said'] = bool(FADE_WAIT.search(text))
    out['wait_ok'] = (not hold or hold < 11) or (out['wait_said'] and bool(ins) and min(out['fade_in_s']) >= hold - 2)
    out['ok'] = all(out[k] for k in ('cut_to_black', 'reached_black', 'returned', 'never_stuck', 'wait_ok'))
    return out


def move_run(text):
    """The moved follow in the follower's log: the CUTFOLLOW pull, the MOVEFADE cover around it, the fade back to none and the
    cutscene beginning here. status: moved (a pull and a cover), no_pull_started (the scene was loaded where the follower stood, so
    its own play fact started it: needs a farther ORDERGATE_MOVE_AT), no_pull (nothing started it), told (beyond the distance)."""
    pulls = [m for m in PULL.finditer(text)]
    covers = [m for m in FADE_COVER.finditer(text) if m.group('why').startswith("a friend's cutscene")]
    ins = [m for m in FADE_IN.finditer(text) if m.group('why').startswith("a friend's cutscene")]
    states = [int(m.group(1)) for m in FADE_STATE.finditer(text)]
    started = bool(CUT_START.search(text))
    out = dict(pulls=len(pulls), covers=len(covers), fade_in=bool(ins), states=states[-6:], started=started, began=bool(CUT_BEGAN.search(text)),
               told=bool(TOLD.search(text)), bad=[m.group(0) for m in FADE_BAD.finditer(text)][:4])
    if pulls:
        out['covered_after_pull'] = bool(covers) and covers[0].start() > pulls[0].start()
        # Back to none (the state line or the cover's own 'screen is back' line), or the game took the fade over; or still 'fading in' when the
        # cutscene began (its own screen is up: the fade in was taken and the follow went on). A fade that stays dim is the cover's own 'NOT settled'.
        out['settled_line'] = bool(FADE_SETTLED.search(text))
        out['asked_again'] = bool(FADE_AGAIN.search(text))
        out['returned'] = bool(ins) and not FADE_UNSETTLED.search(text) and (
            out['settled_line'] or (bool(states) and states[-1] == 0) or (bool(states) and states[-1] == 3 and out['began']))
        out['status'] = 'moved'
        out['ok'] = out['covered_after_pull'] and out['returned'] and not out['bad'] and out['began']
    else:
        out['status'] = 'told' if out['told'] else 'no_pull_started' if started else 'no_pull'
        out['ok'] = False
    return out


def room_run(text):
    """The room guard in the follower's log: the guard went on, nobody moved Sam (no pull, no cover for a friend's cutscene), and the
    cutscene did not start here (the follower was in its private room the whole time)."""
    on = GUARD_ON.search(text)
    pulls = len(PULL.findall(text))
    covers = [m for m in FADE_COVER.finditer(text) if m.group('why').startswith("a friend's cutscene")]
    out = dict(guard_on=bool(on), guard_why=on.group('why') if on else None, guard_off=bool(GUARD_OFF.search(text)), pulls=pulls, covers=len(covers),
               held_by_guard=bool(HELD_GUARD.search(text)), started=bool(CUT_START.search(text)), began=bool(CUT_BEGAN.search(text)))
    out['ok'] = out['guard_on'] and not pulls and not covers and not out['began']
    return out


def check_order16_preconditions(facts_by_slot, leader, follower):
    """Guard for ORDERGATE_MODE=wide (order16): verify exact read-only preconditions on both copies before staging."""
    mismatches = []
    for role, slot in (('leader', leader), ('follower', follower)):
        doc = facts_by_slot.get(slot) or {}
        if not doc.get('ok'):
            mismatches.append(f'{role} s{slot}: objectives.py --json unreadable ({doc.get("why", "no factdb")})')
            continue
        facts = doc.get('facts') or {}
        for name, want in ORDER16_PRE_FACTS:
            got = (facts.get(name) or {}).get('value')
            if got != want:
                mismatches.append(f'{role} s{slot}: {name}={got} (want {want})')
    return dict(ok=not mismatches, mismatches=mismatches, needed=WIDE_CHECKPOINT_NEEDED)


def judge_wide_run(apply, wide_s, leader_text, follower_text, status_before, status_active, status_after,
                   orders_before, orders_during, orders_after, follower_trigger_after, expect_mission=None,
                   leader_orders_after=None):
    """Pure verdict for ORDERGATE_MODE=wide (both apply=on and apply=off control)."""
    lev = wide_events(leader_text)
    fev = wide_events(follower_text)
    want_installed = 1 if apply == 'on' else 0
    matched_open = [o for o in fev['opened']
                    if o['seconds'] == wide_s and o['detours_off'] == (apply == 'off')]
    status_open_ok = (status_active is None or (
        status_active.get('on') == 1 and
        status_active.get('sharing') == 1 and
        status_active.get('installed') == want_installed and
        status_active.get('wide_s') == wide_s and
        status_active.get('opened', 0) >= 1
    ))
    wide_lock_opened = bool(matched_open and status_open_ok)
    wide_lock_closed = bool(fev['closed'] or (status_after is not None and status_after.get('opened', 0) >= 1 and status_after.get('wide_on') == 0))
    follower_trigger_untouched = (follower_trigger_after == 0)
    followed_cutscene_started = bool(fev['started'] and fev['began'])
    followed_cutscene_ended = bool(fev['ended'])
    completion_fact_finished = any(
        row['scene'] == COMPLETION_SCENE and row['fact'] == COMPLETION_FACT and row['guid'].lower() == COMPLETION_GUID
        for row in fev['finished_by_fact'])
    no_leader_wide_lock = not lev['ended'] and not lev['opened']

    # An expected mission selects refusal evidence, never hides an advance of a different order.
    during_diffs = story_order_diffs(orders_before, orders_during) if orders_during else []
    after_diffs = story_order_diffs(orders_before, orders_after) if orders_after else []
    before_story = story_orders(orders_before)
    during_story = story_orders(orders_during) if orders_during else {}

    if apply == 'on':
        # The followed Order 16 starting here is shared progress. Snapshots straddle the scene AND the window;
        # they cannot date the request to the lock. Require the exact local follow, start transition and leader's
        # matching progress.
        scene_proven = (follower_trigger_untouched and completion_fact_finished and no_leader_wide_lock and
                        wide_lock_opened and wide_lock_closed and
                        all(any(row['scene'] == COMPLETION_SCENE for row in fev[key])
                            for key in ('started', 'began', 'ended')) and
                        any(row['scene'] == COMPLETION_SCENE for row in matched_open))
        leader_order = story_orders(leader_orders_after).get(WIDE_MISSION_DEFAULT) or {}

        def followed_start(diff):
            return (scene_proven and diff['mission'] == WIDE_MISSION_DEFAULT and
                    diff['category'] == 0 and diff['display'] == WIDE_DISPLAY_DEFAULT and
                    (diff['before'] or {}).get('state') == 1 and
                    (diff['before'] or {}).get('result') == 1 and
                    (diff['after'] or {}).get('state') == 4 and
                    (diff['after'] or {}).get('result') == 2 and not diff['succeeded'] and
                    leader_order.get('state') == 4 and leader_order.get('category') == 0 and
                    leader_order.get('display') == WIDE_DISPLAY_DEFAULT)

        advances = [d for d in during_diffs if d['started'] or d['succeeded']]
        allowed = [d for d in advances if followed_start(d)]
        slipped = [d for d in advances if not followed_start(d)]
        wide_refs = [r for r in fev['wide_refusals'] if expect_mission is None or r['mission'] == expect_mission]
        story_allowed_delta = ((status_after or {}).get('story_allowed', 0) -
                               (status_before or {}).get('story_allowed', 0))
        late_advance = not wide_refs and story_allowed_delta > 0 and any(
            (d['started'] or d['succeeded']) and not followed_start(d) for d in after_diffs)
        if slipped or late_advance:
            native = dict(status='slipped_past_lock', suppressed_ok=False, refusals=wide_refs,
                          slipped=slipped, allowed_followed_starts=allowed, story_allowed_delta=story_allowed_delta,
                          during_diffs=during_diffs, after_diffs=after_diffs,
                          why='a story order advanced without proof it is the same followed order; a separate refusal does not excuse it')
        elif wide_refs:
            status_refused_ok = (status_after is None or status_after.get('wide_refused', 0) >= len(wide_refs))
            suppressed_held = True
            held_details = []
            for r in wide_refs:
                mid = r['mission']
                brow, drow = before_story.get(mid), during_story.get(mid)
                if drow is not None:
                    if r['call'] == 'start' and (brow or {}).get('state') != 4 and drow.get('state') == 4:
                        suppressed_held = False
                    if r['call'] == 'success' and (drow.get('state') == 16 or drow.get('result') == 4):
                        suppressed_held = False
                held_details.append(dict(mission=mid, call=r['call'], before=brow, during=drow))
            native = dict(status='suppressed', suppressed_ok=bool(status_refused_ok and suppressed_held),
                          status_refused_ok=status_refused_ok, suppressed_held=suppressed_held,
                          refusals=wide_refs, held_details=held_details,
                          during_diffs=during_diffs, after_diffs=after_diffs)
        elif allowed:
            native = dict(status='followed_order_allowed', followed_order_ok=True,
                          allowed_followed_starts=allowed, refusals=[],
                          during_diffs=during_diffs, after_diffs=after_diffs,
                          suppression_proven=False,
                          why='the same followed order started on both copies; different-order refusal remains untested')
        else:
            checked = (status_after or {}).get('checked', 0)
            own = (status_after or {}).get('own', 0)
            not_story = (status_after or {}).get('not_story', 0)
            native = dict(status='missing_native_call', suppressed_ok=None, refusals=[],
                          during_diffs=during_diffs, after_diffs=after_diffs,
                          missing=(f'the followed cutscene opened and closed the configured {wide_s} s wide lock '
                                   f'on the follower, but no native story-order call was proved inside the window '
                                   f'(checked={checked} story_allowed={story_allowed_delta} own={own} '
                                   f'not_story={not_story} refused=0). Need {WIDE_NATIVE_CALL_NEEDED}'))
    else:
        all_refs = lev['all_refusals'] + fev['all_refusals']
        no_refusal_lines = (not all_refs and (status_after is None or status_after.get('refused', 0) == 0))
        detours_not_installed = (status_after is None or status_after.get('installed', 1) == 0)
        unblocked = [d for d in after_diffs if d['started'] or d['succeeded']]
        if unblocked:
            native = dict(status='unblocked_control', unblocked_ok=bool(no_refusal_lines and detours_not_installed),
                          no_refusal_lines=no_refusal_lines, detours_not_installed=detours_not_installed,
                          refusals=all_refs, unblocked=unblocked, after_diffs=after_diffs)
        else:
            native = dict(status='missing_native_call', unblocked_ok=None,
                          no_refusal_lines=no_refusal_lines, detours_not_installed=detours_not_installed,
                          refusals=all_refs, after_diffs=after_diffs,
                          missing=(f'order_gate_apply is off (detours absent, installed=0, refused=0) and the followed '
                                   f'cutscene opened and closed the {wide_s} s wide-lock state, but no category 0/1 '
                                   f'story order transitioned natively in the order table. Need {WIDE_NATIVE_CALL_NEEDED}'))

    return dict(
        follower_trigger_untouched=follower_trigger_untouched,
        followed_cutscene_started=followed_cutscene_started,
        followed_cutscene_ended=followed_cutscene_ended,
        completion_fact_finished=completion_fact_finished,
        no_leader_wide_lock=no_leader_wide_lock,
        wide_lock_opened=wide_lock_opened,
        wide_lock_closed=wide_lock_closed,
        status_open_ok=status_open_ok,
        leader_events=lev,
        follower_events=fev,
        native=native,
    )


class LiveStoryIO:
    """Adapter letting storysteps.Runner drive a group_live.Live pair with read-only objectives.py --json."""

    def __init__(self, live, read_fact, clock=None, sleep=None):
        self.live = live
        self.read_fact = read_fact
        self._clock = clock or _story_clock
        self._sleep = sleep or _story_sleep
        self._virtual = 0.0

    def place(self, slot, x, y, z, h):
        self.live.ds(slot, 'cmd', 'puppet.ride', 'place', x, y, z, h)

    def area(self, slot):
        return None

    def area_go(self, slot, area, accept, timeout):
        return {'ok': False, 'outcome': 'area step unsupported in ordergate smoke'}

    def fact(self, slot, name):
        return self.read_fact(slot, name)

    def ui(self, slot):
        return self.live.ui(slot)

    def key(self, slot, line):
        self.live.pad_done(slot, [line, 'wait 500'], timeout=30)

    def sleep(self, seconds):
        t0 = self._clock()
        self._sleep(seconds)
        elapsed = self._clock() - t0
        if seconds > 0 and elapsed < seconds * 0.5:
            self._virtual += seconds - elapsed

    def clock(self):
        return self._clock() + self._virtual


# ---- the live run (kit modules are imported only after entry() handled --dry) --------------------------------


def run():
    tag = sys.argv[1]
    s = settings()
    import kitenv
    from group_live import Live, until

    missing = missing_seeds(kitenv.STATE, s)
    if missing:
        payload = {'missing_inputs': missing,
                   'needed': (WIDE_CHECKPOINT_NEEDED if s['scenario'] == 'wide'
                              else 'ORDERGATE_BASELINE and its -s1 test save, and ORDERGATE_WORLD/server-world.json')}
        if s['scenario'] == 'wide':
            payload['checkpoint_needed'] = WIDE_CHECKPOINT_NEEDED
            payload['native_call_needed'] = WIDE_NATIVE_CALL_NEEDED
        print(json.dumps(payload, indent=1))
        return 2
    live = Live('ordergate', tag, PORT)
    if live.warm:
        raise SystemExit('ordergate: run it cold: it stops a copy and loads a test checkout, so it must not leave a warm session changed')
    runtime, mods, originals, check, report = live.runtime, live.mods, live.originals, live.check, live.report
    mission = s['mission']
    report['settings'] = s
    report['scenario'] = s['scenario']

    def configure(c, slot):
        c.update(share_story_cases=True, case_ledger=True, group_orders=True, cutscene_state=True,
                 cutscene_follow=True, order_gate=True, story_lead='one', order_gate_wide_s=s['wide_s'], auto_load='', skip_logos=True)
        if s['watch']:
            c.update(cutscene_watch='near')
            if s['watch_metres'] is not None:
                c.update(cutscene_watch_metres=s['watch_metres'])
        if s['scenario'] == 'wide':
            c.update(auto_continue=True, title_flow=False, title_flow_apply=False,
                     order_gate_apply=(s['apply'] == 'on'))
        elif s['apply'] == 'on':
            c.update(auto_continue=False, title_flow=True, title_flow_apply=True, title_flow_session='ordergate-smoke',
                     order_gate_apply=True)
        else:
            c.update(auto_continue=True, title_flow=False, title_flow_apply=False, order_gate_apply=False)

    def text(slot):
        return live.log(slot)

    def mark(slot):
        return len(text(slot))

    def wait_log(slot, pattern, timeout, start=0):
        return until(lambda: next((m for m in pattern.finditer(text(slot)[start:])), None), timeout, .5)

    def refresh(slot):
        try:
            return live.ui(slot)
        except Exception:
            return ''

    def title_menu(state):
        return bool(state) and state.startswith('UI state:') and ('page=8' in state or 'TitleMenu' in state)

    def in_world(state):
        return bool(state) and state.startswith('UI state: gameplay') and 'world=1' in state

    def pad_continue():
        return ['wait 800', 'tap ENTER', 'wait 4000']

    def read_status(slot, timeout=10):
        before = mark(slot)
        try:
            live.ds(slot, 'cmd', 'puppet.cargo', 'titleflow', 'status')
        except RuntimeError:
            return ''
        return until(lambda: next((m.group(1) for m in STATUS.finditer(text(slot)[before:])), None), timeout, .5) or ''

    def read_ordergate_status(slot, timeout=10):
        before = mark(slot)
        try:
            live.ds(slot, 'cmd', 'puppet.cargo', 'ordergate', 'status')
        except RuntimeError:
            return None
        m = wait_log(slot, OG_STATUS, timeout, start=before)
        return parse_kv(m.group('fields')) if m else None

    def launch_title(slot):
        live.ds(slot, 'launch')
        state = live.wait_ui(slot, title_menu, s['title_wait_s'])
        report[f'title_s{slot}'] = (state or refresh(slot))[:200]
        return state

    def launch_world(slot):
        live.ds(slot, 'launch')
        asked = live.ds(slot, 'wait', 'AUTO in game', s['world_wait_s'])
        check(f'auto_in_game_s{slot}', 'AUTO in game' in asked)
        state = live.wait_ui(slot, in_world, s['world_wait_s'])
        report[f'world_s{slot}'] = (state or refresh(slot))[:200]
        return state

    def read_orders(slot):
        try:
            return runtime.reader(slot, 'ordertimers_read.py', '--mission', s['mission_hex'], '--all-orders')
        except Exception as error:
            report.setdefault('reader_errors', {})[f's{slot}'] = repr(error)[-300:]
            return {}

    def read_facts(slot, names):
        try:
            return runtime.reader(slot, 'objectives.py', '--json', *[f'fact={n}' for n in names])
        except Exception as error:
            report.setdefault('fact_reader_errors', {})[f's{slot}'] = repr(error)[-300:]
            return {'ok': False, 'why': repr(error)[-200:], 'facts': {}}

    def read_one_fact(slot, name):
        doc = read_facts(slot, (name,))
        return ((doc or {}).get('facts') or {}).get(name, {}).get('value')

    def claims_now():
        return judge_claims({slot: text(slot) for slot in live.slots}, mission)

    def wait_claims():
        return until(claims_now, s['claim_wait_s'], 1)

    def ensure_claim_premise():
        """The C1 checkpoint has the order under way; if the claim is not seen, ask each game's own start once."""
        seen = claims_now()
        if seen:
            return seen
        report['claim_start_used'] = []
        for slot in live.slots:
            row = order_row(read_orders(slot), mission)
            report.setdefault('order_rows_before', {})[f's{slot}'] = row
            if not row or row.get('state') not in (4,):
                live.ds(slot, 'cmd', 'puppet.cargo', 'order', str(mission))
                report['claim_start_used'].append(slot)
        return wait_claims()

    def read_watch_status(slot, timeout=10):
        before = mark(slot)
        try:
            live.ds(slot, 'cmd', 'puppet.cargo', 'cutwatch', 'status')
        except RuntimeError:
            return None
        until(lambda: cutwatch_place.parse_status(text(slot)[before:]), timeout, .5)
        return cutwatch_place.parse_status(text(slot)[before:])

    def run_fade_check(slot):
        """(a) the fade on a running copy: `cutwatch fade` (a test cover), then `cutwatch fade hold N` (the player view reads as down for
        N s: the screen stays black until it is back, and is faded in after). The MOVEFADE state lines give the cycle."""
        with live.stage('fade'):
            status = read_watch_status(slot)
            report['watch_status_s%d' % slot] = status
            check('watch_status_s%d' % slot, bool(status))
            check('watch_mode_near', bool(status and status['mode'] == 'near'))
            for hold in ([0, s['fade_hold']] if s['fade_hold'] else [0]):
                before = mark(slot)
                live.ds(slot, 'cmd', 'puppet.cargo', 'cutwatch', 'fade', *(['hold', str(hold)] if hold else []))
                until(lambda: bool(FADE_IN.search(text(slot)[before:])) or bool(FADE_BAD.search(text(slot)[before:])) or bool(FADE_REFUSED.search(text(slot)[before:])),
                      hold + 25, .5)
                time.sleep(2.5)    # the state lines for the 2 s after the cover
                cycle = fade_cycle(text(slot)[before:], hold=hold, why='a test, held' if hold else 'a test')
                report['fade_cycle_hold%d' % hold] = cycle
                label = 'held_%ds' % hold if hold else 'plain'
                check('fade_cut_to_black_' + label, cycle['cut_to_black'])
                check('fade_reached_black_' + label, cycle['reached_black'])
                check('fade_returned_to_none_' + label, cycle['returned'])
                check('fade_never_stuck_' + label, cycle['never_stuck'])
                if hold:
                    check('fade_waited_for_the_view_' + label, cycle['wait_ok'])
            after = read_watch_status(slot)
            report['watch_status_after'] = after
            check('fade_covers_counted', bool(after and after['covers'] >= (2 if s['fade_hold'] else 1)))
            check('both_alive', live.alive())

    def run_move_judge(slot):
        """(b) a real moved follow: the follower waited at move_at, beyond where its own play fact can start it and within the distance."""
        with live.stage('moved'):
            until(lambda: bool(CUT_BEGAN.search(text(slot))) or bool(PULL.search(text(slot)) and FADE_IN.search(text(slot))), 120, 1)
            verdict = move_run(text(slot))
            report['move_verdict'] = verdict
            if verdict['status'] == 'moved':
                check('move_pulled', True)
                check('move_covered_after_pull', verdict['covered_after_pull'])
                check('move_faded_back_to_none', verdict['returned'])
                check('move_no_fade_failure', not verdict['bad'])
                after = read_watch_status(slot)
                report['watch_status_after_move'] = after
                check('move_not_undone', bool(after) and after.get('undone', 0) == 0 and after.get('retried', 0) == 0)   # no fall, no retry, no undo
                check('move_cutscene_began_here', verdict['began'])
            else:
                report['outcome'] = 'skipped'
                live.skip('moved_follow', 'no move was made (%s): %s' % (verdict['status'],
                          'the scene was loaded where the follower stood, so its own play fact started it: set ORDERGATE_MOVE_AT farther from the trigger '
                          '(a place whose scene the game does not stream)' if verdict['status'] == 'no_pull_started'
                          else 'the follower was beyond cutscene_watch_metres (told): the move check sets 0 (no limit), so look at the watch status' if verdict['status'] == 'told'
                          else 'nothing started or moved the follower'))

    def run_room_enter(slot):
        """(c) the follower enters its private room (the lab verb the boss replays use) before the leader starts the cutscene."""
        with live.stage('room'):
            before = mark(slot)
            live.ds(slot, 'cmd', 'puppet.cargo', 'privateroom', '1')
            seen = until(lambda: bool(GUARD_ON.search(text(slot)[before:])), 120, 1)
            report['room_guard_line'] = (GUARD_ON.search(text(slot)) or [None])[0] if seen else None
            check('room_guard_on_after_entering', bool(seen))
            status = read_watch_status(slot)
            report['watch_status_in_room'] = status
            check('room_status_guard', bool(status and status['guard'] != 'none'))

    def run_room_judge(slot):
        with live.stage('room_guard'):
            time.sleep(15)     # the leader's plans come every 5 s while its cutscene runs; the follower's gate decides on each
            verdict = room_run(text(slot))
            report['room_verdict'] = verdict
            check('room_guard_on', verdict['guard_on'])
            check('room_no_pull', verdict['pulls'] == 0)
            check('room_no_cover_for_a_friend', verdict['covers'] == 0)
            check('room_cutscene_not_begun_here', not verdict['began'])
            if not verdict['held_by_guard']:
                live.skip('room_held_line', 'the gate said no hold line for the guard (the follower may have waited for the world); no move was made either way')
            check('both_alive', live.alive())

    def run_wide_scenario():
        leader, follower = s['leader_slot'], s['follower_slot']
        with live.stage('setup'):
            if s['world']:
                live.world_seed = Path(kitenv.STATE) / 'save-baselines' / s['world'] / 'server-world.json'
            live.setup(configure,
                       ('--policy-set', 'story_save=on', '--policy-set', 'cargo=on',
                        '--policy-set', f'cutscene_skip={s["cutscene_rule"]}'),
                       baseline=tuple(baseline_args(s)), launch=False)
            policy = live.http('GET', '/coop/policy')
            rules = {row.get('key'): row.get('value') for row in (policy or {}).get('settings', [])}
            report['server_policy'] = {'preset': (policy or {}).get('preset'), 'rules': rules}
            check('server_friends', (policy or {}).get('preset') == 'friends')
            check('story_save_on', rules.get('story_save') == 'on')
            check('cargo_on', rules.get('cargo') == 'on')
            check('cutscene_rule_not_each', rules.get('cutscene_skip', 'players') != 'each')

        with live.stage('world'):
            for slot in (follower, leader):
                check(f'world_s{slot}', bool(launch_world(slot)))

        with live.stage('preflight'):
            on = {slot: wait_log(slot, ON, 40) for slot in live.slots}
            cf = {slot: wait_log(slot, CUT_ON, 40) for slot in live.slots}
            report['gate_lines'] = {f's{slot}': (on[slot].group(0)[:200] if on[slot] else None) for slot in live.slots}
            report['cutfollow_lines'] = {f's{slot}': (cf[slot].group(0)[:200] if cf[slot] else None) for slot in live.slots}
            check('ordergate_on_s0', bool(on[0]))
            check('ordergate_on_s1', bool(on[1]))
            check('cutfollow_on_s0', bool(cf[0]))
            check('cutfollow_on_s1', bool(cf[1]))
            if s['apply'] == 'on':
                check('apply_on_s0', bool(on[0] and 'detours installed' in on[0].group('what')))
                check('apply_on_s1', bool(on[1] and 'detours installed' in on[1].group('what')))
            else:
                check('detours_off_s0', bool(on[0] and 'detours are off' in on[0].group('what')))
                check('detours_off_s1', bool(on[1] and 'detours are off' in on[1].group('what')))
            status_before = {slot: read_ordergate_status(slot) for slot in live.slots}
            report['ordergate_status_before'] = {f's{slot}': status_before[slot] for slot in live.slots}
            want_installed = 1 if s['apply'] == 'on' else 0
            for slot in live.slots:
                st = status_before[slot]
                check(f'status_before_s{slot}', bool(st))
                check(f'detours_installed_match_s{slot}', bool(st and st.get('installed') == want_installed))
                check(f'wide_s_configured_s{slot}', bool(st and st.get('wide_s') == s['wide_s']))
            orders_before = {slot: read_orders(slot) for slot in live.slots}
            report['order_table_before'] = {f's{slot}': story_orders(orders_before[slot]) for slot in live.slots}
            facts_before = {slot: read_facts(slot, ORDER16_DIAG_FACTS) for slot in live.slots}
            report['facts_before'] = {f's{slot}': facts_before[slot] for slot in live.slots}
            guard = check_order16_preconditions(facts_before, leader, follower)
            report['checkpoint_guard'] = guard
            if not guard['ok']:
                report['outcome'] = 'skipped'
                live.skip('wide_lock_checkpoint', '; '.join(guard['mismatches']) + ' -- need ' + guard['needed'])
                return
            # The exact local fact and GUID the mod may use for this scene: a false baseline before the follow starts.
            for slot in live.slots:
                row = ((facts_before[slot].get('facts') or {}).get(COMPLETION_FACT) or {})
                check(f'completion_fact_baseline_s{slot}', row.get('value') == 0)
                check(f'completion_fact_uuid_s{slot}', row.get('uuid') == COMPLETION_GUID)

        if s['watch'] == 'fade':
            run_fade_check(follower)
            return
        if s['watch'] == 'room':
            run_room_enter(follower)

        with live.stage('cutscene'):
            steps = wide_recipe_steps(s)
            recipe_notes = []
            io = LiveStoryIO(live, read_one_fact)
            recipe_report = storysteps.Runner(io, log=recipe_notes.append).run(steps)
            report['recipe'] = recipe_report
            report['recipe_notes'] = recipe_notes[-40:]
            check('recipe_ok', bool(recipe_report.get('ok')))
            if not recipe_report.get('ok'):
                return

        if s['watch'] == 'room':
            run_room_judge(follower)
            return
        if s['watch'] == 'move':
            run_move_judge(follower)

        with live.stage('wide'):
            follower_trigger_after = read_one_fact(follower, 'ldfn_00130_demo_playing_Cs02s03300_trigger_once')
            report['follower_trigger_after'] = follower_trigger_after
            wait_log(follower, CUT_DONE, 30)
            wait_log(follower, WIDE_OPENED, 15)
            # The fact ends the follow while this game's cutscene state still says Cutscene+BossBattle: the UI is read
            # at the moment the wide lock opens, the state the old quiet-end rule could never leave.
            follower_ui = refresh(follower)
            report['follower_ui_active'] = follower_ui[:200] if follower_ui else None
            status_active = read_ordergate_status(follower)
            report['ordergate_status_active'] = {f's{follower}': status_active}
            orders_during = read_orders(follower)
            refusal_captured = False

            def poll_closed():
                nonlocal orders_during, refusal_captured
                ftext = text(follower)
                if not refusal_captured and any('wide lock' in r['why'] for r in refusals(ftext)):
                    orders_during = read_orders(follower)
                    refusal_captured = True
                return bool(WIDE_CLOSED.search(ftext))

            until(poll_closed, s['wide_observe_s'], 1.5)
            status_after = {slot: read_ordergate_status(slot) for slot in live.slots}
            orders_after = {slot: read_orders(slot) for slot in live.slots}
            facts_after = {slot: read_facts(slot, ORDER16_DIAG_FACTS) for slot in live.slots}
            report['ordergate_status_after'] = {f's{slot}': status_after[slot] for slot in live.slots}
            report['order_table_during'] = {f's{follower}': story_orders(orders_during)}
            report['order_table_after'] = {f's{slot}': story_orders(orders_after[slot]) for slot in live.slots}
            report['facts_after'] = {f's{slot}': facts_after[slot] for slot in live.slots}
            for slot in live.slots:
                row = ((facts_after[slot].get('facts') or {}).get(COMPLETION_FACT) or {})
                check(f'completion_fact_true_s{slot}', row.get('value') == 1 and row.get('uuid') == COMPLETION_GUID)

            verdict = judge_wide_run(
                s['apply'], s['wide_s'], text(leader), text(follower),
                status_before[follower], status_active, status_after[follower],
                orders_before[follower], orders_during, orders_after[follower],
                follower_trigger_after, s['expect_mission'],
                leader_orders_after=orders_after[leader],
            )
            report['wide_verdict'] = verdict
            check('follower_trigger_untouched', verdict['follower_trigger_untouched'])
            check('followed_cutscene_started', verdict['followed_cutscene_started'])
            check('followed_cutscene_ended', verdict['followed_cutscene_ended'])
            check('no_leader_wide_lock', verdict['no_leader_wide_lock'])
            check('wide_lock_opened', verdict['wide_lock_opened'])
            check('wide_lock_closed', verdict['wide_lock_closed'])
            check('completion_fact_finished', verdict['completion_fact_finished'])
            check('follower_cutstate_still_cutscene',
                  bool((follower_ui and 'Cutscene' in follower_ui and 'BossBattle' in follower_ui)
                       or stale_cutstate_in_log(text(follower))))
            check('both_alive', live.alive())
            native = verdict['native']
            if s['apply'] == 'on':
                if native['status'] == 'suppressed':
                    check('wide_lock_suppressed_native_call', native['suppressed_ok'])
                elif native['status'] == 'followed_order_allowed':
                    check('wide_lock_same_followed_order_allowed', native['followed_order_ok'])
                elif native['status'] == 'slipped_past_lock':
                    check('wide_lock_suppressed_native_call', False)
                else:
                    report['outcome'] = 'skipped'
                    live.skip('wide_lock_native_suppression', native['missing'])
            else:
                check('no_refusal_lines', native['no_refusal_lines'])
                check('detours_not_installed_follower', native['detours_not_installed'])
                if native['status'] == 'unblocked_control':
                    check('native_call_unblocked_when_apply_off', native['unblocked_ok'])
                else:
                    report['outcome'] = 'skipped'
                    live.skip('native_call_unblocked_when_apply_off', native['missing'])

    started = time.monotonic()
    try:
        if s['scenario'] == 'wide':
            run_wide_scenario()
        else:
            with live.stage('setup'):
                live.world_seed = Path(kitenv.STATE) / 'save-baselines' / s['world'] / 'server-world.json'
                live.setup(configure, ('--policy-set', 'story_save=on', '--policy-set', 'cargo=on'),
                           baseline=tuple(baseline_args(s)), launch=False)
                policy = live.http('GET', '/coop/policy')
                rules = {row.get('key'): row.get('value') for row in (policy or {}).get('settings', [])}
                report['server_policy'] = {'preset': (policy or {}).get('preset'), 'rules': rules}
                check('server_friends', (policy or {}).get('preset') == 'friends')
                check('story_save_on', rules.get('story_save') == 'on')
                check('cargo_on', rules.get('cargo') == 'on')

            with live.stage('load' if s['apply'] == 'on' else 'world'):
                if s['apply'] == 'on':
                    title = {slot: launch_title(slot) for slot in (1, 0)}
                    check('on_title_s1', bool(title[1]))
                    check('on_title_s0', bool(title[0]))
                    check('gate_installed_s0', bool(wait_log(0, re.compile(re.escape(TITLE_GATE)), 30)))
                    check('gate_installed_s1', bool(wait_log(1, re.compile(re.escape(TITLE_GATE)), 30)))
                    live.ds(0, 'cmd', 'puppet.cargo', 'titleflow', 'gate')
                    check('host_gate_sent', bool(wait_log(0, re.compile(r'^TITLEFLOW lab gate:', re.M), 15)))
                    def guest_gate():
                        status = read_status(1, 5)
                        if status:
                            report['guest_gate_status'] = status[:400]
                        return 'directive=gate_load#' in status
                    check('guest_hears_gate', bool(until(guest_gate, 40, .5)))
                    before = mark(1)
                    live.pad_done(1, pad_continue(), timeout=40)
                    refused = until(lambda: next((m for m in TITLE_REFUSED.finditer(text(1)[before:])), None), 40, .5)
                    report['refusal'] = refused.group(0)[:240] if refused else None
                    check('guest_continue_refused', bool(refused))
                    check('refusal_is_continue', bool(refused and (int(refused.group('type')), int(refused.group('index'))) == CONTINUE))
                    check('guest_not_in_world_before_release', not in_world(refresh(1)))
                    live.ds(0, 'cmd', 'puppet.cargo', 'titleflow', 'allow', 'continue')
                    check('host_allow_sent', bool(wait_log(0, re.compile(r'^TITLEFLOW lab allow:', re.M), 15)))
                    released = wait_log(1, TITLE_RELEASE, 60)
                    check('guest_release_load', bool(released))
                    check('release_is_continue', bool(released and (int(released.group('type')), int(released.group('index'))) == CONTINUE))
                    check('guest_world_after_release', bool(live.wait_ui(1, in_world, s['world_wait_s'])))
                    live.pad_done(0, pad_continue(), timeout=40)
                    check('host_world', bool(live.wait_ui(0, in_world, s['world_wait_s'])))
                else:
                    for slot in (1, 0):
                        check(f'world_s{slot}', bool(launch_world(slot)))

            with live.stage('gate'):
                on = {slot: None for slot in live.slots}
                for slot in live.slots:
                    on[slot] = wait_log(slot, ON, 40)
                    report.setdefault('gate_lines', {})[f's{slot}'] = on[slot].group(0)[:200] if on[slot] else None
                check('ordergate_on_s0', bool(on[0]))
                check('ordergate_on_s1', bool(on[1]))
                if s['apply'] == 'on':
                    check('apply_on_s0', bool(on[0] and 'detours installed' in on[0].group('what')))
                    check('apply_on_s1', bool(on[1] and 'detours installed' in on[1].group('what')))
                    premise = ensure_claim_premise()
                    report['claims'] = premise
                    check('claim_observed', bool(premise))
                    check('claim_authority', bool(premise and premise['holder'] != premise['follower']))
                    check('holder_name_reported', bool(premise and premise['holder_name']))
                    if premise:
                        report['order_rows'] = {f's{slot}': order_row(read_orders(slot), mission) for slot in live.slots}
                        check('order_under_way', all((report['order_rows'].get(f's{slot}') or {}).get('state') == 4
                                                     for slot in live.slots))
                        try:
                            view = live.http('GET', '/coop/events', token=live.tokens[premise['follower']], header='X-Coop-Token')
                            served = [e for e in (view or {}).get('events', [])
                                      if e.get('kind') == 'orderclaim' and e.get('key') == mission]
                            report['server_claim_events'] = served[:4]
                            check('server_claim_served', bool(served))
                        except Exception as error:
                            report['server_claim_error'] = repr(error)[-300:]
                            live.skip('server_claim_served', 'the server event view did not answer: ' + report['server_claim_error'])
                else:
                    check('detours_off_s0', bool(on[0] and 'detours are off' in on[0].group('what')))
                    check('detours_off_s1', bool(on[1] and 'detours are off' in on[1].group('what')))
                    premise = ensure_claim_premise()
                    report['claims'] = premise
                    check('claims_still_said', bool(premise))
                    check('no_refusal_lines', not any(refusals(text(slot), mission) for slot in live.slots))
                    reason = ('order_gate_apply is off, so the native start/success detours are not installed; no native '
                              'story-order call is available on this checkpoint (the C1 chain is the mod\'s own call), so '
                              'independent passage is shown by the detour-off line and the absence of any refusal, not by a '
                              'native call')
                    live.skip('native_independent_passage', reason)
                    live.skip('wide_lock', wide_capture({slot: text(slot) for slot in live.slots}, s['wide_s'])['missing'])

            if s['apply'] == 'on' and report.get('claims'):
                with live.stage('expiry' if s['release'] == 'expiry' else 'release'):
                    holder, follower = report['claims']['holder'], report['claims']['follower']
                    report['holder_slot'], report['follower_slot'] = holder, follower
                    before = mark(follower)
                    if s['release'] == 'giveup':
                        # The game's own fail request (the mod's `puppet.cargo order +2e9`): the order leaves the progress
                        # list and the holder lets the claim go (`ORDERGATE let go of order ...`). No save field is written.
                        holder_before = mark(holder)
                        live.ds(holder, 'cmd', 'puppet.cargo', 'order', str(mission + 2000000000))
                        released = until(lambda: next((m for m in RELEASED.finditer(text(holder)[holder_before:])
                                                       if int(m.group('mission')) == mission), None), s['expiry_wait_s'], 1)
                        report['release_line'] = released.group(0) if released else None
                        check('release_observed', bool(released))
                    else:
                        live.ds(holder, 'stop')      # recorded identity only (ds.py stop); no other game is touched
                        report['holder_stopped'] = True
                    def reclaim():
                        return next((m for m in CLAIMED.finditer(text(follower)[before:])
                                     if int(m.group('mission')) == mission), None)
                    got = until(reclaim, s['expiry_wait_s'], 1)
                    report['expiry_claim'] = got.group(0) if got else None
                    if s['release'] == 'expiry':
                        check('claim_expired', bool(got))
                    check('follower_reclaimed', bool(got))
                    check('follower_alive', live.alive((follower,)))
            if s['apply'] == 'on':
                with live.stage('wide'):
                    capture = wide_capture({slot: text(slot) for slot in live.slots}, s['wide_s'])
                    report['wide_capture'] = capture
                    if capture['status'] == 'observed':
                        check('wide_lock_observed', True)
                    else:
                        live.skip('wide_lock', capture['missing'])
    except SystemExit:
        raise
    except Exception:
        live.ok = False
        report['error'] = traceback.format_exc()[-2000:]
    finally:
        runtime.cleanup(mods, originals, check)
        report['seconds'] = round(time.monotonic() - started, 1)
        live.finish()   # prints the report and exits 0 only when every check passed


if __name__ == '__main__':
    entry('ordergate', __doc__, __file__, extra=plan_extra)
    sys.exit(run())
