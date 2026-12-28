# Route challenges

How to record a line, set rules, run a route challenge and start a run together with nearby players. For players.
Engineering details are in [Route challenges (reference)](../reference/features/route-challenges.md); string formats
(`DSR1`, `DST1`) are in [Text and binary formats](../reference/formats.md).

## What a route challenge is

A route challenge is a recorded delivery line with a start zone, a finish zone, a corridor of a chosen width around the
line, and optional rules:

- **Corridor width:** 2 to 100 m, measured flat on the ground regardless of slope.
- **Start and finish zones:** circles of 2 to 50 m radius around the start and finish points. Both count as inside the
  corridor.
- **Grace:** 0 to 60 s (default 5 s) allowed outside the corridor before the run fails.
- **Time limit:** none, or 1 s to 12 h.
- **No vehicles:** forbids riding a bike, a truck or along on another player's vehicle.
- **Carry at least N cases:** 0 to 40 cases carried on your porter (`0` disables the rule).

Route challenges are run by the mod, not by the game's delivery terminals: no cargo is spawned and nothing is written
to your save. Carry whatever cargo you choose. Cargo damage and total carried weight are not offered as rules.

## Record a line

1. Start the game through the launcher (solo or on a server).
2. Press **K** to begin recording. The game's info log shows `"Recording a route."`.
3. Walk or travel the path you want to record.
4. Press **K** again to finish.

The mod saves the line as a `DSR1-...` string in `%LOCALAPPDATA%\OpenStrand\redirect-data\mod\routes\recorded-<time>.txt`
with default rules (10 m corridor, 10 m zones, 5 s grace, no limits) and your nickname as author.

## Running a challenge

Jobs have taken the place of route challenges ([Jobs](jobs.md)). The launcher has no Challenges page, so a challenge
cannot be chosen, published or sent from it. The game records a route only when `route_record_key` is set in `mod.json` (off by default; the steps below use
**K**, 75), and a server still keeps the
challenges and boards it has. The rest of this page applies to a game whose `mod.json` names a challenge (`route`).

## Start together with nearby players

In group play on a server, nearby players running the same challenge can start on one countdown:

1. Gather inside the start zone with the same challenge loaded.
2. One player presses **K**. (When a challenge is loaded in group play, **K** starts together instead of recording.)
3. The server answers the starter and every player within 100 m of the starter who is shown the starter; each of
   their games that runs that challenge counts down 5 s in the info log. At most one start every 10 s per player.
4. At `"Go!"`, the clock starts for everyone inside the start zone. Staying in the start zone after `"Go!"` costs time.
   Leaving the start zone during the countdown does not start the run; return before `"Go!"` or start alone afterwards.

## Limits

- One attempt per game launch.
- Map pins along the route are not shown yet.
- A run made in a game with test mode on is marked (its result file says so) and counts on the challenge's separate test-mode board, never on the normal one. Runs from before this change carry no mark and count as normal.
- Pasted strings from outside your current server run locally and cannot be submitted to that server's board.
