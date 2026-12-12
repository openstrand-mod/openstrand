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

Live (2026-12-10, two games, the first order's hand-in): `STEPS on`; one step node said (`mission 10 message 588835585`), heard by the other game
as `STEPS player ... ran mission 10 message 588835585` (`said 1, heard 0` and `said 0, heard 1`, `dropped 0`, `unresolved 0`). Starting order 130
through the lab verb on a story save ran no handler (`STEPS` counters stayed 0), consistent with the handler running only for graphs that
answer messages. The log line now also says `handler runs N` (every handler entry the hook saw, including global ones), so a quiet stream
can be told from a hook that is not hit. Not run: three games, a second step type.

The dskit acceptance for the "several nodes" recipe is the last stage of `dskit smoke storyfacts TAG`: after the
fact-mirror stages it starts the validated standard order 0x372d7 through the game's own request and bounds the
`STEPS handler runs ... said ... heard ...` counters. Two or more new said nodes and at least one heard node pass; a
quiet stream is a skip that names the exact counters, never a pass.

## Tests

`missionsteps_test.cpp` (wire, stream, the walk over fake memory, the ring, the pin; 5 mutants), `make missionsteps-test` in `mod/`,
and the world's `story_events_test.cpp`.
