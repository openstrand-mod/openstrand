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
order shared with players whose announcements are fresh (`storycases.h`).

## The authority

The player who leads an order (who started its group-order party) is the authority of its timers. Where nobody leads (a shared
story order) the authority is the player whose timer has run longest, a running one over any other, ties to the lowest party.
When this game is the authority it does nothing.

## The follower

`ordertimers.h` `decide` for a follower's running timer with the same limit as the authority's (read with its age, counted on):

- more than 0.5 s off: set to the authority's time;
- within 2 s of the authority's end and ahead of him: brought back (hold), so it cannot post the order's end first;
- behind him near his end, or in step, or the game is already changing the timer (pause, stand-by or end asked): left alone.

At most one write per timer per 5 s. The first write of a timer tells the player in the info log. No code of the game is patched:
the hold is the same `SetCurTime` call, made while the authority still has time.

## Safety

The write is the only call into the game, and it runs only when every pinned function has this build's bytes, the lookup reads the
mission system's slot, both timer vtables' `SetCurTime` slots are the pinned functions, and the timer's own vtable is one of the
two. Otherwise the feature is off with one log line (`TIMERS unavailable`) and a status refusal.
The call runs on the game thread tick only. The server keeps a timer entry 30 s and limits a player to 16 entries and 60 says per 10 s.

## Live checks

Not run in a game yet. With two players on one group server in one order that has a timer (a timed delivery or a story order with a countdown):

1. `TIMERS on` appears at the first tick in a group; the others' timers appear in the server's events (`age` under 2 s).
2. The leader starts the order; the follower joins it; the follower's countdown reads the leader's within 1 s of when it started.
3. Pause the leader's timer with the game's pause (or an order step that pauses it): the follower's does not advance on its own beyond the authority's.
4. Make the follower's timer run ahead (the lab's `SetCurTime`): the next second it is set back; nothing ends the order in the follower's game while the leader has time.
5. The leader's time runs out: the order fails in both games (the follower's timer ends with his, not before).
6. A timer of an order done alone is not touched and not said.

## Tests

`ordertimers_test.cpp` (fake memory: reader, pins, wire, election, decision; 6 mutants) and the world's `timers_test.cpp`
(9 mutants), run by `make ordertimers-test` in `mod/` and `make build/timers-test` in `world/`.
