# Configuration

Every key of the mod's configuration file `mod.json`, its type, default and feature, and the rules the mod checks when
it reads the file. For contributors and as engineering reference; players set these through the launcher, which writes
`mod.json` (`launcher/README.md`). The file sits beside the mod at `<instance>/redirect-data/mod/mod.json`; the proxy
reads the same file (`redirect/README.md`).

- [Keys](#keys)
- [Rules checked when the config is read](#rules-checked-when-the-config-is-read)
- [Retired keys](#retired-keys)
- [The config file](#the-config-file)
- [Logs and diagnostics](#logs-and-diagnostics)
- [A group config (no partner)](#a-group-config-no-partner)
- [Names kept from the earlier project name](#names-kept-from-the-earlier-project-name)

## Keys

Integers are unsigned decimal JSON numbers of at most 15 digits, without a leading zero. Strings are printable ASCII
without escapes. Key codes are Windows virtual-key codes. "Required" keys have no default. The Doc column links to the
feature's design document.

### Session and identity

| Key | Type | Default | What it does | Doc |
|---|---|---|---|---|
| `udp_port`, `peer_udp_port` | integer 1024..65535 | slot ports | The partner link's UDP ports (both or neither; with `peer`); without them `49000 + slot` and `49000 + peer_slot` | [doc](wire-protocol.md) |
| `slot` | integer 0..15 | required | This game's slot: the standalone probe port is 49000 + slot; in group play no port is bound from it | [doc](../contributing/architecture.md#transport-and-providers) |
| `peer` | string, numeric unicast IPv4 | absent | The partner's address; without it the config is a group config with no partner | [doc](#a-group-config-no-partner) |
| `peer_slot` | integer 0..15 | required with `peer` | The partner's slot, distinct from `slot` | [doc](#a-group-config-no-partner) |
| `role` | string `none`, `host`, `guest`, `client` | `none` | This game's role towards the partner; group play requires `none` | [doc](features/two-player-link.md) |
| `bind` | string, numeric unicast IPv4 | the route's local address | Local address of the direct socket for a non-loopback partner | [doc](#the-config-file) |
| `server` | string, numeric unicast IPv4 | absent | The players' own server's address, which `relay` and `online_server` may then name; required without `peer` | [doc](#a-group-config-no-partner) |
| `session` | integer, nonzero | required | The session (group) number; every player of a group has the same one | [doc](#a-group-config-no-partner) |
| `nickname` | string, 1..32 characters | required | The player's name shown to the others | [doc](#the-config-file) |
| `player_id` | integer 1..999999999999999 | absent | This player's number on the relay | [doc](#a-group-config-no-partner) |

### Loading, logging and test switches

| Key | Type | Default | What it does | Doc |
|---|---|---|---|---|
| `provider` | string `synthetic`, `game` | required | Where the local pose comes from: a synthetic figure eight (probes) or the game | [doc](../contributing/architecture.md#transport-and-providers) |
| `required` | bool | false | A mod that fails to load or start ends the game (exit 125) instead of running without it | [doc](../contributing/architecture.md#loading-by-the-proxy-and-the-source-identity) |
| `logging` | bool | true | Writes the mod's log `mod-<pid>.log` beside the config | [doc](#the-config-file) |
| `max_log_mb` | integer 5..2000 | 200 | Size cap of the player diagnostics logs | [doc](#logs-and-diagnostics) |
| `presence_log_max_mib` | integer 1..32 | 8 | Size cap of the presence log (game provider only) | [doc](features/presence.md#pose-exchange) |
| `discovery_sha256` | string | required with provider `game` or `discovery` | The pinned executable's SHA-256; the mod refuses any other executable | [doc](features/presence.md#read-only-live-discovery) |
| `self_tick` | bool | false | The mod ticks itself, off the game thread (read-only pose reading) | [doc](features/presence.md#pose-exchange) |
| `game_thread` | bool | false | The mod's work runs on the game thread | [doc](features/presence.md#game-thread-dispatch-and-the-one-shot-actor-probe) |
| `puppet_probe` | bool | false | Allows the game calls that make and move bodies and the other in-game writes | [doc](features/presence.md#game-thread-dispatch-and-the-one-shot-actor-probe) |
| `lab_godmode` | bool | false | Lab only (refused in release builds): the porter kept alive (`godmode on`) in every settled world, for showcase screenshots | [doc](debug-menu.md#porter-invulnerability-godmode) |
| `mule_actor_pool` | integer | 0 | The MULE manager's actor pool, set at start-up (each MULE, Demens and soldier takes one entry): 0 is 512 with `puppet_probe` or the Strandbox, else the game's 256; at most 494, what the game's object registry holds (256..8192 accepted, clamped) | [doc](../../mod/game_offsets.md#the-mule-managers-actor-pool-crash-ov3) |
| `virtual_pad` | bool | false | Scripted input for test runs | [doc](../contributing/testing.md#live-test-commands-per-process-stamp-guarded) |
| `auto_continue` | bool | false | From the title screen, continues the last save with no menu input | [doc](../contributing/testing.md#live-test-commands-per-process-stamp-guarded) |
| `impairment` | bool | false | A 15..65 ms presence delivery delay, for runs that stand in for an internet link | [doc](#the-config-file) |
| `link` | string `none`, `internet`, `poor` | `none` | A stand-in link profile between two copies on one PC (`link.h`) | [doc](../contributing/testing.md) |
| `fault` | string `none`, `build`, `version`, `session` | `none` | A synthetic probe fault (synthetic provider only) | [doc](../contributing/testing.md#reproduce-in-the-sandbox) |
| `record_animation` | bool | false | Every animation sample sent also goes into the presence log (`coop-partner --replay-animation`) | [doc](../contributing/testing.md#a-stand-in-partner-for-one-game-copy-coop-partner) |
| `test_fast_timers` | bool | false | Shrinks the mod's polling, settle, retry and cooldown intervals; refused in release builds | [doc](fast-timers.md) |
| `discovery` | bool | false | The read-only discovery worker (exclusive with `self_tick` and the presence log) | [doc](features/presence.md#read-only-live-discovery) |
| `discovery_hz` | integer 1..20 | 10 | Discovery sampling rate | [doc](features/presence.md#read-only-live-discovery) |
| `discovery_max_mib` | integer 1..64 | 32 | Discovery log size cap | [doc](features/presence.md#read-only-live-discovery) |
| `discovery_animation_slots` | integer 0..32 | 0 | Animation slots the discovery log records | [doc](features/presence.md#read-only-live-discovery) |
| `discovery_*_rva` (eight keys, below) | integer | absent | Root RVAs for the discovery worker | [doc](features/presence.md#read-only-live-discovery) |

The eight discovery RVA keys: `discovery_player_rva`, `discovery_worldnode_rva`, `discovery_controller_rva`,
`discovery_animation_rva`, `discovery_vehicle_rva`, `discovery_bb_rva`, `discovery_velocity_rva`,
`discovery_angular_velocity_rva`.

### In-game pages, keys and tools

| Key | Type | Default | What it does | Doc |
|---|---|---|---|---|
| `help_page` | bool | false | Hold F1: the co-op keys on the game's caption | [doc](features/help-page.md) |
| `server_info` | bool | false | P: the server, its players and its rules | [doc](features/server-page.md) |
| `player_stats` | bool | false | The server's leaderboards on the server page; presence to the relay while alone | [doc](features/server-page.md#players-on-the-server-page) |
| `debug_menu` | bool | false | F7: the debug menu (test mode opens it too) | [doc](debug-menu.md) |
| `notices` | bool | false | Session notices in the game's info log | [doc](features/notices.md) |
| `test_mode` | object | absent (off) | Material crates and full gauges for testers; `{}` turns it on with every switch at its default | [doc](features/test-mode.md) |
| `test_mode.materials` | integer 0..254 | 85 (U) | The key that drops a set of material crates; 0: none | [doc](features/test-mode.md) |
| `test_mode.stamina`, `test_mode.blood`, `test_mode.battery` | bool | true | Keeps that gauge full; F3 switches it for the session | [doc](features/test-mode.md) |
| `route` | string `DSR1-...`, at most 4000 characters | absent | The route challenge this game runs | [doc](features/route-challenges.md) |
| `route_record_key` | integer 0..254 | 75 (K) | The key that starts and stops recording a route; 0: off | [doc](features/route-challenges.md) |
| `route_together` | bool | false | K at the start starts the challenge with the players near who run it too | [doc](features/route-challenges.md) |

### Jobs and Strandbox

| Key | Type | Default | What it does | Doc |
|---|---|---|---|---|
| `jobs` | bool | false; true in test mode | The job runner | [doc](features/jobs.md#in-the-mod) |
| `job` | string: `DSJ1-...` or `DSR1-...` (at most 120000 characters), or a file name of `jobs\` (a-z, 0-9, `_`, `-`, at most 48) | absent | A job loaded at the start | [doc](features/jobs.md#in-the-mod) |
| `job_mode` | string `coop`, `race`, `hostile` | the job's first mode | The mode `job` is loaded in | [doc](features/jobs.md#in-the-mod) |
| `job_actions` | string `message`, `weather`, `enemies`, `boss` | `enemies`; `boss` in test mode | The highest action tier a job may use here | [doc](features/jobs.md#interfaces-as-built-the-server) |
| `job_saves` | bool | false | Lets a job use actions that write the save | [doc](features/jobs.md#interfaces-as-built-the-server) |
| `job_arena_fallback` | bool | false | Lets a boss trap fall back to a private-room Boss Battle replay | [doc](features/jobs.md#interfaces-as-built-the-server) |
| `job_arena_bosses` | bool | false; true in test mode | Titan and whale boss traps: the boss's arena loaded where the porter is and the boss fought at the trap's place | [doc](features/jobs.md#titan-and-whale-traps) |
| `job_arena_preload_metres` | integer 0..5000 | 500 | The arena of a titan or whale trap ahead is loaded within this distance of its place; 0: when the trap fires | [doc](features/jobs.md#titan-and-whale-traps) |
| `job_token` | string, letters and digits, at most 64 | absent | The server's job token: its job policy, jobs by id, run reports, likes, publishing | [doc](features/jobs.md#interfaces-as-built-the-server) |
| `strandbox` | bool | false; true in test mode when `jobs` is on | Strandbox, the job editor (F7) | [doc](features/strandbox.md) |
| `strandbox_key` | integer 0..254 | 117 (F6) with `strandbox`, else 0 | Strandbox's own key, without the debug menu; 0: off | [doc](features/strandbox.md) |
| `job_board_key` | integer 0..254 | 0 (off) | A key of its own that shows the job board (F7's **Job board** without it) | [doc](features/jobs.md#the-job-board-as-built) |
| `hostile` | bool | false (also in test mode) | Consent to hostile mode: hostile races may be loaded, shoves sent and taken | [doc](features/jobs.md#hostile-mode) |
| `hostile_key` | integer 0..254 | 0 (off) | A key for the shove (`puppet.job shove` without it) | [doc](features/jobs.md#hostile-mode) |

With `job_token`, the server's job policy wins over `job_actions`, `job_saves` and `job_arena_fallback`, and its
`hostile` off turns `hostile` off.

### The players' own server

| Key | Type | Default | What it does | Doc |
|---|---|---|---|---|
| `online_server` | string `http://ADDRESS:PORT/path`, at most 120 characters | absent | The sign-in address the game's online layer uses | [doc](features/strand-server-client.md) |
| `strand_token` | string, letters and digits, at most 32 | absent | This player's notice token for the server's `/coop` reads and writes | [doc](features/strand-notices.md) |
| `strand_notices` | bool | false | Info-log lines about this player's builds on the server | [doc](features/strand-notices.md) |
| `offer_strand` | bool | false | Offers the save's own structures to the server | [doc](features/strand-server-client.md#offering-your-existing-strand) |
| `lost_cargo_notices` | bool | false | An info-log line when another player delivered this player's lost cargo | [doc](features/lost-cargo.md) |
| `build_received` | bool | false | Other players' structures the server hands the game are built at once | [doc](features/strand-server-client.md#received-structures-built) |
| `build_social` | bool | false | Builder names and likes on structures built at once | [doc](features/live-build.md#builder-names-and-likes-on-received-structures) |
| `server_world` | string, 4..32 letters and digits | absent | The server's id: only its structures stand in the world | [doc](features/server-world.md) |
| `free_build` | bool | false | Every rule on where a structure may stand is off | [doc](features/free-build.md) |
| `chat` | bool | false | Y: text chat through the server | [doc](features/chat.md#text-chat) |
| `quick_chat` | bool | false | Hold X: a wheel of eight fixed lines | [doc](features/chat.md#quick-chat-in-group-play) |
| `player_map` | bool | false | The other players on the game's map | [doc](features/player-map.md#players-on-the-map) |
| `player_hud` | bool | false | Far players as HUD markers | [doc](features/player-map.md#far-players-on-the-hud) |
| `group_markers` | bool | false | Map pins shared between players | [doc](features/map-markers.md) |
| `travel` | bool | false | **Go to player** on the server page | [doc](features/travel.md) |
| `player_colours` | bool | false | A colour per player on names, chat and pings | [doc](features/player-colours.md) |

### Other players and the relay

| Key | Type | Default | What it does | Doc |
|---|---|---|---|---|
| `relay` | string `ADDRESS:PORT` | absent | The relay other players are reached through | [doc](features/others.md) |
| `relay_key` | string, letters, digits, `-`, `_`, at most 32 | absent | The group's key, or this player's relay token on a server with player keys | [doc](#a-group-config-no-partner) |
| `relay_mode` | string `broadcast` | `broadcast` | Accepted only with the value `broadcast` (the only mode) | [doc](features/others.md#the-broadcast-mode) |
| `show_others` | string `everyone`, `friends`, `nobody` | `everyone` | Who of the players near this player is shown | [doc](#a-group-config-no-partner) |
| `others` | integer 0..32 | 0 | The most other players shown besides the partner; 0: off | [doc](features/others.md) |
| `others_gear` | bool | false | Each other player's gear copied onto his body | [doc](features/others.md#other-players-gear-and-carried-cases) |
| `others_carry` | integer 0..32 | 0 | Carried cases of the nearest N other players; 0: off | [doc](features/others.md#other-players-gear-and-carried-cases) |
| `others_weapon` | string | "" | With `others_gear`: where a weapon another player's set names hangs on his body: `hand` (`HLP_R_Hand`), `holster`, or a helper name `HLP_...`; "": off | [doc](features/others.md#a-weapon-in-a-stand-ins-hand-lab) |
| `body_detail_metres` | integer 0..10000 | 30 | Beyond this distance bodies cast no shadow and run no cloth simulation; 0: never | [doc](features/others.md#bodies-far-away) |
| `body_hide_metres` | integer 0..10000 | 0 | Beyond this distance bodies are hidden and shown as far players on the HUD; 0: never | [doc](features/others.md#bodies-far-away) |
| `body_rep_guard` | bool | true | The mod's bodies never run the inventory display for this porter's cargo; false only to compare | [doc](features/others.md) |
| `others_vehicles` | bool | false | Other players' trucks and bikes shown, and ridden along | [doc](features/vehicles.md#vehicles-in-group-play) |
| `others_carts` | bool | false | The floating carriers other players tow, shown | [doc](features/vehicles.md#floating-carriers-in-group-play) |
| `rider_pose` | bool | false | A porter riding along sits in the cab in the game's riding pose | [doc](features/vehicles.md) |
| `vehicle_push` | bool | false | Driving into another player's vehicle moves this porter's vehicle out of its box | [doc](features/vehicles.md) |
| `others_death_pose` | bool | false | Collapse, lying and respawn for other players' bodies | [doc](features/death-animation.md) |
| `spectate` | bool | false | Watch another player's delivery | [doc](features/spectate.md) |
| `gestures` | bool | false | NumPad 1-5 play one of the game's in-game gestures | [doc](features/gestures.md) |

### Group play features

| Key | Type | Default | What it does | Doc |
|---|---|---|---|---|
| `group_cargo` | bool | false | Retired in 0.3.5 (the crate sharing); accepted and ignored so that an older config loads | [doc](features/group-cargo.md) |
| `case_ledger` | bool | true in group play | Cargo and story cargo set down, picked up and delivered through the server's case ledger (one real object per case); on whenever `online_server`, `strand_token`, `game_thread` and `puppet_probe` are set and there is no `peer`; `false` switches it off (cargo and story cargo are then not shared, each game keeps its own), `true` without those is refused; with `group_handover` H on a ledger case is the ledger's `give` (no offer); a carried case freed by the game while its porter is down is `lose`, a used one `gone`; needs the server's rule `cargo` | [doc](features/group-cargo.md#the-case-ledger-case_ledger) |
| `share_world_cargo` | bool | true with `case_ledger` | Map-placed cargo (`w<GUID>`) and generated lost cargo (`g<generator>.<seed>`) are one case for the group: the first porter to take it claims it, every other game deletes its copy of that round and keeps it deleted; `false` keeps each game's own; `true` requires `case_ledger` | [doc](features/group-cargo.md#generated-lost-cargo-share_world_cargo) |
| `case_markers` | bool | true with `case_ledger` | The cases of this game's shared story orders: on the HUD where they lie on the ground near the porter, and a pin on the map for each; a friend's marker gains the cases he holds; `player_hud` and `player_map` each gate their half; `true` requires `case_ledger` | [doc](features/story-case-markers.md) |
| `group_handover` | bool | false | H hands held cargo to the nearest other player, the server deciding each step | [doc](features/cargo-handover.md#handing-cargo-over-in-group-play) |
| `handover_prompt` | bool | `group_handover` | The next H hand-over action in the native action HUD, keyboard/mouse only | [doc](features/cargo-handover.md#handing-cargo-over-in-group-play) |
| `handover_key` | integer 1..254 | 72 (H) | The hand-over key | [doc](features/cargo-handover.md#handing-cargo-over-in-group-play) |
| `group_load` | bool | false | The hand-over key next to another player's vehicle loads the cargo onto it | [doc](features/cargo-handover.md#loading-cargo-onto-another-players-vehicle) |
| `parked_vehicles` | bool | false | Vehicles left for the others, real and drivable there | [doc](features/vehicles.md#vehicles-left-for-the-others) |
| `group_enemies` | bool | false | MULEs down and camps alarmed shared through the server | [doc](features/enemies.md#the-worlds-enemies-in-group-play) |
| `group_enemy_positions` | bool | false | MULEs in the same place: one game per enemy group says where | [doc](features/enemies.md#mules-in-the-same-place-in-group-play) |
| `group_gazer_authority` | bool | false | The world's gazers notice every Sam: each is run by the game of the Sam it notices | [doc](features/enemies.md#gazers-that-notice-every-sam-group_gazer_authority) |
| `group_enemy_authority` | bool | false | The world's camp MULEs and Demens react to every Sam: each member is run by the game of the Sam it engages | [doc](features/enemies.md#mules-that-react-to-every-sam-group_enemy_authority) |
| `group_voidouts` | bool | false | Voidout craters through the server | [doc](features/voidouts.md) |
| `group_replays` | bool | false | Boss Battle replays started together, one boss life | [doc](features/story-bosses.md#boss-battle-replays-together) |
| `group_bosses` | bool | false | Story bosses fought together, one authoritative health bar | [doc](features/story-bosses.md#story-bosses-together) |
| `group_boss_replays` | bool | false | A private-room Boss Battle replay is shared as a story boss too | [doc](features/story-bosses.md#boss-battle-replays-as-story-bosses) |
| `group_boss_higgs`, `group_boss_cliff` | bool | false | Experimental human story boss health readers | [doc](features/story-bosses.md#story-bosses-together) |
| `group_boss_higgs_unit_rva` | integer, 8-aligned, at most 32 bits | 65190008 (`0x3e2b878`) | Higgs's actor-unit vtable RVA; 0: unknown, refuse | [doc](features/story-bosses.md#story-bosses-together) |
| `group_boss_cliff_unit_rva` | integer, 8-aligned, at most 32 bits | 65185968 (`0x3e2a8b0`) | Cliff's actor-unit vtable RVA; 0: unknown, refuse | [doc](features/story-bosses.md#story-bosses-together) |
| `group_footpaths` | bool | false | The game asks again for other players' walked paths when the server has new ones | [doc](features/enemies.md#the-worlds-enemies-in-group-play) |
| `group_roads` | bool | false | The others' paver materials given into this game's pavers | [doc](features/enemies.md#the-worlds-enemies-in-group-play) |
| `group_materials` | bool | false | Materials and repairs on shared structures | [doc](features/structure-upkeep.md#materials-and-repairs-on-shared-structures) |
| `group_wear` | bool | false | Timefall wear on shared structures kept in step | [doc](features/structure-upkeep.md#timefall-wear-kept-in-step) |
| `group_signs` | bool | false | Signs other players put up stand here within seconds | [doc](features/signs.md) |
| `group_ziplines` | bool | false | Zipline links checked and repaired, own zipline levels said | [doc](features/ziplines.md) |
| `group_board` | bool | false | Read-only delivery summaries on the server and player pages | [doc](features/delivery-board.md) |
| `group_orders` | bool | false | Standard orders taken together at one terminal | [doc](features/group-orders.md) |
| `share_story_cases` | bool | true with `case_ledger` and `group_orders`, else false | Split cases of main/sub orders already under way here (the ledger's story units); `false` opts out; `true` requires `group_orders` | [doc](features/group-orders.md#shared-story-cases) |
| `story_take_cases`, `story_last_case`, `story_delivered_cargo` | string | none | Retired in 0.3.5 (the story cargo choices of the old transport); accepted with any text and ignored, with or without `share_story_cases`. The ledger keeps each case as one object | [doc](features/group-orders.md#shared-story-cases) |
| `story_dialogs` | bool | true with `share_story_cases` | The early-finish questions as dialogs of the game's own: a friend's question (Agree, Decline, Later) and your own wait (Withdraw, Keep waiting). Written by the launcher in group play (`story_dialogs=0` in `launcher.ini` turns it off). Requires `share_story_cases`. |
| `story_early_finish` | string `allow`, `ask`, `all` | `allow` | Hand in a shared story order with cases missing: as the game allows, only when the friends who have the order agree, or only with every case; requires `share_story_cases`; the server's rule `story_early_finish` may override it | [doc](features/group-orders.md#finishing-early) |
| `cutscene_skip` | string `each`, `majority`, `all`, `host` | `each` | How the players in one cutscene skip it; the server's rule `cutscene_skip` may override it | [doc](features/cutscene-vote.md) |
| `cutscene_vote_seconds` | int 10..120 | 60 | How long a vote waits for the others, and the longest the ready phase waits | [doc](features/cutscene-vote.md) |
| `cutscene_window_seconds` | int 10..600 | 120 | Players who enter the same cutscene within this many seconds of each other form a group | [doc](features/cutscene-vote.md) |
| `cutscene_together` | bool | false | Wait for the players near before a cutscene starts. Not used yet: nothing in the mod acts on it, and the launcher has no control for it | [doc](features/cutscene-vote.md) |
| `group_together` | bool | false | Deliveries made with players near credited through the server | [doc](features/deliveries-together.md) |
| `group_pings` | bool | false | B pings, L likes the nearest other player | [doc](features/pings.md) |
| `group_signals` | bool | false | Players near who are down, caught or calling, told by name | [doc](features/signals.md) |
| `group_shout` | bool | false | With `group_signals`: a call voiced on the caller's body | [doc](features/signals.md) |
| `group_rescue` | bool | false | N gives a downed or caught player within 3 m blood | [doc](features/rescue.md#blood-for-a-downed-or-caught-player) |
| `group_pull_free` | bool | false | N assists an active BT struggle before giving blood | [doc](features/rescue.md#helping-a-caught-player-struggle-free) |
| `group_scan` | bool | false | Odradek scans sent to the players near, theirs told and shown | [doc](features/odradek-scan.md) |
| `group_roster` | bool | false | Hold O for the player list | [doc](features/roster.md) |
| `story_panel` | bool | false (launcher: on in group play) | Story order strip and held group panel, drawn with the game's own text | [doc](features/story-panel.md) |
| `status_screen` | bool | true | The mod status screen: what runs, what is not working and why; a short notice when a feature stops working | [doc](features/status-screen.md) |
| `status_key` | int | 116 (F5) | Virtual-key code that opens the status screen and turns its pages; 0: no key; needs `status_screen` | [doc](features/status-screen.md) |
| `story_panel_key` | int | 115 (F4) | Virtual-key code of the held group panel; needs `story_panel` | [doc](features/story-panel.md) |
| `story_card_terminal` | bool | true | The hand-in card at the terminal's menu; needs `story_panel` | [doc](features/story-panel.md#the-two-cards) |
| `story_card_cutscene` | bool | true | The vote card during a group cutscene vote; needs `story_panel` | [doc](features/story-panel.md#the-two-cards) |
| `group_carry` | bool | false | H carries a player near who is down or caught | [doc](features/carrying-players.md) |
| `host_fights` | bool | false | A catcher fight in this game is offered to the players near | [doc](features/fights.md#fights-with-visitors) |
| `join_fights` | bool | false | This game joins a fight it is offered, as a visitor | [doc](features/fights.md#fights-with-visitors) |
| `fight_handoff` | bool | false | Several visitors and ownership hand-off | [doc](features/fights.md#several-fight-visitors-and-ownership-hand-off) |

### Two-player link (legacy)

| Key | Type | Default | What it does | Doc |
|---|---|---|---|---|
| `partner` | string `off`, `peer`, `own` | `off` | How the partner is shown from the start | [doc](features/two-player-link.md#the-partner-from-the-start) |
| `partner_marker` | bool | false | The partner's map pin and pings from the start | [doc](features/two-player-link.md#the-partner-from-the-start) |
| `partner_vehicle` | bool | false | The partner's vehicle drawn under him while he rides | [doc](features/two-player-link.md#riding-along-on-the-partners-truck) |
| `passenger_key` | integer 0..254 | 74 (J) | Next to the partner's truck, gets on and off; 0: off | [doc](features/two-player-link.md#riding-along-on-the-partners-truck) |
| `partner_cart` | bool | false | The floating carriers the partner tows, made and moved here | [doc](features/two-player-link.md) |
| `partner_gear` | bool | false | The porter's visible gear copied onto the partner's body | [doc](features/two-player-link.md#the-partners-gear) |
| `carry_visual` | bool | false | Send what the porter carries, show what the partner carries | [doc](features/two-player-link.md#what-the-partner-carries) |
| `partner_tag` | bool | false | The partner's name over his body (and other players' names) | [doc](features/two-player-link.md#the-partners-name-over-his-body) |
| `partner_likes` | bool | false | L gives the partner a like | [doc](features/two-player-link.md#likes-for-the-partner) |
| `partner_poses` | bool | true | A downed or caught partner in the game's own poses; false: laid flat | [doc](features/two-player-link.md) |
| `partner_animation` | bool | true | The partner's own animation controls on his body | [doc](features/two-player-link.md) |
| `partner_shout` | bool | false | The partner's shout is a voice line from his body here | [doc](features/two-player-link.md#shout-scan-and-vitals-for-the-partner) |
| `partner_shout_voice` | integer 0..15 | 0 | Which of the body's sentence containers a shout plays | [doc](features/two-player-link.md#shout-scan-and-vitals-for-the-partner) |
| `partner_scan` | string `off`, `notice`, `pulse` | `off` | The partner's Odradek scan: an info-log line, or also the scanner pulse | [doc](features/two-player-link.md#shout-scan-and-vitals-for-the-partner) |
| `partner_vitals` | bool | false | Blood, stamina and load state after the name on the partner's tag | [doc](features/two-player-link.md#shout-scan-and-vitals-for-the-partner) |
| `share_enemies` | bool | false | A MULE one player puts down is down in the partner's game too | [doc](features/two-player-link.md#shared-mules-bts-orders-and-roads) |
| `share_orders` | bool | false | A standard order taken on, completed or given up does the same for the partner | [doc](features/two-player-link.md#shared-mules-bts-orders-and-roads) |
| `share_order_units` | bool | false | A cargo unit one player hands in is delivered for the partner too | [doc](features/two-player-link.md#shared-mules-bts-orders-and-roads) |
| `share_roads` | bool | false | Auto-paver deliveries and roads count in the partner's game too | [doc](features/two-player-link.md#shared-mules-bts-orders-and-roads) |
| `share_saved_structures` | bool | false | On joining, the save's structures are built in the partner's world too | [doc](features/two-player-link.md) |
| `share_environment` | string `off`, `host`, `rain` | `off` | The host's time and rain, or its rain only | [doc](features/two-player-link.md#shared-time-rain-and-environment) |

## Rules checked when the config is read

The mod reads the config with a deliberately small, strict parser (`mod/config.cpp` `parseConfig`) and refuses to start
with the first rule broken, giving that rule as the reason; the messages below are the ones it gives. `KEY` stands for
the key concerned. A virtual-key code is a Windows virtual-key number.

Form of the file:

- `config exceeds 8192 bytes`
- `malformed config JSON`
- `config strings require unescaped printable ASCII`
- `only test_mode may be an object`
- `duplicate test_mode key`
- `duplicate config key`
- `trailing JSON`
- `unknown config key: KEY`
- `missing/string expected: KEY`
- `invalid integer: KEY`
- `boolean expected`
- `distinct slots 0..15 required`
- `nonzero session required`
- `a config without peer (no partner) requires server`
- `a loopback peer needs a loopback bind`
- `invalid role/provider/nickname`
- `invalid probe fault`
- `probe faults require synthetic provider`
- `F2 is reserved for the bug marker`
- `provider game requires self_tick true or game_thread true`
- `pinned executable SHA-256 required (discovery_sha256)`
- `unknown test_mode key: KEY`

Values and combinations:

- `test_mode takes booleans and numbers`
- `test_mode must be an object`
- `peer must be a numeric unicast IPv4 address`
- `server must be a numeric unicast IPv4 address`
- `role requires peer (a partner)`
- `KEY requires peer (a partner)`
- `partner requires peer (a partner)`
- `udp_port must be 1024..65535`, `peer_udp_port must be 1024..65535`, `udp_port and peer_udp_port go together`
- `bind must be a numeric unicast IPv4 address`
- `max_log_mb must be 5..2000`
- `link must be none, internet or poor`
- `discovery requires game provider`
- `discovery pinned SHA-256 required`
- `game_thread requires game provider, no discovery or self_tick`
- `puppet_probe requires game_thread and required true`
- `share_environment must be off, host or rain`
- `share_environment host/rain requires game_thread, puppet_probe, required and explicit role`
- `auto_continue requires game_thread`
- `partner must be off, peer or own`
- `partner peer/own requires puppet_probe and an explicit role`
- `KEY must be 0..10000`
- `passenger_key must be a virtual-key code 0..254 (0: off)`
- `route_record_key must be a virtual-key code 0..254 (0: off)`
- `route_record_key is another co-op key (passenger_key)`
- `route must be a challenge string (DSR1-...)`
- `route requires the game provider`
- `help_page requires the game provider and game_thread`
- `debug_menu requires the game provider and game_thread`
- `server_info requires the game provider and game_thread`
- `partner_shout_voice must be 0..15`
- `partner_scan must be off, notice or pulse`
- `lab_godmode requires puppet_probe (lab only)`
- `lab_godmode is refused in release builds (lab only)`
- `partner_marker requires puppet_probe`
- `partner_vehicle requires puppet_probe`
- `partner_likes requires puppet_probe`
- `notices require the game provider and game_thread`
- `partner_tag requires puppet_probe`
- `partner_shout, partner_scan and partner_vitals require puppet_probe`
- `online_server requires the game provider and game_thread`
- `online_server must be http://ADDRESS:PORT/path on loopback, at the partner's address or at the listed server`
- `strand_notices requires online_server (http://ADDRESS:PORT[/PREFIX]/auth/ds)`
- `strand_notices requires strand_token (letters and digits, at most 32)`
- `travel requires strand_token`
- `strand_token requires strand_notices, offer_strand, chat, player_map, server_world, lost_cargo_notices, group_footpaths, group_markers, player_stats, travel, group_voidouts, group_ziplines, group_roster or player_colours`
- `lost_cargo_notices requires online_server (http://ADDRESS:PORT[/PREFIX]/auth/ds) and strand_token`
- `free_build requires the game provider and game_thread`
- `player_hud requires player_map`
- `player_map requires online_server and strand_token`
- `player_map requires the game provider and game_thread`
- `group_markers requires online_server, strand_token, the game provider and game_thread, and no peer (group play)`
- `server_world is the server's id: 4 to 32 letters and digits`
- `server_world requires online_server and strand_token`
- `server_world requires the game provider and game_thread`
- `chat requires online_server and strand_token`
- `chat requires the game provider and game_thread`
- `player_stats requires online_server and strand_token`
- `quick_chat requires chat`
- `offer_strand requires online_server (http://ADDRESS:PORT[/PREFIX]/auth/ds)`
- `offer_strand requires strand_token (letters and digits, at most 32)`
- `build_received requires online_server`
- `group_enemies requires online_server, strand_token, game_thread and puppet_probe, and no peer (group play)`
- `group_voidouts requires online_server, strand_token, game_thread and puppet_probe, and no peer (group play)`
- `group_replays requires group_enemies (the server's world events)`
- `group_footpaths requires online_server, strand_token and game_thread, and no peer (group play)`
- `group_roads requires online_server and game_thread, and no peer (group play)`
- `group_materials requires online_server, strand_token and game_thread, and no peer (group play)`
- `group_wear requires online_server, strand_token and game_thread, and no peer (group play)`
- `group_signs requires online_server, strand_token and game_thread`
- `group_ziplines requires build_received, strand_token, game_thread and puppet_probe, and no peer (group play)`
- `case_ledger requires online_server, strand_token, game_thread and puppet_probe, and no peer (group play)`
- `share_world_cargo requires case_ledger`
- `case_markers requires case_ledger`
- `parked_vehicles requires online_server, strand_token, game_thread and puppet_probe, and no peer (group play)`
- `group_board requires online_server, strand_token, game_thread and puppet_probe, and no peer (group play)`
- `group_orders requires online_server, strand_token, game_thread and puppet_probe, and no peer (group play)`
- `share_story_cases requires group_orders`
- `story_early_finish must be allow, ask or all`
- `story_early_finish requires share_story_cases`
- `story_dialogs requires share_story_cases`
- `cutscene_skip must be each, majority, all or host`
- `cutscene_vote_seconds must be 10 to 120`
- `cutscene_window_seconds must be 10 to 600`
- `cutscene_skip`, `cutscene_vote_seconds`, `cutscene_window_seconds` and `cutscene_together` require online_server and strand_token, and no peer (group play)
- `build_social requires build_received and game_thread`
- `others must be 0..32`
- `others requires puppet_probe`
- `others_carts requires puppet_probe, others and no peer (group play)`
- `others_vehicles requires puppet_probe, others and no peer (group play)`
- `rider_pose requires passenger_key and partner_vehicle or others_vehicles`
- `vehicle_push requires others_vehicles`
- `others_death_pose requires puppet_probe, others and no peer (group play)`
- `relay must be ADDRESS:PORT (numeric IPv4) on loopback, at the partner's address or at the listed server`
- `relay requires others`
- `relay requires a nonzero player_id`
- `relay requires relay_key (letters, digits, - and _, at most 32)`
- `relay_mode must be broadcast`
- `relay_mode pairs was removed in 0.3.5: use broadcast (or leave relay_mode out)`
- `show_others must be everyone, friends or nobody`
- `relay_key, relay_mode, show_others and player_id require relay`
- `fight_handoff requires host_fights or join_fights`
- `travel requires group play, game_thread, game provider and online_server`
- `group_enemy_positions requires group_enemies and others (group play)`
- `group_enemy_authority requires group_enemies and others (group play)`
- `group_gazer_authority requires group_enemy_authority`
- `spectate requires others, relay, game_thread and puppet_probe, and no peer (group play)`
- `group_pings requires others, game_thread and puppet_probe, and no peer (group play)`
- `group_signals requires others, game_thread and puppet_probe, and no peer (group play)`
- `group_shout requires group_signals`
- `group_handover requires others, online_server, strand_token, game_thread and puppet_probe, and no peer (group play)`
- `handover_key requires group_handover`
- `handover_key must be a virtual-key code 1..254`
- `handover_key is another co-op key (passenger_key or route_record_key)`
- `handover_key is a key co-op or the game already uses`
- `group_load requires group_handover and others_vehicles or others_carts`
- `route_together requires others, no peer (group play) and route_record_key`
- `group_pull_free requires others, game_thread and puppet_probe, and no peer (group play)`
- `group_rescue requires others, game_thread and puppet_probe, and no peer (group play)`
- `gestures requires game_thread, puppet_probe and partner_animation (the others see a gesture through it)`
- `group_scan requires others, game_thread and puppet_probe, and no peer (group play)`
- `group_together requires others, game_thread, puppet_probe, online_server and strand_token, and no peer (group play)`
- `group_roster requires others, game_thread and puppet_probe, and no peer (group play)`
- `story_panel requires game_thread and no peer (group play)`
- `status_key requires status_screen`
- `status_key must be a virtual-key code 0..254 (0: off)`
- `status_key is a key co-op or the game already uses`
- `story_panel_key requires story_panel`
- `story_panel_key must be a virtual-key code 1..254`
- `story_panel_key is a key co-op or the game already uses`
- `story_card_terminal and story_card_cutscene require story_panel`
- `group_carry requires others, game_thread and puppet_probe, and no peer (group play)`
- `host_fights and join_fights require the game provider and game_thread`
- `group_bosses requires others, game_thread and puppet_probe, and no peer (group play)`
- `group_boss_replays requires group_bosses`
- `group_boss_higgs and group_boss_cliff require group_bosses`
- `KEY must be an aligned 32-bit RVA (0 = unknown)`
- `partner_gear requires game provider`
- `carry_visual requires game provider`
- `others_carry must be 0..32` (others)
- `others_weapon is "hand", "holster" or a helper name HLP_...`
- `others_weapon requires others_gear (the weapon is one of the copies on the body)`
- `others_carry requires others_gear (the cases hang on the copy of the backpack)`
- `others_gear requires others and the game provider`
- `virtual_pad requires a ticking mod (self_tick or game_thread), no discovery and required true`
- `discovery is exclusive with self_tick and presence`
- `presence log requires game provider`
- `presence_log_max_mib must be 1..32`
- `discovery budget bounds`
- `test_mode KEY must be true or false`
- `test_mode materials must be a virtual-key code 0..254 (0: none)`
- `test_mode materials: that key is the co-op mod's own (F1, F2, F3, F7, P, Y, Tab, B, L, N or the passenger key) or a mouse button or modifier`
- `test_mode requires the game provider and game_thread`
- `test_mode materials requires puppet_probe (the game's cargo calls)`
- `player_colours requires group broadcast, game_thread, online_server and strand_token`
- `test_fast_timers is refused in release builds`
- `jobs requires the game provider and game_thread`
- `job and job_mode require jobs`
- `job must be a job string (DSJ1-...), a route challenge (DSR1-...) or a file name of jobs\ (a-z, 0-9, _, -)`
- `job_mode must be coop, race or hostile`
- `hostile requires jobs (a hostile race is a job's run)`
- `hostile_key must be a virtual-key code 0..254 (0: off)`
- `hostile_key requires hostile`
- `job_mode hostile requires hostile`
- `job_actions must be message, weather, enemies or boss`
- `job_token requires jobs and online_server (http://ADDRESS:PORT[/PREFIX]/auth/ds); letters and digits, at most 64`
- `strandbox_key must be a virtual-key code 0..254 (0: off)`
- `strandbox requires jobs (its dry run is the job runner)`
- `strandbox_key requires strandbox`
- `job_board_key must be a virtual-key code 0..254 (0: off)`
- `job_board_key requires jobs`

`travel` is checked for more than its message names: it requires `server_info`, `puppet_probe`, the relay,
group play (no `peer`), `game_thread`, the game provider and an `online_server` address with
the server's API path, and `strand_token`.

Keys that test mode's `materials` and `handover_key` may not take (`testKeyRefused`): the mouse buttons, Tab, Enter,
Escape, Shift, Ctrl, Alt, F1, F2, F3, F7, B, L, P, X, Y and N.

## Retired keys

`story_resync`, `story_key`, `share_story_orders`, `share_order_load`, `share_rewards`, `share_enemy_positions`,
`enemy_position_pull`, `enemy_position_goal`, `join_at_host`, `join_move`, `progress_mismatch` and `body_update_link`
are accepted and ignored since 0.3.5, so an old config still loads. In a group config every `share_*` key that is not
`false` is still refused. `relay_mode` is accepted only with the value `broadcast`.

## The config file

Place an exclusively copied (never linked) mod in
`<instance>/redirect-data/mod/mod.dll`, config at `mod.json` beside it:

```json
{"role":"host","peer":"127.0.0.1","slot":0,"peer_slot":1,
 "nickname":"porter0","provider":"synthetic","session":8127391,
 "logging":true,"required":true,"impairment":false,"fault":"none"}
```

The client swaps role and slots and uses the same freshly generated nonzero
session. A cryptographic OS nonce is generated independently per process. The
nickname is local configuration only; protocol 1 has no nickname field. The strict
flat JSON schema rejects duplicate/unknown keys, invalid numbers/types, trailing
content, escapes/non-ASCII strings and configs over 8192 bytes (4096 until route challenges). Config strings
have no path authority. Logging exclusively creates `mod-<pid>.log` beside config;
that directory must already exist, be private, and under redirect-data when
loaded by the proxy. Config/log ancestors reject symlinks/reparse points and files
with multiple links. Logs are never truncated; each line is written at once (a reader sees it and a game crash keeps
it) and flushed to the disk only at close (`mod/modlog.h`); a line that cannot be written is counted (`log_dropped` in the
status) and never stops the mod. Setting logging false
retains stderr/debug diagnostics. Trusted quiescent instance trees are required;
concurrent rename/replace races are not supported.

## Logs and diagnostics

Player diagnostics are always recorded separately in
`%LOCALAPPDATA%\OpenStrand\logs\`; `max_log_mb` accepts 5–2000
(default 200). Legacy instance logs and presence JSONL remain available to
existing tools. See [shared diagnostics](../../common/README.md)
for the chain format, pruning, crash recorder and platform limitations.
For lab/smoke runs only, `"test_fast_timers": true` shrinks mod polling,
settle, retry, and cooldown intervals (off by default; refused in release
builds and by `avrt.dll`); see [fast-timers.md](fast-timers.md).

## A group config (no partner)

A config **without `peer`** has no partner: the player is in a group that meets on the players' own server. Such a
config names the server instead:

```json
{"server":"100.90.1.2","slot":0,"nickname":"Porter","provider":"game","session":305419896,
 "required":true,"logging":true,"game_thread":true,"puppet_probe":true,"partner_tag":true,"help_page":true,"server_info":true,
 "others":15,"relay":"100.90.1.2:49100","relay_key":"w305419896","player_id":281474976710657,
 "online_server":"http://100.90.1.2:49100/w305419896/auth/ds","discovery_sha256":"<the pinned hash>"}
```

- `peer`: absent: this is what makes it a group config. With `peer` everything is as before
- `server`: required without `peer`: the server's numeric unicast IPv4 address (`127.0.0.1` for the player who runs it).
  Also allowed beside `peer`, for a partner and a server on a third PC
- `relay`, `online_server`: their address must be loopback, the partner's (`peer`) or exactly `server`; anything else is
  refused when the config is read
- `session`: the group's number: every player of a group has the same one (each pair's core session is derived from it
  and the two ids)
- `player_id`: this player's number on the relay, 1 to 999999999999999 (the parser takes integers of at most 15 digits).
  It must be stable and say nothing about the player: the launcher makes it once from 49 random bits and keeps it in its
  settings; it is never the Steam id. On a server that takes player keys it is the number made from the player's key
  ([Identity](server-api.md#identity-keys-and-request-signing)). The relay refuses a second game with an id that is in
  use
- `relay_key`: the group's key, the one the server was started with; on a server that takes player keys, this player's
  relay token, which the launcher takes from the server just before the game starts (the same field, at most 32 letters
  and digits)
- `online_server` (group): `http://SERVER:PORT/KEY/auth/ds`; on a server that takes player keys
  `http://SERVER:PORT/KEY/t/TICKET/auth/ds`, with the sign-in ticket the launcher took (good for 30 minutes until the
  game signs in). The mod passes the address on as it is
- `strand_notices`, `strand_token`: with `online_server`: lines in the game's info log about this player's builds on the
  server, read with the notice token the launcher took ([Strand notices](features/strand-notices.md)); the launcher
  writes both
- `build_received`: with `online_server`: other players' structures that server hands the game are built at once,
  without the game's range, placement and area checks ([Received structures
  built](features/strand-server-client.md#received-structures-built)); off by default; the launcher writes it in group
  play from its setting (on unless the player turns it off); live: served bridges are built straight from the answer;
  received rain shelters were still removed before the area check was skipped (2026-11-17, not run since)
- `build_social`: with `build_received` and `game_thread`: the structures built at once carry their builder's name and
  the server's like count, and the game reads its like history every 3 s, so likes others give reach the builder at once
  ([Builder names and likes on received
  structures](features/live-build.md#builder-names-and-likes-on-received-structures)); off by default; the launcher
  writes it whenever it writes `build_received` on; not run in a game
- `offer_strand`: with `online_server` and `strand_token`: the structures this player's save already holds are offered
  to that server through the game's own upload, one at a time, while the server says his older strand may be ([Offering
  your existing strand](features/strand-server-client.md#offering-your-existing-strand)); off by default; the launcher
  writes it on in group play with `strand_token`, so the player's `offer_old` on that server decides; live: all 26 own
  structures of an Episode 3 save offered in about 3 minutes
- `help_page`: hold F1: the co-op keys on the game's common telop ([The F1 page](features/help-page.md)). The launcher
  turns it on
- `chat`: Y: text chat through the server ([Text chat](features/chat.md#text-chat)); requires `online_server` and
  `strand_token`. The launcher turns it on with the notice token
- `quick_chat`: hold X: quick-chat wheel of eight fixed lines ([Quick chat in group
  play](features/chat.md#quick-chat-in-group-play); Y is taken by text chat); requires `chat`. Off by default; the
  launcher writes it beside `chat` when the player turned on **Quick chat wheel** under **Group settings** (`quick_chat=1` in `launcher.ini`)
- `server_info`: P: the server, who is online and its rules on the game's common dialogue ([The server
  page](features/server-page.md#the-server-page)). The launcher turns it on
- `player_map`: the other players on the game's map ([Players on the map](features/player-map.md#players-on-the-map));
  requires `online_server`, `strand_token`, the game provider and `game_thread`. The launcher turns it on with the
  notice token
- `group_markers`: the pins each player puts on his map shown on the others' maps ([Map markers
  shared](features/map-markers.md)); requires `online_server`, `strand_token`, the game provider, `game_thread` and no
  `peer`. Off by default; the launcher writes it when it is chosen on Group settings
- `case_markers`: the cases of this game's shared story orders marked on the HUD where they lie on the ground and pinned
  on the map ([Story cases on the map](features/story-case-markers.md)); on with `case_ledger`; `player_hud` and
  `player_map` each gate their half. The launcher writes the choice on Group settings with the case ledger
- `server_world`: the server's id: only that server's structures stand in the world ([A world that is the
  server's](features/server-world.md)); requires `online_server`, `strand_token`, the game provider and `game_thread`.
  The launcher sets it from the server's rule `world`
- `test_mode`: the launcher writes `{}` when the server's rules say `test_mode` on ([Test mode](features/test-mode.md)):
  material crates on U; blood, stamina and battery kept full, switched with F3
- `relay_mode`: `"broadcast"` is the only mode ([Other players](features/others.md)); an old config that says it
  loads, `"pairs"` is refused (the pairs mode was removed in 0.3.5), and the key may be left out; requires `relay`
- `show_others`: `"everyone"` (default), `"friends"` or `"nobody"`: who of the players near this player the server shows
  him (broadcast only, sent in every HELLO; [How many players one player
  sees](server-api.md#near-cap-selection-and-viewer-choice)). The server's own record of his choice, set from the
  launcher, comes first; `friends` needs a server with player keys. A server from
  before this refuses a HELLO with anything but everyone
- `group_pings`: B pings where this porter stands, L likes the nearest other player within 25 m, through the broadcast
  relay ([Pings and likes in group play](features/pings.md)); requires `others`,
  `game_thread` and `puppet_probe`. Off by default; the launcher does not write it yet
- `group_signals`, `group_shout`: the players near who are down, caught by BTs or calling out, told in the info log by
  name, and their blood and stamina on their tags; with `group_shout` a call within 80 m voiced on the caller's body
  ([Signals of the players near in group play](features/signals.md)); `group_signals` has the rule of `group_pings`,
  `group_shout` needs it. Off by default; the launcher does not write them yet
- `group_handover`, `handover_key`: H hands the cargo this porter holds to the nearest other player within 4 m, and
  takes what one offers him, the server deciding each step ([Handing cargo over in group
  play](features/cargo-handover.md#handing-cargo-over-in-group-play)); requires `others`,
  `online_server`, `strand_token`, `game_thread` and `puppet_probe`. `handover_key`: another virtual-key code than H
  (not another co-op key). Off by default; the launcher does not write it yet
- `group_load`: The hand-over key next to another player's truck, bike or floating carrier loads the cargo held onto it,
  in its owner's game ([Loading cargo onto another player's
  vehicle](features/cargo-handover.md#loading-cargo-onto-another-players-vehicle)); requires `group_handover` and
  `others_vehicles` or `others_carts`. Off by default; the launcher writes it when it is chosen on Group settings
- `handover_prompt`: on by default with `group_handover`. Shows the next H action and the other player's name in two
  native HUD rows, only with keyboard/mouse and `handover_key` 72 (H). Controller input, another owner of H, an offer
  still being sent or no hand-over action hides both rows. Turning it off leaves hand-over and info-log notices active.
  A pin mismatch or HUD refusal hides the prompt and logs its reason, with a reminder every 60 s while it persists.
  `mod_status.handover_prompt` reports `on` (both config switches), `showing` (the renderer applied the pair), and
  `last_refusal` (the most recent HUD refusal; empty after successful display).
- `group_rescue`: N gives a downed or caught player within 3 m a quarter of this porter's maximum blood, through the
  broadcast relay ([Blood for a downed or caught player](features/rescue.md#blood-for-a-downed-or-caught-player));
  requires `others`, `game_thread` and `puppet_probe`. Off by default; the launcher does not
  write it yet
- `group_bosses`: story bosses fought together in group play ([Story bosses
  together](features/story-bosses.md#story-bosses-together)): players near each other in the same `BossBattle` share one
  authoritative boss health bar over the broadcast relay's fight channel (kinds 110–114), with nearest-player ownership,
  hand-off, and safe refusal for unrecognised boss types; requires `others`, `game_thread`
  and `puppet_probe`, and no `peer`. Off by default; the launcher writes it when it is chosen on Group settings
- `group_boss_replays`: with `group_bosses`: a private-room Boss Battle replay (fact 12) is shared as a story boss too,
  so a BT boss (whale, titan) can be fought together on demand, without a save at that point of the story ("Story bosses
  together", "Boss Battle replays as story bosses"). With `group_replays` on as well, that feature still shares the
  start but leaves the boss's life to `group_bosses`. Off by default; for tests and later for players
- `group_boss_higgs`, `group_boss_cliff`: experimental human story boss health, separately enabled per kind; require
  `group_bosses`. Both **false by default**, pending live verification. Higgs covers `HiggsFistfight`, `M650Beach` and a
  bare `BossBattle` with Higgs's own actor up (the Boss Battle replay 290 sets no arena flag); Cliff covers
  `MemoriesOfCliff`, `WW1` and a bare `BossBattle` with Cliff's own actor up (replays 293 and 294 set no arena flag; 292
  sets `WW1`). No stagger reader yet
- `group_boss_higgs_unit_rva`, `group_boss_cliff_unit_rva`: exact actor-unit vtable RVAs for the respective human boss,
  as unsigned decimal JSON numbers (aligned to 8 bytes, at most 32 bits); 0 = unknown, refuse. Higgs defaults to
  `65190008` (`0x3e2b878`, `DSHiggsGameActorUnit`, measured live in the Boss Battle replay 290); Cliff defaults to
  `65185968` (`0x3e2a8b0`, `DSCliffGameActorUnit`, measured live in the Boss Battle replays 292-294). Never use an
  arbitrary nearby NPC's unit
- `group_ziplines`: a zipline network across players: the links between this world's ziplines checked against the game's
  own rule and repaired, this player's zipline levels said to the server ([Zipline networks across
  players](features/ziplines.md)); requires `build_received`, `strand_token`, `game_thread` and `puppet_probe`, and no
  `peer`. Off by default; the launcher writes it when it is chosen on Group settings
- `gestures`: NumPad 1-5 play one of the game's in-game gestures on this porter, carried to the others by the mirrored
  animation controls ([Gestures](features/gestures.md)); requires `game_thread`, `puppet_probe` and `partner_animation`.
  Off by default; the launcher writes it when it is chosen on Group settings
- `parked_vehicles`: the vehicles this player leaves are told to the server, the others' stand here as real vehicles of
  the game, the first to get in has one ([Vehicles left for the
  others](features/vehicles.md#vehicles-left-for-the-others)); requires `online_server`, `strand_token`, `game_thread`
  and `puppet_probe`. Off by default; the launcher writes it when it is chosen on Group settings
- `group_together`: a standard order this porter completes with other players near is said to the server, which credits
  them with likes; each game tells its own credits in the info log ([Deliveries made together in group
  play](features/deliveries-together.md)); requires `others`, `game_thread`, `puppet_probe`,
  `online_server` and `strand_token`, no `peer`. Off by default; the launcher writes it in group play with the notice
  token
- `story_panel`: the order strip (under the game's order tracker, while a shared story order has something pending) and,
  while `story_panel_key` is held, the group panel, drawn with the game's own HUD text ([Story orders on
  screen](features/story-panel.md)); requires `game_thread` and no `peer`. `story_panel_key` is a virtual-key code
  (default 115, F4); it refuses the keys this game and co-op use (the player list's O, PgUp, PgDn, [ and ] when
  `group_roster` is on, H, J, K, B, F1, F10, F11). Off by default; the launcher writes `story_panel` in group play.
  `story_card_terminal` and `story_card_cutscene` (both on with `story_panel`) draw the hand-in card at the terminal's menu and
  the vote card during a group cutscene vote; `false` turns one off
- `group_roster`: hold O for the players on this server (near and far, distance, direction, state) and, while it is
  held, ] and [ to watch one ([The player list in group play](features/roster.md)); the rule of `group_pings`. Off by
  default; the launcher writes it when it is chosen on Group settings
- `spectate`: watch another nearby player's delivery through a camera the mod pushes on the game's camera stack
  (free-follow write on the porter's camera as fallback), local keyboard/mouse held back, Esc to return ([Watching
  another player](features/spectate.md)); requires `others`, `relay`, `game_thread` and `puppet_probe`, and no `peer`.
  Off by default; the launcher writes it when it is chosen on Group settings
- `others_death_pose`: smooth collapse-and-respawn transition for downed other players in group play ([Death animation
  for other players](features/death-animation.md)); requires `puppet_probe`, `others`, and no `peer`. Off by default;
  the launcher writes it when it is chosen on Group settings
- `slot`: still required (0..15), but no port is bound from it
- refused without `peer`: `role` other than `none`, `peer_slot`, `bind`, `partner` other than `off` and
  every `share_*` setting that is on: they need the partner and would silently do nothing

What the mod does differently: the direct socket is never opened (the log says `NET no partner (group play): the
direct socket is not opened`), and nothing the two-player core asks to send leaves the process. Other players come
through the relay's own connected socket, as in [Other players](features/others.md). The other `partner_*` options are accepted
and have nobody to act on, except `partner_tag`.

The proxy reads the same config and refuses to start the mod when `server` is not an address its network policy
reaches (loopback or one listed in `COOP_NETWORK_PEERS`): the config never widens that list
(`redirect/README.md`). So the modded game still talks to loopback and listed addresses only.

Tests: the rules in `unit.cpp` with two mutants (`CONFIG_GROUP`: the partner-only keys accepted and no server
needed; `CONFIG_SERVER_ANY`: any address once a server is listed); `test_probe.py` runs the mod with a group config
on the test transport and counts what reaches the partner's side: nothing, and the core's handshake datagrams from
the mutant build `fake-group-sends.so`. Not run: the Windows socket path in a game (no socket, no bind, the relay alone).

## Keys the launcher writes from its Group settings

The launcher's **Group settings** page keeps the player's choices in `launcher.ini` and writes the matching keys into a group
config only (never a two-player or solo config). A choice that needs a part of group play the session lacks is left out, not
refused: the keys that need the server's notice token (`share_story_cases`, `group_enemy_positions`, `group_markers` and others) are written only with it.
Every option is listed with its audience and status in [launcher-options.md](launcher-options.md).

| `launcher.ini` key | Mod key | Written when |
|---|---|---|
| `share_story_cases` (0) | `share_story_cases`, with `story_finish` and `story_early_finish` | with the notice token: `true` and both choices with their values, always (Split story cargo has no switch in the launcher; the mod's key stays for a hand-written config). The launcher does not write `story_take_cases`, `story_last_case` or `story_delivered_cargo`; the mod accepts and ignores them |
| `story_early_finish` (`allow`) | `story_early_finish` | `allow`, `ask` or `all` |
| `cutscene_skip` (`each`) | `cutscene_skip` | `majority`, `all` or `host`, with the notice token |
| `cutscene_vote_seconds` (60) | `cutscene_vote_seconds` | 10 to 120 and not 60, with the notice token |
| `cutscene_window_seconds` (120) | `cutscene_window_seconds` | 10 to 600 and not 120, with the notice token |
| `quick_chat` (0) | `quick_chat` | on, with `chat` |
| `spectate` (0), `group_bosses` (0) | the same names | on, with other players drawn |
| `story_panel` (1) | the same name | on in group play (the launcher's default) |
| `group_enemy_positions` (0) | the same name | on, with other players drawn and the notice token |
| `group_enemy_authority` (1) | the same name | on, with other players drawn and the notice token |
| `host_fights` (0), `join_fights` (0) | the same names | on |
| `body_detail_metres` (30), `body_hide_metres` (0) | the same names | a value other than the default, 0..10000 |
| `group_markers`, `parked_vehicles`, `group_voidouts`, `group_footpaths`, `group_wear`, `group_board`, `group_replays` (0) | the same names | on, with the notice token |
| `group_ziplines` (0) | the same name | on, with the notice token and `build_received` |
| `rider_pose`, `vehicle_push`, `others_death_pose`, `group_pull_free`, `group_scan`, `group_roster`, `group_carry` (0) | the same names | on, with other players drawn |
| `gestures` (0) | the same name | on |
| `group_load` (0) | the same name | on, with cargo hand-over (the notice token and other players drawn) |
| `group_boss_replays` (0) | the same name | on, with `group_bosses` written |
| `fight_handoff` (0) | the same name | on, with `host_fights` or `join_fights` |
| `route_record_key` (K) | the same name | a key other than K that the mod accepts (not F2, J, F9, or the hand-over key with hand-over), in every kind of session |
| `handover_key` (H) | the same name | a key the mod accepts beside the route key (not J, F9, the route key, a key the mod reserves, or U in test mode), only where `group_handover` is also written |
| `strandbox_key` (F6) | the same name | a key, or 0 for F7 only, where `strandbox` is written (the publishing opt-in) |
| `job_board_key` (off), `hostile_key` (off) | the same names | a key, only where `jobs` (or hostile mode) is also written |

## Names kept from the earlier project name

The project was called Death Stranding Co-op until 2026-11. Programs, folders, the installer and the release files
carry the name OpenStrand ([install.md](../players/install.md#renamed-from-death-stranding-co-op)). These internal
names keep the earlier "co-op" spelling, because saved files, other players' builds, linked servers or scripts depend
on them:

| Name | Where |
|---|---|
| `mod.json` and every key in it; `coop-mod.json`; `.coop-receipt.json` | configuration, package manifest, install receipts |
| `COOP_*` environment variables (`COOP_MODULE_INSTANCE`, `COOP_REDIRECT_*`, `COOP_NETWORK_*`, `COOP_PORT`, `COOP_KEY`, ...) and `DS_COOP_SETUP_LOG` | proxy start ticket, lab runs, server configuration, Setup tests |
| `DSG-`, `DS` invites; `DSK1-`, `DSR1-`, `DSJ1-` paste strings; `.dsjob.json` | invites, collections, routes, jobs |
| `coop-world-objects`, `coop-world-events` (document `kind`) and `coop-world request 1` (signature domain) | linked servers, signed calls |
| `avrt.dll`, `d3dcompiler_47.dll` | the player and lab proxy |
| `coop-swarm`, `coop-partner`, `/coop/` server calls | test tools, the server's HTTP paths |

Code that still reads an earlier name, so an install from before the rename keeps working:

| Earlier name | Read by |
|---|---|
| `%LOCALAPPDATA%\DeathStrandingCoop` | the launcher and Setup move it to `%LOCALAPPDATA%\OpenStrand` (`launcher/install.h` `migrateData`) |
| receipt id `death-stranding-coop` | the install core (`launcher/install.h` `LegacyId`) |
| `deathstranding-coop://` | the launcher (registered beside `openstrand://`) |
| `deathstranding-coop-test-saves-*.zip` | the launcher's test-save finder |
| shortcut **Death Stranding Co-op**, firewall rules `Death Stranding Co-op (...)` | Setup (`dist/install-state.ps1`) |
| `/var/lib/coop-world`, `/etc/coop-world`, unit `coop-world` | `deploy/vps/install.sh` (`migrate_earlier`) |
| `DeathStrandingCoop-diagnostics-*.zip` | `tools/diag_report.py` (reads any zip name) |

