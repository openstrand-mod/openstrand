# Cutscene follow

A story cutscene one player starts, started in the other players' games too. Engineering reference, for contributors and server
hosts. Paths are relative to the repository root; a file name without a folder is in `mod/`. Configuration key:
[configuration.md](../configuration.md). The server side: [server-api.md](../server-api.md#world-events) (kind `cutplan`).
Status: Experimental. See [STATUS.md](../../../STATUS.md). The addresses are in
[game_offsets.md](../../../mod/game_offsets.md#story-cutscene-follow-and-the-mission-handler). The polling of the catalogued play
facts, the plan, the gate and the pull come from Stranded Together (TrollTaylor/stranded-together@937adbe), re-made for many
players, credited in [CREDITS.md](../../../CREDITS.md). Their frame catch-up is not ported (`0x1424ae820` is not a frame seek).

Configuration: `cutscene_follow` (on by default; needs `cutscene_state` and the notice token; the server's rule `cutscene_skip` must not be `each`: the
default rule `players` and `majority`, `all` and `host` all let it work, so it works with a server's default policy).

The player's own `cutscene_skip` (default `each`) does not switch it off. `each` means nobody votes and each player skips his own copy; the cutscene
is still read every tick (`cutscenevote.h` `tickMode`: ReadOnly, which runs `cutStateTick` and leaves the vote idle), because the leader's plan and the
follower's start both depend on that reading, and the follower pumps the event courier itself (`tickCutFollow`), which the vote did only for a
rule that votes. The test `followDefault` in `cutscenevote_test.cpp` and the mutant `CUTSCENE_EACH_BLIND` pin it.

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

A followed cutscene ends when this game's cutscene kind falls (quiet for 1.5 s). One row runs on into its boss fight with the
kind still set: the Order 16 arrival `cs02_s03300` (catalogue row 60, live 2026-12-12), whose follower stayed at
`Cutscene+BossBattle`. It ends on its exact persistent completion fact `ldfp_00130_demo_finished_Cs02s03300` (GUID
`def01188-4317-4648-aef4-4b0d10d6bc07`, read only from the FactDatabase): the true counts only after a false was read
before this game started the follow, in the same area and world, so a saved true or another world is never taken for this
play. Every other row keeps the quiet end.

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

See [Story cutscenes started together](../../VERIFICATION.md#story-cutscenes-started-together) for live results.

The Order 16 arrival recipe starts at Port Knot City's distribution centre. To test follow, start the scene in one
game while the other player waits outside its trigger. Check the scene name in both games and watch for the follower's
play-fact start. A follower far enough away to have the scene unloaded should move into streaming range before starting it.

## Tests

`cutfollow_test.cpp` (the rows, the wire, the watch, the planner, the gate, the records for several players, the registry reader over
fake memory; 24 mutants, one of them re-adding the boss refusal), run by `make cutfollow-test` in `mod/`, and the world's `story_events_test.cpp`
(`make wtest-story-events-test` in `world/`; mutants in `world/test_mutants.py`).
