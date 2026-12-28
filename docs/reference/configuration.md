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
- [A group config](#a-group-config)
- [Names kept from the earlier project name](#names-kept-from-the-earlier-project-name)

## Keys

Integers are unsigned decimal JSON numbers of at most 15 digits, without a leading zero. Strings are UTF-8 without
escapes and without control characters. Key codes are Windows virtual-key codes. "Required" keys have no default. The Doc column links to the
feature's design document.

### Session and identity

| Key | Type | Default | What it does | Doc |
|---|---|---|---|---|
| `slot` | integer 0..15 | required | This game's slot: the standalone probe port is 49000 + slot; in group play no port is bound from it | [doc](../contributing/architecture.md#transport-and-providers) |
| `server` | string, numeric unicast IPv4 | absent | The players' own server's address, which `relay` and `online_server` may name; required | [doc](#a-group-config) |
| `session` | integer, nonzero | required | The session (group) number; every player of a group has the same one | [doc](#a-group-config) |
| `nickname` | string, 1..32 characters | required | The player's name shown to the others | [doc](#the-config-file) |
| `player_id` | integer 1..999999999999999 | absent | This player's number on the relay | [doc](#a-group-config) |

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
| `lab_mission_start_probe` | bool | false | Lab only: read-only detours on the mission start transition log bounded `MSTART` lines (mission id, record state and flags, ProgressFact, graph StartScript programs); nothing is written to the game | [doc](features/order-timers.md#the-mission-start-probe-lab) |
| `achievement_guard` | bool | true | Steam achievements and stats reach Steam in ordinary play and are held back while a test tool is in use and for the session after a spawn, lab command or god mode | [doc](features/achievements.md) |
| `mule_actor_pool` | integer | 0 | The MULE manager's actor pool, set at start-up (each MULE, Demens and soldier takes one entry): 0 is 512 with `puppet_probe` or the Strandbox, else the game's 256; at most 494, what the game's object registry holds (256..8192 accepted, clamped) | [doc](../../mod/game_offsets.md#the-mule-managers-actor-pool-crash-ov3) |
| `virtual_pad` | bool | false | Scripted input for test runs | [doc](../contributing/testing.md#live-test-commands-per-process-stamp-guarded) |
| `auto_continue` | bool | false | From the title screen, continues the last save with no menu input | [doc](../contributing/testing.md#live-test-commands-per-process-stamp-guarded) |
| `record_animation` | bool | false | Every animation sample sent also goes into the presence log | [doc](features/presence.md) |
| `skeleton_log` | bool | false | Lab: this porter's and every body's joint rotations in the log every 200 ms (`SKELPOSE`), for comparing the two games | [doc](features/others.md#other-players-skeletons) |
| `entity_listener` | bool | false | Developer: the entity registry listens to the world's entity adds and removals and logs their counts per thread once a minute (`ENTITYREG`); not yet proven in a live game | [doc](features/enemies.md#how-the-mod-reads-the-worlds-enemies-actor-census-entity-registry-entity_listener) |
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
| `test_mode` | object | absent (off) | Material crates and full gauges for testers; `{}` turns it on with every switch at its default | [doc](features/test-mode.md) |
| `test_mode.materials` | integer 0..254 | 85 (U) | The key that drops a set of material crates; 0: none | [doc](features/test-mode.md) |
| `test_mode.stamina`, `test_mode.blood`, `test_mode.battery` | bool | true | Keeps that gauge full; F3 switches it for the session | [doc](features/test-mode.md) |
| `route` | string `DSR1-...`, at most 4000 characters | absent | The route challenge this game runs | [doc](features/route-challenges.md) |
| `route_record_key` | integer 0..254 | 75 (K) | The key that starts and stops recording a route; 0: off | [doc](features/route-challenges.md) |
| `own_keys` | string `ping=G,like=B` | absent | Where the player put the mod's keys (`common/ownkeys.h` has the names). Everywhere else in this file a key is its usual one; this says which key on the board is read for it. Two keys always change places, so none of them meet | [doc](launcher-options.md) |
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
| `hostile_damage` | string `stamina`, `job`, `full` | `stamina` | The level of hurt this player opted in to; `job`: what a job says ([shoot-outs](../design/shootout.md)). A server whose `hostile_damage` rule is above it switches this player's hostile mode off (one on `job` only the jobs whose players shoot each other); an older server that does not say the level counts as `stamina`. The caps (`hostile_hit_cap`, `hostile_budget`) come from the server | [doc](features/jobs.md#damage-levels) |
| `hostile_aim_degrees` | integer 1 to 90 | `45` | The most one of this player's rounds is turned onto another player's body in a hostile run at full damage ([Shots at other players](features/shot-sync.md#shots-at-other-players)). A round that would need more is left alone and the log says the turn and this limit |  |
| `hostile_key` | integer 0..254 | 0 (off) | A key for the shove (`puppet.job shove` without it) | [doc](features/jobs.md#hostile-mode) |

With `job_token`, the server's job policy wins over `job_actions`, `job_saves` and `job_arena_fallback`, and its
`hostile` off turns `hostile` off.

### The players' own server

| Key | Type | Default | What it does | Doc |
|---|---|---|---|---|
| `login_ticket_guard` | bool | true | The game's Steam login takes a ticket answer only for its own ticket, so a second game on the same Steam account cannot leave this one stuck on connecting; does not need `online_server` | [doc](features/login-ticket-guard.md) |
| `game_service` | bool | false | Group play with the game signed in to its own online service; switches off what does not belong there, whatever else the config says. Needs `COOP_GAME_SERVICE` in the start ticket | [doc](../design/online-coop.md) |
| `game_service_stand_in` | string, a sign-in address on this PC | absent | Lab only: takes that service's place. Refused in a release build | [doc](../design/online-coop.md) |
| `online_server` | string `http://ADDRESS:PORT/path`, at most 120 characters | absent | The sign-in address the game's online layer uses | [doc](features/strand-server-client.md) |
| `strand_token` | string, letters and digits, at most 32 | absent | This player's notice token for the server's `/coop` reads and writes | [doc](features/strand-notices.md) |
| `strand_notices` | bool | false | Info-log lines about this player's builds on the server | [doc](features/strand-notices.md) |
| `offer_strand` | bool | false | Offers the save's own structures to the server | [doc](features/strand-server-client.md#offering-your-existing-strand) |
| `lost_cargo_notices` | bool | false | An info-log line when another player delivered this player's lost cargo | [doc](features/lost-cargo.md) |
| `build_received` | bool | false | Other players' structures the server hands the game are built at once | [doc](features/strand-server-client.md#received-structures-built) |
| `build_social` | bool | false | Builder names and likes on structures built at once | [doc](features/live-build.md#builder-names-and-likes-on-received-structures) |
| `server_world` | string, 4..32 letters and digits | absent | The server's id: only its structures stand in the world | [doc](features/server-world.md) |
| `free_build` | bool | false | Every rule on where a structure may stand is off | [doc](features/free-build.md) |
| `powers` | bool | false | Huge leaps, gliding and vehicles that change (jets, wings, giant wheels) for this player everywhere outside a run | [doc](../design/wild.md) |
| `chat` | bool | false | Y: text chat through the server | [doc](features/chat.md#text-chat) |
| `quick_chat` | bool | false | Hold X: a wheel of eight fixed lines | [doc](features/chat.md#quick-chat-in-group-play) |
| `player_map` | bool | false | The other players on the game's map; presence to the relay while alone | [doc](features/player-map.md#players-on-the-map) |
| `player_hud` | bool | false | Far players as HUD markers | [doc](features/player-map.md#far-players-on-the-hud) |
| `group_markers` | bool | false | Map pins shared between players | [doc](features/map-markers.md) |
| `travel` | bool | false | **Go to player** on the server page; presence to the relay while alone | [doc](features/travel.md) |
| `player_colours` | bool | false | A colour per player on names, chat and pings | [doc](features/player-colours.md) |

### Other players and the relay

| Key | Type | Default | What it does | Doc |
|---|---|---|---|---|
| `relay` | string `ADDRESS:PORT` | absent | The relay other players are reached through | [doc](features/others.md) |
| `relay_key` | string, letters, digits, `-`, `_`, at most 32 | absent | The group's key, or this player's relay token on a server with player keys | [doc](#a-group-config) |
| `relay_mode` | string `broadcast` | `broadcast` | Accepted only with the value `broadcast` (the only mode) | [doc](features/others.md#the-broadcast-mode) |
| `show_others` | string `everyone`, `friends`, `nobody` | `everyone` | Who of the players near this player is shown | [doc](#a-group-config) |
| `others` | integer 0..32 | 0 | The most other players shown; 0: off | [doc](features/others.md) |
| `others_gear` | bool | false | Each other player's gear copied onto their body | [doc](features/others.md#other-players-gear-and-carried-cases) |
| `others_looks` | bool | false | With `others_gear`: each other player's suit colour, exos variation, cap and glasses on their body; the launcher writes true in a group | [doc](features/others.md) |
| `others_collision` | bool | false | With `others` and `puppet_probe`: other players' bodies get a collision capsule, so nobody walks through them; the launcher writes true in a group | [doc](features/others.md) |
| `ride_camera` | bool | false | With `passenger_key` and `others_vehicles`: a passenger's camera follows the vehicle; the launcher writes true in a group | [doc](features/vehicles.md) |
| `save_guard` | bool | false | With `passenger_key` and `others_vehicles`: no save is written while a passenger rides at a seat; the launcher writes true in a group | [doc](features/vehicles.md) |
| `others_held` | bool | false | What each other player holds in the hands, drawn as props on their body; requires `others_gear`; the launcher sets it for players | [doc](features/others.md#other-players-gear-and-carried-cases) |
| `others_held_apply` | bool | false | The native calls that make and hang those props; requires `others_held`; without it the change is only logged; the launcher writes true in a group | [doc](features/others.md#other-players-gear-and-carried-cases) |
| `others_gearlooks` | bool | false | How each piece of another player's gear looks (variations, shader variables) and their BB's stress as the pod's light; requires `others_gear`; the launcher sets it for players | [doc](features/others.md#gear-looks-and-the-bb-pod-light) |
| `others_gearlooks_apply` | bool | false | The native calls that change a copy's variations and variables; requires `others_gearlooks`; without it the change is only logged; the launcher writes true in a group | [doc](features/others.md#gear-looks-and-the-bb-pod-light) |
| `shot_sync` | bool | true | Other players' gunfire replayed on every screen with the game's own CreateBullet from their drawn bodies, harmless to this world (their own game decides damage); a replay that hits your Sam lands only in hostile mode, capped | [doc](features/shot-sync.md) |
| `war_shells` | bool | true where it can run (`shot_sync`, the game provider, `game_thread`), false otherwise | The war sections' shell launchers are observed (valid launcher fire only) and the authority's shells go out as throw samples on the shot channel; acts with the relay; run live 2026-12-16 | [doc](features/enemies.md#thrown-items-and-war-shells) |
| `war_shells_draw` | bool | the value of `war_shells` | The other players' war shells drawn here: a stand-in carrier prop along the sent arc with the shell's own trail, whistle and explosion effects (the game's own effect call); no shell or damage is made; needs `shot_sync`, the game provider and `game_thread`; run live 2026-12-16 | [doc](features/enemies.md#thrown-items-and-war-shells) |
| `war_shells_freeze` | bool | the value of `war_shells_draw` | A launcher another player's game runs is not fired here while its shells are drawn here, so each war shell shows once; held only after a shell of that launcher was heard from the player this game's own authority rule names, within 400 m of it and within the last minute; a game alone holds nothing; acts only with `war_shells_draw`; run live 2026-12-17 | [doc](features/enemies.md#thrown-items-and-war-shells) |
| `throw_props_apply` | bool | false | Receiver-only visual placement and cleanup for exact pre-existing cinematic throw props (`Lethal`, `Hematic`, `Electric`, `Smoke`, `Spear`); fails closed on unsupported kinds including war shells; requires `shot_sync`, the game provider and `game_thread`; the launcher writes true in a group | [doc](features/enemies.md#thrown-items-and-war-shells) |
| `throw_send` | bool | false | This game observes its own native DSThrowable/DSJavelin ejects and sends only its own Sam's grenades and multi-rod as throw samples on the shot channel; enemy, AI and puppet throws and non-exact kinds are not sent; requires `shot_sync`, the game provider and `game_thread`; the launcher writes true in a group | [doc](features/enemies.md#thrown-items-and-war-shells) |
| `partner_tag` | bool | false | Other players' names over their bodies; requires `puppet_probe` | [doc](features/others.md) |
| `partner_poses` | bool | true | A downed or caught other player in the game's own poses; false: laid flat | [doc](features/others.md) |
| `partner_animation` | bool | true | The other players' own animation controls on their bodies | [doc](features/others.md) |
| `partner_skeleton` | bool | true (false without `partner_animation`) | Each other player's whole final skeleton pose, sent in their animation sample and written over their body's joints; requires `partner_animation` | [doc](features/others.md#other-players-skeletons) |
| `skeleton_backend` | auto, handlers, animate | auto | How a body without pose handlers is posed with `partner_skeleton`: auto uses the body's pose handlers where it has them and the animate hook otherwise; handlers never installs the hook; animate uses the hook for every body | [doc](features/others.md#other-players-skeletons) |
| `animpose_slots` | integer 1..512 | 128 | Bodies the animate hook can pose at once; a body past the table keeps its own controls (counted in the log) | [doc](features/others.md#other-players-skeletons) |
| `character_force_ms` | integer 10..5000 | 100 | A body the game has not animated for this long is updated by the mod, only while the porter is not loading or in a cutscene | [doc](features/others.md#other-players-skeletons) |
| `partner_shout_voice` | integer 0..15 | 0 | Which of the body's sentence containers a group shout plays | [doc](features/signals.md) |
| `passenger_key` | integer 0..254 | 74 (J) | Next to another player's vehicle (with `others_vehicles`), gets on and off; 0: off | [doc](features/vehicles.md) |
| `others_carry` | integer 0..32 | 0 | Carried cases of the nearest N other players; 0: off | [doc](features/others.md#other-players-gear-and-carried-cases) |
| `others_weapon` | string | "" | With `others_gear`: where a weapon another player's set names hangs on their body: `hand` (`HLP_R_Hand`), `holster`, or a helper name `HLP_...`; "": off | [doc](features/others.md#a-weapon-in-a-stand-ins-hand-lab) |
| `body_detail_metres` | integer 0..10000 | 30 | Beyond this distance bodies cast no shadow and run no cloth simulation; 0: never | [doc](features/others.md#bodies-far-away) |
| `body_hide_metres` | integer 0..10000 | 0 | Beyond this distance bodies are hidden and shown as far players on the HUD; 0: never | [doc](features/others.md#bodies-far-away) |
| `my_character` | string | `sam` | The character other players see for you, a key of the character table; an unknown, not offered or not allowed key is sent as Sam with one log line; `CHARACTER player <id>: <key> (id N)` in the log says what a player chose | [design](../design/character-choice.md#39-settings) |
| `show_characters` | bool | true | See other players as the characters they chose; false draws everybody as Sam (for a weak PC) | [design](../design/character-choice.md#39-settings) |
| `self_character` | bool | true | See yourself as your own character (the self view) when `my_character` is not Sam: Sam's meshes are hidden and the character's body is drawn on him; plain Sam in the private room, the clothes change, loads, cutscenes and a game over; `SELFVIEW` lines in the log | [design](../design/character-choice.md#38-the-self-view-stage-9-own-setting) |
| `characters` | string | `all` | The server's allowed characters as the launcher writes them: `all`, `recommended`, `sam` or a comma list of keys; Sam is always allowed; a value that does not parse allows only Sam | [design](../design/character-choice.md#39-settings) |
| `character_bodies` | integer 0..64 | 8 | How many other players are drawn as characters at once (the nearest); 0: no limit | [design](../design/character-choice.md#39-settings) |
| `character_kinds` | integer 0..86 | 4 | How many different characters are loaded at once; 0: no limit | [design](../design/character-choice.md#39-settings) |
| `character_metres` | integer 0..10000 | 80 | Beyond this distance a character player is drawn as Sam; 0: no limit | [design](../design/character-choice.md#39-settings) |
| `character_hold_s` | integer 0..3600 | 10 | A body is not dropped for the budget sooner than this many seconds after it was shown | [design](../design/character-choice.md#39-settings) |
| `character_stable_ms` | integer 0..60000 | 1000 | A changed pick takes effect after it has held this long | [design](../design/character-choice.md#39-settings) |
| `character_load_ms` | integer 1000..600000 | 20000 | A body load that takes longer is given up (time this game is stopped does not count) | [design](../design/character-choice.md#39-settings) |
| `character_retries` | integer 0..100 | 5 | Tries a world for a failed body; 0: never retry | [design](../design/character-choice.md#39-settings) |
| `character_retry_s` | string | `60,120,300` | The waits in seconds between those tries: 1 to 16 numbers of 1..86400 separated by commas | [design](../design/character-choice.md#39-settings) |
| `character_pose_wait_ms` | integer 0..60000 | 3000 | How long a body waits for its first pose before the player stays Sam | [design](../design/character-choice.md#39-settings) |
| `character_force_ms` | integer 0..10000 | 100 | A forced model update when the game has not updated a character body for this long; 0: never forced | [design](../design/character-choice.md#39-settings) |
| `character_latch_frames` | integer 1..30 | 10 | Frames of a body's own pose taken as its bind pose | [design](../design/character-choice.md#39-settings) |
| `character_hide_s` | integer 0..3600 | 30 | A hidden player's character body is removed after this many seconds | [design](../design/character-choice.md#39-settings) |
| `character_gear` | bool | true | A player drawn as a character wears their gear (backpack and cases, pouches, pod, cuff) on that body; false: none shown on it | [design](../design/character-choice.md#stages-7-to-9-later-outlined) |
| `character_looks` | bool | true | Looks on a character body: suit colour and exos tint on a porter suit, the rain hood, Sam's head items hidden where the body's own head covers them, the exoskeleton through a carrier body, the name tag at the body's head | [design](../design/character-choice.md#39-settings) |
| `skeleton_backend` | `auto`, `handlers` or `animate` | `auto` | How a character body's joints are written | [design](../design/character-choice.md#39-settings) |
| `body_rep_guard` | bool | true | The mod's bodies never run the inventory display for this porter's cargo; false only to compare | [doc](features/others.md) |
| `route_guard` | bool | true | A broken order route in the save is mended before the game reads through it and crashes; false only to compare | [doc](../../mod/game_offsets.md#order-routes-in-the-save) |
| `answer_guard` | bool | true | An online answer the game would crash on is ignored instead; false only to compare | [doc](../../mod/game_offsets.md#online-answers-the-json-reader) |
| `others_vehicles` | bool | false | Other players' trucks and bikes shown, and ridden along | [doc](features/vehicles.md#vehicles-in-group-play) |
| `others_carts` | bool | false | The floating carriers other players tow, shown | [doc](features/vehicles.md#floating-carriers-in-group-play) |
| `rider_pose` | bool | false | A porter riding along sits in the cab in the game's riding pose | [doc](features/vehicles.md) |
| `vehicle_drive` | bool | true | Another player's vehicle is followed by the game's NPC drive controller (real wheels and physics); inert (a dry run that counts) without `vehicle_drive_apply` | [doc](features/vehicle-drive.md) |
| `vehicle_drive_apply` | bool | false | Make the followers real: a real vehicle per driver, the controller attached, velocity and placement applied. The launcher writes true in a group with Vehicles left for the others on | [doc](features/vehicle-drive.md) |
| `vehicle_push` | bool | false | Driving into another player's vehicle moves this porter's vehicle out of its box | [doc](features/vehicles.md) |
| `others_death_pose` | bool | false | Collapse, lying and respawn for other players' bodies | [doc](features/death-animation.md) |
| `others_sound` | bool | true | Other players' footsteps and gear are heard from their bodies (sending and receiving) | [doc](features/sound-sync.md) |
| `others_sound_apply` | bool | false | The native part of `others_sound`: capture on the game's Wwise path and playing on the drawn body; the launcher writes true in a group | [doc](features/sound-sync.md#live-checks) |
| `others_voice` | bool | true | Other players' Sam voice lines are heard from their bodies | [doc](features/sound-sync.md) |
| `others_voice_apply` | bool | false | The native part of `others_voice`: capture of the talk line and `PlaySentence` on the drawn body; the launcher writes true in a group | [doc](features/sound-sync.md#live-checks) |
| `spectate` | bool | false | Watch another player's delivery | [doc](features/spectate.md) |
| `gestures` | bool | false | NumPad 1-5 play one of the game's in-game gestures | [doc](features/gestures.md) |

### Group play features

| Key | Type | Default | What it does | Doc |
|---|---|---|---|---|
| `group_cargo` | bool | false | Retired in 0.3.5 (the crate sharing); accepted and ignored so that an older config loads | [doc](features/group-cargo.md) |
| `case_ledger` | bool | true in group play | Cargo and story cargo set down, picked up and delivered through the server's case ledger (one real object per case); on whenever `online_server`, `strand_token`, `game_thread` and `puppet_probe` are set and there is no `peer`; `false` switches it off (cargo and story cargo are then not shared, each game keeps its own), `true` without those is refused; with `group_handover` H on a ledger case is the ledger's `give` (no offer); a carried case freed by the game while its porter is down is `lose`, a used one `gone`; needs the server's rule `cargo` | [doc](features/group-cargo.md#the-case-ledger-case_ledger) |
| `share_world_cargo` | bool | true with `case_ledger` | Map-placed cargo (`w<GUID>`) and generated lost cargo (`g<generator>.<seed>`) are one case for the group: the first porter to take it claims it, every other game deletes its copy of that round and keeps it deleted; `false` keeps each game's own; `true` requires `case_ledger` | [doc](features/group-cargo.md#generated-lost-cargo-share_world_cargo) |
| `case_markers` | bool | true with `case_ledger` | The cases of this game's shared story orders: on the HUD where they lie on the ground near the porter, and a pin on the map for each; a friend's marker gains the cases they hold; `player_hud` and `player_map` each gate their half; `true` requires `case_ledger` | [doc](features/story-case-markers.md) |
| `group_handover` | bool | false | H hands held cargo to the nearest other player, the server deciding each step | [doc](features/cargo-handover.md#handing-cargo-over-in-group-play) |
| `handover_prompt` | bool | `group_handover` | The next H hand-over action in the native action HUD, keyboard/mouse only | [doc](features/cargo-handover.md#handing-cargo-over-in-group-play) |
| `handover_key` | integer 1..254 | 72 (H) | The hand-over key | [doc](features/cargo-handover.md#handing-cargo-over-in-group-play) |
| `group_load` | bool | false | The hand-over key next to another player's vehicle loads the cargo onto it | [doc](features/cargo-handover.md#loading-cargo-onto-another-players-vehicle) |
| `parked_vehicles` | bool | false | Vehicles left for the others, real and drivable there | [doc](features/vehicles.md#vehicles-left-for-the-others) |
| `group_enemies` | bool | false | MULEs down and camps alarmed shared through the server | [doc](features/enemies.md#the-worlds-enemies-in-group-play) |
| `group_enemy_positions` | bool | none | Retired after 0.3.7 (MULEs in the same place; `group_enemy_authority` runs the same camp MULEs); accepted and ignored so that an older config loads | [doc](features/enemies.md#mules-in-the-same-place-in-group-play) |
| `group_gazer_authority` | bool | false | The world's gazers notice every Sam: each is run by the game of the Sam it notices | [doc](features/enemies.md#gazers-that-notice-every-sam-group_gazer_authority) |
| `group_bt_hunts` | bool | false | With `group_enemy_authority`: the hands and the tar of a BT hunt round another player are there in this game too | [doc](features/enemies.md#another-players-hunt-group_bt_hunts) |
| `group_enemy_authority` | bool | false | The world's camp MULEs and Demens react to every Sam: each member is run by the game of the Sam it engages | [doc](features/enemies.md#mules-that-react-to-every-sam-group_enemy_authority) |
| `group_enemy_puppets`, `group_enemy_camp_gate` | bool | true | With `group_enemy_authority`: another game's camp MULE is frozen with the game's own Occupied message and driven (puppets); a camp changes hands as a whole, held 15 s and not to a Sam that is only nearer while a member is in caution or alert (camp gate) | [doc](features/enemies.md#puppets-and-camps-group_enemy_puppets-group_enemy_camp_gate-group_enemy_restrain) |
| `group_enemy_restrain` | bool | false | With `group_enemy_authority`: a rope on a puppet fills the authority's tie gauge; the launcher writes true with `group_enemy_authority` | [doc](features/enemies.md#puppets-and-camps-group_enemy_puppets-group_enemy_camp_gate-group_enemy_restrain) |
| `enemy_separate` | bool | false | With `group_enemy_authority`: a followed MULE copy is put 0.6 m off the local Sam's body (standing, conscious copies on the Sam's level only); off until the `ENEMYSEP` log line shows copies inside the player's body | [doc](features/enemies.md#keeping-a-copy-off-your-own-body-enemy_separate) |
| `group_enemy_native_damage` | bool | true with `group_enemy_authority` and `game_thread`, false otherwise | A relayed MULE hit the record queue does not cover is applied through the game's own `DamageInfo` -> `OnHit` path (a native write; run live 2026-12-16); with it off the record queue and pools apply the hit | [doc](features/enemies.md#puppets-and-camps-group_enemy_puppets-group_enemy_camp_gate-group_enemy_restrain) |
| `group_cleared` | bool | true | With `group_enemies` and `story_shared`: a catcher's cleared area (the ground a defeated catcher leaves clear for five minutes) reaches every player of the shared story, also one who had no copy of the catcher | [doc](features/enemies.md#cleared-areas-group_cleared) |
| `group_gazer_health` | bool | true | With `group_enemies`: a gazer another player hurt loses the same share of life here (no authority needed; a gazer the `group_gazer_authority` scheme follows is left to it) | [doc](features/enemies.md#a-gazer-another-player-hurt-group_gazer_health) |
| `group_enemy_vitals` | bool | true | A MULE another game runs (a job trap with `sync=authority`; the world's camps with `group_enemy_authority`) shows its authority's life and stamina (not soldiers); a failed write turns only this off | [doc](features/enemies.md#the-same-mule-health-on-every-screen-group_enemy_vitals) |
| `group_enemy_perceive` | bool | true | Enemies perceive every Sam's body, not only this game's porter (stage 1: the stimulus and the pick); inert without `group_enemy_authority` | [doc](features/enemies.md#enemies-that-perceive-every-sam-group_enemy_perceive) |
| `group_enemy_perceive_apply` | bool | false | Writes to the game: a perception stimulus for each other player's body and a guard on the body's removal; needs `group_enemy_perceive` and `group_enemy_authority`; the launcher writes true with `group_enemy_authority` | [doc](features/enemies.md#enemies-that-perceive-every-sam-group_enemy_perceive) |
| `group_enemy_perceive_pick_apply` | bool | false | Writes to the game: the sensor result's first player record is the picked player's; needs `group_enemy_perceive_apply`; the launcher writes true with `group_enemy_authority` | [doc](features/enemies.md#enemies-that-perceive-every-sam-group_enemy_perceive) |
| `group_corpses` | bool | true | A dead MULE's corpse (lying, carried, gone) shared through the `mule` world events; acts with `group_enemies` | [doc](features/enemies.md#corpses-group_corpses-group_corpse_apply) |
| `group_corpse_apply` | bool | true | With `group_corpses`: hide the copy another game carried off or disposed of (a native call on the MULE actor; run live 2026-12-16) | [doc](features/enemies.md#corpses-group_corpses-group_corpse_apply) |
| `group_baggage_gate` | bool | true | No cargo moves into a MULE or a MULE post while this game holds a MULE for another game; acts with `group_enemies` | [doc](features/enemies.md#the-baggage-gate-group_baggage_gate-group_baggage_gate_apply) |
| `group_baggage_gate_apply` | bool | true | With `group_baggage_gate`: the detour on the game's can-move check (a native write; run live 2026-12-16) | [doc](features/enemies.md#the-baggage-gate-group_baggage_gate-group_baggage_gate_apply) |
| `group_voidouts` | bool | false | Voidout craters through the server | [doc](features/voidouts.md) |
| `catch_feed` | bool | true with the game provider and `game_thread`, else false | The game's catcher events (spawn, defeat, annihilate, gone) seen by the mod, capture only; `false` keeps the hook out | [doc](features/catcher-feed.md) |
| `group_replays` | bool | false | Boss Battle replays started together, one boss life | [doc](features/story-bosses.md#boss-battle-replays-together) |
| `group_bosses` | bool | true with `relay`, other players drawn (`others` not 0), `game_thread` and `puppet_probe`, else false | Story bosses fought together, one authoritative health bar (the order 16 catcher, Cliff, Higgs and the other kinds 110..114); `false` turns it off | [doc](features/story-bosses.md#story-bosses-together) |
| `group_boss_replays` | bool | false | A private-room Boss Battle replay is shared as a story boss too | [doc](features/story-bosses.md#boss-battle-replays-as-story-bosses) |
| `group_boss_higgs`, `group_boss_cliff` | bool | as `group_bosses` | The human story bosses' health readers (Higgs, Cliff); each can be switched off alone; `true` needs `group_bosses` | [doc](features/story-bosses.md#story-bosses-together) |
| `group_boss_mirror`, `group_boss_hits`, `group_boss_finish`, `group_boss_scale` | bool | true | A visitor's copy of Cliff or Higgs (and of a catcher, story or BT area) follows the owner's boss; a visitor's hit reaches the owner's boss through the game's own hit path; a catcher's last hit is a real hit | [doc](features/story-bosses.md#the-shared-boss-copy) |
| `group_boss_hits_lethal` | bool | false | A visitor's hit may take the owner's Cliff or Higgs to 0 life; off keeps it at 1 (the owner's own hit ends it) | [doc](features/story-bosses.md#the-shared-boss-copy) |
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
| `cutscene_state` | bool | true | Which cutscene each player is in, read from the sequence behind their entity and named from the story tables; read only; refused (`online_server` and `strand_token` required) only when set on without them | [doc](features/cutscene-state.md) |
| `cutscene_watch` | string `off`, `near`, `anywhere` | `near` | How a friend's story cutscene is watched: `off` starts nobody's and moves nobody, `near` brings only the players within `cutscene_watch_metres`, `anywhere` everyone in the same area; the server's rule `cutscene_watch` may override it. The launcher writes `off` in a story of one's own (its own `auto`); `cutscene_follow` false turns the whole feature off. Needs `online_server` and `strand_token` | [doc](features/cutscene-follow.md#watching-together) |
| `cutscene_watch_metres` | int 0..100000 | 120 | The distance of `near`; 0 is no limit | [doc](features/cutscene-follow.md#watching-together) |
| `cutscene_short_seconds` | int 0..600 | 15 | A cutscene shorter than this moves nobody (it may still start where the player is); 0 is any length | [doc](features/cutscene-follow.md#watching-together) |
| `cutscene_move_ground` | bool | true | The move of a cutscene follow uses the game's ground placement (mode 2); off moves Sam exactly to the spot | [doc](features/cutscene-follow.md#the-moves-safety-net) |
| `cutscene_move_undo` | bool | true | After the move: a fall or a downed Sam is retried at the leader's point and then undone, and a cutscene that never began puts Sam back | [doc](features/cutscene-follow.md#the-moves-safety-net) |
| `cutscene_follow` | bool | true | A story cutscene one player starts is started in the others' games too (their own play fact, or Sam moved to the scene first so it streams in); needs `cutscene_state` and the notice token, and a server whose rule `cutscene_skip` is not `each` (the default rule `players` is fine) | [doc](features/cutscene-follow.md) |
| `story_facts` | bool | true | The 158 allow-listed story facts kept in step through the server: this game's changes are said, the group's read and counted; needs the notice token | [doc](features/story-facts.md) |
| `story_facts_apply` | bool | as `story_facts` (true) | Sets the group's facts here with the game's own setters (proven live 2026-12-16); `false` keeps the mirror read-only; needs `story_facts` | [doc](features/story-facts.md) |
| `order_gate` | bool | true | The server decides who leads a main or sub order in a shared story: claims said and counted; needs the notice token | [doc](features/order-gate.md) |
| `story_lead` | string `each`, `one` | `each` | Whether one player leads each main or sub story order: `each` refuses nobody (the claims are still said), `one` makes `order_gate_apply` hold the others back and repeat their refused call once the order is free; the server's rule `story_lead` may override it | [doc](features/order-gate.md) |
| `order_gate_apply` | bool | false | Detours the order start and success; with `story_lead` `one` the others' games leave the order to its holder, with `each` every call passes; the launcher writes true in a group; needs `order_gate` | [doc](features/order-gate.md) |
| `order_gate_wide_s` | number | 30 | Seconds every story order waits after a followed cutscene (0 off, 300 most) | [doc](features/order-gate.md) |
| `order_hide` | bool | true | The cuff's order list follows the group: hide and show are said; needs the notice token | [doc](features/order-hide.md) |
| `story_shared` | bool | false | The launcher says true when the group plays one shared story (the host's story, not "Each our own story" and not the Own pace play style); read by `order_hide` and by whatever else needs to know whether the story is shared. It turns `title_flow` on by default (with its other needs); nothing else turns on by it | [doc](features/order-hide.md) |
| `order_hide_apply` | bool | false | Applies the group's hide with the game's own setter; the launcher writes true in a group; needs `order_hide` | [doc](features/order-hide.md) |
| `setting_match` | bool | true | The difficulty is said to the group and a warning logged when it differs, never a refusal; needs the notice token | [doc](features/setting-match.md) |
| `subtitle_relay` | bool | true | The subtitles this game shows are said to the group (the owner's vtable slots are patched to record them); needs the notice token | [doc](features/subtitle-relay.md) |
| `subtitle_relay_apply` | bool | as `subtitle_relay` (true) | Shows the group's subtitles through the game's own request (proven live 2026-12-16); `false` only says this game's; needs `subtitle_relay` | [doc](features/subtitle-relay.md) |
| `auto_load` | string | "" | `"TYPE INDEX"`: at the title, load that save slot with the game's title load (paced like `auto_continue`) | [doc](features/title-flow.md) |
| `skip_logos` | bool | false | Skips the boot logos (patches the splash page's update); needs `game_thread`; for test copies | [doc](features/title-flow.md) |
| `title_flow` | bool | true with `story_shared`, `game_thread`, a valid `online_server` and `strand_token`, else false | Shared-story title flow: on the title a guest's Continue/Load waits for the host; the host's own Continue releases the guests (their games load too), the host's New Game holds their Continue/Load so they start New Game too; `true` by hand needs `game_thread`, `online_server` and `strand_token`; `false` turns it off | [doc](features/title-flow.md) |
| `title_flow_apply` | bool | as `title_flow` | Installs the Continue/Load gate detour on `0x142624A70` and applies synchronized title loads (proven live 2026-12-11 and 2026-12-16); on whenever `title_flow` is, `false` coordinates only; needs `title_flow` | [doc](features/title-flow.md) |
| `title_flow_newgame_lab` | bool | false | Enables the disposable lab-only synchronized New Game adapter and the explicit one-shot `titleflow direct` command; automatic invocation and release builds stay refused; needs `title_flow` and `title_flow_apply`; refused in release builds | [doc](features/title-flow.md) |
| `title_flow_session` | string | "" | Optional title-flow cohort name (at most 64 printable ASCII bytes; empty uses default session key `1`) | [doc](features/title-flow.md) |
| `story_steps` | bool | true | The mission graph's steps said to the server as a story event stream; a record, nothing is replayed or held | [doc](features/story-steps.md) |
| `story_timers` | bool | true | The mission event timers of orders done together kept in step: the leader of an order is the authority, a follower's timer is set to their; used with `group_orders`, the server's rule `cargo` and the notice token | [doc](features/order-timers.md) |
| `group_together` | bool | false | Deliveries made with players near credited through the server | [doc](features/deliveries-together.md) |
| `group_pings` | bool | false | B pings, L likes the nearest other player | [doc](features/pings.md) |
| `group_signals` | bool | false | Players near who are down, caught or calling, told by name | [doc](features/signals.md) |
| `group_shout` | bool | false | With `group_signals`: a call voiced on the caller's body | [doc](features/signals.md) |
| `group_rescue` | bool | false | N gives a downed or caught player within 3 m blood | [doc](features/rescue.md#blood-for-a-downed-or-caught-player) |
| `group_pull_free` | bool | false | N assists an active BT struggle before giving blood | [doc](features/rescue.md#helping-a-caught-player-struggle-free) |
| `group_scan` | bool | false | Odradek scans sent to the players near, theirs told and shown | [doc](features/odradek-scan.md) |
| `group_roster` | bool | false | Hold O for the player list | [doc](features/roster.md) |
| `story_panel` | bool | false (launcher: on in group play) | Story order strip and held group panel, drawn with the game's own text | [doc](features/story-panel.md) |
| `job_finder` | bool | false | Something to play from the server's jobs, on one key; needs `jobs`, `online_server` and `job_token` | [doc](features/job-finder.md) |
| `play_key` | int | 122 (F11) | The finder's key; needs `job_finder` | [doc](features/job-finder.md) |
| `play_as` | string | empty | What the player came for, chosen in the launcher: `matches` (also when empty), `deliver`, `people` or `build`. It decides the shelf the finder opens on, whether he is asked along, and what the first cards tell | [doc](features/job-finder.md#what-you-came-for) |
| `job_open` | string | empty | The job id of a link: the finder opens on it | [doc](features/job-finder.md) |
| `job_tour` | bool | true | Before a server's job is played for the first time the camera flies along it once; any key ends it | [doc](features/overlay.md#the-flight-along-a-job) |
| `job_links` | bool | false | On the main server: a published job's web link goes to the clipboard | [doc](features/job-finder.md) |
| `people_on_way` | bool | true | People walk the roads of a server that has them, and the player's own ways on foot are sent to it as paths. `false`: neither | [doc](features/passers.md) |
| `overlay` | bool | true | Drawing over the game's picture: the card on the title screen, the scoreboard of a points match and the Strandbox's building screens. `false`: the game's own captions only | [doc](features/overlay.md) |
| `status_screen` | bool | true | The mod status screen: what runs, what is not working and why; a short notice when a feature stops working | [doc](features/status-screen.md) |
| `skip_bt_camera` | bool | false | The camera does not swing round to the scanner when BTs come near (the game's own option for it) | [doc](features/veteran.md) |
| `hide_tips` | bool | false | The cards with tips stay away (the game's own option for them, Tips Display, at never) | [doc](features/veteran.md) |
| `skip_results` | bool | false | The pages after a delivery run through by themselves | [doc](features/veteran.md) |
| `skip_loading_wait` | bool | false | A loading screen that is done closes by itself | [doc](features/veteran.md) |
| `skip_scenes` | string | off | Cutscenes skipped by themselves: `off`, `repeated` (those the game shows again and again) or `all` that can be skipped | [doc](features/veteran.md) |
| `keep_own_look` | bool | true | The player's own look (glasses, cap, suit colour, worn head items) is remembered and put back once after a start from another player's save | [doc](features/own-look.md) |
| `look_player` | int | 0 | The Steam account that plays, from the launcher; names the file the look is remembered in; 0: one file for this game; needs `keep_own_look` | [doc](features/own-look.md) |
| `look_from_other` | bool | false | The launcher says this start loads another player's save (the host's, as taken); needs `keep_own_look` | [doc](features/own-look.md) |
| `joiner_origin` | string | none | `host-save`: the launcher says this start loads the host's save as taken (first join); needs `joiner_generation` | [doc](features/joiner-cargo.md) |
| `joiner_generation` | string | none | The host save's id (1 to 64 of letters, digits, `.`, `_`, `:`, `-`); with `joiner_origin`, both or neither | [doc](features/joiner-cargo.md) |
| `joiner_cargo` | string | `ask` | The player's standing answer to the joiner question: `ask`, `host`, `order`, `merge` | [doc](features/joiner-cargo.md) |
| `joiner_restore_key` | int | 120 (F9) with `case_ledger`, else 0| Virtual-key code that gives back the items put aside at the join; 0 turns it off; needs `case_ledger` | [doc](features/joiner-cargo.md) |
| `status_key` | int | 116 (F5) | Virtual-key code that opens the status screen and turns its pages; 0: no key; needs `status_screen` | [doc](features/status-screen.md) |
| `story_panel_key` | int | 115 (F4) | Virtual-key code of the held group panel; needs `story_panel` | [doc](features/story-panel.md) |
| `group_menu` | bool | true | One menu for what the group shares: what waits for the player, their things and who has them, what happened, what can be taken back; needs `overlay` and a server | [doc](features/group-menu.md) |
| `group_menu_news` | bool | true | A card after a start with what happened while the player was away | [doc](features/group-menu.md#the-card-after-a-start) |
| `suit_color` | string | "game" | The colour of Sam's suit: "game" (as the save has it) or "0" to "16", also one not earned yet | [doc](features/suit-color.md) |
| `story_finish_myself` | bool | false | With `story_finish` = `one`, this player still hands in every story order themselves | [doc](features/one-hand-in.md) |
| `replace_ruined_cargo` | bool | true | A ruined package of a main order does not end the order; any terminal gives a new one | [doc](features/ruined-cargo.md) |
| `group_menu_key` | int | 0 | Virtual-key code that opens the menu; 0: a tap on `story_panel_key`, which held shows the group panel; needs `group_menu` | [doc](features/group-menu.md) |
| `story_card_terminal` | bool | true | The hand-in card at the terminal's menu; needs `story_panel` | [doc](features/story-panel.md#the-two-cards) |
| `story_card_cutscene` | bool | true | The vote card during a group cutscene vote; needs `story_panel` | [doc](features/story-panel.md#the-two-cards) |
| `group_carry` | bool | false | H carries a player near who is down or caught | [doc](features/carrying-players.md) |
| `host_fights` | bool | true with `relay`, the game provider and `game_thread`, else false | A catcher fight in this game is offered to the players near; `false` turns it off | [doc](features/fights.md#fights-with-visitors) |
| `join_fights` | bool | as `host_fights` | This game joins a fight it is offered, as a visitor; `false` turns it off | [doc](features/fights.md#fights-with-visitors) |
| `fight_handoff` | bool | false | Several visitors and ownership hand-off (always on while `group_boss_mirror` is: the catcher runs in the game of the Sam it engages) | [doc](features/fights.md#several-fight-visitors-and-ownership-hand-off) |

## Rules checked when the config is read

The mod reads the config with a deliberately small, strict parser (`mod/config.cpp` `parseConfig`) and refuses to start
with the first rule broken, giving that rule as the reason; the messages below are the ones it gives. `KEY` stands for
the key concerned. A virtual-key code is a Windows virtual-key number.

Form of the file:

- `config exceeds 8192 bytes`
- `malformed config JSON`
- `config strings require unescaped printable text` / `config strings require UTF-8`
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
- `a config requires server`
- `invalid provider/nickname`
- `F2 is reserved for the bug marker`
- `provider game requires self_tick true or game_thread true`
- `pinned executable SHA-256 required (discovery_sha256)`
- `unknown test_mode key: KEY`

Values and combinations:

- `test_mode takes booleans and numbers`
- `test_mode must be an object`
- `server must be a numeric unicast IPv4 address`
- `max_log_mb must be 5..2000`
- `discovery requires game provider`
- `discovery pinned SHA-256 required`
- `game_thread requires game provider, no discovery or self_tick`
- `puppet_probe requires game_thread and required true`
- `auto_continue requires game_thread`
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
- `lab_godmode requires puppet_probe (lab only)`
- `lab_godmode is refused in release builds (lab only)`
- `partner_tag requires puppet_probe`
- `online_server requires the game provider and game_thread`
- `online_server must be http://ADDRESS:PORT/path on loopback or at the listed server`
- `strand_notices requires online_server (http://ADDRESS:PORT[/PREFIX]/auth/ds)`
- `strand_notices requires strand_token (letters and digits, at most 32)`
- `travel requires strand_token`
- `strand_token requires strand_notices, offer_strand, chat, player_map, server_world, lost_cargo_notices, group_footpaths, group_markers, player_stats, travel, group_voidouts, group_ziplines, group_roster or player_colours`
- `lost_cargo_notices requires online_server (http://ADDRESS:PORT[/PREFIX]/auth/ds) and strand_token`
- `free_build requires the game provider and game_thread`
- `powers requires the game provider and game_thread`
- `player_hud requires player_map`
- `player_map requires online_server and strand_token`
- `player_map requires the game provider and game_thread`
- `group_markers requires online_server, strand_token, the game provider and game_thread`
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
- `group_enemies requires online_server, strand_token, game_thread and puppet_probe`
- `group_voidouts requires online_server, strand_token, game_thread and puppet_probe`
- `group_replays requires group_enemies (the server's world events)`
- `group_footpaths requires online_server, strand_token and game_thread`
- `group_roads requires online_server and game_thread`
- `group_materials requires online_server, strand_token and game_thread`
- `group_wear requires online_server, strand_token and game_thread`
- `group_signs requires online_server, strand_token and game_thread`
- `group_ziplines requires build_received, strand_token, game_thread and puppet_probe`
- `case_ledger requires online_server, strand_token, game_thread and puppet_probe`
- `share_world_cargo requires case_ledger`
- `case_markers requires case_ledger`
- `parked_vehicles requires online_server, strand_token, game_thread and puppet_probe`
- `group_board requires online_server, strand_token, game_thread and puppet_probe`
- `group_orders requires online_server, strand_token, game_thread and puppet_probe`
- `share_story_cases requires group_orders`
- `story_early_finish must be allow, ask or all`
- `story_early_finish requires share_story_cases`
- `story_dialogs requires share_story_cases`
- `cutscene_skip must be each, majority, all or host`
- `cutscene_vote_seconds must be 10 to 120`
- `cutscene_window_seconds must be 10 to 600`
- `cutscene_watch must be off, near or anywhere`
- `cutscene_watch_metres must be 0 to 100000` and `cutscene_short_seconds must be 0 to 600`
- `cutscene_skip`, `cutscene_vote_seconds`, `cutscene_window_seconds`, `cutscene_watch`, `cutscene_watch_metres`, `cutscene_short_seconds` and `cutscene_together` require online_server and strand_token
- `cutscene_state`, `story_timers`, `cutscene_follow`, `story_steps`, `story_facts`, `order_gate`, `order_hide`, `setting_match` and `subtitle_relay` set to `true` require online_server and strand_token
- `title_flow requires game_thread, online_server and strand_token`
- `title_flow_apply requires title_flow`
- `title_flow_newgame_lab requires title_flow and title_flow_apply` / `refused in release builds`
- `title_flow_session must be at most 64 bytes` / `printable ASCII`
- `build_social requires build_received and game_thread`
- `others must be 0..32`
- `others requires puppet_probe`
- `others_carts requires puppet_probe and others`
- `others_vehicles requires puppet_probe and others`
- `rider_pose requires passenger_key and others_vehicles`
- `vehicle_push requires others_vehicles`
- `vehicle_drive_apply requires vehicle_drive, others_vehicles and parked_vehicles`
- `others_death_pose requires puppet_probe and others`
- `relay must be ADDRESS:PORT (numeric IPv4) on loopback or at the listed server`
- `relay requires others`
- `relay requires a nonzero player_id`
- `relay requires relay_key (letters, digits, - and _, at most 32)`
- `relay_mode must be broadcast`
- `relay_mode pairs was removed in 0.3.5: use broadcast (or leave relay_mode out)`
- `show_others must be everyone, friends or nobody`
- `relay_key, relay_mode, show_others and player_id require relay`
- `fight_handoff requires host_fights or join_fights`
- `travel requires group play, game_thread, game provider and online_server`
- `group_enemy_authority requires group_enemies and others (group play)`
- `group_enemy_native_damage requires group_enemy_authority and game_thread` (when asked for; its default follows them)
- `group_gazer_authority requires group_enemy_authority`
- `group_bt_hunts requires group_enemy_authority`
- `group_enemy_perceive_apply requires group_enemy_perceive and group_enemy_authority`
- `group_enemy_perceive_pick_apply requires group_enemy_perceive_apply`
- `spectate requires others, relay, game_thread and puppet_probe`
- `group_pings requires others, game_thread and puppet_probe`
- `group_signals requires others, game_thread and puppet_probe`
- `group_shout requires group_signals`
- `group_handover requires others, online_server, strand_token, game_thread and puppet_probe`
- `handover_key requires group_handover`
- `handover_key must be a virtual-key code 1..254`
- `handover_key is another co-op key (passenger_key or route_record_key)`
- `handover_key is a key co-op or the game already uses`
- `group_load requires group_handover and others_vehicles or others_carts`
- `route_together requires others and route_record_key`
- `group_pull_free requires others, game_thread and puppet_probe`
- `group_rescue requires others, game_thread and puppet_probe`
- `gestures requires game_thread, puppet_probe and partner_animation (the others see a gesture through it)`
- `partner_skeleton requires partner_animation (the pose goes in the animation sample)`
- `group_scan requires others, game_thread and puppet_probe`
- `group_together requires others, game_thread, puppet_probe, online_server and strand_token`
- `group_roster requires others, game_thread and puppet_probe`
- `story_panel requires game_thread`
- `status_key requires status_screen`
- `enemy_separate requires group_enemy_authority`
- `look_player requires keep_own_look`
- `look_from_other requires keep_own_look`
- `joiner_origin` and `joiner_generation` come together; `joiner_restore_key requires case_ledger`
- `look_player must be a Steam account number`
- `status_key must be a virtual-key code 0..254 (0: off)`
- `status_key is a key co-op or the game already uses`
- `story_panel_key requires story_panel`
- `story_panel_key must be a virtual-key code 1..254`
- `story_panel_key is a key co-op or the game already uses`
- `group_menu_key requires group_menu`
- `group_menu_key must be a virtual-key code 0..254 (0: the key of the group panel)`
- `group_menu_key is a key co-op or the game already uses`
- `story_card_terminal and story_card_cutscene require story_panel`
- `group_carry requires others, game_thread and puppet_probe`
- `host_fights and join_fights require the game provider and game_thread`
- `catch_feed requires the game provider and game_thread`
- `group_bosses requires others, game_thread and puppet_probe`
- `group_boss_replays requires group_bosses`
- `group_boss_higgs and group_boss_cliff require group_bosses`
- `KEY must be an aligned 32-bit RVA (0 = unknown)`
- `others_carry must be 0..32` (others)
- `others_weapon is "hand", "holster" or a helper name HLP_...`
- `others_weapon requires others_gear (the weapon is one of the copies on the body)`
- `others_carry requires others_gear (the cases hang on the copy of the backpack)`
- `others_gearlooks requires others_gear (the gear looks go with the gear set)`
- `war_shells requires shot_sync, the game provider and game_thread` (when asked for; its default follows them)
- `war_shells_draw requires shot_sync (the shells arrive on the shot channel)`, `war_shells_draw requires the game provider and game_thread` (when asked for; its default follows `war_shells`)
- `throw_props_apply requires shot_sync, the game provider and game_thread`
- `throw_send requires shot_sync, the game provider and game_thread`
- `others_gearlooks_apply requires others_gearlooks`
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
- `hostile_damage must be stamina, job or full`
- `hostile_damage requires hostile`
- `hostile_aim_degrees must be 1..90`
- `job_mode hostile requires hostile`
- `job_actions must be message, weather, enemies or boss`
- `job_token requires jobs and online_server (http://ADDRESS:PORT[/PREFIX]/auth/ds); letters and digits, at most 64`
- `strandbox_key must be a virtual-key code 0..254 (0: off)`
- `strandbox requires jobs (its dry run is the job runner)`
- `strandbox_key requires strandbox`
- `job_board_key must be a virtual-key code 0..254 (0: off)`
- `job_board_key requires jobs`

`travel` is checked for more than its message names: it requires `server_info`, `puppet_probe`, the relay,
group play, `game_thread`, the game provider and an `online_server` address with
the server's API path, and `strand_token`.

Keys that test mode's `materials` and `handover_key` may not take (`testKeyRefused`): the mouse buttons, Tab, Enter,
Escape, Shift, Ctrl, Alt, F1, F2, F3, F7, B, L, P, X, Y and N.

## Retired keys

`story_resync`, `story_key`, `share_story_orders`, `share_order_load`, `share_rewards`, `share_enemy_positions`,
`enemy_position_pull`, `enemy_position_goal`, `join_at_host`, `join_move`, `progress_mismatch` and `body_update_link`
are accepted and ignored since 0.3.5, so an old config still loads. `relay_mode` is accepted only with the value
`broadcast`. `group_enemy_positions` (MULEs in the same place) is accepted and ignored after 0.3.7; an old
`launcher.ini` that has it loads too, and the launcher no longer writes it. The mod logs `CONFIG KEY: a retired
feature's key, ignored` once at start for each retired key a config still has.

The two-player link was retired on 2026-12-07. Old configs still load; these keys do nothing: `peer`, `peer_slot`,
`udp_port`, `peer_udp_port`, `role`, `bind`, `partner`, `partner_gear`, `partner_marker`, `partner_vehicle`,
`partner_cart`, `partner_likes`, `partner_shout`, `partner_scan`, `partner_vitals`, `carry_visual`, `notices`,
`share_environment`, `share_enemies`, `share_orders`, `share_order_units`, `share_roads`, `share_saved_structures`,
`link`, `impairment` and `fault`. Old `launcher.ini` partner and lobby settings are ignored too. `partner_tag`,
`partner_poses`, `partner_animation`, `partner_shout_voice` and `passenger_key` keep their names and now apply to the
other players of a group.

## The config file

Place an exclusively copied (never linked) mod in
`<instance>/redirect-data/mod/mod.dll`, config at `mod.json` beside it:

```json
{"server":"127.0.0.1","slot":0,"nickname":"porter0","provider":"synthetic",
 "session":8127391,"logging":true,"required":true}
```

Every game of a group uses the same nonzero session. A cryptographic OS nonce is generated independently per process. The
nickname is local configuration only; protocol 1 has no nickname field. The strict
flat JSON schema rejects duplicate/unknown keys, invalid numbers/types, trailing
content, escapes, strings that are not UTF-8 and configs over 8192 bytes (4096 until route challenges). Config strings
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

<a id="a-group-config-no-partner"></a>
## A group config

A config names the players' own server; the players of a group meet on it:

```json
{"server":"100.90.1.2","slot":0,"nickname":"Porter","provider":"game","session":305419896,
 "required":true,"logging":true,"game_thread":true,"puppet_probe":true,"partner_tag":true,"help_page":true,"server_info":true,
 "others":15,"relay":"100.90.1.2:49100","relay_key":"w305419896","player_id":281474976710657,
 "online_server":"http://100.90.1.2:49100/w305419896/auth/ds","discovery_sha256":"<the pinned hash>"}
```

- `server`: required: the server's numeric unicast IPv4 address (`127.0.0.1` for the player who runs it)
- `relay`, `online_server`: their address must be loopback or exactly `server`; anything else is
  refused when the config is read
- `session`: the group's number: every player of a group has the same one 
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
  to that server through the game's own upload, one at a time, while the server says their older strand may be ([Offering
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
- `group_markers`: the pins each player puts on their map shown on the others' maps ([Map markers
  shared](features/map-markers.md)); requires `online_server`, `strand_token`, the game provider and `game_thread`. Off by default; the launcher writes it when it is chosen on Group settings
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
  them (broadcast only, sent in every HELLO; [How many players one player
  sees](server-api.md#near-cap-selection-and-viewer-choice)). The server's own record of their choice, set from the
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
  takes what one offers them, the server deciding each step ([Handing cargo over in group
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
  and `puppet_probe`,. Off by default; the launcher writes it when it is chosen on Group settings
- `group_boss_replays`: with `group_bosses`: a private-room Boss Battle replay (fact 12) is shared as a story boss too,
  so a BT boss (whale, titan) can be fought together on demand, without a save at that point of the story ("Story bosses
  together", "Boss Battle replays as story bosses"). With `group_replays` on as well, that feature still shares the
  start but leaves the boss's life to `group_bosses`. Off by default; for tests and later for players
- `group_boss_higgs`, `group_boss_cliff`: experimental human story boss health, separately enabled per kind; require
  `group_bosses`. Both **false by default**, pending live verification. Higgs covers `HiggsFistfight`, `M650Beach` and a
  bare `BossBattle` with Higgs's own actor up (the Boss Battle replay 290 sets no arena flag); Cliff covers
  `MemoriesOfCliff`, `WW1` and a bare `BossBattle` with Cliff's own actor up (replays 293 and 294 set no arena flag; 292
  sets `WW1`). No stagger reader yet
- `group_boss_mirror`, `group_boss_hits`, `group_boss_finish`: the shared boss copy (features/story-bosses.md, "The shared boss
  copy"). **true by default.** `group_boss_mirror`: a visitor's own Cliff or Higgs is frozen with the game's own Occupied message and
  placed at the owner's boss every tick, and its life and (Cliff's) gauge follow the owner's; a visitor's catcher (the
  story catcher and a BT-area fight's shown copy, features/fights.md "One catcher") is put to sleep and placed at the owner's, and the
  catcher runs in the game of the Sam it engages (a BT-area fight is then handed over as with `fight_handoff`, which it turns on). `group_boss_hits`: a hit a visitor
  lands on their copy goes to the owner's game and is applied there through the game's own hit path, once each, at most 10 a second
  per visitor. `group_boss_finish`: a visitor whose damage reaches the end of the owner's catcher lands a real hematic hit instead
  of leaving it at 0.05 percent. `group_boss_scale`: scales life damage on the owner's Cliff or Higgs by 1/(1+0.5(n-1))
  (never below a tenth) at the damage applier when n >= 2 players (the owner and visitors heard in the last 2.5 s) share
  the boss (Higgs phase-2 special finish `kind == 6` is never scaled; static and fake-oracle verified, not yet run live)
- `group_boss_hits_lethal`: **false by default.** A relayed hit that would take the owner's Cliff or Higgs to 0 life is refused
  (Cliff: capped to leave 1); true lets it through
- `group_boss_higgs_unit_rva`, `group_boss_cliff_unit_rva`: exact actor-unit vtable RVAs for the respective human boss,
  as unsigned decimal JSON numbers (aligned to 8 bytes, at most 32 bits); 0 = unknown, refuse. Higgs defaults to
  `65190008` (`0x3e2b878`, `DSHiggsGameActorUnit`, measured live in the Boss Battle replay 290); Cliff defaults to
  `65185968` (`0x3e2a8b0`, `DSCliffGameActorUnit`, measured live in the Boss Battle replays 292-294). Never use an
  arbitrary nearby NPC's unit
- `group_ziplines`: a zipline network across players: the links between this world's ziplines checked against the game's
  own rule and repaired, this player's zipline levels said to the server ([Zipline networks across
  players](features/ziplines.md)); requires `build_received`, `strand_token`, `game_thread` and `puppet_probe`. Off by default; the launcher writes it when it is chosen on Group settings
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
  `online_server` and `strand_token`. Off by default; the launcher writes it in group play with the notice
  token
- `story_panel`: the order strip (under the game's order tracker, while a shared story order has something pending) and,
  while `story_panel_key` is held, the group panel, drawn with the game's own HUD text ([Story orders on
  screen](features/story-panel.md)); requires `game_thread`. `story_panel_key` is a virtual-key code
  (default 115, F4); it refuses the keys this game and co-op use (the player list's O, PgUp, PgDn, [ and ] when
  `group_roster` is on, H, J, K, B, F1, F10, F11). Off by default; the launcher writes `story_panel` in group play.
  `story_card_terminal` and `story_card_cutscene` (both on with `story_panel`) draw the hand-in card at the terminal's menu and
  the vote card during a group cutscene vote; `false` turns one off
- `group_roster`: hold O for the players on this server (near and far, distance, direction, state) and, while it is
  held, ] and [ to watch one ([The player list in group play](features/roster.md)); the rule of `group_pings`. Off by
  default; the launcher writes it when it is chosen on Group settings
- `others_sound`, `others_voice`: the sound and voice sync ([Sound and voice from other bodies](features/sound-sync.md)). On by default, so the
  module sends and receives; nothing reaches the game until `others_sound_apply` (the Wwise detours and the replay) and `others_voice_apply` (the
  talk detour and `PlaySentence`) are on too. They are off until a live run has proved the addresses, so a default player's game is
  untouched and the module only counts what it heard (a line in the mod log)
- `spectate`: watch another nearby player's delivery through a camera the mod pushes on the game's camera stack
  (free-follow write on the porter's camera as fallback), local keyboard/mouse held back, Esc to return ([Watching
  another player](features/spectate.md)); requires `others`, `relay`, `game_thread` and `puppet_probe`.
  Off by default; the launcher writes it when it is chosen on Group settings
- `others_death_pose`: smooth collapse-and-respawn transition for downed other players in group play ([Death animation
  for other players](features/death-animation.md)); requires `puppet_probe` and `others`. Off by default;
  the launcher writes it when it is chosen on Group settings
- `slot`: still required (0..15), but no port is bound from it

The mod opens no direct socket. Other players come through the relay's own connected socket, as in [Other
players](features/others.md).

The proxy reads the same config and refuses to start the mod when `server` is not an address its network policy
reaches (loopback or one listed in `COOP_NETWORK_PEERS`): the config never widens that list
(`redirect/README.md`). So the modded game still talks to loopback and listed addresses only.

Tests: the rules in `unit.cpp` with a mutant (`CONFIG_SERVER_ANY`: any address once a server is listed). Not run: the
Windows socket path in a game (no direct socket, the relay alone).

## Keys the launcher writes from its Group settings

The launcher's **Group settings** page keeps the player's choices in `launcher.ini` and writes the matching keys into a group
config only (never a solo config). A choice that needs a part of group play the session lacks is left out, not
refused: the keys that need the server's notice token (`share_story_cases`, `group_enemy_authority`, `group_markers` and others) are written only with it.
Every option is listed with its audience and status in [launcher-options.md](launcher-options.md).

| `launcher.ini` key | Mod key | Written when |
|---|---|---|
| `share_story_cases` (0) | `share_story_cases`, with `story_finish` and `story_early_finish` | with the notice token: `true` and both choices with their values, always (Split story cargo has no switch in the launcher; the mod's key stays for a hand-written config). The launcher does not write `story_take_cases`, `story_last_case` or `story_delivered_cargo`; the mod accepts and ignores them |
| `story_shared` (not a launcher.ini key: set from the choices) | `story_shared` | `true` with the notice token when the group plays one shared story |
| `story_lead` (`each`) | `story_lead` | `each` or `one`, with the notice token, always |
| `story_early_finish` (`allow`) | `story_early_finish` | `allow`, `ask` or `all` |
| `cutscene_skip` (`each`) | `cutscene_skip` | `majority`, `all` or `host`, with the notice token |
| `cutscene_watch` (`auto`) | `cutscene_watch` | `off` or `anywhere`; `auto` is `off` in a story of one's own (the mod's `near` is not written), with the notice token |
| `cutscene_watch_metres` (120), `cutscene_short_seconds` (15) | the same names | not at their defaults, 0 to 100000 and 0 to 600, with the notice token |
| `cutscene_vote_seconds` (60) | `cutscene_vote_seconds` | 10 to 120 and not 60, with the notice token |
| `cutscene_window_seconds` (120) | `cutscene_window_seconds` | 10 to 600 and not 120, with the notice token |
| `quick_chat` (0) | `quick_chat` | on, with `chat` |
| `spectate` (0) | the same name | on, with other players drawn |
| `group_bosses` (1) | `group_bosses`, with `group_boss_higgs` and `group_boss_cliff` | on, with other players drawn; `false` when turned off (the mod's default is on in group play) |
| `story_panel` (1) | the same name | on in group play (the launcher's default) |
| `group_enemy_authority` (1) | the same name | on, with other players drawn and the notice token |
| `host_fights` (1), `join_fights` (1) | the same names | `true` when on, `false` when off (the mod's default is on in group play), always |
| `body_detail_metres` (30), `body_hide_metres` (0) | the same names | a value other than the default, 0..10000 |
| `group_markers`, `parked_vehicles`, `group_voidouts`, `group_footpaths`, `group_wear`, `group_board`, `group_replays` (0) | the same names | on, with the notice token |
| `group_ziplines` (0) | the same name | on, with the notice token and `build_received` |
| `rider_pose`, `vehicle_push`, `others_death_pose`, `group_pull_free`, `group_scan`, `group_roster`, `group_carry` (0) | the same names | on, with other players drawn |
| `gestures` (0) | the same name | on |
| `group_load` (0) | the same name | on, with cargo hand-over (the notice token and other players drawn) |
| `group_boss_replays` (0) | the same name | on with `group_replays` (one box, Boss Battle replays together), while `group_bosses` is written |
| `own_keys` (absent) | the same name | when a key is not the usual one, in every kind of session. The other key settings always hold the usual codes: `route_record_key` K, `handover_key` H, `strandbox_key` F6 |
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
| `coop-swarm`, `/coop/` server calls | test tools, the server's HTTP paths |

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

