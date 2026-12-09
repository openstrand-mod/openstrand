# Mission steps

The mission graph's steps said to the server as a story event stream. A record only: nothing replays it and nothing holds a player
back for it. Engineering reference. Configuration key: [configuration.md](../configuration.md). The server side:
[server-api.md](../server-api.md#world-events) (kind `step`). Status: In development, see [STATUS.md](../../../STATUS.md). The
addresses are in [game_offsets.md](../../../mod/game_offsets.md#story-cutscene-follow-and-the-mission-handler). The handler's
address, the entry-to-mission walk and the node idea come from Stranded Together
(TrollTaylor/stranded-together@937adbe, `mission_watch.cpp`, `mission_rules.hpp`), credited in [CREDITS.md](../../../CREDITS.md).

Configuration: `story_steps` (on by default; needs the notice token).

## What it does

A watch-only hook on the mission handler (`0x33a5b50`) puts the entry it ran for into a ring; the game thread resolves each entry to
(mission id, message hash) by walking the graph service and says each node once (again after 4 minutes) as kind `step` (key
`mission << 32 | hash`), at most 20 a second. The others' steps are only counted and the first twenty logged
(`STEPS player ... ran mission ... message ...`). The partner's finding stands: no handler runs in delivery-order tests, so the
stream is not universal.

## Safety

The hook is one rel32 entry jump over six whole instructions (no register is touched; the handler runs unchanged through a
trampoline). It is installed only when the entry's bytes match this build, and put back at shutdown; otherwise the feature is off
with `STEPS unavailable` and a status refusal. Nothing is resolved inside the handler.

## Live checks

Not run in a game. With one game on a story save: `STEPS on`; take or finish an order, and `STEPS said N` rises with no
`unresolved` growth beyond global handlers; the game plays normally (no crash on the first mission message); a second game's
`STEPS player ...` lines show the same nodes.

## Tests

`missionsteps_test.cpp` (wire, stream, the walk over fake memory, the ring, the pin; 5 mutants), `make missionsteps-test` in `mod/`,
and the world's `story_events_test.cpp`.
