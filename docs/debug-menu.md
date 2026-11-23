# The debug menu (F7)

An in-game menu to try the mod's features and their interactions quickly: stand-ins, teleports, cargo, vehicles,
MULEs, BTs, bosses, structures, weather, the group-play keys and the diagnostics, each one key press away, with a
status line and a log of what each action did. It is for testing, not for players: it is off unless the config asks
for it.

- **Turn it on**: `"debug_menu": true` in the mod's config (needs the game provider and `game_thread`), or test mode
  (`test_mode`, a group server's rule or the player's Settings box) which opens it too. Most actions are the lab's
  command files, which are read only with `puppet_probe` on; without it those actions say "off here" and refuse.
- **Open and close**: **F7** (F7 is not in the game's recorded default bindings, F8 is; not one of the mod's keys, and
  test mode's material key may not take it). Pad: press **both sticks** together.
- **Keys while it is open**: Up/Down choose, Enter (or Right) opens a category, Enter runs an action, or first opens its
  numbers: Up/Down choose a number, Left/Right change it by one step, PgUp/PgDn by ten, Enter runs it, Esc goes back.
  Esc (or Left) on the action list goes back to the categories; Esc there, or F7, closes. Pad: D-pad, A runs, B goes
  back, LB/RB page. The keyboard is the menu's while it is open (the game does not see the keys; the mod's own keys are
  held back). The pad still reaches the game too: the proxy has no hold-back for the real pad.
- **What it shows**, on the game's common telop (the caption F1's page uses): the category's actions (9 at a time,
  "(not yet)" and "(off here)" marked), the selected action's numbers, one line about the selected action (what it
  runs, or why it cannot), a status line (where the porter is, a game event, the players near, the commands taken of
  those posted, test mode), and the last four log lines: what ran or why it was refused, and the mod's own log lines
  for 5 s after an action (so `RIDE goto done` or `CARGO list ...` shows in the menu).
- It closes by itself when a game event starts, another menu or dialogue of the game comes up, chat is typed, the quick
  chat wheel or the server page is open, or a watch of another player runs; it opens only in the world.

## One command path

Every command action calls the same code a test driver reaches by writing a command file. A command is one line,
`VERB [ARGS...] STAMP`, for one command file in the mod's folder (`puppet.cargo`, `puppet.ride`, ...). The menu posts
that line to an in-memory inbox (`mod/commands.h`); each command handler takes its next command with
`Runtime::takeCommand`, which looks at the inbox first and then at the file, so the handler parses and runs it the
same way whichever way it came. The menu has no copy of any command. A line no handler takes within 10 s is dropped
and the log says so ("not taken in 10 s: puppet.map ring": that feature is off here). At most 16 lines wait at once.

The other two kinds of action are the same paths again: a **toggle** flips the switch the mod reads every tick (test
mode's stamina, blood and battery, the same ones F3 switches), and a **press** closes the menu and holds one of the
mod's own keys for the player (150 ms unless the action says longer: 2 s for the quick-chat wheel, 3 s for the player
list, 5 s for F1), so the feature's own key handling runs, with its own checks.

`puppet.menu` (a command file, read through the same path): `open`, `close`, `key up|down|left|right|enter|back|pgup|pgdn`,
`run ID [V...]` (an action by its id with its numbers, as if chosen and run), each with the run's stamp. `mod_status`
has `debug_menu` (`on`, `ready`, `open`, `level`, `category`, `action`, `runs`, `refused`, `draws`, `posted`, `taken`,
`queued`). Log lines start with `DEBUGMENU` (`DEBUGMENU panel on: F7 (pad: both sticks)`, `DEBUGMENU -> puppet.cargo
rain 60`, `DEBUGMENU refused enemies.spawnmule: not yet (...)`).

## What the mod exposes (the inventory)

### Command files (lab, `puppet_probe`)

Each line is `VERB ARGS STAMP`. Numbers are packed where a verb takes one number.

| File | Verbs | Menu |
|---|---|---|
| `puppet.double` | `peer` (the partner; in group play the nearest other player, 2 m to his right), `echo`, `echoown`, `lead`, `off`, `still`, `crowd N` (0..200), `own<hex mask>` (research) | Players: all but `still` and `own` |
| `puppet.ride` | `on`, `off`, `park`, `rider`, `lead K` (1..3), `goto X Y Z`, `place X Y Z H`, `seat R F U`, `passenger on HELPER [parent]` / `off`, `tag on/off/all/near`, `stack N`, `stack auto/off`, `stack at ...`, `stack across ...`, `voice N`, `pulse`, `vitals`, `notice`, `continue` | Players, Movement, Vehicles, Server; not `seat`, `passenger`, `stack at/across`, `voice`, `pulse` (research) |
| `puppet.cargo` | `create ID`, `give ID`, `delete`, `list M`, `hand 6/7`, `part N`, `stream 1/2/3`, `gear 1/2`, `upgrade 0/ID`, `supply 0/2000000+ID*10+M/3000000+ID`, `voidout 0/N/1000+N`, `paver 0/ID*10+K/1000000+ID`, `gazer 1/2`, `catcher 0/1/4/100+N`, `storybosshit 100+N`, `catcherend R`, `cart N`, `cartmove N`, `cartlink 0/1/2`, `cartdel ID`, `rain S`, `unitlose`, `unit`, `loadinfo`, `loadsave`, `loadmake`, `rewards 0/1`, `reward_add`, `order N/+1e9/+2e9`, `mule 0..3`, `muleat N`, `mulemove CM`, `mulegoal N`, `mulegoto CM`, `unbuild MASK`, `request CODE`, `construct TYPE`, `replay N`, `replaylog 0/1`, `privateroom 1/2` (0, the direct exit, is refused: it crashed the game twice), `replaycode CODE(+256)`, `bosslife 0/1`, `reptrace 0/1`, `perfrate`, `perfshadow`, `perfhide`, `perffar`, `perfminlod`, `perfpbd`, `tocart`, `catcherat X Y Z [T]`, `catcherat_move X Y Z [T]`, `catcherat_end 0/1/4`, `mulereinforce N [X Y Z]`, `mulerelease 0/1`, `catcherkeep [T]`, `catcherkept`, `catcherfar X Y Z [T [S]]`, `catcherfar_drop 0/1`, `scenefact M 0/1/2`, `missioncheck ID [F]`, `missionstart ID`, `catcherkeep_near`, `arenakeep`, `arenadrop`, `arenarestore` (open-world spawners, below) | Cargo, Vehicles, Enemies, Bosses, Structures, World, Diagnostics; not `give`, `delete`, `part`, `storybosshit`, `stream`, `gear`, `cartdel`, `loadsave`, `loadmake`, `tocart`, `perfshadow`, `perfminlod`, `perfpbd`, `voidout 1000+N` (research or two-step tests) |
| `puppet.story` | `save 1`, `state 0`, `key 1`, `watch S`, `load TYPE*100+SLOT` | World |
| `puppet.gear` | `on`, `off` | Players |
| `puppet.marker` | `on`, `off`, `ping`, `key VK` | Group features: not `key` |
| `puppet.help` | `at PIVOT X Y`, `show`, `hide` | Diagnostics has F1 as a press instead |
| `puppet.chat` | `open`, `type WORD`, `enter`, `esc` | Group features: `open` |
| `puppet.spectate` | `spectate ID`, `spectate stop`, `stop`, `orbit DX DY` | Players: stop only (a relay id needs a picker) |
| `puppet.map` | `kind N`, `hudkind N`, `hudicon N/off`, `hudicons`, `hudnames N`, `clear`, `ring METRES COUNT` | Group features, Diagnostics |
| `puppet.pins` | `kind N`, `place X Y Z GROUP POINT`, `remove GROUP` | not in the menu (map pins test) |
| `puppet.roster` | `at PIVOT X Y` | not in the menu (layout) |
| `puppet.ui` | `on`, `off`, `state`, `dump` | Diagnostics |
| `puppet.vehicle` | `read`, `watch`, `off` | Vehicles |
| `puppet.environment` | `read` | World |
| `puppet.zipline` | `links` | Structures |
| `puppet.body`, `puppet.spawn` | research bodies (one experiment each; `create` froze the mod live) | never; still read from their files only |
| `pad.script` | the scripted pad, keys and mouse | never: the menu is driven by `puppet.menu` instead |

### The mod's keys (the menu presses them)

B ping, L like, H hand over / carry / load (or `handover_key`), N blood and pull free, hold X quick chat, Y chat, hold
O player list, K route record, J ride along (`passenger_key`), NumPad 1..5 gestures, P server page, F1 co-op keys, F2
bug mark, F3 test-mode switches, U test mode's material crates (`test_mode` materials), F9 story catch-up
(`story_key`). F7 is the menu itself.

### Config feature keys (read once at start)

They cannot be switched from the menu (the features are built when the mod starts); the menu lists "Switch a group
feature on or off" as not yet. Group play: `group_cargo`, `group_enemies`, `group_enemy_positions`, `group_voidouts`,
`group_replays`, `group_bosses`, `group_boss_replays`, `group_pings`, `group_signals`, `group_shout`, `group_handover`,
`group_load`, `group_pull_free`, `group_rescue`, `group_carry`, `group_footpaths`, `group_ziplines`, `group_scan`,
`group_together`, `group_roster`, `group_board`, `group_orders`, `group_roads`, `group_wear`, `group_materials`,
`group_signs`, `group_markers`, `host_fights`, `join_fights`, `fight_handoff`, `others`, `others_gear`, `others_carry`,
`others_vehicles`, `others_carts`, `others_death_pose`, `parked_vehicles`, `rider_pose`, `vehicle_push`, `spectate`,
`travel`, `gestures`, `player_colours`, `player_map`, `player_hud`, `player_stats`, `chat`, `quick_chat`, `server_info`,
`help_page`, `notices`, `strand_notices`, `lost_cargo_notices`, `build_received`, `build_social`, `offer_strand`,
`server_world`, `free_build`, `route`, `route_together`, `test_mode`, `debug_menu`. Two players: `partner`,
`partner_gear`, `partner_marker`, `partner_vehicle`, `partner_likes`, `partner_tag`, `partner_shout`, `partner_scan`,
`partner_vitals`, `partner_cart`, `partner_poses`, `carry_visual`, `share_*`, `story_resync`, `share_environment`,
`enemy_position_*`.

### What the live smokes drive (and where it is in the menu)

| A smoke needs | Menu |
|---|---|
| stand-in partner (`double peer`, `lead`, `off`) | Players and stand-ins |
| teleports (`ride goto`, `ride place`) | Movement and teleport: to X Y Z (starts where you stand), by metres, exact place |
| partner vehicle drawn, lead vehicle (`ride on`, `lead K`, `park`) | Vehicles |
| catcher bring and hits (`cargo catcher 0`, `catcher 100+N`) | Bosses |
| Boss Battle replays (`privateroom 1`, `replaylog 1`, `replay 0`, `replaycode CODE`, `bosslife 1`) | Bosses |
| MULE states and positions (`mule K`, `muleat N`, `mulemove`, `mulegoal`, `mulegoto`) | Enemies |
| gazer kills, voidouts (`gazer`, `voidout`) | Enemies |
| open-world spawners (`catcherat`, `catcherat_move`, `catcherat_end`, `mulereinforce`, `mulerelease`) | Bosses, Enemies |
| rain on demand (`rain S`) | World, time and weather |
| checkpoints (`story save 1`, `story key 1`) | World; F9 in Diagnostics when `story_resync` is on |
| orders, units, loads, rewards (`order`, `unit`, `loadinfo`, `rewards`, `reward_add`) | Cargo |
| structures (`construct`, `request`, `upgrade`, `supply`, `paver`) | Structures |
| floating carriers (`cart`, `cartlink`) | Vehicles |
| hand-over, carry, load (H), pings (B), likes (L), rescue and pull-free (N), quick chat (X), roster (O), gestures | Group features (presses) |
| chat (`chat open`) | Group features |
| map test ring, HUD names and icons (`map ring`, `hudnames`, `hudicons`) | Group features, Diagnostics |
| UI state (`ui state`) | Diagnostics |
| lockers, delivery board, rankings, wear, signs, death pose, photo mode | the game's own menus and the features' own paths; nothing to start from the menu |

### Open-world spawners (lab, UNVERIFIED live)

Lab commands of `puppet.cargo` (`mod/spawners.h`; the research is `research/open-world-spawners.md`, the offsets
`mod/game_offsets.md` "Open-world spawners"). They run only with `puppet_probe` on the game thread, in the world, not in
a game event and not riding a vehicle (`SPAWN refused: ...` otherwise). Every step is logged with `SPAWN`. None has run
in a game yet: treat each as an experiment in a disposable copy.

| Command | What it does | Menu |
|---|---|---|
| `catcherat X Y Z [T]` | a BT catcher fight at the point: the guards (a fight runs, a cleared sphere), then the game's fight request at the point (type T: 0 octopus, 1 quad, 2 whale, 3 titan, 4 ghost, 8 any, the default), then what catcher command 0 does after it. Refused outside every territory whose catcher unit is loaded | Bosses: at X Y Z; N m east of me |
| `catcherat_move X Y Z [T]` | the same at a point outside the territories: the nearest territory with its catcher unit loaded (T 8: an octopus or quad one) is moved to the point for the call and put back right after it; the territory and both centres are logged. A territory is loaded only near a BT area (live st1: none at Lake Knot), and the game's own territory check (`0x2a15c00`) must pass at the point: catcher spawn points (BT-area world data) within the territory's point range, no crater, the place streamed (live st2: 350 m outside the BT area by 668,252 nothing was picked). So it reaches points near a BT area's spawn points; a point the check refuses is refused before the request, with the range logged per territory. Not anywhere yet (research/open-world-spawners.md) | Bosses: N m east of me, outside the BT area |
| `catcherat_end 1/4/0/101/104` | catcher command 1 (send it back, the area cleared) or 4 (force off, untested), with the fight records and cleared spheres logged before and after (a new sphere's distance to the last point and to the moved territory's own centre); 0 only reads. 101 / 104: the same, then for 60 s every cleared sphere that was not there before is taken out of the catcher manager's list again, so a trap leaves none to be saved. A cleared sphere is {x, y, radius, seconds left}: the territory's centre, its encounter radius and a 300 s countdown (live st1: 717.3, 252.4, 230 at the BT area by 668,252) | Bosses: send it back, force it off (each with or without the cleared sphere), log |
| `catcherkeep [T]` | keeps the nearest loaded territory of type T (8: any, the default) to the porter and its catcher unit resource alive with one engine reference each, so they outlive their file: at a BT area for an octopus or quad, in a Boss Battle replay arena for the titan (3) or whale (2). At most 4; the references before and after are logged | none (lab files) |
| `catcherkept` | read only (also in the private room): each kept territory still the object kept (vtables, UUIDs, references), how often the catcher manager lists it, whether its catcher unit is loaded | none |
| `catcherfar X Y Z [T [S]]` | a catcher fight at any point with a kept territory of type T (8: any kept): the guards, then, when its file is gone, the territory listed again as its file's load would (the catcher manager's own handler, which also makes its catcher unit), moved to the point, a catcher spawn point at the point for the territory check and the request only, then the request. The territory stays at the point and listed for the fight. Refused when a kept object is no longer the one kept (freed with its file). A whale or titan needs its body data loaded (`arenarestore` re-streams it; live ak2) unless S is 2. A territory whose BT area is gone has no scene record (`T+0x1e0` null), which the game's pick reads (live sf1: a crash at `0x29fb885`): refused and unlisted at once unless S is 1, which sets a mod-owned stand-in record (the point, the territory's radius) while it is listed (live sf3: a quad fight 1 km from its BT area, put back cleanly). A whale or titan territory away from its arena is refused even then (live sf4: the fight began, then the game crashed in the titan's damage component and the whale's strand-object controller, whose data went with the arena's file); S 2 tries anyway (lab) | none |
| `scenefact M 0/1/2` | the activation fact of the mission scene resource M (a `DSMissionSceneResource`, address in hex; the kit's `bossdata_read.py --missions` lists them and names the one whose scene a titan or whale arena is): 2 reads it, 0/1 set it with the game's SetBooleanFact in the current fact context and read it back. Refused unless M is a mission scene resource and its fact a BooleanFact. UNVERIFIED: whether setting it loads the scene in the open world is what it is for | none |
| `missioncheck ID [F]` | read only, also in the private room: the game's own mission start check (`0x33b0bc0`, which the start `0x33b80a0` asks first) for mission ID, and each of its conditions apart (record, kind, the flags rule, version, running or queued), to name what refuses a Boss Battle replay's start in the open world | none |
| `missionstart ID` | one of the 17 Boss Battle replay ids started where the porter is, as the private room's replay node does: the record reset (`0x3348020`), then the start (`0x33b80a0(S, ID, 0, 0)`); refused unless it is a replay id, none runs (fact 12), the save has its record and the game's own start check says yes. The room node's own reset and the note to the nearest facility are not done; the end is the replay's own (Game Over, its first option). UNVERIFIED | none |
| `catcherkeep_near` | for the jobs runner: keeps the nearest loaded octopus or quad territory (its catcher unit loaded) unless an intact octopus/quad one is kept already; call it whenever the porter passes a BT area, so a far boss trap (`catcherfar X Y Z T 1`) can be armed later | none |
| `arenakeep [1]` / `arenadrop` | lab experiment (a whale or titan arena is refused unless 1: live ak4 crashed at its unload): one reference on each kept territory's arena scene (`T+0x1e0`), the scene's object collection (`+0x80`) and its unit's body data (`R+0x38`), logged with counts; `catcherkept` reads them (same objects? body link loaded?); `arenadrop` gives them back (also in the private room) | none |
| `arenarestore` | lab: each kept territory whose arena scene `arenakeep` holds and which nobody lists: its scene record set to the held scene (no stand-in), listed the game's way (its catcher unit made, which asks for the unit's body data again); listed, unit and body link logged. `arenadrop` unlists it first. Also in the private room (live ak1: the held scene, collection and body object outlived the titan's replay; its body link did not) | none |
| `catcherfar_drop 0/1` | after the fight (`catcherat_end 1` or `101`, then no active record; refused while one runs): the borrowed territory back to its own centre and, when `catcherfar` listed it, unlisted the game's way (which takes its catcher unit away too); 1 also gives the kept references back | none |
| `mulereinforce N [X Y Z]` | N (1..8) new MULEs from the game's reinforcement request on the nearest loaded patrol path, no camp, at most what the default MULE unit still takes; with X Y Z each is moved there (a ring of 2.5 m) with the MULE actor's own teleport. The ids are logged and kept | Enemies: N new MULEs; N new MULEs M m east of me |
| `mulerelease 0/1` | the MULEs made here: 0 releases each and removes it from the reinforcement lists and the id->route map as the game's own expiry does (one that belongs to a camp is left); 1 sets their lifetime to a tick so the game's expiry removes them, which it counts only while the MULE's actor `+0x11c` is 3..5 or bit 6 of `+0x120` is clear (live st1: held, still listed 15 s later with the porter knocked out beside it); for a job's cleanup use 0 | Enemies: remove; let the game expire them |

`catcherend R` (an end message with reason hash R to every catcher) is an older, different research command; the
spawner's end is `catcherat_end`.

**Jobs.** The job runner's actions (`docs/jobs-design.md`) route to these commands: `boss_trap` with boss `catcher` ->
`catcherat X Y Z` when the place lies in a loaded BT territory, `catcherat_move X Y Z` otherwise; its cleanup ->
`catcherat_end 1`; `spawn_mules` / a MULE trap -> `mulereinforce N X Y Z`; its cleanup -> `mulerelease 0`. The names are
`spawners::CatcherAt`, `CatcherAtMove`, `CatcherAtEnd`, `MuleReinforce`, `MuleRelease`. Anywhere (UNVERIFIED live): a
territory kept beforehand (`catcherkeep` at a BT area, or in the titan's or whale's replay arena), then `catcherfar X Y Z
T`, cleanup `catcherat_end 101` and, once the fight is over, `catcherfar_drop` (`spawners::CatcherKeep`, `CatcherFar`,
`CatcherFarDrop`). Higgs and Cliff have no open-world spawner.

## Not yet (listed, refused, and what each needs)

| Entry | What it needs |
|---|---|
| Spawn a MULE | a single MULE by itself; MULE reinforcements (`mulereinforce`, above) are the game's own call for new MULEs |
| Spawn BTs here | the BT area's spawn call (BTs come from the game's BT areas, not from a create call the mod knows) |
| Spawn a terrorist | as the MULE, for the terrorist actors |
| Alarm the nearest camp | which camp is nearest (the `mule` test alarms every calm camp at once) |
| Start a chosen BT boss here | a live check of `catcherkeep` / `catcherfar` (above): a kept octopus, quad, whale or titan territory anywhere. Until then the octopus or quad catcher has `catcherat` near a BT area and `group_boss_replays` uses the private room's replays |
| Start a human boss fight (Higgs, Cliff) | the human-boss readers under way (their actor units are not verified) |
| Spawn a truck, a reverse trike | a vehicle spawner (the garage's call is not known; `lead K` draws a vehicle the mod drives, not a real one) |
| Charge my vehicle's battery | the riding vehicle's charge field (the resource's `+0x130` is the capacity setting) |
| Make cargo of a chosen kind | a list of the game's item hashes by name; only resins is known (the material crate entry uses it) |
| Give a weapon or equipment | a give-equipment call |
| Teleport to another player, to the map marker | a player picker over the relay's positions; the map marker's position read |
| Watch a chosen player | a player picker (watching works from the player list: hold O, then [ or ]) |
| Spawn a stand-in player that walks on its own | a bot body: the stand-ins only copy this porter or a real partner |
| Set the time of day; stop the day and night cycle | a command for the time setter `environment.h` already checks (`Game_SetTimeOfDay`); the cycle's switch is known, never called |
| Set the weather | only a timed rain is known (`rain`) |
| Place any structure kind from a list | names for the game's structure type numbers (`construct` takes the numbers) |
| Switch a group feature on or off | features that can start and stop while the mod runs; today they are built at start from the config |
| Send a chat line; kick, mute, set a rule | a text field in the menu; server administration is the server's |

## Tests

`mod/debugmenu_test.cpp` (in `make -C mod game-thread-test`): the gate (off by default, on with `debug_menu` or test mode,
`debug_menu` refused without the game thread, F7 refused as test mode's key); the shared path (`commands.h`: the line,
command file names, the inbox's order, peek, expiry and cap, the handlers' own parser taking a menu line); the
catalogue (unique ids, every command naming a command file, every not-yet entry with its reason, the toggles refusing
without test mode); navigation (closed until opened, categories and actions wrapping, back and close, reopened where
it was, a game event closing it); numbers (a position starting where the porter stands, steps, ten steps, bounds,
packed numbers such as `catcher 100+N` and `replaycode CODE+256`); refusals (not yet, off here, no such action: nothing
posted); toggles and presses; the log (the mod's lines only for a while after an action), the status line at most once a
second, a HUD that was not ready; the pad's edges and chord; `puppet.menu`. Mutants: `DEBUGMENU_DEFAULT_ON` (the
config's default), `DEBUGMENU_NOT_YET_RUNS`, `DEBUGMENU_OFF_RUNS`, `DEBUGMENU_EVENT_OPEN`, `COMMANDS_KEEP`
(`test_game_thread_mutants.py`). `mod/test_testmode.py` `panel` (the fake world, the real mod): F7 through the scripted
pad opens it, `puppet.menu run diag.ui` reaches the `puppet.ui` handler (its `UI state:` line after the menu's), a
not-yet entry posts nothing, and there is no menu without `debug_menu`.

Live once (2026-11-22, two copies in group play): F7 and the real arrow keys, Enter and Esc work; the telop shows all
eleven categories, the status line and the log uncut; rain, the UI line, the catcher, a MULE knocked out, a ping by
the B key path all ran through the menu; spawning a MULE was refused and posted nothing. Two failures, fixed since and
not run again: `move.by` posted its `goto` but nothing moved (the `goto` handler had no teleport unless `ride on` or the
passenger key had made one; it now makes it itself), and `peer` had nothing to copy in group play (it now copies the
nearest other player, 2 m to his right). The pad's D-pad and chord did not reach the menu from a pad script (the menu
read only the real pad; it now reads a running pad script's buttons too). Not seen yet: the real pad.
