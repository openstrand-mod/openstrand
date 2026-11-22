# Route challenges

The mod side of route challenges. Engineering reference. Paths are relative to the repository root; a file name
without a folder is in `mod/`. The server side: [Route challenges
(`/coop/challenge*`)](../../../world/README.md#route-challenges-coopchallenge) in `world/README.md`. Configuration
keys: [configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md); evidence:
[docs/verification/mod.md](../../verification/mod.md).

Configuration: `route`; key K.

A player records a delivery route, sets a corridor and rules in the launcher, and others run it; the mod checks they
stay inside the corridor. The whole design, the formats and the server side: [docs/ROUTES.md](../../ROUTES.md).

- **Recording:** K (config `route_record_key`, a virtual-key code; 0 off; F2, `passenger_key` and `story_key` are
  refused) starts and stops it. K is free in the game's default bindings ("Keys" in `game_offsets.md`) and is no shared
  co-op key. The mod samples the porter's position (the presence axes, `cache.local`), simplifies it to at most 300
  points and writes `ROUTE recorded <n> points, <m> m: DSR1-...` to the log and `routes\recorded-<UTC>.txt` beside its config (`redirect-data\mod`) in the
  co-op data folder. The info log says "Recording a route." and
  "Route recorded: 412 m. ...".
- **Running:** `"route":"DSR1-..."` (the launcher writes it; the config checks its form, the mod decodes it at start
  and refuses to start with the reason). Every tick in the world the checker (`route.h` `Checker`) gets the porter's
  position, facing, the presence flags `Vehicle` and `Passenger`, and, with a carrying rule, the carried cases
  (`carry_visual.h` `readCarried`, twice a second). What it says goes to the log as `ROUTE <kind>: <sentence>` and, with
  the info log (`notice.h` kind Route; the first route line brings the info log up even without `notices`, with no partner
  lines); at the end `ROUTE result finished|failed <ms> ms ... track=DST1-...`
  and `routes\result-<UTC>-<id>.json`. The status JSON has `route` (state, elapsed_ms, progress_m, outside_m, reason,
  recording, recorded_samples).
- **Starting together** (`route_together`, off by default, on in the launcher's group play; needs the broadcast relay,
  others, no peer and K; built 2026-11-21, not run in a game): with a challenge to run, K at its start asks the relay
  for a start (SIGNAL RaceStart 111); the relay's RaceGo (112) to this game and the players near arms a 5 s countdown in
  the info log and holds the checker until the moment, when every game at the start begins its clock. A RaceGo for
  another challenge is ignored. Status `route.together`, `route.held`, `route.together_from`. ROUTES.md, "Starting
  together".
- Not used: the provider's own Teleport flag (5 m between samples is a truck in a long frame), the map pins (the
  game's user markers are saved; see ROUTES.md "Later").

Tests: `route_test.cpp` (31 mutants), `test_route_world.py` (the fake world through the pad script, with the mutant
build `fake-route-axes.so`), `test_route_together.py` (four games through the real `coop-world`, with the mutant build
`fake-route-together.so`), the config in `unit.cpp` (mutants CONFIG_ROUTE, CONFIG_ROUTE_TOGETHER).
