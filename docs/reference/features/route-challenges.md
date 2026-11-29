# Route challenges

Engineering reference for OpenStrand's route challenges: line recording, corridor checking, starting together, track
verification, server API and launcher integration. For contributors and maintainers. Player instructions are in
[Route challenges](../../players/route-challenges.md); `DSR1` and `DST1` wire layouts are in
[Text and binary formats](../formats.md). Configuration keys (`route`, `route_record_key`, `route_together`):
[configuration.md](../configuration.md). Status: [STATUS.md](../../../STATUS.md).

- [Design scope](#design-scope)
- [Route geometry and rules](#route-geometry-and-rules)
- [Mod checker](#mod-checker)
- [Recording a line](#recording-a-line)
- [Running a challenge](#running-a-challenge)
- [Starting together](#starting-together)
- [Result verification](#result-verification)
- [Test-mode results](#test-mode-results)
- [Server API](#server-api)
- [Launcher integration](#launcher-integration)
- [Planned extensions](#planned-extensions)
- [Tests](#tests)

## Design scope

Version 1 is a mod-run challenge, not one of the game's native orders: no cargo is spawned, no delivery terminal is
used and nothing is written to the player's save. The porter carries whatever cargo they choose while the mod watches
position, vehicle state and carried cases. Challenges travel as `DSR1-...` text strings or through an OpenStrand server
(`openstrand-server`), which keeps a leaderboard per challenge. In the planned jobs architecture, a route challenge imports as
a one-stage job ([Roadmap](../../ROADMAP.md#jobs-and-strandbox)).

## Route geometry and rules

- **Axes and flat corridor.** Points use the mod's presence axes (`x`, `z` on the ground, `y` up; reordered from the
  game's `x`, `y`, `z` with `z` up in [`core/core.h`](../../../core/core.h) `State`). The corridor is two-dimensional:
  a 5 m corridor over a mountain is 5 m wide seen from above regardless of slope. Heights are stored only for display
  and server sanity checks. A route that passes over itself (such as a bridge over an earlier leg) merges into one
  corridor there.
- **Corridor shape.** The corridor is the union of capsules around every line segment (corners are rounded on the
  outside; a route may double back on itself), plus the circular start and finish zones around the first and last
  points.
- **Sampling and simplification.** Recording appends a sample when the porter moves at least 1 m from the previous
  sample, at most 4 times per second. If a recording reaches 20000 samples, every second sample is kept and recording
  continues. Stopping simplifies the path in 2D using Douglas-Peucker to at most 300 points (starting at 0.5 m
  tolerance and doubling until the point count fits) and quantises points to 0.25 m horizontally and 0.5 m vertically.
  Because simplification is flat, a hill on a straight path keeps no intermediate apex point; heights reflect corner
  points.

| Rule | Range | Source |
|---|---|---|
| Corridor width | 2..100 m (whole metres) | Porter position. |
| Start and finish radius | 2..50 m | Porter position. |
| Grace | 0..60 s (default 5 s) | Clock. |
| Time limit | None, or 1 s..12 h (43200 s) | Clock, from leaving the start zone (or countdown moment). |
| No vehicles | Yes / no | Presence flags `Vehicle` and `Passenger` (driving or riding along). |
| Minimum cases ("must carry") | 0..40 cases (`0` = off) | `carry_visual.h` `readCarried` (cargo slots only). |

**Not offered:** cargo damage and carried weight. The mod has no confirmed live read of a case's damage (the candidate
durability floats at `+30` in [`mod/game_offsets.md`](../../../mod/game_offsets.md) are unconfirmed) or of total
carried weight; rules the mod cannot check are not offered.

## Mod checker

[`mod/route.h`](../../../mod/route.h) (`Checker`) receives one sample per game tick while the porter is in the world
(position, timestamp, vehicle flag, carried case count or unreadable):

| State | Meaning |
|---|---|
| `away` | Before reaching the start; notifies `"Challenge <name>: go to the start (<N> m)."` once per minute while outside the start radius. |
| `ready` | Inside the start zone (and meeting the minimum case rule if set); clock not yet running. |
| `running` | Left the start zone into the corridor (or started together at `Go!`); clock is running. |
| `outside` | Outside the corridor and both zones; notifies remaining grace seconds and left/right guidance (`"Leaving the corridor: 5 s. Corridor: 12 m to your left."`). |
| `failed` | Run failed with reason: `left the corridor`, `teleported`, `rode a vehicle`, `too fast on foot`, `put the cargo down`, or `out of time`. |
| `finished` | Entered the finish zone after following the route; reports elapsed time. |

- **Progress tracking.** The checker tracks arc-length progress along the route by searching the nearest point within
  60 m ahead of current progress (`Lookahead`). Entering the finish zone counts only once progress reaches
  `total - finishRadius - 2 m` (`FinishSlack`), preventing a loop route from finishing immediately at the start.
- **Teleport and speed checks.** A jump exceeding 25 m between samples less than 0.5 s apart, or horizontal speed over
  60 m/s measured over at least 1 s, fails the run as `teleported` (fast travel, respawn or cheat). The checker accepts
  a teleport flag, but the mod does not pass the provider's flag because `providers.h` sets it for any 5 m step between
  samples, which a truck can exceed in one long frame. With "no vehicles", ground speed over 15 m/s over at least 2 s
  fails as `too fast on foot`. Loading screens and cutscenes feed no samples while the clock continues running.
- **Grace.** Each departure from the corridor starts a fresh grace countdown; returning in time resumes `running`.
- **Cases.** With a carrying rule, `ready` waits until enough cases are carried; dropping below the count for longer
  than the grace fails the run. An unreadable carrier counts as neither and marks the result `cases_verified: false`.
- **Guidance handedness.** Left and right guidance uses the porter's `yaw` (`atan2` of forward vector in game axes:
  `z` up, `x` east, `y` north; verified live on 2026-11-18).

## Recording a line

- **Key.** `route_record_key` (default **K**; virtual-key code; `0` disables; **F2**, `passenger_key` and `story_key`
  are refused).
  **K** is unused in the game's default bindings ("Keys" in `mod/game_offsets.md`) and outside shared co-op keys
  (STANDARD.md H2), acting once per press (H7).
- **Sampling source.** The mod samples the porter's position from the presence axes (`cache.local`).
- **Operation.** First press shows `"Recording a route."` in the info log; second press simplifies and writes the line,
  shows `"Route recorded: 412 m. ..."` (or `"Route too short: nothing recorded."` if fewer than 2 points):
  - Mod log line: `ROUTE recorded <points> points, <length> m: DSR1-...`.
  - File: `routes\recorded-<UTC yyyymmdd-hhmmss>.txt` beside `mod.json`
    (`%LOCALAPPDATA%\OpenStrand\redirect-data\mod\routes\` in player sessions; the game folder in fake-world
    tests), containing the `DSR1-...` string with default rules (10 m width, 10 m zones, 5 s grace, no limits) and the
    player's nickname as author.
- **Requirements.** Needs the game position provider; does not require a partner, a server or `notices`.

## Running a challenge

The launcher writes `"route": "DSR1-..."` into `mod.json`. The config size cap is 8192 bytes (raised from 4096 bytes)
and the config parser checks prefix, Crockford base32 characters and length up to 4000 characters (requiring the game
provider). The mod decodes the string on startup and refuses to start with a reason if invalid.

During a run:

- Info-log notices are emitted regardless of `notices`: the first route line brings the info log up without
  `notices` and without the partner lines. Each is also written to the mod log as `ROUTE <kind>: <sentence>`
  (`notice.h` kind Route):
  `"Challenge <name>: go to the start (340 m)."`, `"At the start of <name>. Go when ready."`, `"<name> started."`,
  `"Leaving the corridor: 5 s. Corridor: 12 m to your left."`, `"Back in the corridor."`,
  `"<name> failed: left the corridor."`, `"<name> finished in 12:34.5."`.
- `mod_status` exposes a `route` object: `state`, `elapsed_ms`, `progress_m`, `outside_m`, `reason`, `recording`,
  `recorded_samples`, plus `together`, `held` and `together_from` (starting together).
- With a carrying rule, the carried cases are read twice a second (`carry_visual.h` `readCarried`).
- On finish or failure, the mod logs `ROUTE result <finished|failed> ...` with the `DST1-...` track and writes
  `routes\result-<UTC>-<crc>.json`:

```json
{"route":"DSR1-...","outcome":"finished","ms":754500,"reason":"","cases_verified":true,"track":"DST1-..."}
```

A game in test mode adds `"test_mode":true` after the track (see [Test-mode results](#test-mode-results)).

One run is allowed per game launch; restarting the game from the launcher starts a new attempt. Map pins along the
route are not drawn because the game's user markers are saved with the save file (see
[Planned extensions](#planned-extensions)).

## Starting together

Config key `route_together` (off by default; enabled by the launcher in group play; needs the broadcast relay,
others, no peer and **K**) lets nearby players running the same challenge start on one shared countdown.

- **Request.** When `route_together` is on and a challenge is loaded, **K** acts as the start-together key instead of
  the recorder. Pressing **K** while `ready` sends relay `SIGNAL` kind `RaceStart` (`111`) with the challenge's IEEE
  CRC-32 id and the porter's position. Away from the start zone, the info log prints
  `"Go to the start of <name> to start it together."`.
- **Relay dispatch.** The OpenStrand server relay immediately replies with `SIGNALLED` kind `RaceGo` (`112`, carrying
  the same challenge id and the starter as source) to the starter and to every nearby player shown to them within
  100 m ([`core/broadcast.h`](../../../core/broadcast.h)). Rate limit: at most one start every 10 s per player (on top
  of normal signal rate limits); never forwarded across an OpenStrand link.
- **Countdown.** No clock is shared: each game counts down `CountdownMs` (5 s) from receiving `RaceGo`, so games start
  within the difference of their one-way delays to the server. A game running the matching challenge arms
  `Checker::hold`: `"You start <name> together in 5 s."` (starter) or `"<player> starts <name> together in 5 s."`, then
  `"4."` to `"1."`, `"Go!"`, `"<name> started together."`.
- **Edge cases.** The clock starts at `Go!` for everyone in the start zone; waiting in the start zone after `Go!` costs
  time. Leaving the start zone before `Go!` does not start the run (`"Back to the start: <name> starts together in
  <N> s."`); a player outside the start zone at `Go!` is notified and may start alone later. Games running a different
  challenge, no challenge, or a run already in progress ignore `RaceGo` (`ROUTE start together from ... ignored`). If
  no `RaceGo` arrives within 3 s, the mod prints `"No answer: this server cannot start challenges together."`.
- **Logging and status.** `mod_status` adds `route.together`, `route.held` and `route.together_from`. Mod log lines:
  `ROUTE start together asked`, `ROUTE start together from <name>: the run starts in 5000 ms`, `ROUTE countdown: ...`.

## Result verification

`route::verify(route, track)` in [`mod/route.h`](../../../mod/route.h) replays a `DST1` track through `Checker`:

- The first point must lie inside the start zone.
- Points outside the corridor may not span longer than the grace period.
- No step may exceed 60 m/s (or 15 m/s on foot with no vehicles, where no point may have the vehicle flag).
- The last point must lie in the finish zone after satisfying the progress rule, within the time limit.
- Claimed time must be within 3 s of the replayed time (track samples are 2 s apart and quantised to 0.5 m). For runs
  started together, where the first track point is the countdown moment inside the start zone, `verify` accepts a
  claimed time **longer** than the replay's leave-start time up to the full track span from that point, never shorter.

This detects obvious cheats (teleports, forbidden vehicles, time edits beyond 3 s); a modified mod could still
fabricate a plausible track.

## Test-mode results

A game with `test_mode` on (material crates, full gauges) can make a run no normal game could, so its results are marked
and kept apart.

- **The mark travels with the result.** `route::resultJson` writes `"test_mode":true` into `result-*.json` only for a game
  in test mode, and the mod writes the track as `DST1` format 2 (a flags byte after the version; bit 0 = test mode,
  [formats](../formats.md#the-result-track-string-dst1)). The track carries the mark because it is the one thing the
  launcher sends; its CRC covers it. The mod logs `ROUTE result ..., test mode track=...`.
- **Older games stay normal.** A game without the feature writes no key and format 1 tracks; every game not in test
  mode still writes format 1, byte for byte as before. A server that knows only format 1 refuses a marked track as "of
  another format", so such a run cannot reach its normal board.
- **The server** replays a marked track like any other (`verify` ignores the mark) and records it on the challenge's
  separate test-mode board (`testBoard`, `testRuns`), never on `board`. A player may be on both boards. `GET
  /coop/challenges` adds `test_runs` and `test_board` (top 10, same fields as `board`) to each challenge, and
  `challenge-result` answers `"test_mode":true` when it counted the run there; `place` is then on the test-mode board.
  World files save `test_runs` and `test_board` only when a challenge has test runs, so older files and older readers
  are unaffected.
- **The launcher** marks a result as test mode when its file says so or its track does (`describe`: `, test mode`),
  shows the server's test-mode runs and best beside the normal ones, and tells the player a sent run was counted on
  the test-mode board.
- **Not covered:** the job boards ([jobs](../../jobs-design.md)) take no mark yet; the live web dashboard shows no
  challenges.

## Server API

The OpenStrand server (`openstrand-server`, [`world/challenges.h`](../../../world/challenges.h),
[`world/api.h`](../../../world/api.h)) stores challenges in `world.json` under `"challenges"` via the `Front::challenges`
hook and logs `challenge <id> published by ...` and each accepted run. Calls follow the server's standard prefix and
identity-key signature rules:

| Call | Purpose |
|---|---|
| `GET /coop/challenges` | Lists all challenges: id, name, author name, short author key, `DSR1` string, rules, length, run count, and top 10 times (`board`: name, short key, ms, timestamp); `test_runs` and `test_board` list the runs of games in test mode apart. |
| `POST /coop/challenge-publish` `{"player":KEY,"route":"DSR1-...","name":"Ann"}` | Publishes a challenge (signed under identity keys); `name` is shown on the board. |
| `POST /coop/challenge-result` `{"player":KEY,"challenge":ID,"track":"DST1-...","name":"Ann"}` | Verifies track via `route::verify`; records best time and returns board place (`test_mode` true when it was a test-mode run, placed on the test-mode board), or `403` with reason. |
| `POST /coop/challenge-remove` `{"player":KEY,"challenge":ID}` | Author removes own challenge; server owner's signed `{"challenge":ID}` removes any challenge. |

- **Policy.** Server rule `challenges`: `everyone` (Friends and Solo presets), `members` (Public preset), `owner` or
  `nobody`. Under `identity=none` the body names the player; under `identity=keys` all write calls are signed.
- **Limits.** At most 200 challenges per world and 20 per player; duplicate routes (by CRC-32, case-insensitive) are
  refused. Each challenge board stores each player's best time only, up to 100 players per challenge (top 10 returned).
  Maximum request body: 16 KB. Refusals return `403` with reason; malformed bodies return `400`.
- Results can be submitted only for challenges published on that server; pasted strings from elsewhere run locally.

## Launcher integration

The launcher provides a **Challenges** tab between **Saves** and **Settings** (permitted as the game tab under
STANDARD.md A1; numeric rules use typed fields rather than Settings choosers under E3). Logic lives in
[`launcher/challenges.h`](../../../launcher/challenges.h) / `challenges.cpp` (game-free) and UI in
[`launcher/main.cpp`](../../../launcher/main.cpp), targeting the group server last hosted or joined via
[`launcher/strand.h`](../../../launcher/strand.h):

- **Recorded:** lists `redirect-data\mod\routes\recorded-*.txt` with name, point count and length; edits name and
  rules, re-encodes with `route::encode` for **Copy string**, or calls **Publish**.
- **Run:** pastes and validates a `DSR1` string or picks from the server list; **Run this challenge** saves it to
  `launcher.ini` and `mod.json` (`route`); **Clear** removes it.
- **Results:** lists `redirect-data\mod\routes\result-*.json`; **Send to server** submits finished runs matching a
  challenge CRC on the server.

## Planned extensions

- **Native game orders:** requires research into runtime order creation (`mod/orders.h` reads/completes standard orders
  but creates none), spawning terminal cargo (`carry_visual.h` notes why body-held records are real cargo), hand-in
  rewards and save effects.
- **Damage and weight rules:** blocked on verified live reads of case damage and total carried weight.
- **Route map pins:** requires a dedicated marker group with fingerprint-and-remove cleanup (`mod/marker.h`, up to 10
  points per group) because user markers persist in saves.
- **Re-run without restart and ghost of best run.**
- **Challenges across an OpenStrand link.**

## Tests

`mod/route_test.cpp` (34 mutants), `mod/test_route_world.py` (the fake world through the pad script, mutant build
`fake-route-axes.so`), `mod/test_route_together.py` (four games through the real `openstrand-server`, mutant build
`fake-route-together.so`), the configuration in `mod/unit.cpp` (mutants `CONFIG_ROUTE`, `CONFIG_ROUTE_TOGETHER`),
`world/challenges_test.cpp`, `world/test_challenges.py`, `world/broadcast_test.cpp` (`raceRelay`) and
`launcher/challenges_test.cpp`. What each covers and the live results:
[verification/tools.md](../../verification/tools.md#route-challenges).
