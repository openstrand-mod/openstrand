# Order timers

The countdowns of timed orders (the game's mission event timers) kept in step between the players who do an order together.
Engineering reference, for contributors and server hosts. Paths are relative to the repository root; a file name without a
folder is in `mod/`. Configuration key: [configuration.md](../configuration.md). The server side:
[server-api.md](../server-api.md#world-events). Status: In development, see [STATUS.md](../../../STATUS.md). The layouts and addresses
are in [game_offsets.md](../../../mod/game_offsets.md#mission-event-timers). They, and the idea of holding a follower's timer,
come from Stranded Together (TrollTaylor/stranded-together@937adbe), credited in [CREDITS.md](../../../CREDITS.md).

Configuration: `story_timers` (on by default; needs `group_orders`, the server's rule `cargo` on, and the notice token).

- [What it does](#what-it-does)
- [The authority](#the-authority)
- [The follower](#the-follower)
- [Safety](#safety)
- [Live checks](#live-checks)
- [Tests](#tests)

## What it does

Once a second each game reads its started timers and says each one that belongs to an order done together to the server (kind
`timer`: state, timer id, limit, elapsed, display). It hears the others' and, for a timer it does not lead, sets its own elapsed
time to the authority's through the timer's own `SetCurTime`.

An order is done together when this game is in a group-order party for it (`grouporders.h`, leading or following) or it is a story
order in progress while the story's orders are shared (`storycases.h` `timed`), whatever its cargo. Hearing the same timer from another
player shows that this player is in the same order; with nobody else in it nothing is heard and nothing is set.

## The authority

The player who leads an order (who started its group-order party) is the authority of its timers. Where nobody leads (a shared
story order) the authority is the player whose timer has run longest, a running one over any other, ties to the lowest party.
When this game is the authority it does nothing.

A game that follows a group-order party never counts its own timer as the authority, even when that timer has run ahead. It uses
the longest-running other member (the leader started first, so normally the leader). Without that, an ahead follower elected
itself, skipped the write and the hold below could never run.

## The follower

`ordertimers.h` `decide` for a follower's running timer with the same limit as the authority's (read with its age, counted on):

- more than 0.5 s off: set to the authority's time;
- within 2 s of the authority's end and ahead of them: brought back (hold), so it cannot post the order's end first;
- behind them near their end, or in step, or the game is already changing the timer (pause, stand-by or end asked): left alone.

At most one write per timer per 5 s. The first write of a timer tells the player in the info log. No code of the game is patched:
the hold is the same `SetCurTime` call, made while the authority still has time.

## Safety

The write is the only call into the game, and it runs only when every pinned function has this build's bytes, the lookup reads the
mission system's slot, both timer vtables' `SetCurTime` slots are the pinned functions, and the timer's own vtable is one of the
two. Otherwise the feature is off with one log line (`TIMERS unavailable`) and a status refusal.
The call runs on the game thread tick only. The server keeps a timer entry 30 s and limits a player to 16 entries and 60 says per 10 s.

## What the log says

Every line is read-only except the `SetCurTime` call itself, and each names which part of the path was reached:

- `TIMERS unavailable: <why>`: the pinned timer code does not have this build's bytes (the gate refused; the feature is off).
- `TIMERS idle: <why>`: `story_timers` and `group_orders` are on but a runtime prerequisite is missing (unsupported context:
  no token, no memory sampler, the game thread off or the dispatch not verified). Written once.
- `TIMERS census: N timer object(s) in the manager, U not a supported timer object, T started here, S shared here, H heard`:
  after the gate, when the count changes and the first time one is shared. `N=0`: the game's timer manager holds no timer
  (missing timer); `U>0`: timer objects of a class this build does not know (unsupported timer object); `T>0, S=0`: started
  timers exist but no order done together is under way here; `H>0`: at least one other player's timer was heard.
- `TIMERS set`/`TIMERS hold ... (SetCurTime called)`: the decision was made and the game's own `SetCurTime` was called.
  `(SetCurTime not called: ...)`: the decision was made but the call was refused (not Windows, or the timer object changed).

## Live checks

Not verified live yet. The kit's `dskit smoke ordertimers TAG` automates the two-copy path (dry: `--dry`). It enters the
only timed order whose display number and native id are both recorded: display no. 38, `[URGENT] Emergency Provisions
Delivery: South Knot City`, native mission `0x10e`, a 20-minute main story order. Both games start it with the lab start
request; the leader starts first and the follower a few seconds later. The smoke reads both games' timer rows, unit
(case) rows and order cargo (`ordertimers_read.py`, read-only), waits for the server to hand each game the other's timer,
observes the elapsed difference stay within 1 s, and checks that neither order ends while the other's timer runs. When
the first pair is more than the feature's 0.5 s threshold apart, the follower must log
`TIMERS set ... (SetCurTime called)`.

`ORDERTIMERS_START=native` opts into the game's own terminal UI instead of the lab request, so the mission graph can
start the order's countdown. It is confirmed only for the `ep3-28h` checkpoint and the order's sender, Lake Knot City
itself (the Distribution Center south of it does not offer it). Both copies must take the exact `[Order No. 38] Emergency Provisions Delivery: South Knot City` row through
`Take on Orders` -> `Orders for Sam` -> summary -> Select -> `Accept Order(s)` -> Delivery Preparation -> `Head out?`.
Every selection is guarded by the UI line; a missing terminal, menu, row, summary, Select or Head out is recorded with
its exact state and the run is skipped. The harness writes no timer; if the countdown still does not run, the read-only
census and the missing-stage skip stand.

The game creates the order's timer with the order, but only the order's mission graph starts its countdown: the graph's
`StartMissionEventTimer` command looks the timer up and calls its `Start` virtual, which the timer update turns into
Running. The lab start request queues the order and runs no graph, so the timer can stay StandBy with elapsed 0. The
default smoke never forces a start or a `SetCurTime` of its own: a StandBy (or paused/ended) timer is a missing native
stage.

`ORDERTIMERS_START_TIMER=lab` opts in to a lab-only mod verb (`timerstart MISSION TIMER`) that calls the timer's own
`Start` virtual on both copies when both hold it at StandBy (the same entry point `StartMissionEventTimer` uses). The
verb refuses unless the pinned functions match, the timer is one of the two pinned objects with the pinned Start slot,
and its state is StandBy or not started; it is refused in a player build. A run that uses it reports
`timer_start.native_trigger` false: it proves the timer sync, not the native trigger.

The end hold is not exercised by this smoke: the mod's `SetCurTime` path writes only a follower's timer, and no lab verb
sets the leader's timer near its limit, so an end stage would need a new write. The observation stage's
`no_premature_end` is the end-related check it makes.

The countdown does not start at acceptance either. Native mission 270's `UpdateScript` (`0x147bc86`) starts timer 1 only
when its outer guards are true and the tar-swamp demo scene has finished activating. The outer guard is
`ldfp_00270_progress_nuclear_event`, which the mission graph's `StartScript` (`0x1478142`) sets through the script's
`SetBooleanFact` import (the same import the tar scene's `MsgSceneDoneActivating` handler uses); `StartScript` also sets
`ldfp_00270_start`. A mission whose start entry has not run leaves both facts false and the `UpdateScript` tick does
nothing. The mission's own large scene (`mission_scenes_00270`, activation radius 9800 m) is gated by
`ldfp_00270_mission_scene_activate`. The scene `scn_00270_demo_tar_01`
(`cbb6d68d-b666-8e42-aece-b016f50bad66`) is at `(1740.5, -952.7, 115.0)` in kit coordinates with a 450 m activation
radius and auto-starts while `ldfp_00270_progress` is set; its `MsgSceneDoneActivating` handler (`0xaf186`) sets
`ldfp_00270_already_activateed_scene_for_Cs03S01290`, and a following `UpdateScript` tick calls
`StartMissionEventTimer(270, 1)` (`0x147c2f4`). To reach it live, accept the order and carry the bomb to within 450 m of
`(1740.5, -952.7)`; from the order's goal point `(1378.9, -1284.7)` that is about 40 m further on. Read
`objectives.py PID facts=order38` before and after entering the radius: `progress`, `progress_nuclear_event` and
`mission_scene_activate` must already be true, `already_activateed_scene_for_Cs03S01290` must flip true,
`is_bomb_in_tar_swamp` must still be false, and the timer row must change from StandBy to Running. If the first three
stay false the mission's start never ran and no scene can activate; if they are true and the activation fact stays
false the scene did not activate; if it flips and the timer stays StandBy, the remaining guards (the bomb's carry
state, the `lds_00270` hash fact and the engine check at `0x147c271`) refused.

The `ep3-28h` baseline offers the order. If the order is unavailable, the timer never appears or the countdown
does not start, the smoke records a read-only census of both
timer managers, the `TIMERS` lines, the order rows, the unit/cargo rows, the order's goal point, the other player's
`caseready` announcements and the server's event view and rules, and ends with the exact blocker and
`outcome: skipped`. A skip does not verify the feature.

With two players on one group server in one order that has a timer (a timed delivery or a story order with a countdown):

1. `TIMERS on` appears at the first tick in a group; the others' timers appear in the server's events (`age` under 2 s). Record the
   `TIMERS census` lines: once the order is under way they must show at least one started and one shared timer. A count of 0 is a
   missing timer, `not a supported timer object` above 0 is an unsupported timer class, and `TIMERS unavailable`/`TIMERS idle`
   name a refused gate or an unsupported context instead.
2. The leader starts the order; the follower joins it; the follower's countdown reads the leader's within 1 s of when it started.
3. Pause the leader's timer with the game's pause (or an order step that pauses it): the follower's does not advance on its own beyond the authority's.
4. Make the follower's timer run ahead (the lab's `SetCurTime`): the next second it is set back; nothing ends the order in the follower's game while the leader has time.
5. The leader's time runs out: the order fails in both games (the follower's timer ends with their, not before).
6. A timer of an order done alone is not touched; a standard order's is not said either.

## The mission start probe (lab)

`lab_mission_start_probe` (off by default, lab only) installs read-only detours on the three functions of the mission
start transition after their pinned prologues match this build, and logs bounded `MSTART` lines. Each detour reads the
arguments and structures below, then runs the original code unchanged; it never writes to the game.

| Function | RVA | Arguments |
|---|---|---|
| Ready-to-Progress start transition | `0x33481f0` | `rcx` = instance |
| Progress half, called from `0x33481f0+0x302` | `0x3348980` | `rcx` = the same instance |
| StartScript runner | `0x33a6770` | `rcx` = graph cache `*(S+0x30)`, `rdx` = mission record |

Instance at `+0x08` its resource, `+0x10` its record, `+0x20` u16 instance flags. Record at `+0x00` the resource,
`+0x08` the instance, `+0x2a` u8 result, `+0x2c` u16 state, `+0x30` u32 flags, `+0x38` u64 mission id.
`DSMainMissionResource+0x130` is the ProgressFact; its virtual `+0x160` is `mov rax,[rcx+0x130]; ret`, so the probe
reads `+0x130` directly. A BooleanFact's ObjectUUID is its 16 bytes at `+0x08`; the FactDatabase pointer is
`*(image+0x5794720)`. The graph cache has its slot array at `+0x08` and u32 slot count at `+0x14`; a 0x18-byte slot
holds u32 used at `+0x00`, u64 mission id at `+0x08` and graph at `+0x10`; the graph's StartScript programs are at
`+0x08` and `+0x10`.

Only an allowlist of mission ids (270 by default) is logged in detail; other ids are counted. One detailed line per
function and mission is written per second; the ring holds at most 256 lines.

- `MSTART transition mission=270 state=4 result=2 flags=0x0 iflags=0x1`
- `MSTART progress ... progress_fact=0x... fact_uuid=dd78857a-ece7-444a-9b33-c21ebe241597 fact_db=1`
- `MSTART programs ... found=1 graph=0x... prog1=0x... prog2=0x0`
- `MSTART counters transition=1 progress=1 programs=1 detail=3 other=0 limited=0 ring_dropped=0`
- `MSTART probe not installed: <why>`: a pinned prologue did not match; the probe is off.

`ORDERTIMERS_PROBE=1` in the kit smoke sets the key on both copies and copies every `MSTART` line into the report
(`mstart`). The live command is
`ORDERTIMERS_PROBE=1 ORDERTIMERS_ARRIVE_WAIT_S=30 ORDERTIMERS_START_WAIT_S=60 ORDERTIMERS_START=native dskit smoke ordertimers TAG`.

What the lines mean for order 38: `transition` and `progress` lines show that the Ready-to-Progress transition ran;
`progress_fact` and `fact_db` show what the progress write had to work with. `programs` with `found=0` means the graph
cache has no entry for mission 270, so no StartScript can run; `found=1 prog1=0 prog2=0` means the graph exists but
holds no start program; `found=1` with a non-null program means the StartScript ran. No lines at all means the
transition never ran or the probe was not installed (`MSTART probe not installed`).

## Tests

`ordertimers_test.cpp` (fake memory: reader, census counts, pins, wire, election, a follower's authority including the ahead
case, decision, the lab start verb's lookup/refusals; 11 mutants) and the world's `timers_test.cpp` (9 mutants), run by
`make ordertimers-test` in `mod/` and `make build/timers-test` in `world/`. The smoke's plan, settings and lab-start decision
are covered by `tools/dskit/tests/test_ordertimers_smoke.py`.
