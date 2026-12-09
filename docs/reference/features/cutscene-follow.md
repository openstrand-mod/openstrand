# Cutscene follow

A story cutscene one player starts, started in the other players' games too. Engineering reference, for contributors and server
hosts. Paths are relative to the repository root; a file name without a folder is in `mod/`. Configuration key:
[configuration.md](../configuration.md). The server side: [server-api.md](../server-api.md#world-events) (kind `cutplan`).
Status: In development, see [STATUS.md](../../../STATUS.md). The addresses are in
[game_offsets.md](../../../mod/game_offsets.md#story-cutscene-follow-and-the-mission-handler). The polling of the catalogued play
facts, the plan, the gate and the pull come from Stranded Together (TrollTaylor/stranded-together@937adbe), re-made for many
players, credited in [CREDITS.md](../../../CREDITS.md). Their frame catch-up is not ported (`0x1424ae820` is not a frame seek).

Configuration: `cutscene_follow` (on by default; needs `cutscene_state` and the notice token; the server's rule `cutscene_skip` must not be `each`: the
default rule `players` and `majority`, `all` and `host` all let it work, so it works with a server's default policy).

The player's own `cutscene_skip` (default `each`) does not switch it off. `each` means nobody votes and each player skips his own copy; the cutscene
is still read every tick (`cutscenevote.h` `tickMode`: ReadOnly, which runs `cutStateTick` and leaves the vote idle), because the leader's plan and the
follower's start both depend on that reading, and the follower pumps the event courier itself (`tickCutFollow`), which the vote did only for a
rule that votes. Before 2026-12-10 the default setting returned before the reading, so a group on default settings never planned or followed a cutscene
(found in a live run); the test `followDefault` in `cutscenevote_test.cpp` and the mutant `CUTSCENE_EACH_BLIND` pin it.

- [What it does](#what-it-does)
- [The leader](#the-leader)
- [The follower](#the-follower)
- [Many players](#many-players)
- [Safety](#safety)
- [Live checks](#live-checks)
- [Tests](#tests)

## What it does

Most story cutscenes start by a mission setting a play fact (a Global boolean fact its sequence network waits for), with no
network start. Each game polls the play facts of the catalogued networks four times a second (`data/story/`, 87 rows are
followable). When one rises while its network runs and this game's own cutscene begins, the game says a plan to the server (kind
`cutplan`: the row, how it started, the area and Sam's place). The other games start the same cutscene.

A boss fight's story cutscene (the review class `boss`) is followed like any other (owner decision 2026-12-10). Never planned or followed: radio calls, BB flashbacks, deaths, the private room, Knot Space, movies and in-field dialogue (the story
tables' classes and the cutscene's root class), the private room, the boss missions' arena replays (missions 615, 20610, 20615) and chained cutscenes (the one before them starts them).

## The leader

`cutfollow.h` `Watch` finds starts (first sight only recorded; a fact already set has played), `pick` binds the start to the
cutscene that began (a play fact start within 10 s before or 2 s after it; else an idle start when exactly one row started), and
`Planner` decides 2 s after the cutscene began, says the plan at once and every 5 s while it lasts, and says it ended. A start that
comes later in the same cutscene opens one more plan.

## The follower

`Follower` keeps one record per row. `gate` decides: start, wait, move, or hold.

- the row's network is in its wait loop here with the play fact unset: the fact is set and `DSNotifyStartSequence` called; the
  fact is put back a second after the cutscene began here (so the game's own mission still plays it);
- a self-starting idle network is started by its own start function;
- the network is not in this game's registry (its scene is not streamed in) and Sam is more than 40 m from the leader's place:
  Sam is moved next to it (a spot of his own on a ring round the place) so it streams in, then the gate is asked again;
- already played here, already running, or this game watched it: held.

## Many players

Each record has its own windows (3 s to start, 15 s for the scene to stream in, 30 s in all), so a game that cannot take a plan lets
it go by itself and no other record waits for it. A record lives while any leader of the row was heard in the last 15 s; several
leaders make one record. One followed cutscene at a time per game. Pulls are spaced (20 s apart, two a minute, two per plan).
Rows watched here are kept (a row this game planned or followed is not followed again in this world). The server's rule
`cutscene_skip` (only an explicit `each` turns it off; the server's default rule is `players`) and the vote of `cutscene_skip` for skipping are unchanged.

## Safety

Reads are always safe. The writes (the play fact, the network start, the notify call) run only when every pinned function has this
build's bytes (`verify`); otherwise the feature is off with one log line (`CUTFOLLOW unavailable`) and a status refusal. They run on
the game thread tick only. The move is the mod's own native teleport.

## Live checks

Not run in a game. Three games on one group server with `cutscene_skip` not `each`, story saves before a cutscene that a
mission script starts. Known risk: the follower cannot join if its network is not registered locally; the pull must stream it in.

1. `CUTFOLLOW on` at the first tick. Walk the leader into a story cutscene: `CUTFOLLOW cutscene #N: plan for ... said` within
   about 3 s; the others' logs show `this game starts ...` or `Sam is moved to the cutscene ...`.
2. The others' games play the same cutscene; the followers' `CUTFOLLOW the cutscene ... began here` follows.
3. A follower who is far away is moved and then starts it; a follower already in a cutscene of his own waits.
4. A radio call, a BB flashback and a death by the leader say nothing.
5. The leader's cutscene ends: a follower who has not begun it holds (`the leader's cutscene is over`).
6. Skipping with the group vote still works in the followed cutscene.
Try first: the arrival scenes of order 16 (mission 130's script, `cs02_s03300`), from save baseline `story-25-order15-done`.

Live (2026-12-10, two games, the first order's hand-in chain, `cutscene_skip` all): check 1 holds: the game that played `cs00_s00300` first logged
`CUTFOLLOW cutscene #1: plan for cs00_s00300 (a play fact start) said to the others` and the other logged it too, the first held it with
`this game watched it already`; the second game's own gate said `held: cs00_s00300: not started within 30 s: not in the world` before it played
the scene itself (it was in a loading step). Scenes with no catalogued start log `no plan: no catalogued network start at its begin`. The
follower start, the far follower's move, the leader-over hold and the vote in a followed cutscene were **not** reached: both games played
every scene themselves. Order 16's walk-in (the suggested first try) did not play at all at the harbour gate (the wrong place; see below). Three games not run in that batch.

Live (2026-12-10, three games, `cutscene_skip` all on the server, baseline `story-25-order15-done`, order 16's arrival cutscene `cs02_s03300` started by the leader
walking into the Port KC trigger volume, mission 130 not started). The row is a boss fight's cutscene (the review class); with the boss refusal removed, checks 1 to 3 and 6 held.
One game near the leader (27 m) and one far (about 2 km): the leader logged `plan for cs02_s03300 (a play fact start) said to the others`;
the near game logged `this game starts cs02_s03300 by its play fact`, `the cutscene cs02_s03300 began here`, `the play fact ... put back`; the far game logged `Sam is moved to the cutscene
cs02_s03300 so its scene streams in` once, then the same three lines. All three logged `CUTVOTE identity=sequence-uuid` with the same id (1907633439416610634) and
`CUTSTATE group: 2 other player(s) in this cutscene (cs02_s03300)`. Skipping: one game's F10 hold skipped alone (`skip held: skipping alone`); one game's pointer skip with the
others still watching was counted (`you voted to skip`) and did not end the scene; the cutscene ended in every game (one skipped, one after its vote press, one played out). After it, in each game
`demo_finished_Cs02s03300` 1 and `ldfn_00130_spawned_catcher` 1 (each player's story credits) and, in the one that was not moved, `trigger_once` 0 (its own trigger never fired). Every game then spawns
the catcher fight itself: the shared-boss mirror decides which one owns the catcher. Not run: checks 4 and 5.

## Tests

`cutfollow_test.cpp` (the rows, the wire, the watch, the planner, the gate, the records for several players, the registry reader over
fake memory; 24 mutants, one of them re-adding the boss refusal), run by `make cutfollow-test` in `mod/`, and the world's `story_events_test.cpp`
(`make wtest-story-events-test` in `world/`; mutants in `world/test_mutants.py`).
