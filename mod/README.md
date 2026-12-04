# The mod (`mod/`)

The mod library `mod.dll` that OpenStrand loads into DEATH STRANDING DIRECTOR'S CUT (PC), its tests and its research
tools. For contributors. The repository contains no game files. What the mod does, feature by feature, is in
[docs/reference/features/](../docs/reference/features/); its configuration keys are in
[docs/reference/configuration.md](../docs/reference/configuration.md).

- [Layout](#layout)
- [Build and test](#build-and-test)
- [Documents](#documents)
- [Where the former sections of this file went](#where-the-former-sections-of-this-file-went)

## Layout

| Files | What they hold |
|---|---|
| `mod.h`, `mod.cpp` | The C ABI (`mod_init`, `mod_tick`, `mod_shutdown`, `mod_status`, `mod_last_error`) and process globals |
| `runtime.h`, `mod_runtime_*.cpp` | The private runtime declaration and feature groups: spawners, registry, presence, social features, interface, events, replay, network and ticking |
| `config.h`, `config.cpp` | The `mod.json` parser and its rules |
| `providers.*`, `pose.*`, `discovery*`, `signature.h`, `game_thread.*`, `timing.h` | Reading the game: signatures, the local pose, the game-thread hook, timing |
| `double.*`, `puppet.*`, `body.*`, `others.*`, `crowd.*`, `gear.*`, `outfit.*`, `nametag.*`, `controls.*`, `bodylod.*`, `death_pose.*` | The bodies of the partner and of other players |
| `cargo*`, `caseledger.*`, `carry_*`, `structures.*`, `received.*`, `livebuild.*`, `roads.*`, `roadshare.*`, `enemies.*`, `bts.*`, `group*.*`, `storyboss.*`, `fights.*` | The shared world: cargo, structures, roads, enemies, bosses and the group-play features |
| `vehicle.*`, `ride.*`, `passenger.*`, `carts.*`, `othervehicles.*`, `parked.*`, `vehiclebody.*`, `vehicleload.*` | Vehicles and floating carriers |
| `ui.*`, `dialog.*`, `help.*`, `serverinfo.*`, `chat.*`, `quickchat.*`, `notice.*`, `hudmarkers.*`, `mapicons.*`, `marker.*`, `debugmenu.*`, `roster.*`, `spectate.*`, `photo_mode.*` | What the player sees and presses: pages, chat, notices, markers, the debug menu, watching |
| `hudrow.*`, `handprompt.*`, `promptlab.*` | Native action-HUD rows and their checked hooks, the next H hand-over action, and the lab verbs using the same presentation module |
| `online.*`, `strand_notices.*`, `offer_strand.*`, `own_strand.*`, `serverworld.*`, `lostcargo.*` | The game's sign-in to the players' own server and what is built on it |
| `commands.*`, `reload.h`, `fast_timers.h` | Per-process test commands, the test-only hot reload, the test timers |
| `hotload*`, `modfeat_abi.h`, `modfeat.cpp` | Hot reload of feature code in a running lab game: the resident loader with its patch and hand-over tables, the module ABI with the resident's services, and the reloadable feature module (`build/modfeat.dll`: the `feat` lab verbs, the lent spawn registry and boss Director, `unitcensus`) ([design](../docs/design/hot-reload.md)) |
| `spawnfront.*`, `spawnwire.*`, `trapwants.*` | The spawn registry's front door across a hot reload: the resident lends the registry to the feature module and takes it back, its wire form, and the boss options' policy both sides answer ([design](../docs/design/hot-reload.md#the-spawn-registry-across-a-reload)) |
| `bossfront.*`, `bossplace.*` | The catcher bosses' Director across a hot reload (lent with the registry, its executor the resident's), and the registry's boss family on the Director (a group's trap options as its placement), shared by the resident and the module ([design](../docs/design/hot-reload.md#the-spawn-registry-across-a-reload)) |
| `jobs.*`, `storyjobs.inc`, `jobaction.*`, `jobrunner.*`, `jobclient.*`, `jobboard.*`, `jobeditor.*` | Jobs: the format and runner (shared with the server), the story catalogue, actions and their gates, the glue, the server client, the job board page, Strandbox |
| `spawnreg.*`, `spawnkinds.h` | The spawn registry: every boss and enemy placed at will through one front door (`spawn`, `spawned`, `despawn`), its kinds table (read by the job format and Strandbox), streamed loads with pools on demand, per-group release, a world change forgotten ([reference](../docs/reference/features/spawn-registry.md)) |
| `bodypool.*` | A unit's pool of bodies: a Higgs, Cliff or WW1 machine the mod makes never takes a body another actor of its unit had (free ones destroyed, pending ones waited for; [research](game_offsets.md#a-units-pool-of-bodies-bodypool)) |
| `mstate.*`, `mstate_glue.inc` | The spawn registry's groups as machine-readable rows for a live test matrix (`mstate`, `mreset`; lab only): the format and bookkeeping (pure), declarations included in `runtime.h`, and reads in `mod_runtime_registry.cpp` |
| `muleat.*` | Direct MULE and Demens resource streaming, private pools and owned locators (`muleat`, `mulecensus`, release/drop); typed API for jobs |
| `spawners.*`, `bossstate.*` | Open-world spawners: catcher fights at a point or anywhere, MULE reinforcements, replay-independent boss diagnostics (lab commands and job traps) |
| `patrolpath.*` | Mod-owned `DSPatrolPath` registration on the game heap, runtime path switching (`MsgDSSetPatrolPath`), safe ordered teardown and `mstate` patrol readback (lab-gated) |
| `godmode.*` | Lab invulnerability for showcase screenshots: the game's own no-damage flags and god mode held on the porter, catches ended (`godmode on/off`, `lab_godmode`) |
| `writewatch.*` | The lab write watch: hardware data and execute breakpoints on every game thread, a vectored handler counting each (RIP, caller), address helpers (`watch`, `watchreport`; [research](../research/write-watch.md)) |
| `btareas.*` | Ordinary BTs in the open world: inventory (`btinv`), rain over a point that wakes a BT area (`btarea`, `btarea_drop`), single gazers and jellyfish (`btat`, `btrelease`); typed API (`btareas::Holder`) for jobs and the Strandbox |
| `arenaplan.*`, `arenaload.*`, `arenakinds.*`, `bosstrap.*` | A boss arena loaded where the player is (lab commands), the catcher kinds it knows (titan and whale loadable; octopus, quad and ghost refused until their arena files are known; read-only `catcherloc`), and the driver that runs a job's titan or whale trap through it |
| `identity.h`, `build_id.py` | The source identity (generated: run `python3 mod/build_id.py --write` after deliberate source changes) |
| `mod_probe.cpp`, `partner*.cpp`, `swarm.cpp` | The standalone probe and the stand-in programs `coop-partner` and `coop-swarm` |
| `*_test.cpp`, `unit.cpp`, `test_*.py`, `mutants.py`, `build_fight_fakes.py` | Game-free tests and their mutants |
| `find_signatures.py`, `generate_discovery_signatures.py`, `find_*.py`, `read_actor_resources.py`, `analyse_*.py`, `probe_*.py` | Research and analysis tools |
| `game_offsets.md` | The game research record: addresses, layouts and evidence for build 13300582 |

### Case ledger core

`caseledger.*` is the mod's side of the case ledger (design: [docs/design/case-ledger.md](../docs/design/case-ledger.md), phase 2):
the game-free core of cargo sharing in group play (it replaced the earlier `groupcargo` Plan, now removed). Each tick it takes the cargo records, the porter's
place and area, whether the cargo menu is open, the account and the server's answers, and returns the requests to send
(make, reserve, release, take, put, give, deliver, lose, gone, life, hello) and the game actions to carry out (create on
the ground, add to the porter, delete a record, move, set life, initialise amount, veto a pick-up). It keeps the map of
record slot handle to
case id, reserves a case when the porter is within 4 m, reports a pick-up at once (or when the cargo menu closes with the
case still carried; the 0.5 m walk only when the menu state is unknown), removes the loser's copy on a 409 and says who has
the case, never reports back what it made itself, and sends `hello` after the start and after a load with nothing else
reported until the answer is applied. `make -C mod caseledger-test` runs its tests and its mutants.

The core distinguishes the porter (Player carrier 1, hands included), vehicle (Truck 3 or Bike 4), cart (2), and
shelf (TerminalShelf 14 or location 9). Private-room storage (17) is a shelf with carrier `private-room`.
A move into storage sends `put` with the holder's account and a carrier name; a move back sends `take`.
Vehicle/cart carrier names are record `+0x84` as decimal text, stable within the same game across loads.
The facility id is unknown from the record alone, so terminal shelves use `locker`. Hello lists stored records too
and preserves their place. Other holders' storage has no local copy, and the core never creates storage records.
The fake-world commands `vehicle HASH [TYPE ID]`, `shelf HASH` and `back HASH` exercise these paths;
`test_cases_group.py` covers vehicle and shelf moves, reload and a truck-as-porter mutant. Live storage behavior is unknown.

It is wired into the runtime as `case_ledger` (on by default in group play, `"case_ledger":false` switches it off and then no cargo is shared; the retired `group_cargo` is accepted and ignored):
`casecourier.*` is the one thread that posts the core's requests in order and reads `/coop/cases` at the feed's pace
(answers handed back as tag, status and body); `mod_runtime_cases.cpp` (`tickCaseLedger`) reads the records every 250 ms,
swaps the axes (the core and the server use the wire's, the game's records z up), carries out the actions with the existing
cargo calls (create, add to the porter, delete), and logs `CASES ...` lines. Veto sets the record's `+0x204` bit 31 (only the record
that still has the case's handle). SetLife writes the case and contents condition at `+0x30/+0x34`; it is enabled by
default in the core. The holder's game supplies condition through the batched `life` operation; the ledger's condition
is applied to ground copies, never repeatedly restored onto the holder's carried record. When a created or added record
is matched to its case, SetAmount writes a positive initial amount at `+0x100` once; 0 keeps the item's default.
These writes check the manager's vtable, record handle and in-use pointer on the game thread. Move places a lying copy where the ledger says
with the game's own call (2cb2e00, research H7b), keeping its rotation. Status JSON `group_cases.setlife` and `setamount` count successful writes.
The porter's account is learned from the server's answers (a make's
owner, a take's holder, a reserve's lease, a hello's kept case). `test_cases_group.py` (`make -C mod pytest-cases_group`) runs
two fake games on a real server; its mutants are `build/fake-cases-no-delete.so` (`MOD_MUTANT_CASES_WIRE_NO_DELETE`) and
`build/fake-cases-no-veto.so` (`MOD_MUTANT_CASES_WIRE_NO_VETO`), plus `build/fake-cases-no-life.so`
(`MOD_MUTANT_CASES_WIRE_NO_LIFE`) and `build/fake-cases-no-amount.so` (`MOD_MUTANT_CASES_WIRE_NO_AMOUNT`).
The condition property damages Ann's carried case and checks Bob's copy after she sets it down; the amount property
checks a material amount of 25 through creation on the ground and addition to a porter's load. Also `build/fake-cases-no-give.so` (`MOD_MUTANT_CASES_WIRE_NO_GIVE`) and
`build/fake-cases-no-lose.so` (`MOD_MUTANT_CASES_WIRE_NO_LOSE`). With `group_handover` too, H on a ledger case calls
`caseHandOver` (`mod_runtime_cases.cpp`): the core's `give` goes to the nearest player (his relay id as `to_relay`; the server
resolves the account) and the Desk is not used for that case; `caseLoseWatch` tells the core (`Core::lost`) that a carried case
was freed while the porter was down, otherwise a vanished carried case is `gone`. The feed says the caller's account (`me`), so a
porter who has only been given cases knows it. Also `build/fake-cases-no-arrive.so`
(`MOD_MUTANT_CASES_WIRE_NO_ARRIVE`); its properties include `story_take`, `story_down` and `story_deliver`.

Story units: the units of an order under way are one case each for the group, named `u<mission>.<unit>` and matched by
mission and unit, never by hash. The runtime hands the core the missions with an open row (per mission the units delivered
here and the destination, from `storycases`); an unknown unit on the back is made for the porter, a unit held by another,
on the ground elsewhere or delivered loses this game's copy, a ground unit with no local copy is created (carrying its
tag), a row that turns delivered here delivers the case, and a unit the group delivered gets an *arrived copy* at this
game's destination (`Action::Arrive`: within 60 m of it and while the row is open, never reported to the ledger). `storycases` is only the tracker of the orders under way and the home of the finish policies and readiness announcements (the casehold, hand-in and journal transport and `story_take_cases`, `story_last_case` and `story_delivered_cargo` were removed; the mod accepts those keys and ignores them). `share_story_cases` follows `group_orders` by default so the units are kept. Core mutants: `CASELEDGER_UNIT_BY_HASH`, `CASELEDGER_UNIT_DELIVERED_KEPT`, `CASELEDGER_ARRIVED_REPORTED`.

## Build and test

```sh
make -C mod -j3 all     # mod.dll, the probe and the stand-ins (MinGW cross build)
make -C mod -j3 test    # the game-free suites and their mutants
python3 mod/build_id.py --write
```

The test tools, the sandbox, the Windows verifier and the live test commands are described in
[docs/contributing/testing.md](../docs/contributing/testing.md).

The runtime is split for build time: an edit recompiles one part of the mod (about 8 s) instead of all of the old
`mod.cpp` (about 30 s), and each fake-world mutant only the part that holds its macro. Edit the `mod_runtime_*.cpp`
part that holds a member, and its declaration in `runtime.h`. To bring a branch made before the split up to date, run
`python3 tools/split_mod.py --source mod/mod.cpp --output mod` from the repository root. It reads that branch's
class fragments too, preserves member bodies, and prints the member groups and line counts. Bring over the
`SRC`/`HEADERS` additions in `Makefile` and the runtime file list in `build_id.py`, then regenerate `identity.h`.
`--check` compares generated files with the output directory; its input must still be the unsplit source and
fragments. `python3 -B tools/test_split_mod.py` checks extraction and reapplication to a member edit.

## Documents

| Document | Contents |
|---|---|
| [docs/contributing/architecture.md](../docs/contributing/architecture.md) | The mod library, its transport, the proxy loading it, the source identity |
| [docs/reference/configuration.md](../docs/reference/configuration.md) | Every `mod.json` key, its default and feature; the rules checked when it is read |
| [docs/contributing/testing.md](../docs/contributing/testing.md) | Hot reload, the sandbox, the Windows verifier, `coop-swarm`, `coop-partner`, many bodies, live test commands |
| [docs/reference/features/](../docs/reference/features/) | One design document per feature; the legacy two-player link in [two-player-link.md](../docs/reference/features/two-player-link.md) |
| [game_offsets.md](game_offsets.md) | The game research record |
| [docs/verification/mod.md](../docs/verification/mod.md) | Dated evidence moved from this file |

## Where the former sections of this file went

Source comments cite this file's former section titles (`README "Test mode"`). Each title is listed here with its new
place; the old links to this file's sections still arrive here.

| Former section | Now in |
|---|---|
| <a id="design-a-in-process-skeleton-private-game-free-milestone"></a>Design A in-process skeleton | [The mod library (`mod.dll`)](../docs/contributing/architecture.md#the-mod-library-moddll) |
| <a id="hot-reload-test-only"></a>Hot reload | [Hot reload (test only)](../docs/contributing/testing.md#hot-reload-test-only) |
| <a id="config-paths-and-identity"></a>Config, paths and identity | [Logs and diagnostics](../docs/reference/configuration.md#logs-and-diagnostics) |
| <a id="f2-bug-marks"></a>F2 bug marks | [F2 bug marks](../docs/reference/features/bug-marks.md) |
| <a id="group-play-a-config-without-a-partner-built-2026-11-16-not-run-live"></a>Group play: a config without a partner | [A group config (no partner)](../docs/reference/configuration.md#a-group-config-no-partner) |
| <a id="pose-exchange-read-only"></a>Pose exchange | [Pose exchange](../docs/reference/features/presence.md#pose-exchange) |
| <a id="reproduce-in-the-sandbox"></a>Reproduce in the sandbox | [Reproduce in the sandbox](../docs/contributing/testing.md#reproduce-in-the-sandbox) |
| <a id="ordered-windows-verifier-commands-no-game-required"></a>Ordered Windows verifier commands | [Ordered Windows verifier commands](../docs/contributing/testing.md#ordered-windows-verifier-commands) |
| <a id="timing-design-diagnosis-and-regression-evidence"></a>Timing design, diagnosis and regression evidence | [Timing design, diagnosis and regression tests](../docs/reference/features/presence.md#timing-design-diagnosis-and-regression-tests) |
| <a id="why-120-ms-delay-and-the-unchanged-bounds"></a>Why 120 ms delay and the unchanged bounds | [Why a 120 ms delay and the unchanged bounds](../docs/reference/features/presence.md#why-a-120-ms-delay-and-the-unchanged-bounds) |
| <a id="still-unknown"></a>Still unknown | [Open questions](../docs/reference/features/presence.md#open-questions) |
| <a id="read-only-live-discovery-opt-in-runtime-still-unproven"></a>Read-only live discovery | [Read-only live discovery](../docs/reference/features/presence.md#read-only-live-discovery) |
| <a id="puppet-call-point-research"></a>Puppet call-point research | [Puppet call-point research](../docs/reference/features/presence.md#puppet-call-point-research) |
| <a id="experimental-game-thread-dispatch-and-one-shot-actor-probe"></a>Experimental game-thread dispatch and one-shot actor probe | [Game-thread dispatch and the one-shot actor probe](../docs/reference/features/presence.md#game-thread-dispatch-and-the-one-shot-actor-probe) |
| <a id="read-only-actor-resource-discovery"></a>Read-only actor resource discovery | [Read-only actor resource discovery](../docs/reference/features/presence.md#read-only-actor-resource-discovery) |
| <a id="many-stand-in-players-for-a-relay-coop-swarm"></a>Many stand-in players for a relay | [Many stand-in players for a relay (`coop-swarm`)](../docs/contributing/testing.md#many-stand-in-players-for-a-relay-coop-swarm) |
| <a id="a-stand-in-partner-for-one-game-copy-coop-partner"></a>A stand-in partner for one game copy | [A stand-in partner for one game copy (`coop-partner`)](../docs/contributing/testing.md#a-stand-in-partner-for-one-game-copy-coop-partner) |
| <a id="what-the-partner-carries-carry_visual-off-by-default"></a>What the partner carries | [What the partner carries](../docs/reference/features/two-player-link.md#what-the-partner-carries) |
| <a id="session-notices-in-the-games-info-log-notices-off-by-default"></a>Session notices in the game's info log | [Session notices in the game's info log](../docs/reference/features/notices.md) |
| <a id="test-mode-test_mode-off-by-default-built-2026-11-18-live-once-the-same-day"></a>Test mode | [Test mode](../docs/reference/features/test-mode.md) |
| <a id="live-checklist-operator-nothing-of-this-has-run"></a>Live checklist | [Live checklist](../docs/reference/features/test-mode.md#live-checklist) |
| <a id="the-f1-page-help_page-off-by-default-the-launcher-turns-it-on-live-2026-11-19"></a>The F1 page | [The F1 page](../docs/reference/features/help-page.md) |
| <a id="the-server-page-server_info-off-by-default-the-launcher-turns-it-on-live-2026-11-19"></a>The server page | [The server page](../docs/reference/features/server-page.md#the-server-page) |
| <a id="free-build-free_build-off-by-default-the-launcher-sets-it-from-the-servers-rule"></a>Free build | [Free build](../docs/reference/features/free-build.md) |
| <a id="text-chat-chat-off-by-default-the-launcher-turns-it-on-for-group-play"></a>Text chat | [Text chat](../docs/reference/features/chat.md#text-chat) |
| <a id="quick-chat-in-group-play-quick_chat-off-by-default-built-2026-11-21-not-run-in-a-game"></a>Quick chat in group play | [Quick chat in group play](../docs/reference/features/chat.md#quick-chat-in-group-play) |
| <a id="players-on-the-map-player_map-off-by-default-the-launcher-turns-it-on-for-group-play"></a>Players on the map | [Players on the map](../docs/reference/features/player-map.md#players-on-the-map) |
| <a id="map-markers-shared-group_markers-off-by-default-the-servers-rule-map-built-2026-11-20-not-run-in-a-game"></a>Map markers shared | [Map markers shared](../docs/reference/features/map-markers.md) |
| <a id="far-players-on-the-hud-player_hud-off-by-default-needs-player_map-the-launcher-turns-it-on-for-group-play"></a>Far players on the HUD | [Far players on the HUD](../docs/reference/features/player-map.md#far-players-on-the-hud) |
| <a id="a-world-that-is-the-servers-server_world-off-by-default-the-servers-rule-world-sets-it"></a>A world that is the server's | [A world that is the server's](../docs/reference/features/server-world.md) |
| <a id="what-others-build-at-once-with-build_received-live-once-2026-11-19"></a>What others build, at once | [What others build, at once](../docs/reference/features/live-build.md#what-others-build-at-once) |
| <a id="signs-at-once-group_signs-off-by-default-built-2026-11-20-not-run-in-a-game"></a>Signs at once | [Signs at once](../docs/reference/features/signs.md) |
| <a id="builder-names-and-likes-on-received-structures-build_social-off-by-default-built-2026-11-21-not-run-in-a-game"></a>Builder names and likes on received structures | [Builder names and likes on received structures](../docs/reference/features/live-build.md#builder-names-and-likes-on-received-structures) |
| <a id="zipline-networks-across-players-group_ziplines-off-by-default-built-2026-11-20-not-run-in-a-game"></a>Zipline networks across players | [Zipline networks across players](../docs/reference/features/ziplines.md) |
| <a id="cargo-in-group-play-group_cargo-the-servers-rule-cargo-live-once-2026-11-20"></a>Cargo in group play | [Cargo in group play](../docs/reference/features/group-cargo.md) |
| <a id="loading-cargo-onto-another-players-vehicle-group_load-off-by-default-built-2026-11-21-not-run-in-a-game"></a>Loading cargo onto another player's vehicle | [Loading cargo onto another player's vehicle](../docs/reference/features/cargo-handover.md#loading-cargo-onto-another-players-vehicle) |
| <a id="handing-cargo-over-in-group-play-group_handover-off-by-default-built-2026-11-20-not-run-in-a-game"></a>Handing cargo over in group play | [Handing cargo over in group play](../docs/reference/features/cargo-handover.md#handing-cargo-over-in-group-play) |
| <a id="lost-cargo-through-the-server-the-games-own-calls-lost_cargo_notices-off-by-default-not-run-in-a-game"></a>Lost cargo through the server | [Lost cargo through the server](../docs/reference/features/lost-cargo.md) |
| <a id="vehicles-in-group-play-others_vehicles-on-in-the-launchers-group-play"></a>Vehicles in group play | [Vehicles in group play](../docs/reference/features/vehicles.md#vehicles-in-group-play) |
| <a id="vehicles-left-for-the-others-parked_vehicles-off-by-default-the-servers-rule-cargo-built-without-a-game-2026-11-20"></a>Vehicles left for the others | [Vehicles left for the others](../docs/reference/features/vehicles.md#vehicles-left-for-the-others) |
| <a id="floating-carriers-in-group-play-others_carts-on-in-the-launchers-group-play"></a>Floating carriers in group play | [Floating carriers in group play](../docs/reference/features/vehicles.md#floating-carriers-in-group-play) |
| <a id="the-worlds-enemies-in-group-play-group_enemies-the-servers-rule-enemies"></a>The world's enemies in group play | [The world's enemies in group play](../docs/reference/features/enemies.md#the-worlds-enemies-in-group-play) |
| <a id="story-bosses-together-group_bosses-built-without-a-game-2026-11-21"></a>Story bosses together | [Story bosses together](../docs/reference/features/story-bosses.md#story-bosses-together) |
| <a id="boss-battle-replays-as-story-bosses-group_boss_replays-built-without-a-game-2026-11-22"></a>Boss Battle replays as story bosses | [Boss Battle replays as story bosses](../docs/reference/features/story-bosses.md#boss-battle-replays-as-story-bosses) |
| <a id="mules-in-the-same-place-in-group-play-group_enemy_positions-off-by-default-built-2026-11-21-run-live-2026-11-22"></a>MULEs in the same place in group play | [MULEs in the same place in group play](../docs/reference/features/enemies.md#mules-in-the-same-place-in-group-play) |
| <a id="boss-battle-replays-together-group_replays-with-group_enemies-built-without-a-game-2026-11-20"></a>Boss Battle replays together | [Boss Battle replays together](../docs/reference/features/story-bosses.md#boss-battle-replays-together) |
| <a id="materials-and-repairs-on-shared-structures-group_materials-off-by-default-built-without-a-game-2026-11-20"></a>Materials and repairs on shared structures | [Materials and repairs on shared structures](../docs/reference/features/structure-upkeep.md#materials-and-repairs-on-shared-structures) |
| <a id="timefall-wear-kept-in-step-group_wear-off-by-default-built-without-a-game-2026-11-21"></a>Timefall wear kept in step | [Timefall wear kept in step](../docs/reference/features/structure-upkeep.md#timefall-wear-kept-in-step) |
| <a id="orders-taken-together-in-group-play-group_orders-off-by-default-the-servers-rule-cargo-not-run-in-a-game"></a>Orders taken together in group play | [Orders taken together in group play](../docs/reference/features/group-orders.md) |
| <a id="strand-notices-strand_notices-off-by-default-live-once-2026-11-17"></a>Strand notices | [Strand notices](../docs/reference/features/strand-notices.md) |
| <a id="shared-mules-bts-orders-and-roads-share_enemies-share_orders-share_order_units-share_roads-off-by-default"></a>Shared MULEs, BTs, orders and roads | [Shared MULEs, BTs, orders and roads](../docs/reference/features/two-player-link.md#shared-mules-bts-orders-and-roads) |
| <a id="delivery-rewards-and-connection-levels-share_rewards-with-share_orders-off-by-default"></a>Delivery rewards and connection levels | [Delivery rewards and connection levels](../docs/reference/features/two-player-link.md#delivery-rewards-and-connection-levels) |
| <a id="mules-in-the-same-place-share_enemy_positions-experiment-off-by-default"></a>MULEs in the same place | [MULEs in the same place](../docs/reference/features/two-player-link.md#mules-in-the-same-place) |
| <a id="live-checklist-nothing-of-this-has-run"></a>Live checklist | [Live checklist](../docs/reference/features/two-player-link.md#live-checklist) |
| <a id="story-within-a-session-share_story_orders-story_resync-experiments-off-by-default"></a>Story within a session | [Story within a session](../docs/reference/features/two-player-link.md#story-within-a-session) |
| <a id="the-partners-name-over-his-body-partner_tag-off-by-default"></a>The partner's name over his body | [The partner's name over his body](../docs/reference/features/two-player-link.md#the-partners-name-over-his-body) |
| <a id="riding-along-on-the-partners-truck-passenger_key-with-partner_vehicle"></a>Riding along on the partner's truck | [Riding along on the partner's truck](../docs/reference/features/two-player-link.md#riding-along-on-the-partners-truck) |
| <a id="likes-for-the-partner-partner_likes-off-by-default"></a>Likes for the partner | [Likes for the partner](../docs/reference/features/two-player-link.md#likes-for-the-partner) |
| <a id="pings-and-likes-in-group-play-group_pings-off-by-default-built-2026-11-20-not-run-in-a-game"></a>Pings and likes in group play | [Pings and likes in group play](../docs/reference/features/pings.md) |
| <a id="gestures-gestures-off-by-default-built-2026-11-20-not-run-in-a-game"></a>Gestures | [Gestures](../docs/reference/features/gestures.md) |
| <a id="jobs-jobs-off-on-in-test-mode-built-2026-11-23-not-run-in-a-game"></a>Jobs | [In the mod](../docs/reference/features/jobs.md#in-the-mod) |
| <a id="strandbox-the-job-editor-strandbox"></a>Strandbox, the job editor | [Strandbox](../docs/reference/features/strandbox.md) |
| <a id="signals-of-the-players-near-in-group-play-group_signals-group_shout-off-by-default-built-2026-11-20-not-run-in-a-game"></a>Signals of the players near in group play (cited as "Signals in group play") | [Signals of the players near in group play](../docs/reference/features/signals.md) |
| <a id="blood-for-a-downed-or-caught-player-group_rescue-off-by-default-built-2026-11-20-not-run-in-a-game"></a>Blood for a downed or caught player | [Blood for a downed or caught player](../docs/reference/features/rescue.md#blood-for-a-downed-or-caught-player) |
| <a id="odradek-scans-in-group-play-group_scan-off-by-default"></a>Odradek scans in group play | [Odradek scans in group play](../docs/reference/features/odradek-scan.md) |
| <a id="deliveries-made-together-in-group-play-group_together-off-by-default-the-servers-rule-together-built-2026-11-21-not-run-in-a-game"></a>Deliveries made together in group play | [Deliveries made together in group play](../docs/reference/features/deliveries-together.md) |
| <a id="the-player-list-in-group-play-group_roster-off-by-default-built-2026-11-21-not-run-in-a-game"></a>The player list in group play | [The player list in group play](../docs/reference/features/roster.md) |
| <a id="carrying-another-player-in-group-play-group_carry-off-by-default-built-2026-11-21-not-run-in-a-game"></a>Carrying another player in group play | [Carrying another player in group play](../docs/reference/features/carrying-players.md) |
| <a id="shout-scan-and-vitals-for-the-partner-partner_shout-partner_scan-partner_vitals-off-by-default"></a>Shout, scan and vitals for the partner | [Shout, scan and vitals for the partner](../docs/reference/features/two-player-link.md#shout-scan-and-vitals-for-the-partner) |
| <a id="many-bodies-lab-command-crowd-n"></a>Many bodies | [Many bodies (`crowd N`)](../docs/contributing/testing.md#many-bodies-crowd-n) |
| <a id="other-players-others-off-by-default-first-live-run-2026-11-16"></a>Other players | [Other players](../docs/reference/features/others.md) |
| <a id="the-broadcast-mode-relay_mode-live-once-2026-11-16"></a>The broadcast mode | [The broadcast mode](../docs/reference/features/others.md#the-broadcast-mode) |
| <a id="other-players-gear-and-carried-cases-others_gear-others_carry-on-in-the-launchers-group-play"></a>Other players' gear and carried cases | [Other players' gear and carried cases](../docs/reference/features/others.md#other-players-gear-and-carried-cases) |
| <a id="bodies-far-away-body_detail_metres-default-30-body_hide_metres-default-0--off-built-2026-11-20-not-run-in-a-game"></a>Bodies far away | [Bodies far away](../docs/reference/features/others.md#bodies-far-away) |
| <a id="fights-with-visitors-host_fights-join_fights-live-once-2026-11-17"></a>Fights with visitors | [Fights with visitors](../docs/reference/features/fights.md#fights-with-visitors) |
| <a id="what-carries-over-from-the-two-player-sharing"></a>What carries over from the two-player sharing | [What carries over from the two-player sharing](../docs/reference/features/fights.md#what-carries-over-from-the-two-player-sharing) |
| <a id="who-decides-what-a-visitor-shows-and-sends"></a>Who decides, what a visitor shows and sends | [Who decides, what a visitor shows and sends](../docs/reference/features/fights.md#who-decides-what-a-visitor-shows-and-sends) |
| <a id="how-a-visit-ends"></a>How a visit ends | [How a visit ends](../docs/reference/features/fights.md#how-a-visit-ends) |
| <a id="when-a-visitors-own-story-has-the-same-boss"></a>When a visitor's own story has the same boss | [When a visitor's own story has the same boss](../docs/reference/features/fights.md#when-a-visitors-own-story-has-the-same-boss) |
| <a id="why-the-channel-carries-states-and-cumulative-reports"></a>Why the channel carries states and cumulative reports | [Why the channel carries states and cumulative reports](../docs/reference/features/fights.md#why-the-channel-carries-states-and-cumulative-reports) |
| <a id="what-a-live-run-must-check-research-for-the-lead"></a>What a live run must check | [What a live run must check](../docs/reference/features/fights.md#what-a-live-run-must-check) |
| <a id="the-partner-from-the-start-partner"></a>The partner from the start | [The partner from the start](../docs/reference/features/two-player-link.md#the-partner-from-the-start) |
| <a id="the-partners-gear-partner_gear-off-by-default"></a>The partner's gear | [The partner's gear](../docs/reference/features/two-player-link.md#the-partners-gear) |
| <a id="live-test-commands-per-process-stamp-guarded"></a>Live test commands | [Live test commands (per process, stamp-guarded)](../docs/contributing/testing.md#live-test-commands-per-process-stamp-guarded) |
| <a id="session-progress-and-join-at-host-experimental-the-move-is-opt-in"></a>Session progress and join-at-host | [Session progress and join-at-host](../docs/reference/features/two-player-link.md#session-progress-and-join-at-host) |
| <a id="shared-time-rain-and-environment-opt-in-rain-live-verified-2026-11-09"></a>Shared time, rain and environment | [Shared time, rain and environment](../docs/reference/features/two-player-link.md#shared-time-rain-and-environment) |
| <a id="time-and-environment-research"></a>Time and environment research | [Time and environment research](../docs/reference/features/two-player-link.md#time-and-environment-research) |
| <a id="a-private-online-server-online_server-off-by-default"></a>A private online server | [A private online server](../docs/reference/features/strand-server-client.md) |
| <a id="shared-lockers-the-games-own-through-the-server-built-2026-11-20-not-run-in-a-game"></a>Shared lockers | [Shared lockers](../docs/reference/features/strand-server-client.md#shared-lockers) |
| <a id="received-structures-built-build_received-off-by-default-live-for-bridges-and-rain-shelters-2026-11-17"></a>Received structures built | [Received structures built](../docs/reference/features/strand-server-client.md#received-structures-built) |
| <a id="the-players-own-strand-own_strandh-a-reader-not-wired-into-the-mod"></a>The player's own strand | [The player's own strand](../docs/reference/features/strand-server-client.md#the-players-own-strand) |
| <a id="offering-your-existing-strand-offer_strand-off-by-default-live-once-2026-11-17"></a>Offering your existing strand | [Offering your existing strand](../docs/reference/features/strand-server-client.md#offering-your-existing-strand) |
| <a id="the-partner-is-down-or-caught-vitalsh-with-notices"></a>The partner is down or caught | [The partner is down or caught](../docs/reference/features/two-player-link.md#the-partner-is-down-or-caught) |
| <a id="route-challenges-route-key-k-built-2026-11-18-not-run-in-a-game"></a>Route challenges | [Route challenges](../docs/reference/features/route-challenges.md) |
| <a id="players-on-the-server-page"></a>Players on the server page | [Players on the server page](../docs/reference/features/server-page.md#players-on-the-server-page) |
| <a id="go-to-another-player-game-free"></a>Go to another player | [Go to another player](../docs/reference/features/travel.md) |
| <a id="voidout-craters-in-group-play-group_voidouts"></a>Voidout craters in group play | [Voidout craters in group play](../docs/reference/features/voidouts.md) |
| <a id="delivery-board-in-group-play"></a>Delivery board in group play | [Delivery board in group play](../docs/reference/features/delivery-board.md) |
| <a id="player-colours-i5-presentation-metadata"></a>Player colours | [Player colours](../docs/reference/features/player-colours.md) |
| <a id="several-fight-visitors-and-ownership-hand-off-fight_handoff"></a>Several fight visitors and ownership hand-off | [Several fight visitors and ownership hand-off](../docs/reference/features/fights.md#several-fight-visitors-and-ownership-hand-off) |
| <a id="helping-a-caught-player-struggle-free-group_pull_free-off-by-default-not-run-live"></a>Helping a caught player struggle free | [Helping a caught player struggle free](../docs/reference/features/rescue.md#helping-a-caught-player-struggle-free) |
| <a id="watching-another-player-spectate"></a>Watching another player | [Watching another player](../docs/reference/features/spectate.md) |
| <a id="death-animation-for-other-players-others_death_pose"></a>Death animation for other players | [Death animation for other players](../docs/reference/features/death-animation.md) |
| <a id="photo-mode-with-others"></a>Photo mode with others | [Photo mode with others](../docs/reference/features/photo-mode.md) |
