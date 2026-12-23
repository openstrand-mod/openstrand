# OpenStrand server verification

Game-free test suites, mutant inventories, performance measurements, live checks and open verification items for the
OpenStrand server (`openstrand-server`, `world/`). Moved from `world/README.md`. For contributors.

- [Running the server suites](#running-the-server-suites)
- [Live checks](#live-checks)
- [Game-free test suites and mutants](#game-free-test-suites-and-mutants)
- [Stand-in swarm tool (`coop-swarm`)](#stand-in-swarm-tool-coop-swarm)
- [Performance and scale measurements](#performance-and-scale-measurements)
- [Open checks and unknowns](#open-checks-and-unknowns)

## Running the server suites

```sh
make -C world test                  # all unit tests, socket tests, JS dashboard check and mutants
make -C world swarm-test            # 30-player, 180 s in-process group-feature stress test (seeds 713 1 2)
make -C world -j2 swarm-measure     # two concurrent full swarm runs without budget enforcement
make -C world voice-test voice-socket-test
make -C world board-test
make -C world colours-test
make -C world rankings-test rankings-socket-test
```

To repeat a single mutant file's mutants, pass its test source to `world/test_mutants.py` (for example
`MUTANT_JOBS=2 python3 -B test_mutants.py voidouts_test.cpp`).

## Live checks

- **2026-11-11, live, two copies on one PC.** Both games signed in and stayed signed in as two distinct players on
  `coop-world`. Cairns built by one player were activated in the other game and stayed. A ladder created with its upload
  flag was uploaded, stored and found by the other player. A bridge built by one player appeared as a net bridge record
  in the other.
- **2026-11-16, live, one copy (Episode 3 save), `build=nobody` upload check.** When policy refusals still returned
  `403`, a game built a ladder, received `403`, did not retry within 15 s, and stayed up with no fault. Because whether
  it removed the ladder from the local world was unknown (and malformed answers are known to make the game delete
  uploads), policy refusals were changed to answer `200` and hold the object instead.
- **2026-11-16, live, one copy (Episode 3 save), area 226 `findQpidObjects` and 40 cairns.** The game requested counts
  `t: 33`, `x: 3`, `b: 2`, `v: 4`, `n: 1`, `h: 5`, `e: 5`, and `0` ladders (`l`). With 40 cairns on a 4 m grid, the
  server handed the first 5 by ID; the game activated 1 and marked 4 `Fail`. Removing an activated object on the server
  left it standing in the game for at least 90 s (the game queries only on area load).
- **2026-11-16, live, two copies on one PC and 12 stand-ins (`coop-swarm --mode broadcast`).** Broadcast relay verified
  live with 14 players near each other ([VERIFICATION.md](../VERIFICATION.md#many-players)).
- **2026-11-17, live, one copy (Episode 3 save), area 226 cairn spread measurement.** A second player served cairns on a
  grid over loopback; game lists were read from process memory (area 226 requests 5 cairns):

| Cairns on the server | Handed | Activated | Fail |
|---|---|---|---|
| 40 on a 4 m grid (`spread=8`) | 5 | 1 | 4 |
| 3 on a 4 m grid (`spread=8`) | 1 (others filtered by spread) | — | — |
| 5, 20 m apart | 5 | 4 | 1 |
| 5, 40 m apart | — | 4 | 1 |

  Result: the game fails cairns closer than between 8 m and 20 m, setting the default `spread` to 20 m in every preset.
  Why 1 of 5 still failed at 20 m and 40 m is unknown (terrain or existing save cairns are candidates). Only cairns were
  measured.
- **2026-11-17, live, two copies on one PC, presence across linked servers.** Two real games on separate loopback
  servers linked with `--link-presence yes` saw each other with home-server names (`Name · link`), and stopping one
  server removed its player from the other game within 9 s ([VERIFICATION.md](../VERIFICATION.md#linked-servers)).
- **2026-11-18, live, one copy (Episode 3 save), collection import.** Structures imported at their original coordinates
  on a second server and served back as the importer's own player ID were set to `Fail` by the importer's game and never
  built (`mod/game_offsets.md`, "Own objects served back"). Server was updated to serve imports under
  `collectionBuilderId` (`Name · collection`); not yet re-run live.
- **2026-11-22, live, two copies on one PC, rankings.** Empty `rw.ms` lists crashed both games (`ds.exe+0x3459890` reads
  10 medals unchecked). After padding `rw.ms` to ten zeros, a second live run with `rankings=on` crashed one game in the
  gateway JSON reader (`ds.exe+0x19e6000`, trailing value after outermost object closed). Result: `rankings` set to
  `off` by default in all presets pending investigation.

## Game-free test suites and mutants

What every suite of `make -C world test` checks, and its mutants by area:
[Testing, Server (`world/`)](../contributing/testing.md#server-world).

## Stand-in swarm tool (`coop-swarm`)

`mod/swarm.cpp` (`make -C mod build/coop-swarm` or `build/coop-swarm.exe`) runs `K` stand-in players in one process,
each with its own UDP socket and the mod's wire identity, to load a relay or surround a game copy without extra games:

```sh
coop-swarm --relay 127.0.0.1:8090 --count 20 --centre X Y Z --radius 15 [--mode broadcast] [--key TEXT]
           [--speed 1.6] [--area N] [--first-id 1001]
           [--seconds N] [--stop FILE] [--require-connected] [--replay FILE [--with-animation [--with-skeleton]]]
           [--names] [--signals] [--pings] [--gear [--weapon] [--cases N|MIN-MAX|varied [--case-items ID,...]]]
```

- `--centre` uses core axes (metres: `x`, `y` up, `z`).
- Broadcast is the only mode (`--mode broadcast` is accepted; `--mode pairs` is refused: it was removed in 0.3.5). The
  tool uses `core/broadcast_client.h`, posts names, and prints `live` (for example `SWARM done mode=broadcast online=8/8 near=56 live=56 accepted=4368`).
- Every 1 s line prints per-stand-in average traffic (`in`, `in_bytes`, `out`, `out_bytes`, `heard`), followed by a
  run-wide `SWARM traffic` summary. `--require-connected` exits `1` if any stand-in failed to connect.
- `--replay FILE` replays a `presence-*.jsonl` recording around the circle at recorded speeds (`walked=N` on final line;
  player `i` starts at `i/K` through the loop). `--with-animation` sends recorded animation controls and logs
  `animation_out`/`animation_in`/`animation_in_bytes`.
  `--with-skeleton` (with `--with-animation`) also sends each sample's recorded skeleton pose (a recording made with
  `partner_skeleton` on), so a game with `partner_skeleton` poses every stand-in's body as it would a player's: the crowd
  cost of skeletons. Hands, wheels and carts are still left out.
- Broadcast flags: `--names` prints each visible peer name (`SWARM name id=... "Sam 1001 · north"`); `--signals` cycles
  the first stand-in through down (6 s), caught (6 s) and calling (1.5 s) over 30 s with 80 % blood and 50 % stamina;
  `--pings` sends a ping every 2 s (`SWARM signal ...`, summary `SWARM signals sent=N got=N`); received bug marks print
  `SWARM mark id=... from=... name="..." mark=...`.
- Dressed (broadcast): `--gear` posts a gear set (backpack, the cuff on some), `--weapon` adds a weapon for a lab game
  with `others_weapon`, `--cases` posts 1..12 cases on the back (`varied`: 2..5; items from `--case-items`, default
  the small resins crate and the plain case), all chosen from the id; one `SWARM dressed ...` line per stand-in
  ([Dressed stand-ins](../reference/features/others.md#dressed-stand-ins-lab)).

## Performance and scale measurements

- **Broadcast vs pairs (8 stand-ins on a 10 m circle, loopback `coop-swarm`):** broadcast ~24.6 datagrams/s (11.7 kB/s)
  in and 22.2 datagrams/s (2.0 kB/s) out per player, versus ~160 datagrams/s (23 kB/s) each way in pairs mode.
- **Broadcast crowd (24 players in one place, 20 Hz presence + small animation, `broadcast_test.cpp`):** ~60
  datagrams/s and ~50 kB/s received per player (pairs would forward 460 presence + up to 460 animation datagrams/s).
- **Broadcast with thinning (`test_broadcast.py`, loopback, 16 near + 8 at 80 m, 600 B budget):** ~67 datagrams/s and
  ~32 kB/s per player.
- **Broadcast near cap (100 players in one place, 20 Hz presence):**
  - In memory (`broadcast_test.cpp`): `near_cap=16` -> 42 datagrams/s, 27 kB/s; uncapped (99) -> 162 datagrams/s,
    162 kB/s.
  - Over loopback (`test_broadcast.py`, 100 `coop-swarm` stand-ins): `near_cap=16` -> 40 datagrams/s, 25 kB/s; uncapped
    (99) -> 140 datagrams/s, 157 kB/s.
- **MULE steering (`broadcast_test.cpp` `steerBudget`, 10 players at one camp of 12 MULEs, 1 holder):** ~600 B/s to each
  other player alongside ~13 kB/s of presence frames.
- **Linked presence (`presence_test.cpp` and `test_presence.py`):**
  - 1 player near 1 peer: ~2.6 kB/s each way including animation, 2 Hz roster lists (~54 B/player) and `HELLO`s.
  - 30 animating players (uncapped ~51 kB/s) on a 35 kB/s budget: sent 36.5 kB/s over 4 s; nearest 10 received 78+/80
    updates each and farther 20 received 7–20 updates each.
  - 30 stand-ins on loopback with a 20000 B/s budget: 8, 23 and 21 kB/s across 5 s report windows (1 s burst allows up
    to 1.2x budget in a single window), with 4 remote stand-ins each shown 32 of 33 nearby players (`friends` `near_cap`).
- **In-process group stress (`make -C world swarm-test`, 2026-11-21):** 30 stand-in players, 180 simulated seconds
  (50 ms ticks, ~39,500 HTTP calls and ~120,000 relay datagrams in ~3 s; final `world.json` ~2.0 MB), racing hand-overs,
  lost cargo, shared lockers, signs/likes, supply events, pings/likes and 20 Hz presence, verifying world-file round
  trips and per-player caps. Budgets set to 3x the worst of 6 full runs (2 concurrent under `make -j2 swarm-measure` on
  a 16-CPU Linux machine at load average ~11):

| Metric | Worst measured | Enforced budget |
|---|---|---|
| HTTP call, mean CPU | 41.6 us | 125 us |
| Relay datagram, mean CPU | 6.34 us | 19 us |
| Relay tick, mean CPU | 4.86 us | 15 us |
| Peak resident memory | 61,976 KiB | 186,000 KiB |

  Dearest calls in a 30-player run: `addMissions` (~150 us batch), `createObject` and `supply` events (30–40 us); reads
  4–20 us. `make test` runs a short 10-player, 20 s check (`./build/swarm-test --players 10 --seconds 20`). Not covered
  by `swarm-test`: sockets/threads, linked servers, `identity=keys` sign-in and real games.

## Open checks and unknowns

Items from `world/README.md` that have not yet been verified in the real game:

- **Uploads & re-creates:** building through the game's own menus (initial upload check used `CreateConstruction` with
  its upload flag); whether a game deletes a local structure if `createObject` returns `403` (hard cap); re-create
  with an existing original-service ID live.
- **Curation & removals:** whether a game counts already-placed server objects against `findQpidObjects` counts; how a
  game handles an object disappearing from subsequent `findQpidObjects` answers (withdrawn with `go` or removed by
  owner); whether non-cairn structure kinds share cairns' 8–20 m spacing requirement.
- **Auto-pavers (roads):** live `devoteHighwayResources`/`getHighwayResources` share factor; whether a restarted game
  persists its last seen `n` or re-applies the whole total; whether enabling `share_roads` (retired 2026-12-07) alongside the
  server double-counted another player's materials.
- **Lost cargo:** whether the game sends `addMissions` for lost cargo (and which kinds), accepts server IDs, spawns
  others' lost cargo from `findMissions`, sends `setMissionProgress` on pick-up/delivery, and displays owner delivery
  notifications/likes.
- **Shared lockers:** whether the game sends `addMissions` on locker deposit (and with which `mt`/`omt`/`sid`), displays
  returned missions, which state a take sends, how `getOrderedMissions` and `TakeShared` likes behave, and whether
  supply counted items (`si`) carry data.
- **Wasted cargo:** which player actions trigger `putWastedBaggages` and for which `qid`s, whether the game realizes
  returned cases (`WastesRealizeNumMaxPerRequest`), coordinate units, subsequent `lgd` values, and whether pick-up sends
  `deleteWastedBaggages`.
- **Footpaths:** whether the game uploads `createRoad` with the inferred body, accepts the response, queries `ro`,
  fetches via `getRoadData` and renders other porters' footpaths.
- **Strand contracts:** whether the game's strand contract menu sends `setStrand` (and with server player IDs), when it
  polls `getRelationships` and displays `history`, whether `t` is seconds, and what fills `u` and `targetIds` (check
  with `--trace`).
- **Signs & ziplines:** handing signs (`t`) to a real game; live zipline network linking and level sync.
- **Relay & links:** `near_cap` and `show_others` live with real games; imported structures in a real game (including
  13-char remapped IDs for roads); whether the game's label renders the middle dot (`·`) and a full 32-byte builder
  name; world events, signals and fights across linked servers with real games.
- **Identity & collections:** a running game does sign in again after the 2-minute grace of its ticket (main server, 2026-12-23: refused four times, 30 s
  apart, until a new start); since then a ticket stays good while its player's game is in touch: to be seen with a real game;
  re-running live collection import to verify the importer's game builds structures served as `Name · collection`, places
  items using a neighbour's area/cell, and orients rotated ropes/bridges correctly.
- **Player statistics:** whether presence flags for vehicles and private rooms match `stats.cpp` in every game state so
  walked/driven totals match actual travel.
- **Rankings (live `--trace` probes required before enabling by default):**
  1. Investigate the live crash in `ds.exe+0x19e6000` with `rankings=on`.
  2. Read `RS+0xe4` and `RS+0x108` (`RS = *(image+0x7c0dd60)`) and UI text while serving fixed `r` (`0..12`) to confirm
     how the game renders `r` and `dr`.
  3. Confirm whether season `s`/`e` timestamps are seconds via `Ranking_Season_Format_text`.
  4. Capture `putRankingRecords` bodies after a race and firing range to confirm `c` (category) and score direction.
  5. Capture when `updateRankingRecords`, `deletePlayerRankingRecords` and `getPlayerRankingRecords` fire, and whether
     `rw.ms` or non-empty schedules unlock greyed menu entries (`Deactive_RankingInterval`, `RankingOutOfTermText`).
- **Live web dashboard:** live browser and two-game check verifying coordinate axes, 5 s stale expiry, structure levels
  and likes, events, chat, and live `map`/`chat`/`dashboard`/kick toggles.
- **Other group features (not yet run live):** proximity voice chat (WASAPI/Windows), travel to another player, voidout
  craters, shared delivery board, and native in-game rendering of player colours.
