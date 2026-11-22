# Debug menu (F7)

Engineering reference for OpenStrand's in-game testing menu (`mod/debugmenu.h`, `mod/commands.h`), its unified command
path and its full inventory of command files, mod keys and config flags. For contributors and testers using test mode.
The menu is off by default and is not intended for ordinary play.

- [Enabling and controls](#enabling-and-controls)
- [One command path](#one-command-path)
- [Inventory](#inventory)
- [Not yet implemented](#not-yet-implemented)

## Enabling and controls

- **Enable:** set `"debug_menu": true` in `mod.json` (off by default; requires the game provider and `game_thread`),
  or enable test mode (`test_mode` via a server rule or launcher Settings), which also opens the menu. Most actions
  dispatch through command files and require `puppet_probe`; without it, those entries display `(off here)` and refuse.
- **Open and close:** press **F7** (unused in the game's recorded default bindings — **F8** is bound — and forbidden as
  test mode's material key), or press **both controller sticks** together.
- **Navigation:**
  - Keyboard: **Up** / **Down** select; **Enter** (or **Right**) opens a category or runs an action; when an action has
    numeric parameters, **Up** / **Down** select a parameter, **Left** / **Right** change by 1 step, **PgUp** / **PgDn**
    change by 10 steps, **Enter** runs and **Esc** goes back. **Esc** (or **Left**) returns from actions to categories;
    **Esc** on categories or **F7** closes the menu.
  - Gamepad: **D-pad** navigates, **A** runs, **B** goes back, **LB** / **RB** page.
  - Input isolation: keyboard input is held back from the game and from the mod's own keys while the menu is open. Real
    gamepad input still reaches the game because the proxy has no real-pad hold-back.
- **Display:** rendered on the game's common telop (the same caption surface as **F1**): up to 9 actions at a time
  marking `(not yet)` and `(off here)`, selected parameter values, one description line (what it runs or why it
  refuses), a status line (porter coordinates, active game event, nearby players, commands taken vs posted, test mode),
  and the last 4 log lines (menu actions/refusals plus mod log lines for 5 s after an action, such as `RIDE goto done`
  or `CARGO list ...`).
- **Auto-close:** opens only in active gameplay; closes automatically when a game event starts, another game menu or
  dialogue opens, chat input opens, the quick-chat wheel or server page opens, or watching another player starts.

## One command path

Every command action uses the exact same code path as test command files (`VERB [ARGS...] STAMP` for a command file
such as `puppet.cargo` or `puppet.ride`):

- The menu posts a command line to an in-memory inbox ([`mod/commands.h`](../../mod/commands.h)).
- Each handler calls `Runtime::takeCommand`, which checks the inbox before reading the file on disk, so parsing and
  execution are identical. The menu duplicates no command implementation.
- Unclaimed lines expire after 10 s with a log line (`"not taken in 10 s: puppet.map ring"`, indicating the feature is
  off). At most 16 lines may be queued at once.

The other two action types also reuse existing paths:

- **Toggle:** flips the runtime switch read every tick (test mode's stamina, blood and battery — the same switches
  **F3** controls).
- **Press:** closes the menu and holds one of the mod's keys for the player (150 ms default; 2 s for the quick-chat
  wheel, 3 s for the player list, 5 s for **F1**), running the feature's normal key handler and guards.

### Automation, status and logs

- `puppet.menu` command file (with run stamp): `open`, `close`, `key up|down|left|right|enter|back|pgup|pgdn`, and
  `run ID [V...]` (runs an action by ID with numeric arguments).
- `mod_status` exposes `debug_menu`: `on`, `ready`, `open`, `level`, `category`, `action`, `runs`, `refused`, `draws`,
  `posted`, `taken`, `queued`.
- Log prefix: `DEBUGMENU` (for example `DEBUGMENU panel on: F7 (pad: both sticks)`,
  `DEBUGMENU -> puppet.cargo rain 60`, `DEBUGMENU refused enemies.spawnmule: not yet (...)`).

## Inventory

### Command files (`puppet_probe`)

Each command line has the form `VERB ARGS STAMP` (packed integers where a verb accepts one number).

- `puppet.double`
  - Verbs: `peer` (partner; in group play, nearest other player 2 m to their right), `echo`, `echoown`, `lead`, `off`,
    `still`, `crowd N` (`0..200`), `own<hex mask>` (research)
  - In menu: Players: all except `still` and `own`.
- `puppet.ride`
  - Verbs: `on`, `off`, `park`, `rider`, `lead K` (`1..3`), `goto X Y Z`, `place X Y Z H`, `seat R F U`, `passenger on
    HELPER [parent]` / `off`, `tag on/off/all/near`, `stack N`, `stack auto/off`, `stack at ...`, `stack across ...`,
    `voice N`, `pulse`, `vitals`, `notice`, `continue`
  - In menu: Players, Movement, Vehicles, Server; excludes `seat`, `passenger`, `stack at/across`, `voice`, `pulse`
    (research).
- `puppet.cargo`
  - Verbs: `create ID`, `give ID`, `delete`, `list M`, `hand 6/7`, `part N`, `stream 1/2/3`, `gear 1/2`, `upgrade 0/ID`,
    `supply 0/2000000+ID*10+M/3000000+ID`, `voidout 0/N/1000+N`, `paver 0/ID*10+K/1000000+ID`, `gazer 1/2`, `catcher
    0/1/4/100+N`, `storybosshit 100+N`, `catcherend R`, `cart N`, `cartmove N`, `cartlink 0/1/2`, `cartdel ID`, `rain
    S`, `unitlose`, `unit`, `loadinfo`, `loadsave`, `loadmake`, `rewards 0/1`, `reward_add`, `order N/+1e9/+2e9`, `mule
    0..3`, `muleat N`, `mulemove CM`, `mulegoal N`, `mulegoto CM`, `unbuild MASK`, `request CODE`, `construct TYPE`,
    `replay N`, `replaylog 0/1`, `privateroom 0/1`, `replaycode CODE(+256)`, `bosslife 0/1`, `reptrace 0/1`, `perfrate`,
    `perfshadow`, `perfhide`, `perffar`, `perfminlod`, `perfpbd`, `tocart`
  - In menu: Cargo, Vehicles, Enemies, Bosses, Structures, World, Diagnostics; excludes `give`, `delete`, `part`,
    `storybosshit`, `stream`, `gear`, `cartdel`, `loadsave`, `loadmake`, `tocart`, `perfshadow`, `perfminlod`,
    `perfpbd`, `voidout 1000+N` (research or two-step tests).
- `puppet.story`
  - Verbs: `save 1`, `state 0`, `key 1`, `watch S`, `load TYPE*100+SLOT`
  - In menu: World.
- `puppet.gear`
  - Verbs: `on`, `off`
  - In menu: Players.
- `puppet.marker`
  - Verbs: `on`, `off`, `ping`, `key VK`
  - In menu: Group features: all except `key`.
- `puppet.help`
  - Verbs: `at PIVOT X Y`, `show`, `hide`
  - In menu: Diagnostics uses **F1** press instead.
- `puppet.chat`
  - Verbs: `open`, `type WORD`, `enter`, `esc`
  - In menu: Group features: `open`.
- `puppet.spectate`
  - Verbs: `spectate ID`, `spectate stop`, `stop`, `orbit DX DY`
  - In menu: Players: `stop` only (selecting a relay ID needs a picker).
- `puppet.map`
  - Verbs: `kind N`, `hudkind N`, `hudicon N/off`, `hudicons`, `hudnames N`, `clear`, `ring METRES COUNT`
  - In menu: Group features, Diagnostics.
- `puppet.pins`
  - Verbs: `kind N`, `place X Y Z GROUP POINT`, `remove GROUP`
  - In menu: Not in menu (map pins test).
- `puppet.roster`
  - Verbs: `at PIVOT X Y`
  - In menu: Not in menu (layout).
- `puppet.ui`
  - Verbs: `on`, `off`, `state`, `dump`
  - In menu: Diagnostics.
- `puppet.vehicle`
  - Verbs: `read`, `watch`, `off`
  - In menu: Vehicles.
- `puppet.environment`
  - Verbs: `read`
  - In menu: World.
- `puppet.zipline`
  - Verbs: `links`
  - In menu: Structures.
- `puppet.body`, `puppet.spawn`
  - Verbs: Research bodies (one experiment each; `create` froze the mod live)
  - In menu: Never in menu; file-only.
- `pad.script`
  - Verbs: Scripted pad, keyboard and mouse
  - In menu: Never in menu; drive the menu via `puppet.menu`.

### Mod keys pressed by the menu

**B** ping, **L** like, **H** hand over / carry / load (`handover_key`), **N** blood and pull free, hold **X** quick
chat, **Y** chat, hold **O** player list, **K** route record, **J** ride along (`passenger_key`), **NumPad 1–5**
gestures, **P** server page, **F1** co-op keys, **F2** bug mark, **F3** test-mode switches, **U** test-mode material
crates, **F9** story catch-up (`story_key`). **F7** opens/closes the debug menu.

### Config feature keys (startup-only)

Features constructed at mod startup cannot be toggled live (listed in the menu as `(not yet)`):

- **Group play:** `group_cargo`, `group_enemies`, `group_enemy_positions`, `group_voidouts`, `group_replays`,
  `group_bosses`, `group_boss_replays`, `group_pings`, `group_signals`, `group_shout`, `group_handover`, `group_load`,
  `group_pull_free`, `group_rescue`, `group_carry`, `group_footpaths`, `group_ziplines`, `group_scan`, `group_together`,
  `group_roster`, `group_board`, `group_orders`, `group_roads`, `group_wear`, `group_materials`, `group_signs`,
  `group_markers`, `host_fights`, `join_fights`, `fight_handoff`, `others`, `others_gear`, `others_carry`,
  `others_vehicles`, `others_carts`, `others_death_pose`, `parked_vehicles`, `rider_pose`, `vehicle_push`, `spectate`,
  `travel`, `gestures`, `player_colours`, `player_map`, `player_hud`, `player_stats`, `chat`, `quick_chat`,
  `server_info`, `help_page`, `notices`, `strand_notices`, `lost_cargo_notices`, `build_received`, `build_social`,
  `offer_strand`, `server_world`, `free_build`, `route`, `route_together`, `test_mode`, `debug_menu`.
- **Two-player link (legacy):** `partner`, `partner_gear`, `partner_marker`, `partner_vehicle`, `partner_likes`,
  `partner_tag`, `partner_shout`, `partner_scan`, `partner_vitals`, `partner_cart`, `partner_poses`, `carry_visual`,
  `share_*`, `story_resync`, `share_environment`, `enemy_position_*`.

### Mapping from smoke actions to menu categories

| Smoke action | Menu category |
|---|---|
| Stand-in partner (`double peer`, `lead`, `off`) | Players and stand-ins |
| Teleports (`ride goto`, `ride place`) | Movement and teleport (to X Y Z starting at porter, by metres, exact place) |
| Partner vehicle drawn, lead vehicle (`ride on`, `lead K`, `park`) | Vehicles |
| Catcher summon and hits (`cargo catcher 0`, `catcher 100+N`) | Bosses |
| Boss Battle replays (`privateroom 1`, `replaylog 1`, `replay 0`, `replaycode CODE`, `bosslife 1`) | Bosses |
| MULE states and positions (`mule K`, `muleat N`, `mulemove`, `mulegoal`, `mulegoto`) | Enemies |
| Gazer kills, voidouts (`gazer`, `voidout`) | Enemies |
| Timed rain (`rain S`) | World, time and weather |
| Checkpoints (`story save 1`, `story key 1`) | World (**F9** in Diagnostics when `story_resync` is on) |
| Orders, units, loads, rewards (`order`, `unit`, `loadinfo`, `rewards`, `reward_add`) | Cargo |
| Structures (`construct`, `request`, `upgrade`, `supply`, `paver`) | Structures |
| Floating carriers (`cart`, `cartlink`) | Vehicles |
| Hand-over/carry/load (**H**), pings (**B**), likes (**L**), rescue/pull-free (**N**), quick chat (**X**), roster (**O**), gestures | Group features (key presses) |
| Chat (`chat open`) | Group features |
| Map test ring, HUD names and icons (`map ring`, `hudnames`, `hudicons`) | Group features, Diagnostics |
| UI state (`ui state`) | Diagnostics |
| Lockers, delivery board, rankings, wear, signs, death pose, Photo Mode | Driven through the game's own menus and feature paths; no menu entry |

## Not yet implemented

Entries listed in the menu as `(not yet)`, refused on selection, and what each requires:

| Entry | Prerequisite |
|---|---|
| Spawn a MULE | Locate and verify the game's actor spawn call for a MULE (spawn request or camp member creation). |
| Spawn BTs here | Locate the BT area spawn call (BTs spawn from BT areas rather than a known create call). |
| Spawn a terrorist | Same actor spawn discovery as MULEs, for terrorist actors. |
| Alarm the nearest camp | Identify the nearest camp (existing `mule` test alarms every calm camp at once). |
| Start a chosen BT boss here | Open-world boss spawner research (`group_boss_replays` uses private-room replays meanwhile). |
| Start a human boss fight (Higgs, Cliff) | Verified human-boss actor units and readers. |
| Spawn a truck, a reverse trike | Garage/vehicle spawner call (`lead K` drives a mod-owned vehicle, not a real one). |
| Charge my vehicle's battery | Riding vehicle's runtime charge field (resource `+0x130` is capacity setting only). |
| Make cargo of a chosen kind | Table of game item hashes by name (only resins is wired for the material crate entry). |
| Give a weapon or equipment | Equipment-grant call. |
| Teleport to another player, to the map marker | Player picker over relay positions; map marker position read. |
| Watch a chosen player | Player picker (watching currently works from the player list: hold **O**, then **[** or **]**). |
| Spawn a stand-in player that walks on its own | Autonomous bot body (current stand-ins mirror the porter or a partner). |
| Set time of day; stop day/night cycle | Command wrapper around `Game_SetTimeOfDay` (`environment.h`); cycle switch is known but uncalled. |
| Set the weather | Only timed rain (`rain`) is currently known. |
| Place any structure kind from a list | Names mapped to the game's structure type numbers (`construct` takes raw numbers). |
| Switch a group feature on or off | Runtime start/stop lifecycle for features currently constructed at mod startup. |
| Send a chat line; kick, mute, set a rule | Text input field in menu; moderation belongs on the server. |

Unit tests, mutants and live test results are recorded in
[Verification: tools and releases](../verification/tools.md#debug-menu).
