"""Game-free CLI/plans and checked lifecycle for the group feature smokes.

Importing this module does not import kitenv, inspect slots or invoke Windows.
The feature scripts retain their own scenarios; plans list symbolic ds calls.
"""
import argparse
import ast
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import re
import signal
import subprocess
import time
import sys
import smokelib

# What entry() was asked (group_live.Live reads it): warm (attach to `dskit warm up`'s session), from_stage (warm
# only: rerun from that stage, the earlier ones kept from the last report), soft (True/False/None = the default: on
# in a warm run, off in a cold one; a non-essential require records and goes on).
OPTIONS = dict(warm=False, from_stage=None, soft=None)

FEATURES = {
    'deathphoto': ('others_death_pose', 'B collapses, lies and respawns; Photo Mode holds bodies for 15 s without removals or relay LEAVE.'),
    'spectate': ('spectate', 'A follows B at 4.5 m or stops cleanly when the game drives the camera; Esc and range loss release input.'),
    'pullfree': ('group_pull_free', 'N adds one bounded native struggle kick without blood; a second press within 10 s adds no assist; release is observed only.'),
    'together': ('route_together', 'K starts both challenge countdowns; route.together clocks agree within 300 ms; native rankings optional.'),
    'fights2': ('fight_handoff', 'Each catcher hit is applied once and ownership transfers with health intact.'),
    'jobconvoy': ('jobs', 'A convoy job\'s traps set off by one copy reach the other: its catcher fight joined as a visitor, its MULEs '
                  'made in both games, each game cleaning up its part.'),
    'jobmatch': ('jobs', 'Two copies in a points match (a zone held alone scores, a rival in it stops both, one end and the places agree) and then in a '
                 'convoy delivery of the job\'s own crates, with a truck and a shelter in each game. JOBMATCH_PARTS picks match, delivery.'),
    'convoytraps': ('jobs', 'A convoy job of two whose spawn traps say which games make them (games all, trigger, player): '
                    'listed per copy; a MULE moved in the owner\'s copy followed in the other (or not, with the server rule enemies '
                    'off); one boss life; cleared and given back once for the convoy. CONVOYTRAPS_STAGES picks stages.'),
    'mulesam': ('jobs', 'One MULE (or four) with sync=authority in two copies: the engaged Sam\'s game owns it (awake, the other a sleeping '
                'puppet within 1.5 m), authority follows the nearer Sam within 4 s, a hit, an unable Sam or a lost one; the Sam not '
                'targeted stays 25 m away (asserted). MULESAM_STAGES picks stages.'),
    'launcherjobs': ('jobs', 'The launcher\'s Jobs tab in its real window against a real server (list, like, copy, import, a forbidden '
                     'job\'s reason, queue), then the queued job in s0\'s launcher-written config loaded by the mod exactly once.'),
    'wasted': ('group_wear', 'Seeded wasted gateway exchange and process-read shared structure durability.'),
    'contracts': ('strand_notices', 'Server-only setStrand/getRelationships and /coop/contracts agree.'),
    'groupextras': ('quick_chat', 'Optional chat, aimed ping, carry, board, colour roster and vehicle load; skips explicit.'),
    'groupcarry': ('group_carry', 'A caught (or fallen) porter gets a help marker at the other, is carried at his back by H and set down by H.'),
    'bosses': ('group_bosses', 'Both copies in the same BT story boss (the first catcher\'s Boss Battle replay, code 287, by '
               'default; BOSSES_CAMPAIGN=1 searches the campaign): one owner, one visitor, each hit reaches both games once.'),
    'hostile': ('hostile', 'A hostile race started together by both copies: the other racer shown and placed; one shove lands once on '
                'the other porter (stamina drained, never below 20 %) and a second within the immunity is refused. HOSTILE_PARTS '
                '(default all) adds: the job published with its own rules and fetched by job token, a battery drain (40 % of '
                'the maximum, stamina untouched, refused inside the immunity), the result\'s score in both logs and on the '
                'server\'s board, and a job without rules that sends no battery drain.'),
    'groupload': ('group_load', 'A carried case is loaded by H onto the other player\'s truck: removed once, made once and read back on his carrier.'),
    'handover': ('group_handover', 'A carried case moves from giver to receiver once; server handover is done.'),
    'lockers': ('group_cargo', 'Locker missions reach game memory; first take wins and the owner receives a like.'),
    'lostcargo': ('lost_cargo_notices', 'Seeded lost missions reach game memory; delivery produces one owner notice.'),
    'lostsource': ('lost_cargo_notices', 'Exploratory: which real actions (leaving a crate far away, save and reload, deep water, falls with and without it, a voidout crater) make the game itself POST a LostObject mission to the server; recorded per action, only setup, both alive and no fault judged.'),
    'mappins': ('group_markers', 'Three pins and route removal reach the other map without writing its user pins.'),
    'supply': ('group_materials', 'Materials and repairs reach both construction records once, with correct ownership.'),
    'parked': ('parked_vehicles', 'A parked truck is made, withdrawn, then taken and driven in the other game.'),
    'vehfollow': ('vehicle_drive_apply', 'A real follower vehicle in the other game attaches to a remote driver\'s stream and tracks his driven vehicle (straight default; opt-in VEHFOLLOW_SCENARIO=turn, handover, or turn_handover for steering/yaw and driver dismount+parked-owner handover).'),
    'deliver': ('case_ledger', 'The terminal\'s delivery chain with no terminal completes an order from the case ledger\'s arrived copies, deletes the cargo, resets the save-gate lists, the game\'s own autosave then carries the completed order (bounded, with an optional limited-evidence native stimulus), and the reread after the save job still shows the order done, the cargo gone and the six lists zero; the real saves are unchanged.'),
    'ordergate': ('order_gate', 'Two copies on the C1 Port Knot order (native 120, display 14; default lease mode): the title Continue/Load gate refuses the guest pad.script load, one copy holds the shared order and the other follows, the stopped holder claim expires and the follower claims, and with order_gate_apply off the detours are absent; ORDERGATE_MODE=wide reuses the order16 recipe and follower staging on story-25-order15-done to check the followed-cutscene wide lock and exact native story-order suppression with apply on and apply-off control, or records guarded diagnostics naming the missing checkpoint state.'),
    'shelfmoves': ('case_ledger', 'The cargo menu\'s move hook on a ledger shelf across two games: `shelfmove verify` checks the pinned move and MULE-post add; with `veto locker` a private-locker store is refused (the game\'s own answer, the record and ledger unchanged, the menu usable), then with `shelfmove off` the same store lands in the locker and the ledger says shelf; a read-only MULE-post census checks the same post records in both games and that the MULE box policy installs.'),
    'settingmatch': ('setting_match', 'Two games read their native difficulty read-only: with different values each log warns `SETTINGS setting 1 differs in the group (here N): NAME=M` naming the other player and each receives the other\'s fresh token-authenticated setting event; with equal values the same relay runs and no warning appears; the difficulty and its whole read source are unchanged and no refusal is logged; a bounded subtitle observe-only capture records the relayed lines and the exact gap to native replay with subtitle_relay_apply off, or names the missing native cutscene/talk proof. The default drives no menu; opt-in `SETTINGMATCH_STAGE=newgame` starts each copy\'s own New Game at an exact observed difficulty (Normal on s0, Hard on s1 by default) and reads the profile difficulty that native accept writes, while `SETTINGMATCH_STAGE=ui` keeps the guarded pause/Cuff Links setting route.'),
    'orderhide': ('order_hide', 'Two games with one validated standard order under way: hiding it through the native SetShown setter in one game is said, reaches the server for the other game only, and that game\'s follow hides it there and reads the hidden bit back; showing it returns it; the refusal paths are checked directly, and an absent order or setter is a read-only capture and a skip.'),
    'ordertimers': ('story_timers', 'Two games in one timed order: the follower\'s countdown follows the leader\'s within 1 s through its SetCurTime, both timers reach the server, and neither order ends early; a missing timed baseline is reported as a read-only census and a skip. ORDERTIMERS_START=native opts into a guarded exact terminal acceptance of Order 38 at Lake Knot City on the ep3-28h checkpoint.'),
    'rescue': ('group_rescue', 'A caught porter gains blood, the donor pays, and a second transfusion is refused.'),
    'signs': ('group_signs', 'A served sign appears once with its kind and phrases, gets likes and is removed.'),
    'zipline': ('group_ziplines', 'Own and two other builders\' ziplines link both ways; deletion removes stale links.'),
    'gestures': ('gestures', 'Played gestures reach the visitor body with matching animation controls and end.'),
    'vehicles2': ('rider_pose', 'A porter is kept out of another player\'s truck, seated in its cab, carried, put back on the seat, '
                  'set down on the ground; optionally his own vehicle is pushed out of the other\'s box (vehicle_push). '
                  'VEHICLES2_CAMERA_GUARD=1 adds the visitor-only passenger camera (ride_camera: parameter and vehicle identity '
                  'through the mod status, stopped/reset after the ride) and save guard (save_guard: a normal save asked while '
                  'riding ends the ride before the save job; a missing save path is a recorded readiness/counter skip).'),
    'caseledger': ('case_ledger', 'One crate across two games through the server\'s case ledger: one copy in the other game, no lease and no veto while the first stands at it, taken at once by the second (the first copy deleted), one record in the end.'),
    'storyledger': ('case_ledger', 'Story units in the case ledger, two games on order 10: one game holds the four units, sets one down (the other shows it lying), the other takes it, the first hands in the three as a partial delivery (arrived copies in the other game), the other completes the order, then the first with the arrived copy.'),
    'storyfacts': ('story_facts', 'Two copies with the story fact mirror on and the writes off in s0 and on in s1: the '
                   'read-only diagnosis and the mission-context probe in both; one F-class allow-listed fact set on s0 '
                   'through the game\'s own boolean setter reaches the server and is set once by s1\'s native setter, '
                   'read back in its FactDatabase and still set after the stability wait; a play fact is refused by name; '
                   'the mission step stream\'s counters and the other copy\'s heard nodes after a real order start.'),
    'ledgerstorage': ('case_ledger', 'A ledger case in the porter\'s own storage across two games: the crate on his back, loaded onto his truck, taken back, stored in a terminal locker (the load and the locker put run only with their pad scripts), the server\'s place and holder, no copy in the other game, the same after a reload.'),
    'handprompt': ('handover_prompt', 'The game\'s own action HUD shows what H does: the giver row only with another player within 4 m (none 20 m apart), the offer shown as Take Back to the giver and Take Cargo to the taker, none after the hand-over; the HANDPROMPT lines, the status and a cropped picture of each HUD.'),
    'ledgerdeath': ('case_ledger', 'A ledger case through its porter\'s death across two games: the crate on his back, the deathphoto fatal fall and respawn, then what the server and both games say of it (put, lose or gone, its place, the copies) recorded; at most one live case and one record in each game, no CASES refusal, no fault.'),
    'voidoutcargo': ('case_ledger', 'A ledger case carried through a voidout across two games: the crate on their back, a crater of their own (the lab command, 75 m) that alone loses nothing, then the fatal fall; the case must be lost cargo on the server once (the log names the voidout) when the game freed it, else what the game kept is recorded; at most one live case, no duplicate record, whether the game sent a LostObject mission recorded.'),
    'mulesteal': ('case_ledger', 'A MULE takes a ledger case and it reaches its post across two games: the crate lies in the Lake Knot camp and the game\'s own take call makes the theft (MULESTEAL_RECIPES=natural waits for the AI instead: run it several times and count), the record leaves the ground for a MULE carrier (same handle, the census names the MULE, the server says mule held by its uuid), reaches a post (the same handle on carrier 9, the server says shelf with the post\'s carrier), s0 takes it back (`wcargo take`, the server says porter); no copy in s1 while the MULE or the post holds it, never two records, no CASES refusal, no fault. Which rung the real AI answers and the delivery time are recorded.'),
    'muleapply': ('group_enemies', 'The camp MULEs\' two native writes in two games: the baggage gate refuses the game\'s own MULE take in the game that holds the camp\'s MULEs as puppets and permits it in the game that runs them (group_baggage_gate_apply); a corpse the other game picks up is hidden in this one (group_corpse_apply, the hidden bit read back); no fault.'),
    'joinercargo': ('joiner_cargo', 'The host\'s cargo in a joining player\'s game: the joiner\'s first hello names the host save, the in-game question appears, the answer puts the copy aside into the server\'s stash (confirmed), a restart asks nothing, F9 gives the stash back; no CASES refusal, no fault.'),
    'ledgerplaces': ('case_ledger', 'A ledger case in more places across two games: the crate on a real floating carrier (the lab verb tocart; the server says cart) and back on the porter, carried into the private room (the ledger sends nothing; left by the number keys and the camera), then donated to the share locker (the case is gone); each stage runs only with its pad script, else a marked skip; at most one live case, no copy in the other game.'),
    'cutvote': ('cutscene_skip', 'Two players in order 1\'s cutscene chain under the server rule cutscene_skip (--rule majority|all|host|each): the same identity in both, '
                'one vote does not skip, the other player\'s agreement does, a held F10 skips alone, each skips at once; no crash, no error line.'),
    'titleflow': ('story_shared', 'The shared-story title flow on the default config (story_shared, no title_flow key) on an owned friends server with story_save/cargo on: both logs show the flow and the gate on, the guest\'s pad.script Continue refused while the host is on the title, and after the host\'s own pad Continue the host release line, the guest\'s synchronized load of the same nonce and both copies in the world. TITLEFLOW_NEWGAME_TOGETHER=1 adds the host\'s native New Game holding the guest\'s Continue/Load until the guest starts its own; TITLEFLOW_RELEASE=lab-continue|lab-any keeps the lab-verb release.'),
    'titleboot': ('auto_load', 'Separate B9/B10 acceptance for named-save startup (auto_load with pinned ESaveGameType/slot and process-read place evidence on a disposable two-checkpoint set), boot-logo skip (native skip receipt on apply-on with an apply-off control), and private-room wake (reusing normal terminal room-entry pad staging and verifying an explicit pinned room ID matching live roomexit_state, the exact 0x2c57350 room record with its +0xa8 wake bit and private-room mode 1 state, and a real wake-bit/mode/UI side effect; an already-awake active room is recorded as idempotent with the missing prerequisite and no write); independent of synchronized New Game and titleflow_smoke.py.'),
    # The backlog smokes (2026-11-29): features of docs/status/features.toml with next = live-test that had no smoke. Each is a
    # group_live.Live script (BACKLOG_SMOKES below); the text is what it proves (README "Backlog smokes").
    'groupscan': ('group_scan', 'A scans near BTs and lost cargo: B logs the scan with the counts and holds HUD marks for 20 s.'),
    'groupfootpaths': ('group_footpaths', 'A walks a route repeatedly: the path reaches the server and B receives and draws it.'),
    'groupvoidouts': ('group_voidouts', 'A voidout in one game: the crater at the same place in the other, the player named in its info log.'),
    'grouptogether': ('group_together', 'A hand-in with the helper within 30 m: the server credits the helper once, his game logs it.'),
    'travel': ('travel', 'With travel=everyone A goes to B by the P page: on the ground near B, B told, a second try refused in the cooldown.'),
    'buildsocial': ('build_social', 'A received structure shows its builder and likes; B\'s like reaches A.'),
    'playermap': ('player_map', 'The map\'s player list holds the other player at his place and follows his moves (stand-ins make the crowd).'),
    'playerhud': ('player_hud', 'A far player listed on the map gets a HUD marker, pinned to the edge off screen, gone when he is drawn as a body.'),
    'playerstats': ('player_stats', 'Deliveries, builds and walking counted by the server match what the porters did and the Players pages show.'),
    'routepub': ('route', 'K records a line, the challenge is published to the server and chosen, the run is checked and counted on the board.'),
    'serverrules': ('online_server', 'Public rules: B\'s ladder appears after the host accepts, B withdraws it, the host removes all of B\'s builds.'),
    'dashboard': ('online_server', 'A browser token opens the dashboard pages; its players, structures and events match the games and the server.'),
    'bugmarks': ('online_server', 'F2 in several games leaves marks in each log and diagnostics that diag_report.py --align lines up.'),
    'playerkeys': ('online_server', 'On player keys with a short ticket lifetime the game signs in again and still receives a structure.'),
    'crowd': ('others', 'Stand-in players around two real games: every one drawn with its name, no game stops, group features used at once.'),
    'bodyrecover': ('others', 'Another player\'s body that fails to be placed or made comes back by itself: the lab verbs failplace and failcreate take it away, the status says it is missing, it is shown again after 5 s of played time, once in the log, and not while the game is paused.'),
    'gameservice': ('game_service', 'Both games sign in to a stand-in for the game\'s own online service, under the proxy\'s list of calls; a generator the host builds is uploaded there once, stands once in the visitor\'s game under the id it got, and nothing is uploaded for the copy; taken down, it is gone in both; the group\'s server hears no call of a game.'),
    'gazerhp': ('group_gazer_health', 'A gazer one player hurt (lab gazerhp hurt 30) loses the same share of life in the other player\'s game, never raised back, not counted twice with group_gazer_authority, unchanged with group_gazer_health off.'),
    'ownlook': ('keep_own_look', 'A joiner\'s own glasses, cap, suit colour and worn head items are put back after a start from another player\'s save (the launcher\'s look_player and look_from_other), read back from the inventory in memory; the control with keep_own_look off leaves the save\'s look.'),
    'smooth': ('self_character', 'Players drawn as other characters move in every frame the copy draws: the own character, its backpack and cases against Sam, the other player\'s against the frames; Sam\'s own backpack stays hidden. Counted from memory thousands of times a second; fewer than 40 frames a second fails as too slow to tell.'),
    'collide': ('others_collision', 'The capsule on the other body holds the keeper height (no Climb), fails to let the porter climb or pass through, and leaves no capsule behind when the body goes.'),
    'soundsync': ('others_sound_apply', 'Two copies 6 m apart with others_sound_apply on and others_voice_apply off: s0 walks on open ground while s1 stands still; s0 observes and sends proven seeded footstep/foley sounds, s1 mirrors the exact matched event(s) with zero echo and zero unapproved IDs, both run a read-only voice census, and s1 stops playing when s0 moves past 100 m.'),
    'held': ('others_held_apply', 'Receiver-only: the sender draws the anti-BT handgun with the exact weapon-wheel pad; the receiver logs the HELD transport readback and makes/hangs the film prop; held_read.py must name the exact film-prop path on MTP_R_Hand_a with a small local offset, the apply-off copy must draw none yet log the would-draw line, and moving the sender away must remove the prop. A tool with no film prop is reported exactly, never substituted.'),
    'throwprops': ('throw_props_apply', 'Two copies with shot_sync and throw_send on and throw_props_apply on the receiver only: the wheel held key is first proved to reach the game (a WeaponSelector UI line, after a resting porter is stood up), then all eight wheel directions are scanned on the grenade page first and a known supported grenade or multi-rod must give the held/storyplay exact HELD readback; a fresh THROWSEND sender receipt and THROWS receiver receipt must arrive; the receiver bounded THROWPROPS counters must show placement and cleanup within Manager::MaxProps with no failed/lost/unsupported/bad-owner increment; a read of the sender body on the receiver holds no attached film prop; and the apply-off control receives the wire yet has no THROWPROPS line. Unknown throwable setup is an explicit skip, never a substitute.'),
    'looks': ('others_looks', 'Two copies wearing two distinct equipped cap/glasses colours exchange looks and apply distinct, persistent receiver head-item values without memory mutation; a missing or identical accessory setup is reported as a read-only census and a skip.'),
    'gearlooks': ('others_gearlooks', 'Two copies with others_gearlooks on (apply off by default): bounded passive inventory/reference comparison of worn gear ArtParts variations, receiver resourcesOf pools, live shader variables and BB inside vs bottom light tables, plus guarded opt-in (GEARLOOKS_APPLY=1) receiver verification of ArtParts variations and internal LightColor/LightIntensity with exact missing input/baseline reporting when physical stress change cannot be verified.'),
    'catchfeed': ('catch_feed', 'One cold copy with the catcher notify feed on: the hook installs live, a real catcher '
                 'spawn, the game\'s own hematic defeat and the following gone reach the feed as edges, and the force-off '
                 'plus end reason are recorded for the never-yet-seen annihilation notify. The copy is god-moded; the '
                 'annihilation absence is a skip, never a failure.'),
    # F5: the game's native garage, not a mod feature; puppet_probe is the config key the recipe's lab drives need.
    'garagenative': ('puppet_probe', 'One cold ep3-28h copy at Lake Knot: the terminal Garage row opens the Vehicle sub-page. With no GARAGE_NATIVE_STORE_LABEL it is bounded read-only discovery (the rows it saw are recorded and the run is a documented skip); with the store and retrieve labels it selects only exact rows and passes only when the lift -> storing and storing -> lift garage_accept receipts both name the same truck.'),
}
# Smokes written on group_live.Live for the live-proof backlog (backlog.json): plan() adds group_live's shared setup to theirs.
BACKLOG_SMOKES = {'groupscan', 'groupfootpaths', 'groupvoidouts', 'grouptogether', 'travel', 'buildsocial', 'playermap', 'playerhud',
                  'playerstats', 'routepub', 'serverrules', 'dashboard', 'bugmarks', 'playerkeys', 'crowd', 'collide', 'soundsync'}
# Smokes that take a picture for the record (never judged: no check reads it).
RECORD_SHOTS = {'smooth', 'handprompt', 'vehicles2', 'lockers', 'bosses', 'hostile', 'cutvote', 'muleapply', 'settingmatch', 'titleflow', 'jobmatch'}   # titleflow: how bright the title is, not what is in the picture. lockers: only in its LOCKER_DISCOVER=1 mode
GROUP_BATCH = {'gameservice', 'smooth', 'gazerhp', 'bodyrecover', 'ownlook', 'held', 'throwprops', 'settingmatch', 'shelfmoves', 'orderhide', 'fights2', 'wasted', 'contracts', 'groupextras', 'groupload', 'bosses', 'jobconvoy', 'jobmatch', 'convoytraps', 'mulesam', 'cutvote', 'caseledger', 'storyledger', 'storyfacts', 'ledgerstorage', 'ledgerdeath', 'voidoutcargo', 'handprompt', 'ledgerplaces', 'ordertimers', 'looks', 'gearlooks', 'lostsource', 'mulesteal', 'joinercargo', 'muleapply'}
# Save baselines other than ep3-28h (savebase.py arguments after the slot). bosses: candidate checkpoints of the `full` baseline,
# tried in turn (BOSSES_SAVE, comma-separated, at most three): quicksave21 (order 68, the black-screen checkpoint
# between Port Knot's terminal and the beach), then quicksave22 (order 69, M650Beach) with the walk-forward trigger.
# BOSSES_MAP=1 and BOSSES_REPLAY=CODE use the private room's Boss Battle replays instead (group_boss_replays): a `full` baseline
# checkpoint at a facility, BOSSES_ROOM_SAVE (default autosave6: after the story, inside the distribution centre
# west of Capital Knot City, beside its terminal; every boss beaten, so every Boss Battle row is open).
# Since 2026-12-08 the default run is the replay of the first catcher (code 287); the campaign search is BOSSES_CAMPAIGN=1
# (it never found a fight: all seven runs since 2026-11-23 failed boss_battle_both).
BOSSES_DEFAULT_REPLAY = '287'
def bosses_baseline(env=os.environ):
    if env.get('BOSSES_CAMPAIGN') != '1' or env.get('BOSSES_MAP') == '1' or env.get('BOSSES_REPLAY'):
        return 'full --only ' + env.get('BOSSES_ROOM_SAVE', 'autosave6')
    return 'full --only ' + env.get('BOSSES_SAVE', 'quicksave21,quicksave22')
BASELINES = {'bosses': bosses_baseline(), 'storyledger': 'ep1 --only autosave1', 'cutvote': 'ep1 --only autosave1',
             'deliver': 'story-20-order14-split --per-slot', 'ordergate': 'story-20-order14-split --per-slot',
             'titleboot': 'full --only autosave6,manualsave0'}


def config_keys(source):
    """Keys of the actual C++ parser's unknown-key guard, not guesses from prose."""
    match = re.search(r'std::set<std::string>\s*\{([^}]+)\}\.count\(kv.first\)', source)
    if not match:
        raise ValueError('cannot locate config.cpp unknown-key guard')
    return set(re.findall(r'"(\w+)"', match[1]))


_SOURCE_LINES = {}


def _segment(source, node):
    """ast.get_source_segment without re-splitting the whole source for every node (it did, ~0.9 s per plan)."""
    lines = _SOURCE_LINES.get(source)
    if lines is None:
        lines = _SOURCE_LINES[source] = ast._splitlines_no_ff(source)
    try:
        lineno, end_lineno = node.lineno - 1, node.end_lineno - 1
        col, end_col = node.col_offset, node.end_col_offset
    except AttributeError:
        return None
    if end_lineno is None or end_col is None:
        return None
    if end_lineno == lineno:
        return lines[lineno].encode()[col:end_col].decode()
    first = lines[lineno].encode()[col:].decode()
    last = lines[end_lineno].encode()[:end_col].decode()
    return ''.join([first, *lines[lineno + 1:end_lineno], last])


def plan(name, source):
    shared = Path(__file__).with_name('group_play_smoke.py')
    if name in {'deathphoto', 'spectate', 'pullfree', 'together', 'groupcarry', 'hostile'}:
        source += '\n' + shared.read_text()
    tree = ast.parse(source)
    keys = set()
    commands = []
    checks = []
    optional = []
    skips = []
    configuration = []
    stages = []
    soft = []
    nodes = [(n, source) for n in ast.walk(tree)]
    if name in GROUP_BATCH or name in BACKLOG_SMOKES:
        # The shared setup is part of these plans and the config-key preflight.
        shared = Path(__file__).with_name('group_live.py').read_text()
        nodes += [(n, shared) for n in ast.walk(ast.parse(shared))]
    for node, node_source in nodes:
        if isinstance(node, ast.Call):
            if isinstance(node.func, ast.Attribute) and isinstance(node.func.value, ast.Name) and node.func.value.id == 'c' and node.func.attr == 'update':
                keys.update(k.arg for k in node.keywords if k.arg)
                configuration.append(ast.unparse(node))
            if (isinstance(node.func, ast.Name) and node.func.id == 'ds') or (isinstance(node.func, ast.Attribute) and node.func.attr == 'ds'):
                commands.append(_segment(node_source, node))
            if ((isinstance(node.func, ast.Name) and node.func.id == 'check') or (isinstance(node.func, ast.Attribute) and node.func.attr in ('check', 'require'))) and node.args:
                checks.append(ast.unparse(node.args[0]))
            if isinstance(node.func, ast.Name) and node.func.id == 'judge' and node.args:
                optional.append(ast.unparse(node.args[0]))   # counted only when the smoke's option says so
            if isinstance(node.func, ast.Attribute) and isinstance(node.func.value, ast.Name) and node.func.value.id == 'live':
                if node.func.attr in ('http', 'gateway', 'reader'):
                    commands.append(ast.unparse(node))
                if node.func.attr == 'require' and node.args:
                    checks.append(ast.unparse(node.args[0]))
                    if any(k.arg == 'essential' and isinstance(k.value, ast.Constant) and k.value.value is False for k in node.keywords):
                        soft.append(ast.unparse(node.args[0]))
                if node.func.attr == 'run_stages' and node.args and isinstance(node.args[0], (ast.List, ast.Tuple)):
                    stages.extend(e.elts[0].value for e in node.args[0].elts
                                  if isinstance(e, ast.Tuple) and e.elts and isinstance(e.elts[0], ast.Constant))
                if node.func.attr == 'stage' and node.args and isinstance(node.args[0], ast.Constant):
                    stages.append(node.args[0].value)
                if node.func.attr == 'optional' and node.args:
                    optional.append(ast.unparse(node.args[0]))
                if node.func.attr == 'skip' and node.args:
                    skips.append(ast.unparse(node))
        if isinstance(node, ast.Assign):
            for target in node.targets:
                if isinstance(target, ast.Subscript) and isinstance(target.value, ast.Name) and target.value.id == 'c' and isinstance(target.slice, ast.Constant) and isinstance(target.slice.value, str):
                    keys.add(target.slice.value)
    # Extra dicts passed to configure (lostcargo) are not c.update keyword arguments.
    keys.add(FEATURES[name][0])
    return dict(feature=name, baseline=BASELINES.get(name, 'ep3-28h'), proves=FEATURES[name][1], config_keys=sorted(keys),
                configuration=configuration, commands=commands, assertions=checks, optional_assertions=optional,
                skips=skips, live_verified=False, stages=list(dict.fromkeys(stages)), soft_requires=soft,
                ending=['stop recorded games', 'stop run helper', 'restore configs', 'check current crash records',
                        'compare saves', 'verify both slots', 'restore ep1'])


def entry(name, description, source_path, extra=None):
    """extra: a game-free callable whose dict is added to the --dry plan (a smoke's optional mode, from its environment)."""
    parser = argparse.ArgumentParser(description=description,
        epilog='Requires the kit settings (dsconfig.py) and the mod checkout (DS_MOD, else the one this kit is in). --dry/--plan is game-free and needs neither.')
    parser.add_argument('tag', nargs='?', help='fresh evidence tag (letters, digits, underscore, dash)')
    parser.add_argument('--dry', '--plan', action='store_true', dest='dry', help='print the symbolic scenario/config plan; no slot, game, Windows or session access')
    parser.add_argument('--warm', action='store_true', help='attach to the warm session (dskit warm up) instead of setup and '
                        'launch; no standard ending (dskit warm down makes it). Also DSKIT_WARM=1.')
    parser.add_argument('--from', dest='from_stage', metavar='STAGE', help='warm only: rerun from STAGE; the earlier stages '
                        'keep their values from the last report of this smoke in the warm session')
    parser.add_argument('--soft', action='store_true', help='a failed non-essential require is recorded and the run goes on '
                        '(DSKIT_SOFT=1; the default in a warm run)')
    parser.add_argument('--strict', action='store_true', help='every require stops the run (DSKIT_SOFT=0; the default in a cold run)')
    args = parser.parse_args()
    if args.tag and not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9_-]{0,63}', args.tag):
        parser.error('tag must be 1..64 letters, digits, underscores or dashes, starting with a letter or digit')
    warm = args.warm or os.environ.get('DSKIT_WARM') == '1'
    if args.from_stage and not warm:
        parser.error('--from needs --warm: a cold run stops the games at its end, so there is nothing to resume')
    if args.soft and args.strict:
        parser.error('--soft or --strict, not both')
    soft = {'1': True, '0': False}.get(os.environ.get('DSKIT_SOFT', ''))
    OPTIONS.update(warm=warm, from_stage=args.from_stage, soft=True if args.soft else False if args.strict else soft)
    if args.dry:
        result = plan(name, Path(source_path).read_text())
        result.update(extra() if extra else {})
        import fast
        if fast.enabled():   # DSKIT_FAST=1: what the run adds and which of its waits get shorter
            result['fast_timers'] = dict(fast.record(name), refused=fast.refusal(name))
        if args.from_stage and result['stages'] and args.from_stage not in result['stages']:
            parser.error(f"--from {args.from_stage}: this smoke's stages are {', '.join(result['stages'])}")
        if warm:
            result['warm'] = warm_plan(result, args.from_stage)
        print(json.dumps(result, indent=2))
        raise SystemExit(0)
    if not args.tag:
        parser.error('TAG is required for a live smoke')
    if warm and not os.environ.get('DSKIT_WARM_SESSION'):
        parser.error('--warm runs through dskit (`dskit smoke NAME TAG --warm`): it checks the warm session and holds its use lock')
    # Existing scenarios use argv[1] for the tag.
    sys.argv[:] = [sys.argv[0], args.tag]
    def interrupted(signum, frame):
        raise SystemExit(f'smoke interrupted by signal {signum}')
    signal.signal(signal.SIGTERM, interrupted)
    signal.signal(signal.SIGINT, interrupted)


def warm_plan(result, from_stage=None):
    """What a warm run of this plan does instead of setup/launch and the standard ending (game-free)."""
    stages = result['stages']
    start = stages.index(from_stage) if from_stage in stages else 0
    return dict(
        attach='the warm session (dskit warm up): its server, games, configs and baseline; no savebase, no launch',
        refuses=['config keys or values the session does not have (dskit warm relaunch --for NAME)', 'another baseline',
                 'other server arguments or rankings', 'a smoke that launches the games itself or seeds before launch'],
        reset='reset_to_world: Esc out of menus to gameplay, settle' + (' (skipped: resuming)' if start else ''),
        run_stages=stages[start:], kept_from_last_report=stages[:start],
        soft=sorted(set(result['soft_requires'])),
        ending=['between smokes: both games alive', 'no fault records',
                'the standard ending only at dskit warm down (or the idle timeout)'])


def parallel(actions):
    """Run the callables at once (threads: each one waits on a subprocess); results in order, the first error raised."""
    actions = list(actions)
    if len(actions) < 2 or os.environ.get('DSKIT_SERIAL') == '1':
        return [a() for a in actions]
    with ThreadPoolExecutor(len(actions)) as pool:
        futures = [pool.submit(a) for a in actions]
        return [f.result() for f in futures]


def serial(actions):
    """Run the callables one after another: the isolation fallback's order (both scans are heavy and share memory)."""
    return [a() for a in actions]


class Runtime:
    warm, relaunching = None, False   # a cold run unless __init__ (or warm.py) says otherwise
    slots = (0, 1)                    # the copies of the run (trio.py: (0, 1, 2)); pairs by default

    @staticmethod
    def config(original):
        config = json.loads(original)
        conflicts = {'peer', 'role', 'peer_slot', 'bind', 'partner', 'join_at_host',
                     'online_server', 'server_world', 'strand_token', 'parked_vehicles',
                     'gestures', 'handover_key', 'route', 'route_record_key', 'test_mode',
                     'story_resync', 'partner_marker', 'host_fights', 'join_fights'}
        return {k: v for k, v in config.items()
                if k not in conflicts and not k.startswith(('share_', 'group_'))}

    def __init__(self, name, base, notes, ds, tools, mod, lab, helper_run, warm=None, keys=None, slots=None):
        """warm: a warm session (warm.py): its games are attached, never launched or stopped by this smoke, and the
        standard ending is the session's (cleanup() makes the between-smokes check). keys: the config keys needed when
        NAME is not a feature smoke (the warm session itself)."""
        self.name, self.base = name, base
        self.notes, self.cwd, self.tools, self.mod, self.lab = notes, ds, tools, mod, lab
        self.ev = Path(notes + '-live')
        self.active, self.started, self.helpers = {}, [], []
        self.ending = {}   # what a failed stop printed (a smoke puts it in its report)
        self.warm, self.relaunching = warm, False
        if slots is not None:
            self.slots = tuple(slots)
        if warm is None and helper_run.exists():
            raise RuntimeError('helper run directory used before: ' + str(helper_run))
        for suffix in ('', 'a', 'b', 'c'):
            for slot in self.slots:
                if self.runfile(slot, base + suffix).exists():
                    raise RuntimeError('tag used before: ' + str(self.runfile(slot, base + suffix)))
        if keys is None:
            keys = plan(name, (tools / (name + '_smoke.py')).read_text())['config_keys']
        import fast
        if fast.enabled():   # DSKIT_FAST=1: ds.py puts the switch in every launched copy's mod.json
            keys = set(keys) | {fast.KEY}
        missing = set(keys) - config_keys((mod / 'mod/config.cpp').read_text())
        if missing:
            raise RuntimeError('mod checkout is missing config keys (integrate feature first): ' + ', '.join(sorted(missing)))
        if not (mod / 'world/build/openstrand-server.exe').is_file():
            raise RuntimeError('build world/build/openstrand-server.exe in DS_MOD first')

    def runfile(self, slot, tag):
        return self.ev / (f'run-{tag}.json' if slot == 0 else f'run-{tag}-s{slot}.json')

    def run(self, slot):
        return json.loads(self.runfile(slot, self.active[slot]).read_text())

    def ds(self, slot, tag, *args, timeout=600):
        if args[0] == 'launch':
            if self.warm is not None and not self.relaunching:
                raise RuntimeError('a warm session\'s games are launched by dskit warm up/relaunch, never by a smoke: '
                                   'run this smoke (or this mode of it) without --warm')
            if self.runfile(slot, tag).exists():
                raise RuntimeError('tag used before: ' + str(self.runfile(slot, tag)))
            self.active[slot] = tag
            self.started.append((slot, tag))  # launch may write identity and then fail
        else:
            tag = self.active.get(slot, tag)
        result = smokelib.ds_process(slot, tag, *args, timeout=timeout, tools=self.tools, cwd=self.cwd, env=self.peer_env(slot))
        text = (result.stdout + result.stderr).strip()
        if result.returncode:
            raise RuntimeError(f'ds s{slot} {args[0]} failed ({result.returncode}): {text[-500:]}')
        return text

    def others(self, slot):
        return [s for s in self.slots if s != slot]

    def peer_env(self, slot):
        """ds.py's peers of SLOT: nothing for the pair (it pairs slot ^ 1 itself), DS_PEERS for any other set of copies."""
        return {} if tuple(self.slots) == (0, 1) else {'DS_PEERS': ','.join(map(str, self.others(slot)))}

    def spawn(self, args, seeded=False, **kwargs):
        run = Path(kwargs['cwd'])
        # A server's world file must be fresh, too. No previous helper is adopted. SEEDED: the caller put a test save's
        # world there on purpose (trio up from a baseline with server-world.json).
        if (run / 'world.json').exists() and not seeded:
            raise RuntimeError('helper run directory used before: ' + str(run))
        import fast
        if fast.enabled():   # DSKIT_FAST=1: every openstrand-server this smoke starts runs its test-only fast timers
            args = fast.with_flag(args)
        child = subprocess.Popen(args, **kwargs)
        self.helpers.append((child, run / 'openstrand-server.exe'))
        return child

    def reader(self, slot, reader, *args, timeout=90):
        target = subprocess.check_output(['wslpath', '-w', str(self.tools / reader)], text=True).strip()
        result = subprocess.run([*__import__('kitenv').WINPY, target, str(self.run(slot)['pid']), *map(str, args)],
                                capture_output=True, text=True, timeout=timeout)
        if result.returncode:
            raise RuntimeError(f'{reader} failed: {result.stderr[-500:]}')
        return json.loads(result.stdout)

    def cleanup(self, mods, originals, check):
        """Attempt every ending check even when an earlier stop/restore fails. Independent parts run at once (the two
        slots' identity-checked stops; the real-save compare with its settle wait beside both slots' verify and ep1
        restore); the source and real-save scans happen once after the stops, never inside both concurrent stops. The
        checks are reported in the same order as before. In a warm run: only the between-smokes check (warm down ends it)."""
        if self.warm is not None:
            return self.between(check)
        results = {}
        def attempt(name, action):
            try:
                results[name] = bool(action())
            except Exception:
                results[name] = False
        order = []
        stops = {}
        for slot, tag in reversed(self.started):
            if self.runfile(slot, tag).exists():
                order.append(f'stop_s{slot}_{tag}')
                stops.setdefault(slot, []).append(tag)
        def stop_slot(slot):
            for tag in stops[slot]:   # the newest launch first; another slot's at the same time
                # Identity-checked only: the grouped source verification and the real-save compare below run once,
                # after every copy has stopped, instead of a full scan inside each concurrent stop (Errno 12).
                attempt(f'stop_s{slot}_{tag}', lambda tag=tag: self.stop(slot, tag, verify=False))
        parallel([lambda slot=slot: stop_slot(slot) for slot in stops])
        for child, executable in self.helpers:
            def stop_helper(child=child, executable=executable):
                if child.poll() is not None:
                    return True
                path = subprocess.check_output(['wslpath', '-w', str(executable)], text=True).strip().replace("'", "''")
                # Unique fresh directory; exact image path, never a name-wide kill.
                script = f"Get-Process openstrand-server -ErrorAction SilentlyContinue | Where-Object {{ $_.Path -eq '{path}' }} | Stop-Process -Force -ErrorAction Stop"
                return subprocess.run(['powershell.exe', '-NoProfile', '-Command', script], capture_output=True, timeout=60).returncode == 0
            order.append('helper_stopped'); attempt('helper_stopped', stop_helper)
        for slot, (path, original) in enumerate(zip(mods, originals)):
            def restore(path=path, original=original):
                temp = path.with_suffix('.tmp'); temp.write_text(original); temp.replace(path); return True
            order.append(f'config_restored_s{slot}'); attempt(f'config_restored_s{slot}', restore)
        for slot in self.slots:
            order.append(f'no_fault_records_s{slot}')
            attempt(f'no_fault_records_s{slot}', lambda slot=slot: self.no_faults(slot, self.started))
        def saves():
            r = subprocess.run(['python3', '-B', 'snapshot_saves.py', '--compare', self.notes + '-save-before.json',
                 '--settle-seconds', os.environ.get('DSKIT_SETTLE', '0')], cwd=self.cwd, capture_output=True, text=True, timeout=180)
            return r.returncode == 0 and json.loads(r.stdout).get('changes') == []
        def verify(arguments, evidence_key):
            try:
                result = subprocess.run(['python3', '-B', 'prepare_instances.py', *arguments],
                                        cwd=self.cwd, capture_output=True, text=True, timeout=120)
            except subprocess.TimeoutExpired:
                self.ending[evidence_key] = 'isolation verification timed out after 120 s'
                return False
            except OSError as error:
                self.ending[evidence_key] = str(error)[-500:]
                return False
            if result.returncode:
                self.ending[evidence_key] = (result.stderr or result.stdout).strip()[-500:]
            return result.returncode == 0
        import epiccopy
        kit = [slot for slot in self.slots if not epiccopy.is_store_copy(slot)]   # a store's copy is no kit copy: nothing to verify
        for slot in self.slots:
            if slot not in kit: self.ending[f'verify_s{slot}'] = 'a store copy (DS_EPIC_SLOT/DS_XBOX_SLOT): not a kit copy, not verified'
        def verify_slot(slot):
            if slot not in kit: return True
            peers = [a for s in self.others(slot) if s in kit for a in ('--peer-instance', str(self.lab / f's{s}'))]
            return verify(['--verify', str(self.lab / f's{slot}'), *peers], f'verify_s{slot}')
        def ep1(slot):
            return subprocess.run(['python3', str(self.tools / 'savebase.py'), f's{slot}', 'ep1'], capture_output=True, timeout=120).returncode == 0
        def slots():   # both verifies, then both restores (a verify reads its peer's folder)
            group = [a for slot in kit for a in ('--verify-group', str(self.lab / f's{slot}'))]
            if len(kit) > 1 and verify(group, 'verify_group'):
                results.update({f'verify_s{slot}': True for slot in self.slots})
            else:
                # One at a time: two concurrent full source scans can fail together under memory pressure. In the
                # F1 turnpark run both verifies came back false while the saves were unchanged and the copies were
                # sound; the scans, not isolation, were the failure. Serial keeps a real difference attributable.
                serial([lambda slot=slot: attempt(f'verify_s{slot}', lambda: verify_slot(slot)) for slot in self.slots])
            parallel([lambda slot=slot: attempt(f'ep1_restored_s{slot}', lambda: ep1(slot)) for slot in self.slots])
        order += ['saves_unchanged'] + [f'{n}_s{s}' for s in self.slots for n in ('verify', 'ep1_restored')]
        parallel([lambda: attempt('saves_unchanged', saves), slots])
        crashed = any(name.startswith('no_fault_records_') and not good for name, good in results.items())
        for _, executable in self.helpers:
            trace = executable.parent / 'calls.log'
            if crashed and trace.exists():
                # A game can crash reading an answer (ds.exe+0x19e6052, its JSON reader): the calls up to then stay beside the server.
                kept = trace.with_name('calls-crash.log')
                attempt('trace_kept', lambda trace=trace, kept=kept: trace.replace(kept))
                if results['trace_kept']:
                    self.ending['trace_kept'] = str(kept)
            order.append('trace_deleted')
            attempt('trace_deleted', lambda trace=trace: self._delete_trace(trace))
        for name in dict.fromkeys(order):
            check(name, results.get(name, False))

    def stop(self, slot, tag, verify=True):
        """Stop one launched copy by identity. verify=False keeps only the identity-checked stop and leaves the source
        and real-save scans to cleanup()'s grouped ending; a standalone caller (verify=True, the default) runs them
        in the stop, as ds.py stop always has."""
        command = ['python3', '-B', str(self.tools / 'ds.py'), str(slot), tag, 'stop']
        if not verify:
            command.append('--defer-verification')
        result = subprocess.run(command, capture_output=True, text=True, cwd=self.cwd, timeout=180)
        if result.returncode:
            self.ending[f'stop_s{slot}_{tag}'] = (result.stdout + result.stderr).strip()[-400:]
        return result.returncode == 0

    def no_faults(self, slot, launches):
        for started_slot, tag in launches:
            if started_slot != slot:
                continue
            r = json.loads(self.runfile(slot, tag).read_text())
            folder = Path(r['instance']) if r.get('store') in ('epic', 'xbox') else self.lab / f's{slot}'   # a store copy's data folder
            path = folder / 'redirect-data' / f"crash-{r['pid']}-{r['created']:016x}.log"
            # Include every launch, even one followed by a successful restart.
            if not path.exists() or re.search(r'^(CRASH|HANG)\b', path.read_bytes().decode('utf-16-le', 'replace').lstrip('\ufeff'), re.M):
                return False
        return True

    def process_alive(self, slot, tag, tries=3):
        """Windows' answer for the recorded process (ds.py alive: pid, creation time and image), asked again when it
        could not be asked or the call failed (warm_alive_s1 false for a game that was running and stopped
        normally at warm down), then tasklist by pid. Never a command to the mod, which may not tick on a load."""
        for attempt in range(tries):
            try:
                answer = self.ds(slot, tag, 'alive', timeout=60)
                if answer in ('True', 'False'):
                    return answer == 'True'
            except Exception:
                pass
            if attempt + 1 < tries:
                time.sleep(5)
        try:
            pid = self.run(slot)['pid'] if self.active.get(slot) == tag else json.loads(self.runfile(slot, tag).read_text())['pid']
            result = subprocess.run(['python3', '-c', f'import winproc; print(winproc.running({int(pid)}))'], cwd=self.cwd,
                                    capture_output=True, text=True, timeout=60)
            return result.stdout.strip() == 'True'
        except Exception:
            return False

    def between(self, check):
        """A warm run's end: both games still answer and wrote no fault record. Nothing is stopped or restored."""
        results = {}
        def one(slot):
            tag = self.active[slot]
            results[f'warm_alive_s{slot}'] = self.process_alive(slot, tag)
            try:
                results[f'warm_no_fault_records_s{slot}'] = self.no_faults(slot, [(slot, tag)])
            except Exception:
                results[f'warm_no_fault_records_s{slot}'] = False
        parallel([lambda slot=slot: one(slot) for slot in self.slots])
        for name in [f'{n}_s{s}' for s in self.slots for n in ('warm_alive', 'warm_no_fault_records')]:
            check(name, results[name])
        self.ending['warm'] = 'between-smokes check only: the standard ending runs at dskit warm down (or the idle timeout)'

    @staticmethod
    def _delete_trace(path):
        path.unlink(missing_ok=True)
        return True
