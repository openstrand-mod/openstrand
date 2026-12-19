# Cutscene follow

A story cutscene one player starts, started in the other players' games too. Engineering reference, for contributors and server
hosts. Paths are relative to the repository root; a file name without a folder is in `mod/`. Configuration key:
[configuration.md](../configuration.md). The server side: [server-api.md](../server-api.md#world-events) (kind `cutplan`).
Status: Experimental. See [STATUS.md](../../../STATUS.md). The addresses are in
[game_offsets.md](../../../mod/game_offsets.md#story-cutscene-follow-and-the-mission-handler). The polling of the catalogued play
facts, the plan, the gate and the pull come from Stranded Together (TrollTaylor/stranded-together@937adbe), re-made for many
players, credited in [CREDITS.md](../../../CREDITS.md). Their frame catch-up is not ported (`0x1424ae820` is not a frame seek).

Configuration: `cutscene_follow` (the master switch, on by default; needs `cutscene_state` and the notice token) and `cutscene_watch`, which decides
whether and how far a cutscene brings players ([Watching together](#watching-together)). The server's rule `cutscene_skip` set to `each`, or its rule
`cutscene_watch` set to `off`, turns the plans off for the whole server; the default rules let it work.

The player's own `cutscene_skip` (default `each`) does not switch it off. `each` means nobody votes and each player skips their own copy; the cutscene
is still read every tick (`cutscenevote.h` `tickMode`: ReadOnly, which runs `cutStateTick` and leaves the vote idle), because the leader's plan and the
follower's start both depend on that reading, and the follower pumps the event courier itself (`tickCutFollow`), which the vote did only for a
rule that votes. The test `followDefault` in `cutscenevote_test.cpp` and the mutant `CUTSCENE_EACH_BLIND` pin it.

- [What it does](#what-it-does)
- [The leader](#the-leader)
- [The follower](#the-follower)
- [Many players](#many-players)
- [Watching together](#watching-together)
- [The move's safety net](#the-moves-safety-net)
- [The fade](#the-fade)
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
- a scene its own script starts when the leader walks into its trigger (`scriptStart`: nine scenes, among them the Order 16
  arrival `cs02_s03300`) is started the way that script does it: the leader says the scene's transition integer (how Sam
  came: 5 on foot) as a fifth number of the plan, and the follower sets it (over a 0 only), raises the scene's trigger-once
  fact, calls `PreparationBeforeCutscene`, sets the play fact and calls `DSNotifyStartInGameSequence`. The network branches
  on the integer as it begins; with 0 no branch matched and the follower stayed at `Cutscene+BossBattle` with no HUD after
  the scene (live 2026-12-14); started the script's way, all three games came back to play;
- a self-starting idle network is started by its own start function;
- the network is not in this game's registry (its scene is not streamed in) and Sam is more than 40 m from the leader's place:
  Sam is moved next to it (a spot of his own on a ring round the place) so it streams in, then the gate is asked again;
- already played here, already running, or this game watched it: held;
- the scene runs on into the next ones (`runsOn`, 25 of the 98 followable rows), the leader has handed its order in, and the
  order is still open here: held. The player sees these scenes at their own hand-in.

The last rule is there because such a chain carries the story on. Behind order 10, `cs00_s00300` runs through to Sam's death.
In a game whose own order was still open the story had no next piece after it, and Sam stood at the crater without his
controls for good (live 2026-12-20, three runs, with two Steam copies too). Scenes in the middle of an order, and scenes that
end by themselves, are watched together as before. With the rule both players got the scenes at their own hand-in and went on to
order 20, with a Steam and an Xbox copy and with two Steam copies (kit `storyledger` with `STORYLEDGER_FOLLOW=1`).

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
The rule `cutscene_watch` (only `off` turns it off) is read the same way.

## Watching together

How a friend's cutscene is watched is the choice `cutscene_watch`: `off`, `near` or `anywhere`. A server rule of the same name (`players` leaves it to
each player) wins over the player's own choice; the mod reads it with the other story rules and keeps the last good answer for 60 s. In the launcher the
choice is `auto` by default: `near` in a shared story and `off` where the host chose each player's own story (the launcher knows that; the server does
not), and the play styles set it: Story with friends and Try everything automatic, Stay together `anywhere`, Own pace `off`. Cutscene-follow does not
depend on the player's own `cutscene_skip`.

| Mode | A friend's cutscene |
|---|---|
| `off` | starts nothing in this game and this game's cutscenes bring nobody (no plan is said) |
| `near` | starts and moves Sam when this Sam is in the leader's area and within `cutscene_watch_metres` (default 120, 0 = no limit); a player beyond keeps playing and is told in one line what a friend started and in which direction |
| `anywhere` | the earlier behaviour: everyone in the same area is brought |

Two guards apply to a move in either mode, never to a start that needs no move (a copy that starts where this Sam is, such as a play fact, is still
started):

- **Short cutscenes.** A cutscene shorter than `cutscene_short_seconds` (default 15, 0 = any length) moves nobody. The length is the longest root's
  stop frame divided by 60 from `data/story/cut-roots.txt`, joined to the demo scene rows; an unknown length counts as long.
- **Private rooms.** No automatic move while this player or the leader is in a private room, for 10 s after leaving one, or while a private-room passage
  (the lift or the room's own cutscene) plays. A refused move is dropped, never made later. The leader's state travels in the plan's area number: the
  area plus 20000 says the guard held (the server only checks the range, an older mod reads another area and does not follow). Nobody leads
  the group; "the leader" is whoever sent the plan.

## The move's safety net

The move is the game's player teleport with its ground placement (mode 2, as the travel, `goto` and vehicle set-down code call it; it probes 2 m up
and down and does not stream ground in), to a spot 2.5 m from the leader's point and 1 m up. `cutscene_move_ground` (on by default) turns the ground
placement off: the move is then exact (mode 0). `cutscene_move_undo` (on by default) turns the rest off. Game-free rules in `mod/cutmove.h`:

- For 6 s after the move: Sam more than 3 m below the spot, or the game's state flags say he is down (died, fainted, game over): he is first put at the
  leader's exact point (`CUTFOLLOW move retried at the leader's own point: ...`), and when that fails too back where he was before
  (`CUTFOLLOW move undone: ...`), under the same fade. A load or area change after the move ends the check; after 6 s a drop is his own.
- The cutscene never began here before the follow let go of it (15 s window): he is put back, while still within 25 m of the spot, and told in one line
  ("<name>'s cutscene did not start here. You are back where you were."). A player who walked on is left alone.
- `cutwatch` status shows `undone=`, `retried=`, `ground=` and `undo=`.

Not covered: a spot inside a wall that does not drop Sam 3 m, and ground that is not loaded but holds him for 6 s. Not run live.

## The fade

A move that is made is covered by the game's own screen fade (`movefade.cpp`): the game's FadeOutScreen, 0.7 s of black, the move, then FadeInScreen.
The module is from Stranded Together (credited in [CREDITS.md](../../../CREDITS.md)) and is checked with its own pins; a failed pin only loses the fade
(`MOVEFADE unavailable` in the log, a status line, the move is made without it). The screen is never left black: the fade in waits for the player view
it needs and is repeated if the game did not take it, and the cover ends quietly when the game takes the fade over. After the fade in is taken the cover keeps watching the state until it is none (a move streams a scene in and the game may stall for seconds, and a cutscene can start while the screen is still fading in): a fade still "fading in" 10 s later is asked for again once, and after 10 s more the log says `NOT settled`. The log has a `MOVEFADE state N` line for each change, and a line when the screen is back.

## Safety

Reads are always safe. The writes (the play fact, the network start, the notify call) run only when every pinned function has this
build's bytes (`verify`); otherwise the feature is off with one log line (`CUTFOLLOW unavailable`) and a status refusal. They run on
the game thread tick only. The move is the mod's own native teleport.

## Live checks

See [Story cutscenes started together](../../VERIFICATION.md#story-cutscenes-started-together) for live results.

The Order 16 arrival recipe starts at Port Knot City's distribution centre. To test follow, start the scene in one
game while the other player waits outside its trigger. Check the scene name in both games and watch for the follower's
play-fact start. A follower far enough away to have the scene unloaded should move into streaming range before starting it.

For the watching choices (not run live yet), place the second copy with `tools/dskit/kit/cutwatch_place.py` (`near`, `far` or `room`): the leader's
log line `CUTFOLLOW ... plan for ... said to the others at area A (x, y, z)` gives the place. In `near` the follower logs `CUTFOLLOW ... Hold` and
`told:` with a copy beyond the distance, and `MOVEFADE` lines around a move; in a private room it logs `CUTWATCH move guard on: ...` and no `Pull`.
The lab verb `cutwatch` prints the mode in force, the server rule, the guard and the fade; `cutwatch fade` makes a test cover.

## Tests

`cutfollow_test.cpp` (the rows, the wire, the watch, the planner, the gate, the records for several players, the registry reader over
fake memory; 24 mutants, one of them re-adding the boss refusal), run by `make cutfollow-test` in `mod/`, and the world's `story_events_test.cpp`
(`make wtest-story-events-test` in `world/`; mutants in `world/test_mutants.py`).
