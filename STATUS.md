# Status

The state of every OpenStrand feature: one row each, with its status, the date it last passed a check in the real
game, and a link to the record of that check. For players, server hosts and contributors.

- Target: DEATH STRANDING DIRECTOR'S CUT on PC, Steam app 1850570, build 13300582. `ds.exe` SHA-256
  `9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`. Other builds are refused.
- Latest release: [`v0.1.0-alpha.1`](https://github.com/TommoDotCommo/death-stranding-coop/releases/tag/v0.1.0-alpha.1)
  (closed alpha, 2026-11-18).
- Evidence for every row: [docs/VERIFICATION.md](docs/VERIFICATION.md). Plans: [docs/ROADMAP.md](docs/ROADMAP.md).
  Terms: [docs/GLOSSARY.md](docs/GLOSSARY.md).

| Status | Meaning |
|---|---|
| Supported | Verified in the real game and part of the normal setup (on in the launcher or set by the server's rules). |
| Experimental | Verified in the real game at least once, but opt-in, off by default or only partly verified. |
| In development | Built and tested without the game; not yet verified in the real game. |
| Planned | Designed or researched; not built. |
| Legacy | The two-player link. Works, kept as opt-in settings, no new development. |

**Verified live** gives the date of the latest check in the real game. "Partly" means part of the feature passed.
Most live checks used two copies of the game on one PC; the main paths also ran on two PCs through a rented server
(2026-11-18). Players in different homes have not played together yet.

The launcher's group configuration turns on some features that are still In development; the server's rules decide
whether each one is used. Features not yet verified live and without a server rule are behind the launcher setting
**New group-play features**, off by default.

- [Meeting other players](#meeting-other-players)
- [Playing together](#playing-together)
- [The shared world](#the-shared-world)
- [Enemies, weather and fights](#enemies-weather-and-fights)
- [Orders, races and jobs](#orders-races-and-jobs)
- [Hosting and administration](#hosting-and-administration)
- [Player tools](#player-tools)
- [Two-player link (legacy)](#two-player-link-legacy)
- [Engineering foundations](#engineering-foundations)
- [Known gaps](#known-gaps)

## Meeting other players

| Feature | Status | Verified live | Record |
|---|---|---|---|
| Other players near you, drawn as Sam with their name (`others`, relay) | Supported | 2026-11-18 | [record](docs/VERIFICATION.md#other-players-through-the-relay) |
| Many players at once (broadcast relay; one game showed 16 others) | Supported | 2026-11-16 | [record](docs/VERIFICATION.md#many-players) |
| Movement and animation of shown players (`partner_animation`) | Supported | 2026-11-14 | [record](docs/VERIFICATION.md#the-partner-moves-like-his-porter) |
| Down, caught and resting poses (`partner_poses`) | Supported | 2026-11-14 | [record](docs/VERIFICATION.md#a-downed-or-caught-partner-in-the-games-own) |
| Gear and carried cargo of other players (`others_gear`, `others_carry`) | Supported (next release) | 2026-11-18 | [record](docs/VERIFICATION.md#alpha-for-outside-testers) |
| Other players' vehicles, and riding along with J (`others_vehicles`) | Supported | 2026-11-20 | [record](docs/VERIFICATION.md#vehicles-in-group-play) |
| Other players' floating carriers (`others_carts`) | Supported | 2026-11-20 | [record](docs/VERIFICATION.md#floating-carriers-in-group-play) |
| Other players on the game's map (`player_map`) | Supported | 2026-11-19 | [record](docs/VERIFICATION.md#other-players-on-the-games-map) |
| Far players as HUD markers (`player_hud`) | Experimental | 2026-11-20 | [record](docs/VERIFICATION.md#other-players-beyond-the-bodies-drawn-as-hud) |
| Watching another player (`spectate`) | Experimental | 2026-11-22 | [record](docs/VERIFICATION.md#watching-another-player) |
| Photo Mode with other players shown | Experimental | 2026-11-22 | [record](docs/VERIFICATION.md#group-play-polish-other-players-death-animation) |
| Death animation for other players (`others_death_pose`) | In development | Partly, 2026-11-22 | [record](docs/VERIFICATION.md#group-play-polish-other-players-death-animation) |
| Seated rider, safe set-down, solid vehicles (`rider_pose`, `vehicle_push`) | In development | — | [record](docs/VERIFICATION.md#a-seated-rider-safe-set-down-and-solid-vehicles) |
| One colour per player (`player_colours`; not drawn in the game yet) | In development | — | [record](docs/VERIFICATION.md#one-colour-per-player-in-group-play) |
| Cutscenes together | Planned | — | — |

## Playing together

| Feature | Status | Verified live | Record |
|---|---|---|---|
| Text chat, Y (`chat`) | Supported | 2026-11-19 | [record](docs/VERIFICATION.md#text-chat) |
| Pings and likes, B and L (`group_pings`) | Experimental | 2026-11-20 | [record](docs/VERIFICATION.md#pings-and-likes-in-group-play) |
| Handing cargo to another player, H (`group_handover`) | Experimental | 2026-11-21 | [record](docs/VERIFICATION.md#cargo-handed-to-another-player) |
| Loading cargo onto another player's vehicle, H (`group_load`) | In development | Partly, 2026-11-22 | [record](docs/VERIFICATION.md#cargo-loaded-onto-another-players-vehicle) |
| Towing a floating carrier behind a vehicle, J | Experimental | 2026-11-20 | [record](docs/VERIFICATION.md#towing-a-floating-carrier-behind-a-vehicle) |
| Quick chat wheel, hold X (`quick_chat`) | In development | — | [record](docs/VERIFICATION.md#quick-chat-in-group-play) |
| Proximity voice chat (server rule `voice`) | In development | — | [record](docs/VERIFICATION.md#proximity-voice-chat) |
| Signals: down, caught, calls, vitals (`group_signals`, `group_shout`) | In development | — | [record](docs/VERIFICATION.md#down-caught-calls-shouts-and-vitals-of-the) |
| Gestures, NumPad 1-5 (`gestures`) | In development | — | [record](docs/VERIFICATION.md#gestures) |
| Odradek scans shared (`group_scan`) | In development | — | [record](docs/VERIFICATION.md#odradek-scans-shared-with-the-players-near-in) |
| Player list and watching from it, hold O (`group_roster`) | In development | — | [record](docs/VERIFICATION.md#the-player-list-and-watching-a-player-in-group) |
| Carrying a downed player, H (`group_carry`) | In development | — | [record](docs/VERIFICATION.md#carrying-another-player-in-group-play) |
| Giving blood to a downed player, N (`group_rescue`) | In development | — | [record](docs/VERIFICATION.md#blood-for-a-downed-or-caught-player) |
| Helping a caught player struggle free (`group_pull_free`) | In development | — | [record](docs/VERIFICATION.md#bt-struggle-assistance) |
| Travelling to another player | In development | — | [record](docs/VERIFICATION.md#go-to-another-player-in-group-play) |

## The shared world

What the OpenStrand server shares between players' own saves.

| Feature | Status | Verified live | Record |
|---|---|---|---|
| The game signs in to the OpenStrand server (`online_server`) | Supported | 2026-11-18 | [record](docs/VERIFICATION.md#signed-in-to-a-server-of-our-own) |
| Other players' structures built when received (`build_received`) | Supported | 2026-11-17 | [record](docs/VERIFICATION.md#other-players-structures-built-when-received) |
| Others' builds appear at once, and go when removed | Supported | 2026-11-19 | [record](docs/VERIFICATION.md#what-others-build-at-once) |
| Only the server's world (`server_world`, rule `world`) | Supported | 2026-11-19 | [record](docs/VERIFICATION.md#a-world-that-is-the-servers) |
| Offering the structures already in a save (`offer_strand`) | Supported | 2026-11-17 | [record](docs/VERIFICATION.md#offering-the-existing-strand-to-our-server) |
| In-game notices about your own builds (`strand_notices`) | Supported | 2026-11-17 | [record](docs/VERIFICATION.md#what-the-game-is-told-about-a-players-builds) |
| Roads paved together (`group_roads`) | Supported | 2026-11-20 | [record](docs/VERIFICATION.md#roads-paved-together-in-group-play) |
| Cargo set down for the others (`group_cargo`, rule `cargo`) | Supported | 2026-11-20 | [record](docs/VERIFICATION.md#cargo-set-down-for-the-others) |
| Structure levels shared (world events `level`) | Experimental | 2026-11-20 | [record](docs/VERIFICATION.md#structure-levels-in-group-play) |
| Free build (rule `free_build`) | Experimental | 2026-11-20 | [record](docs/VERIFICATION.md#free-build) |
| Collections: structures shared as a `DSK1-` string | Experimental | 2026-11-18 | [record](docs/VERIFICATION.md#collections-structures-shared-as-a-text-string) |
| Builder names and likes on received structures (`build_social`) | In development | — | [record](docs/VERIFICATION.md#builder-names-and-likes-on-what-others-build-at) |
| Signs (`group_signs`) | In development | — | [record](docs/VERIFICATION.md#signs-at-once) |
| Lost cargo (`lost_cargo_notices`) | In development | — | [record](docs/VERIFICATION.md#lost-cargo-through-the-server) |
| Wasted cargo | In development | — | [record](docs/VERIFICATION.md#wasted-cargo-through-the-server) |
| Shared lockers (rule `lockers`) | In development | Partly, 2026-11-21 | [record](docs/VERIFICATION.md#shared-lockers-through-the-server) |
| Vehicles left for the others (`parked_vehicles`) | In development | — | [record](docs/VERIFICATION.md#vehicles-left-for-the-others) |
| Materials and repairs on shared structures (`group_materials`) | In development | — | [record](docs/VERIFICATION.md#materials-and-repairs-on-shared-structures) |
| Timefall wear kept in step (`group_wear`) | In development | — | [record](docs/VERIFICATION.md#timefall-wear-kept-in-step-on-shared-structures) |
| Zipline networks across players (`group_ziplines`) | In development | — | [record](docs/VERIFICATION.md#zipline-networks-across-players) |
| Footpaths walked together (`group_footpaths`) | In development | — | [record](docs/VERIFICATION.md#footpaths-walked-together) |
| Strand contracts (rule `contracts`) | In development | — | [record](docs/VERIFICATION.md#strand-contracts-on-the-server) |
| Map markers shared (`group_markers`) | In development | — | [record](docs/VERIFICATION.md#map-markers-shared-in-group-play) |

## Enemies, weather and fights

| Feature | Status | Verified live | Record |
|---|---|---|---|
| MULEs down and camps alarmed for everyone (`group_enemies`) | Supported | 2026-11-20 | [record](docs/VERIFICATION.md#the-worlds-enemies-in-group-play) |
| Timefall shared where it falls (with `group_enemies`) | Supported | 2026-11-20 | [record](docs/VERIFICATION.md#timefall-shared-in-group-play) |
| MULEs in the same place (`group_enemy_positions`) | Experimental | 2026-11-22 | [record](docs/VERIFICATION.md#mules-in-the-same-place-in-group-play) |
| Fights with visitors: BT catcher fights joined by others (`host_fights`, `join_fights`) | Experimental | 2026-11-23 | [record](docs/VERIFICATION.md#fights-with-visitors) |
| Story bosses together: the six Boss Battle bosses, BT and human (`group_bosses`, `group_boss_higgs`, `group_boss_cliff`) | Experimental | 2026-11-23 | [record](docs/VERIFICATION.md#story-bosses-in-group-play) |
| Boss Battle replays together (`group_replays`) | In development | — | [record](docs/VERIFICATION.md#story-bosses-together) |
| A story BT boss on demand (`group_boss_replays`) | In development | — | [record](docs/VERIFICATION.md#story-bt-boss-on-demand) |
| Several visitors and fight hand-off (`fight_handoff`) | In development | — | [record](docs/VERIFICATION.md#several-visitors-and-linked-fight-hand-off) |
| Voidout craters (`group_voidouts`) | In development | — | [record](docs/VERIFICATION.md#voidout-craters-in-group-play) |
| Traps: catcher boss traps and MULE traps spawned in the open world by a job | Experimental | 2026-11-23 | [record](docs/VERIFICATION.md#open-world-spawners) |
| Catcher fights anywhere, away from a BT area (lab commands `catcherkeep`, `catcherfar`; octopus and quad) | Experimental | 2026-11-23 | [record](docs/VERIFICATION.md#open-world-spawners) |
| Higgs creation and retained resources outside a replay (lab commands only) | Experimental | 2026-11-25 | [record](docs/VERIFICATION.md#human-bosses-streamed) |
| Several Higgs at once: a private unit and a locator-set id of his own per Higgs, up to 64 (more than one: lab `spawn` only); the same id rule for Cliff and the WW1 machines | Experimental | Partly, 2026-11-26 | [record](docs/VERIFICATION.md#human-bosses-streamed) |
| Titan and whale traps: a job's boss trap through the arena load (`job_arena_bosses`) | Experimental | Partly, 2026-11-24 | [record](docs/VERIFICATION.md#arena-scene-load) |
| Several bosses at once: keyed catcher fights, one fight ended by its id, a titan and a whale loaded together, a second titan from a raised unit pool, a titan and a whale trap in one job (`multiboss`, lab) | Experimental | Partly, 2026-11-25 | [record](docs/VERIFICATION.md#several-bosses) |
| Unit census: every actor unit with pool, entity cap, reinforcement limit, live actors and the file it came from (`unitcensus`, lab, read only) | Experimental | 2026-11-24 | [record](docs/VERIFICATION.md#unit-census) |
| Porter invulnerability for lab showcases (`godmode on`, `lab_godmode`), catches ended by the game's own exit | Experimental | 2026-11-25 | [record](docs/VERIFICATION.md#godmode) |
| Write watch: which code writes, reads or runs at an address, from hardware debug registers on every game thread (`watch`, `watchreport`, lab) | Experimental | 2026-11-27 | [record](docs/VERIFICATION.md#write-watch) |
| Spawn registry: every boss and enemy at will through one front door (`spawn`, `spawned`, `despawn`), the job action `spawn` (format 2) and Strandbox's spawn traps; octopus and quad through their arena files | Experimental | 2026-11-26 | [record](docs/VERIFICATION.md#spawn-registry) |
| Trap options for spawn and boss traps: hold, route, follow, alert and calm, lifetime, waves, life, weapon, speed, abandon distance (`spawn` options, job format 3, Strandbox) | Experimental | 2026-11-25 | [record](docs/VERIFICATION.md#trap-options) |
| Mod-owned patrol paths for spawned soldiers and MULEs (Strandbox routes and `hold`): registered, switched with `MsgDSSetPatrolPath`, torn down with the group; forced destination when refused or stalled; lab only | Experimental | 2026-11-27 | [record](docs/VERIFICATION.md#patrol-paths) |
| Boss traps' tar and structures: `tar.structures` spare (the default: structures near the trap stay up) or sink (the game's way); `structstate` lab read | Experimental | 2026-11-26 | [record](docs/VERIFICATION.md#tar-structures) |

## Orders, races and jobs

| Feature | Status | Verified live | Record |
|---|---|---|---|
| Route challenges: record a line, run it in a corridor, K (`route`) | Experimental | 2026-11-18 | [record](docs/VERIFICATION.md#route-challenges) |
| Races: challenges started together and the game's leaderboards (`route_together`) | In development | — | [record](docs/VERIFICATION.md#racing-together-the-games-leaderboards-and) |
| Orders taken together (`group_orders`) | In development | — | [record](docs/VERIFICATION.md#orders-taken-together-in-group-play) |
| Deliveries made together (`group_together`) | In development | — | [record](docs/VERIFICATION.md#deliveries-made-together-in-group-play) |
| Shared delivery board (`group_board`) | In development | — | [record](docs/VERIFICATION.md#shared-delivery-board-in-group-play) |
| Player statistics and server leaderboards (`player_stats`) | In development | — | [record](docs/VERIFICATION.md#player-statistics-and-leaderboards) |
| Jobs: community jobs run alone, as a convoy or as a race; the server's job store, referee and boards (`jobs`) | Experimental | 2026-11-23 | [record](docs/VERIFICATION.md#jobs) |
| Story jobs: six Boss Battle replays and standard orders from the built-in catalogue (`jobs`) | Experimental | 2026-11-23 | [record](docs/VERIFICATION.md#jobs) |
| The job board page in the game: community and story jobs, load, start, board, like (`jobs`, `job_board_key`) | Experimental | 2026-11-23 | [record](docs/VERIFICATION.md#jobs) |
| Launcher Jobs tab: browse, copy/import, like/unlike and queue for next launch | Experimental | 2026-11-23 | [record](docs/VERIFICATION.md#launcher-jobs-tab) |
| Story missions, premium orders, races and drills as jobs | Planned | — | [roadmap](docs/ROADMAP.md#jobs-and-strandbox) |
| Traps in a convoy: MULEs made in each member's game, the catcher fight shared through fights with visitors; co-op traps (`games`, shared life, cleared, position sync) | Experimental | 2026-11-27 | [record](docs/VERIFICATION.md#jobs) |
| Enemies with several Sams (`sync=authority`): each trap member is run by the game whose Sam it engages, the other games show an asleep copy that follows it; hand-over when another Sam is nearer | Experimental | 2026-11-27 | [record](docs/VERIFICATION.md#jobs) |
| Strandbox: the in-game job editor, with dry runs (`strandbox`) | Experimental | 2026-11-23 | [record](docs/VERIFICATION.md#strandbox) |
| Strandbox's own key, **F6**, without the debug menu (`strandbox_key`; the launcher's publishing setting) | In development | — | [record](docs/VERIFICATION.md#strandbox) |
| Hostile mode: races, stamina shove, battery drain and per-run scores (`hostile`; server `hostile`) | Experimental | 2026-11-23 | [record](docs/VERIFICATION.md#hostile-mode) |
| Hostile mode: cargo knocked off, blocking, the game's tackle | Planned | — | [roadmap](docs/ROADMAP.md#jobs-and-strandbox) |

## Hosting and administration

| Feature | Status | Verified live | Record |
|---|---|---|---|
| OpenStrand server: strand server and relay in one program (`coop-world`) | Supported | 2026-11-18 | [record](docs/VERIFICATION.md#private-strand-server) |
| Group play: one server, any number of players, `DSG-` invite | Supported | 2026-11-18 | [record](docs/VERIFICATION.md#group-play-config-and-launcher-for-many-players) |
| Player keys instead of accounts; signed calls | Supported | 2026-11-18 | [record](docs/VERIFICATION.md#player-identity) |
| Rented Linux server (`deploy/vps`) | Supported | 2026-11-18 | [record](docs/VERIFICATION.md#a-server-for-outside-testers) |
| Server page in the game, P (`server_info`) | Supported | 2026-11-19 | [record](docs/VERIFICATION.md#server-page-in-the-game) |
| Server rules: presets, limits, review, withdrawal, removing a player's builds | Experimental | 2026-11-17 | [record](docs/VERIFICATION.md#server-policy) |
| OpenStrand link: linked servers with import and export filters | Experimental | 2026-11-17 | [record](docs/VERIFICATION.md#linked-servers) |
| Seeing players of a linked server | Experimental | 2026-11-17 | [record](docs/VERIFICATION.md#linked-servers) |
| World events across linked servers (`--link-events-export`, `--link-events-import`) | In development | — | [record](docs/VERIFICATION.md#linked-servers) |
| Players' own sharing choices per server | Experimental | 2026-11-17 | [record](docs/VERIFICATION.md#server-policy) |
| Live web map and dashboard | In development | — | [record](docs/VERIFICATION.md#live-web-map-and-dashboard) |
| Many players using the group features at once (`make -C world swarm-test`) | In development | — | [record](docs/VERIFICATION.md#many-players-using-the-group-features-at-once) |
| Encryption of server traffic | Planned | — | [roadmap](docs/ROADMAP.md#before-a-public-release) |

## Player tools

| Feature | Status | Verified live | Record |
|---|---|---|---|
| Setup: single-file installer, update, repair, uninstall | Supported | 2026-11-18 | [record](docs/VERIFICATION.md#setup-and-the-release-package) |
| Launcher: Play, Saves, Challenges, Settings, About | Supported | 2026-11-18 | [record](docs/VERIFICATION.md#alpha-for-outside-testers) |
| Test saves, signed for the player's account | Supported | 2026-11-18 | [record](docs/VERIFICATION.md#alpha-for-outside-testers) |
| Bug marks (F2) and the diagnostics zip | Supported | 2026-11-18 | [record](docs/VERIFICATION.md#alpha-for-outside-testers) |
| Keys page, hold F1 (`help_page`) | Supported | 2026-11-19 | [record](docs/VERIFICATION.md#in-game-keys-page-and-test-mode-switches) |
| Graphics settings kept between launches | Supported | 2026-11-19 | [record](docs/VERIFICATION.md#graphics-settings-kept) |
| Overlays and capture tools (such as Discord's) no longer end the game | Supported | 2026-11-19 | [record](docs/VERIFICATION.md#discords-overlay-and-clips) |
| A refused module no longer ends the game; `extra-modules.txt` | Supported | 2026-11-15 | [record](docs/VERIFICATION.md#a-refused-module-no-longer-ends-the-game-and-a) |
| Copying ordinary saves into co-op | In development | — | [record](docs/VERIFICATION.md#the-ordinary-saves-copied-into-co-op) |
| Test mode: unlimited materials (U), stamina and blood; F3 switches (`test_mode`) | Experimental | 2026-11-19 | [record](docs/VERIFICATION.md#test-mode-for-alpha-testers) |
| Debug menu, F7 (`debug_menu`) | Experimental | 2026-11-23 | [record](docs/VERIFICATION.md#debug-menu) |
| Spawning and driving a truck or trike from the debug menu (`vehicles.truck`, `vehicles.bike`) | Experimental | 2026-11-23 | [record](docs/verification/tools.md#debug-menu) |
| Crash and hang recorder | Experimental | 2026-11-08 | [record](docs/VERIFICATION.md#crash-and-hang-recorder) |
| The F1 page explains the new group-play keys | In development | — | [record](docs/VERIFICATION.md#finding-the-group-play-features) |
| Launcher setting "New group-play features" | In development | — | [record](docs/VERIFICATION.md#launcher-opt-in-for-new-group-play-features) |

## Two-player link (legacy)

The first version: two players share one playthrough over a direct link. Kept as opt-in settings; new work goes to
group play on a server.

| Feature | Status | Verified live | Record |
|---|---|---|---|
| Two-player lobby, invite and Steam launch, also across two PCs | Legacy | 2026-11-18 | [record](docs/VERIFICATION.md#alpha-for-outside-testers) |
| The partner's own body, shown without commands | Legacy | 2026-11-08 | [record](docs/VERIFICATION.md#the-partners-own-body) |
| The partner's gear (`partner_gear`) | Legacy | 2026-11-08 | [record](docs/VERIFICATION.md#the-partners-gear) |
| The partner's carried cargo on back, hips and arms (`carry_visual`) | Legacy | 2026-11-13 | [record](docs/VERIFICATION.md#the-partners-cargo-sits-where-the-game-packed) |
| The partner's name (`partner_tag`) | Legacy | 2026-11-09 | [record](docs/VERIFICATION.md#the-partners-name) |
| Likes for the partner, L (`partner_likes`) | Legacy | 2026-11-09 | [record](docs/VERIFICATION.md#likes-for-the-partner) |
| The partner on the map, and pings | Legacy | 2026-11-08 | [record](docs/VERIFICATION.md#the-partner-on-the-map-and-pings) |
| The partner's vehicle, wheels and steering (`partner_vehicle`) | Legacy | 2026-11-14 | [record](docs/VERIFICATION.md#the-partners-vehicle-turns-its-wheels) |
| Riding along on the partner's bike or truck, J | Legacy | 2026-11-14 | [record](docs/VERIFICATION.md#riding-along-on-the-partners-bike) |
| The partner's truck keeps this porter out | Legacy | 2026-11-13 | [record](docs/VERIFICATION.md#the-partners-truck-keeps-this-porter-out) |
| The partner's floating carriers (`partner_cart`) | Legacy | 2026-11-14 | [record](docs/VERIFICATION.md#the-partners-floating-carriers) |
| Session notices in the game's info log (`notices`) | Legacy | 2026-11-10 | [record](docs/VERIFICATION.md#session-notices-in-the-games-info-log) |
| The partner down, caught or calling out | Legacy | 2026-11-14 | [record](docs/VERIFICATION.md#the-partner-is-down-or-caught-by-bts) |
| Shout, scan and vitals (`partner_shout`, `partner_scan`, `partner_vitals`) | Legacy | Partly, 2026-11-15 | [record](docs/VERIFICATION.md#shout-scan-and-vitals-for-the-partner) |
| Different episodes told in the game | Legacy | — | [record](docs/VERIFICATION.md#different-episodes-are-told-in-the-game) |
| Shared cargo, put down and picked up | Legacy | 2026-11-07 | [record](docs/VERIFICATION.md#shared-structures) |
| Shared structures: built, dismantled, upgraded, saved ones on joining | Legacy | 2026-11-14 | [record](docs/VERIFICATION.md#structure-upgrades-are-shared-in-both-directions) |
| Shared rain and timefall; BT areas follow it (`share_environment`) | Legacy | 2026-11-12 | [record](docs/VERIFICATION.md#shared-rain-and-timefall) |
| MULEs down and camps alarmed (`share_enemies`) | Legacy | 2026-11-12 | [record](docs/VERIFICATION.md#a-mule-one-player-puts-down-is-down-for-the) |
| BT kills, the catcher fight and cleared areas (`share_enemies`) | Legacy | 2026-11-14 | [record](docs/VERIFICATION.md#bts-kills-the-boss-fight-and-the-cleared-area) |
| Voidout craters (`share_enemies`) | Legacy | 2026-11-13 | [record](docs/VERIFICATION.md#voidout-craters-are-shared) |
| MULEs where the host has them (`share_enemy_positions`, parked) | Legacy | 2026-11-16 | [record](docs/VERIFICATION.md#mules-where-the-host-has-them) |
| Roads: paver deliveries and built roads (`share_roads`) | Legacy | 2026-11-13 | [record](docs/VERIFICATION.md#roads-paver-deliveries-and-built-roads-are) |
| Standard orders shared (`share_orders`) | Legacy | 2026-11-12 | [record](docs/VERIFICATION.md#a-standard-order-one-player-takes-on-is-the) |
| Split deliveries (`share_order_units`) | Legacy | 2026-11-12 | [record](docs/VERIFICATION.md#a-split-delivery) |
| One shared load per order (`share_order_load`) | Legacy | 2026-11-15 | [record](docs/VERIFICATION.md#one-shared-load-per-order) |
| Connection levels rise together (`share_rewards`) | Legacy | 2026-11-16 | [record](docs/VERIFICATION.md#connection-levels-rise-together) |
| The guest starts from the host's save (launcher) | Legacy | 2026-11-14 | [record](docs/VERIFICATION.md#the-guest-starts-from-the-hosts-save) |
| Story catch-up for the guest (`story_resync`) | Legacy | 2026-11-15 | [record](docs/VERIFICATION.md#the-guest-catches-up-with-the-hosts-story) |
| Join at host (`join_at_host`) | Legacy | Yes (undated) | [record](docs/VERIFICATION.md#join-at-host) |
| A slow or lossy link | Legacy | 2026-11-12 | [record](docs/VERIFICATION.md#a-slow-or-lossy-link) |
| Return to the title screen and load again while connected | Legacy | 2026-11-10 | [record](docs/VERIFICATION.md#return-to-the-title-screen-and-load-again-while) |

## Engineering foundations

| Feature | Status | Verified live | Record |
|---|---|---|---|
| Player proxy `avrt.dll`: adds a file, replaces none | Supported | 2026-11-18 | [record](docs/VERIFICATION.md#release-proxy-name-avrtdll) |
| Network policy: no contact with the publisher's online service | Supported | Yes (undated) | [record](docs/VERIFICATION.md#modded-copies-stay-off-the-publishers-service) |
| Co-op saves kept apart from ordinary saves | Supported | Yes (undated) | [record](docs/VERIFICATION.md#disposable-test-copies-with-their-own-saves) |
| Reading the local player's pose; exchanging poses | Supported | Yes (undated) | [record](docs/VERIFICATION.md#exchange-poses-between-two-copies) |
| Riding read from the game | Supported | 2026-11-08 | [record](docs/VERIFICATION.md#riding-read-from-the-game) |
| The mod's cost per frame | Supported | 2026-11-09 | [record](docs/VERIFICATION.md#the-mods-cost-per-frame) |
| What many players cost, measured | Supported | 2026-11-20 | [record](docs/VERIFICATION.md#what-many-players-cost-measured) |
| Two lab copies at once under one Steam account | Supported | Yes (undated) | [record](docs/VERIFICATION.md#two-copies-at-once-under-one-steam-account) |
| Scripted input without the window focus (`pad.script`) | Supported | 2026-11-10 | [record](docs/VERIFICATION.md#testing-aids) |
| Stand-ins and recorded animation for one-copy tests | Supported | 2026-11-14 | [record](docs/VERIFICATION.md#recorded-animation-for-one-copy-tests) |
| Many bodies in one game (lab command `crowd N`) | Supported | 2026-11-16 | [record](docs/VERIFICATION.md#many-sams-in-one-game) |
| Guards for game faults seen with a partner connected | Experimental | Partly, 2026-11-13 | [record](docs/VERIFICATION.md#two-faults-of-the-game-after-taking-an-order) |
| A body that cannot be dressed falls back to the resident double | In development | — | [record](docs/VERIFICATION.md#a-partner-body-that-cannot-be-dressed) |
| Fast timers for automated checks (`test_fast_timers`, `--test-fast-timers`; refused in release builds) | In development | — | [reference](docs/reference/fast-timers.md) |
| Hot reload of the mod for read-only test sessions (test only) | In development | — | [reference](docs/contributing/testing.md#hot-reload-test-only) |
| Hot reload of feature code in a running lab game (`reload`, the feature module: lab commands, the spawn registry, the catcher bosses' Director, the boss options' policy, `unitcensus`) | Experimental | 2026-11-26 | [record](docs/VERIFICATION.md#hot-reload) |

### Research commands

These checks concern research commands, not player features. The research register keeps their limits and open checks.

| Research | Status | Verified live | Record |
|---|---|---|---|
| Private-room exit event and landing (`roomexit`) | Experimental | 2026-11-23 | [record](docs/verification/offsets.md#private-room-exit-and-landing) |
| Read-only titan/whale mission scene inventory (`arenaplan`) | In development | — | [record](docs/VERIFICATION.md#arena-plan-inventory) |
| Boss arena loaded where the player is: `arenascene` probe, `arenaload` by streaming Location, `arenaloaded`, `arenaunload` (lab) | In development | 2026-11-24 | [record](docs/VERIFICATION.md#arena-scene-load) |
| Titan recreated outside its replay with its arena held, also after a save load; fight functionality unknown | Experimental | Partly, 2026-11-23 | [record](docs/verification/offsets.md#held-titan-arena) |
| Cliff's soldiers: replay spawn/release; keep, save load and restore up to unit and body stream | Experimental | Partly, 2026-11-23 | [record](docs/verification/offsets.md#cliffs-soldiers) |

## Known gaps

- Players in different homes, behind other routers, have not played together. Two PCs in one home have, through a
  rented server (2026-11-18). Invite links (`deathstranding-coop://`) have not been opened on a real PC.
- More than two real games on one server, and more than one visitor in a fight, have not run live.
- Server traffic is not encrypted. Play on a LAN or a VPN, or on a server you trust.
- Received structures skip the game's own spacing and area checks, so they can overlap the player's own.
- Not shared in either mode: cutscenes; where BTs drift and whom they notice; MULE fights; a player's own controller
  input; likes and porter grade for a delivery.
- Only build 13300582 is supported.

The full list of open checks, as of 2026-11-23: [docs/VERIFICATION.md](docs/VERIFICATION.md#open-checks).
