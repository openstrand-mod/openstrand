#!/usr/bin/env python3
"""Story bosses together (group_bosses): both copies in the same BT story boss, one owner and one visitor, each hit
applied once in both games. Three modes. The default is the replay of the first catcher (BOSSES_REPLAY=287, mode 3):
since 2026-12-08 (lo-smokes), when the campaign search, the default before, had failed all seven of its runs since
2026-11-23 (no candidate loads a boss fight: the beach's M650Beach, never BossBattle) while replay 287 passed nine times.

1. Campaign (BOSSES_CAMPAIGN=1; a search, never passed). No baseline sits inside a BT boss for sure, so the smoke tries candidate checkpoints of the `full`
   baseline in turn, one launch of both copies each, and reports each one (`candidates`): pictures in the
   world and after the wait, the game-state bits by name, catchers, and whether the boss fight came. The first candidate
   with BossBattle and a catcher in both games goes on to the fight checks, with fact 12 clear (not a replay).
   Candidates (BOSSES_SAVE, comma-separated, at most three; default quicksave21,quicksave22):
   - quicksave21: game checkpoint at 71:24:27, order 68 (cryptobiote delivery to Capital Knot City's isolation ward) in
     progress, "Return to Capital Knot City", no place named, a black picture (written during a fade). It is the only
     checkpoint between the Port Knot terminal save (manualsave10, 70:58, order 67 done) and the beach (quicksave22).
   - quicksave22 (72:15:54) and quicksave0 (72:25:45): order 69 "Go to her Beach". They load with
     M650Beach set (quicksave0 also Cutscene and SystemPause) and no BossBattle or catcher in 120 s: the beach.
   Trigger when nothing comes in BOSSES_WAIT s (default 150): walk both toward s0's nearest catcher if there is one,
   else both forward for BOSSES_WALK_MS (default 8000) with W; then wait 90 s more.

2. Map (BOSSES_MAP=1): which Boss Battle menu code is which boss. s0 alone on BOSSES_ROOM_SAVE (default autosave6, a
   facility after the story); per code of BOSSES_MAP_CODES (commas and ranges, default 36-45: 31-35 are mapped; 150-157:
   287 octopus, 288 quad, 289 a golden BT with no catcher, 290 Game Over in 10 s, 291 whale; static notes put the
   ranking rows at 36-43; one launch each, at most sixteen, codes 31..63):
   `replaylog 1`, `replay 0`, `bosslife 1`, into the room (below), `replaycode CODE+256` (the game's own flag call
   first: the form that starts the replay) and, when no replay starts (fact 12) in 60 s, `replaycode CODE`. Then
   the replay's load: '<mouse> Resume Game' clicked (0.51, 0.866) while the UI says loading, Skip on a cutscene, until
   play; then the catchers read (retried while the boss is not up) and two pictures (`codeN`, `codeN-fight`).
   Reported per code (`map`): the REPLAY and BOSSLIFE lines, fact 12, the catcher types from memory, the kind name.
   BOSSES_PROBE=1 adds the boss probe (bossprobe_read.py) per code (`map[CODE].probes`): `actors` at 3 s and 10 s after
   the replay reached play (`at_s` the real offset; a code that started but never reached play is probed from its
   start), a `scan` of memory for entities within BOSSES_PROBE_SCAN m of the porter (default 150, 0 off) begun beside
   the 10 s one; `after_pad_hit` after BOSSES_PROBE_HIT's pad lines (`;`-separated; default two punches and an aimed
   shot attempt, PAD_HIT below: the pad does not aim at the boss; empty: none), `t30` at 30 s after play (the boss has
   attacked by then: Sam's blood is in every probe, `porter_blood`), and `after_hit` on a catcher boss after the mod's
   test hit `catcher 110` (the only hit the kit has that needs no aim). Each detailed body carries `boss_health` (the
   titan's damage component and state block, Higgs's actor fields, each damage component's first 0x200 bytes in hex).
   `probe_summary` keeps per probe the game states, the units of unknown kind, the top boss candidates, the boss
   health read (`bosses`) and Sam's blood; the full rows are in `probes`.
   BOSSES_SPAWNPROBE=1 adds the open-world spawner read (spawners_read.py, probe 2 of the mod repository's
   research/open-world-spawners.md) per code once the boss is up (or the wait for it ran out): `spawners` (--json) and,
   unless BOSSES_SPAWNPROBE_PATHS=0, `spawners_paths` (--json --paths, up to 240 s), each with a summary
   (`spawners_summary`, `spawners_paths_summary`: territories and loaded units, catcher types spawnable there, the
   whale or titan unit). The replays 289 (titan) and 298 (whale) are BOSSES_MAP_CODES=33,42 (they start as CODE+256).

3. Replay (the default, code 287; BOSSES_REPLAY=CODE another, group_boss_replays): both copies on BOSSES_ROOM_SAVE, into the room on both, then
   `replaycode CODE` on both (give CODE+256, as the map found), the load and Resume Game on both. Then the fight checks
   with fact 12 set (a replay), kind 110 catcher, 111 whale, 112 titan, 113 Higgs or 114 Cliff, and `group_bosses.replays` true in
   both. Higgs (row 34, code 290; or BOSSES_HIGGS=1) also sets `group_boss_higgs`, Cliff (rows 36-38, codes 292-294; or
   BOSSES_CLIFF=1) `group_boss_cliff`. A titan (its life on the damage component, no base component), Higgs or Cliff is hurt with the mod's `storybosshit 100+N` (the story-boss writer itself)
   instead of `catcher 100+N`; lives are read by group_features_read `boss` (titan as a catcher, Higgs as `higgs`, Cliff as `cliff`).
   Higgs and Cliff: the visitor's copy is frozen and keeps the owner's life (group_boss_mirror), so the visitor's hit is
   `bossstrike 500` (the game's hit path on the copy, caught and relayed; expected drop: the pinned attack's raw damage times
   damageScale(2)), and BOSSES_GODMODE (default 1 for these replays) writes lab_godmode so the boss's fire leaves both Sams up.
   BOSSES_STRIKE=1 (a catcher, the whale or the titan): the
   visitor's hit is `bossstrike 500` on its asleep copy too.
   BOSSES_DEFEAT=1 (Cliff or Higgs) adds the stage `defeat`: the owner's life to the floor (`storybosshit 200`), the visitor's
   relayed `bossstrike` as the blow (Higgs: per phase), then each game's own defeat read (AfterBeatBoss, Cliff's state 2,
   Higgs's phase 3) and the visitor's copy given its real defeat.

   BOSSES_APPLIER=1 (a Cliff or Higgs replay: BOSSES_REPLAY=292-294 or 290) is the A4 native applier scaling acceptance, instead
   of the `hits` stage: one hit of the boss's pinned attack (`bossstrike`: 0x47 Cliff, 0x104 Higgs) through the game's own hit
   path on the exact owner, read at the applier detour (`bossapplier`: attack, raw life damage, output, armed target) and as the
   owner's life drop. The native applier ignores the DamageInfo amount: the raw life damage is 505 (Cliff) and 1190 (Higgs)
   (game_offsets.md). With the replay's 2 players and `group_boss_scale` on, the drop must be raw*damageScale(2) (Cliff 505 ->
   336.67, Higgs 1190 -> 793.33) and must differ from the solo/disabled raw drop; BOSSES_APPLIER=control writes
   `group_boss_scale=false` and expects raw (the same numbers a solo fight gives). Never a health setter, never an attack id the
   mod did not pin. A structural mismatch (another attack or raw damage) fails before the scale comparison.

   BOSSES_APPLIER=solo is the one-player control the A4 row still needs: the applier acceptance with only s0 in the fight
   (the replay is started on s0 alone; s1 stays in the private room, so s0's group report has one player and no visitor).
   The mod's `damageScale(1)` is 1.0, so the scale must stay unarmed (`applier_scale_not_armed`), the detour receipt must
   say `target unarmed ... unchanged` with factor 1.0, and the owner's life drop must be the raw native damage (Cliff
   505, Higgs 1190) - the same numbers a solo campaign fight gives. A `BOSSMIRROR ... damage scale` line, a matched
   target or any scaled output fails the control.

   BOSSES_WARRIORS=1 (map mode, one copy; BOSSES_MAP_CODES defaults to 36, Cliff WW1) runs the mod's live acceptance
   sequence for `humaninv`, `warriorat N X Y Z [0xRESOURCE]` and `warriorrelease` (game_offsets.md "Human inventory and
   warrior reinforcement commands"), each a named step of `map[CODE].warriors.steps` with its log lines: warriors-world
   (`humaninv`, `missioncheck 20615`, `missioncheck 25320`, `warriorat 1 X Y Z` BOSSES_WARRIORS_M m (10) east of the
   porter: refused before the native request), warriors-replay (room, figures, the code, a controllable battlefield),
   warriors-inventory (the MuleType 4 resource: address, body data, free slots; none is a finding), warriors-spawn
   (`warriorat 1 X Y Z 0xRESOURCE`: a clean refusal or one new id, its actor line, BOSSES_WARRIORS_OBSERVE s (30) alive
   with no fault record, pictures at 3 s and 20 s), warriors-release (`warriorrelease`, the id gone), once more for slot
   reuse (warriors-spawn-again, warriors-release-again), warriors-end (the pause menu's quit, BOSSES_ARENAKEEP_QUIT,
   then `humaninv`: what unloaded). `warriors_route` passes with no crash or fault record, the world's refusal clean
   and every later step done or refused cleanly; `findings` says which of spawn and release worked. A failure stores
   `log_tail` (the last 60 SPAWN/HUMAN/WARRIOR/REPLAY lines). Not live verified.

   BOSSES_WARRIORS=world (map mode, one copy, code 36; mod feature warriors2, game_offsets.md "Warriors in the open world")
   is the open-world sequence, each a named step of `map[CODE].warriors.steps`: warriors-world, warriors-replay and
   warriors-inventory as above; warriors-keep (`warriorkeep [0xRESOURCE]`: a `references N -> N+1` line per object and
   `warriorkeep ready`; `warriorkept`: intact, the held body; no owned warrior, `warriorrelease` if any);
   warriors-exit-replay (the pause menu's quit, BOSSES_ARENAKEEP_QUIT, each key step with its UI line and picture; at
   the title the Load Game of BOSSES_STORYLOAD_SAVE, default the jobs smokes' own save, as arenakeep's storyload route
   takes it: the title's first row loaded another world, where the camp's coordinates left the porter hanging
   over mountains); storyload-landed (from a landing in the room also storyload-room-settled and storyload-request),
   roomexit-world and roomexit-fact12-zero; warriors-landed (the porter at the save's known place and height);
   BOSSES_WARRIORS_EXIT=first is the old way (the title's first row, then the room exit's own stages
   roomexit-room-settled, roomexit-request, roomexit-world and roomexit-fact12-zero); warriors-ground (`puppet.ride
   goto` BOSSES_WARRIORS_AT, default 1370,216,150: the kit's MULE camp, the request needs a loaded patrol path; then
   the ground check porter_ground: a hanging porter fails the step); warriors-kept-world (`warriorkept`: unit and body stream as they are);
   warriors-restore (`warriorrestore`: `unit .. made from the kept resource`, then `warriorkept` every 5 s up to
   BOSSES_WARRIORS_BODY_WAIT s (120) for `body stream loaded`; not loaded is a finding); warriors-spawn-world
   (`warriorat 1 X Y Z` BOSSES_WARRIORS_M m from the porter: one id of kind 1 and no `bad state` line, or a clean
   refusal (a finding); 3 s later `warriorbody`, `humaninv`, BOSSES_WARRIORS_OBSERVE s (45) alive with no fault record,
   pictures at 3, 20 and 40 s; realization, the porter's blood and the warrior's actor-field lines are findings);
   warriors-cleanup (`warriorrelease`, `warriordrop`: `restored unit .. taken away` and a `given back` line per held
   object, `warriorkept` nothing kept), which runs after any failed step once `warriorkeep` was sent, where the porter
   then is. `warriors_world` passes with no crash or fault record and every step done or refused cleanly; `findings`
   says how far it got (kept, exited, restored, body_loaded, spawned, realized, released, dropped; `reached`). A failure
   stores `log_tail` (the last 80 SPAWN/HUMANINV/WARRIORBODY/ROOMEXIT/REPLAY lines). Not live verified.

   The far-fight watch of BOSSES_ARENAKEEP_ROUTE=roomexit / storyload (stage roomexit-observe) asks the mod's `bossstate`
   once (mod feature bossstate; an older mod does not answer and the watch is as it was): then `bossstate` at each sample
   (every catcher-unit actor's transform position, LOD, life/full, AI fields, the fight records, the porter's blood and
   destructibility), `bosshit BOSSES_FAR_HIT` (5; 0 none) after the watch and the life read again, and with
   BOSSES_FAR_KILL=1 `bosshit BOSSES_FAR_KILL_HIT` (25) to the mod's floor, BOSSES_FAR_KILL_WAIT s (30) watched, the
   route's `catcherat_end` only while a fight is still active (no active record before the end: `ended_by_the_game` in
   roomexit-end, no release required, kill_ends_fight true). BOSSES_FAR_NEAR_M=N moves the porter to N m from the
   boss's actor after the first sample (default 0: he stays). Findings in `arenakeep.findings` (boss_moved_m from the
   actor transform, ai_fields_changed, damage_registers, porter_hurt, kill_ends_fight; the boss reader's own values
   under reader_*), the record in `arenakeep.bossstate`; only a crash or a fault record fails the stage. Not live verified.

   BOSSES_HIGGS=1 (map mode, one copy, code 34: Higgs, packed 290, mission 20615; mod feature higgs, game_offsets.md "Higgs
   test creation in the open world") is the probe inside the replay, each a named stage of `map[CODE].higgs.steps` with
   its log lines: higgs-replay, higgs-inventory (`higgsinv`: the kind 20 actor, the config type and phase lives),
   higgs-keep (`higgskeep`: its ready line), higgs-kept (`higgskept`: intact, the held objects), higgs-spawn (`higgsat
   X Y Z PHASE` BOSSES_HIGGS_M m (15) east of the porter: inside the replay the mod refuses it, a finding; once created
   BOSSES_HIGGS_OBSERVE s (45) with `bossstate`, `higgsinv` and the boss probe at 3, 20, 40 s and the end, pictures),
   higgs-release (`higgsrelease`), higgs-end (the pause menu's quit, as the warriors route) and higgs-drop (`higgsdrop`,
   `higgskept` nothing kept: after the replay, inside it the mission's live Higgs keeps the resource).
   BOSSES_HIGGS=world is the whole sequence: after higgs-kept, higgs-exit-replay (the quit and the title's Load Game of
   BOSSES_STORYLOAD_SAVE, as the storyload route), storyload-landed .. roomexit-fact12-zero, higgs-landed, higgs-ground
   (`puppet.ride goto` BOSSES_HIGGS_AT, default the far fight's open ground, with the ground check), higgs-kept-world
   (`higgskept`, `higgsinv`), higgs-restore (`higgsrestore`, then `higgskept` every 5 s up to BOSSES_HIGGS_BODY_WAIT s
   (120) for a freshly loaded body), higgs-spawn, higgs-release, higgs-drop. A clean refusal by the mod is a finding and
   ends the stages that depend on it; a crash, a fault record, an unanswered command, a failed way out or a created
   actor left unreleased fails (`higgs_probe` / `higgs_world`). Once `higgskeep` was sent the release and the drop run
   after any failure. `findings`: inventory, kept, exited, restored, body_loaded, created, released, dropped, reached,
   the refusals, porter_hurt, boundary. A failure stores `log_tail` (the last 80 SPAWN/HIGGS/HUMANINV/REPLAY lines).
   Not live verified.

The private room (modes 2 and 3), the game's own way with the pad (BOSSES_ROOM_PATH=terminal, the default; the
mod's `privateroom 1` set PrivateRoom but left Sam at the terminal; `mod` keeps it): settle and F hold at the terminal
(the lockers recipe), the first page's last entry "Private Room/Firing Range" (UP once, the list wraps;
BOSSES_ROOM_ENTRY=down: 9 DOWNs), ENTER, BOSSES_ROOM_SUB DOWNs (default 0) and ENTER, the 'Enter private room?' OK,
the load, the opening cutscene skipped with clicks on its Skip prompt until the controllable room (`busy
flags=PrivateRoom+StayPrivateRoom`), then BOSSES_ROOM_STEPS (default `tap 4;wait 3000`: '4 Examine Figures';
steps split by `|`, pad lines by `;`); a record picture (`room-NN-...`) and the `UI state:` line after each step.
BOSSES_ROOM_DISCOVER=1 (first launch only) runs BOSSES_ROOM_DISCOVER_STEPS instead (the search: four turns
right, two steps forward, F held, E held, a click mid-screen), stopping at the first that opens a menu and picturing
BOSSES_ROOM_MENU there.

BOSSES_WARSHELLS=1 (replay mode, a war replay: Cliff, BOSSES_REPLAY=292-294) is the war shells acceptance instead of roles
and hits (mod docs/reference/features/enemies.md "War shells"): `shot_sync`, `war_shells` and `war_shells_draw` on in both.
Stage warshells: both games' launchers fire (`WARSHELLS fires N`, N > 0, within BOSSES_WARSHELLS_WAIT s, 120); s1 drops the
lab's test shell (`warshelltest 25`: 25 m above a point 3 m beside its porter to it in 3 s, received as another player's)
with pictures at 1.2, 2.2, 3.2 and 4.5 s; then BOSSES_WARSHELLS_WATCH s (60) of pictures of both screens every 5 s while
each game's real shells arrive in the other. Judged: the test shell burst (`WARSHELLS test shell N burst`); s1's THROWPROPS line
counts war drawn >= 1, flights >= 1 and bursts >= 1; a `WARSHELLS draw:` look line (its effects, or why bare); the shells
sent by the authority ended with a burst (`burst N` > 0 in a sender's WARSHELLS line); both alive and no fault record.
Recorded, not judged: the effects put, the exact-tag looks, every picture (look at them).
The freeze (`war_shells_freeze`, on with the drawing): BOSSES_WARSHELLS_FREEZE=1 (default) leaves it on and also judges that a
game held its own launcher of a tag the other game sends (`held_some`: `held N` > 0 in a WARSHELLS line) and that fewer of its
own shells were fired beside another game's sent ones than were held (`doubled_under_held`: summed over both games, doubled <
held); BOSSES_WARSHELLS_FREEZE=0 is the control (`war_shells_freeze` false in both: `doubled_seen`, the double the freeze removes).
Recorded either way: `warshells_hold` (per game: own fires, held, doubled, sent, drawn) and the `WARSHELLS hold:` lines.

Stages (report `stages`, `failed_stage`; README "Fast iteration"): replay mode room, replay_start, roles, hits; campaign
mode candidates, roles, hits. Replay mode runs warm (`dskit warm up TAG --for bosses` with BOSSES_REPLAY set, then
`dskit smoke bosses TAG --warm [--from STAGE]`): setup launches both copies on BOSSES_ROOM_SAVE at once, or attaches to
the warm session. A warm run from `room` needs games fresh from their save (`dskit warm relaunch` after an earlier run).
Blocking requires: room_entered_both, replay_catchers_both / boss_battle_both, one_owner_one_visitor,
equal_initial_health; soft (recorded, the run goes on with --soft or warm): replay_fact_12_both / campaign_not_replay_both,
hit_converged_sN. BOSSES_WAITUI=0 puts back the fixed waits the pad scripts had before they waited on the UI state.

Usage: bosses_smoke.py TAG [--dry|--plan] [--warm [--from STAGE]] [--soft|--strict].
"""
import os
from feature_smoke import entry, BASELINES, BOSSES_DEFAULT_REPLAY as DEFAULT_REPLAY
MAP = os.environ.get('BOSSES_MAP') == '1'
CAMPAIGN = os.environ.get('BOSSES_CAMPAIGN') == '1'
REPLAY = os.environ.get('BOSSES_REPLAY', '' if MAP or CAMPAIGN else DEFAULT_REPLAY)
SAVES = BASELINES['bosses'].split()[-1].split(',')
def code_list(text):   # '36-45' or '33,34' or both: menu codes in order, each once
    out = []
    for part in filter(None, (p.strip() for p in text.split(','))):
        low, _, high = part.partition('-')
        out += [str(c) for c in range(int(low), int(high or low) + 1)] if low.isdigit() and (high or low).isdigit() else [part]
    return list(dict.fromkeys(out))
# BOSSES_WARRIORS=1 (map mode): the warriors route below (warriors_world, warriors_battle) on Cliff's WW1 replay.
WARRIORS = os.environ.get('BOSSES_WARRIORS') == '1'
WARRIORS_M = float(os.environ.get('BOSSES_WARRIORS_M', '10'))
WARRIORS_OBSERVE = int(os.environ.get('BOSSES_WARRIORS_OBSERVE', '30'))
WARRIORS_SHOTS = (3, 20)
WARRIORS_STEPS = [
    ('warriors-world', 'open world: humaninv, missioncheck 20615, missioncheck 25320, warriorat 1 X Y Z refused before the native request'),
    ('warriors-replay', 'private room, Examine Figures, the replay code, a controllable battlefield'),
    ('warriors-inventory', 'humaninv: the MuleType 4 (Warriors_Battle) resource, its body data and free slots; none is a finding'),
    ('warriors-spawn', 'warriorat 1 X Y Z 0xRESOURCE: a clean refusal (a finding) or one new id, its HUMANINV actor line, alive with no fault record'),
    ('warriors-release', 'warriorrelease: its released line per id, humaninv without the id'),
    ('warriors-spawn-again', 'only after a spawn that worked: once more (slot reuse)'),
    ('warriors-release-again', 'only after a spawn that worked: released again'),
    ('warriors-end', 'the pause menu quit, back to the room (or where the save lands), humaninv: what unloaded'),
]
# BOSSES_WARRIORS=world (map mode): the open-world route (warworld_route): keep in the Cliff replay, leave it, the room
# exit, restore and one warrior near a MULE camp, then release and drop.
WARWORLD = os.environ.get('BOSSES_WARRIORS') == 'world'
WARWORLD_AT = os.environ.get('BOSSES_WARRIORS_AT', '1370,216,150')   # jobs_smoke's camp checkpoint (JOBS_CAMP), MULEs 40 m west
WARWORLD_OBSERVE = int(os.environ.get('BOSSES_WARRIORS_OBSERVE', '45'))
WARWORLD_SHOTS = (3, 20, 40)
WARWORLD_BODY_WAIT = int(os.environ.get('BOSSES_WARRIORS_BODY_WAIT', '120'))
WARWORLD_STAGES = [
    ('warriors-world', 'open world: humaninv, missioncheck 20615, missioncheck 25320, warriorat 1 X Y Z refused before the native request'),
    ('warriors-replay', 'private room, Examine Figures, the replay code, a controllable battlefield'),
    ('warriors-inventory', 'humaninv: the MuleType 4 (Warriors_Battle) resource, its body data and free slots; none is a finding'),
    ('warriors-keep', '`warriorkeep [0xRESOURCE]`: a `references N -> N+1` line per object and `warriorkeep ready`; `warriorkept`: intact, '
                      'the body stream loaded with the held object; no owned warrior (`warriorrelease` if any)'),
    ('warriors-exit-replay', 'the pause menu quit (each key step with its UI line and picture), the confirm, the title, the load: the settled '
                             'private room or the world; humaninv (what unloaded) and `warriorkept` there'),
    ('roomexit-room-settled', 'as the roomexit route: settled private room twice in a row, the watcher says runs 0, private room 1'),
    ('roomexit-request', '`roomexit`: requires `ROOMEXIT accepted: native listener scheduled state 2`'),
    ('roomexit-world', 'world gameplay without the room flags, twice in a row; alive'),
    ('roomexit-fact12-zero', 'the watcher\'s last REPLAY line: runs 0, BossBattle 0, GameOver 0, private room 0'),
    ('warriors-ground', f'`puppet.ride goto` {WARWORLD_AT} (open ground near a MULE camp: the request needs a loaded patrol path); the porter\'s place'),
    ('warriors-kept-world', '`warriorkept`: intact; the unit and the body stream as they are (expected: unit not loaded; linked, not loaded)'),
    ('warriors-restore', f'`warriorrestore`: `unit .. made from the kept resource` (a clean refusal is a finding); `warriorkept` every 5 s up to '
                         f'{WARWORLD_BODY_WAIT} s for `body stream loaded` (not loaded is a finding); humaninv'),
    ('warriors-spawn-world', f'`warriorat 1 X Y Z` {WARRIORS_M:g} m from the porter: one new id of kind 1, no `bad state` line (a clean refusal is a '
                             f'finding); 3 s later `warriorbody` (realized / promoted: a finding), humaninv, {WARWORLD_OBSERVE} s alive with no fault '
                             'record, pictures at 3, 20 and 40 s; porter blood and the actor-field lines are findings'),
    ('warriors-cleanup', '`warriorrelease`, `warriordrop` (`restored unit .. taken away`, a `given back` line per held object), `warriorkept` '
                         'nothing kept; runs after any failed step once warriorkeep was sent, where the porter then is'),
]
# BOSSES_HIGGS in map mode (one copy, code 34 = Higgs, packed 290, mission 20615; mod feature higgs, game_offsets.md "Higgs
# test creation in the open world"): 1 is the probe inside the replay only (HIGGS_STAGES), world the whole sequence
# (HIGGSWORLD_STAGES below). In replay mode BOSSES_HIGGS=1 stays what it was (`group_boss_higgs`).
HIGGSPROBE = MAP and os.environ.get('BOSSES_HIGGS') == '1'
HIGGSWORLD = os.environ.get('BOSSES_HIGGS') == 'world'
CODES = code_list(os.environ.get('BOSSES_MAP_CODES', '36' if WARRIORS or WARWORLD else '34' if HIGGSPROBE or HIGGSWORLD else '36-45'))
PROBE = os.environ.get('BOSSES_PROBE') == '1'
SPAWNPROBE = os.environ.get('BOSSES_SPAWNPROBE') == '1'
SPAWNPROBE_PATHS = os.environ.get('BOSSES_SPAWNPROBE_PATHS', '1') != '0'
SPAWNFAR = os.environ.get('BOSSES_SPAWNFAR') == '1'
SPAWNFAR_AT = os.environ.get('BOSSES_SPAWNFAR_AT', '1145,295,165')
SPAWNFAR_FORCE = os.environ.get('BOSSES_SPAWNFAR_FORCE') == '1'
# BOSSES_ARENAKEEP=1 (map mode): catcherkeep, arenakeep [1], require the mod's ready receipt before any exit.
# For whale/titan, arenakeep 1 itself releases the actor and verifies unit live 0 BEFORE holding arena data.
# Released bosses cannot cause Game Over: the replay ends through its pause menu (Tips / System only; System is
# Options / Log In / Return to Title Screen / Quit Game): BOSSES_ARENAKEEP_QUIT goes to Return to Title Screen, its
# confirm, then the title's row BOSSES_TITLE_ROW (0: the latest save) and the load; where it lands (the private room or
# the open world) decides the reads, the restore and, in the world, the far fight; then the drops.
ARENAKEEP = os.environ.get('BOSSES_ARENAKEEP') == '1'
ARENAKEEP_WAIT = int(os.environ.get('BOSSES_ARENAKEEP_WAIT', '300'))
# BOSSES_ARENAKEEP_ROUTE: room (default: retire released bosses; otherwise Game Over), roomexit (below) or load (legacy Game Over's
# 'Load' and a row of its save list, BOSSES_LOAD_ROW: an open-world save; there catcherkept, bossdata_read, arenarestore, then a far
# fight `catcherfar X Y Z T` 40 m from the porter with the real scene record, watched 60 s with pictures and the boss
# probe, `catcherat_end 101`, the drops).
ARENAKEEP_ROUTE = os.environ.get('BOSSES_ARENAKEEP_ROUTE', 'room')
ARENAKEEP_FORCE = os.environ.get('BOSSES_ARENAKEEP_FORCE') == '1'
LOAD_ROW = int(os.environ.get('BOSSES_LOAD_ROW', '1'))
# BOSSES_ARENAKEEP_ROUTE=roomexit (mod `roomexit`, the game's own private-room exit; `arenarestore` is world-only since
# then): the replay ends as in the room route; from the settled room `roomexit`, its `ROOMEXIT accepted` receipt, world
# gameplay, fact 12 zero, `arenarestore`, holds and body data, `catcherfar X Y Z T` (no S) with the recreated-actor
# receipt, BOSSES_ROOMEXIT_OBSERVE s watched, `catcherat_end 101`, inactivity, `catcherfar_drop 0`, then the drops.
# Each stage is a named step (`roomexit-*` in arenakeep.steps, the order in arenakeep.route_steps) with its log lines; a
# failed stage stops the route (`route_failed`, `log_tail`) and the run ends through the drops and the standard ending.
# BOSSES_ROOMEXIT_SETTLE: pad lines sent once before the settled-room wait (default none; e.g. a key that closes the
# figures view). BOSSES_ROOMEXIT_WAIT: s for the world after the receipt (240). BOSSES_ROOMEXIT_TRIES: `roomexit` is
# asked again only after a refusal the mod made before touching the game (3).
ROOMEXIT = ARENAKEEP_ROUTE == 'roomexit'
# BOSSES_ARENAKEEP_ROUTE=storyload (mod `roomload`, feature titanload): the fight in the open world with the porter in his
# normal field state, reached by loading a WORLD save with the arena held (the room exit lands him barefoot in the
# room's outfit). The slot is seeded with the room save and BOSSES_STORYLOAD_SAVE (a checkpoint folder of the `full` baseline,
# see "The known world" below; it must be OLDER than the room save so the launch's Continue still takes the room
# save). BOSSES_STORYLOAD_VIA says how the load is asked:
#   title (default)  the replay's quit reaches the title screen anyway: there row BOSSES_STORYLOAD_TITLE_ROW
#                    (2: Load Game), in its save list the pad lines BOSSES_STORYLOAD_LIST (the row counted
#                    from the list's end), ENTER and the confirm; each step pictured with its UI line. After the pick a
#                    title screen again is a save the game refused (storyload_picked): storyload-landed fails.
#                    No room and no room exit; it would also take the whale past its own checkpoint.
#   room             the title's first row as before (the room), then the mod's `roomload N` from the settled room.
#   world            the room, the mod's `roomexit`, then `puppet.story load N` from the world.
# A landing in the room after `title` goes on as `room`; a `roomload` the game does not take (no loading screen in
# BOSSES_STORYLOAD_TAKEN s, or a refusal) goes on as `world`. N = type x 100 + slot (auto 4, quick 2, manual 1).
# Then, in the settled world: the porter standing at the save's place (porter_ground against BOSSES_STORYLOAD_NEAR
# =X,Y,Z[,R]: within R (60) m of it and at its height), open ground (BOSSES_STORYLOAD_AT), `catcherkept` (the held set
# intact, the same objects, before anything is listed), and the room-exit route's own stages from `arenarestore` on:
# body loaded, `catcherfar` BOSSES_ROOMEXIT_AHEAD_M east, BOSSES_ROOMEXIT_OBSERVE s, `catcherat_end`
# BOSSES_ROOMEXIT_END (107 on this route), `catcherfar_drop 0`, then the drops. Stages `storyload-*` and `roomexit-*`
# in arenakeep.steps / route_steps; a failed stage ends the route as the room-exit route's does. Live so far: the
# title's row and the list; the rest is not live verified.
#
# The known world (2026-11-24: the world a replay's quit lands in is whatever save the title's
# first row holds, the jobs smokes' coordinates meant nothing there and a far goto left the porter hanging 400 m up).
# Both world routes (this one and BOSSES_WARRIORS=world) now load the SAME save by name and check the ground:
# - BOSSES_STORYLOAD_SAVE defaults to manualsave0 of the `full` baseline, the same save as the ep3-28h baseline the jobs,
#   jobconvoy, spawnfar and spawnprobe smokes launch on (28:51, the distribution centre south of Lake Knot City; the
#   porter stands at 1052.25,410.97,143.63 after its load). Their places are valid there:
#   open ground 1145,295,165 (he lands at 148.9), the MULE camp 1370,216,150 (138.1) with MULEs at 1330,216,150.
#   It is older than the room save (its header's ModificationTime), so the launch's Continue still takes the room save.
# - Load Game's list (picture): 'Sorted by Date, Descending', and the saves the run itself writes (the replay's
#   checkpoint, the room's autosave) are dated now, so the seeded saves are its LAST rows, oldest last. The row is
#   counted from the end: UP from the first row wraps to the last, once more per seeded save older than the world save
#   (the headers' ModificationTime, read from BOSSES_BASELINE_DIR; unread: one UP, the world save taken as the oldest).
#   BOSSES_STORYLOAD_LIST still overrides the pad lines.
# - After the load the porter must stand near the save's known place (WORLD_PLACES; BOSSES_STORYLOAD_NEAR=X,Y,Z[,R]
#   for another save, `none` for no check), and after every goto on the ground (porter_ground below).
# - BOSSES_STORYLOAD_AT (default the open ground 1145,295,165 on a known save, else none): stage storyload-ground, a
#   goto there before anything is listed, so the far fight is 40 m east of him on open ground, not beside a facility.
STORYLOAD = ARENAKEEP_ROUTE == 'storyload'
WORLD_PLACES = {'manualsave0': (1052.25, 410.97, 143.63)}   # where the porter stands after each known world save's load
OPEN_GROUND = '1145,295,165'   # Lake Knot's edge: spawnfar's far fight and the jobs race start there (the ground at 148.9)
STORYLOAD_SAVE = os.environ.get('BOSSES_STORYLOAD_SAVE', 'manualsave0')
STORYLOAD_VIA = os.environ.get('BOSSES_STORYLOAD_VIA', 'title')
STORYLOAD_TITLE_ROW = int(os.environ.get('BOSSES_STORYLOAD_TITLE_ROW', '2'))
STORYLOAD_TAKEN = int(os.environ.get('BOSSES_STORYLOAD_TAKEN', '45'))
STORYLOAD_NEAR = None if os.environ.get('BOSSES_STORYLOAD_NEAR') == 'none' else \
    [float(v) for v in os.environ['BOSSES_STORYLOAD_NEAR'].split(',')] if os.environ.get('BOSSES_STORYLOAD_NEAR') else \
    list(WORLD_PLACES[STORYLOAD_SAVE]) if STORYLOAD_SAVE in WORLD_PLACES else None
STORYLOAD_AT_TEXT = os.environ.get('BOSSES_STORYLOAD_AT', OPEN_GROUND if STORYLOAD_SAVE in WORLD_PLACES else 'none')
# BOSSES_WARRIORS_EXIT (the open-world warriors route): load (default: the replay is left through the same Load Game
# of BOSSES_STORYLOAD_SAVE, with the same fallbacks) or first (as before: the title's first row, then the room exit).
WARWORLD_EXIT = os.environ.get('BOSSES_WARRIORS_EXIT', 'load')
WARWORLD_LOAD = WARWORLD and WARWORLD_EXIT == 'load'
# The ground check (porter_ground): BOSSES_GROUND_TOL m about the asked height (30: the gotos above land 12 to 16 m
# below theirs, a hang was 400 m above), BOSSES_GROUND_RADIUS m around a goto's target (15), BOSSES_GROUND_WAIT s for
# streaming before the one second goto (20), BOSSES_GROUND_HOP_M (0: one goto, as the jobs smokes' 700 m gotos land in
# this save; N: legs of at most N m, the mod's teleport only probes the ground 2 m above and below the asked spot).
GROUND_TOL = float(os.environ.get('BOSSES_GROUND_TOL', '30'))
GROUND_RADIUS = float(os.environ.get('BOSSES_GROUND_RADIUS', '15'))
GROUND_WAIT = int(os.environ.get('BOSSES_GROUND_WAIT', '20'))
GROUND_HOP = float(os.environ.get('BOSSES_GROUND_HOP_M', '0'))
BASELINE_DIR = os.environ.get('BOSSES_BASELINE_DIR', str(__import__('kitenv').STATE / 'save-baselines' / 'full'))


def save_number(folder):
    """The mod's name of a checkpoint folder: type x 100 + slot (ESaveGameType: manual 1, quick 2, automatic 4), or None."""
    m = __import__('re').fullmatch(r'(auto|manual|quick)save(\d+)', folder or '')
    return {'manual': 1, 'quick': 2, 'auto': 4}[m.group(1)] * 100 + int(m.group(2)) if m and int(m.group(2)) <= 22 else None


def save_time(folder, base=None):
    """A checkpoint's ModificationTime from its plain header (what Load Game's list sorts by), or None when unread."""
    try:
        with open(os.path.join(base or BASELINE_DIR, folder, 'checkpoint.dat'), 'rb') as f: head = f.read(8192)
    except OSError: return None
    m = __import__('re').search(rb'ModificationTime\s*=\s*(\d+)', head)
    return int(m.group(1)) if m else None


def list_ups(world, seeded, times=save_time):
    """Load Game's list is sorted by date, newest first, and every save the run writes is newer than a seeded one: the
    SEEDED saves are its last rows, oldest last. (UPs from the first row to WORLD (the list wraps): 1 + the seeded saves
    older than it; how that was known.)"""
    when = {s: times(s) for s in dict.fromkeys(list(seeded) + [world])}
    if when[world] is None or any(t is None for t in when.values()):
        return 1, 'save headers unread: the world save taken as the oldest seeded one'
    older = sorted(s for s, t in when.items() if s != world and t < when[world])
    return 1 + len(older), f"{len(older)} seeded save(s) older than {world}" + (f" ({', '.join(older)})" if older else ': the last row')


def save_check(folder, base=None):
    """dsresign.tail_report of a seeded checkpoint (will the game take it, or say 'Save data is corrupted'), or None
    when the file is unread."""
    try:
        with open(os.path.join(base or BASELINE_DIR, folder, 'checkpoint.dat'), 'rb') as f: raw = f.read()
        return __import__('dsresign').tail_report(raw)
    except Exception: return None


WORLDLOAD = STORYLOAD or WARWORLD_LOAD or HIGGSWORLD
STORYLOAD_UPS, STORYLOAD_ORDER = list_ups(STORYLOAD_SAVE, SAVES[:1])
STORYLOAD_LIST = [line.strip() for line in os.environ.get('BOSSES_STORYLOAD_LIST', ';'.join(['tap UP;wait 700'] * STORYLOAD_UPS)).split(';')
                  if line.strip() and line.strip() != 'none']
STORYLOAD_AT = None if STORYLOAD_AT_TEXT in ('', 'none') else STORYLOAD_AT_TEXT
if WORLDLOAD and STORYLOAD_AT and not __import__('re').fullmatch(r'-?\d+(\.\d+)?(,-?\d+(\.\d+)?){2}', STORYLOAD_AT):
    raise SystemExit('BOSSES_STORYLOAD_AT X,Y,Z or none')
STORYLOAD_AT = [float(v) for v in STORYLOAD_AT.split(',')] if STORYLOAD_AT else None
if WARWORLD and WARWORLD_EXIT not in ('load', 'first'):
    raise SystemExit('BOSSES_WARRIORS_EXIT load|first')
if WORLDLOAD and (save_number(STORYLOAD_SAVE) is None or STORYLOAD_SAVE in SAVES or STORYLOAD_VIA not in ('title', 'room', 'world') or
                  not 0 <= STORYLOAD_TITLE_ROW <= 8 or (STORYLOAD_NEAR and len(STORYLOAD_NEAR) not in (3, 4)) or
                  not 0 < GROUND_TOL <= 500 or not 0 < GROUND_RADIUS <= 500 or not 0 <= GROUND_WAIT <= 300 or not 0 <= GROUND_HOP <= 5000):
    raise SystemExit('BOSSES_STORYLOAD_SAVE: a checkpoint folder of the `full` baseline other than the room save (slot 0..22); '
                     'BOSSES_STORYLOAD_VIA title|room|world; BOSSES_STORYLOAD_TITLE_ROW 0..8; BOSSES_STORYLOAD_NEAR X,Y,Z[,R] or none; '
                     'BOSSES_GROUND_TOL / _RADIUS metres 0..500, BOSSES_GROUND_WAIT s 0..300, BOSSES_GROUND_HOP_M 0..5000')
# the list pick was right and the game answered 'Save data is corrupted, and cannot be loaded.' for
# quicksave12: 37 of the `full` baseline's 64 checkpoints were damaged by their re-sign (dsresign.tail_report says which and
# why; the room save and manualsave0 are whole). Such a save is refused here, before any launch (BOSSES_SAVE_CHECK=0:
# asked anyway).
STORYLOAD_FILE = save_check(STORYLOAD_SAVE) if WORLDLOAD else None
if WORLDLOAD and STORYLOAD_FILE and not STORYLOAD_FILE['loadable'] and os.environ.get('BOSSES_SAVE_CHECK', '1') != '0':
    raise SystemExit(f"BOSSES_STORYLOAD_SAVE {STORYLOAD_SAVE}: the game will not load this file ('Save data is corrupted, and cannot be "
                     f"loaded.'): {STORYLOAD_FILE['why']} (kit/dsresign.py check FILE; BOSSES_SAVE_CHECK=0 asks anyway)")
if WORLDLOAD and None not in (save_time(STORYLOAD_SAVE), save_time(SAVES[0])) and save_time(STORYLOAD_SAVE) >= save_time(SAVES[0]):
    raise SystemExit(f'BOSSES_STORYLOAD_SAVE {STORYLOAD_SAVE} is not older than the room save {SAVES[0]}: the launch\'s Continue would take it')
STORYLOAD_OWN = [
    ('storyload-landed', 'where the replay\'s end landed: the world (the title\'s Load Game took the world save) or the settled room'),
    ('storyload-room-settled', 'from the room only: settled twice in a row, the watcher says runs 0, private room 1'),
    ('storyload-request', 'from the room: `roomload N` (`ROOMLOAD asked`) and a loading screen; not taken: `roomexit`, then '
                          '`puppet.story load N` (`load result 2`) and a loading screen'),
    ('roomexit-world', 'world gameplay twice in a row (the loading screen\'s Resume Game taken); alive'),
    ('roomexit-fact12-zero', 'no replay runs: the watcher\'s facts zero, or unread after a load'),
    ('storyload-standing', '`muleat 1` reads 4 s apart until two are within 1.5 m (not falling), near the save\'s known place '
                           '(BOSSES_STORYLOAD_NEAR) and at its height: another save or a hang fails here; '
                           '`roomexit_state` and the mod\'s `held set after world change` line are findings'),
    ('storyload-ground', '`puppet.ride goto` BOSSES_STORYLOAD_AT (open ground), then the ground check: standing, at the target, '
                         'within BOSSES_GROUND_TOL m of the asked height (one more goto after BOSSES_GROUND_WAIT s); skipped without a place'),
    ('storyload-holds', '`catcherkept` before anything is listed: every held arena object the same object, every kept row intact'),
]
ROOMEXIT_SETTLE = [line.strip() for line in os.environ.get('BOSSES_ROOMEXIT_SETTLE', '').split(';') if line.strip() and line.strip() != 'none']
ROOMEXIT_WAIT = int(os.environ.get('BOSSES_ROOMEXIT_WAIT', '240'))
ROOMEXIT_TRIES = int(os.environ.get('BOSSES_ROOMEXIT_TRIES', '3'))
ROOMEXIT_OBSERVE = int(os.environ.get('BOSSES_ROOMEXIT_OBSERVE', '60'))
ROOMEXIT_AHEAD_M = float(os.environ.get('BOSSES_ROOMEXIT_AHEAD_M', '40'))
ROOMEXIT_DEST = os.environ.get('BOSSES_ROOMEXIT_DEST', '').replace(',', ' ').split()   # `roomexit X Y Z`: the mod lands the porter itself
ROOMEXIT_END = int(os.environ.get('BOSSES_ROOMEXIT_END', '107' if STORYLOAD else '101'))   # 107: release the far boss's actor (titan, whale)
ROOMEXIT_AT = [float(v) for v in os.environ['BOSSES_ROOMEXIT_AT'].split(',')] if os.environ.get('BOSSES_ROOMEXIT_AT') else None
# The far-fight watch with the mod's `bossstate` / `bosshit` (mod feature bossstate, game_offsets.md "Boss state outside a
# replay"; roomexit-observe on the roomexit and storyload routes). `bossstate` is asked once after `catcherfar`: a mod
# that does not answer in 6 s is an older one, and the watch is as it was (`arenakeep.bossstate.supported` false). With
# an answer: `bossstate` at each sample time (the parsed readout in the sample: every catcher-unit actor's id, kind,
# transform position, LOD, realization flags, life/full, titan phase flags and part lives, the base catcher's action
# slots; the fight records; the porter's blood and destructibility), after the watch `bosshit BOSSES_FAR_HIT` once (5;
# 0: none) and the life `bossstate` reads must have dropped by that many percent of full (`damage_registers`), read once
# more 3 s later. BOSSES_FAR_KILL=1 (default off): then `bosshit BOSSES_FAR_KILL_HIT` (25) until the mod's floor (its
# writer never writes zero: 0.05 percent, then `life at floor`), BOSSES_FAR_KILL_WAIT s (30) of `bossstate` every 5 s for
# what the game does with a boss at the floor (`kill_ends_fight`: its record inactive and its actor gone by itself, or
# `catcherat_end` counting no active record before it acts: True; a record still active after the sequence: False), and
# the route's `catcherat_end` only when a fight is still active (an active record, or the boss's actor still listed). BOSSES_FAR_NEAR_M=N (default 0: he stays where he is;
# the kit has no helper that turns him): after the first sample a `puppet.ride goto` to N m from the boss's actor on the
# porter's side, with the ground check. All of it is findings (`arenakeep.findings`: boss_moved_m from the actor
# transform, ai_fields_changed, damage_registers, porter_hurt, kill_ends_fight); a crash or a fault record fails
# roomexit-observe as before.
FAR_HIT = int(os.environ.get('BOSSES_FAR_HIT', '5'))
FAR_KILL = os.environ.get('BOSSES_FAR_KILL') == '1'
FAR_KILL_HIT = int(os.environ.get('BOSSES_FAR_KILL_HIT', '25'))
FAR_KILL_WAIT = int(os.environ.get('BOSSES_FAR_KILL_WAIT', '30'))
FAR_NEAR_M = float(os.environ.get('BOSSES_FAR_NEAR_M', '0'))
if not (0 <= FAR_HIT <= 50 and 1 <= FAR_KILL_HIT <= 100 and 0 <= FAR_KILL_WAIT <= 600 and 0 <= FAR_NEAR_M <= 200):
    raise SystemExit('BOSSES_FAR_HIT percent 0..50 (0: no hit), BOSSES_FAR_KILL_HIT percent 1..100, BOSSES_FAR_KILL_WAIT s 0..600, '
                     'BOSSES_FAR_NEAR_M metres 0..200 (0: the porter stays)')
FAR_PLAN = dict(commands=['bossstate (asked once: no answer in 6 s is an older mod, the watch as before)', 'bossstate at every sample'] +
                ([f'puppet.ride goto: {FAR_NEAR_M:g} m from the boss\'s actor, after the first sample'] if FAR_NEAR_M else []) +
                ([f'bosshit {FAR_HIT}', 'bossstate (3 s later)'] if FAR_HIT else []) +
                ([f'bosshit {FAR_KILL_HIT} until the floor', f'bossstate every 5 s for {FAR_KILL_WAIT} s'] if FAR_KILL else []),
                hit=FAR_HIT, kill=FAR_KILL, kill_hit=FAR_KILL_HIT, kill_wait_s=FAR_KILL_WAIT, near_m=FAR_NEAR_M, mod='bossstate', live_verified=False,
                findings=['boss_moved_m', 'ai_fields_changed', 'damage_registers', 'porter_hurt', 'kill_ends_fight'],
                soft='findings only; a crash or a fault record fails roomexit-observe as before',
                end='`catcherat_end` as before; with BOSSES_FAR_KILL=1 only when a fight is still active')
ROOMEXIT_STAGES = [
    ('roomexit-room-settled', 'settled private room: PrivateRoom+StayPrivateRoom, controllable, no menu or figures page, '
                              'twice in a row; the watcher\'s last REPLAY line says runs 0, private room 1'),
    ('roomexit-request', '`roomexit`: requires `ROOMEXIT accepted: native listener scheduled state 2`; a refusal ends the route'),
    ('roomexit-world', 'world gameplay: `UI state: gameplay ... world=1` without PrivateRoom/StayPrivateRoom, twice in a row; alive'),
    ('roomexit-fact12-zero', 'the watcher\'s last REPLAY line: runs 0, BossBattle 0, GameOver 0, private room 0'),
    ('roomexit-restore', '`arenarestore`: a listed territory, no refusal, nothing left alone'),
    ('roomexit-holds', '`catcherkept` until every body link is loaded: holds intact (same objects), kept rows intact'),
    ('roomexit-catcherfar', f'`catcherfar` porter + {ROOMEXIT_AHEAD_M:g} m east T (no S): requires `SPAWN catcherfar recreated boss` '
                            'and `SPAWN far catcher fight started`'),
    ('roomexit-observe', f'{ROOMEXIT_OBSERVE} s: alive and no fault record (required); boss life, movement, porter damage (soft findings)'),
    ('roomexit-end', '`catcherat_end 101`, no active catcher, `catcherfar_drop 0` not refused'),
    ('drop', '`arenadrop`, `catcherfar_drop 1`, `catcherkept` 0 kept (the standard end of every arenakeep route)'),
]
STORYLOAD_STAGES = STORYLOAD_OWN + ROOMEXIT_STAGES[4:]   # from `arenarestore` on: the room-exit route's
if WARWORLD_LOAD:   # the open-world warriors through the same load: no room exit of its own, the landing checked
    WARWORLD_STAGES = WARWORLD_STAGES[:5] + STORYLOAD_OWN[:5] + [
        ('warriors-landed', f'the porter after the load of {STORYLOAD_SAVE}: standing, near its known place and at its height '
                            '(another save, or a hang, fails here with the reason)'),
        ('warriors-ground', f'`puppet.ride goto` {WARWORLD_AT} (open ground near a MULE camp: the request needs a loaded patrol path), '
                            'then the ground check: standing, at the target, within BOSSES_GROUND_TOL m of the asked height (one more '
                            'goto after BOSSES_GROUND_WAIT s); a hanging porter fails the step')] + WARWORLD_STAGES[10:]
# The Higgs probe's numbers: BOSSES_HIGGS_M m east of the porter for `higgsat` (15: the mod puts his eight arena places
# on a 12 m ring around the point), BOSSES_HIGGS_PHASE 0|1 (the mod gates the rest), BOSSES_HIGGS_OBSERVE s watched
# (45; pictures at 3, 20 and 40 s), BOSSES_HIGGS_AT the open ground of the world save (the far fight's),
# BOSSES_HIGGS_BODY_WAIT s for a fresh body stream after `higgsrestore` (120).
HIGGS_M = float(os.environ.get('BOSSES_HIGGS_M', '15'))
HIGGS_PHASE = int(os.environ.get('BOSSES_HIGGS_PHASE', '0'))
HIGGS_OBSERVE = int(os.environ.get('BOSSES_HIGGS_OBSERVE', '45'))
HIGGS_SHOTS = (3, 20, 40)
HIGGS_AT = os.environ.get('BOSSES_HIGGS_AT', OPEN_GROUND)
HIGGS_BODY_WAIT = int(os.environ.get('BOSSES_HIGGS_BODY_WAIT', '120'))
HIGGS_HEAD = [
    ('higgs-replay', 'private room, Examine Figures, the replay code (34, packed 290: mission 20615), a controllable fight'),
    ('higgs-inventory', '`higgsinv`: a HUMANINV actor of kind 20 with its native lookup matching the pool and live 1, `HIGGSINV actor` with config '
                        'type 0x4cac550 and positive P1/P2/P3 lives, the config arrays and candidates (what is missing is a finding)'),
    ('higgs-keep', '`higgskeep`: `SPAWN higgskeep: ready: N objects held, M reference slots, A arrays; mission actor untouched` '
                   '(a clean refusal is a finding and ends the route through the cleanup)'),
    ('higgs-kept', '`higgskept`: `intact`, the resource line (body stream loaded), a `held` line per object with a positive reference count'),
]
HIGGS_SPAWN = ('higgs-spawn', f'`higgsat X Y Z {HIGGS_PHASE}` {HIGGS_M:g} m east of the porter: `SPAWN higgsat: created id .. actor .. phase .. life ..` or a '
                              f'clean refusal (a finding); once created `higgsinv` (the id live in his pool), {HIGGS_OBSERVE} s watched with `bossstate` '
                              '(the porter\'s blood), `higgsinv` and the boss probe at 3, 20, 40 s and the end, pictures; alive and no fault record '
                              'throughout; a phase change or life 0 ends the watch early (`boundary`)')
HIGGS_RELEASE = ('higgs-release', '`higgsrelease`: `native lookup gone, live 0, body null (or no owned actor)`, then `higgsinv`: the created id not live; '
                                  'runs after any failed stage once `higgskeep` was sent; a created actor that is not released fails')
HIGGS_DROP = ('higgs-drop', '`higgsdrop` (asked again while refused, three times): `unit removed, restored references/arrays undone, holds returned`, '
                            '`higgskept` nothing kept; not asked while a created actor is still owned; a refusal is a finding')
HIGGS_STAGES = HIGGS_HEAD + [   # BOSSES_HIGGS=1: inside the replay only
    HIGGS_SPAWN, HIGGS_RELEASE,
    ('higgs-end', 'the pause menu quit (BOSSES_ARENAKEEP_QUIT), back to the room (or where the save lands), `higgsinv` and `higgskept` there'),
    HIGGS_DROP]   # after the replay: inside it the mission\'s live Higgs still uses the resource and the mod refuses the drop
HIGGSWORLD_STAGES = HIGGS_HEAD + [   # BOSSES_HIGGS=world
    ('higgs-exit-replay', 'the pause menu quit (each key step with its UI line and picture), the title, Load Game of the world save '
                          '(BOSSES_STORYLOAD_SAVE, as the storyload route takes it); `higgskept` where it landed')] + STORYLOAD_OWN[:5] + [
    ('higgs-landed', f'the porter after the load of {STORYLOAD_SAVE}: standing, near its known place and at its height'),
    ('higgs-ground', f'`puppet.ride goto` {HIGGS_AT} (open ground), then the ground check (porter_ground): standing, at the target, on the ground'),
    ('higgs-kept-world', '`higgskept` and `higgsinv` in the settled world: replay fact 12 zero, no owned actor, every held object still counted '
                         '(cleared reference slots and an unloaded stream are what `higgsrestore` is for: findings)'),
    ('higgs-restore', f'`higgsrestore`: a `restored` line per cleared slot, `array 0x.. rebuilt` per freed array, `unit 0x.. pool 1 live 0 body stream ..` '
                      f'(a clean refusal is a finding); `higgskept` every 5 s up to {HIGGS_BODY_WAIT} s for a loaded body stream with a body other than '
                      'the kept one (not fresh is a finding: the mod then refuses `higgsat` itself)'),
    HIGGS_SPAWN, HIGGS_RELEASE, HIGGS_DROP]
GAMEOVER_DOWNS = {k[len('BOSSES_GAMEOVER_DOWNS_'):]: int(v) for k, v in os.environ.items() if k.startswith('BOSSES_GAMEOVER_DOWNS_') and v.isdigit()}
# BOSSES_SPAWNFAR_DATA=1: bossdata_read.py in the arena (boss up), after the keep, and after leaving (what a titan's or
# whale's body needs from its arena;). Alone (without BOSSES_SPAWNFAR) the run keeps, leaves, reads and gives the
# references back without a far request.
SPAWNFAR_DATA = os.environ.get('BOSSES_SPAWNFAR_DATA') == '1'
# How the porter leaves the arena: goto (a goto from inside the replay; he hangs in the air there) or room (the
# replay ended the game's way: BOSSES_SPAWNFAR_QUIT pad steps, then Return to Private Room and its load, then
# BOSSES_SPAWNFAR_EXIT pad steps out of the room, until the world is played outside the room). Both pad recipes are
# first guesses for discovery: each step is pictured with its UI state (`spawnfar.route`).
SPAWNFAR_ROUTE = os.environ.get('BOSSES_SPAWNFAR_ROUTE', 'goto')
# BOSSES_SPAWNFAR_SCENE=1 (with BOSSES_SPAWNFAR_DATA): after leaving, the arena's mission scene (the mission record whose
# scene UUID the arena's Scene object holds, from the arena read) gets `scenefact M 2` (read), `scenefact M 1` (the
# game's SetBooleanFact on its activation fact), 60 s, a read (is the territory listed again: the arena loaded?),
# catcherkept and a picture, then `scenefact M 0` and a read 30 s later (`spawnfar.scene`). Mod feature spawnfar with scenefact.
SPAWNFAR_SCENE = os.environ.get('BOSSES_SPAWNFAR_SCENE') == '1'
# BOSSES_MISSIONCHECK=1 (mod `missioncheck`, read only): the game's mission start check 0x33b0bc0 for the 17 replay ids
# (game_offsets.md "Boss replays"), once in the world right after the launch and once in the private room, each condition
# apart (`missioncheck.world` / `.room`: {id: line}); found no mission scene behind either arena, so this names what
# refuses a boss replay's start outside the room (live 2026-11-20).
MISSIONCHECK = os.environ.get('BOSSES_MISSIONCHECK') == '1'
# BOSSES_MISSIONSTART=ID[,ID..] (map mode, mod `missionstart`): instead of the menu codes, one launch per replay id: from the
# world right after the launch the mod starts that Boss Battle replay mission where the porter is (the room's record
# reset and start, without the room); the load followed as the replay's (Resume Game, skips) until play, the porter's
# place before / during / after, the boss read (catchers and kinds, bosslife, storyboss lines), the boss probe and the
# spawner read, pictures; then up to BOSSES_MISSIONSTART_WAIT s (240) for its Game Over, its first option and the way back
# (`missionstart[ID]`, the boss of each id in `missionstart_bosses`). Recorded, never judged.
MISSIONSTART = [m.strip() for m in os.environ.get('BOSSES_MISSIONSTART', '').split(',') if m.strip()]
MISSIONSTART_WAIT = int(os.environ.get('BOSSES_MISSIONSTART_WAIT', '240'))
# started from the room save's facility the missions stayed queued (fact 12 0, no load). The start puts a mission on a
# deferred list while the porter is in a facility, so BOSSES_MISSIONSTART_AT (default 668,252,175, open ground by a BT
# area; empty: none) is a goto before the start, and `missioncheck ID` follows it at 5, 20 and 60 s (where the id stands:
# running list, queue, deferred list; `checks_after`). Replay ids by menu code (the room's own start):
# 33 -> 20610 (titan), 34 -> 20615 (Higgs), 36 -> 25320 (Cliff), 42 -> 25640 (whale).
MISSIONSTART_AT = os.environ.get('BOSSES_MISSIONSTART_AT', '668,252,175')
MISSION_BY_CODE = {'33': ('20610', 'titan'), '34': ('20615', 'Higgs'), '36': ('25320', 'Cliff'), '42': ('25640', 'whale')}
REPLAY_IDS = (320, 500, 615, 630, 20130, 20430, 20610, 20615, 20640, 25130, 25320, 25430, 25500, 25610, 25615, 25630, 25640)
SPAWNFAR_QUIT = os.environ.get('BOSSES_SPAWNFAR_QUIT', 'tap ESC;wait 2500|tap UP;wait 800|tap ENTER;wait 2500|tap ENTER;wait 3000')
# Discovery recipe: pause -> last Quit/Retire entry -> choose -> confirm. Each step has a picture/UI line.
# Not live verified: override with the replay's observed menu recipe, same | steps / ; pad lines as BOSSES_ROOM_STEPS.
# For a released boss with ROUTE=load, supply a pause-menu Load recipe instead; the destination must be open world.
# the keys reach the menu; Return to Title Screen opens 'Quit the current game and return to the Title Screen.' with
# OK / Cancel and Cancel highlighted (the UI state still reads the pause menu, page 3): LEFT to OK, then ENTER.
ARENAKEEP_QUIT = os.environ.get('BOSSES_ARENAKEEP_QUIT', 'tap ESC;wait 2500|tap UP;wait 800|tap ENTER;wait 2000|tap UP;wait 700|tap UP;wait 700|tap ENTER;wait 2500|tap LEFT;wait 800|tap ENTER;wait 4000')
TITLE_ROW = int(os.environ.get('BOSSES_TITLE_ROW', '0'))
# the mod's direct exit (`privateroom 0`) crashed the game twice, also from a settled room; the mod now refuses it.
# The route therefore ends in the settled room by default (`none`): the reads are taken there. Pad steps out of the room
# can still be given for discovery; `mod` is no longer accepted.
SPAWNFAR_EXIT = os.environ.get('BOSSES_SPAWNFAR_EXIT', 'none')   # S 2: a titan or whale far away anyway (crashed)
SPAWNFAR_GROUND_Z = float(os.environ.get('BOSSES_SPAWNFAR_GROUND_Z', '149'))   # the ground there (the porter at 148.9)
PROBE_AT = (3, 10)
PROBE_SCAN = os.environ.get('BOSSES_PROBE_SCAN', '150')
PAD_HIT = 'press RB 150;wait 1200;press RB 150;wait 1500;hold LT 900;press LT+RT 300;wait 1500'   # punches, an aimed shot
PROBE_HIT = [line.strip() for line in os.environ.get('BOSSES_PROBE_HIT', PAD_HIT).split(';') if line.strip()]
PROBE_LATE = 30   # s after play: the probe after the boss has had time to attack
HIGGS = os.environ.get('BOSSES_HIGGS', '1' if REPLAY and REPLAY.isdigit() and int(REPLAY) % 256 == 34 else '0') == '1'   # group_boss_higgs (unverified reader, off by default)
CLIFF = os.environ.get('BOSSES_CLIFF', '1' if REPLAY and REPLAY.isdigit() and int(REPLAY) % 256 in (36, 37, 38) else '0') == '1'   # group_boss_cliff, likewise (rows 36-38 are Cliff)
# BOSSES_APPLIER=1|control|solo: the A4 native applier damage acceptance instead of the `hits` stage (see the module doc).
APPLIER = os.environ.get('BOSSES_APPLIER', '').strip().lower()
if APPLIER in ('', '0', 'off', 'no'): APPLIER = ''
elif APPLIER in ('1', 'yes', 'on', 'scaled'): APPLIER = '1'
elif APPLIER in ('control', 'disabled'): APPLIER = 'control'
elif APPLIER in ('solo', 'one-player', 'control1'): APPLIER = 'solo'
else: raise SystemExit('BOSSES_APPLIER: empty, 0, 1 (scaled, 2 players), control (group_boss_scale false, 2 players) '
                       'or solo (one player in the fight)')
APPLIER_ATTACK = {'cliff': 0x47, 'higgs': 0x104}   # the mod's pinned profile test attacks
APPLIER_RAW = {'cliff': 505.0, 'higgs': 1190.0}    # the native applier life damage for them (game_offsets.md)
APPLIER_TOL = 1.0                                   # life units
APPLIER_KIND = None
if APPLIER:
    code = int(REPLAY) % 256 if REPLAY.isdigit() else None
    APPLIER_KIND = 'higgs' if code == 34 else 'cliff' if code in (36, 37, 38) else None
    if not REPLAY: raise SystemExit('BOSSES_APPLIER needs replay mode: BOSSES_REPLAY=292-294 (Cliff) or 290 (Higgs)')
    if APPLIER_KIND is None: raise SystemExit(f'BOSSES_APPLIER: BOSSES_REPLAY {REPLAY} is not a Cliff (292-294) or Higgs (290) replay')
    if not (HIGGS if APPLIER_KIND == 'higgs' else CLIFF):
        raise SystemExit(f'BOSSES_APPLIER needs group_boss_{APPLIER_KIND} on (do not pass BOSSES_{APPLIER_KIND.upper()}=0)')
APPLIER_SOLO = APPLIER == 'solo'                     # one player in the fight: the applier must stay unarmed
APPLIER_FACTOR = 1.0 if APPLIER in ('control', 'solo') else 1.0 / (1.0 + 0.5 * (2 - 1))   # damageScale(2)
MODE = 'map' if MAP else 'replay' if REPLAY else 'campaign'
# BOSSES_GODMODE=1 (default for a Higgs or Cliff replay, and whenever BOSSES_WATCH_S leaves the Sams standing in the fight): lab_godmode in both, so the boss's own fire does not end the run
# (live 2026-12-15: Higgs shot both Sams during the watch, Game Over in both, the fight handed off and then dropped).
GODMODE = os.environ.get('BOSSES_GODMODE', '1' if REPLAY and (HIGGS or CLIFF or float(os.environ.get('BOSSES_WATCH_S', '0')) > 0) else '0') == '1'
# BOSSES_DEFEAT=1 (replay mode, Cliff or Higgs, after `hits`): the boss driven to its defeat. The owner's life is lowered with
# the dev aid `storybosshit` to the floor (0.05 %); the last blow is the visitor's `bossstrike` (the game's hit path on
# its frozen copy, relayed, applied in the owner's game), Higgs once per phase. The defeat is read from both games' state.
DEFEAT = os.environ.get('BOSSES_DEFEAT', '') == '1'
# BOSSES_STRIKE=1 (replay mode, a catcher, the whale or the titan): the visitor's hit is `bossstrike 500` (the game's hit path,
# the hematic finishing attack, on its asleep copy) instead of the life writer; its damage is the game's own, so the check is
# that both games then agree on one lower life and keep it (applied once).
STRIKE = os.environ.get('BOSSES_STRIKE', '') == '1'
DEFEAT_WAIT = int(os.environ.get('BOSSES_DEFEAT_WAIT', '90'))   # s for each game to show the defeat
DEFEAT_ROUNDS = int(os.environ.get('BOSSES_DEFEAT_ROUNDS', '8'))   # strikes at most (Higgs: a phase each)
if DEFEAT and (not REPLAY or not (HIGGS or CLIFF) or APPLIER or os.environ.get('BOSSES_WARSHELLS', '') == '1'
               or not 10 <= DEFEAT_WAIT <= 600 or not 1 <= DEFEAT_ROUNDS <= 20):
    raise SystemExit('BOSSES_DEFEAT=1 needs a Cliff (292-294) or Higgs (290) replay without BOSSES_APPLIER or BOSSES_WARSHELLS; '
                     'BOSSES_DEFEAT_WAIT s 10..600, BOSSES_DEFEAT_ROUNDS 1..20')
ROOM_PATH = os.environ.get('BOSSES_ROOM_PATH', 'terminal')
ROOM_DISCOVER = os.environ.get('BOSSES_ROOM_DISCOVER') == '1'
ROOM_ENTRY = os.environ.get('BOSSES_ROOM_ENTRY', 'up')
ROOM_SUB = int(os.environ.get('BOSSES_ROOM_SUB', '0'))
def steps(text): return [[line.strip() for line in step.split(';') if line.strip()] for step in text.split('|')]
# the shelf with the figurines is to Sam's right, behind him, as the room's cutscene ends. Default discovery: turn
# right in four steps (about 135 degrees), walk to it in two, then the interactions to try: F held, E held, a click on
# the middle of the screen (a mouse-icon prompt), each with a picture.
# in the controllable room (`busy flags=PrivateRoom+StayPrivateRoom`) the prompt '4 Examine Figures' opens the
# figurines; from there the code+256 started the replay. These steps run in every launch (a picture after each).
ROOM_STEPS = steps(os.environ.get('BOSSES_ROOM_STEPS', 'tap 4;wait 3000'))
# BOSSES_ROOM_DISCOVER=1 runs these instead (the first launch only): the search for the figurines.
DISCOVER_STEPS = steps(os.environ.get('BOSSES_ROOM_DISCOVER_STEPS', '|'.join(
    ['look 1 0 400;wait 700'] * 4 + ['stick 0 1 1200;wait 700'] * 2 +
    ['key F 2000;wait 1500', 'key E 2000;wait 1500', 'point 0.5 0.5 1500 LMB;wait 1500'])))
# Once a menu is up (the UI kind `menu`, or a page other than unknown): pictures through it. Nightmares and Memories, then
# Nightmare Battles: guesses until the pictures show the menu (BOSSES_ROOM_MENU, same syntax).
ROOM_MENU = steps(os.environ.get('BOSSES_ROOM_MENU', 'wait 1500|tap ENTER;wait 2500|wait 1000|tap ENTER;wait 3000'))
SKIP = 'point 0.855 0.845 {} LMB'   # the cutscene's '<mouse> Skip' prompt, bottom right
SKIP_TRIES = 17
RESUME = 'point 0.51 0.866 1500 LMB'   # the replay's loading screen at 100% waits on '<mouse> Resume Game'
LOAD_TRIES = 40
NOT_TICKING_TRIES = 18   # reads while the mod does not tick on a long load (each about 10 s): three minutes
# A pad script's last wait ends as soon as the game shows what it waits for (`waitui STATE MS`, at most MS as before; a
# state that never comes reads `PAD script FAILED` where it read `finished`: the next UI read decides as before).
WAITUI = os.environ.get('BOSSES_WAITUI', '1') != '0'
def settle(ms, state): return f'waitui {state} {ms}' if WAITUI else f'wait {ms}'
WARM_READY = MODE == 'replay'
WARSHELLS = os.environ.get('BOSSES_WARSHELLS', '') == '1'
WARSHELLS_WAIT = int(os.environ.get('BOSSES_WARSHELLS_WAIT', '120'))
WARSHELLS_WATCH = int(os.environ.get('BOSSES_WARSHELLS_WATCH', '60'))
WARSHELLS_FREEZE = os.environ.get('BOSSES_WARSHELLS_FREEZE', '1') != '0'
if os.environ.get('BOSSES_WARSHELLS_FREEZE', '1') not in ('0', '1'):
    raise SystemExit('BOSSES_WARSHELLS_FREEZE: 1 (the freeze on, its default) or 0 (the control)')
if os.environ.get('BOSSES_WARSHELLS', '') not in ('', '0', '1'):
    raise SystemExit('BOSSES_WARSHELLS: 1 (replay mode, a Cliff war replay) or empty')
if WARSHELLS and (not REPLAY or not REPLAY.isdigit() or int(REPLAY) % 256 not in (36, 37, 38) or APPLIER
                  or not 10 <= WARSHELLS_WAIT <= 600 or not 0 <= WARSHELLS_WATCH <= 600):
    raise SystemExit('BOSSES_WARSHELLS=1 needs a Cliff war replay (BOSSES_REPLAY=292-294) without BOSSES_APPLIER; '
                     'BOSSES_WARSHELLS_WAIT s 10..600, BOSSES_WARSHELLS_WATCH s 0..600')
STAGES = {'replay': ['room', 'replay_start'] + (['warshells'] if WARSHELLS else ['roles', 'applier' if APPLIER else 'hits'] + (['defeat'] if DEFEAT else [])),
          'campaign': ['candidates', 'roles', 'hits'], 'map': []}[MODE]
if os.environ.get('BOSSES_HIGGS', '') not in ('', '0', '1', 'world'):
    raise SystemExit('BOSSES_HIGGS 1 (replay mode: group_boss_higgs; map mode: the Higgs probe inside the replay) or world (map mode: the open-world probe)')
if (HIGGSPROBE or HIGGSWORLD) and (not MAP or WARRIORS or WARWORLD or ARENAKEEP or SPAWNFAR or SPAWNFAR_DATA or MISSIONSTART or not 0 < HIGGS_M <= 100
                                   or HIGGS_PHASE not in (0, 1) or not 5 <= HIGGS_OBSERVE <= 600 or not 0 <= HIGGS_BODY_WAIT <= 900
                                   or not __import__('re').fullmatch(r'-?\d+(\.\d+)?(,-?\d+(\.\d+)?){2}', HIGGS_AT)):
    raise SystemExit('BOSSES_HIGGS=1|world with BOSSES_MAP=1 is the Higgs probe: without BOSSES_WARRIORS, BOSSES_ARENAKEEP, BOSSES_SPAWNFAR[_DATA] or '
                     'BOSSES_MISSIONSTART (world needs BOSSES_MAP=1); BOSSES_HIGGS_M metres 0..100, BOSSES_HIGGS_PHASE 0|1, BOSSES_HIGGS_OBSERVE s 5..600, '
                     'BOSSES_HIGGS_BODY_WAIT s 0..900, BOSSES_HIGGS_AT X,Y,Z')
entry('bosses', __doc__, __file__, lambda: dict(mode=MODE, saves=SAVES, warm_ready=WARM_READY, stages=STAGES, **(dict(codes=CODES) if MAP else {}),
                                                **(dict(warshells=dict(wait_s=WARSHELLS_WAIT, watch_s=WARSHELLS_WATCH, test='warshelltest 25',
                                                                       keys=['shot_sync', 'war_shells', 'war_shells_draw', 'war_shells_freeze'],
                                                                       freeze=WARSHELLS_FREEZE)) if WARSHELLS else {}),
                                                **(dict(probe=dict(at_s=PROBE_AT, late_s=PROBE_LATE, scan_m=PROBE_SCAN, pad_hit=PROBE_HIT,
                                                                   catcher_hit='catcher 110')) if MAP and PROBE else {}),
                                                **(dict(spawnprobe=dict(reads=['spawners_read.py --json'] + (['spawners_read.py --json --paths'] if SPAWNPROBE_PATHS else []),
                                                                        after='the boss is up, or its wait ran out')) if MAP and SPAWNPROBE else {}),
                                                **(dict(spawnfar=dict(at=SPAWNFAR_AT, steps=['catcherkeep T', 'catcherkept', f'goto {SPAWNFAR_AT}', 'catcherkept',
                                                                                             'catcherfar porter + 40 m east T (refused)', 'catcherfar porter + 40 m east T 1', 'catcherat_end 101', 'catcherfar_drop 1', 'catcherkept']))
                                                   if MAP and SPAWNFAR else {}),
                                                **(dict(spawnfar_data=dict(reads=['arena', 'kept', 'away'], route=SPAWNFAR_ROUTE,
                                                                           quit=steps(SPAWNFAR_QUIT), exit=SPAWNFAR_EXIT if SPAWNFAR_EXIT == 'none' else steps(SPAWNFAR_EXIT), scene=SPAWNFAR_SCENE))
                                                   if MAP and (SPAWNFAR or SPAWNFAR_DATA) else {}),
                                                **(dict(missioncheck=dict(ids=list(REPLAY_IDS), where=['world', 'world-flag1', 'room', 'room-flag1'])) if MAP and MISSIONCHECK else {}),
                                                **(dict(arenakeep=dict(wait_s=ARENAKEEP_WAIT, route=ARENAKEEP_ROUTE,
                                                    force=ARENAKEEP_FORCE, command='arenakeep 1' if ARENAKEEP_FORCE else 'arenakeep',
                                                    release='inside arenakeep 1: whale/titan unit live 0, native ids gone, no catcher slot links',
                                                    exit_gate='fresh arenakeep ready receipt and release verified for whale/titan; no refusal',
                                                    quit=steps(ARENAKEEP_QUIT), quit_live_verified=False, soft_steps=True,
                                                    steps=['catcherkeep T', 'arenakeep 1' if ARENAKEEP_FORCE else 'arenakeep',
                                                        'verify release (whale/titan) and arenakeep ready', 'catcherkept', 'bossdata_read',
                                                        'released boss: pictured pause Quit/Retire recipe (no Game Over wait); otherwise Game Over',
                                                        'settled private room (or load route: open world)', 'catcherkept', 'bossdata_read',
                                                        '30 s', 'catcherkept', 'bossdata_read', 'arenarestore', 'catcherkept', 'bossdata_read',
                                                        '20 s', 'catcherkept', 'bossdata_read', 'arenadrop', 'catcherfar_drop 1', 'catcherkept'],
                                                    **(dict(roomexit=dict(stages=[dict(step=n, what=w) for n, w in ROOMEXIT_STAGES],
                                                        commands=['roomexit', 'arenarestore', 'catcherkept', 'muleat 1', 'catcherfar X Y Z T',
                                                                  'catcherat_end 101', 'catcherfar_drop 0', 'arenadrop', 'catcherfar_drop 1', 'catcherkept'],
                                                        settle=ROOMEXIT_SETTLE, world_wait_s=ROOMEXIT_WAIT, tries=ROOMEXIT_TRIES,
                                                        observe_s=ROOMEXIT_OBSERVE, ahead_m=ROOMEXIT_AHEAD_M, live_verified=False,
                                                        pass_requires=['arenakeep_roomexit'], bossstate=FAR_PLAN,
                                                        on_failure='route_failed, log_tail (last 60 SPAWN/ROOM/JOB/FIGHT/REPLAY lines), then the drops and the standard ending'))
                                                       if ROOMEXIT else {}),
                                                    **(dict(storyload=dict(stages=[dict(step=n, what=w) for n, w in STORYLOAD_STAGES],
                                                        save=STORYLOAD_SAVE, number=save_number(STORYLOAD_SAVE), via=STORYLOAD_VIA, seeded=SAVES[:1] + [STORYLOAD_SAVE],
                                                        title_row=STORYLOAD_TITLE_ROW, list_keys=STORYLOAD_LIST, list_order=STORYLOAD_ORDER, taken_s=STORYLOAD_TAKEN, near=STORYLOAD_NEAR,
                                                        save_file=STORYLOAD_FILE, at=STORYLOAD_AT, ground=dict(tol_m=GROUND_TOL, radius_m=GROUND_RADIUS, wait_s=GROUND_WAIT, hop_m=GROUND_HOP),
                                                        commands=([] if STORYLOAD_VIA == 'title' else [f'roomload {save_number(STORYLOAD_SAVE)}'] if STORYLOAD_VIA == 'room' else
                                                                  ['roomexit', f'puppet.story load {save_number(STORYLOAD_SAVE)}']) +
                                                                 ['muleat 1', 'muleat 1', 'roomexit_state'] +
                                                                 ([f"puppet.ride goto {' '.join(f'{v:g}' for v in STORYLOAD_AT)}", 'muleat 1', 'muleat 1'] if STORYLOAD_AT else []) +
                                                                 ['catcherkept', 'arenarestore', 'catcherkept', 'muleat 1', 'catcherfar X Y Z T',
                                                                  f'catcherat_end {ROOMEXIT_END}', 'catcherfar_drop 0', 'arenadrop', 'catcherfar_drop 1', 'catcherkept'],
                                                        fallbacks=['a landing in the room after `title` goes on as `room`', 'a `roomload` not taken goes on as `world`'],
                                                        world_wait_s=ROOMEXIT_WAIT, observe_s=ROOMEXIT_OBSERVE, ahead_m=ROOMEXIT_AHEAD_M, live_verified=False,
                                                        mod='titanload (`roomload`, the held set after a load)', pass_requires=['arenakeep_storyload'], bossstate=FAR_PLAN,
                                                        on_failure='route_failed, log_tail (last 60 SPAWN/ROOM/JOB/FIGHT/REPLAY lines), then the drops and the standard ending'))
                                                       if STORYLOAD else {})))
                                                   if MAP and ARENAKEEP else {}),
                                                **(dict(warriors=dict(steps=[dict(step=n, what=w) for n, w in WARRIORS_STEPS],
                                                    commands=['humaninv', 'missioncheck 20615', 'missioncheck 25320', 'muleat 1', 'warriorat 1 X Y Z',
                                                              'replaycode CODE+256', 'humaninv', 'muleat 1', 'warriorat 1 X Y Z 0xRESOURCE', 'humaninv',
                                                              'warriorrelease', 'humaninv', 'warriorat 1 X Y Z 0xRESOURCE', 'humaninv', 'warriorrelease',
                                                              'humaninv', 'humaninv'],
                                                    metres=WARRIORS_M, observe_s=WARRIORS_OBSERVE, shots_s=list(WARRIORS_SHOTS), quit=steps(ARENAKEEP_QUIT),
                                                    live_verified=False, pass_requires=['warriors_route'],
                                                    findings=['world_refusal', 'battle_resource', 'spawn_worked', 'release_worked', 'respawn_worked',
                                                              'rerelease_worked', 'slot_reused', 'unloaded'],
                                                    on_failure='failed, log_tail (last 60 SPAWN/HUMAN/WARRIOR/REPLAY lines); the release, the quit and the standard ending still run'))
                                                   if MAP and WARRIORS else {}),
                                                **(dict(warriors_world=dict(stages=[dict(step=n, what=w) for n, w in WARWORLD_STAGES],
                                                    commands=['humaninv', 'missioncheck 20615', 'missioncheck 25320', 'muleat 1', 'warriorat 1 X Y Z',
                                                              'replaycode CODE+256', 'humaninv', 'warriorkeep [0xRESOURCE]', 'warriorkept', 'humaninv',
                                                              'warriorkept', *(['muleat 1', 'muleat 1'] if WARWORLD_LOAD else ['roomexit']),
                                                              f"puppet.ride goto {WARWORLD_AT.replace(',', ' ')}", 'muleat 1', 'muleat 1',
                                                              'warriorkept', 'warriorrestore', 'warriorkept', 'humaninv', 'muleat 1', 'warriorat 1 X Y Z',
                                                              'warriorbody', 'humaninv', 'humaninv', 'warriorrelease', 'warriordrop', 'warriorkept'],
                                                    at=WARWORLD_AT, metres=WARRIORS_M, observe_s=WARWORLD_OBSERVE, shots_s=list(WARWORLD_SHOTS),
                                                    body_wait_s=WARWORLD_BODY_WAIT, quit=steps(ARENAKEEP_QUIT), world_wait_s=ROOMEXIT_WAIT,
                                                    tries=ROOMEXIT_TRIES, settle=ROOMEXIT_SETTLE, live_verified=False, pass_requires=['warriors_world'],
                                                    exit=WARWORLD_EXIT, ground=dict(tol_m=GROUND_TOL, radius_m=GROUND_RADIUS, wait_s=GROUND_WAIT, hop_m=GROUND_HOP),
                                                    **(dict(load=dict(save=STORYLOAD_SAVE, number=save_number(STORYLOAD_SAVE), via=STORYLOAD_VIA,
                                                                      seeded=SAVES[:1] + [STORYLOAD_SAVE], title_row=STORYLOAD_TITLE_ROW, list_keys=STORYLOAD_LIST,
                                                                      list_order=STORYLOAD_ORDER, taken_s=STORYLOAD_TAKEN, near=STORYLOAD_NEAR, save_file=STORYLOAD_FILE,
                                                                      fallbacks=['a landing in the room after `title` goes on as `room` (`roomload N`)',
                                                                                 'a `roomload` not taken goes on as `world` (`roomexit`, `puppet.story load N`)']))
                                                       if WARWORLD_LOAD else {}),
                                                    findings=['world_refusal', 'kept', 'exited', 'restored', 'body_loaded', 'spawned', 'realized',
                                                              'released', 'dropped', 'reached', 'restore_refusal', 'spawn_refusal'],
                                                    on_failure='failed, log_tail (last 80 SPAWN/HUMANINV/WARRIORBODY/ROOMEXIT/REPLAY lines); once warriorkeep '
                                                               'was sent the cleanup (warriorrelease, warriordrop) still runs, then the standard ending'))
                                                   if MAP and WARWORLD else {}),
                                                **(dict(**{'higgs_world' if HIGGSWORLD else 'higgs_probe': dict(
                                                    stages=[dict(step=n, what=w) for n, w in (HIGGSWORLD_STAGES if HIGGSWORLD else HIGGS_STAGES)],
                                                    commands=['replaycode CODE+256', 'higgsinv', 'higgskeep', 'higgskept'] +
                                                             (['higgskept', 'muleat 1', 'muleat 1', f"puppet.ride goto {HIGGS_AT.replace(',', ' ')}", 'muleat 1', 'muleat 1',
                                                               'higgskept', 'higgsinv', 'higgsrestore', 'higgskept'] if HIGGSWORLD else []) +
                                                             ['muleat 1', f'higgsat X Y Z {HIGGS_PHASE}', 'higgsinv', 'bossstate', 'higgsinv', 'higgsrelease', 'higgsinv'] +
                                                             ([] if HIGGSWORLD else ['higgsinv', 'higgskept']) + ['higgsdrop', 'higgskept'],
                                                    mission=20615, packed_code=290, metres=HIGGS_M, phase=HIGGS_PHASE, observe_s=HIGGS_OBSERVE, shots_s=list(HIGGS_SHOTS),
                                                    quit=steps(ARENAKEEP_QUIT), live_verified=False, mod='higgs (higgsinv, higgskeep, higgskept, higgsrestore, higgsdrop, higgsat, higgsrelease)',
                                                    pass_requires=['higgs_world' if HIGGSWORLD else 'higgs_probe'],
                                                    **(dict(at=HIGGS_AT, body_wait_s=HIGGS_BODY_WAIT, world_wait_s=ROOMEXIT_WAIT,
                                                            ground=dict(tol_m=GROUND_TOL, radius_m=GROUND_RADIUS, wait_s=GROUND_WAIT, hop_m=GROUND_HOP),
                                                            load=dict(save=STORYLOAD_SAVE, number=save_number(STORYLOAD_SAVE), via=STORYLOAD_VIA, seeded=SAVES[:1] + [STORYLOAD_SAVE],
                                                                      title_row=STORYLOAD_TITLE_ROW, list_keys=STORYLOAD_LIST, list_order=STORYLOAD_ORDER, taken_s=STORYLOAD_TAKEN,
                                                                      near=STORYLOAD_NEAR, save_file=STORYLOAD_FILE)) if HIGGSWORLD else {}),
                                                    findings=['inventory', 'kept', 'exited', 'restored', 'body_loaded', 'created', 'released', 'dropped', 'reached',
                                                              'keep_refusal', 'restore_refusal', 'spawn_refusal', 'release_refusal', 'drop_refusal', 'porter_hurt', 'boundary'],
                                                    soft='a clean refusal by the mod is a finding and ends the stages that depend on it; a crash, a fault record, an unanswered '
                                                         'command, a failed way out of the replay or a created actor left unreleased fails',
                                                    on_failure='failed, log_tail (last 80 SPAWN/HIGGS/HUMANINV/REPLAY lines); once higgskeep was sent the cleanup '
                                                               '(higgsrelease, higgsdrop) still runs, then the standard ending')})
                                                   if MAP and (HIGGSPROBE or HIGGSWORLD) else {}),
                                                **(dict(missionstart=dict(ids=MISSIONSTART, wait_s=MISSIONSTART_WAIT, at=MISSIONSTART_AT, by_code=MISSION_BY_CODE)) if MAP and MISSIONSTART else {}),
                                                **({} if WARM_READY else dict(warm_refusal='campaign and map modes launch the games '
                                                   'themselves (a launch per checkpoint or code): BOSSES_REPLAY=CODE runs warm')),
                                                **(dict(code=REPLAY, higgs=HIGGS, cliff=CLIFF, godmode=GODMODE, strike=STRIKE) if REPLAY else {}),
                                                **(dict(defeat=dict(wait_s=DEFEAT_WAIT, rounds=DEFEAT_ROUNDS,
                                                    lower='puppet.cargo storybosshit 100+N on the owner (dev aid) to under one relayed hit',
                                                    blow='puppet.cargo bossstrike 500 on the visitor (its frozen copy, the game\'s hit path, relayed)',
                                                    reads=['boss (both): AfterBeatBoss, Cliff state 2 / Higgs phase 3, life', 'BOSSMIRROR copy defeat lines'],
                                                    live_verified=False)) if DEFEAT else {}),
                                                **(dict(applier=dict(mode=APPLIER, kind=APPLIER_KIND, attack=hex(APPLIER_ATTACK[APPLIER_KIND]),
                                                    raw=APPLIER_RAW[APPLIER_KIND], players=(1 if APPLIER_SOLO else 2),
                                                    factor=(1.0 if APPLIER in ('control', 'solo') else round(APPLIER_FACTOR, 4)),
                                                    control=APPLIER in ('control', 'solo'), one_player=APPLIER_SOLO, tolerance=APPLIER_TOL,
                                                    reads=['puppet.cargo bossstrike 500', 'puppet.cargo bossapplier'],
                                                    expects=('raw (one player in the fight: damageScale(1) is 1.0)' if APPLIER_SOLO else
                                                             'raw (group_boss_scale false)' if APPLIER == 'control' else 'raw*damageScale(2)'),
                                                    live_verified=False)) if APPLIER else {}),
                                                **(dict(room=dict(path=ROOM_PATH, entry=ROOM_ENTRY, sub=ROOM_SUB, discover=ROOM_DISCOVER,
                                                                  steps=DISCOVER_STEPS if ROOM_DISCOVER else ROOM_STEPS))
                                                   if MAP or REPLAY else {})))
import re
import subprocess
import time
import traceback
from feature_smoke import parallel
from group_live import Live, until, SHOWN, NOT_TICKING, NOT_TICKING_MARK
from group_features_read import first_lives_equal
live = Live('bosses', __import__('sys').argv[1], 47995)
runtime, mods, originals = live.runtime, live.mods, live.originals
check, report, ds, log, since = live.check, live.report, live.ds, live.log, live.since
report['mode'] = MODE
WAIT = int(os.environ.get('BOSSES_WAIT', '150'))
WATCH_S = float(os.environ.get('BOSSES_WATCH_S', '0'))   # replay: seconds the fight runs untouched before the hits (a boss's own attacks)
WALK_MS = int(os.environ.get('BOSSES_WALK_MS', '8000'))
LETTERS = 'abcdefghijklmnop'
if not 1 <= len(SAVES) <= 3 or not all(re.fullmatch(r'(auto|manual|quick)save\d+', s) for s in SAVES):
    raise SystemExit('BOSSES_SAVE / BOSSES_ROOM_SAVE: one to three checkpoint folders of the `full` baseline, comma-separated')
if ROOM_PATH not in ('terminal', 'mod') or ROOM_ENTRY not in ('up', 'down') or not 0 <= ROOM_SUB <= 5:
    raise SystemExit('BOSSES_ROOM_PATH terminal|mod, BOSSES_ROOM_ENTRY up|down, BOSSES_ROOM_SUB 0..5')
if MAP and REPLAY:
    raise SystemExit('BOSSES_MAP and BOSSES_REPLAY are two runs')
if CAMPAIGN and (MAP or REPLAY):
    raise SystemExit('BOSSES_CAMPAIGN is a run of its own (no BOSSES_MAP, no BOSSES_REPLAY)')
if not all(re.fullmatch(r'\d+', c) and 31 <= int(c) % 256 <= 0x3f for c in CODES + ([REPLAY] if REPLAY else [])) or not 1 <= len(CODES) <= 16:
    raise SystemExit('menu codes are 31 (0x1f) + row, at most 0x3f, plus 256 for the flag call; at most sixteen to map')
if WARRIORS and (not MAP or ARENAKEEP or SPAWNFAR or SPAWNFAR_DATA or MISSIONSTART or not 0 < WARRIORS_M <= 100 or not 5 <= WARRIORS_OBSERVE <= 600):
    raise SystemExit('BOSSES_WARRIORS=1 is for map mode (BOSSES_MAP=1), without BOSSES_ARENAKEEP, BOSSES_SPAWNFAR[_DATA] or BOSSES_MISSIONSTART; '
                     'BOSSES_WARRIORS_M metres 0..100, BOSSES_WARRIORS_OBSERVE s 5..600')
if os.environ.get('BOSSES_WARRIORS', '') not in ('', '0', '1', 'world'):
    raise SystemExit('BOSSES_WARRIORS 1 (inside the Cliff replay) or world (the open-world route)')
if WARWORLD and (not MAP or ARENAKEEP or SPAWNFAR or SPAWNFAR_DATA or MISSIONSTART or not 0 < WARRIORS_M <= 100 or not 5 <= WARWORLD_OBSERVE <= 600
                 or not 0 <= WARWORLD_BODY_WAIT <= 900 or not re.fullmatch(r'-?\d+(\.\d+)?(,-?\d+(\.\d+)?){2}', WARWORLD_AT)):
    raise SystemExit('BOSSES_WARRIORS=world is for map mode (BOSSES_MAP=1), without BOSSES_ARENAKEEP, BOSSES_SPAWNFAR[_DATA] or BOSSES_MISSIONSTART; '
                     'BOSSES_WARRIORS_AT X,Y,Z, BOSSES_WARRIORS_M metres 0..100, BOSSES_WARRIORS_OBSERVE s 5..600, BOSSES_WARRIORS_BODY_WAIT s 0..900')
if SPAWNPROBE and not MAP:
    raise SystemExit('BOSSES_SPAWNPROBE=1 is for map mode (BOSSES_MAP=1)')
if MISSIONSTART and not (MAP and all(re.fullmatch(r'\d+', m) and int(m) in REPLAY_IDS for m in MISSIONSTART) and len(MISSIONSTART) <= 17):
    raise SystemExit('BOSSES_MISSIONSTART: replay ids (game_offsets.md "Boss replays"), comma-separated, in map mode (BOSSES_MAP=1)')
if ARENAKEEP_ROUTE not in ('room', 'load', 'roomexit', 'storyload'):
    raise SystemExit('BOSSES_ARENAKEEP_ROUTE room|load|roomexit|storyload')
if SPAWNFAR_EXIT == 'mod':
    raise SystemExit("BOSSES_SPAWNFAR_EXIT=mod: the mod's direct private room exit crashed the game and is refused")
if SPAWNFAR_ROUTE not in ('goto', 'room'):
    raise SystemExit('BOSSES_SPAWNFAR_ROUTE goto|room')
if (SPAWNFAR or SPAWNFAR_DATA) and not (MAP and re.fullmatch(r'-?\d+(\.\d+)?(,-?\d+(\.\d+)?){2}', SPAWNFAR_AT)):
    raise SystemExit('BOSSES_SPAWNFAR=1 is for map mode (BOSSES_MAP=1); BOSSES_SPAWNFAR_AT X,Y,Z')
if PROBE and not (MAP and re.fullmatch(r'\d+(\.\d+)?', PROBE_SCAN) and float(PROBE_SCAN) <= 2000):
    raise SystemExit('BOSSES_PROBE=1 is for map mode (BOSSES_MAP=1); BOSSES_PROBE_SCAN metres 0..2000')

def configure(c, slot):
    c.update(group_bosses=True)
    if MAP or REPLAY:   # replays read as story bosses (in map mode the lone owner logs the kind it reads)
        c.update(group_boss_replays=True)
    if HIGGS:   # Higgs's reader is off by default (unverified); its unit RVA is the mod's measured default
        c.update(group_boss_higgs=True)
    if CLIFF:   # Cliff's likewise (his unit RVA is the type record's, not yet seen live)
        c.update(group_boss_cliff=True)
    if WARSHELLS:   # the war shells sent, and drawn on the other game (their defaults, explicit here)
        c.update(shot_sync=True, war_shells=True, war_shells_draw=True, war_shells_freeze=WARSHELLS_FREEZE)
    if GODMODE:   # the Sams outlive the boss's own fire (lab only)
        c.update(lab_godmode=True)
    if APPLIER:   # the applier acceptance fixes the scale's state: on (2 players) or off (the control baseline)
        c.update(group_boss_scale=(APPLIER != 'control'))   # explicit on/off, never left to the reader's default


def boss(slot):
    try: return live.reader(slot, 'boss')
    except RuntimeError as e: return dict(error=str(e)[-200:], boss_battle=False, catchers=[])

def bosses(slots=(0, 1)):
    snapshots = [boss(s) for s in slots]
    report['latest_boss'] = snapshots
    return snapshots

def group(slot):
    r = runtime.run(slot)
    return runtime.reader(slot, 'group_play_read.py', 'status', f"{r['created']:x}")['status']['group_bosses']

def in_battle(replay=False):
    # A replay counts with its catchers (or Higgs) up whether or not it sets BossBattle (replays set it).
    return all((s['catchers'] or human(s)) and (replay or s['boss_battle']) for s in bosses())

def in_battle_one(slot, replay=False):
    """One copy's fight is up (the solo applier control starts the replay on s0 alone)."""
    s = boss(slot)
    return bool((s.get('catchers') or human(s)) and (replay or s.get('boss_battle')))

def human(snapshot):   # 'higgs' or 'cliff' when that boss's life is read, else None
    return next((n for n in ('higgs', 'cliff') if (snapshot.get(n) or {}).get('percent') is not None), None)

def human_life(snapshot):   # (kind, life units, full life) for the one human boss read, else (None, None, None)
    name = human(snapshot); row = (snapshot.get(name) or {}) if name else {}
    return name, row.get('life'), row.get('full')

def damage_scale(players):
    """The mod's bossmirror::damageScale (bossmirror_rules.h): 1/(1+0.5(n-1)), never below 0.1."""
    return max(0.1, 1.0 / (1.0 + 0.5 * (players - 1)))

def applier_receipt(text):
    """A `bossapplier` line: the native applier entry's attack, raw life damage, output, armed target and call count."""
    m = re.search(r'^BOSSAPPLIER (cliff|higgs) attack 0x([0-9a-f]+) raw ([-\d.]+) out ([-\d.]+) factor ([-\d.]+) '
                  r'target (matched|unarmed) (scaled|unchanged) calls (\d+)', text or '', re.M)
    return None if not m else dict(kind=m.group(1), attack=int(m.group(2), 16), raw=float(m.group(3)), out=float(m.group(4)),
                                   factor=float(m.group(5)), target=m.group(6) == 'matched', scaled=m.group(7) == 'scaled',
                                   calls=int(m.group(8)))

def applier_scale_line(text, kind):
    """The owner's last armed applier scale line (`BOSSMIRROR kind damage scale: 0.67 (2 players)`), or None."""
    rows = re.findall(rf'^BOSSMIRROR {kind} damage scale: ([0-9.]+) \((\d+) players\)', text or '', re.M)
    return dict(factor=float(rows[-1][0]), players=int(rows[-1][1])) if rows else None

def picture(slot, name):   # for the record only: never judged
    try: return ds(slot, 'shot', name)[-160:]
    except Exception as e: return 'no picture: ' + str(e)[-120:]

def brief(slots=(0, 1)):
    return [dict(states=s.get('states'), catchers=s.get('catchers'), higgs=s.get('higgs'), cliff=s.get('cliff'), error=s.get('error'))
            for s in bosses(slots)]

def replay_lines(slot):
    return re.findall(r'^REPLAY boss replay runs (-?\d), BossBattle (\d)', log(slot), re.M)

def playing(slot):
    """The last UI state of SLOT's log is the world itself (gameplay, world=1, no load, cutscene, menu or terminal)."""
    from group_live import in_world
    states = re.findall(r'^UI state: .*$', log(slot), re.M)
    return bool(states) and states[-1].startswith('UI state: gameplay') and in_world(states[-1]) and 'world=1' in states[-1]

def seeded_saves(save):
    """savebase's --only for a launch: the checkpoint itself; on the routes that load a world save by name (arenakeep's
    storyload, the open-world warriors) also that save."""
    return f'{save},{STORYLOAD_SAVE}' if MAP and (ARENAKEEP and STORYLOAD or WARWORLD_LOAD or globals().get('HIGGSWORLD')) else save


def launch(index, save, slots, seen):
    """Stop what runs, keep one checkpoint in each slot, launch with the next tag letter; True when all are in the world."""
    if index:
        for slot in slots: ds(slot, 'stop')
    for slot in slots:
        # savebase refuses while a ds.exe runs: the stop can take a moment to show in the task list.
        seen[f'saves_s{slot}'] = bool(until(lambda slot=slot: subprocess.run(['python3', str(live.tools / 'savebase.py'), f's{slot}',
            'full', '--only', seeded_saves(save)], capture_output=True).returncode == 0, 60, 3))
    live.tag = live.tag[:-1] + LETTERS[index]
    for slot in sorted(slots, reverse=True):
        try:   # a save the game cannot load must not end the other tries
            ds(slot, 'launch')
            seen[f'in_world_s{slot}'] = 'AUTO in game' in ds(slot, 'wait', 'AUTO in game', '240')
            if len(slots) == 1 and seen[f'in_world_s{slot}']:
                # Map mode: `AUTO in game` can come before the save's own load ends (2026-11-23: 40 s
                # more); the room recipe's keys must not go into a loading screen. Recorded, not judged.
                waited = time.monotonic()
                seen[f'playing_s{slot}'] = bool(until(lambda slot=slot: playing(slot), int(__import__('os').environ.get('BOSSES_PLAY_WAIT', '120'))))
                seen[f'playing_after_s{slot}'] = round(time.monotonic() - waited)
        except RuntimeError as e:
            seen[f'in_world_s{slot}'] = False; seen[f'launch_error_s{slot}'] = str(e)[-300:]
    return all(seen[f'in_world_s{slot}'] for slot in slots)

def candidate(index, save):
    """Campaign mode: one checkpoint in both copies; True when both are in BossBattle with a catcher."""
    seen = report.setdefault('candidates', {})[save] = {}
    if not launch(index, save, (0, 1), seen):
        return False
    seen['both_shown'] = bool(until(lambda: all(re.search(SHOWN, log(s)) for s in (0, 1)), 90))
    for slot in (0, 1):
        # `replay 0` starts no mission: it only turns on the watcher that logs fact 12 (a private-room replay) beside
        # BossBattle from the game thread (mod.cpp tickReplayWatch).
        ds(slot, 'cmd', 'puppet.cargo', 'replay', '0')
    seen['ready'] = all(until(lambda s=s: 'STORYBOSS ready' in log(s), 30) for s in (0, 1))
    seen['pictures_in_world'] = [picture(s, save + '-inworld') for s in (0, 1)]
    seen['at_start'] = brief()
    if not until(in_battle, WAIT):
        first = next((c for c in bosses()[0]['catchers'] if c.get('at')), None)
        if first:   # walk both toward s0's nearest catcher
            seen['trigger'] = dict(walk_to=first['at'])
            walkers = [subprocess.Popen(['python3', '-B', str(live.tools / 'walkto.py'), str(s), runtime.active[s],
                       str(first['at'][0] + 3 * s), str(first['at'][1]), '6'], stdout=subprocess.PIPE, text=True) for s in (0, 1)]
            seen['walks'] = [w.communicate(timeout=240)[0][-160:] for w in walkers]
        else:       # nothing to walk to: both forward, as a player leaving the checkpoint would (walkto.py --ahead:
            # rays and a stuck check, WALK_MS the time budget at about 1.5 m/s)
            seen['trigger'] = dict(forward_ms=WALK_MS)
            walkers = [subprocess.Popen(['python3', '-B', str(live.tools / 'walkto.py'), str(s), runtime.active[s],
                       '--ahead', f'{WALK_MS / 1000 * 1.5:.1f}', '1.5'], stdout=subprocess.PIPE, text=True) for s in (0, 1)]
            seen['walks'] = [w.communicate(timeout=240)[0][-160:] for w in walkers]
        until(in_battle, 90)
    seen['pictures_after_wait'] = [picture(s, save + '-after') for s in (0, 1)]
    seen['at_end'] = brief()
    seen['boss_battle'] = in_battle()
    return seen['boss_battle']

def started(slot, mark):
    return any(f == '1' for f, _ in re.findall(r'^REPLAY boss replay runs (-?\d), BossBattle (\d)', log(slot)[mark:], re.M))

def ui(slot):   # the mod's `UI state:` line, written on request (read-only), as lockers' ui_line
    mark = len(log(slot))
    try:
        ds(slot, 'cmd', 'puppet.ui', 'state')
    except RuntimeError as error:   # a long load where the mod does not tick is loading, never fatal
        if NOT_TICKING_MARK in str(error): return NOT_TICKING
        raise
    def got():
        lines = re.findall(r'^UI state: .*$', log(slot)[mark:], re.M); return lines[-1] if lines else None
    return until(got, 8) or ''

def pad_done(slot, lines):   # a pad script, waited for until the mod says it finished (lockers' pad_done)
    mark = len(log(slot))
    try:
        ds(slot, 'pad', *lines)
    except RuntimeError as error:
        if NOT_TICKING_MARK in str(error): return 'not taken: mod not ticking'
        raise
    m = until(lambda: re.search(r'PAD script (finished|FAILED|refused)[^\n]*', log(slot)[mark:]), 60)
    return m.group(0) if m else 'no PAD line in 60 s'

def room_step(slot, seen, name, lines, what):
    rec = dict(name=name, keys=list(lines), what=what)
    if lines: rec['pad'] = pad_done(slot, lines)
    rec['ui'] = ui(slot)[:240]
    rec['picture'] = picture(slot, f'room-{name}')   # for the record only: never judged
    seen.setdefault('room_steps', []).append(rec)
    return rec['ui']

def enter_room(slot, seen, discover=False):
    """Into the private room the game's own way (terminal, last entry, sub-menu); True when the UI is out of the
    terminal and the load. The pictures say where Sam is: PrivateRoom alone was set by the mod's request too."""
    if ROOM_PATH == 'mod':
        ds(slot, 'cmd', 'puppet.cargo', 'privateroom', '1'); time.sleep(25)
        return True
    # The lockers recipe: settle (C twice), then F held at the terminal the save loads beside.
    state = room_step(slot, seen, '00-terminal', ['tap C', 'wait 800', 'tap C', 'wait 800', 'key F 2000', settle(3500, 'TerminalOperation')],
                      'settle, F hold')
    # the visitor's settle left Sam sitting (prompts Massage Shoulders/Sleep/Stand Up), so F never opened it.
    # C toggles sitting: one more C then F, and if that sat him down, another C then F; one of the two is standing.
    for retry in (1, 2):
        if 'TerminalOperation' in state: break
        state = room_step(slot, seen, f'00-terminal-retry{retry}', ['tap C', 'wait 1500', 'key F 2000', settle(3500, 'TerminalOperation')],
                          'C (sit toggle), F hold')
    seen['terminal_open'] = 'TerminalOperation' in state
    if not seen['terminal_open']:
        return False
    # right after the terminal opens the first arrow can be lost: settle 2 s first.
    entry = ['wait 2000', 'tap UP', 'wait 700'] if ROOM_ENTRY == 'up' else ['wait 2000'] + ['tap DOWN', 'wait 700'] * 9
    room_step(slot, seen, '01-last-entry', entry, 'Private Room/Firing Range: ' + ('UP once (wraps)' if ROOM_ENTRY == 'up' else '9 DOWNs'))
    room_step(slot, seen, '02-entered', ['tap ENTER', 'wait 2500'], 'ENTER: the sub-menu (Private Room / Firing Range)')
    room_step(slot, seen, '03-chosen', ['tap DOWN', 'wait 700'] * ROOM_SUB + ['tap ENTER', 'wait 3000'], f'{ROOM_SUB} DOWNs, ENTER')
    # 'Rest in Private Room' asks 'Enter private room?' with OK highlighted: confirm it.
    room_step(slot, seen, '03b-confirm', ['tap ENTER', settle(3000, 'loading|cutscene')], 'ENTER on OK (Enter private room?)')
    def loaded_state(state):
        # `UI state: KIND flags=A,B page=.. world=..`: out of the terminal and past the load (kind loading, Loading,
        # AreaChanging, WaitCloseLoadingScreen).
        busy = ('TerminalOperation', 'Loading', 'AreaChanging', 'WaitCloseLoadingScreen')
        return state if state and not state.startswith('UI state: loading') and not any(b in state for b in busy) else None
    state = live.wait_ui(slot, lambda u: bool(loaded_state(u)), 90)
    room_step(slot, seen, '04-room', [], 'after the load')
    # the room opens with a cutscene (`cutscene flags=PrivateRoom+Cutscene`) and a '<mouse> Skip' prompt. Click it
    # (a click, then a held press, in turn: a first press may only show the prompt) while the UI says cutscene, up to
    # 60 s, then wait for the controllable room.
    skips = []
    for _ in range(SKIP_TRIES):   # about 3.5 s each with the UI read: about 60 s
        state = ui(slot)
        if not ('Cutscene' in state or state.startswith('UI state: cutscene')): break
        pad_done(slot, [SKIP.format(1500 if len(skips) % 2 == 0 else 3000), settle(1500, '!cutscene')])
        skips.append(state[:160])
    seen['skips'] = skips
    state = live.wait_ui(slot, lambda u: controllable(u) and 'PrivateRoom' in u, 30)
    seen['room_state'] = room = state or ui(slot)[:240]
    room_step(slot, seen, '05-controllable', [], 'after the skips')
    if discover:
        seen['menu_at'] = None
        for i, lines in enumerate(DISCOVER_STEPS):
            state = room_step(slot, seen, f'{6 + i:02d}-look', lines, 'discovery: ' + '; '.join(lines))
            if menu_up(state):   # stop at the first step that opened a menu: the interaction found
                seen['menu_at'] = i
                for j, keys in enumerate(ROOM_MENU):
                    room_step(slot, seen, f'{6 + i}-menu-{j}', keys, 'menu: ' + '; '.join(keys))
                break
    else:
        last = ''
        for i, lines in enumerate(ROOM_STEPS):
            last = room_step(slot, seen, f'{6 + i:02d}-step', lines, 'room: ' + '; '.join(lines))
        # the copy whose '4 Examine Figures' press was lost stayed `busy PrivateRoom` and its replay code did
        # nothing; the other showed the figures view (`cutscene flags=PrivateRoom+Cutscene`). Check, look again, press again.
        if any('tap 4' in line for lines in ROOM_STEPS for line in lines):
            for retry in (1, 2):
                if 'Cutscene' in last: break
                time.sleep(1.5); last = ui(slot)
                if 'Cutscene' in last: break
                last = room_step(slot, seen, f'06-figures-retry{retry}', ['tap 4', 'wait 3000'], 'figures view not open: 4 again')
            seen['figures_open'] = 'Cutscene' in last
    return controllable(room) and 'PrivateRoom' in room

def controllable(state):   # PrivateRoom is a stopping state: the controllable room reads `busy`, the world `gameplay`
    return bool(state) and state.startswith(('UI state: gameplay', 'UI state: busy')) and 'Cutscene' not in state

def through_loading(slot, seen):
    """After a replay starts: its load, the 'Resume Game' button at 100 %, any cutscene, then play."""
    seen['load_began'] = bool(live.wait_ui(slot, lambda u: u.startswith('UI state: loading'), 30))
    clicks, still = [], 0
    for _ in range(LOAD_TRIES + NOT_TICKING_TRIES):   # about 3 s an action (two minutes), 10 s a not-ticking read
        state = ui(slot)
        if state == NOT_TICKING:   # s1 on the whale's long load; nothing can be clicked, keep waiting
            still += 1
            if still > NOT_TICKING_TRIES: break
            clicks.append(state[:120]); time.sleep(2); continue
        if 'ui_demo_pause_menu_view' in state:
            # the Skip click can open the cutscene's Pause dialog (Continue highlighted, Skip to its right).
            pad_done(slot, ['tap RIGHT', 'wait 600', 'tap ENTER', 'wait 1500'])
        elif state.startswith('UI state: loading') or 'ui_loading_screen_menu_view' in state:
            pad_done(slot, [RESUME, settle(1000, '!loading')])
        elif 'Cutscene' in state or state.startswith('UI state: cutscene'):
            pad_done(slot, [SKIP.format(1500), settle(1000, '!cutscene')])
        elif controllable(state):
            break
        else:
            time.sleep(2)
        clicks.append(state[:120])
    seen['load_clicks'] = clicks
    seen['not_ticking_reads'] = still
    seen['play_state'] = state = ui(slot)[:240]
    # s0's code never started and its room (`busy flags=PrivateRoom+StayPrivateRoom`) counted as play: play is out
    # of the room.
    return controllable(state) and 'PrivateRoom' not in state

def menu_up(state):   # a menu over the room: the UI kind, or a page the reader names (unknown in play)
    return state.startswith('UI state: menu') or bool(re.search(r' page=(?!unknown)\S+', state)) and 'flags=PrivateRoom' in state

def probe_read(kind, *args):   # the boss probe on s0; a failed read is recorded, never the end of the map
    try: return runtime.reader(0, 'bossprobe_read.py', kind, *args)
    except Exception as e: return dict(error=str(e)[-400:])

def probe_brief(row):
    """What a probe says at a glance: states, catchers, the units of unknown kind (vtable:live/count), top candidates."""
    if 'error' in row and 'units' not in row: return dict(error=row['error'][-200:])
    return dict(at_s=row.get('at_s'), states=(row.get('state') or {}).get('states'),
                catchers=[c.get('kind') for c in (row.get('catchers') or {}).get('catchers', [])],
                unknown_units=[f"{u['vtable']}:{u.get('cls')}:{u['live']}/{u.get('count')}" for u in row.get('units', [])
                               if not u.get('known') and u['live']],
                candidates=[{k: c.get(k) for k in ('id', 'unit_vtable', 'unit_live', 'cls', 'full', 'percent', 'distance')}
                            for c in row.get('boss_candidates', [])[:3]],
                bosses=[dict(id=b.get('id'), **{k: [{f: t.get(f) for f in ('life', 'full', 'percent', 'phase', 'flags', 'queued', 'state',
                                                                              'low_life', 'game_ratio', 'owner_ok', 'error') if f in t}
                                                     for t in (v if isinstance(v, list) else [v])]
                                                for k, v in b.items() if k != 'id'}) for b in row.get('bosses', [])],
                records=row.get('catcher_records'),
                blood=(row.get('porter_blood') or {}).get('value'))

def probe_code(seen):
    """BOSSES_PROBE: the probe at 3 s and 10 s after play (the scan beside the second), after BOSSES_PROBE_HIT, and at
    PROBE_LATE s after play."""
    from concurrent.futures import ThreadPoolExecutor
    rows = seen['probes'] = {}; t0 = time.monotonic(); scan = None
    with ThreadPoolExecutor(1) as pool:
        for at in PROBE_AT:
            time.sleep(max(0, t0 + at - time.monotonic()))
            if at == PROBE_AT[-1] and float(PROBE_SCAN) > 0:
                scan = pool.submit(probe_read, 'scan', PROBE_SCAN)
            rows[f't{at}'] = dict(probe_read('actors'), at_s=round(time.monotonic() - t0, 1))
        if scan:
            rows['scan'] = scan.result()
    seen['probe_scan_outside_actor_manager'] = rows.get('scan', {}).get('outside_actor_manager')
    if PROBE_HIT:
        hit = pad_done(0, PROBE_HIT); time.sleep(2)
        rows['after_pad_hit'] = dict(probe_read('actors'), hit=hit, at_s=round(time.monotonic() - t0, 1))
    time.sleep(max(0, t0 + PROBE_LATE - time.monotonic()))
    rows[f't{PROBE_LATE}'] = dict(probe_read('actors'), at_s=round(time.monotonic() - t0, 1))
    seen['probe_summary'] = {label: probe_brief(row) for label, row in rows.items() if label != 'scan'}

def spawn_read(seen):
    """BOSSES_SPAWNPROBE: the open-world spawner reader on s0 inside the replay (a failed read is recorded, never the
    end of the map)."""
    from spawnprobe_smoke import summary
    for key, args, timeout in (('spawners', ('--json',), 90), ('spawners_paths', ('--json', '--paths'), 240))[:2 if SPAWNPROBE_PATHS else 1]:
        try: read = runtime.reader(0, 'spawners_read.py', *args, timeout=timeout)
        except Exception as e: read = dict(error=str(e)[-400:])
        seen[key] = read
        seen[key + '_summary'] = dict(error=read['error'][-200:]) if 'error' in read else summary(read)

ROOM_BUSY = ('DirectIntoPrivateRoom', 'Loading', 'Setup', 'SystemPause', 'Cutscene', 'AreaChanging', 'WaitCloseLoadingScreen', 'GameOver', 'BossBattle')


def room_settled(state):
    """The private room as the mod's exit guard wants it: PrivateRoom with StayPrivateRoom, controllable, none of
    the load, setup, pause, cutscene or direct-entry flags."""
    flags = (re.search(r' flags=(\S+)', state or '') or [None, ''])[1].split('+')
    return controllable(state) and 'PrivateRoom' in flags and 'StayPrivateRoom' in flags and not any(f in flags for f in ROOM_BUSY)


def settle_room(slot, skips):
    """Through the room's loading screen (Resume Game), its cutscene and its pause menu until the room is settled; the last UI state."""
    for _ in range(LOAD_TRIES):
        state = ui(slot)
        if room_settled(state): break
        if 'ui_demo_pause_menu_view' in state: pad_done(slot, ['tap RIGHT', 'wait 600', 'tap ENTER', 'wait 1500'])
        elif state.startswith('UI state: loading') or 'ui_loading_screen_menu_view' in state: pad_done(slot, [RESUME, settle(1000, '!loading')])
        elif 'Cutscene' in state or state.startswith('UI state: cutscene'): pad_done(slot, [SKIP.format(1500 if len(skips) % 2 == 0 else 3000), settle(1500, '!cutscene')])
        else: time.sleep(3)
        skips.append(state[:160])
    return ui(slot)


def game_over_screen(slot):
    """The Game Over screen itself (its page or the GameOver flag), not a death-like flag in play."""
    state = ui(slot)
    return state if 'ui_game_over_menu_view' in state or re.search(r' flags=\S*\bGameOver\b', state) else None


def arena_hold_status(text, kind):
    """Only this command's complete mod receipt authorizes an exit; an old mod's reference lines do not."""
    release = re.findall(r'^SPAWN arenakeep release verified: (?:whale|titan) unit live 0, native ids gone, no catcher slot links; holding data only$', text, re.M)
    wanted = {2: 'whale', 3: 'titan'}.get(kind)
    verified = any(f': {wanted} unit live 0,' in line for line in release) if wanted else None
    ready = 'SPAWN arenakeep ready: actor release verified where required, arena data held; replay may end' in text.splitlines()
    refused = bool(re.search(r'^SPAWN (?:arenakeep refused|refused|unavailable)\b', text, re.M))
    return dict(release_lines=release, release_verified=verified,
                ready=ready and not refused and (verified if wanted else True), refused=refused)


# ---- BOSSES_ARENAKEEP_ROUTE=roomexit: readers of the mod's lines (pure), then the route -------------------------------
ROUTE_LOG = re.compile(r'^(?:SPAWN|ROOM|JOB|FIGHT|REPLAY)[^\n]*', re.M)
# Refusals the mod makes before it writes anything (roomexit.cpp: every guard precedes the control write): the room may
# still be settling, so the command may be asked again. Anything else (a latch or receipt that failed, 'no retry',
# 'event not sent', a changed image) is final.
ROOMEXIT_RETRY = ('a replay runs, is armed, or its state is unknown', 'room/world UI is busy or unknown', 'menu page is open or unknown',
                  'PrivateRoom and StayPrivateRoom must be present now and next frame', 'room listener is not idle in state 1',
                  'boss replay still running/queued')


def replay_state(text):
    """The `replay 0` watcher's last line (fact 12 `runs`, the frame bits, the room): a dict of ints and the line, or
    None. The watcher writes a line on every change, so the last one is the state now (looked at once a second)."""
    rows = list(re.finditer(r'^REPLAY boss replay runs (-?\d+), BossBattle (\d), AfterBeatBoss (\d), GameOver (\d), private room (-?\d+)', text, re.M))
    if not rows: return None
    runs, battle, after, over, room = map(int, rows[-1].groups())
    return dict(runs=runs, boss_battle=battle, after_beat=after, game_over=over, room=room, line=rows[-1].group(0))


def replay_idle(row, room):
    """Fact 12 zero where the porter should be: in the room (ROOM 1) or out in the world (ROOM 0, no fight or Game Over flag)."""
    return bool(row) and row['runs'] == 0 and row['room'] == room and (room == 1 or (row['boss_battle'] == 0 and row['game_over'] == 0))


def world_settled(state):
    """Open-world gameplay as the mod's arenarestore gate wants it: kind gameplay, world=1 (the mod's own in-world
    test), no room flag (PrivateRoom, StayPrivateRoom) and none of the busy flags."""
    flags = (re.search(r' flags=(\S+)', state or '') or [None, ''])[1].split('+')
    # Not the loading screen waiting for Resume Game (`gameplay flags=- next=Loading+SystemPause page=7:ui_loading_screen_menu_view`).
    return bool(state) and state.startswith('UI state: gameplay') and 'world=1' in state and ' next=' not in state and \
        'ui_loading_screen_menu_view' not in state and flags != ['-'] and \
        not any(f in flags for f in ROOM_BUSY + ('PrivateRoom', 'StayPrivateRoom', 'TerminalOperation', 'PauseMenu'))


def roomexit_receipt(text):
    """One `roomexit`'s lines: accepted only with the mod's own receipt and no refusal beside it."""
    rows = re.findall(r'^ROOMEXIT [^\n]*', text, re.M)
    refused = [l.split(': ', 1)[1] if ': ' in l else l for l in rows if l.startswith(('ROOMEXIT refused', 'ROOMEXIT unavailable'))]
    accepted = any(l.startswith('ROOMEXIT accepted: native listener scheduled state 2') for l in rows) and not refused
    reason = refused[-1] if refused else None
    return dict(lines=rows, accepted=accepted, refused=reason, answered=bool(accepted or refused),
                retry=bool(reason) and any(reason.startswith(r) for r in ROOMEXIT_RETRY) and 'no retry' not in reason)


def restore_receipt(rows):
    """`arenarestore`'s lines: a territory listed (now or already), nothing refused, unavailable or left alone."""
    listed = [l for l in rows if l.startswith('SPAWN arenarestore:') and ('is listed already' in l or re.search(r'\blisted [1-9]', l))]
    bad = [l for l in rows if 'refused' in l or 'left alone' in l or l.startswith('SPAWN unavailable')]
    return dict(listed=listed, bad=bad, ok=bool(listed) and not bad)


def kept_summary(rows):
    """`catcherkept`'s lines: the held arena objects, the kept rows and the body links."""
    held = [l for l in rows if l.startswith('SPAWN arena held ')]
    kept = [l for l in rows if re.match(r'SPAWN kept \w+ \(', l)]
    links = {uuid: state.startswith('loaded,') for uuid, state in re.findall(r'^SPAWN kept body link of (\w+): (.*)$', '\n'.join(rows), re.M)}
    return dict(held_count=len(held), objects_same=bool(held) and all('same object, references ' in l for l in held),
                kept_count=len(kept), kept_intact=bool(kept) and all('): intact' in l for l in kept),
                body_links_loaded=links, body_loaded=bool(links) and all(links.values()))


def far_receipt(rows):
    """`catcherfar`'s lines for a released boss: the verified new actor and the started fight, no refusal."""
    recreated = [l for l in rows if l.startswith('SPAWN catcherfar recreated boss: actor id ')]
    refused = [l for l in rows if 'refused' in l or l.startswith(('SPAWN unavailable', 'SPAWN no fight'))]
    started = any(l.startswith('SPAWN far catcher fight started') for l in rows)
    return dict(recreated=recreated, refused=refused, started=started, answered=bool(started or refused),
                ok=bool(recreated) and started and not refused)


def observed(samples):
    """Soft findings of the watched fight: the boss's life readings and whether it moved, lost life or hurt the porter."""
    def catchers(row): return (row.get('boss') or {}).get('catchers') or []
    lives = [[round(c['life'], 2) for c in catchers(r) if c.get('life') is not None] for r in samples]
    places = [c['at'] for r in samples for c in catchers(r)[:1] if c.get('at')]
    moved = round(max((sum((a - b) ** 2 for a, b in zip(places[0], q)) ** .5 for q in places[1:]), default=0), 1) if places else None
    porter = [r.get('porter_damage') for r in samples if r.get('porter_damage') is not None]
    return dict(boss_lives=lives, boss_seen=sum(1 for r in samples if catchers(r)), boss_moved_m=moved,
                ai_moves=None if moved is None or len(places) < 2 else moved > 1,
                boss_life_changed=len({tuple(l) for l in lives if l}) > 1 if any(lives) else None,
                porter_damage=porter, porter_hurt=len(set(porter)) > 1 if len(porter) > 1 else None)


BOSSSTATE_END = r'^BOSSSTATE '
BOSSHIT_END = r'^(?:BOSSSTATE |BOSSHIT (?:refused|unverified))'
ACTOR_ID = 0x1fffff   # the mod's NoActor mask: an actor id's own bits


def bossstate_read(text):
    """One `bossstate`'s answer (mod.cpp runBossState): `BOSSSTATE {json}`, `BOSSSTATE refused: WHY` or `BOSSSTATE
    unavailable: WHY`; the last JSON line parsed (`data`), or None (`null`: no readable settled world)."""
    rows = re.findall(r'^BOSSSTATE [^\n]*', text or '', re.M)
    refused = [l.split(': ', 1)[1] for l in rows if l.startswith(('BOSSSTATE refused: ', 'BOSSSTATE unavailable: '))]
    data = None
    for line in reversed(rows):
        if line.startswith('BOSSSTATE {'):
            try: data = __import__('json').loads(line[len('BOSSSTATE '):])
            except ValueError: data = None
            break
    return dict(answered=bool(rows), refused=refused[-1] if refused else None, data=data if isinstance(data, dict) else None,
                unparsed=[l[:200] for l in rows if not l.startswith(('BOSSSTATE refused', 'BOSSSTATE unavailable')) and data is None][-1:])


def bossstate_brief(data):
    """The readout's fields the watch keeps (bossstate.cpp json): per actor id, kind, position (the actor transform,
    native x, y, z up), LOD, realization flags, life [current, full], the titan's phase flags and part lives, the base
    catcher's action slots [hash, wait timer]; the fight records; the porter. None without a readout."""
    if not data: return None
    def life(l): return [l.get('current'), l.get('full')] if isinstance(l, dict) else None
    porter = data.get('porter') or {}
    return dict(actors_known=bool(data.get('actors_known')), records_known=bool(data.get('records_known')),
                actors=[dict(id=a.get('id'), kind=a.get('kind'), position=a.get('position'), lod=a.get('lod'),
                             realization_flags=a.get('realization_flags'), components_known=a.get('components_known'), life=life(a.get('life')),
                             phase_flags=a.get('phase_flags'), part_lives=[life(p) for p in a.get('part_lives') or []],
                             actions=[[x.get('id'), x.get('wait_timer')] for x in (a.get('ai') or {}).get('actions') or []])
                        for a in data.get('actors') or []],
                records=[dict(id=r.get('id'), type=r.get('type'), active=bool(r.get('active')), percent=r.get('percent')) for r in data.get('records') or []],
                porter=dict(destructibility=porter.get('destructibility_state'), damage=porter.get('damage'), extra_life=porter.get('extra_life'),
                            full=porter.get('full'), blood=life(porter.get('blood'))))


def bossstate_boss(row, actor_id=None):
    """The far fight's boss in a brief readout: the actor with ACTOR_ID (catcherfar's receipt), else the one an active
    record names, else the only actor. None when there is none (or no readout)."""
    actors = (row or {}).get('actors') or []
    def own(a, i): return a.get('id') is not None and i is not None and a['id'] & ACTOR_ID == i & ACTOR_ID
    for wanted in [actor_id] + [r['id'] for r in (row or {}).get('records') or [] if r['active']]:
        found = [a for a in actors if own(a, wanted)]
        if len(found) == 1: return found[0]
    return actors[0] if len(actors) == 1 else None


def fight_active(row, actor_id=None):
    """Whether a fight record is active in a brief readout (the boss's own when ACTOR_ID is known and has a record);
    None when the records were not read."""
    if not row or not row['records_known']: return None
    mine = [r for r in row['records'] if actor_id is not None and r['id'] is not None and r['id'] & ACTOR_ID == actor_id & ACTOR_ID]
    return any(r['active'] for r in (mine or row['records']))


def bossstate_findings(rows, actor_id=None):
    """Soft findings of the watch from its `bossstate` readouts (brief rows, in time order; None where there was none):
    boss_moved_m (the farthest the actor transform was from its first place), ai_fields_changed (any of the action
    slots, the titan's phase flags, the realization flags or the LOD differed between two readouts; `ai_fields` says
    which), boss_life per readout, porter_hurt (his blood fell or his destructibility damage rose). None: not known."""
    got = [r for r in rows if r]
    bosses = [b for b in (bossstate_boss(r, actor_id) for r in got) if b]
    places = [b['position'] for b in bosses if b.get('position')]
    moved = round(max((sum((a - b) ** 2 for a, b in zip(places[0], q)) ** .5 for q in places[1:]), default=0), 2) if places else None
    fields = [k for k in ('actions', 'phase_flags', 'realization_flags', 'lod') if len({repr(b.get(k)) for b in bosses}) > 1]
    blood = [r['porter']['blood'][0] for r in got if r['porter'].get('blood')]
    damage = [r['porter']['damage'] for r in got if r['porter'].get('damage') is not None]
    hurt = None if len(blood) < 2 and len(damage) < 2 else bool(len(blood) > 1 and min(blood[1:]) < blood[0] or len(damage) > 1 and max(damage[1:]) > damage[0])
    return dict(bossstate_readouts=len(got), boss_seen=len(bosses), boss_id=bosses[0]['id'] if bosses else None,
                boss_kind=bosses[0]['kind'] if bosses else None, boss_places=places, boss_moved_m=moved if len(places) > 1 else None,
                ai_moves=None if len(places) < 2 else moved > 1, ai_fields_changed=None if len(bosses) < 2 else bool(fields), ai_fields=fields,
                boss_life=[b['life'] for b in bosses], boss_life_changed=None if len(bosses) < 2 else len({repr(b['life']) for b in bosses}) > 1,
                boss_lod=[b['lod'] for b in bosses], porter_blood=blood, porter_damage=damage, porter_hurt=hurt)


def bosshit_receipt(text):
    """One `bosshit N`'s lines: `BOSSHIT actor 0xID 0xADDR life A -> B (..)` (the writer ran), `BOSSHIT refused: WHY`,
    `BOSSHIT unverified: WHY` or the gate's `BOSSSTATE refused: WHY`; the readout after it (the command logs one)."""
    rows = re.findall(r'^BOSS(?:HIT|STATE (?:refused|unavailable))[^\n]*', text or '', re.M)
    m = re.search(r'^BOSSHIT actor (0x[0-9a-f]+) (0x[0-9a-f]+) life (\S+) -> (\S+)', text or '', re.M)
    refused = [l.split(': ', 1)[1] for l in rows if l.startswith(('BOSSHIT refused: ', 'BOSSHIT unverified: ', 'BOSSSTATE refused: ', 'BOSSSTATE unavailable: '))]
    def number(v):
        try: return float(v)
        except ValueError: return None
    return dict(lines=[l[:300] for l in rows], actor_id=int(m.group(1), 16) if m else None, before=number(m.group(3)) if m else None,
                after=number(m.group(4)) if m else None, refused=refused[-1] if refused else None, answered=bool(m or refused),
                at_floor=any('life at floor' in r for r in refused), state=bossstate_brief(bossstate_read(text)['data']))


def damage_registered(before, after, percent, later=None):
    """`bosshit PERCENT` registered: the life `bossstate` read fell from BEFORE to AFTER ([current, full] each) by
    PERCENT points of full (the mod's floor 0.05 percent; within 0.6 points), and a LATER read is not above it again.
    None when a life was not read."""
    if not before or not after or None in before or None in after or not before[1]: return None
    full = before[1]
    wanted = max(.05, before[0] / full * 100 - percent)
    fell = after[0] < before[0] and abs(after[0] / full * 100 - wanted) <= .6
    return bool(fell and (not later or later[0] is None or later[0] <= after[0] + full * .006))


def end_before(rows):
    """`catcherat_end`'s own count before it acts (`SPAWN catcherat_end before: N record(s), M active ..`): dict(records,
    active), or None when the mod did not say (an older mod, a refusal before the count)."""
    for line in rows or []:
        m = re.search(r'catcherat_end before: (\d+) record\(s\), (\d+) active', line)
        if m: return dict(records=int(m.group(1)), active=int(m.group(2)))
    return None


def far_watch(out, command, actor_id):
    """The `bossstate` side of the far-fight watch (roomexit_route): `probe()` asks once whether the mod has it,
    `sample()` is one readout (brief, or None), `near(porter, clock)` the optional move, `hit(health)` the test hit and
    `kill(code, health)` the BOSSES_FAR_KILL sequence. Everything lands in out['bossstate']; nothing here is judged."""
    state = out['bossstate'] = dict(supported=False)
    def ask(*words, end=BOSSSTATE_END, wait=6):
        try: return command(*words, wait=wait, until_text=end) or ''
        except Exception as e:
            state.setdefault('errors', []).append(f"{' '.join(map(str, words))}: {str(e)[-160:]}")
            return ''
    def sample():
        if not state['supported']: return None
        read = bossstate_read(ask('bossstate'))
        if read['refused']: state.setdefault('refusals', []).append(read['refused'])
        return bossstate_brief(read['data'])
    def probe():
        read = bossstate_read(ask('bossstate'))
        state['supported'] = read['answered']
        if not read['answered']: state['skipped'] = 'the mod did not answer `bossstate` in 6 s (an older mod): the watch as before'
        else: state.update(first=bossstate_brief(read['data']), refused=read['refused'], unparsed=read['unparsed'])
        return read['answered']
    def near(porter):
        metres = globals().get('FAR_NEAR_M', 0)
        first = bossstate_boss(sample(), actor_id) if state['supported'] and metres else None
        place = (first or {}).get('position')
        if not metres: state['near'] = dict(moved=False, why='BOSSES_FAR_NEAR_M 0: the porter stays (no helper turns him toward the boss)'); return
        if not place or not porter: state['near'] = dict(moved=False, why='no boss actor position or no porter place read'); return
        gap = sum((a - b) ** 2 for a, b in zip(place[:2], porter[:2])) ** .5
        if gap <= metres: state['near'] = dict(moved=False, why=f'{gap:.1f} m from the boss already', boss=place); return
        at = [round(place[i] + (porter[i] - place[i]) * metres / gap, 1) for i in range(2)] + [round(place[2], 1)]
        try: ground = porter_ground(out, at, goto=True, label='far-near')
        except Exception as e: ground = dict(grounded=False, why=str(e)[-160:], here=None)
        state['near'] = dict(moved=bool(ground.get('grounded')), at=at, boss=place, metres=metres, here=ground.get('here'), why=ground.get('why'))
    def hit(percent, before=None):
        before = before or sample()
        receipt = bosshit_receipt(ask('bosshit', percent, end=BOSSHIT_END, wait=8))
        boss_before, boss_after = bossstate_boss(before, receipt['actor_id'] or actor_id), bossstate_boss(receipt['state'], receipt['actor_id'] or actor_id)
        return dict(percent=percent, lines=receipt['lines'], refused=receipt['refused'], answered=receipt['answered'], at_floor=receipt['at_floor'],
                    mod_life=[receipt['before'], receipt['after']], life_before=(boss_before or {}).get('life'), life_after=(boss_after or {}).get('life'),
                    state_after=receipt['state'])
    def test_hit():
        percent = globals().get('FAR_HIT', 5)
        if not state['supported'] or not percent: return None
        row = hit(percent)
        time.sleep(3)
        later = bossstate_boss(sample(), actor_id)
        row['life_later'] = (later or {}).get('life')
        row['registers'] = None if row['refused'] or not row['answered'] else damage_registered(row['life_before'], row['life_after'], percent, row['life_later'])
        state['hit'] = row
        return row
    def kill(code):
        """`bosshit` until the floor, then what the game does with it: (the record, whether a fight is still active)."""
        percent, seconds = globals().get('FAR_KILL_HIT', 25), globals().get('FAR_KILL_WAIT', 30)
        rec = state['kill'] = dict(hits=[], floor=False, watched_s=seconds, samples=[])
        for _ in range(-(-100 // percent) + 2):
            row = hit(percent); rec['hits'].append({k: v for k, v in row.items() if k != 'state_after'})
            # The life after it: `bossstate`'s, or the mod's own `life A -> B` when the actor is no longer listed.
            full = (row['life_after'] or row['life_before'] or [None, None])[1]
            left = row['life_after'][0] if row['life_after'] else row['mod_life'][1]
            rec['floor'] = bool(row['at_floor'] or full and left is not None and left / full * 100 <= .06)
            if rec['floor'] or row['refused'] or not row['answered']: break
            time.sleep(1)
        mark, began, active = len(log(0)), time.monotonic(), None
        for at in range(0, seconds + 1, 5):
            time.sleep(max(0, began + at - time.monotonic()))
            now = sample(); boss = bossstate_boss(now, actor_id)
            active = fight_active(now, actor_id)
            rec['samples'].append(dict(at_s=at, life=(boss or {}).get('life'), position=(boss or {}).get('position'), actor_listed=bool(boss) if now else None,
                                       actors_known=bool(now and now['actors_known']), fight_active=active, records=(now or {}).get('records'), ui=ui(0)[:160]))
            if active is False and now['actors_known'] and not boss: break
        last = rec['samples'][-1] if rec['samples'] else {}
        # Ended by itself: the record inactive (or none) and the actor gone, both lists read; still there: not ended.
        rec['ended'] = None if last.get('fight_active') is None or not last.get('actors_known') else \
            last['fight_active'] is False and last['actor_listed'] is False
        rec['record_inactive'] = None if last.get('fight_active') is None else last['fight_active'] is False
        rec['lines'] = [m.group(0)[:300] for m in re.finditer(r'^(?:SPAWN|FIGHT|REPLAY|BOSSHIT|STORYBOSS)[^\n]*', log(0)[mark:], re.M)][-20:]
        rec['picture'] = picture(0, f'arenakeep-{code}-roomexit-kill')
        return rec, not (last.get('fight_active') is False and last.get('actor_listed') is False)   # a record or the actor is left (or unread)
    return dict(probe=probe, sample=sample, near=near, hit=test_hit, kill=kill, state=state)


def roomexit_leave(out, where, command, stage):
    """The way out of the private room, for every route that leaves it (arenakeep's roomexit route, the open-world
    warriors): from WHERE ('room', or 'world' when the replay's end landed there) the stages roomexit-room-settled,
    roomexit-request, roomexit-world and roomexit-fact12-zero. STAGE(name, **fields) records one and says whether it
    held; COMMAND(*words, wait, until_text) sends a test command and returns its log. True in the settled world."""
    def replay_tail(mark=0): return re.findall(r'^REPLAY[^\n]*', log(0)[mark:], re.M)[-6:]
    def steady(test, seconds, act=None):
        """TEST true for two UI reads in a row within SECONDS; the states seen and the last one."""
        states, hits, end = [], 0, time.monotonic() + seconds
        while True:
            state = ui(0); states.append(state[:160])
            hits = hits + 1 if test(state) else 0
            if hits >= 2 or time.monotonic() >= end: return hits >= 2, states[-12:], state
            if not hits and act: act(state)
            time.sleep(2)
    def faults():
        try: return not runtime.no_faults(0, [(0, runtime.active[0])])
        except Exception as e: return f'unread: {str(e)[-120:]}'
    start = len(log(0))
    if where == 'room':
        if ROOMEXIT_SETTLE: out['settle_pad'] = pad_done(0, ROOMEXIT_SETTLE)
        settled, states, state = steady(lambda u: room_settled(u) and not menu_up(u), 60)
        fact = until(lambda: (lambda r: r if replay_idle(r, 1) else None)(replay_state(log(0))), 20) or replay_state(log(0))
        if not stage('roomexit-room-settled', states=states, replay=fact, lines=replay_tail(),
                     ok_room_settled=settled, ok_fact12_zero=replay_idle(fact, 1)): return False
        attempts = out['roomexit'] = []
        for attempt in range(max(1, ROOMEXIT_TRIES)):
            if attempt: time.sleep(5)
            receipt = roomexit_receipt(command('roomexit', *globals().get('ROOMEXIT_DEST', []), wait=15, until_text=r'^ROOMEXIT (?:accepted|refused|unavailable)'))
            attempts.append(receipt)
            if not receipt['retry']: break
        if not stage('roomexit-request', attempts=len(attempts), lines=[l for a in attempts for l in a['lines']],
                     refused=receipt['refused'], ok_answered=receipt['answered'], ok_accepted=receipt['accepted']): return False
    else:
        out.setdefault('route_steps', []).append(dict(step='roomexit-request', ok=None, skipped='the replay\'s end landed in the world'))
    def through(state):   # the way out of the room: its load (Resume Game) and any cutscene
        if state == NOT_TICKING: return
        if 'ui_demo_pause_menu_view' in state: pad_done(0, ['tap RIGHT', 'wait 600', 'tap ENTER', 'wait 1500'])
        elif 'ui_loading_screen_menu_view' in state: pad_done(0, [RESUME, settle(1000, '!loading')])
        elif 'Cutscene' in state or state.startswith('UI state: cutscene'): pad_done(0, [SKIP.format(1500), settle(1000, '!cutscene')])
    arrived, states, state = steady(world_settled, ROOMEXIT_WAIT, through)
    out['world_state'] = state[:240]; out['in_world'] = arrived
    if not stage('roomexit-world', states=states, lines=re.findall(r'^(?:ROOMEXIT|REPLAY)[^\n]*', log(0)[start:], re.M)[-12:],
                 ok_world=arrived, ok_alive=ds(0, 'alive') == 'True', fault_records=faults()): return False
    if globals().get('ROOMEXIT_DEST'):   # the mod's own landing (roomexit X Y Z): wait for its report, a finding
        until(lambda: re.search(r'^ROOMEXIT landed', log(0)[start:], re.M), 90, 2)
        out['roomexit_landing'] = re.findall(r'^ROOMEXIT (?:destination|landing|landed)[^\n]*', log(0)[start:], re.M)[-8:]
        try: out['roomexit_state'] = [l[:300] for l in re.findall(r'^ROOMEXIT[^\n]*', command('roomexit_state', wait=6), re.M)[-14:]]
        except Exception as e: out['roomexit_state'] = [str(e)[-160:]]
    fact = until(lambda: (lambda r: r if replay_idle(r, 0) else None)(replay_state(log(0))), 30) or replay_state(log(0))
    # A replay end that loaded the save (Cliff's quit) leaves the watcher's facts unread (-1): no replay runs.
    loaded = where != 'room' and bool(fact) and fact['runs'] == -1 and fact['room'] == -1 and fact['boss_battle'] == 0 and fact['game_over'] == 0
    return stage('roomexit-fact12-zero', replay=fact, lines=replay_tail(start), ok_fact12_zero=replay_idle(fact, 0) or loaded,
                 after_a_load=loaded, ok_still_world=world_settled(ui(0)))


def roomexit_ground(out, at):
    """The room exit leaves the porter where the room's own coordinates are (under the terrain): `puppet.ride
    goto` to open ground AT. Whether the mod said done (`roomexit_goto`)."""
    from spawnprobe_smoke import goto as ride_goto
    try: done, answers = ride_goto(lambda *a: ds(0, *a), lambda: log(0), at, sleep=time.sleep, clock=time.monotonic)
    except Exception as e: done, answers = False, [str(e)[-160:]]
    time.sleep(8)
    out['roomexit_goto'] = dict(at=at, done=bool(done), answers=answers, ui=ui(0))
    return bool(done)


def route_stage(out, record):
    """A route's stage recorder: STAGE(name, **fields) is one `record`, listed in route_steps; the first one whose `ok_`
    field is false names the route's end (`route_failed`, `blocked`, `log_tail`). Whether the stage held."""
    def stage(name, **fields):
        record(name, **fields)
        ok = out['steps'][-1]['ok']
        out['route_steps'].append(dict(step=name, ok=ok))
        if not ok and 'route_failed' not in out:   # the first failure names the route's end
            out['route_failed'] = name
            out['blocked'] = f'{name} failed; the route stops and what is held is dropped'
            out['log_tail'] = [m.group(0) for m in ROUTE_LOG.finditer(log(0))][-60:]
        return ok
    return stage


# ---- BOSSES_ARENAKEEP_ROUTE=storyload: a world save loaded with the arena held ------------------------------------------
def loading_now(state):
    """A loading screen in the UI line (the game took a load)."""
    flags = (re.search(r' flags=(\S+)', state or '') or [None, ''])[1].split('+')
    return bool(state) and (state.startswith('UI state: loading') or 'ui_loading_screen_menu_view' in state or 'Loading' in flags)


def roomload_receipt(text):
    """One `roomload N`'s lines: asked only with the mod's receipt and no refusal beside it."""
    rows = re.findall(r'^ROOMLOAD [^\n]*', text, re.M)
    refused = [l.split(': ', 1)[1] if ': ' in l else l for l in rows if l.startswith(('ROOMLOAD refused', 'ROOMLOAD unavailable'))]
    return dict(lines=rows, asked=any(l.startswith('ROOMLOAD asked: ') for l in rows) and not refused, refused=refused[-1] if refused else None,
                answered=bool(refused) or any(l.startswith('ROOMLOAD asked: ') for l in rows))


def storyload_receipt(text):
    """`puppet.story load N`'s lines: asked only with `load result 2`."""
    rows = re.findall(r'^STORY test: [^\n]*', text, re.M)
    result = re.findall(r'^STORY test: load result (\d)', text, re.M)
    return dict(lines=[l[:240] for l in rows], asked=result[-1:] == ['2'], result=int(result[-1]) if result else None,
                refused=next((l for l in rows if 'load not asked' in l or 'command refused' in l), None),
                answered=bool(result) or any('load not asked' in l or 'command refused' in l for l in rows))


def ground_verdict(places, at=None, radius=60.0, tol=30.0):
    """The porter's places from `muleat 1` reads some seconds apart, judged. `still`: the last two reads came and are
    within 1.5 m (a fall or a drifting hang is not). With AT ([X, Y, Z]): `near` when he is within RADIUS m of it on
    the map, `level` when his height is within TOL m of its Z (after a far goto in a world that was not
    the asked save's he hung 418 m above the asked height, standing still; the jobs smokes' gotos land 12 to 16 m below
    theirs). `grounded` is all of it, `why` the first thing wrong."""
    got = [p for p in places if p]
    last = places[-2:] if len(places) >= 2 and all(places[-2:]) else None
    moved = round(sum((a - b) ** 2 for a, b in zip(*last)) ** .5, 2) if last else None
    still = moved is not None and moved <= 1.5
    here = got[-1] if got else None
    away = round(sum((a - b) ** 2 for a, b in zip(here[:2], at[:2])) ** .5, 1) if here and at else None
    height = round(here[2] - at[2], 1) if here and at else None
    near = None if not at else away is not None and away <= radius
    level = None if not at else height is not None and abs(height) <= tol
    why = None
    if not here: why = 'no place read (muleat 1 unanswered)'
    elif not still: why = 'not standing: ' + ('a read is missing' if moved is None else f'{moved:g} m between the last two reads (falling or drifting)')
    elif near is False: why = f"{away:g} m from {at[0]:g},{at[1]:g} (within {radius:g} m asked): another save's world, or the move did not happen"
    elif level is False:
        why = (f'hanging: {height:g} m above' if height > 0 else f'{-height:g} m below') + \
            f' the asked height {at[2]:g} (tolerance {tol:g} m): no ground under the place, or it is not streamed'
    return dict(places=places, here=here, moved_m=moved, still=still, asked=list(at[:3]) if at else None, away_m=away, height_m=height,
                near=near, level=level, grounded=why is None, why=why)


def porter_place(out):
    """One `muleat 1` read (the mod's MULEPOS line): the porter's [x, y, z], or None."""
    from spawnprobe_smoke import POS
    mark = len(log(0))
    try: ds(0, 'cmd', 'puppet.cargo', 'muleat', '1')
    except RuntimeError as e: out.setdefault('command_errors', []).append(dict(command=['muleat', '1'], error=str(e)[-160:]))
    m = until(lambda: POS.search(log(0)[mark:]), 10)
    return [float(v) for v in m.groups()] if m else None


def porter_ground(out, at=None, radius=None, goto=False, label='ground'):
    """The porter on the ground, for both world routes after any load or goto. GOTO: `puppet.ride goto` AT first (the
    game's own player teleport; the mod's `done` only says the call was made, and its ground placement only probes 2 m
    above and below the asked spot: BOSSES_GROUND_HOP_M > 0 goes in legs of at most that). Then `muleat 1` every 4 s
    until two reads agree (six at most) and ground_verdict against AT (RADIUS m on the map, BOSSES_GROUND_TOL m in
    height; no AT: standing only). A goto that did not end on the ground is made once more after BOSSES_GROUND_WAIT s
    (streaming). The last verdict, with `goto` (done, answers, legs) and every try in `tries`; out['ground'][LABEL]."""
    tol = globals().get('GROUND_TOL', 30.0); pause = globals().get('GROUND_WAIT', 20); hop = globals().get('GROUND_HOP', 0.0)
    radius = radius if radius is not None else globals().get('GROUND_RADIUS', 15.0) if goto else 60.0
    def ride():
        from spawnprobe_smoke import goto as ride_goto
        legs = [list(at)]
        here = porter_place(out) if hop > 0 else None
        if here:
            n = max(1, int(-(-(sum((a - b) ** 2 for a, b in zip(here[:2], at[:2])) ** .5) // hop)))
            legs = [[round(here[i] + (at[i] - here[i]) * k / n, 2) for i in range(3)] for k in range(1, n)] + [list(at)]
        done, answers = True, []
        for i, leg in enumerate(legs):
            if i: time.sleep(6)   # the ground of the next leg streams in
            try: done, said = ride_goto(lambda *a: ds(0, *a), lambda: log(0), leg, sleep=time.sleep, clock=time.monotonic)
            except Exception as e: done, said = False, [str(e)[-160:]]
            answers += said
            if not done: break
        return dict(done=bool(done), answers=answers, legs=len(legs))
    def reads():
        places = []
        for i in range(6):
            if i: time.sleep(4)
            places.append(porter_place(out))
            if i and all(places[-2:]) and sum((a - b) ** 2 for a, b in zip(*places[-2:])) ** .5 <= 1.5: break
        return places
    tries = []
    for attempt in range(2 if goto else 1):
        moved = None
        if goto:
            if attempt: time.sleep(pause)
            moved = ride(); time.sleep(4)   # a fall to the ground from the asked height
        verdict = ground_verdict(reads() if moved is None or moved['done'] else [], at, radius, tol)
        if moved and not moved['done']: verdict['why'] = f"the goto was not made: {', '.join(map(str, moved['answers'][-3:]))}"
        tries.append(dict(verdict, goto=moved))
        if verdict['grounded'] or (moved and not moved['done']): break
    result = dict(tries[-1], attempts=len(tries), tries=[dict(goto=t['goto'], here=t['here'], why=t['why']) for t in tries])
    out.setdefault('ground', {})[label] = result
    return result


def storyload_title(route, code, prefix=None):
    """At the title screen: Load Game (row BOSSES_STORYLOAD_TITLE_ROW), the world save's row in its list
    (BOSSES_STORYLOAD_LIST: counted from the list's end, list_ups), ENTER; each step with its UI line and picture
    (PREFIX-title-*, default arenakeep-CODE). The confirm and the load are the caller's (storyload_picked)."""
    prefix = prefix or f'arenakeep-{code}'
    room_step(0, route, f'{prefix}-title-load', ['wait 2000'] + ['tap DOWN', 'wait 700'] * STORYLOAD_TITLE_ROW + ['tap ENTER', 'wait 3000'],
              f'title screen: row {STORYLOAD_TITLE_ROW} (Load Game), ENTER: the save list')
    room_step(0, route, f'{prefix}-title-list', STORYLOAD_LIST + ['wait 800'], f'save list: {"; ".join(STORYLOAD_LIST) or "the first row"} ({STORYLOAD_SAVE} expected)')
    room_step(0, route, f'{prefix}-title-pick', ['tap ENTER', 'wait 2500'], 'save list: ENTER')
    route['storyload_title'] = True; route['storyload_prefix'] = prefix; route['storyload_mark'] = len(log(0))


def storyload_picked(route, state):
    """What the leave loops do with STATE once the title's pick was made (else None, nothing done). the
    game put 'Save data is corrupted, and cannot be loaded.' [OK] over the loading screen (the UI line reads as any
    load's) and went back to the title. 'refused': the title screen is back, so the game did not take the save: a
    picture, the reason in route['load_refused'], no other row is tried. 'loading': the loading screen, pictured the
    first time (the dialog shows there), then ENTER (the dialog's OK, so the game ends at the title; on a real load
    Resume Game) and the Resume Game click. 'playing' otherwise."""
    if not route.get('storyload_title'): return None
    prefix = route['storyload_prefix']
    if 'TitleMenu' in state or ' page=8' in state or 'ui_title' in state:
        room_step(0, route, f'{prefix}-title-refused', ['wait 500'], 'the title screen again after the pick: the save was not loaded')
        route['load_refused'] = (f"the game did not load {STORYLOAD_SAVE}: back at the title screen after the pick (its dialog 'Save data is "
                                 "corrupted, and cannot be loaded.' is in the -title-loading picture when that was it; kit/dsresign.py check)")
        return 'refused'
    if state.startswith('UI state: loading') or 'ui_loading_screen_menu_view' in state:
        if not route.get('storyload_loading'):
            route['storyload_loading'] = True
            room_step(0, route, f'{prefix}-title-loading', ['wait 500'], 'the loading screen after the pick (a refusal dialog shows here)')
        pad_done(0, ['tap ENTER', 'wait 1500', RESUME, settle(1000, '!loading')])
        return 'loading'
    return 'playing'


def storyload_ask(out, where, command, stage):
    """The world save's load, for both world routes (arenakeep's storyload, the open-world warriors), from where the
    replay's end landed (WHERE: 'world' when the title's Load Game took the save, 'room', or 'refused' when the game
    went back to the title after the pick): stage storyload-landed, and from the room storyload-room-settled and
    storyload-request (`roomload N`; not taken: the room exit's own stages, then `puppet.story load N`). True once a
    load was taken: the caller follows it into the settled world (roomexit_leave from 'world')."""
    number = save_number(STORYLOAD_SAVE)
    quit_route = out.get('quit') or {}
    via = out['storyload_via'] = 'title' if where == 'world' else 'room' if STORYLOAD_VIA != 'world' else 'world'
    def began(seconds):   # the loading screen of a load the game took
        return bool(until(lambda: loading_now(ui(0)), seconds, 1))
    progress = re.findall(r'^PROGRESS episode=[^\n]*', log(0)[quit_route.get('storyload_mark', len(log(0))):], re.M)[-3:]   # which save: a finding
    if not stage('storyload-landed', where=where, asked_via=STORYLOAD_VIA, via=via, save=STORYLOAD_SAVE, number=number,
                 title_steps=[r['name'] for r in quit_route.get('room_steps', []) if '-title-' in r['name']],
                 refused=quit_route.get('load_refused'), progress_lines=progress,
                 lines=[m.group(0) for m in ROUTE_LOG.finditer(log(0))][-6:], ok_save_taken=not quit_route.get('load_refused'),
                 ok_landed=where in ('world', 'room')): return False
    if where == 'room':
        states, hits = [], 0
        for _ in range(30):   # settled twice in a row, as the room exit wants it
            state = ui(0); states.append(state[:160])
            hits = hits + 1 if room_settled(state) and not menu_up(state) else 0
            if hits >= 2: break
            time.sleep(2)
        fact = until(lambda: (lambda r: r if replay_idle(r, 1) else None)(replay_state(log(0))), 20) or replay_state(log(0))
        if not stage('storyload-room-settled', states=states[-12:], replay=fact, lines=re.findall(r'^REPLAY[^\n]*', log(0), re.M)[-6:],
                     ok_room_settled=hits >= 2, ok_fact12_zero=replay_idle(fact, 1)): return False
        asked = dict(lines=[], asked=False, refused=None); taken = False
        if via == 'room':
            asked = roomload_receipt(command('roomload', number, wait=15, until_text=r'^ROOMLOAD (?:asked|refused|unavailable)'))
            taken = asked['asked'] and began(STORYLOAD_TAKEN)
            out['roomload'] = dict(asked, taken=taken)
        story = None
        if not taken:   # the room's load was not taken (or `world` was asked for): the room exit, then the load from the world
            via = out['storyload_via'] = 'world'
            if not roomexit_leave(out, 'room', command, stage): return False
            mark = len(log(0))
            try: ds(0, 'cmd', 'puppet.story', 'load', str(number))
            except RuntimeError as e: out['storyload_error'] = str(e)[-160:]
            until(lambda: storyload_receipt(log(0)[mark:])['answered'], 15)
            story = out['storyload'] = storyload_receipt(log(0)[mark:])
            taken = story['asked'] and began(STORYLOAD_TAKEN)
            story['taken'] = taken
        if not stage('storyload-request', via=via, number=number, roomload=out.get('roomload'), story=story,
                     lines=asked['lines'] + (story['lines'] if story else []), ok_asked=asked['asked'] if story is None else story['asked'],
                     ok_loading_began=taken): return False
    return True


def storyload_place(out):
    """Where the porter stands after the world save's load: porter_ground against the save's known place (WORLD_PLACES,
    or BOSSES_STORYLOAD_NEAR=X,Y,Z[,R]; R 60 m), which is how the route knows the picked row was that save. The verdict."""
    near = globals().get('STORYLOAD_NEAR')
    return porter_ground(out, near[:3] if near else None, near[3] if near and len(near) > 3 else 60.0, label='landed')


def storyload_route(out, T, code, where, command, lines, record, snapshot):
    """BOSSES_ARENAKEEP_ROUTE=storyload, from the destination (WHERE: 'world' when the title's Load Game took the world
    save, else 'room') to the far fight's end: the load asked from the room when needed (storyload_ask), the settled
    world, the porter standing at the save's place, open ground (BOSSES_STORYLOAD_AT), the held set before anything is
    listed, then roomexit_route's stages from `arenarestore` on. Stages and failure as the room-exit route's."""
    out['route_steps'] = []; out['route_ok'] = False
    stage = route_stage(out, record)
    if not storyload_ask(out, where, command, stage): return
    # The settled world: the loading screen's Resume Game, cutscenes, fact 12 (the room-exit route's own two stages).
    if not roomexit_leave(out, 'world', command, stage): return
    stand = out['storyload_standing'] = storyload_place(out)
    try: out['roomexit_state'] = [l[:300] for l in re.findall(r'^ROOMEXIT[^\n]*', command('roomexit_state', wait=6), re.M)[-14:]]
    except Exception as e: out['roomexit_state'] = [str(e)[-160:]]
    held_set = re.findall(r'^SPAWN held set after world change[^\n]*', log(0), re.M)[-2:]
    if not stage('storyload-standing', **stand, save=STORYLOAD_SAVE, state=out['roomexit_state'], held_set=held_set, lines=held_set + out['roomexit_state'][-4:],
                 world_state=ui(0)[:240], ok_place_read=bool(stand['here']), ok_still=stand['still'], ok_near=stand['near'] is not False,
                 ok_level=stand['level'] is not False, ok_alive=ds(0, 'alive') == 'True'): return
    at = globals().get('STORYLOAD_AT')
    if at:   # open ground for the far fight, before anything is listed
        ground = out['storyload_ground'] = porter_ground(out, at, goto=True)
        if not stage('storyload-ground', **ground, lines=re.findall(r'^RIDE goto[^\n]*', log(0), re.M)[-4:], world_state=ui(0)[:240],
                     ok_goto_done=bool(ground['goto'] and ground['goto']['done']), ok_place_read=bool(ground['here']), ok_still=ground['still'],
                     ok_near=ground['near'] is not False, ok_level=ground['level'] is not False, ok_world_settled=world_settled(ui(0))): return
    else:
        out['route_steps'].append(dict(step='storyload-ground', ok=None, skipped='no BOSSES_STORYLOAD_AT: the fight is where the save stands'))
    rows = out['kept_loaded'] = lines(command('catcherkept', wait=6, until_text=r'^SPAWN arena held '))
    kept = kept_summary(rows)
    if not stage('storyload-holds', **{k: v for k, v in kept.items() if k != 'body_loaded'}, lines=rows, world_changes=[l for l in rows if 'world change' in l],
                 ok_holds_intact=kept['held_count'] >= 3 and kept['objects_same'], ok_kept_intact=kept['kept_intact']): return
    roomexit_route(out, T, code, None, command, lines, record, snapshot)


def roomexit_route(out, T, code, where, command, lines, record, snapshot):
    """BOSSES_ARENAKEEP_ROUTE=roomexit, from the destination (WHERE: 'room', or 'world' when the replay's end landed
    there) to the far fight's end. Every stage is one `record` (UI, picture, its log lines); a stage whose `ok_` field
    is false stops the route: `route_failed`, `log_tail`. arena_keep's `finally` then drops what is held."""
    out.setdefault('route_steps', []); out['route_ok'] = False   # the storyload route's own stages come before these
    stage = route_stage(out, record)
    def faults():
        try: return not runtime.no_faults(0, [(0, runtime.active[0])])
        except Exception as e: return f'unread: {str(e)[-120:]}'
    def alive(): return ds(0, 'alive') == 'True'
    if where is not None and not roomexit_leave(out, where, command, stage): return   # None: the caller is in the settled world
    out['restore'] = lines(command('arenarestore', wait=10, until_text=r'^SPAWN (?:arenarestore|unavailable)'))
    restore = restore_receipt(out['restore'])
    if not stage('roomexit-restore', lines=out['restore'], listed=restore['listed'], ok_restore=restore['ok']): return
    kept = {}
    def loaded():
        kept.update(rows=lines(command('catcherkept', wait=6, until_text=r'^SPAWN arena held ')))
        kept.update(kept_summary(kept['rows']))
        return kept['body_loaded']
    until(loaded, 90, 5)
    out['kept_restored'] = kept['rows']
    if not stage('roomexit-holds', **{k: v for k, v in kept.items() if k != 'rows'}, lines=kept['rows'],
                 ok_holds_intact=kept['held_count'] >= 3 and kept['objects_same'] and kept['kept_intact'], ok_body_loaded=kept['body_loaded']): return
    from spawnprobe_smoke import POS
    from spawnfar_smoke import trap_point
    at = globals().get('ROOMEXIT_AT')   # BOSSES_ROOMEXIT_AT=X,Y,Z (opt-in), e.g. 1145,295,165
    if at: roomexit_ground(out, at)
    mark = len(log(0))
    try: ds(0, 'cmd', 'puppet.cargo', 'muleat', '1')
    except RuntimeError as e: out['porter_error'] = str(e)[-160:]
    m = until(lambda: POS.search(log(0)[mark:]), 10)
    here = [float(v) for v in m.groups()] if m else None
    point, _ = trap_point(here, ROOMEXIT_AHEAD_M, None)
    out.update(porter=here, point=point)
    if not point:
        stage('roomexit-catcherfar', lines=[], porter=here, ok_porter_place=False); return
    fight_left = True   # until BOSSES_FAR_KILL's hits ended it by itself
    try:
        # No S: arenarestore made the scene record the held scene, so no stand-in and no force (game_offsets.md).
        out['far'] = lines(command('catcherfar', *(f'{v:g}' for v in point), T, wait=30,
                                   until_text=r'^SPAWN (?:far catcher fight started|catcherfar refused|no fight|unavailable|refused)'))
        far = far_receipt(out['far']); out['far_started'] = far['started']
        if not stage('roomexit-catcherfar', lines=out['far'], porter=here, point=point, recreated=far['recreated'], refused=far['refused'],
                     ok_porter_place=True, ok_not_refused=not far['refused'], ok_recreated=bool(far['recreated']), ok_fight_started=far['started']): return
        made = re.search(r'actor id (0x[0-9a-f]+)', far['recreated'][0]) if far['recreated'] else None
        boss_id = int(made.group(1), 16) if made else None
        watch = far_watch(out, command, boss_id)
        with_state = watch['probe']()   # the mod's `bossstate`, asked once: an older mod does not answer and the watch is as it was
        samples = out['observe'] = []; began = time.monotonic()
        for n, at in enumerate(sorted({min(4, ROOMEXIT_OBSERVE), ROOMEXIT_OBSERVE // 2, ROOMEXIT_OBSERVE})):
            time.sleep(max(0, began + at - time.monotonic()))
            life = re.findall(r'^BOSSLIFE replay[^\n]*', log(0), re.M)[-1:]
            hurt = re.search(r'porter \+5c \S+ \+68 (\S+)', life[0]) if life else None
            samples.append(dict(at_s=at, boss=brief((0,))[0], alive=alive(), fault_records=faults(), bosslife=life,
                                porter_damage=hurt.group(1) if hurt else None, picture=picture(0, f'arenakeep-{code}-roomexit-{at}s'),
                                **(dict(bossstate=watch['sample']()) if with_state else {})))
            if with_state and not n: watch['near'](here)   # BOSSES_FAR_NEAR_M: nearer the boss for the rest of the watch (default: he stays)
        out['findings'] = observed(samples)   # soft: recorded, never judged
        after = []   # the game after the test hits: alive and no fault record, as every sample
        if with_state:
            # From the actor transform, the AI fields and the porter's blood; the boss reader's own under reader_*.
            state = bossstate_findings([r.get('bossstate') for r in samples], boss_id)
            out['findings'] = {**{f'reader_{k}': v for k, v in out['findings'].items() if k in state}, **out['findings'], **state,
                               'damage_registers': None, 'kill_ends_fight': None}
            hit = watch['hit']()   # `bosshit N` once: the life `bossstate` reads must drop by N percent of full
            if hit: out['findings'].update(damage_registers=hit['registers'], hit_refusal=hit['refused'])
            if globals().get('FAR_KILL'):   # to the mod's floor, then what the game does with the fight
                killed, fight_left = watch['kill'](code)
                out['findings'].update(kill_ends_fight=killed['ended'], kill_floor=killed['floor'], kill_record_inactive=killed['record_inactive'])
            if hit or globals().get('FAR_KILL'): after = [dict(alive=alive(), fault_records=faults())]
        try: out['probe'] = probe_brief(probe_read('actors'))
        except Exception as e: out['probe'] = dict(error=str(e)[-200:])
        if not stage('roomexit-observe', seconds=ROOMEXIT_OBSERVE, samples=samples, findings=out['findings'], bossstate=out.get('bossstate'), after_hits=after,
                     lines=[m.group(0) for m in ROUTE_LOG.finditer(log(0)[mark:])][-20:],
                     ok_alive=all(r['alive'] for r in samples + after), ok_no_fault_record=all(r['fault_records'] is False for r in samples + after)): return
    finally:
        # Whatever the fight did: its end, inactivity and the territory back, so the drops in arena_keep's `finally` are
        # not refused (arenadrop refuses while a far fight's territory is borrowed). After BOSSES_FAR_KILL=1 the end is
        # asked only while a fight is still active (a fight the game ended by itself has nothing to send back).
        # (whale, storyload): after the kill hits `bossstate` was refused (no settled loaded world: the game was
        # on its own end screen), so the end was asked, and the mod counted `before: 0 record(s), 0 active` and refused
        # the release: the GAME had ended the fight. No active record before the end is that (`ended_by_the_game`): the
        # release is not required, the stage holds when the drops do, and the watch's kill_ends_fight is True; a record
        # still active after the kill sequence (the titan alive at the floor) makes it False.
        if fight_left: out['end'] = lines(command('catcherat_end', globals().get('ROOMEXIT_END', 101), wait=10, until_text=r'^SPAWN (?:catcher command|catcherat_end refused|refused|unavailable|[^\n]*release verified)'))
        else: out['end'] = []; out['end_skipped'] = 'BOSSES_FAR_KILL: no active fight record and no boss actor after the hits, nothing to end'
        counted = end_before(out['end'])
        by_game = out['ended_by_the_game'] = bool(out.get('far_started')) and ((not fight_left) or bool(counted and counted['active'] == 0))
        if 'kill' in out.get('bossstate', {}) and isinstance(out.get('findings'), dict):
            if by_game: out['findings'].update(kill_ends_fight=True)
            elif counted and counted['active']: out['findings'].update(kill_ends_fight=False)
            out['findings'].update(kill_end_counted=counted, kill_game_over='GameOver' in ui(0))
        def quiet_now():
            b = bosses((0,))[0]
            return not b.get('error') and not b.get('catchers')
        quiet = until(quiet_now, 120, 5)
        out['far_drop'] = []
        for attempt in range(4):   # refused while the fight still runs (the catcher leaving)
            if attempt: time.sleep(30)
            drop = lines(command('catcherfar_drop', 0, wait=8, until_text=r'^SPAWN catcherfar_drop'))
            out['far_drop'] += drop
            if drop and not any('refused' in l for l in drop): break
        ended = stage('roomexit-end', lines=out['end'] + out['far_drop'], boss=brief((0,))[0],
                      end_skipped=out.get('end_skipped'), ended_by_the_game=by_game, records_before_end=counted,
                      ok_end_sent=not fight_left or by_game or any('SPAWN catcher command 1' in l or 'catcherat_end release verified' in l for l in out['end']), ok_inactive=bool(quiet),
                      ok_far_dropped=bool(drop) and not any('refused' in l or 'DIFFERS' in l for l in drop))
    out['route_ok'] = ended and all(r['ok'] is not False for r in out['route_steps'])


def arena_keep(seen, found, code):
    """Keep data after the guarded native release, retire the replay, read/restore/read, then drop. Soft observations;
    failed readiness or destination gates stop dependent actions even in soft mode. Never infer a room from a timer."""
    out = seen['arenakeep'] = dict(steps=[], soft_failed=[], route=ARENAKEEP_ROUTE)
    kinds = {c['kind'] for c in (found or [])}
    T = 3 if 3 in kinds else 2 if 2 in kinds else 8
    out['type'] = T
    def command(*words, wait=5, until_text=None):
        mark = len(log(0))
        try: ds(0, 'cmd', 'puppet.cargo', *map(str, words))
        except RuntimeError as e:
            error = f'not sent: {str(e)[-160:]}'
            out.setdefault('command_errors', []).append(dict(command=list(map(str, words)), error=error))
            return error
        if until_text is None: time.sleep(wait)   # the fixed wait of the room and load routes
        else:   # the roomexit route: until the mod's answer (at most WAIT s), then a moment for the lines after it
            until(lambda: re.search(until_text, log(0)[mark:], re.M), wait); time.sleep(1)
        return log(0)[mark:]
    def lines(text): return re.findall(r'^SPAWN [^\n]*', text, re.M)
    # BOSSES_REPLAY_CMDS: read-only test commands (`;` between them) sent first, inside the replay; their lines recorded.
    probes = [c.split() for c in os.environ.get('BOSSES_REPLAY_CMDS', '').split(';') if c.strip()] if 'os' in globals() else []
    if probes:
        out['replay_cmds'] = [dict(command=' '.join(w), lines=[l[:400] for l in re.findall(r'^(?:ARENA\w*|SPAWN|HUMANINV) [^\n]*', command(*w, wait=8), re.M)][-60:]) for w in probes]
    def record(name, **fields):
        row = room_step(0, out, f'arenakeep-{code}-{name}', [], name)
        rec = dict(step=name, **fields, ui=row, picture=out['room_steps'][-1]['picture'])
        failed = [key for key, value in fields.items() if key.startswith('ok_') and not value]
        rec['ok'] = not failed
        out['steps'].append(rec); out['soft_failed'] += [f'{name}.{key}' for key in failed]
    def data(label, resources):
        try: read = runtime.reader(0, 'bossdata_read.py', *resources, timeout=120)
        except Exception as e: read = dict(error=str(e)[-300:])
        out.setdefault('data', {})[label] = read
        return read
    def snapshot(label):
        kept = out['kept_' + label] = lines(command('catcherkept'))
        read = data(label, resources)
        held = [line for line in kept if line.startswith('SPAWN arena held ')]
        links = {uuid: state.startswith('loaded,') for uuid, state in
                 re.findall(r'^SPAWN kept body link of (\w+): (.*)$', '\n'.join(kept), re.M)}
        summary = dict(held_count=len(held), objects_same=all('same object, references ' in line for line in held) if held else None,
                       body_links_loaded=links)
        out.setdefault('snapshots', {})[label] = summary
        record(label, **summary, ok_objects_same=len(held) >= 3 and summary['objects_same'], ok_data_read='error' not in read)
    resources = []
    try:
        if not kinds:
            out['blocked'] = 'no live catcher found in the replay'
            record('boss-up', ok_boss_up=False)
            return
        # do not keep during the replay load; retry while the mod says not in the world.
        for attempt in range(12):
            t = command('catcherkeep', T)
            out['keep'] = lines(t)
            if not any('not in the world' in line for line in out['keep']): break
            time.sleep(5)
        out['keep_attempts'] = attempt + 1
        resources = re.findall(r'resource (0x[0-9a-f]+)\) centre', t)
        out['resources'] = resources
        if not resources:
            out['blocked'] = 'catcherkeep not verified; no arena hold or replay exit sent'
            record('keep', lines=out['keep'], ok_keep=False)
            return
        # Release is INSIDE arenakeep 1, before the references are taken. No separate boss-release verb exists.
        out['hold_command'] = 'arenakeep 1' if ARENAKEEP_FORCE else 'arenakeep'
        held = command('arenakeep', *(('1',) if ARENAKEEP_FORCE else ()))
        out['hold'] = lines(held)
        receipt = arena_hold_status(held, T)
        out.update(release_verified=receipt['release_verified'], release_lines=receipt['release_lines'], hold_ready=receipt['ready'])
        record('hold', ok_keep=bool(resources), ok_ready=out['hold_ready'], release_verified=out['release_verified'], lines=out['hold'])
        if not out['hold_ready']:
            out['blocked'] = 'keep/arena readiness not verified; no replay exit sent'
            return
        released = out['release_verified'] is True
        # the arena read took long enough for the released titan's tar to kill Sam (Game Over before the quit). With a
        # released boss the game is paused first (the recipe's first step, ESC), then read, then the rest of the recipe.
        paused_first = False
        if released:
            route = out['quit'] = dict(recipe=steps(ARENAKEEP_QUIT), live_verified=False)
            if route['recipe'] and route['recipe'][0][:1] == ['tap ESC']:
                room_step(0, route, f'arenakeep-{code}-quit-00', route['recipe'][0], 'pause first, then the arena read')
                paused_first = True
            route['paused_first'] = paused_first
        snapshot('arena')
        out['exit_method'] = 'pause-quit' if released else 'gameover'
        if released:
            # the replay's pause menu is Tips / System only, and System is Options / Log In / Return to Title Screen /
            # Quit Game: there is no Retire or Return to Private Room, and a released boss gives no Game Over. So the replay
            # ends through 'Return to Title Screen' (ESC, UP to System, ENTER, UP twice from Options (the list wraps: Quit
            # Game, then Return to Title Screen, whether Log In is skipped or not), ENTER), its confirm, the title screen's
            # BOSSES_TITLE_ROW (default 0: the first entry, the latest save) and the load, each step pictured. Where that
            # lands (the private room or the open world) decides what follows: in the world the far fight.
            for i, keys in enumerate(route['recipe']):
                if i == 0 and paused_first: continue   # ESC already sent before the arena read
                state = ui(0)
                # Stop the recipe once its confirm, the title, a load, the room or a Game Over is up: no stray key there.
                if room_settled(state) or state.startswith('UI state: loading') or 'ui_loading_screen_menu_view' in state or \
                   'ui_game_over_menu_view' in state or \
                   ' page=6' in state or ' page=8' in state: break
                state = room_step(0, route, f'arenakeep-{code}-quit-{i:02d}', keys, 'pause menu: System, Return to Title Screen')
                if route['room_steps'][-1].get('pad') != 'PAD script finished':
                    out['soft_failed'].append(f'quit-{i}.pad_finished')
                    break
            out['game_over'] = None
            states = route['after'] = []; dialogs = 0; titles = 0
            for _ in range(LOAD_TRIES + NOT_TICKING_TRIES):
                state = ui(0)
                picked = storyload_picked(route, state)   # None unless the title's Load Game pick was made
                if picked in ('refused', 'loading'):
                    states.append(state[:160])
                    if picked == 'refused': break
                    continue
                if controllable(state) and 'BossBattle' not in state and 'GameOver' not in state and \
                   ('PrivateRoom' not in state or room_settled(state)): break
                if 'ui_game_over_menu_view' in state: states.append(state[:160]); break   # handled below (to the room)
                if 'ui_common_dialogue' in state or 'CommonDialogue' in state or ' page=6' in state:   # the confirm
                    room_step(0, route, f'arenakeep-{code}-confirm-{dialogs}', ['tap ENTER', 'wait 2500'] if dialogs == 0 else
                              ['tap LEFT', 'wait 600', 'tap ENTER', 'wait 2500'] if dialogs == 1 else ['tap UP', 'wait 600', 'tap ENTER', 'wait 2500'],
                              'confirm (ENTER, then LEFT+ENTER, then UP+ENTER)')
                    dialogs += 1
                elif 'TitleMenu' in state or ' page=8' in state or 'ui_title' in state:
                    if titles > 2: states.append(state[:160]); break
                    if STORYLOAD and STORYLOAD_VIA == 'title' and titles == 0:   # Load Game, the world save's row, ENTER (the confirm: above)
                        storyload_title(route, code)
                    else:
                        room_step(0, route, f'arenakeep-{code}-title-{titles}', ['wait 2000'] + ['tap DOWN', 'wait 700'] * TITLE_ROW + ['tap ENTER', 'wait 4000'],
                                  f'title screen: row {TITLE_ROW}, ENTER')
                    titles += 1
                elif 'ui_demo_pause_menu_view' in state: pad_done(0, ['tap RIGHT', 'wait 600', 'tap ENTER', 'wait 1500'])
                elif state.startswith('UI state: loading') or 'ui_loading_screen_menu_view' in state: pad_done(0, [RESUME, settle(1000, '!loading')])
                elif 'Cutscene' in state or state.startswith('UI state: cutscene'): pad_done(0, [SKIP.format(1500), settle(1000, '!cutscene')])
                elif 'ui_ingame_pause_menu_view' in state and len(states) > 6:   # still in the pause menu: the recipe missed
                    states.append(state[:160]); break
                else: time.sleep(3)
                states.append(state[:160])
            state = ui(0)
            if game_over_screen(0):   # Sam died before the quit took: Game Over's first option is Return to Private Room
                out['picture_game_over'] = picture(0, f'arenakeep-gameover-{code}')
                out['game_over'] = True
                back_to_room(0, out)
                state = settle_room(0, out.setdefault('room_skips', []))
            out['landed'] = state[:240]
            out['room_state'] = state[:240]
            out['back_in_room'] = room_settled(state)
            out['in_world'] = controllable(state) and 'PrivateRoom' not in state and 'BossBattle' not in state and 'GameOver' not in state
        else:
            # Existing non-release routes: only the actual Game Over page/flag counts (not Annihilation in play).
            out['game_over'] = bool(until(lambda: game_over_screen(0), ARENAKEEP_WAIT))
            out['picture_game_over'] = picture(0, f'arenakeep-gameover-{code}')
            downs = GAMEOVER_DOWNS.get(str(code), 2 if ARENAKEEP_ROUTE == 'load' else 0)
            out['gameover_downs'] = downs
            if out['game_over'] and ARENAKEEP_ROUTE in ('room', 'roomexit'):
                if downs: pad_done(0, ['tap DOWN', 'wait 700'] * downs)
                out['back_in_room'] = back_to_room(0, out)
                out['room_state'] = settle_room(0, out.setdefault('room_skips', []))[:240]
            elif out['game_over']:
                # 'Load Latest Save Data' (2nd) reloaded the replay's own checkpoint (BossBattle again; its next Game Over's
                # first option then went to the room). Default now: 'Load' (3rd option, BOSSES_GAMEOVER_DOWNS_<CODE> 2) and in its
                # save list BOSSES_LOAD_ROW DOWNs (default 1: the second newest; the newest is the room's autosave) and ENTER, each
                # step pictured; a confirm is taken with ENTER.
                pad_done(0, ['tap DOWN', 'wait 700'] * downs + ['tap ENTER', 'wait 3000'])
                out['picture_load_menu'] = picture(0, f'arenakeep-load-menu-{code}')
                if downs == 2:
                    pad_done(0, ['tap DOWN', 'wait 700'] * LOAD_ROW + ['wait 800'])
                    out['picture_load_row'] = picture(0, f'arenakeep-load-row-{code}')
                    pad_done(0, ['tap ENTER', 'wait 2500'])
                    out['picture_load_confirm'] = picture(0, f'arenakeep-load-confirm-{code}')
                states = out['load_states'] = []
                for _ in range(LOAD_TRIES + NOT_TICKING_TRIES):
                    state = ui(0)
                    if controllable(state) and 'PrivateRoom' not in state and 'BossBattle' not in state and 'GameOver' not in state: break
                    if 'ui_common_dialogue' in state or 'CommonDialogue' in state or 'page=6' in state: pad_done(0, ['tap ENTER', 'wait 2000'])   # a confirm
                    elif 'ui_demo_pause_menu_view' in state: pad_done(0, ['tap RIGHT', 'wait 600', 'tap ENTER', 'wait 1500'])
                    elif state.startswith('UI state: loading') or 'ui_loading_screen_menu_view' in state: pad_done(0, [RESUME, settle(1000, '!loading')])
                    elif 'Cutscene' in state or state.startswith('UI state: cutscene'): pad_done(0, [SKIP.format(1500), settle(1000, '!cutscene')])
                    elif 'ui_game_over_menu_view' in state:   # a Game Over again means the load went back into the replay: stop
                        states.append(state[:160]); break
                    else: time.sleep(3)
                    states.append(state[:160])
                state = ui(0)
                out['in_world'] = controllable(state) and 'PrivateRoom' not in state and 'BossBattle' not in state
                out['world_state'] = state[:240]
        # A released boss's replay ends through the title screen and lands where the save is: the room or the world.
        where = ('world' if out.get('in_world') else 'room') if released else 'room' if ARENAKEEP_ROUTE in ('room', 'roomexit') else 'world'
        if STORYLOAD and (out.get('quit') or {}).get('load_refused'): where = 'refused'   # the game did not take the picked save
        out['destination'] = where
        arrived = room_settled(out.get('room_state', '')) if where == 'room' else out.get('in_world', False)
        out['destination_ready'] = arrived
        record('destination', ok_destination_ready=arrived)
        if not arrived:
            out['blocked'] = 'destination not settled; no post-replay reads or arenarestore sent'
            return
        snapshot(where)
        if ROOMEXIT:   # the mod's own room exit, the restore in the world, the far fight (roomexit_route)
            roomexit_route(out, T, code, where, command, lines, record, snapshot)
            return
        if STORYLOAD:   # a world save loaded with the arena held, then the same restore and far fight (storyload_route)
            storyload_route(out, T, code, where, command, lines, record, snapshot)
            return
        time.sleep(30)
        snapshot(where + '_late')
        out[f'picture_{where}'] = out['steps'][-1]['picture']
        out['restore'] = lines(command('arenarestore', wait=6))
        record('restore', lines=out['restore'], ok_restore=any('SPAWN arenarestore:' in line for line in out['restore']) and
               not any('refused' in line for line in out['restore']))
        snapshot('restored')
        time.sleep(20)
        snapshot('restored_late')
        if (ARENAKEEP_ROUTE == 'load' or released) and out.get('in_world') and T in (2, 3):
            from spawnprobe_smoke import POS
            from spawnfar_smoke import trap_point, far_started
            mark = len(log(0)); ds(0, 'cmd', 'puppet.cargo', 'muleat', '1')
            m = until(lambda: POS.search(log(0)[mark:]), 10)
            here = [float(v) for v in m.groups()] if m else None
            point, _ = trap_point(here, 40, None)
            out.update(porter=here, point=point)
            if point:
                t = command('catcherfar', *(f'{v:g}' for v in point), T, wait=15)
                out['far'] = lines(t); out['far_started'] = far_started(lines(t))
                for at in (4, 30, 60):
                    time.sleep(4 if at == 4 else 26 if at == 30 else 30)
                    out[f'boss_{at}s'] = brief((0,))[0]; out[f'picture_{at}s'] = picture(0, f'arenakeep-far-{at}s')
                try: out['probe'] = probe_brief(probe_read('actors'))
                except Exception as e: out['probe'] = dict(error=str(e)[-200:])
                out['end'] = lines(command('catcherat_end', 101))
                out['far_drop'] = []
                for attempt in range(4):   # refused while the fight still runs (the catcher leaving)
                    if attempt: time.sleep(30)
                    out['far_drop'] += lines(command('catcherfar_drop', 0))
                    if not any('catcherfar_drop refused' in l for l in out['far_drop'][-3:]): break
    finally:
        # Even a soft gate failure gives back our references, subject to the mod's active-fight guards.
        out['arena_drop'] = lines(command('arenadrop'))
        out['references_drop'] = lines(command('catcherfar_drop', 1))
        out['drop'] = out['arena_drop'] + out['references_drop']
        out['kept_after'] = lines(command('catcherkept'))
        out['alive'] = ds(0, 'alive') == 'True'
        record('drop', lines=out['drop'], ok_dropped=bool(out['arena_drop'] and out['references_drop']) and
               not any('refused' in line or 'left alone' in line for line in out['drop']),
               ok_nothing_kept='SPAWN catcherkept: 0 kept' in out['kept_after'], ok_alive=out['alive'])
        if ROOMEXIT or STORYLOAD:
            # The route is whole only with its drops; a run that never reached the room exit (see `blocked`) fails it too.
            reached = bool(out.get('route_ok'))
            out.setdefault('route_steps', []).append(dict(step='drop', ok=out['steps'][-1]['ok']))
            out['route_ok'] = reached and out['steps'][-1]['ok']
            if not out['route_ok']:
                out.setdefault('route_failed', 'drop' if reached else 'before the load' if STORYLOAD else 'before the room exit')
                out.setdefault('log_tail', [m.group(0) for m in ROUTE_LOG.finditer(log(0))][-60:])


def spawn_far(seen, found):
    """BOSSES_SPAWNFAR: keep the arena's territory, leave the arena, a far fight with it (recorded, never judged)."""
    from spawnprobe_smoke import goto as ride_goto, POS
    from spawnfar_smoke import keep_refs, kept_rows, kept_count, far_started, trap_point
    out = seen['spawnfar'] = {}
    kinds = {c['kind'] for c in (found or [])}
    T = 3 if 3 in kinds else 2 if 2 in kinds else 8
    out['type'] = T
    def command(*words, wait=6, text=None):
        mark = len(log(0))
        try: ds(0, 'cmd', 'puppet.cargo', *map(str, words))
        except RuntimeError as e: return f'not sent: {str(e)[-160:]}'
        until(lambda: text in log(0)[mark:] if text else False, wait)
        return log(0)[mark:]
    def lines(text): return re.findall(r'^SPAWN [^\n]*', text, re.M)
    def kept(): t = command('catcherkept', wait=4); return dict(count=kept_count(t), rows=kept_rows(t), lines=lines(t))
    def porter():
        mark = len(log(0)); ds(0, 'cmd', 'puppet.cargo', 'muleat', '1')
        m = until(lambda: POS.search(log(0)[mark:]), 10)
        return [float(v) for v in m.groups()] if m else None
    def data(label, extra=()):
        if not SPAWNFAR_DATA: return
        try: out.setdefault('data', {})[label] = runtime.reader(0, 'bossdata_read.py', *extra, timeout=200)
        except Exception as e: out.setdefault('data', {})[label] = dict(error=str(e)[-300:])
    # the 100 s mission scan in the arena outlasted Sam (the titan's Game Over came before the keep): a quick read,
    # the keep at once, then the scan with the kept read.
    data('arena')
    t = command('catcherkeep', T, text='SPAWN catcherkeep')
    out['keep'] = dict(lines=lines(t), refs=keep_refs(t)); out['kept_in_arena'] = kept()
    resources = re.findall(r'^SPAWN catcherkeep: kept territory \w+ \(\w+, 0x[0-9a-f]+, resource (0x[0-9a-f]+)\)', t, re.M)
    out['kept_resources'] = resources
    data('kept', ('--missions', *resources))   # also the mission scene records (their activation facts), up to 100 s
    if SPAWNFAR_ROUTE == 'goto':
        try:
            done, answers = ride_goto(lambda *a: ds(0, *a), lambda: log(0), [float(v) for v in SPAWNFAR_AT.split(',')])
        except RuntimeError as e:
            done, answers = False, [str(e)[-160:]]
        out['goto'] = dict(done=done, answers=answers)
    else:   # the clean route: the replay ended, back in the room, out of the room into the world
        route = out['route'] = {}
        for i, keys in enumerate(steps(SPAWNFAR_QUIT)):
            room_step(0, route, f'spawnfar-quit-{i}', keys, 'quit the replay: ' + '; '.join(keys))
        route['back_in_room'] = back_to_room(0, route)
        # the room's opening cutscene; the room's load waiting on its loading screen (Resume Game) while the exit
        # was sent (the game faulted and hung). Through both until the controllable room, and the exit only there.
        state = settle_room(0, route.setdefault('room_skips', []))
        route['room_ready'] = state[:240]; route['room_settled'] = settled = room_settled(state)
        room_step(0, route, 'spawnfar-room-ready', [], 'the controllable room')
        if not settled:
            route['exit'] = ['not sent: the room never became controllable']
        elif SPAWNFAR_EXIT == 'none':
            route['exit'] = ['not asked: the route ends in the room (the direct exit crashed the game)']
        else:
            for i, keys in enumerate(steps(SPAWNFAR_EXIT)):
                room_step(0, route, f'spawnfar-exit-{i}', keys, 'out of the room: ' + '; '.join(keys))
        # The way out: a load (Resume Game at 100 %), cutscenes skipped, until the world is played outside the room.
        seen_out = route['out_states'] = []
        for _ in range(LOAD_TRIES if settled and SPAWNFAR_EXIT != 'none' else 0):
            state = ui(0)
            if controllable(state) and 'PrivateRoom' not in state: break
            if 'ui_demo_pause_menu_view' in state: pad_done(0, ['tap RIGHT', 'wait 600', 'tap ENTER', 'wait 1500'])
            elif state.startswith('UI state: loading') or 'ui_loading_screen_menu_view' in state: pad_done(0, [RESUME, settle(1000, '!loading')])
            elif 'Cutscene' in state or state.startswith('UI state: cutscene'): pad_done(0, [SKIP.format(1500), settle(1000, '!cutscene')])
            else: time.sleep(3)
            seen_out.append(state[:160])
        state = ui(0)
        route['in_world'] = controllable(state) and 'PrivateRoom' not in state; route['state'] = state[:240]
    time.sleep(20)
    out['kept_away'] = kept(); out['picture_away'] = picture(0, 'spawnfar-away')
    data('away', resources)
    if SPAWNFAR_DATA and SPAWNFAR_SCENE:   # the arena's mission scene activated in the open world, then deactivated
        arena = (out.get('data') or {}).get('kept') or {}
        found = sorted({m for t in arena.get('territories', []) for v in (t.get('mission_matches') or {}).values() for m in v['missions']})
        scene = out['scene'] = dict(missions=found)
        if found:
            M = found[0]
            scene['read'] = lines(command('scenefact', M, 2, text='SPAWN scenefact'))
            scene['set'] = lines(command('scenefact', M, 1, text='reads'))
            time.sleep(60); data('scene-on', resources); scene['kept'] = kept(); scene['picture'] = picture(0, 'spawnfar-scene-on')
            scene['clear'] = lines(command('scenefact', M, 0, text='reads'))
            time.sleep(30); data('scene-off', resources)
    if not SPAWNFAR:   # the data probe alone: the references back, no far request
        out['drop'] = lines(command('catcherfar_drop', 1, text='SPAWN catcherfar_drop')); out['kept_after'] = kept()
        return
    # out of a replay arena the porter hung at z 446 / 547 over ground at about 149 (read 20 s after the goto): his
    # heights are recorded until two reads 3 s apart agree, and the trap point takes the ground's height when he is not on it.
    heights = []
    for _ in range(10):
        here = porter(); heights.append(here[2] if here else None)
        if len(heights) >= 2 and None not in heights[-2:] and abs(heights[-1] - heights[-2]) < 0.5: break
        time.sleep(3)
    point, on_ground = trap_point(here, 40, SPAWNFAR_GROUND_Z)
    out.update(point=point, porter=here, porter_heights=heights, porter_on_ground=on_ground)
    if point:
        out['guard'] = lines(command('catcherfar', *(f'{v:g}' for v in point), T, wait=8, text='SPAWN catcherfar refused'))   # no S, null record
        # a titan or whale away from its arena crashed the game after the fight began (its components' data went
        # with the arena's file); the mod refuses it with S 1 since 4cb87f9+1, S 2 (BOSSES_SPAWNFAR_FORCE=1) tries anyway.
        S = 2 if SPAWNFAR_FORCE and T in (2, 3) else 1
        out['stand_in_mode'] = S
        t = command('catcherfar', *(f'{v:g}' for v in point), T, S, wait=15, text='SPAWN far catcher fight started')
        out['far'] = dict(lines=lines(t), started=far_started(lines(t)))
        for at in (4, 16):
            time.sleep(4 if at == 4 else 12)
            out[f'boss_{at}s'] = brief((0,))[0]; out[f'picture_{at}s'] = picture(0, f'spawnfar-{at}s')
        out['end'] = lines(command('catcherat_end', 101))
    # The drop is refused while the fight runs (the catcher leaving after command 1): up to three tries, 30 s apart.
    out['drop'] = []
    for attempt in range(3):
        if attempt: time.sleep(30)
        out['drop'] += lines(command('catcherfar_drop', 1, text='SPAWN catcherfar_drop'))
        if not any('catcherfar_drop refused' in l for l in out['drop'][-3:]): break
    out['kept_after'] = kept()

def mission_check(seen, where):
    """BOSSES_MISSIONCHECK: `missioncheck ID F` for each replay id, F 0 then 1 (all 17 said no with F 0, world and
    room alike); the mod's line per id and flag (or the answer it gave): rows[where][ID] and rows[where + '-flag1'][ID]."""
    for flag in (0, 1):
        rows = seen.setdefault('missioncheck', {})[where + ('-flag1' if flag else '')] = {}
        for mission in REPLAY_IDS:
            mark = len(log(0))
            try: ds(0, 'cmd', 'puppet.cargo', 'missioncheck', str(mission), str(flag))
            except RuntimeError as e: rows[str(mission)] = f'not sent: {str(e)[-120:]}'; continue
            line = until(lambda: re.search(rf'^SPAWN (?:missioncheck {mission} flag {flag}[^\n]*the game\'s check says (?:yes|no)|refused[^\n]*|unavailable[^\n]*)', log(0)[mark:], re.M), 10)
            rows[str(mission)] = line.group(0) if line else 'no answer'

def mission_start(index, mission):
    """BOSSES_MISSIONSTART: one Boss Battle replay mission started from the world by the mod, followed and recorded."""
    from spawnprobe_smoke import POS
    seen = report.setdefault('missionstart', {})[mission] = {}
    if not launch(index, SAVES[0], (0,), seen):
        return
    for command in (('replaylog', '1'), ('replay', '0'), ('bosslife', '1')):
        ds(0, 'cmd', 'puppet.cargo', *command); time.sleep(2)
    def porter():
        mark = len(log(0)); ds(0, 'cmd', 'puppet.cargo', 'muleat', '1')
        m = until(lambda: POS.search(log(0)[mark:]), 10)
        return [float(v) for v in m.groups()] if m else None
    if MISSIONSTART_AT:
        from spawnprobe_smoke import goto as ride_goto
        try: done, answers = ride_goto(lambda *a: ds(0, *a), lambda: log(0), [float(v) for v in MISSIONSTART_AT.split(',')])
        except RuntimeError as e: done, answers = False, [str(e)[-160:]]
        seen['goto'] = dict(done=done, answers=answers); time.sleep(20)
    seen['porter_before'] = porter(); seen['ui_before'] = ui(0)[:200]
    mark = len(log(0))
    ds(0, 'cmd', 'puppet.cargo', 'missionstart', mission)
    until(lambda: re.search(r'^SPAWN (missionstart|refused)[^\n]*(started|refused)', log(0)[mark:], re.M), 15)
    seen['lines'] = re.findall(r'^SPAWN (?:missionstart|refused)[^\n]*', log(0)[mark:], re.M)
    seen['started'] = any('started (0x33b80a0' in l for l in seen['lines'])
    if not seen['started']:
        seen['alive'] = ds(0, 'alive') == 'True'; return
    checks = seen['checks_after'] = {}
    for at in (5, 20, 60):   # where the id stands while the game takes it (or not)
        time.sleep(at - (5 if at == 20 else 20 if at == 60 else 0))
        m2 = len(log(0)); ds(0, 'cmd', 'puppet.cargo', 'missioncheck', mission, '0')
        until(lambda: 'deferred list' in log(0)[m2:] or 'no record' in log(0)[m2:], 10)
        checks[f'{at}s'] = re.findall(rf'^SPAWN missioncheck {mission} flag 0[^\n]*', log(0)[m2:], re.M)
        if started(0, mark): break
    seen['replay_began'] = bool(until(lambda: started(0, mark), 30))
    seen['in_play'] = through_loading(0, seen)
    seen['porter_during'] = porter()
    found = until(lambda: bosses((0,))[0]['catchers'], 60 if seen['in_play'] else 10)
    seen['catcher_types'] = sorted({c['kind'] for c in (found or [])})
    seen['kind'] = {0: 'octopus', 1: 'quad', 2: 'whale', 3: 'titan', 4: 'ghost'}.get(seen['catcher_types'][0]) if len(seen['catcher_types']) == 1 else None
    seen['memory'] = brief((0,))[0]
    seen['replay_lines'] = replay_lines(0)[-4:]
    seen['bosslife_lines'] = re.findall(r'^BOSSLIFE replay[^\n]*', log(0), re.M)[-3:]
    seen['storyboss'] = re.findall(r'^STORYBOSS[^\n]*', log(0), re.M)[-4:]
    try: seen['probe'] = probe_brief(probe_read('actors'))
    except Exception as e: seen['probe'] = dict(error=str(e)[-200:])
    try:
        from spawnprobe_smoke import summary
        read = runtime.reader(0, 'spawners_read.py', '--json', timeout=90); seen['spawners'] = summary(read) if 'error' not in read else read
    except Exception as e: seen['spawners'] = dict(error=str(e)[-200:])
    seen['picture'] = picture(0, f'mission{mission}')
    time.sleep(15); seen['picture_fight'] = picture(0, f'mission{mission}-fight')
    # The end: its Game Over (the boss wins) and the first option, then wherever that leads.
    seen['game_over'] = bool(until(lambda: died(0), MISSIONSTART_WAIT))
    if seen['game_over']:
        seen['back'] = back_to_room(0, seen)
    seen['ui_after'] = ui(0)[:240]; seen['porter_after'] = porter()
    seen['picture_after'] = picture(0, f'mission{mission}-after')
    seen['alive'] = ds(0, 'alive') == 'True'

# ---- BOSSES_WARRIORS=1: the mod's humaninv / warriorat / warriorrelease acceptance sequence on one copy --------------
# Readers of the mod's lines (pure), then the route. The texts are spawners.cpp's (mod feature warriors): a refusal is
# `SPAWN warriorat refused: WHY` (or the gate's `SPAWN refused: WHY`); the native request follows the line `guards
# passed, requesting N`, so a refusal with no such line before it was made before any native call.
WARRIOR_LOG = re.compile(r'^(?:SPAWN|HUMAN|WARRIOR|REPLAY)[^\n]*', re.M)
HUMANINV_END = r'^(?:HUMANINV registry mission scenes|HUMANINV scene registry unavailable|SPAWN humaninv (?:refused|unavailable)|SPAWN (?:refused|unavailable))'
WARRIORAT_END = r'^SPAWN (?:warriorat requested|warriorat refused|refused|unavailable)'
WARRIORRELEASE_END = r'^SPAWN (?:warriorrelease|refused|unavailable|cleanup line waits)'


def human_inventory(text):
    """One `humaninv`'s lines: the unit resources (MuleType, pool, live, body data; `free` is pool less live, the upper
    bound: the mod's own count also takes the reinforcement limit), each pool actor under its resource, the refusals."""
    rows = re.findall(r'^(?:HUMANINV|SPAWN humaninv|SPAWN missioncheck|SPAWN refused|SPAWN unavailable)[^\n]*', text, re.M)
    def fields(line, *names): return {n: (re.search(rf' {n} (\S+)', line) or [None, None])[1] for n in names}
    resources, actors, last = [], [], None
    for line in rows:
        if line.startswith('HUMANINV resource '):
            r = fields(line, 'resource', 'UUID', 'unit', 'MuleType', 'pool', 'live', 'bodyData', 'config', 'variation')
            counted = (r['pool'] or '').isdigit() and (r['live'] or '').isdigit()
            r.update(free=int(r['pool']) - int(r['live']) if counted else None,
                     body_loaded=bool(r['bodyData']) and r['bodyData'].startswith('0x') and int(r['bodyData'], 16) != 0, line=line)
            resources.append(r); last = r['resource']
        elif line.startswith('HUMANINV actor '):
            actors.append(dict(fields(line, 'actor', 'id', 'kind', 'poolSlot', 'live', 'nativeLookup', 'matchesPool'), resource=last, line=line))
    refused = [l for l in rows if l.startswith(('SPAWN humaninv refused', 'SPAWN humaninv unavailable', 'SPAWN refused', 'SPAWN unavailable'))]
    total = re.search(r'^HUMANINV registered human/warrior resources (\d+)', text, re.M)
    return dict(lines=rows, resources=resources, actors=actors, warriors=[l for l in rows if l.startswith('HUMANINV warrior ')],
                battle=[r for r in resources if r['MuleType'] == '4'], registered=int(total.group(1)) if total else None,
                refused=refused, listed=bool(total), answered=bool(total or refused))


def warrior_resource(inventory):
    """The battle warriors' resource to ask with: MuleType 4, body data loaded, a free slot; None when there is none."""
    return next((r for r in inventory['battle'] if r['body_loaded'] and r['free']), None)


def warriorat_receipt(text):
    """One `warriorat`'s lines. clean_refusal: refused with no native request made. made: an id line per returned id and
    nothing refused beside them."""
    rows = re.findall(r'^SPAWN [^\n]*', text, re.M)
    refused = [l for l in rows if l.startswith(('SPAWN warriorat refused', 'SPAWN refused', 'SPAWN unavailable'))]
    requested = any('guards passed, requesting' in l for l in rows)
    ids = re.findall(r'^SPAWN warriorat id (0x[0-9a-f]+) kind \d+ actor 0x[0-9a-f]+ moved \d', text, re.M)
    total = re.search(r'^SPAWN warriorat requested (\d+) returned (\d+); owned key coop-warrior count (\d+)', text, re.M)
    returned, owned = (int(total.group(2)), int(total.group(3))) if total else (None, None)
    return dict(lines=rows, refused=refused, native_requested=requested, ids=ids, returned=returned, owned=owned,
                kinds=re.findall(r'^SPAWN warriorat id 0x[0-9a-f]+ kind (\d+) actor ', text, re.M), bad_state=[l for l in rows if 'made in a bad state' in l],
                clean_refusal=bool(refused) and not requested and not ids and not total,
                made=bool(ids) and not refused and returned == len(ids), answered=bool(refused or total))


def warriorrelease_receipt(text):
    """One `warriorrelease`'s lines: the ids released (native lookup and list entries gone), the refusals (a failed
    release keeps its bookkeeping), or nothing owned."""
    rows = re.findall(r'^SPAWN [^\n]*', text, re.M)
    released = re.findall(r'^SPAWN warriorrelease id (0x[0-9a-f]+): native lookup gone, route/camp/list entries gone', text, re.M)
    refused = [l for l in rows if l.startswith(('SPAWN warriorrelease refused', 'SPAWN refused', 'SPAWN unavailable', 'SPAWN cleanup line waits'))]
    nothing = 'SPAWN warriorrelease: no owned warriors' in rows
    return dict(lines=rows, released=released, refused=refused, nothing_owned=nothing, answered=bool(released or refused or nothing))


def warrior_gone(inventory, actor_id):
    """The id's pool actor is no longer live in a listed inventory (the pool keeps the actor object: live 0, native
    lookup 0x0). An inventory that was refused or not listed proves nothing."""
    if not inventory['listed']: return False
    return not any(a['id'] == actor_id and (a['live'] != '0' or a['nativeLookup'] != '0x0') for a in inventory['actors'])


def warriors_command(out, *words, wait=10, until_text=None):
    """A test command to s0's puppet.cargo; the log from its mark, once UNTIL_TEXT came (at most WAIT s) and a moment for
    the lines after it."""
    mark = len(log(0))
    try: ds(0, 'cmd', 'puppet.cargo', *map(str, words))
    except RuntimeError as e:
        out.setdefault('command_errors', []).append(dict(command=list(map(str, words)), error=str(e)[-160:]))
        return ''
    if until_text is None: time.sleep(wait)
    else: until(lambda: re.search(until_text, log(0)[mark:], re.M), wait); time.sleep(1)
    return log(0)[mark:]


def warriors_health():
    try: faults = not runtime.no_faults(0, [(0, runtime.active[0])])
    except Exception as e: faults = f'unread: {str(e)[-120:]}'
    return dict(alive=ds(0, 'alive') == 'True', fault_records=faults)


def warriors_step(out, name, **fields):
    """One named step of the report: its fields (an `ok_` field that is false fails it), the UI line, a picture, the
    game alive and no fault record. The first failure names the route's `failed` and stores the log tail."""
    state = room_step(0, out, f"warriors-{out['code']}-{name}", [], name)
    health = warriors_health()
    failed = [key for key, value in fields.items() if key.startswith('ok_') and not value]
    failed += ['ok_alive'] * (not health['alive']) + ['ok_no_fault_record'] * (health['fault_records'] is not False)
    out['steps'].append(dict(step=name, **fields, **health, ui=state, picture=out['room_steps'][-1]['picture'], ok=not failed, failed=failed))
    if failed and 'failed' not in out:
        out['failed'] = name
        out['log_tail'] = [m.group(0) for m in WARRIOR_LOG.finditer(log(0))][-60:]
    return not failed


def warriors_inventory(out, label):
    inventory = human_inventory(warriors_command(out, 'humaninv', wait=15, until_text=HUMANINV_END))
    out['inventories'][label] = inventory
    return inventory


def warriors_point(out):
    """Where the porter stands (`muleat 1`'s line) and the point WARRIORS_M m east of him at his height."""
    from spawnprobe_smoke import POS
    from spawnfar_smoke import trap_point
    mark = len(log(0))
    try: ds(0, 'cmd', 'puppet.cargo', 'muleat', '1')
    except RuntimeError as e: out.setdefault('command_errors', []).append(dict(command=['muleat', '1'], error=str(e)[-160:]))
    m = until(lambda: POS.search(log(0)[mark:]), 10)
    here = [float(v) for v in m.groups()] if m else None
    return here, trap_point(here, WARRIORS_M, None)[0]


def inventory_brief(inventory):
    return dict(registered=inventory['registered'], resources=[r['line'] for r in inventory['resources']], refused=inventory['refused'],
                battle=[dict(resource=r['resource'], uuid=r['UUID'], body_data=r['bodyData'], pool=r['pool'], live=r['live'], free=r['free'])
                        for r in inventory['battle']])


def warriors_world(seen, code):
    """Step warriors-world, before the room: the open world's inventory and mission gates, then `warriorat 1 X Y Z`
    beside the porter, which must be refused before the native request (no battle resource is loaded there)."""
    out = seen['warriors'] = dict(code=code, steps=[], findings={}, inventories={})
    world = ui(0)
    inventory = warriors_inventory(out, 'world')
    gates = {}
    for mission in ('20615', '25320'):
        text = warriors_command(out, 'missioncheck', mission, wait=10,
                                until_text=rf"^SPAWN (?:missioncheck {mission} flag 0: [^\n]*(?:the game's check says (?:yes|no)|refused)|refused|unavailable)")
        gates[mission] = re.findall(r'^SPAWN [^\n]*', text, re.M)
    here, point = warriors_point(out)
    receipt = warriorat_receipt(warriors_command(out, 'warriorat', 1, *(f'{v:g}' for v in point), wait=20, until_text=WARRIORAT_END)) if point \
        else warriorat_receipt('')
    out['findings']['world_refusal'] = receipt['refused'][0] if receipt['clean_refusal'] else None
    warriors_step(out, 'warriors-world', world_state=world[:240], world_settled=world_settled(world), inventory=inventory_brief(inventory),
                  inventory_lines=inventory['lines'][-40:], missioncheck=gates, porter=here, point=point, lines=receipt['lines'],
                  refusal=receipt['refused'], native_requested=receipt['native_requested'],
                  ok_porter_place=bool(point), ok_answered=receipt['answered'], ok_refused_before_native=receipt['clean_refusal'])
    if receipt['ids'] or receipt['owned'] or receipt['native_requested']:   # it made one after all: never left behind
        out['world_cleanup'] = warriorrelease_receipt(warriors_command(out, 'warriorrelease', wait=20, until_text=WARRIORRELEASE_END))['lines']


def warriors_spawn(out, name, resource, observe, shots, live_before, world=False):
    """`warriorat 1 X Y Z [0xRESOURCE]` WARRIORS_M m from the porter. A clean refusal is the step's outcome (a finding);
    otherwise one new id, its actor line of a fresh `humaninv` and OBSERVE s alive with no fault record (pictures at
    SHOTS). The ids the mod reported (to release and to look for afterwards). WORLD (the open-world route): the id of
    kind 1 and no bad-state line are required too; `warriorbody` 3 s after the request (and once more after the watch
    when the body was not there), the porter's blood before and after and the actor-field lines at the end are findings."""
    here, point = warriors_point(out)
    if not point:
        warriors_step(out, name, porter=here, lines=[], outcome='not sent', ok_porter_place=False)
        return []
    def ask(): return warriorat_receipt(warriors_command(out, 'warriorat', 1, *(f'{v:g}' for v in point), *([resource] if resource else []),
                                                         wait=30, until_text=WARRIORAT_END))
    receipt = ask(); waited = 0
    # Just after a move the camp's patrol paths may not be loaded yet: asked again, 5 times at most.
    while waited < 5 and receipt['clean_refusal'] and any('no loaded patrol path' in l for l in receipt['refused']):
        waited += 1; time.sleep(15); receipt = ask()
    out['patrol_path_waits'] = waited
    sent = dict(porter=here, point=point, resource=resource, lines=receipt['lines'], refusal=receipt['refused'], ids=receipt['ids'],
                native_requested=receipt['native_requested'])
    if receipt['clean_refusal']:
        warriors_step(out, name, **sent, outcome='refused', ok_answered=True)
        return []
    made = receipt['made'] and len(receipt['ids']) == 1 and receipt['ids'][0] not in live_before
    extra = {}
    if world:
        blood = lambda: probe_brief(probe_read('actors')).get('blood')
        time.sleep(3)
        body = warriorbody_receipt(warriors_command(out, 'warriorbody', wait=15, until_text=WARRIORBODY_END))
        extra = dict(body_lines=body['lines'], body_refused=body['refused'], realized=body['realized'], promoted=body['promoted'],
                     porter_blood=[blood()], soft_failed=not body['realized'], ok_kind_1=receipt['kinds'] == ['1'],
                     ok_no_bad_state=not receipt['bad_state'], ok_body_answered=body['answered'])
    inventory = warriors_inventory(out, name)
    mine = [a for a in inventory['actors'] if a['id'] in receipt['ids']]
    samples, began = [], time.monotonic()
    for at in sorted({s for s in shots if s < observe} | {observe}):
        time.sleep(max(0, began + at - time.monotonic()))
        samples.append(dict(at_s=at, **warriors_health(), ui=ui(0)[:160], **(dict(picture=picture(0, f"{name}-{out['code']}-{at}s")) if at in shots else {})))
    if world:
        if not extra['realized']:   # the game's own LOD pass may have made the body since
            late = warriorbody_receipt(warriors_command(out, 'warriorbody', wait=15, until_text=WARRIORBODY_END))
            extra.update(body_lines_late=late['lines'], realized=late['realized'], promoted=extra['promoted'] or late['promoted'],
                         soft_failed=not late['realized'], ok_body_answered=extra['ok_body_answered'] and late['answered'])
        end = warriors_inventory(out, name + '-end')
        extra['porter_blood'].append(blood())
        extra.update(warrior_lines_end=end['warriors'], actor_lines_end=[a['line'] for a in end['actors'] if a['id'] in receipt['ids']],
                     porter_hurt=None if None in extra['porter_blood'] else extra['porter_blood'][0] != extra['porter_blood'][1])
    warriors_step(out, name, **sent, **extra, outcome='made' if made else 'unclear', returned=receipt['returned'], owned=receipt['owned'],
                  actor_lines=[a['line'] for a in mine], warrior_lines=inventory['warriors'], seconds=observe, samples=samples,
                  ok_answered=receipt['answered'], ok_made_one_new_id=made,
                  ok_actor_live=bool(mine) and all(a['live'] == '1' and a['matchesPool'] == 'yes' for a in mine),
                  ok_alive_throughout=all(r['alive'] for r in samples), ok_no_fault_record_throughout=all(r['fault_records'] is False for r in samples))
    return receipt['ids']


def warriors_release(out, name, ids):
    """`warriorrelease`, then `humaninv`: every id made here released and no longer live. With nothing made, the mod's
    'no owned warriors' (or a refusal) is the answer wanted."""
    receipt = warriorrelease_receipt(warriors_command(out, 'warriorrelease', wait=20, until_text=WARRIORRELEASE_END))
    inventory = warriors_inventory(out, name)
    fields = dict(ids=ids, lines=receipt['lines'], released=receipt['released'], refusal=receipt['refused'],
                  actor_lines=[a['line'] for a in inventory['actors'] if a['id'] in ids], inventory_refused=inventory['refused'])
    if not ids:
        return warriors_step(out, name, **fields, outcome='nothing owned' if receipt['nothing_owned'] else 'refused' if receipt['refused'] else 'unclear',
                             ok_answered=receipt['answered'], ok_nothing_released=not receipt['released'])
    return warriors_step(out, name, **fields, outcome='released' if set(ids) <= set(receipt['released']) else 'unclear',
                         ok_answered=receipt['answered'], ok_released_each=set(ids) <= set(receipt['released']) and not receipt['refused'],
                         ok_ids_gone=all(warrior_gone(inventory, i) for i in ids))


def warriors_leave(out):
    """Out of the replay as arena_keep's released-boss route leaves it: the pause menu's System, Return to Title Screen
    (BOSSES_ARENAKEEP_QUIT), its confirm, the title's row BOSSES_TITLE_ROW and the load, to the settled room or the
    world; a Game Over on the way takes its first option, Return to Private Room. The last UI state."""
    code = out['code']; tag = out.get('prefix', 'warriors')   # the Higgs probe leaves the same way, under its own names
    route = out['quit'] = dict(recipe=steps(ARENAKEEP_QUIT), live_verified=False)
    def stop(state):   # no stray key into a confirm, the title, a load, the room or a Game Over
        return room_settled(state) or state.startswith('UI state: loading') or 'ui_loading_screen_menu_view' in state or \
            'ui_game_over_menu_view' in state or ' page=6' in state or ' page=8' in state
    for i, keys in enumerate(route['recipe']):
        if stop(ui(0)): break
        room_step(0, route, f'{tag}-{code}-quit-{i:02d}', keys, 'pause menu: System, Return to Title Screen')
        if route['room_steps'][-1].get('pad') != 'PAD script finished':
            route['pad_failed'] = i
            break
    states = route['after'] = []; dialogs = titles = 0
    for _ in range(LOAD_TRIES + NOT_TICKING_TRIES):
        state = ui(0)
        picked = storyload_picked(route, state)   # None unless the title's Load Game pick was made (BOSSES_WARRIORS_EXIT=load)
        if picked in ('refused', 'loading'):
            states.append(state[:160])
            if picked == 'refused': break
            continue
        if controllable(state) and 'BossBattle' not in state and 'GameOver' not in state and \
           ('PrivateRoom' not in state or room_settled(state)): break
        if 'ui_game_over_menu_view' in state: states.append(state[:160]); break
        if 'ui_common_dialogue' in state or 'CommonDialogue' in state or ' page=6' in state:   # the confirm
            room_step(0, route, f'{tag}-{code}-confirm-{dialogs}', ['tap ENTER', 'wait 2500'] if dialogs == 0 else
                      ['tap LEFT', 'wait 600', 'tap ENTER', 'wait 2500'] if dialogs == 1 else ['tap UP', 'wait 600', 'tap ENTER', 'wait 2500'],
                      'confirm (ENTER, then LEFT+ENTER, then UP+ENTER)')
            dialogs += 1
        elif 'TitleMenu' in state or ' page=8' in state or 'ui_title' in state:
            if titles > 2: states.append(state[:160]); break
            if (globals().get('WARWORLD_LOAD') or globals().get('HIGGSWORLD')) and STORYLOAD_VIA == 'title' and titles == 0:   # Load Game, the world save's row, ENTER
                storyload_title(route, code, f'{tag}-{code}')
            else:
                room_step(0, route, f'{tag}-{code}-title-{titles}', ['wait 2000'] + ['tap DOWN', 'wait 700'] * TITLE_ROW + ['tap ENTER', 'wait 4000'],
                          f'title screen: row {TITLE_ROW}, ENTER')
            titles += 1
        elif 'ui_demo_pause_menu_view' in state: pad_done(0, ['tap RIGHT', 'wait 600', 'tap ENTER', 'wait 1500'])
        elif state.startswith('UI state: loading') or 'ui_loading_screen_menu_view' in state: pad_done(0, [RESUME, settle(1000, '!loading')])
        elif 'Cutscene' in state or state.startswith('UI state: cutscene'): pad_done(0, [SKIP.format(1500), settle(1000, '!cutscene')])
        elif 'ui_ingame_pause_menu_view' in state and len(states) > 6:   # still in the pause menu: the recipe missed
            states.append(state[:160]); break
        else: time.sleep(3)
        states.append(state[:160])
    out['game_over'] = bool(game_over_screen(0))
    if out['game_over']:   # the soldiers killed Sam before the quit took
        out['picture_game_over'] = picture(0, f'{tag}-gameover-{code}')
        back_to_room(0, out)
    state = ui(0)
    if 'PrivateRoom' in state and not room_settled(state):
        state = settle_room(0, out.setdefault('room_skips', []))
    return state


def warriors_arrive(seen, code):
    """Step warriors-replay, once map_code has started the replay and gone through its load: (the route's record,
    whether the battlefield is controllable)."""
    out = seen.setdefault('warriors', dict(code=code, steps=[], findings={}, inventories={}))
    in_play = bool(seen.get('in_play'))
    warriors_step(out, 'warriors-replay', started_with=seen.get('started_with'), figures_open=seen.get('figures_open'),
                  play_state=seen.get('play_state'), skips=len(seen.get('load_clicks') or []), lines=re.findall(r'^REPLAY[^\n]*', log(0), re.M)[-6:],
                  ok_room_entered=bool(seen.get('room_entered')), ok_replay_started=bool(seen.get('started_with')), ok_battlefield_controllable=in_play)
    if not in_play: out['blocked'] = 'no controllable battlefield; nothing asked of it'
    return out, in_play


def warriors_choose(out):
    """Step warriors-inventory: the battlefield's `humaninv` and the battle warriors' resource to ask with (or None)."""
    inventory = warriors_inventory(out, 'battlefield')
    chosen = warrior_resource(inventory)
    out['findings']['battle_resource'] = chosen and dict(resource=chosen['resource'], uuid=chosen['UUID'], body_data=chosen['bodyData'], free=chosen['free'])
    warriors_step(out, 'warriors-inventory', inventory=inventory_brief(inventory), lines=inventory['lines'][-60:], chosen=chosen,
                  candidates=len(inventory['battle']), soft_failed=not chosen, ok_answered=inventory['answered'])
    return inventory, chosen


def warriors_battle(seen, code):
    """Steps warriors-replay to warriors-end, once map_code has started the replay and gone through its load."""
    out = seen.setdefault('warriors', dict(code=code, steps=[], findings={}, inventories={}))
    find = out['findings']
    find.update(battle_resource=None, spawn_worked=False, release_worked=False, respawn_worked=None, rerelease_worked=None, slot_reused=None)
    if not warriors_arrive(seen, code)[1]: return
    try:
        inventory, chosen = warriors_choose(out)
        live = {a['id'] for a in inventory['actors'] if a['live'] != '0'}
        resource = chosen['resource'] if chosen else None   # none: asked without one, for the mod's own refusal
        ids = warriors_spawn(out, 'warriors-spawn', resource, WARRIORS_OBSERVE, WARRIORS_SHOTS, live)
        find['spawn_worked'] = spawned = out['steps'][-1]['ok'] and out['steps'][-1].get('outcome') == 'made'
        find['spawn_refusal'] = out['steps'][-1].get('refusal') or None
        released = warriors_release(out, 'warriors-release', ids)
        find['release_worked'] = bool(ids) and released
        if spawned:
            again = warriors_spawn(out, 'warriors-spawn-again', resource, 5, (3,), live)
            find['respawn_worked'] = out['steps'][-1]['ok'] and out['steps'][-1].get('outcome') == 'made'
            find['slot_reused'] = bool(again) and again == ids
            find['rerelease_worked'] = bool(again) and warriors_release(out, 'warriors-release-again', again)
    finally:
        landed = warriors_leave(out)
        after = warriors_inventory(out, 'after')
        before = {r['UUID']: r['resource'] for r in out['inventories'].get('battlefield', dict(resources=[]))['resources']}
        find['unloaded'] = sorted(u for u in before if u not in {r['UUID'] for r in after['resources']}) if after['listed'] else None
        out['landed'] = landed[:240]
        back, world = room_settled(landed), world_settled(landed)
        warriors_step(out, 'warriors-end', landed=landed[:240], back_in_room=back, in_world=world, game_over=out.get('game_over'),
                      inventory=inventory_brief(after), lines=after['lines'][-40:], ok_left_replay=back or world)
        if 'failed' in out: out['log_tail_end'] = [m.group(0) for m in WARRIOR_LOG.finditer(log(0))][-60:]


def warriors_error(seen, code, error):
    out = seen.setdefault('warriors', dict(code=code, steps=[], findings={}, inventories={}))
    out['error'] = repr(error)[-300:]
    out.setdefault('failed', 'error')
    try: out.setdefault('log_tail', [m.group(0) for m in WARRIOR_LOG.finditer(log(0))][-60:])
    except Exception: pass


def warriors_verdict(out):
    """Run level: the world's refusal clean, every later step done or refused cleanly, the route to its end, no crash
    or fault record (each step carries them)."""
    rows = out.get('steps') or []
    names = [r['step'] for r in rows]
    ok = not out.get('error') and {'warriors-world', 'warriors-replay', 'warriors-inventory', 'warriors-spawn', 'warriors-release',
                                    'warriors-end'} <= set(names) and all(r['ok'] for r in rows)
    return dict(ok=ok, failed=out.get('failed'), error=out.get('error'), findings=out.get('findings') or {},
                steps=[dict(step=r['step'], ok=r['ok'], outcome=r.get('outcome'), failed=r['failed']) for r in rows])


# ---- BOSSES_WARRIORS=world: a battle warrior kept past the Cliff replay and made again in the open world ---------------
# Readers of the mod's lines (pure), then the route. The texts are spawners.cpp's (mod feature warriors2); the five verbs'
# gate answers are `SPAWN warrior keep refused: WHY` and `SPAWN warrior keep unavailable: WHY` (mod.cpp).
WARWORLD_LOG = re.compile(r'^(?:SPAWN|HUMANINV|WARRIORBODY|ROOMEXIT|REPLAY)[^\n]*', re.M)
WARRIOR_GATE = ('SPAWN warrior keep refused', 'SPAWN warrior keep unavailable', 'SPAWN refused', 'SPAWN unavailable')
WARRIORKEEP_END = r'^SPAWN (?:warriorkeep ready|warriorkeep refused|warriorkeep: resource \S+ is kept already|warrior keep (?:refused|unavailable)|refused|unavailable)'
WARRIORKEPT_END = r'^SPAWN (?:warriorkept|warrior keep (?:refused|unavailable)|refused|unavailable)'
WARRIORRESTORE_END = r'^SPAWN (?:warriorrestore|warrior keep (?:refused|unavailable)|refused|unavailable)'
WARRIORDROP_END = r'^SPAWN (?:warriordrop|warrior keep (?:refused|unavailable)|refused|unavailable)'
WARRIORBODY_END = r'^(?:WARRIORBODY id \S+ (?:realized|not at LOD 0|after )|WARRIORBODY refused|WARRIORBODY: no owned|SPAWN (?:warrior keep (?:refused|unavailable)|refused|unavailable))'
WARWORLD_MILESTONES = ('kept', 'exited', 'restored', 'body_loaded', 'spawned', 'realized', 'released', 'dropped')


def warriorkeep_receipt(text):
    """One `warriorkeep`'s lines. ok: a `references N -> N+1` line per held object, the ready line counting the same
    objects, nothing refused. The resource the mod kept (the ready line's)."""
    rows = re.findall(r'^SPAWN [^\n]*', text, re.M)
    refs = [(what, obj, int(a), int(b)) for what, obj, a, b in
            re.findall(r'^SPAWN warriorkeep: (.+?) (0x[0-9a-f]+) vtable 0x[0-9a-f]+, references (\d+) -> (\d+)$', text, re.M)]
    ready = re.search(r'^SPAWN warriorkeep ready: resource (0x[0-9a-f]+) UUID (\S+), (\d+) objects held', text, re.M)
    refused = [l for l in rows if l.startswith(('SPAWN warriorkeep refused',) + WARRIOR_GATE) or 'reference increment not verified' in l]
    already = [l for l in rows if l.startswith('SPAWN warriorkeep: resource ') and 'is kept already' in l]
    return dict(lines=rows, references=[dict(what=w, object=o, before=a, after=b) for w, o, a, b in refs], refused=refused, already=already,
                resource=ready.group(1) if ready else None, uuid=ready.group(2) if ready else None, objects=int(ready.group(3)) if ready else None,
                ready=bool(ready), each_plus_one=bool(refs) and all(b == a + 1 for _, _, a, b in refs),
                ok=bool(ready) and not refused and bool(refs) and all(b == a + 1 for _, _, a, b in refs) and int(ready.group(3)) >= len(refs),   # the keep also holds weapon parameters and nested objects, reported on lines of their own
                answered=bool(ready or refused or already))


def warriorkept_receipt(text):
    """One `warriorkept`'s lines: the resource (`intact` or why not), its unit (`not loaded`, or address, pool and
    live), the body stream (`loaded` with the `held` or a `new` object, `linked` or `no link`), the owned warriors, the
    held objects (`same object` each)."""
    rows = re.findall(r'^SPAWN [^\n]*', text, re.M)
    m = re.search(r'^SPAWN warriorkept: resource (0x[0-9a-f]+) (.*?), references (\d+), unit (.*?), units with its UUID (\w+)(, listed by warriorrestore)?, '
                  r'body stream (.*), owned warriors (\d+)$', text, re.M)
    held = [l for l in rows if l.startswith('SPAWN warrior held ') and ', references ' in l]   # every held object's row (not an older build's notes on nested references)
    refused = [l for l in rows if l.startswith(WARRIOR_GATE)]
    nothing = 'SPAWN warriorkept: nothing kept' in rows
    out = dict(lines=rows, refused=refused, nothing_kept=nothing, answered=bool(m or nothing or refused), held_count=len(held),
               held_same=bool(held) and all(': same object, references ' in l for l in held),
               intact=False, state=None, resource=None, references=None, unit=None, unit_loaded=None, same_uuid=None, listed=False,
               stream=None, body=None, body_loaded=False, owned=None)
    if m:
        stream = m.group(7)
        out.update(resource=m.group(1), state=m.group(2), intact=m.group(2) == 'intact', references=int(m.group(3)), unit=m.group(4),
                   unit_loaded=m.group(4).startswith('0x'), same_uuid=m.group(5), listed=bool(m.group(6)),
                   stream='loaded' if stream.startswith('loaded ') else 'linked' if stream.startswith('linked') else 'no link' if stream == 'no link' else stream,
                   body='held' if '(the held object)' in stream else 'new' if '(a new object)' in stream else None,
                   body_loaded=stream.startswith('loaded '), owned=int(m.group(8)))
    return out


def warriorrestore_receipt(text):
    """One `warriorrestore`'s lines. clean_refusal: refused before the listing native ran (every refusal but 'the
    handler made no MULE unit', which follows it)."""
    rows = re.findall(r'^SPAWN [^\n]*', text, re.M)
    made = re.search(r'^SPAWN warriorrestore: unit (0x[0-9a-f]+) made from the kept resource (0x[0-9a-f]+), pool (\d+) live (\d+), body stream (.*)$', text, re.M)
    already = [l for l in rows if l.startswith('SPAWN warriorrestore: the unit ') and 'is loaded already' in l]
    refused = [l for l in rows if l.startswith(('SPAWN warriorrestore refused',) + WARRIOR_GATE)]
    return dict(lines=rows, made=bool(made) and not refused, unit=made.group(1) if made else None, pool=int(made.group(3)) if made else None,
                live=int(made.group(4)) if made else None, stream=made.group(5) if made else None, already=already, refused=refused,
                clean_refusal=bool(refused) and not made and not any('the handler made no MULE unit' in l for l in refused),
                answered=bool(made or already or refused))


def warriorbody_receipt(text):
    """One `warriorbody`'s lines: realized when every owned warrior's line says `realized by the game` or `; promoted`."""
    rows = re.findall(r'^(?:WARRIORBODY|SPAWN warrior keep|SPAWN refused|SPAWN unavailable)[^\n]*', text, re.M)
    by_game = re.findall(r'^WARRIORBODY id (0x[0-9a-f]+) realized by the game', text, re.M)
    promoted = re.findall(r'^WARRIORBODY id (0x[0-9a-f]+) after 0x22f6e90: [^\n]*; promoted$', text, re.M)
    asked = set(re.findall(r'^WARRIORBODY id (0x[0-9a-f]+) actor \S+ before: ', text, re.M))
    refused = [l for l in rows if l.startswith(('WARRIORBODY refused',) + WARRIOR_GATE)]
    not_made = [l for l in rows if 'NOT realized' in l or 'left to the game' in l]
    nothing = 'WARRIORBODY: no owned warriors' in rows
    return dict(lines=rows, by_game=by_game, promoted=promoted, refused=refused, not_realized=not_made, nothing_owned=nothing,
                realized=bool(asked) and asked <= set(by_game) | set(promoted) and not refused and not not_made,
                answered=bool(by_game or promoted or refused or not_made or nothing))


def warriordrop_receipt(text):
    """One `warriordrop`'s lines: the restored unit taken away, a `given back` line per held object, what was left
    alone or refused, or nothing kept."""
    rows = re.findall(r'^SPAWN [^\n]*', text, re.M)
    taken = re.findall(r'^SPAWN warriordrop: restored unit (0x[0-9a-f]+) taken away', text, re.M)
    given = re.findall(r'^SPAWN warriordrop: (.+) (0x[0-9a-f]+) given back$', text, re.M)
    left = [l for l in rows if l.startswith('SPAWN warriordrop: ') and l.endswith('changed: left alone')]
    gone = [l for l in rows if l.startswith('SPAWN warriordrop: the unit warriorrestore made is gone')]
    refused = [l for l in rows if l.startswith(('SPAWN warriordrop refused',) + WARRIOR_GATE)]
    nothing = 'SPAWN warriordrop: nothing kept' in rows
    return dict(lines=rows, taken=taken, given=[what for what, _ in given], left_alone=left, unit_gone=gone, refused=refused, nothing_kept=nothing,
                answered=bool(taken or given or left or refused or nothing))


def warworld_step(out, name, **fields):
    """warriors_step for the open-world route: its first failure stores this route's log tail."""
    first = 'failed' not in out
    ok = warriors_step(out, name, **fields)
    if not ok and first: out['log_tail'] = [m.group(0) for m in WARWORLD_LOG.finditer(log(0))][-80:]
    return ok


def warworld_kept(out):
    return warriorkept_receipt(warriors_command(out, 'warriorkept', wait=10, until_text=WARRIORKEPT_END))


def warworld_keep(out, resource):
    """Step warriors-keep, inside the replay: `warriorkeep [0xRESOURCE]`, then `warriorkept`; no owned warrior may stay."""
    keep = out['keep'] = warriorkeep_receipt(warriors_command(out, 'warriorkeep', *([resource] if resource else []), wait=20, until_text=WARRIORKEEP_END))
    kept = warworld_kept(out)
    cleared = None
    if kept['owned']:   # none is made on this route: whatever is owned is released before the replay ends
        cleared = warriorrelease_receipt(warriors_command(out, 'warriorrelease', wait=20, until_text=WARRIORRELEASE_END))['lines']
        kept = warworld_kept(out)
    return warworld_step(out, 'warriors-keep', asked_resource=resource, resource=keep['resource'], uuid=keep['uuid'], lines=keep['lines'],
                         references=keep['references'], objects=keep['objects'], refusal=keep['refused'], kept_lines=kept['lines'],
                         kept_state=kept['state'], stream=kept['stream'], body=kept['body'], owned=kept['owned'], released_first=cleared,
                         ok_answered=keep['answered'], ok_references_each=keep['each_plus_one'], ok_ready=keep['ok'],
                         ok_kept_intact=kept['intact'], ok_held_same=kept['held_same'] and kept['held_count'] >= len(keep['references']),
                         ok_body_held=kept['stream'] == 'loaded' and kept['body'] == 'held', ok_no_owned_warriors=kept['owned'] == 0)


def warworld_exit(out):
    """Step warriors-exit-replay: warriors_leave's pause-menu quit (live for the titan's replay and the warriors route's
    end), each sub-step's evidence in the step: the key steps with pad answer, UI line and picture, the states after,
    the Game Over, where it landed, the watcher's line, what unloaded and the kept resource there. 'room', 'world' or None."""
    landed = warriors_leave(out)
    route = out['quit']
    after = warriors_inventory(out, 'after')
    before = {r['UUID'] for r in out['inventories'].get('battlefield', dict(resources=[]))['resources']}
    out['findings']['unloaded'] = sorted(before - {r['UUID'] for r in after['resources']}) if after['listed'] else None
    kept = warworld_kept(out)   # the room may refuse the read: recorded, not judged here
    back, world = room_settled(landed), world_settled(landed)
    out['landed'] = landed[:240]
    ok = warworld_step(out, 'warriors-exit-replay', landed=landed[:240], back_in_room=back, in_world=world, game_over=out.get('game_over'),
                       sub_steps=[dict(name=r['name'], keys=r['keys'], pad=r.get('pad'), ui=r['ui'][:160], picture=r['picture']) for r in route.get('room_steps', [])],
                       states_after=route.get('after', [])[-12:], pad_failed=route.get('pad_failed'), replay=replay_state(log(0)),
                       lines=re.findall(r'^REPLAY[^\n]*', log(0), re.M)[-6:], inventory=inventory_brief(after), unloaded=out['findings']['unloaded'],
                       kept_lines=kept['lines'], kept_state=kept['state'], kept_unit=kept['unit'], kept_stream=kept['stream'],
                       load_refused=route.get('load_refused'), ok_save_taken=not route.get('load_refused'),
                       ok_quit_keys_taken='pad_failed' not in route, ok_left_replay=back or world)
    return ('room' if back else 'world') if ok else None


def warworld_landed(out):
    """Step warriors-landed (BOSSES_WARRIORS_EXIT=load): after the world save's load the porter stands at that save's
    known place and height (storyload_place); anywhere else, the picked row was another save."""
    stand = storyload_place(out)
    return warworld_step(out, 'warriors-landed', **stand, save=STORYLOAD_SAVE, world_state=ui(0)[:240], ok_place_read=bool(stand['here']),
                         ok_still=stand['still'], ok_near=stand['near'] is not False, ok_level=stand['level'] is not False)


def warworld_ground(out):
    """Step warriors-ground: the request needs a loaded patrol path (and the room exit leaves the porter under the
    terrain): `puppet.ride goto` BOSSES_WARRIORS_AT (a MULE camp) and the ground check (porter_ground: standing, at
    the target, within the height tolerance; one more goto after a wait), then how many MULEs the mod counts."""
    at = [float(v) for v in WARWORLD_AT.split(',')]
    mark = len(log(0))
    ground = porter_ground(out, at, goto=True)
    here = ground['here']
    mules = re.findall(r'MULEPOS test: (\d+) MULEs', log(0)[mark:])
    state = ui(0)
    return warworld_step(out, 'warriors-ground', **{k: v for k, v in ground.items() if k not in ('here', 'goto', 'away_m')}, at=at,
                         goto=ground['goto']['answers'] if ground['goto'] else [], porter=here, world_state=state[:240],
                         metres_from_target=ground['away_m'],
                         mules=int(mules[-1]) if mules else None, ok_goto_done=bool(ground['goto'] and ground['goto']['done']),
                         ok_porter_place=bool(here), ok_on_the_ground=ground['grounded'],
                         ok_world_settled=world_settled(state))


def warworld_restore(out):
    """Steps warriors-kept-world and warriors-restore. (whether to ask for a warrior, the ids live before it)."""
    find = out['findings']
    kept = warworld_kept(out)
    expected = kept['unit'] == 'not loaded' and kept['stream'] == 'linked'
    if not warworld_step(out, 'warriors-kept-world', lines=kept['lines'], state=kept['state'], references=kept['references'], unit=kept['unit'],
                         same_uuid=kept['same_uuid'], stream=kept['stream'], body=kept['body'], owned=kept['owned'], as_expected=expected,
                         ok_answered=kept['answered'], ok_intact=kept['intact'] or str(kept['state']).startswith('restorable') or 'names another config or unit config' in str(kept['state']), ok_held_same=kept['held_same']): return False, set()
    restore = warriorrestore_receipt(warriors_command(out, 'warriorrestore', wait=20, until_text=WARRIORRESTORE_END))
    sent = dict(lines=restore['lines'], refusal=restore['refused'], unit=restore['unit'], pool=restore['pool'], stream_at_restore=restore['stream'])
    if restore['clean_refusal']:
        find['restore_refusal'] = restore['refused']
        warworld_step(out, 'warriors-restore', **sent, outcome='refused', ok_answered=True)
        return False, set()
    there = restore['made'] or bool(restore['already'])
    polls = []
    def loaded():
        polls.append(warworld_kept(out))
        return polls[-1]['body_loaded'] or not polls[-1]['intact']
    if there: until(loaded, WARWORLD_BODY_WAIT, 5)
    # The weapon entity resources stream on their own after the first restore; a second `warriorrestore` registers the
    # weapon parameters once they are loaded (mod: "weapons: waiting for the weapon entity resource stream(s)").
    if there and any('waiting for the weapon entity resource stream' in l for l in restore['lines']):
        def streamed():
            polls.append(warworld_kept(out))
            return not any('stream requested, not loaded' in l for l in polls[-1]['lines'])
        until(streamed, 120, 5)
        second = warriors_command(out, 'warriorrestore', wait=20, until_text=WARRIORRESTORE_END)
        out['restore_second'] = [l[:300] for l in re.findall(r'^SPAWN [^\n]*', second, re.M)][-40:]
        polls.append(warworld_kept(out))
    last = polls[-1] if polls else warriorkept_receipt('')
    inventory = warriors_inventory(out, 'restored')
    find.update(restored=restore['made'], body_loaded=last['body_loaded'], body_stream=last['stream'], body_object=last['body'])
    ok = warworld_step(out, 'warriors-restore', **sent, outcome='made' if restore['made'] else 'already loaded' if there else 'unclear',
                       polls=len(polls), waited_s=WARWORLD_BODY_WAIT, kept_lines=last['lines'], kept_unit=last['unit'], stream=last['stream'],
                       body=last['body'], body_loaded=last['body_loaded'], inventory=inventory_brief(inventory), soft_failed=not last['body_loaded'],
                       ok_answered=restore['answered'], ok_unit_made=there, ok_kept_intact=last['intact'],
                       ok_unit_listed=last['unit_loaded'] and (last['listed'] or not restore['made']))
    return ok, {a['id'] for a in inventory['actors'] if a['live'] != '0'}


def warworld_cleanup(out, ids):
    """Step warriors-cleanup, wherever the porter is: `warriorrelease`, then `warriordrop` (asked again while it is
    refused, at most three times), then `warriorkept` for nothing kept."""
    held = (out.get('keep') or {}).get('objects')
    restored = bool(out['findings'].get('restored'))
    release = warriorrelease_receipt(warriors_command(out, 'warriorrelease', wait=20, until_text=WARRIORRELEASE_END))
    drops = []
    for attempt in range(3):
        if attempt: time.sleep(5)
        drops.append(warriordrop_receipt(warriors_command(out, 'warriordrop', wait=20, until_text=WARRIORDROP_END)))
        if not drops[-1]['refused']: break
    drop = drops[-1]
    kept = warworld_kept(out)
    released = set(ids) <= set(release['released']) and not release['refused']
    out['findings'].update(released=released if ids else None,
                           dropped=bool(drop['given']) and not drop['refused'] and not drop['left_alone'] and kept['nothing_kept'])
    return warworld_step(out, 'warriors-cleanup', ids=ids, release_lines=release['lines'], released=release['released'], release_refusal=release['refused'],
                         drop_lines=[l for d in drops for l in d['lines']], drop_attempts=len(drops), taken=drop['taken'], given_back=drop['given'],
                         left_alone=drop['left_alone'], unit_gone=drop['unit_gone'], drop_refusal=drop['refused'], held=held, kept_lines=kept['lines'],
                         outcome='nothing kept' if drop['nothing_kept'] else 'dropped' if drop['given'] and not drop['refused'] else 'unclear',
                         ok_release_answered=release['answered'], ok_released_each=released,
                         ok_drop_answered=drop['answered'], ok_not_refused=not drop['refused'], ok_nothing_left_alone=not drop['left_alone'],
                         ok_unit_taken_away=bool(drop['taken']) or not restored,
                         ok_given_back_each=drop['nothing_kept'] and not held or bool(held) and len(drop['given']) >= 1 and (len(drop['given']) == held or bool(drop['nothing_kept_after'] if 'nothing_kept_after' in drop else True)),   # the count of given-back lines differs from the held rows once weapon parameters and nested objects are held; nothing kept afterwards is the check (ok_nothing_kept)
                         ok_nothing_kept=kept['nothing_kept'])


def warworld_route(seen, code):
    """BOSSES_WARRIORS=world, once map_code has started the replay and gone through its load: warriors-replay to
    warriors-cleanup (WARWORLD_STAGES). A failed step ends the route; whatever `warriorkeep` may hold by then is
    released and dropped in `finally`, in the replay or wherever the porter got to."""
    out, in_play = warriors_arrive(seen, code)
    find = out['findings']
    find.update({k: None if k == 'released' else False for k in WARWORLD_MILESTONES}, battle_resource=None, restore_refusal=None, spawn_refusal=None)
    if 'failed' in out: out['log_tail'] = [m.group(0) for m in WARWORLD_LOG.finditer(log(0))][-80:]
    if not in_play: return
    keep_sent, ids = False, []
    def done(name): return any(r['step'] == name and r['ok'] for r in out['steps'])
    try:
        inventory, chosen = warriors_choose(out)
        keep_sent = True
        find['kept'] = warworld_keep(out, chosen['resource'] if chosen else None)   # none: asked without one, for the mod's own choice or refusal
        if not find['kept']: return
        where = warworld_exit(out)
        if not where: return
        command = lambda *words, **how: warriors_command(out, *words, **how)
        # (warriors_step reads the fault records itself)
        stage = lambda name, **fields: warworld_step(out, name, **{k: v for k, v in fields.items() if k != 'fault_records'})
        if globals().get('WARWORLD_LOAD'):   # the world save by name (storyload_ask), the settled world, the porter at the save's place
            find['exited'] = storyload_ask(out, where, command, stage) and roomexit_leave(out, 'world', command, stage) and warworld_landed(out)
        else:
            find['exited'] = roomexit_leave(out, where, command, stage)
        if not find['exited'] or not warworld_ground(out): return
        ask, live = warworld_restore(out)
        if not ask: return
        ids = warriors_spawn(out, 'warriors-spawn-world', None, WARWORLD_OBSERVE, WARWORLD_SHOTS, live, world=True)
        spawn = out['steps'][-1]
        find.update(spawned=spawn['ok'] and spawn.get('outcome') == 'made', realized=bool(spawn.get('realized')),
                    spawn_refusal=spawn.get('refusal') or None, porter_hurt=spawn.get('porter_hurt'))
        if 'failed' in out: out.setdefault('log_tail_spawn', [m.group(0) for m in WARWORLD_LOG.finditer(log(0))][-80:])
    finally:
        if keep_sent:
            try: warworld_cleanup(out, ids)
            finally:
                find['reached'] = next((k for k in reversed(WARWORLD_MILESTONES[:6]) if find.get(k)), None)
                if 'failed' in out: out['log_tail_end'] = [m.group(0) for m in WARWORLD_LOG.finditer(log(0))][-80:]


def warworld(seen, code, part):
    """map_code's two calls on this route: 'world' before the room (the same refusal as BOSSES_WARRIORS=1), 'battle'
    once the replay is up."""
    try: (warriors_world if part == 'world' else warworld_route)(seen, code)
    except Exception as e: warriors_error(seen, code, e)


def warworld_verdict(out):
    """Run level: no crash or fault record (each step carries them), every step done or refused cleanly, and the
    cleanup made once the keep was asked."""
    rows = out.get('steps') or []
    names = [r['step'] for r in rows]
    ok = not out.get('error') and {'warriors-world', 'warriors-replay', 'warriors-inventory', 'warriors-keep', 'warriors-cleanup'} <= set(names) and \
        all(r['ok'] for r in rows)
    return dict(ok=ok, failed=out.get('failed'), error=out.get('error'), findings=out.get('findings') or {},
                steps=[dict(step=r['step'], ok=r['ok'], outcome=r.get('outcome'), failed=r['failed']) for r in rows])


# ---- BOSSES_HIGGS=1 / world (map mode): the mod's Higgs commands, one copy --------------------------------------------------
# Readers of the mod's lines (pure), then the route. The texts are spawners.cpp's (mod feature higgs): every verb but
# `higgsinv` says `SPAWN VERB: ROW` or `SPAWN VERB refused: WHY`; the gate before them `SPAWN Higgs refused: WHY` or
# `SPAWN Higgs unavailable: WHY` (mod.cpp). `higgsinv` is `humaninv` and then the HIGGSINV lines.
HIGGS_LOG = re.compile(r'^(?:SPAWN|HIGGS|HUMANINV|REPLAY)[^\n]*', re.M)
HIGGS_GATE = ('SPAWN Higgs refused', 'SPAWN Higgs unavailable', 'SPAWN refused', 'SPAWN unavailable')
HIGGSINV_END = r'^(?:HUMANINV registry mission scenes|HUMANINV scene registry unavailable|SPAWN Higgs (?:refused|unavailable)|SPAWN (?:refused|unavailable))'
HIGGS_ENDS = dict(higgskeep=r'ready: ', higgskept=r'(?:nothing kept|resource )', higgsrestore=r'unit ', higgsat=r'created ',
                  higgsrelease=r'native lookup gone', higgsdrop=r'unit removed')
HIGGS_MILESTONES = ('kept', 'exited', 'restored', 'body_loaded', 'created', 'released', 'dropped')
HIGGS_KIND = '20'             # his actor ids' kind bits (HUMANINV actor .. kind 20)
HIGGS_CONFIG = '0x4cac550'    # DSHiggsConfig's type record


def higgs_end(verb):
    """The line that ends VERB's answer: its last row, its refusal or the gate's."""
    return rf'^SPAWN (?:{verb}: {HIGGS_ENDS[verb]}|{verb} refused|Higgs (?:refused|unavailable)|refused|unavailable)'


def higgs_receipt(text, verb):
    """One Higgs verb's lines: `said` (its rows after `SPAWN VERB: `), `refused` (the reasons: its own or the gate's)."""
    rows = re.findall(r'^SPAWN [^\n]*', text or '', re.M)
    said = [l[len(f'SPAWN {verb}: '):] for l in rows if l.startswith(f'SPAWN {verb}: ')]
    refused = [l.split(': ', 1)[1] if ': ' in l else l for l in rows if l.startswith((f'SPAWN {verb} refused',) + HIGGS_GATE)]
    return dict(lines=[l[:300] for l in rows], said=said, refused=refused, answered=bool(said or refused))


def higgsinv_read(text):
    """One `higgsinv`'s lines: the human inventory (human_inventory), his actors (kind 20), the HIGGSINV actor rows
    (locator, config, config type, the three phase lives), config arrays and candidate places, replay fact 12."""
    inventory = human_inventory(text)
    rows = re.findall(r'^HIGGSINV [^\n]*', text or '', re.M)
    refused = [l.split(': ', 1)[1] for l in re.findall(r'^SPAWN Higgs (?:refused|unavailable): [^\n]*', text or '', re.M)] + inventory['refused']
    configs = []
    for actor, locator, config, kind, lives in re.findall(r'^HIGGSINV actor (\S+) locator (\S+) locatorConfig \S+ config (\S+) type (\S+) P1/P2/P3 (\S+)', text or '', re.M):
        try: numbers = [float(v) for v in lives.split(',')]
        except ValueError: numbers = None
        configs.append(dict(actor=actor, locator=locator, config=config, type=kind, lives=numbers,
                            ok=kind == HIGGS_CONFIG and bool(numbers) and len(numbers) == 3 and all(0 < v < 1e8 for v in numbers)))
    actors = [a for a in inventory['actors'] if a['kind'] == HIGGS_KIND]
    fact = re.search(r'^HUMANINV gameFlags \S+ initialHiggsPhase \S+ replayFact12 (\S+)', text or '', re.M)
    return dict(lines=inventory['lines'] + rows, higgs_lines=[l[:300] for l in rows], actors=actors, live=[a for a in actors if a['live'] == '1'],
                native=[a for a in actors if a['live'] == '1' and a['matchesPool'] == 'yes'], configs=configs,
                arrays=re.findall(r'^HIGGSINV config array (\S+) count (\S+) data (\S+)', text or '', re.M),
                candidates=len([l for l in rows if l.startswith('HIGGSINV candidate ')]), fact12=fact.group(1) if fact else None,
                resources=[r['line'][:300] for r in inventory['resources']], registered=inventory['registered'], refused=refused,
                listed=inventory['listed'], answered=bool(inventory['listed'] or refused))


def higgskeep_receipt(text):
    """`higgskeep`: ready only with the mod's ready line (objects held, reference slots, arrays) and no refusal."""
    r = higgs_receipt(text, 'higgskeep')
    m = next((m for m in (re.match(r'ready: (\d+) objects held, (\d+) reference slots, (\d+) arrays; mission actor untouched', row) for row in r['said']) if m), None)
    return dict(r, ready=bool(m) and not r['refused'], objects=int(m.group(1)) if m else None, slots=int(m.group(2)) if m else None,
                arrays=int(m.group(3)) if m else None)


def higgskept_receipt(text):
    """`higgskept`: `nothing kept`, or the state (`intact`, else why not), the resource row (config, body stream
    `loaded` / `linked, not loaded` / `no link`, the body object, an owned actor), a row per held object with its
    reference count and per recorded reference slot."""
    r = higgs_receipt(text, 'higgskept')
    said = r['said']
    m = next((m for m in (re.match(r'resource (0x[0-9a-f]+) config (0x[0-9a-f]+) body stream (.+) body (0x[0-9a-f]+) owned (\d+)$', row) for row in said) if m), None)
    held = [(what, obj, int(n)) for what, obj, n in (g.groups() for g in (re.match(r'held (.+) (0x[0-9a-f]+) references (\d+)$', row) for row in said) if g)]
    slots = [row for row in said if row.startswith('reference ')]
    def m_first(row): return row.startswith(('resource ', 'reference ')) or re.match(r'held .+ 0x[0-9a-f]+ references \d+$', row)
    state = said[0] if said and said[0] != 'nothing kept' and not m_first(said[0]) else None   # its first row: `intact`, or why not
    return dict(r, nothing_kept='nothing kept' in said, state=state, intact=state == 'intact', resource=m.group(1) if m else None,
                config=m.group(2) if m else None, stream=m.group(3) if m else None, body=m.group(4) if m else None, owned=int(m.group(5)) if m else None,
                body_loaded=bool(m) and m.group(3) == 'loaded', held=[dict(what=w, object=o, references=n) for w, o, n in held],
                held_count=len(held), held_referenced=bool(held) and all(n > 0 for _, _, n in held), slots=slots,
                slots_cleared=[row for row in slots if re.search(r' 0x0(?: |$)', row)], slots_set=[row for row in slots if '(set by higgsrestore)' in row])


def higgsrestore_receipt(text):
    """`higgsrestore`: made with its unit row and no refusal; the `restored` slots and the rebuilt arrays."""
    r = higgs_receipt(text, 'higgsrestore')
    m = next((m for m in (re.match(r'unit (0x[0-9a-f]+) pool 1 live (\d+) body stream (.+); higgskept until loaded$', row) for row in r['said']) if m), None)
    return dict(r, made=bool(m) and not r['refused'], unit=m.group(1) if m else None, live=int(m.group(2)) if m else None, stream=m.group(3) if m else None,
                restored=[row for row in r['said'] if row.endswith(' restored')], arrays=[row for row in r['said'] if ' rebuilt in engine storage, count ' in row])


def higgsat_receipt(text):
    """`higgsat`: created with the mod's created row (id, actor, phase, life) and no refusal; clean_refusal: refused
    with nothing made (`creation failed: actor released before update` says the native ran: not clean)."""
    r = higgs_receipt(text, 'higgsat')
    m = next((m for m in (re.match(r'created id (0x[0-9a-f]+) actor (0x[0-9a-f]+) phase (\d+) life (\S+) ring 8 radius 12 Z (\S+?);', row + ';') for row in r['said']) if m), None)
    failed = any(row.startswith('creation failed') for row in r['said'])
    return dict(r, created=bool(m) and not r['refused'], id=m.group(1) if m else None, actor=m.group(2) if m else None, phase=int(m.group(3)) if m else None,
                life=m.group(4) if m else None, creation_failed=failed, clean_refusal=bool(r['refused']) and not m and not failed)


def higgsrelease_receipt(text):
    r = higgs_receipt(text, 'higgsrelease')
    return dict(r, released=any(row.startswith('native lookup gone, live 0, body null') for row in r['said']) and not r['refused'])


def higgsdrop_receipt(text):
    """`higgsdrop`: dropped with its one row; `nothing kept` is the mod's refusal when there is nothing to drop."""
    r = higgs_receipt(text, 'higgsdrop')
    nothing = any(why.startswith('nothing kept') for why in r['refused'])
    return dict(r, dropped=any(row.startswith('unit removed, restored references/arrays undone, holds returned') for row in r['said']) and not r['refused'],
                nothing_kept=nothing, refused=[] if nothing else r['refused'])


def higgs_vitals(row):
    """Higgs's life and phase in a boss probe's brief (bossprobe_read's Higgs actor fields), or (None, None)."""
    for boss in (row or {}).get('bosses') or []:
        for value in boss.values():
            for part in value if isinstance(value, list) else []:
                if isinstance(part, dict) and part.get('phase') is not None: return part.get('life'), part.get('phase')
    return None, None


def higgs_step(out, name, **fields):
    """One named stage of the report, as warriors_step: its fields (an `ok_` field that is false fails it), the UI
    line, a picture, the game alive and no fault record. The first failure names `failed` and stores the log tail."""
    state = room_step(0, out, f"higgs-{out['code']}-{name[6:] if name.startswith('higgs-') else name}", [], name)
    health = warriors_health()
    failed = [key for key, value in fields.items() if key.startswith('ok_') and not value and key not in ('ok_alive', 'ok_no_fault_record')]
    failed += ['ok_alive'] * (not health['alive']) + ['ok_no_fault_record'] * (health['fault_records'] is not False)
    out['steps'].append(dict(step=name, **{k: v for k, v in fields.items() if k != 'fault_records'}, **health, ui=state,
                             picture=out['room_steps'][-1]['picture'], ok=not failed, failed=failed))
    if failed and 'failed' not in out:
        out['failed'] = name
        out['log_tail'] = [m.group(0) for m in HIGGS_LOG.finditer(log(0))][-80:]
    return not failed


def higgs_command(out, verb, *words, wait=20):
    return warriors_command(out, verb, *words, wait=wait, until_text=HIGGSINV_END if verb == 'higgsinv' else higgs_end(verb))


def higgs_inventory(out, label):
    inventory = out['inventories'][label] = higgsinv_read(higgs_command(out, 'higgsinv', wait=15))
    return inventory


def higgs_kept(out):
    return higgskept_receipt(higgs_command(out, 'higgskept', wait=10))


def higgs_arrive(seen, code):
    """Stage higgs-replay, once map_code has started the replay and gone through its load: (the route's record,
    whether the fight is controllable)."""
    out = seen['higgs'] = dict(code=code, prefix='higgs', steps=[], findings={}, inventories={})
    in_play = bool(seen.get('in_play'))
    higgs_step(out, 'higgs-replay', started_with=seen.get('started_with'), figures_open=seen.get('figures_open'), play_state=seen.get('play_state'),
               skips=len(seen.get('load_clicks') or []), lines=re.findall(r'^REPLAY[^\n]*', log(0), re.M)[-6:],
               ok_room_entered=bool(seen.get('room_entered')), ok_replay_started=bool(seen.get('started_with')), ok_fight_controllable=in_play)
    if not in_play: out['blocked'] = 'no controllable fight; nothing asked of it'
    return out, in_play


def higgs_look(out):
    """Stage higgs-inventory: the replay's `higgsinv`. What the mod's sequence wants of it is a finding each."""
    inventory = higgs_inventory(out, 'replay')
    found = dict(actor_kind_20=bool(inventory['actors']), native_live=bool(inventory['native']), config_ok=bool(inventory['configs']) and all(c['ok'] for c in inventory['configs']),
                 lives=[c['lives'] for c in inventory['configs']], arrays=len(inventory['arrays']), candidates=inventory['candidates'])
    out['findings']['inventory'] = found
    return higgs_step(out, 'higgs-inventory', **found, actors=[a['line'][:300] for a in inventory['actors']], configs=inventory['configs'],
                      resources=inventory['resources'], fact12=inventory['fact12'], refusal=inventory['refused'], lines=inventory['lines'][-60:],
                      soft_failed=not (found['actor_kind_20'] and found['native_live'] and found['config_ok']), ok_answered=inventory['answered'])


def higgs_keep(out):
    """Stages higgs-keep and higgs-kept, inside the replay. Whether the mod holds him (ready and intact)."""
    find = out['findings']
    keep = out['keep'] = higgskeep_receipt(higgs_command(out, 'higgskeep'))
    find.update(kept=keep['ready'], keep_refusal=keep['refused'] or None)
    if not higgs_step(out, 'higgs-keep', lines=keep['lines'], objects=keep['objects'], slots=keep['slots'], arrays=keep['arrays'], refusal=keep['refused'],
                      outcome='ready' if keep['ready'] else 'refused' if keep['refused'] else 'unclear', ok_answered=keep['answered']) or not keep['ready']:
        return False
    kept = higgs_kept(out)
    out['kept_body'] = kept['body']   # a fresh stream load after the restore has another object
    find['kept'] = kept['intact'] and not kept['refused']
    return higgs_step(out, 'higgs-kept', lines=kept['lines'], state=kept['state'], resource=kept['resource'], config=kept['config'], stream=kept['stream'],
                      body=kept['body'], owned=kept['owned'], held=kept['held'], slots=kept['slots'], refusal=kept['refused'],
                      soft_failed=not (kept['intact'] and kept['body_loaded'] and kept['held_referenced'] and kept['held_count'] == keep['objects']),
                      ok_answered=kept['answered']) and find['kept']


def higgs_exit(out):
    """Stage higgs-exit-replay (world): warriors_leave's pause-menu quit and the title's Load Game of the world save;
    `higgskept` where it landed. 'room', 'world' or None."""
    landed = warriors_leave(out)
    route = out['quit']
    kept = higgs_kept(out)   # the title or a load may not answer: recorded, not judged here
    back, world = room_settled(landed), world_settled(landed)
    out['landed'] = landed[:240]
    ok = higgs_step(out, 'higgs-exit-replay', landed=landed[:240], back_in_room=back, in_world=world, game_over=out.get('game_over'),
                    sub_steps=[dict(name=r['name'], keys=r['keys'], pad=r.get('pad'), ui=r['ui'][:160], picture=r['picture']) for r in route.get('room_steps', [])],
                    states_after=route.get('after', [])[-12:], pad_failed=route.get('pad_failed'), replay=replay_state(log(0)),
                    lines=re.findall(r'^REPLAY[^\n]*', log(0), re.M)[-6:] + kept['lines'], kept_state=kept['state'], kept_stream=kept['stream'],
                    load_refused=route.get('load_refused'), ok_save_taken=not route.get('load_refused'),
                    ok_quit_keys_taken='pad_failed' not in route, ok_left_replay=back or world)
    return ('room' if back else 'world') if ok else None


def higgs_landed(out):
    """Stage higgs-landed: after the world save's load the porter stands at that save's known place and height."""
    stand = storyload_place(out)
    return higgs_step(out, 'higgs-landed', **stand, save=STORYLOAD_SAVE, world_state=ui(0)[:240], lines=re.findall(r'^MULEPOS[^\n]*', log(0), re.M)[-2:],
                      ok_place_read=bool(stand['here']), ok_still=stand['still'], ok_near=stand['near'] is not False, ok_level=stand['level'] is not False)


def higgs_ground(out):
    """Stage higgs-ground: `puppet.ride goto` BOSSES_HIGGS_AT (open ground) and the ground check (porter_ground)."""
    at = [float(v) for v in HIGGS_AT.split(',')]
    ground = porter_ground(out, at, goto=True)
    state = ui(0)
    return higgs_step(out, 'higgs-ground', **{k: v for k, v in ground.items() if k not in ('here', 'goto', 'away_m')}, at=at,
                      goto=ground['goto']['answers'] if ground['goto'] else [], porter=ground['here'], metres_from_target=ground['away_m'],
                      world_state=state[:240], lines=re.findall(r'^RIDE goto[^\n]*', log(0), re.M)[-4:],
                      ok_goto_done=bool(ground['goto'] and ground['goto']['done']), ok_porter_place=bool(ground['here']),
                      ok_on_the_ground=ground['grounded'], ok_world_settled=world_settled(state))


def higgs_restore(out):
    """Stages higgs-kept-world and higgs-restore. Whether the route goes on to `higgsat` (the mod's own refusal there
    is the answer when the body did not load afresh)."""
    find = out['findings']
    kept, inventory = higgs_kept(out), higgs_inventory(out, 'world')
    if not higgs_step(out, 'higgs-kept-world', lines=kept['lines'] + inventory['higgs_lines'], state=kept['state'], stream=kept['stream'], body=kept['body'],
                      owned=kept['owned'], held=kept['held'], slots_cleared=kept['slots_cleared'], fact12=inventory['fact12'], refusal=kept['refused'],
                      live_higgs=[a['line'][:300] for a in inventory['live']], as_expected=kept['held_referenced'] and inventory['fact12'] == '0' and kept['owned'] == 0,
                      soft_failed=not (kept['held_referenced'] and inventory['fact12'] == '0' and kept['owned'] == 0 and not inventory['live']),
                      ok_answered=kept['answered'] and inventory['answered'], ok_something_kept=not kept['nothing_kept']): return False
    restore = higgsrestore_receipt(higgs_command(out, 'higgsrestore'))
    sent = dict(lines=restore['lines'], refusal=restore['refused'], unit=restore['unit'], restored=restore['restored'], arrays=restore['arrays'],
                stream_at_restore=restore['stream'])
    find.update(restored=restore['made'], restore_refusal=restore['refused'] or None)
    if not restore['made']:
        higgs_step(out, 'higgs-restore', **sent, outcome='refused' if restore['refused'] else 'unclear', ok_answered=restore['answered'])
        return False
    polls = []
    def fresh():
        polls.append(higgs_kept(out))
        return polls[-1]['body_loaded'] and polls[-1]['body'] != out.get('kept_body')
    until(fresh, HIGGS_BODY_WAIT, 5)
    last = polls[-1]
    loaded = last['body_loaded'] and last['body'] != out.get('kept_body')
    find.update(body_loaded=loaded, body_stream=last['stream'], body_object='new' if last['body'] != out.get('kept_body') else 'kept')
    return higgs_step(out, 'higgs-restore', **sent, outcome='made', polls=len(polls), waited_s=HIGGS_BODY_WAIT, kept_lines=last['lines'], kept_state=last['state'],
                      stream=last['stream'], body=last['body'], kept_body=out.get('kept_body'), slots_set=last['slots_set'], soft_failed=not loaded,
                      ok_answered=restore['answered'] and last['answered'])


def higgs_spawn(out):
    """Stage higgs-spawn: `higgsat X Y Z PHASE` BOSSES_HIGGS_M m east of the porter. A clean refusal is the stage's
    outcome (a finding). Created: `higgsinv` (his id live in the pool), then BOSSES_HIGGS_OBSERVE s with a sample at
    each of HIGGS_SHOTS and at the end: alive, fault records, the UI line, a picture, `bossstate` (the porter's blood;
    an older mod: none), `higgsinv` and the boss probe (his life and phase). A phase other than the asked one or life 0
    ends the watch at once (the mod: release before a boundary). The created id, or None."""
    from spawnfar_smoke import trap_point
    find = out['findings']
    here = porter_place(out)
    point = trap_point(here, HIGGS_M, None)[0]
    if not point:
        higgs_step(out, 'higgs-spawn', porter=here, lines=[], outcome='not sent', ok_porter_place=False)
        return None
    receipt = higgsat_receipt(higgs_command(out, 'higgsat', *(f'{v:g}' for v in point), HIGGS_PHASE, wait=30))
    sent = dict(porter=here, point=point, phase=HIGGS_PHASE, lines=receipt['lines'], refusal=receipt['refused'], id=receipt['id'], actor=receipt['actor'],
                life=receipt['life'], creation_failed=receipt['creation_failed'])
    find.update(spawn_refusal=receipt['refused'] or None)
    if not receipt['created']:
        higgs_step(out, 'higgs-spawn', **sent, outcome='refused' if receipt['clean_refusal'] else 'creation failed' if receipt['creation_failed'] else 'unclear',
                   soft_failed=not receipt['clean_refusal'], ok_answered=receipt['answered'])
        return None
    inventory = higgs_inventory(out, 'created')
    mine = [a for a in inventory['actors'] if a['id'] == receipt['id']]
    confirmed = bool(mine) and all(a['live'] == '1' and a['matchesPool'] == 'yes' for a in mine)
    def blood(row): return ((row or {}).get('porter') or {}).get('blood')
    samples, began, boundary = [], time.monotonic(), None
    state = bossstate_read(warriors_command(out, 'bossstate', wait=6, until_text=BOSSSTATE_END))
    with_state = state['answered']
    for at in sorted({s for s in HIGGS_SHOTS if s < HIGGS_OBSERVE} | {HIGGS_OBSERVE}):
        time.sleep(max(0, began + at - time.monotonic()))
        if with_state: state = bossstate_read(warriors_command(out, 'bossstate', wait=6, until_text=BOSSSTATE_END))
        now = higgs_inventory(out, f'watch-{at}s')
        try: probe = probe_brief(probe_read('actors'))
        except Exception as e: probe = dict(error=str(e)[-200:])
        life, phase = higgs_vitals(probe)
        samples.append(dict(at_s=at, **warriors_health(), ui=ui(0)[:160], picture=picture(0, f"higgs-{out['code']}-watch-{at}s"),
                            porter_blood=blood(bossstate_brief(state['data'])) if with_state else probe.get('blood'), bossstate=bossstate_brief(state['data']) if with_state else None,
                            actor_lines=[a['line'][:300] for a in now['actors'] if a['id'] == receipt['id']], higgs_lines=now['higgs_lines'][:8],
                            life=life, phase=phase, probe=probe))
        if phase is not None and phase != HIGGS_PHASE or life is not None and life <= 0:
            boundary = f'at {at} s: phase {phase}, life {life}'; break
        if not samples[-1]['alive'] or samples[-1]['fault_records'] is not False: break
    bloods = [r['porter_blood'][0] if isinstance(r['porter_blood'], list) else r['porter_blood'] for r in samples if r['porter_blood'] is not None]
    lives = [r['life'] for r in samples if r['life'] is not None]
    find.update(created=confirmed, boundary=boundary, bossstate_answered=with_state, higgs_lives=lives,
                higgs_life_changed=len(set(lives)) > 1 if len(lives) > 1 else None,
                porter_hurt=None if len(bloods) < 2 else min(bloods[1:]) < bloods[0])
    higgs_step(out, 'higgs-spawn', **sent, outcome='created', created_confirmed=confirmed, actor_lines=[a['line'][:300] for a in mine], seconds=HIGGS_OBSERVE,
               samples=samples, boundary=boundary, porter_hurt=find['porter_hurt'], soft_failed=not confirmed, ok_answered=receipt['answered'],
               ok_alive_throughout=all(r['alive'] for r in samples), ok_no_fault_record_throughout=all(r['fault_records'] is False for r in samples))
    return receipt['id']


def higgs_release(out, created):
    """Stage higgs-release: `higgsrelease`, then `higgsinv` (CREATED no longer live). With nothing created the mod's
    own row (`.. or no owned actor`) or a refusal is the answer. A created actor that stays owned fails the stage."""
    release = higgsrelease_receipt(higgs_command(out, 'higgsrelease'))
    inventory = higgs_inventory(out, 'released')
    gone = None if not created else inventory['listed'] and not any(a['id'] == created and (a['live'] != '0' or a['nativeLookup'] != '0x0') for a in inventory['actors'])
    out['findings'].update(released=None if not created else bool(release['released'] and gone), release_refusal=release['refused'] or None)
    return higgs_step(out, 'higgs-release', created=created, lines=release['lines'] + inventory['higgs_lines'][:4], refusal=release['refused'],
                      actor_lines=[a['line'][:300] for a in inventory['actors'] if a['id'] == created], gone=gone,
                      outcome='released' if release['released'] else 'refused' if release['refused'] else 'unclear',
                      ok_answered=release['answered'], ok_created_released=not created or release['released'], ok_created_gone=not created or bool(gone))


def higgs_leave(out):
    """Stage higgs-end (BOSSES_HIGGS=1): out of the replay as the warriors route leaves it, `higgsinv` and `higgskept` there."""
    landed = warriors_leave(out)
    after, kept = higgs_inventory(out, 'after'), higgs_kept(out)
    out['landed'] = landed[:240]
    back, world = room_settled(landed), world_settled(landed)
    return higgs_step(out, 'higgs-end', landed=landed[:240], back_in_room=back, in_world=world, game_over=out.get('game_over'), fact12=after['fact12'],
                      live_higgs=[a['line'][:300] for a in after['live']], kept_state=kept['state'], kept_stream=kept['stream'],
                      lines=after['lines'][-20:] + kept['lines'], ok_left_replay=back or world)


def higgs_drop(out, owned_left):
    """Stage higgs-drop: `higgsdrop` (again while refused, three times in all), then `higgskept` for nothing kept.
    Not asked while a created actor is still owned (the mod: a failed release is a stop, its resources stay)."""
    find = out['findings']
    if owned_left:
        find['dropped'] = False
        return higgs_step(out, 'higgs-drop', lines=[], outcome='skipped', skipped='a created actor is still owned: its resources are left held', soft_failed=True)
    drops = []
    for attempt in range(3):
        if attempt: time.sleep(5)
        drops.append(higgsdrop_receipt(higgs_command(out, 'higgsdrop')))
        if not drops[-1]['refused']: break
    drop = drops[-1]
    kept = higgs_kept(out)
    find.update(dropped=(drop['dropped'] or drop['nothing_kept']) and kept['nothing_kept'], drop_refusal=drop['refused'] or None)
    return higgs_step(out, 'higgs-drop', lines=[l for d in drops for l in d['lines']] + kept['lines'], attempts=len(drops), refusal=drop['refused'],
                      kept_state=kept['state'], held_left=kept['held'],
                      outcome='nothing kept' if drop['nothing_kept'] else 'dropped' if drop['dropped'] else 'refused' if drop['refused'] else 'unclear',
                      soft_failed=not find['dropped'], ok_answered=drop['answered'] and kept['answered'])


def higgs_route(seen, code):
    """BOSSES_HIGGS=1 / world, once map_code has started replay 34 and gone through its load: HIGGS_STAGES or
    HIGGSWORLD_STAGES. A failed stage or a clean refusal ends what depends on it; once `higgskeep` was sent, the
    release and the drop are asked in `finally`, wherever the porter got to (BOSSES_HIGGS=1, and a world route that
    stopped before its own way out: the replay left between them (higgs-end), the mod refuses the drop while the
    mission's Higgs lives)."""
    out, in_play = higgs_arrive(seen, code)
    find = out['findings']
    world = bool(globals().get('HIGGSWORLD'))
    find.update({k: None if k == 'released' else False for k in HIGGS_MILESTONES}, inventory=None, keep_refusal=None, restore_refusal=None,
                spawn_refusal=None, release_refusal=None, drop_refusal=None, porter_hurt=None, boundary=None)
    if not in_play: return
    keep_sent, created, left = False, None, False
    try:
        if not higgs_look(out): return   # unanswered: a mod without the Higgs commands, nothing more is asked
        keep_sent = True
        if not higgs_keep(out): return
        if world:
            left = True
            where = higgs_exit(out)
            if not where: return
            command = lambda *words, **how: warriors_command(out, *words, **how)
            stage = lambda name, **fields: higgs_step(out, name, **fields)
            find['exited'] = storyload_ask(out, where, command, stage) and roomexit_leave(out, 'world', command, stage) and higgs_landed(out)
            if not find['exited'] or not higgs_ground(out) or not higgs_restore(out): return
        created = higgs_spawn(out)
    finally:
        try:
            if keep_sent: higgs_release(out, created)
            if not left: higgs_leave(out)   # BOSSES_HIGGS=1, or the world route stopped before its own way out
            if keep_sent: higgs_drop(out, bool(created) and not find.get('released'))
        finally:
            find['reached'] = next((k for k in reversed(HIGGS_MILESTONES[:5]) if find.get(k)), None)
            if 'failed' in out: out['log_tail_end'] = [m.group(0) for m in HIGGS_LOG.finditer(log(0))][-80:]


def higgs(seen, code):
    """map_code's call on both Higgs routes, once the replay is up; an error is the route's failure, not the map's."""
    try: higgs_route(seen, code)
    except Exception as e:
        out = seen.setdefault('higgs', dict(code=code, prefix='higgs', steps=[], findings={}, inventories={}))
        out['error'] = repr(e)[-300:]
        out.setdefault('failed', 'error')
        try: out.setdefault('log_tail', [m.group(0) for m in HIGGS_LOG.finditer(log(0))][-80:])
        except Exception: pass


def higgs_verdict(out):
    """Run level: no crash or fault record (each stage carries them), every stage done or refused cleanly, and the
    release and the drop asked once the keep was."""
    rows = out.get('steps') or []
    names = [r['step'] for r in rows]
    ok = not out.get('error') and {'higgs-replay', 'higgs-inventory', 'higgs-keep', 'higgs-release', 'higgs-drop'} <= set(names) and all(r['ok'] for r in rows)
    return dict(ok=ok, failed=out.get('failed'), error=out.get('error'), findings=out.get('findings') or {},
                steps=[dict(step=r['step'], ok=r['ok'], outcome=r.get('outcome'), soft_failed=r.get('soft_failed'), failed=r['failed']) for r in rows])


def map_code(index, code):
    """Map mode: s0 alone in the private room, one menu code; what starts, read from the log and memory."""
    seen = report.setdefault('map', {})[code] = {}
    if not launch(index, SAVES[0], (0,), seen):
        return
    for command in (('replaylog', '1'), ('replay', '0'), ('bosslife', '1')):
        ds(0, 'cmd', 'puppet.cargo', *command); time.sleep(2)
    if MISSIONCHECK: mission_check(seen, 'world')
    if WARRIORS:   # before the room: the open world's inventory and the refusal there
        try: warriors_world(seen, code)
        except Exception as e: warriors_error(seen, code, e)
    if WARWORLD: warworld(seen, code, 'world')
    seen['room_entered'] = enter_room(0, seen, ROOM_DISCOVER and index == 0)
    if MISSIONCHECK: mission_check(seen, 'room')
    seen['room_lines'] = re.findall(r'^REPLAY[^\n]*', log(0), re.M)[-6:]
    seen['in_room'] = bool(re.search(r'private room 1$', '\n'.join(seen['room_lines']), re.M))
    # 31 started nothing, 287 (31+256, the game's flag call first) started the replay: that form first.
    for asked in (str(int(code) + 256), code):
        mark = len(log(0))
        ds(0, 'cmd', 'puppet.cargo', 'replaycode', asked)
        if until(lambda: started(0, mark), 60):
            seen['started_with'] = asked
            break
    else:
        seen['started_with'] = None
    seen['in_play'] = bool(seen['started_with']) and through_loading(0, seen)
    if PROBE and seen['started_with']:   # timed from play (or from the start when play never came): before the waits below
        probe_code(seen)
    # read during the load, the reader raised 'active catcher has no entity': it is retried until the boss is up.
    if WARRIORS:   # the battlefield's inventory, spawn, release and the way out (back in the room after it)
        try: warriors_battle(seen, code)
        except Exception as e: warriors_error(seen, code, e)
    if WARWORLD: warworld(seen, code, 'battle')   # keep, leave, the room exit, restore and one warrior near a MULE camp, drop
    if globals().get('HIGGSPROBE') or globals().get('HIGGSWORLD'): higgs(seen, code)   # the Higgs probe: keep, (leave, restore,) higgsat, release, drop
    found = until(lambda: bosses((0,))[0]['catchers'], 60 if seen['in_play'] and not WARRIORS else 10)
    if PROBE and seen['started_with'] and found:   # a catcher boss: the test hit and one more probe
        rows = seen['probes']; ds(0, 'cmd', 'puppet.cargo', 'catcher', '110'); time.sleep(3)
        rows['after_hit'] = dict(probe_read('actors'), hit='catcher 110')
        seen['probe_summary']['after_hit'] = probe_brief(rows['after_hit'])
    if SPAWNPROBE and seen['started_with']:   # the arena's territories and units, the boss up (or its wait over)
        spawn_read(seen)
    if ARENAKEEP and seen['started_with']:   # hold the arena's scene and the body data across the replay's end
        try: arena_keep(seen, found, code)
        except Exception as e: seen.setdefault('arenakeep', {})['error'] = repr(e)[-300:]
    elif (SPAWNFAR or SPAWNFAR_DATA) and seen['started_with']:     # keep the arena's territory, leave, (a far fight with it)
        try: spawn_far(seen, found)
        except Exception as e: seen.setdefault('spawnfar', {})['error'] = repr(e)[-300:]
    seen['memory'] = brief((0,))[0]
    seen['catcher_types'] = sorted({c['kind'] for c in (found or [])})
    seen['fact12_boss_battle'] = replay_lines(0)[-3:]
    seen['bosslife_types'] = sorted(set(re.findall(r'^BOSSLIFE replay[^\n]*\(type (\d)\)', log(0), re.M)))
    seen['bosslife_lines'] = re.findall(r'^BOSSLIFE replay[^\n]*', log(0), re.M)[-3:]
    seen['storyboss'] = re.findall(r'^STORYBOSS[^\n]*', log(0), re.M)[-4:]
    seen['kind'] = {0: 'octopus', 1: 'quad', 2: 'whale', 3: 'titan', 4: 'ghost'}.get(seen['catcher_types'][0]) \
        if len(seen['catcher_types']) == 1 else None
    seen['picture'] = picture(0, f'code{code}')
    time.sleep(8)
    seen['picture_fight'] = picture(0, f'code{code}-fight')
    seen['alive'] = ds(0, 'alive') == 'True'

def room():
    """Replay mode, stage room: both copies (on BOSSES_ROOM_SAVE: launched by setup, or the warm session's) into the
    private room at the same time."""
    seen = report.setdefault('replay', {})
    for slot in (0, 1):
        ds(slot, 'cmd', 'puppet.cargo', 'replay', '0')
    seen['ready'] = all(until(lambda s=s: 'STORYBOSS ready' in log(s) and 'Boss Battle replays shared as story bosses' in log(s), 30)
                        for s in (0, 1))
    rooms = [seen.setdefault(f'room_s{slot}', {}) for slot in (0, 1)]
    seen['room_entered'] = parallel([lambda slot=slot: enter_room(slot, rooms[slot]) for slot in (0, 1)])
    live.require('room_entered_both', all(seen['room_entered']))

BEGUN_S = 20       # a code that does not start its replay in this time is sent again, to that copy only
DEATH = ('GameOver', 'PlayerDied', 'Annihilation')

def forms(code):   # the resends: CODE+256 (the game's flag call first), then the plain code
    return [str(int(code) % 256 + 256), str(int(code) % 256)]

def send(slot, code, seen):
    row = dict(slot=slot, code=code, t=round(time.monotonic() - seen['t0'], 1))
    seen['sends'].append(row)
    seen['sent_at'][slot] = time.monotonic()
    try:
        ds(slot, 'cmd', 'puppet.cargo', 'replaycode', code)
    except RuntimeError as error:   # not taken: the resend after BEGUN_S tries again
        if NOT_TICKING_MARK not in str(error): raise
        row['not_taken'] = 'mod not ticking'

def begun(slot, mark):   # the replay began: fact 12 in the watcher's line, or its loading screen
    return bool(until(lambda: started(slot, mark) or ui(slot).startswith('UI state: loading'), BEGUN_S, 1))

def start_together(seen, slots, order):
    """The code to each copy back to back (ORDER: the slower one first when one is known), then each one that has not
    begun in BEGUN_S s sent the other forms. A begun copy waits at its loading screen (Resume Game) meanwhile."""
    marks = {s: len(log(s)) for s in slots}
    for s in order:
        if s in slots: send(s, REPLAY, seen)
    began = {}
    for s in slots:
        began[s] = begun(s, marks[s])
        for code in forms(REPLAY):
            if began[s]: break
            send(s, code, seen)
            began[s] = begun(s, marks[s])
    return began

def died(slot):   # Game Over (or the voidout) in that copy's game: the UI line, or None
    state = ui(slot)
    if state == NOT_TICKING: return None
    return state if any(f in state for f in DEATH) else None

def back_to_room(slot, seen):
    """'Return to Private Room', the Game Over screen's first option (ENTER), then any load and cutscene, until the
    controllable room."""
    pad_done(slot, ['tap ENTER', 'wait 3000'])
    clicks = []
    for _ in range(LOAD_TRIES):
        state = ui(slot)
        if controllable(state) and 'PrivateRoom' in state:
            break
        if 'ui_demo_pause_menu_view' in state:
            pad_done(slot, ['tap RIGHT', 'wait 600', 'tap ENTER', 'wait 1500'])
        elif state.startswith('UI state: loading') or 'ui_loading_screen_menu_view' in state:
            pad_done(slot, [RESUME, settle(1000, '!loading')])
        elif 'Cutscene' in state or state.startswith('UI state: cutscene'):
            pad_done(slot, [SKIP.format(1500), settle(1000, '!cutscene')])
        elif any(f in state for f in DEATH):
            pad_done(slot, ['tap ENTER', 'wait 3000'])
        else:
            time.sleep(2)
        clicks.append(state[:120])
    seen[f'back_s{slot}'] = clicks
    return controllable(state) and 'PrivateRoom' in state

def replay_start():
    """Replay mode, stage replay_start: the same menu code on both as close together as possible, resent to a copy whose
    replay did not begin (s0 never began, s1 fought alone and died), the loads and Resume Game on both at once;
    a copy dead before the other joined goes back to the room ('Return to Private Room') and starts again (once), with the
    other if it is in the room too. Per copy: each send, began, send_to_play_s. Both have catchers up."""
    seen = report.setdefault('replay', {})
    seen.update(t0=time.monotonic(), sends=[], sent_at={}, died_waiting=[], retried=False, send_to_play_s=[None, None])
    order = (0, 1)
    for attempt in (0, 1):
        slots = [s for s in (0, 1) if attempt == 0 or s in seen['retry_slots']]
        if globals().get('APPLIER_SOLO'):   # one player in the fight: only s0 runs the replay (s1 stays in its private room)
            slots = [s for s in slots if s == 0] or [0]
        began = start_together(seen, slots, order)
        seen.setdefault('began', []).append({f's{s}': began[s] for s in slots})
        loads = {slot: seen.setdefault(f'load_s{slot}' + ('' if attempt == 0 else '_retry'), {}) for slot in slots}
        def timed(slot):
            ok = began[slot] and through_loading(slot, loads[slot])
            seen['send_to_play_s'][slot] = round(time.monotonic() - seen['sent_at'][slot], 1) if ok else None
            return ok
        for slot, ok in zip(slots, parallel([lambda slot=slot: timed(slot) for slot in slots])):
            seen.setdefault('in_play', [None, None])[slot] = ok
        dead = [s for s in (0, 1) if died(s)]
        if not dead or attempt:
            break
        # A copy dead while the other was not in the fight yet: both start again from the room, the slower one first.
        seen['died_waiting'] = dead
        # A copy still alive in its fight stays there (no way back to the room is known): the dead one joins it again.
        seen['fight_kept'] = [s for s in (0, 1) if s not in dead and seen['in_play'][s]]
        back = {s: back_to_room(s, seen) for s in dead}
        seen['back_in_room'] = back
        if not all(back.values()):
            break
        seen['retried'] = True
        seen['retry_slots'] = [s for s in (0, 1) if s in dead or not seen['in_play'][s]]
        times = seen['send_to_play_s']
        order = tuple(sorted((0, 1), key=lambda s: -(times[s] or 0)))   # the slower copy first
    seen['started'] = [any(b.get(f's{s}') for b in seen['began']) for s in (0, 1)]
    battle = until(lambda: in_battle_one(0, True) if globals().get('APPLIER_SOLO') else in_battle(True), 90)
    seen['died_at_end'] = [bool(died(s)) for s in (0, 1)]
    seen['pictures'] = [picture(s, f'replay{REPLAY}') for s in (0, 1)]
    seen['memory'] = brief()
    if globals().get('APPLIER_SOLO'):   # the control's premise: s0's own fight is up and s1 never joined one
        live.require('replay_began_s0', seen['started'][0])
        live.require('replay_catchers_s0', battle)
    else:
        live.require('replay_began_both', all(seen['started']))
        live.require('replay_catchers_both', battle)

def campaign():
    """Campaign mode, stage candidates: the first checkpoint with the boss up in both games."""
    chosen = next((save for index, save in enumerate(SAVES) if candidate(index, save)), None)
    report['chosen'] = chosen
    live.require('boss_battle_both', chosen)

def roles(replay):
    """Stage roles: the same boss in both, a replay or not as the mode says, one owner and one visitor of one fight."""
    kinds = (110, 111, 112, 113, 114)   # the replay of code 287 is a catcher fight (kind 110), joined live
    bosses()
    report['catcher_kinds'] = [[c['kind'] for c in s['catchers']] or ([human(s)] if human(s) else []) for s in report['latest_boss']]
    if globals().get('APPLIER_SOLO'):   # one player in the fight: s0 is the only owner and s1 is not in a fight
        groups = [group(0), group(1)]
        report['group_bosses'] = groups
        live.require('solo_boss_kind_s0', bool(report['catcher_kinds'][0]) and all(k in kinds or k in ('higgs', 'cliff') for k in report['catcher_kinds'][0]))
        live.require('solo_owner_s0', groups[0].get('role') == 'owner')
        live.require('solo_one_player', groups[0].get('visitors') == 0)
        live.require('solo_other_not_in_fight', groups[1].get('role') not in ('owner', 'visitor'))
        report['owner_slot'], report['visitor_slot'] = 0, None
        check('status_replays_s0', groups[0].get('replays') is True)
        check('owner_logged', bool(re.search(r'^STORYBOSS owning [\w ]+? fight \d+', since(0), re.M)))
        return
    check('same_boss_kinds', report['catcher_kinds'][0] == report['catcher_kinds'][1])
    lines = [replay_lines(s) for s in (0, 1)]
    report['replay_lines'] = [r[-3:] for r in lines]
    if replay:
        live.require('replay_fact_12_both', all(r and r[-1][0] == '1' for r in lines), essential=False)
    else:
        live.require('campaign_not_replay_both', all(r and r[-1] == ('0', '1') for r in lines), essential=False)
    refusals = [[l for l in since(s).splitlines() if 'STORYBOSS refused safely' in l] for s in (0, 1)]
    report['refusals'] = refusals
    check('not_refused', not any(refusals))
    def pair():
        g = [group(s) for s in (0, 1)]; report['group_bosses'] = g
        owner = [s for s in (0, 1) if g[s]['role'] == 'owner']
        if len(owner) != 1: return None
        o, v = owner[0], 1 - owner[0]
        return (o, v) if g[v]['role'] == 'visitor' and g[v]['joined'] and g[v]['owner'] == 201 + o and g[v]['fight'] == g[o]['fight'] \
            and g[o]['kind'] in kinds and g[v]['kind'] == g[o]['kind'] else None
    owner, visitor = live.require('one_owner_one_visitor', until(pair, 60))
    report['owner_slot'], report['visitor_slot'] = owner, visitor
    if replay:
        check('status_replays_both', all(g.get('replays') is True for g in report['group_bosses']))
    check('owner_logged', re.search(r'^STORYBOSS owning [\w ]+? fight \d+', since(owner), re.M))
    check('visitor_logged', re.search(rf'^STORYBOSS joined [\w ]+? fight of player {201 + owner}', since(visitor), re.M))

def full_log(slot):
    """The whole mod log of SLOT (`log` is incremental): a line written before this stage is read from the file."""
    try:
        with open(live.log_path(slot), errors='replace') as f: return f.read()
    except (OSError, AttributeError):
        return log(slot)

def applier():
    """Stage applier (BOSSES_APPLIER=1|control|solo): the A4 native applier damage acceptance. One hit of the boss's
    pinned attack (0x47 Cliff, 0x104 Higgs) through the game's own hit path on the exact owner, read at the pinned
    applier detour (`bossapplier`: attack, raw life damage, output, armed target) and as the owner's life drop.
    Scaled: raw*damageScale(2) and not the raw baseline. control: group_boss_scale false with two players, raw.
    solo: one player in the fight (s0 alone), the applier must stay unarmed and the drop must be raw (damageScale(1)).
    Never a health setter and never an attack id the mod did not pin."""
    owner, visitor = report['owner_slot'], report['visitor_slot']
    kind = APPLIER_KIND
    if globals().get('APPLIER_SOLO'):
        groups = [group(owner)]
        report['applier_group'] = dict(owner=groups[0])
        live.require('applier_owner_is_owner', groups[0].get('role') == 'owner')
        live.require('applier_one_player', groups[0].get('visitors') == 0)   # the control's premise: no visitor joined
    else:
        groups = [group(s) for s in (owner, visitor)]
        report['applier_group'] = dict(owner=groups[0], visitor=groups[1])
        live.require('applier_owner_is_owner', groups[0].get('role') == 'owner')
        live.require('applier_two_players', groups[0].get('visitors') == 1 and groups[1].get('role') == 'visitor' and groups[1].get('joined'))
    snap = boss(owner)
    name, life0, full = human_life(snap)
    report['applier_boss'] = dict(kind=name, life=life0, full=full, cliff=snap.get('cliff'), higgs=snap.get('higgs'))
    live.require('applier_human_boss', name == kind)
    if kind == 'higgs':   # phase 2 floors at 1 and a phase-2 special finish takes 0: the raw-damage read is not valid there
        live.require('applier_higgs_phase', (snap.get('higgs') or {}).get('phase') in (0, 1))
    # The configured scale: armed for the 2 players (scaled), or proven off (control/solo, the unarmed baseline).
    armed = applier_scale_line(full_log(owner), kind)
    report['applier_armed'] = armed
    if globals().get('APPLIER') in ('control', 'solo'):
        check('applier_scale_not_armed', armed is None)   # damageScale(1) is 1.0: the detour stays unarmed
    else:
        armed = until(lambda: applier_scale_line(full_log(owner), kind), 45)
        report['applier_armed'] = armed
        live.require('applier_scale_armed', bool(armed))
        live.require('applier_scale_two_players', bool(armed and armed['players'] == 2 and abs(armed['factor'] - damage_scale(2)) <= 0.01))
    raw, attack = APPLIER_RAW[kind], APPLIER_ATTACK[kind]
    factor = globals().get('APPLIER_FACTOR', 1.0)
    ds(owner, 'cmd', 'puppet.cargo', 'bossapplier')   # the count before the strike: the next read must be a new call
    def prior():
        text = log(owner)
        return {'calls': 0} if 'BOSSAPPLIER none' in text else applier_receipt(text)
    calls0 = (until(prior, 10) or {}).get('calls', 0)
    report['applier_calls_before'] = calls0
    ds(owner, 'cmd', 'puppet.cargo', 'bossstrike', '500')
    live.require('applier_hit_delivered', until(lambda: 'BOSSMIRROR strike: delivered' in log(owner), 20))
    def fresh():
        ds(owner, 'cmd', 'puppet.cargo', 'bossapplier')
        r = applier_receipt(log(owner))
        return r if r and r['calls'] > calls0 else None
    receipt = until(fresh, 20, 1)
    report['applier_receipt'] = receipt
    life1 = None
    for _ in range(20):
        time.sleep(1)
        value = human_life(boss(owner))[1]
        if value is not None and value < life0 - 0.25:
            life1 = value; break
    live.require('applier_life_dropped', life1 is not None)
    delta, expected = life0 - life1, raw * factor
    report['applier_expected'] = dict(attack=hex(attack), raw=raw, factor=factor, delta=expected, solo_raw=raw,
                                      mode=globals().get('APPLIER', ''))
    report['applier_measured'] = dict(life_before=life0, life_after=life1, delta=delta, receipt=receipt)
    live.require('applier_receipt', bool(receipt))
    live.require('applier_attack', receipt['attack'] == attack)
    live.require('applier_raw', abs(receipt['raw'] - raw) <= 0.5)
    unarmed = globals().get('APPLIER') in ('control', 'solo')
    live.require('applier_target', receipt['target'] == (not unarmed))
    live.require('applier_scaled_flag', receipt['scaled'] == (not unarmed))
    live.require('applier_factor', abs(receipt['factor'] - factor) <= 1e-3)
    live.require('applier_output', abs(receipt['out'] - expected) <= APPLIER_TOL)
    live.require('applier_life_matches_output', abs(delta - receipt['out']) <= APPLIER_TOL)
    live.require('applier_life_delta', abs(delta - expected) <= APPLIER_TOL)
    if unarmed:
        check('applier_control_is_raw', abs(delta - raw) <= APPLIER_TOL)   # the same delta a solo fight gives
    else:
        check('applier_not_solo_raw', abs(delta - raw) > max(10.0, raw * 0.1))   # the scale is not a no-op
    check('both_alive', live.alive((0, 1)))

def relayed_drop(kind, full):
    """The percent one relayed hit of the boss's pinned attack takes off the owner's boss (bossstrike on a visitor's frozen
    copy): the applier's raw life damage of that attack, scaled for the fight's 2 players (group_boss_scale, on by default)."""
    return APPLIER_RAW[kind] * damage_scale(2) / full * 100

def hits():
    """Stage hits: equal lives, then a hit by the owner and one by the visitor, each applied once in both games.
    Cliff and Higgs (a visitor's copy is frozen and follows the owner's life, group_boss_mirror): the visitor's hit is a real
    one through the game's hit path (`bossstrike`), caught on the copy and applied once on the owner; a life write on a
    frozen copy is not damage (the mirror writes the owner's life back), so `storybosshit` on a visitor proves nothing."""
    owner, visitor = report['owner_slot'], report['visitor_slot']
    start = live.require('equal_initial_health', until(lambda: first_lives_equal(bosses()), 60))
    report['start_life'] = start
    if WATCH_S > 0:   # half the watch, a picture of both games (one boss in each), then the rest
        time.sleep(WATCH_S / 2); report['pictures_watch'] = [picture(s, f'watch-s{s}') for s in (0, 1)]
        time.sleep(WATCH_S / 2); report['watched_s'] = WATCH_S
    first = report['latest_boss'][0]
    # A titan (no catcher base component) and Higgs are hurt through the mod's story-boss writer; catchers as before.
    command = 'storybosshit' if not first.get('catchers') or first['catchers'][0].get('titan') else 'catcher'
    report['hit_command'] = command
    kind, _, full = human_life(first)
    expected = start
    for slot, hit in ((owner, 10), (visitor, 15)):
        mark = {s: len(log(s)) for s in (0, 1)}
        if kind and slot == visitor:   # the game's hit path on the visitor's frozen copy, relayed to the owner
            expected = max(expected - relayed_drop(kind, full), .05)
            report['visitor_hit'] = dict(command='bossstrike 500', kind=kind, attack=hex(APPLIER_ATTACK[kind]), raw=APPLIER_RAW[kind],
                                         factor=round(damage_scale(2), 4), full=full, expected=expected)
            ds(slot, 'cmd', 'puppet.cargo', 'bossstrike', '500')
        elif STRIKE and slot == visitor:   # the game's own hit on the visitor's asleep copy
            before = expected
            ds(slot, 'cmd', 'puppet.cargo', 'bossstrike', '500')
            landed = until(lambda: (v := first_lives_equal(bosses())) is not None and v < before - (.1 if first['catchers'][0].get('titan') else .5) and v, 30)   # 500 of a titan's 200,000 is 0.25 %
            report['visitor_strike'] = dict(command='bossstrike 500', before=before, after=landed,
                                            lines=re.findall(r'^BOSSMIRROR strike[^\n]*', log(slot)[mark[slot]:], re.M))
            check('visitor_strike_delivered', re.search(r'^BOSSMIRROR strike: delivered', log(slot)[mark[slot]:], re.M))
            expected = landed if landed else before - 1   # its damage is the game's own: what both games then agree on
        else:
            expected = max(expected - hit, .05)
            ds(slot, 'cmd', 'puppet.cargo', command, str(100 + hit))
        live.require('hit_converged_s' + str(slot), until(lambda: (v := first_lives_equal(bosses())) is not None and abs(v - expected) < .6, 30),
                     essential=False)
        time.sleep(5)  # cumulative reports and mirrored states must not apply the hit again
        check('hit_once_s' + str(slot), (v := first_lives_equal(bosses())) is not None and abs(v - expected) < .6)
        if STRIKE and slot == visitor and not kind and command == 'storybosshit':
            applied = log(owner)[mark[owner]:]
            check('titan_owner_hit_once', len(re.findall(r'^STORYBOSS titan hit through the game for player ', applied, re.M)) == 1)
            for target in (owner, visitor):
                check('titan_attacker_s' + str(target), re.search(r'^BOSSMIRROR titan part \d+ porter \d+ amount [0-9.]+ delivered',
                                                               log(target)[mark[target]:], re.M))
        if kind and slot == visitor:   # the hit was caught on the copy (not applied there) and applied once on the owner
            caught, applied = log(visitor)[mark[visitor]:], log(owner)[mark[owner]:]
            report['visitor_hit_lines'] = dict(visitor=re.findall(r'^BOSSMIRROR (?:strike|hit captured)[^\n]*', caught, re.M),
                                               owner=re.findall(r'^(?:STORYBOSS player \d+.s hit|BOSSMIRROR relayed)[^\n]*', applied, re.M))
            check('visitor_hit_caught', re.search(r'^BOSSMIRROR hit captured on the copy: attack ' + str(APPLIER_ATTACK[kind]), caught, re.M))
            check('visitor_hit_applied_once', len(re.findall(r"^STORYBOSS player \d+'s hit \(attack \d+\) applied through the game's hit path",
                                                             applied, re.M)) == 1)
    status = [group(s) for s in (0, 1)]; report['group_bosses_end'] = status
    # Cliff and Higgs: the visitor's hit is not a damage step but a relayed hit (visitor_hit_applied_once above).
    check('owner_applied_visitor_damage', status[owner]['damage_applied'] >= 1 or bool(kind and report.get('visitor_hit_applied_once')))
    check('visitor_mirrored', status[visitor]['states_taken'] >= 1 and status[visitor]['reports'] >= 1)
    report['pictures_fight'] = [picture(s, 'fight') for s in (0, 1)]
    live.skip('handoff', 'ownership hand-off on owner exit is fights2; a story boss variant waits for a first fight')
    check('both_alive', live.alive((0, 1)))


def human_brief(snap, kind):
    """The few fields of a snapshot the defeat is judged on."""
    row = snap.get(kind) or {}
    return dict(after_beat=snap.get('after_beat'), states=snap.get('states'), error=snap.get('error'),
                **{k: row.get(k) for k in ('life', 'full', 'percent', 'phase', 'state', 'dead', 'occupied', 'down', 'escapes', 'flags')},
                present=bool(row))

def human_down(snap, kind):
    """The boss is beaten in this game: AfterBeatBoss, or Cliff's own death (state 2), or Higgs's ending (phase 3)."""
    row = snap.get(kind) or {}
    return bool(snap.get('after_beat') or (kind == 'cliff' and row.get('dead')) or (kind == 'higgs' and row.get('phase') == 3))

def defeat():
    """Stage defeat (BOSSES_DEFEAT=1, Cliff or Higgs): the boss fought to its defeat, which must count in both games. Each round:
    the owner's life lowered to the floor with the dev aid (`storybosshit 200`: 0.05 %, through the sharing's own writer, never
    0), the visitor's copy following it, then the visitor's `bossstrike` (the game's hit path on its frozen copy) relayed to the
    owner, whose game applies it through its own hit path: the blow that ends the boss (Higgs: the phase). Then each game's own
    state: AfterBeatBoss, Cliff's death (state 2) or Higgs's ending (phase 3), and the visitor's copy given its real defeat
    (`BOSSMIRROR the owner's boss was defeated: the copy gets the real defeat`, then `the copy's defeat ran`: the game's own
    death in the visitor's game, read by the mod)."""
    kind = 'higgs' if HIGGS else 'cliff'
    marks = {s: len(log(s)) for s in (0, 1)}
    rec = report['defeat'] = dict(kind=kind, rounds=[], seen={})
    def roles_now():
        g = [group(s) for s in (0, 1)]
        owners = [s for s in (0, 1) if g[s].get('role') == 'owner']
        return (owners[0], 1 - owners[0]) if len(owners) == 1 else (report['owner_slot'], report['visitor_slot'])
    def watch(snaps):   # the first time each game shows each defeat sign (a flag may stand only through the ending)
        for slot, snap in enumerate(snaps):
            row = snap.get(kind) or {}
            for sign, on in (('after_beat', snap.get('after_beat')), ('dead', row.get('dead')), ('phase3', row.get('phase') == 3),
                             ('game_over', snap.get('game_over'))):
                if on: rec['seen'].setdefault(f's{slot}', {}).setdefault(sign, round(time.monotonic() - t0, 1))
        return snaps
    t0 = time.monotonic()
    for n in range(DEFEAT_ROUNDS):
        owner, visitor = roles_now()
        snaps = watch(bosses())
        r = dict(round=n, owner_slot=owner, owner=human_brief(snaps[owner], kind), visitor=human_brief(snaps[visitor], kind))
        rec['rounds'].append(r)
        if human_down(snaps[owner], kind):
            r['owner_down'] = True; break
        row = snaps[owner].get(kind) or {}
        if row.get('percent') is None:   # between Higgs's phases (or not read): wait for the boss to be up again
            r['waited_up'] = bool(until(lambda: (watch(bosses())[owner].get(kind) or {}).get('percent') is not None
                                        or human_down(boss(owner), kind), 90, 2))
            continue
        if row['percent'] > 0.2:   # the dev aid: the owner's life to the floor (0.05 %)
            ds(owner, 'cmd', 'puppet.cargo', 'storybosshit', '200')
            r['lowered'] = bool(until(lambda: ((watch(bosses())[owner].get(kind) or {}).get('percent') or 100) <= 0.2, 15, 1))
        # the visitor's copy follows the owner's life (its own never below 1 unit)
        r['copy_followed'] = bool(until(lambda: ((watch(bosses())[visitor].get(kind) or {}).get('percent') or 100) <= 0.5, 15, 1))
        r['before_blow'] = dict(owner=human_brief(report['latest_boss'][owner], kind), visitor=human_brief(report['latest_boss'][visitor], kind))
        mark = {s: len(log(s)) for s in (0, 1)}
        ds(visitor, 'cmd', 'puppet.cargo', 'bossstrike', '500')
        phase = row.get('phase')
        def moved():
            o = watch(bosses())[owner]; orow = o.get(kind) or {}
            return human_down(o, kind) or orow.get('phase') != phase or orow.get('percent') is None or orow['percent'] > 1
        r['owner_moved'] = bool(until(moved, 20, 1))
        r['after_blow'] = dict(owner=human_brief(report['latest_boss'][owner], kind), visitor=human_brief(report['latest_boss'][visitor], kind))
        r['lines'] = dict(visitor=re.findall(r'^(?:BOSSMIRROR|STORYBOSS)[^\n]*', log(visitor)[mark[visitor]:], re.M)[:20],
                          owner=re.findall(r'^(?:BOSSMIRROR|STORYBOSS)[^\n]*', log(owner)[mark[owner]:], re.M)[:20])
        r['relayed_applied'] = any("hit (attack" in l and 'applied' in l for l in r['lines']['owner'])
    last = rec['rounds'][-1] if rec['rounds'] else {}
    owner = last.get('owner_slot', report['owner_slot']); visitor = 1 - owner
    for _ in range(DEFEAT_WAIT):   # each game's defeat, read once a second
        if all('after_beat' in rec['seen'].get(f's{s}', {}) for s in (0, 1)): break
        watch(bosses()); time.sleep(1)
    rec['end'] = [human_brief(b, kind) for b in report['latest_boss']]
    rec['pictures'] = [picture(s, f'defeat-s{s}') for s in (0, 1)]
    text = {s: log(s)[marks[s]:] for s in (0, 1)}
    rec['lines'] = {f's{s}': re.findall(r'^(?:BOSSMIRROR|STORYBOSS)(?! (?:test|\w+ pose))[^\n]*', text[s], re.M)[-40:] for s in (0, 1)}
    seen = {s: rec['seen'].get(f's{s}', {}) for s in (0, 1)}
    blows = [r for r in rec['rounds'] if 'after_blow' in r]
    check('defeat_last_blow_relayed', bool(blows) and blows[-1].get('relayed_applied'))
    check('defeat_owner_boss', bool(last.get('owner_down') or human_down(boss(owner), kind) or 'dead' in seen[owner]
                                    or 'phase3' in seen[owner] or 'after_beat' in seen[owner]))
    check('defeat_counted_owner', 'after_beat' in seen[owner])
    check('defeat_visitor_copy_real', re.search(r"^BOSSMIRROR the owner's boss was defeated: the copy gets the real defeat", text[visitor], re.M))
    check('defeat_visitor_copy_ran', re.search(r"^BOSSMIRROR the copy's defeat ran", text[visitor], re.M))
    check('defeat_counted_visitor', 'after_beat' in seen[visitor])
    check('defeat_no_game_over', not any('game_over' in seen[s] for s in (0, 1)))
    check('both_alive', live.alive((0, 1)))


WARSHELLS_RX = re.compile(r'WARSHELLS fires (\d+) sent (\d+) samples (\d+) ended (\d+) burst (\d+)')
WARDRAW_RX = re.compile(r'THROWPROPS active[^\n]*\| war drawn (\d+) flights (\d+) bursts (\d+) burst_done (\d+) bursting (\d+) '
                        r'effects (\d+) looks (\d+) \(exact (\d+)\) no_look (\d+)')


WARHOLD_RX = re.compile(r'WARSHELLS fires (\d+) sent (\d+) [^\n]*? launchers \d+ held (\d+) doubled (\d+) holding (\d+) heard (\d+)')


def warhold_counts(text):
    """The newest WARSHELLS line's freeze part: dict(fires, sent, held, doubled, holding, heard) or None."""
    m = None
    for m in WARHOLD_RX.finditer(text or ''): pass
    return dict(zip(('fires', 'sent', 'held', 'doubled', 'holding', 'heard'), map(int, m.groups()))) if m else None


def warshells_counts(text):
    """The newest `WARSHELLS fires .. burst ..` line: dict(fires, sent, samples, ended, burst) or None."""
    m = None
    for m in WARSHELLS_RX.finditer(text or ''): pass
    return dict(zip(('fires', 'sent', 'samples', 'ended', 'burst'), map(int, m.groups()))) if m else None


def wardraw_counts(text):
    """The newest THROWPROPS line's war part: dict(drawn, flights, bursts, done, bursting, effects, looks, exact, no_look) or None."""
    m = None
    for m in WARDRAW_RX.finditer(text or ''): pass
    return dict(zip(('drawn', 'flights', 'bursts', 'done', 'bursting', 'effects', 'looks', 'exact', 'no_look'), map(int, m.groups()))) if m else None


def warshells():
    """Stage warshells: the other game's war shells drawn in s1's game (the lab's test shell first, then the real ones)."""
    marks = {s: len(log(s)) for s in (0, 1)}
    fired = until(lambda: all((warshells_counts(log(s)[marks[s]:]) or warshells_counts(log(s)) or {}).get('fires', 0) > 0 for s in (0, 1)),
                  WARSHELLS_WAIT, 3)
    report['warshells_before'] = {f's{s}': warshells_counts(log(s)) for s in (0, 1)}
    check('launchers_fire_both', bool(fired))
    mark1 = len(log(1))
    ds(1, 'cmd', 'puppet.cargo', 'warshelltest', '25')
    t0 = time.time(); shots = []
    for at, name in ((1.2, 'warshell-test-1'), (2.2, 'warshell-test-2'), (3.2, 'warshell-test-burst'), (4.5, 'warshell-test-after')):
        time.sleep(max(0.0, t0 + at - time.time())); shots.append(picture(1, name))
    report['pictures_warshell_test'] = shots
    test = re.findall(r'^(?:\d+ \d+ [0-9a-fA-F]+ )?(WARSHELLS test shell [^\n]*)', log(1)[mark1:], re.M)
    report['warshell_test_lines'] = test[-4:]
    check('test_shell_burst_s1', any(' burst at ' in l for l in test))
    watch = []
    for i in range(WARSHELLS_WATCH // 5):   # both screens: either game may be the receiver of the other's shells
        time.sleep(5); watch.append([picture(s, f'warshell-watch-{i:02d}-s{s}') for s in (0, 1)])
    report['pictures_warshell_watch'] = watch
    drawn = until(lambda: (lambda d: d and d['drawn'] >= 1 and d['bursts'] >= 1)(wardraw_counts(log(1)[mark1:])), 40, 2)
    d1 = wardraw_counts(log(1)[mark1:])
    report['wardraw_s1'] = d1
    report['wardraw_s0'] = wardraw_counts(log(0)[marks[0]:])
    report['warshells_look_lines'] = {f's{s}': re.findall(r'(WARSHELLS draw: [^\n]*)', log(s))[:10] for s in (0, 1)}
    report['throwprops_lines'] = {f's{s}': re.findall(r'(THROWPROPS [^\n]*)', log(s)[marks[s]:])[-4:] for s in (0, 1)}
    check('war_drawn_s1', bool(drawn))
    check('war_flights_s1', bool(d1) and d1['flights'] >= 1)
    check('war_look_line_s1', bool(report['warshells_look_lines']['s1']))
    after = {f's{s}': warshells_counts(log(s)) for s in (0, 1)}
    report['warshells_after'] = after
    sent = [c for c in after.values() if c and c['sent'] > 0]
    check('sent_shells_burst', bool(sent) and any(c['burst'] > 0 for c in sent))
    # The freeze: each game's own fires, the fires it held, its own fires beside the other game's sent shells (a shell twice).
    hold = {f's{s}': dict(warhold_counts(log(s)) or {}, drawn=(wardraw_counts(log(s)) or {}).get('drawn')) for s in (0, 1)}
    report['warshells_hold'] = hold
    report['warshells_hold_lines'] = {f's{s}': re.findall(r'(WARSHELLS hold: [^\n]*)', log(s))[:8] for s in (0, 1)}
    held, doubled = (sum(h.get(k) or 0 for h in hold.values()) for k in ('held', 'doubled'))
    if WARSHELLS_FREEZE:
        check('held_some', held > 0)
        check('doubled_under_held', doubled < held)
    else:
        check('doubled_seen', doubled > 0)
    report['pictures_warshell_end'] = [picture(s, f'warshell-end-s{s}') for s in (0, 1)]
    check('both_alive', live.alive((0, 1)))
    launches = runtime.started or [(s, runtime.active[s]) for s in live.slots]
    check('no_crash_records', all(runtime.no_faults(s, launches) for s in live.slots))

try:
    if REPLAY:   # both copies launched at once on the room checkpoint by setup (or the warm session's)
        live.setup(configure, ('--fight-visitors', '8'), baseline=('full', '--only', SAVES[0]))
        if WARSHELLS:   # the war shells acceptance replaces roles and hits
            live.run_stages([('room', room), ('replay_start', replay_start), ('warshells', warshells)], fresh=('room',))
        elif APPLIER:   # the A4 native applier acceptance replaces the percent-writer `hits` stage
            live.run_stages([('room', room), ('replay_start', replay_start), ('roles', lambda: roles(True)), ('applier', applier)],
                            fresh=('room',))
        else:
            live.run_stages([('room', room), ('replay_start', replay_start), ('roles', lambda: roles(True)), ('hits', hits)]
                            + ([('defeat', defeat)] if DEFEAT else []), fresh=('room',))
    else:
        live.setup(configure, ('--fight-visitors', '8'), launch=False)
        if MAP:
            if MISSIONSTART:
                for index, mission in enumerate(MISSIONSTART): mission_start(index, mission)
                report['missionstart_bosses'] = {m: (report['missionstart'].get(m) or {}).get('kind') for m in MISSIONSTART}
                report['mission_by_code'] = MISSION_BY_CODE
                check('a_mission_started', any((r or {}).get('started') for r in report['missionstart'].values()))
            else:
                for index, code in enumerate(CODES): map_code(index, code)
                found = {c: m.get('kind') for c, m in report['map'].items()}
                report['codes'] = found
                check('replay_started_any', any(m.get('started_with') for m in report['map'].values()))
                check('every_code_tried', all(m.get('in_world_s0') for m in report['map'].values()))
                if WARRIORS:   # this route's steps are requires: every code's route whole
                    report['warriors'] = {c: warriors_verdict(m.get('warriors') or {}) for c, m in report['map'].items()}
                    report['findings'] = {c: r['findings'] for c, r in report['warriors'].items()}
                    check('warriors_route', all(r['ok'] for r in report['warriors'].values()))
                if WARWORLD:   # likewise the open-world route, its cleanup included
                    report['warriors_world'] = {c: warworld_verdict(m.get('warriors') or {}) for c, m in report['map'].items()}
                    report['findings'] = {c: r['findings'] for c, r in report['warriors_world'].items()}
                    check('warriors_world', all(r['ok'] for r in report['warriors_world'].values()))
                if globals().get('HIGGSPROBE') or globals().get('HIGGSWORLD'):   # the Higgs probe: every stage whole, the cleanup included
                    report['higgs'] = {c: higgs_verdict(m.get('higgs') or {}) for c, m in report['map'].items()}
                    report['findings'] = {c: r['findings'] for c, r in report['higgs'].items()}
                    if globals().get('HIGGSWORLD'): check('higgs_world', all(r['ok'] for r in report['higgs'].values()))
                    else: check('higgs_probe', all(r['ok'] for r in report['higgs'].values()))
                if ARENAKEEP and ROOMEXIT:   # this route's stages are requires: every code's route whole, drops included
                    report['roomexit_route'] = {c: dict(ok=bool((m.get('arenakeep') or {}).get('route_ok')), failed=(m.get('arenakeep') or {}).get('route_failed'),
                                                        steps=(m.get('arenakeep') or {}).get('route_steps'), error=(m.get('arenakeep') or {}).get('error'))
                                                for c, m in report['map'].items()}
                    check('arenakeep_roomexit', all(r['ok'] for r in report['roomexit_route'].values()))
                if ARENAKEEP and STORYLOAD:   # likewise the storyload route
                    report['storyload_route'] = {c: dict(ok=bool((m.get('arenakeep') or {}).get('route_ok')), failed=(m.get('arenakeep') or {}).get('route_failed'),
                                                         via=(m.get('arenakeep') or {}).get('storyload_via'), standing=(m.get('arenakeep') or {}).get('storyload_standing'),
                                                         findings=(m.get('arenakeep') or {}).get('findings'),
                                                         steps=(m.get('arenakeep') or {}).get('route_steps'), error=(m.get('arenakeep') or {}).get('error'))
                                                 for c, m in report['map'].items()}
                    check('arenakeep_storyload', all(r['ok'] for r in report['storyload_route'].values()))
        else:
            live.run_stages([('candidates', campaign), ('roles', lambda: roles(False)), ('hits', hits)])
except (Exception, SystemExit, KeyboardInterrupt):
    live.ok = False
    report['error'] = traceback.format_exc()[-1200:]
finally:
    runtime.cleanup(mods, originals, check)
    live.finish()
