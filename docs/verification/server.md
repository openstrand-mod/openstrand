# OpenStrand server verification

Game-free test suites, mutant inventories, performance measurements, live checks and open verification items for the
OpenStrand server (`coop-world`, `world/`). Moved from `world/README.md`. For contributors.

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

All checks below run in `make -C world test` (and their respective subtargets) on Linux without the game:

| Area | Test files | Mutants (must fail) |
|---|---|---|
| Core world, HTTP front & object own ID | `world_test.cpp`, `front_test.cpp`, `test_server.py` | Session, ownership, own-object echo, caps, like range, prefix (`FRONT_PREFIX`), bearer token; own-ID: `WORLD_ID_SHAPE`, `WORLD_ID_AGAIN`, `WORLD_ID_TAKEN`, `WORLD_ID_KEEP`, `WORLD_STRIP_STORE`, `WORLD_STRIP_SERVE`. |
| Per-address HTTP limits | `limits_test.cpp`, `test_limits.py` (includes `keygen` and `call`) | `GATE_BLOCK`, `GATE_CONNECTIONS`, `GATE_RATE`, `GATE_STRIKES`, `GATE_UNBOUNDED`, `GATE_DRIP`. |
| Server policy | `policy_test.cpp`, `test_server.py` | 18 mutants: `POLICY_PLAYERS`, `POLICY_BUILD_NOBODY`, `POLICY_BUILD_MEMBERS`, `POLICY_LIMIT`, `POLICY_ASK`, `POLICY_REVIEW`, `POLICY_PENDING_SERVED`, `POLICY_OFFER_NO_SERVED`, `POLICY_REMNANT_CHANGE`, `POLICY_REMNANT_LIKES`, `POLICY_PLAYER_ANY`, `POLICY_WITHDRAW_STAY_REMOVES`, `POLICY_WITHDRAW_GO_KEEPS`, `POLICY_REMOVE_PLAYER_OTHERS`, `POLICY_EXPORT_PENDING`, `POLICY_SAVE_LOST`, `POLICY_HELD_SERVED`, `POLICY_HELD_RELEASE`. |
| Object curation | `curate_test.cpp`, `test_server.py` | 9 mutants: `CURATE_OWN`, `CURATE_UNSHARED`, `CURATE_ORDER`, `CURATE_COUNTS`, `CURATE_UNSTABLE`, `CURATE_BUILDER_CAP`, `CURATE_SPREAD`, `CURATE_SAVE_LOST`, `CURATE_UNBOUNDED`. |
| Roads paved together | `highway_test.cpp`, `test_server.py` | 12 mutants: `HIGHWAY_OWN`, `HIGHWAY_ASKED`, `HIGHWAY_RANGE`, `HIGHWAY_WHOLE`, `HIGHWAY_KEYS`, `HIGHWAY_CHOICE`, `HIGHWAY_REVIEW`, `HIGHWAY_BUILD`, `HIGHWAY_LIKES`, `HIGHWAY_WITHDRAW`, `HIGHWAY_REMOVE`, `HIGHWAY_SAVE_LOST`. |
| Lost cargo | `lostcargo_test.cpp` | 28 mutants (including 2 for mission-kind split with shared lockers). |
| Shared lockers | `lockers_test.cpp` | 11 mutants: `LOCKERS_OWN`, `LOCKERS_TAKEN`, `LOCKERS_PLACE`, `LOCKERS_PER_PLACE`, `LOCKERS_SECOND_TAKE`, `LOCKERS_LIKE_TWICE`, `LOCKERS_LIKE_SELF`, `LOCKERS_DELETE_ANY`, `LOCKERS_FOREVER`, `LOCKERS_RULE`, `LOCKERS_SAVE_LOST`. |
| Wasted cargo | `wasted_test.cpp` | 12 mutants: `WASTED_PARSE`, `WASTED_OWN`, `WASTED_AREA`, `WASTED_SINCE`, `WASTED_FOREVER`, `WASTED_UNLIMITED`, `WASTED_RULE`, `WASTED_DELETE_UID`, `WASTED_DELETE_HIDDEN`, `WASTED_SAVE_LOST`, `WASTED_WITHDRAW`, `WASTED_REMOVE`. |
| Footpaths | `footpaths_test.cpp`, `test_server.py` | 14 mutants. |
| Strand contracts | `contracts_test.cpp`, `test_contracts.py` | 12 mutants: `CONTRACTS_DEL`, `CONTRACTS_SELF`, `CONTRACTS_UNKNOWN`, `CONTRACTS_CAP`, `CONTRACTS_SAVE_LOST`, `CONTRACTS_REMOVE`, `CONTRACTS_CURATE`, `CONTRACTS_LOCKERS`, `CONTRACTS_LOST`, `CONTRACTS_USERS`, `CONTRACTS_RULE`, `CONTRACTS_OTHERS_LIST`. |
| Launcher API & friends | `api_test.cpp`, `test_server.py` | 10 mutants: `API_METHOD`, `API_KEY`, `API_STRICT`, `API_CHOICES_MEMBER`, `API_CHOICES_ROOM`, `API_ALL_IMPLIED`, `API_MINE_OTHERS`, `API_MINE_IMPORTS`, `FRIENDS_SAVE_LOST`, `CURATE_FRIENDS_NONE` (plus `FRONT_PREFIX`). |
| Notices (`.../coop/notices`) | `notices_test.cpp`, `keys_test.cpp`, `test_server.py` | 11 mutants: `NOTICES_OTHERS`, `NOTICES_IMPORTS`, `NOTICES_TOKEN_TICKET`, `NOTICES_EXPIRY`, `NOTICES_STAMP`, `NOTICES_SINCE`, `NOTICES_KEPT_WHY`, `NOTICES_EPOCH`, `NOTICES_SAVE`, `TICKET_REPLACE`, `NOTICES_OFFER_OLD` (plus `API_UNSIGNED`, `API_SIGNER_PLAYER`). |
| Identity keys & signing | `identity_test.cpp` (RFC 8032 vectors), `keys_test.cpp`, `../launcher/test_identity.py` | `identity_test.cpp`: 7 mutants (`SIGN_NO_VERIFY`, `SIGN_REPLAY`, `SIGN_WINDOW`, `SIGN_BODY`, `SIGN_TARGET`, `SIGN_SERVER`, `SIGN_NONCE_CAP`). `keys_test.cpp`: 14 mutants (`IDENTITY_NAME_SIGN_IN`, `IDENTITY_KEY_NAME`, `IDENTITY_OLD_SESSION`, `TICKET_EXPIRY`, `TICKET_REUSE`, `TICKET_REPLACE`, `RELAY_TOKEN_ID`, `RELAY_TOKEN_GROUP_KEY`, `RELAY_TOKEN_EXPIRY`, `RELAY_ADMIT`, `API_UNSIGNED`, `API_SIGNER_PLAYER`, `API_OWNER`, `API_FRIENDS_ANY`, plus `TICKET_NAME`, `TICKET_STEAM_NAME`, `FRIENDS_SAVE_LOST`). |
| Kick and ban | `ban_test.cpp`, `keys_test.cpp` | 8 mutants: `BAN_PASS`, `BAN_SIGN_IN`, `BAN_SAVE_LOST`, `BAN_KEEP_SESSION`, `BAN_KEEP_PASSES`, `BAN_API`, `BAN_RELAY_KEEP`, `RELAY_EVICT`. |
| Builder names | `names_test.cpp`, `test_names.py`, `keys_test.cpp` | 3 mutants: `LOOKUP_HOME_MISSING`, `LOOKUP_LOCAL_SUFFIX`, `LOOKUP_CUT`. |
| OpenStrand link (objects) | `link_test.cpp`, `front_test.cpp`, `test_link.py` | 18 mutants: `LINK_KEEP_ID`, `LINK_DUPLICATE`, `LINK_PASS_IMPORTED`, `LINK_ECHO`, `LINK_IMPORT_OWN`, `LINK_IMPORT_OWNER`, `LINK_FILTER_TYPE`, `LINK_FILTER_OWNER`, `LINK_FILTER_AREA`, `LINK_FILTER_AGE`, `LINK_NO_PRUNE`, `LINK_FORGET_ANY`, `LINK_CAP`, `LINK_SIZE`, `LINK_STRICT`, `LINK_LIKES`, `LINK_VERSION`, `FRONT_LINK_KEY`. |
| Relay (pairs) | `relay_test.cpp` (100 players, 30 % loss), `test_relay.py` | 14 mutants: `RELAY_NO_TOKEN`, `RELAY_REBIND`, `RELAY_ANY_SOURCE`, `RELAY_FORWARD_FAR`, `RELAY_SOURCE_ID`, `RELAY_NO_HYSTERESIS`, `RELAY_AREA`, `RELAY_NO_POSITION`, `RELAY_NO_TIMEOUT`, `RELAY_NO_LEAVE`, `RELAY_NO_RATE`, `RELAY_PLAYER_CAP`, `RELAY_HELLO_STALE`, `RELAY_ROSTER_ONCE`. |
| Relay (broadcast, near cap, marks, signals, scans, steer, race) | `broadcast_test.cpp`, `test_broadcast.py` | Broadcast/cap/marks/signals: `RELAY_BCAST_MODE`, `RELAY_BCAST_BUILD`, `RELAY_BCAST_SPOOF`, `RELAY_BCAST_ORDER`, `RELAY_BCAST_STAMP`, `RELAY_BCAST_ANIMATION_FAR`, `RELAY_BCAST_TELEPORT`, `RELAY_BCAST_INTEREST`, `RELAY_BCAST_ROSE`, `RELAY_BCAST_BUDGET`, `RELAY_BCAST_ENTER_STATE`, `RELAY_BCAST_STATE_OLD`, `RELAY_BCAST_FETCH_FAR`, `RELAY_NEAR_CAP`, `RELAY_NEAR_NEAREST`, `RELAY_NEAR_HYSTERESIS`, `RELAY_NEAR_HIDDEN`, `RELAY_NEAR_FRIENDS_FIRST`, `RELAY_SHOW_FRIENDS`, `RELAY_SHOW_NOBODY`, `RELAY_SHOW_HELLO_FIRST`, `RELAY_MARK_FAR`, `RELAY_MARK_HIDDEN`, `RELAY_MARK_RATE`, `RELAY_MARK_ANY_SOURCE`, `RELAY_SPOT_YAW`, `RELAY_SIGNAL_RATE`, `RELAY_SIGNAL_REACH`, `RELAY_SIGNAL_HIDDEN`, `RELAY_SIGNAL_LIKE_ANY`, `RELAY_RESCUE_REACH`, `RELAY_SCAN_LIKE`, `RELAY_STEER_RULE`, `RELAY_STEER_RATE`, `RELAY_STEER_REACH`, `RELAY_STEER_HIDDEN`, `RELAY_RACE_EVERY`, `RELAY_RACE_REACH`, `BCAST_CLIENT_RACE_OWN`. |
| Fight channel & link fights | `fight_test.cpp`, `fight_link_test.cpp`, `../mod/fights_test.cpp`, `../mod/test_fights.py`, `../mod/test_fights_group.py` | `fight_test.cpp`: 10 mutants (`RELAY_FIGHT_REACH`, `RELAY_FIGHT_OWNER_GONE`, `RELAY_FIGHT_ONE_ROLE`, `RELAY_FIGHT_CAP`, `RELAY_FIGHT_STATE_ANY`, `RELAY_FIGHT_UNJOINED`, `RELAY_FIGHT_SOURCE`, `RELAY_FIGHT_VISITOR_STATE`, `RELAY_FIGHT_SILENT`, `RELAY_BCAST_SPOOF`). `fight_link_test.cpp`: `LINK_FIGHT_SEND_OFF`, `LINK_FIGHT_TAKE_OFF`, `LINK_FIGHT_SOURCE`, `LINK_FIGHT_DEMOTE`, `LINK_FIGHT_RETRY`, `LINK_FIGHT_CLOSE`, `RELAY_FIGHT_HANDOFF`, `RELAY_FIGHT_TWO_OWNERS`. |
| Link presence | `presence_test.cpp`, `test_presence.py` | 14 mutants: `LINK_PRESENCE_MAC`, `LINK_PRESENCE_REPLAY`, `LINK_PRESENCE_REMAP`, `LINK_PRESENCE_LOCAL_FIRST`, `LINK_PRESENCE_STATE_ANY`, `LINK_PRESENCE_BUILD`, `LINK_PRESENCE_NAME`, `LINK_PRESENCE_INTEREST`, `LINK_PRESENCE_BUDGET`, `LINK_PRESENCE_TIMEOUT`, `LINK_PRESENCE_GONE`, `LINK_PRESENCE_REEXPORT`, `LINK_PRESENCE_CLOCK`, `RELAY_NEAR_LINKED`. |
| Link events & link signals | `link_events_test.cpp`, `link_signals_test.cpp`, `test_link_events.py` | Events: `LINK_EVENTS_EXPORT`, `LINK_EVENTS_IMPORT`, `LINK_EVENTS_POLICY_OUT`, `LINK_EVENTS_POLICY_IN`, `LINK_EVENTS_OBJECT_OUT`, `LINK_EVENTS_OBJECT_IN`, `LINK_EVENTS_AUTHORITY`, `LINK_EVENTS_LEADER`, `LINK_EVENTS_TIMEOUT`, `LINK_EVENTS_ATOMIC`, `LINK_EVENTS_PEER`. Signals: `LINK_SIGNAL_SEND_OFF`, `LINK_SIGNAL_TAKE_OFF`, `LINK_SIGNAL_SOURCE`, `LINK_SIGNAL_RATE`, `LINK_SIGNAL_REACH`, `LINK_SIGNAL_HIDDEN`, `LINK_SIGNAL_LIKE_ANY`, `LINK_SCAN_ACROSS`. |
| Map & pins | `map_test.cpp`, `pins_test.cpp` | Map: `MAP_TOKEN`, `MAP_OFF`, `MAP_STALE`, `MAP_SELF`, `MAP_CHOICE`, `MAP_AREA`, `MAP_NEAREST`. Pins: `PINS_TOKEN`, `PINS_OFF`, `PINS_OWN`, `PINS_STALE`, `PINS_CHOICE`, `PINS_AREA`, `PINS_NEAREST`, `PINS_PLACE`, `PINS_RATE`, `PINS_KICK`. |
| Server-world tagging | `serverworld_test.cpp` | 7 mutants: `WORLD_ID_UNTAGGED`, `COLLECTION_ID_UNTAGGED`, `WORLD_NO_HAND_BACK`, `WORLD_BACK_AS_OWN`, `WORLDIDS_TOKEN`, `WORLDIDS_ALL`, `WORLDIDS_UNSERVED`. |
| Live built, social likes & signs | `built_test.cpp`, `structure_social_test.cpp`, `signs_test.cpp` | Built: `BUILT_TOKEN`, `BUILT_OWN`, `BUILT_SINCE`, `BUILT_UNSERVED`, `BUILT_GONE`. Social: `SOCIAL_NAME`, `SOCIAL_STAMP`, `SOCIAL_CURSOR`. Signs: `SIGNS_TOKEN`, `SIGNS_SINCE`, `SIGNS_KINDS`, `SIGNS_OWN`, `SIGNS_UNSERVED`, `SIGNS_LIKES_UNSHOWN`, `SIGNS_LIKE_UNLISTED`. |
| World events, orders, supply, wear, voidouts, cargo | `built_test.cpp`, `voidouts_test.cpp` | Events: `EVENTS_OFF`, `EVENTS_UNLIMITED`, `EVENTS_TOKEN`, `EVENTS_OWN`, `EVENTS_FOREVER`, `EVENTS_REPLAY_HOUR`, `EVENTS_PARTY`, `EVENTS_LEADER`, `EVENTS_ORDERS_RULE`, `EVENTS_SUPPLY_RULE`, `EVENTS_SUPPLY_UNLIMITED`, `SUPPLY_SAVE_LOST`, `EVENTS_WEAR_RULE`, `EVENTS_WEAR_DATA`, `EVENTS_WEAR_UNLIMITED`, `EVENTS_WEAR_STALE`, `EVENTS_WEAR_BUILDER`, `EVENTS_WEAR_AUTHORITY`. Voidouts: `VOIDOUT_PAYLOAD`, `VOIDOUT_EXPIRES`, `VOIDOUT_SAVE`, `VOIDOUT_PAGE`. Cargo: `CARGO_FOREVER`, `CARGO_OFF`, `CARGO_UNLIMITED`, `CARGO_TOKEN`, `CARGO_OWN`, `CARGO_SAVE_LOST`. |
| Vehicles, hand-overs & deliveries together | `vehicles_test.cpp`, `handover_test.cpp`, `together_test.cpp` | Vehicles: `VEHICLES_FOREVER`, `VEHICLES_OFF`, `VEHICLES_BACK_ANYONE`, `VEHICLES_TAKE_OWN`, `VEHICLES_UNLIMITED`, `VEHICLES_TOKEN`, `VEHICLES_OWN`, `VEHICLES_SAVE_LOST`. Hand-over/loads: `HANDOVER_TWICE`, `HANDOVER_WITHDRAW_LATE`, `HANDOVER_NOT_YOURS`, `HANDOVER_FAR`, `HANDOVER_VOID_RELEASE`, `HANDOVER_FOREVER`, `HANDOVER_SAVE_LOST`, `HANDOVER_OFF`, `HANDOVER_TOKEN`, `HANDOVER_OWN`, `HANDOVER_REF`, `LOAD_ANYONE`, `LOAD_TWICE`, `LOAD_FAR`, `LOAD_OFF`. Together: `TOGETHER_FAR`, `TOGETHER_TWICE`, `TOGETHER_RULE`, `TOGETHER_TOKEN`, `TOGETHER_SELF`, `TOGETHER_AWAY`, `TOGETHER_OTHERS`, `TOGETHER_FOREVER`, `TOGETHER_SAVE_LOST`, `TOGETHER_UNLIMITED`. |
| Challenges & collections | `challenges_test.cpp`, `test_challenges.py`, `collection_test.cpp` (sanitizers + fuzzer), `collections_test.cpp`, `test_collections.py` | Challenges: 6 mutants (`CHALLENGE_LIMITS`, `CHALLENGE_SAME`, `CHALLENGE_VERIFY`, `CHALLENGE_BEST`, `CHALLENGE_UNSIGNED`, `CHALLENGE_POLICY`). Collections: 22 mutants (listed in [COLLECTIONS.md](../COLLECTIONS.md)) plus `MUTANT_COLLECTION_CREATOR_SELF`. |
| Statistics, rankings & dashboard | `stats_test.cpp`, `broadcast_test.cpp`, `../core/tests/broadcast.cpp`, `rankings_test.cpp`, `test_rankings.py`, `dashboard_test.cpp`, `test_dashboard.py`, `test_dashboard_ui.js` (Node) | Stats: `STATS_TOKEN`, `STATS_PRIVACY`, `STATS_REPLAY`, `STATS_SATURATE`, `STATS_TRAVEL_GAP`, `STATS_TELEPORT`, `STATS_SAVE`, `STATS_RELAY_HOOK`, `STATS_RELAY_LIKE`, `BCAST_STATS_ALONE`. Rankings: `RANKING_SEASON`, `RANKING_BEST`, `RANKING_ORDER`, `RANKING_OWN`, `RANKING_SAVE`, `RANKING_POLICY`, `RANKING_NAMES`, `RANKING_MEDALS_EMPTY`. Dashboard: access/privacy mutants in `test_mutants.py`. |
| Voice, travel, board, colours, ziplines, fast timers, swarm | `voice_test.cpp`, `test_voice.py`, `travel_test.cpp`, `test_travel.py`, `board_test.cpp`, `colours_test.cpp`, `ziplines_test.cpp`, `../mod/test_ziplines_world.py`, `fast_timers_test.cpp`, `swarm_test.cpp` | Voice: 10 mutants (`VOICE_RADIUS`, `VOICE_ECHO`, `VOICE_STALE`, `VOICE_AUTH`, `VOICE_RATE`, `VOICE_HIDDEN`, `VOICE_POLICY`, `VOICE_POSITION`, `VOICE_EPOCH`, `VOICE_ENDPOINT`). Travel: 8 mutants (`TRAVEL_TOKEN`, `TRAVEL_POLICY`, `TRAVEL_FRESH`, `TRAVEL_STATE`, `TRAVEL_AREA`, `TRAVEL_FRIENDS`, `TRAVEL_COOLDOWN`, `TRAVEL_KEYS_OFF`). Board: 4 mutants (`BOARD_OTHERS`, `BOARD_OFF`, `BOARD_FOREVER`, `BOARD_TOKEN`). Colours: 6 mutants (`COLOURS_JOIN`, `COLOURS_CHOICE`, `COLOURS_SAVE`, `COLOURS_TOKEN`, `COLOURS_STALE`, `COLOURS_UNIQUE`). Fast timers: `WORLD_FAST_TIMERS_DEFAULT_ON`. Swarm: `LOCKERS_SECOND_TAKE`, `HANDOVER_TWICE`. |

## Stand-in swarm tool (`coop-swarm`)

`mod/swarm.cpp` (`make -C mod build/coop-swarm` or `build/coop-swarm.exe`) runs `K` stand-in players in one process,
each with its own UDP socket and the mod's wire identity, to load a relay or surround a game copy without extra games:

```sh
coop-swarm --relay 127.0.0.1:8090 --count 20 --centre X Y Z --radius 15 [--mode pairs|broadcast] [--key TEXT]
           [--session N] [--speed 1.6] [--area N] [--first-id 1001] [--only ID] [--role auto|host|client]
           [--seconds N] [--stop FILE] [--require-connected] [--replay FILE [--with-animation]]
           [--names] [--signals] [--pings]
```

- `--centre` uses core axes (metres: `x`, `y` up, `z`). `--session` defaults to `1` (pairs only; lower ID is host
  unless `--role` overrides). `--only ID` restricts pairs sessions to one player (avoiding `K*(K-1)` sessions).
- `--mode broadcast` uses `core/broadcast_client.h`, posts names, refuses `--session`/`--only`/`--role`, and prints
  `live` instead of `connected` (for example `SWARM done mode=broadcast online=8/8 near=56 live=56 accepted=4368`).
- Every 1 s line prints per-stand-in average traffic (`in`, `in_bytes`, `out`, `out_bytes`, `heard`), followed by a
  run-wide `SWARM traffic` summary. `--require-connected` exits `1` if any stand-in failed to connect.
- `--replay FILE` replays a `presence-*.jsonl` recording around the circle at recorded speeds (`walked=N` on final line;
  player `i` starts at `i/K` through the loop). `--with-animation` sends recorded animation controls and logs
  `animation_out`/`animation_in`/`animation_in_bytes`.
- Broadcast flags: `--names` prints each visible peer name (`SWARM name id=... "Sam 1001 · north"`); `--signals` cycles
  the first stand-in through down (6 s), caught (6 s) and calling (1.5 s) over 30 s with 80 % blood and 50 % stamina;
  `--pings` sends a ping every 2 s (`SWARM signal ...`, summary `SWARM signals sent=N got=N`); received bug marks print
  `SWARM mark id=... from=... name="..." mark=...`.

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
  persists its last seen `n` or re-applies the whole total; whether enabling two-player `share_roads` alongside the
  server double-counts a partner's materials.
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
- **Identity & collections:** whether a running game ever re-signs in after the 2-minute sign-in ticket grace window;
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
