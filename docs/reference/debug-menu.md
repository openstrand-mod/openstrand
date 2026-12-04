# Debug menu (F7)

Engineering reference for OpenStrand's in-game testing menu (`mod/debugmenu.h`, `mod/commands.h`), its unified command
path and its full inventory of command files, mod keys and config flags. For contributors and testers using test mode.
The menu is off by default and is not intended for ordinary play.

- [Enabling and controls](#enabling-and-controls)
- [One command path](#one-command-path)
- [Teleports and height](#teleports-and-height)
- [Inventory](#inventory)
- [Debug actions (`puppet.debug`)](#debug-actions-puppetdebug)
- [Vehicle body probe](#vehicle-body-probe)
- [Open-world spawners](#open-world-spawners)
- [Write watch (watch)](#write-watch-watch)
- [Native UI probe (uiprobe)](#native-ui-probe-uiprobe)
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
- The debug actions (`puppet.debug`, [below](#debug-actions-puppetdebug)) are gated at execution by `debug_menu` or
  test mode as well as the validated game-thread callback, so a direct file cannot bypass the gate. Their gauge actions
  work without `puppet_probe`; cargo still needs its creator (`puppet_probe`).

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
  `DEBUGMENU -> puppet.cargo rain 60`, `DEBUGMENU refused enemies.alarm: not yet (...)`).

## Teleports and height

`goto X Y Z` (Teleport to X Y Z, Teleport by metres) is the game's player teleport with its ground placement, which
probes only 2 m above and below the asked spot. In a live run, 10 m north along a distribution centre's floor put the
porter on its roof, 19.3 m up: something after the placement lifted him. So for 3 s after a `goto` the mod watches
him: found more than 2.5 m above the asked height and within 3 m of the asked spot, he is put exactly at the asked spot
once with the teleport without placement, and the log says `RIDE goto: lifted N m above the asked height; put at the
asked height`. The mod has no longer ground probe, so the asked height is the reference: Teleport by metres asks for the
porter's own height plus "up". Asked inside a hill, the game pushes him up again and he stays on the hill. `place X Y Z
H` is always exact (no placement).

## Inventory

### Command files (`puppet_probe`)

Each command line has the form `VERB ARGS STAMP` (packed integers where a verb accepts one number).

- `puppet.debug`
  - Verbs: `porter.heal`, `porter.health BLOOD`, `porter.stamina`, `porter.battery`, `porter.material 0..5`,
    `cargo.bytype KEY`, `vehicles.truck X Y Z`, `vehicles.bike X Y Z`, `bosses.replay CODE`, `bosses.replay_here CODE`
    (CODE 31..42, or 287..298 as code+256) ([Debug actions](#debug-actions-puppetdebug))
  - In menu: Porter, Cargo, Vehicles, Bosses; all share the same parser and execution gate.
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
    `supply 0/2000000+ID*10+M/3000000+ID`, `voidout 0/N/1000+N`, `paver 0/ID*10+K/1000000+ID/2000000+ID*10+K`, `gazer 1/2`, `catcher
    0/1/4/100+N`, `storybosshit 100+N`, `catcherend R`, `cart N`, `cartmove N`, `cartlink 0/1/2`, `cartdel ID`, `rain
    S`, `unitlose`, `unit`, `order N/+1e9/+2e9`, `mule
    0..3`, `muleat N`, `mulemove CM`, `mulegoal N`, `mulegoto CM`, `unbuild MASK`, `request CODE`, `construct TYPE`,
    `replay N`, `replaylog 0/1`, `privateroom 1/2` (0, the direct exit, is refused: it crashed the game twice),
    `replaycode CODE(+256)`, `bosslife 0/1`, `reptrace 0/1`, `perfrate`, `perfshadow`, `perfhide`, `perffar`,
    `perfminlod`, `perfpbd`, `tocart`; the open-world spawners ([below](#open-world-spawners)): `catcherat X Y Z [T]`,
    `catcherat_move X Y Z [T]`, `catcherat_end 0/1/4/7/101/104/107`, `mulereinforce N [X Y Z [K]]`, `mulerelease 0/1 [K]`,
    `catcherkeep [T]`, `catcherkept`, `catcherfar X Y Z [T [S]]`, `catcherfar_drop 0/1`, `scenefact M 0/1/2`,
    `missioncheck ID [F]`, `missionstart ID`, `catcherkeep_near`, `arenakeep`, `arenadrop`, `arenarestore`,
    `roomexit [X Y Z]`, `roomexit_state`, `roomload N`, `humaninv`, `warriorat N X Y Z [0xRESOURCE]`,
    `warriorrelease`, `warriorbody`, `warriorkeep [0xRESOURCE]`, `warriorkept`, `warriorrestore`, `warriordrop`,
    `higgsinv`, `higgskeep`, `higgskept`, `higgsrestore`, `higgsat X Y Z [phase]`, `higgsrelease`, `higgsdrop`,
    `humanscene KIND|0xADDR [weapons]`, `humanload higgs|soldier|cliff [pool N] [LOCATION UUID32]...`, `humanloaded`, `humanunload`,
    `cliffat X Y Z`, `cliffrelease`, `humanat KIND N X Y Z [yaw] [mortar|gas]` (a gun, launcher, tank or airplane kind), `humanrelease [KIND]` (kinds: higgs, soldier, cliff, gun_ww1,
    gun_demens, gun_rubber, launcher, launcher_b, launcher_vn, tank, plane_ww1, plane_ww2, plane_vn, soldier_ww2, cliff_ww2, soldier_vn, cliff_vn),
    `bossplace titan|whale|octopus|quad N X Y Z [hold|roam|toward] [spread M]`, `bosses`, `bossrelease KEY|all`;
    `spawn KIND N X Y Z [hold|roam|toward] [spread M] [yaw D] [tag K]`, `spawned`, `despawn KEY|all|tag K`;
    `godmode on/off/state` ([below](#porter-invulnerability-godmode)),
    `btinv`, `btarea`, `btarea_state`, `btarea_drop`, `btat`, `btrelease` ([below](#ordinary-bts-btareas)),
    `muleat mule|demens N X Y Z [weapon=0xNN]`, `mulecensus`, `muleat_release`, `muleat_drop`, `catcherloc [KIND|kinds]`
  - In menu: Cargo, Vehicles, Enemies, Bosses, Structures, World, Diagnostics; excludes `give`, `delete`, `part`,
    `storybosshit`, `stream`, `gear`, `cartdel`, `tocart`, `perfshadow`, `perfminlod`,
    `perfpbd`, `voidout 1000+N` (research or two-step tests).

  - `paver`: `paver 0` lists the 52 pavers (level, place, own, net, the next level's requirement, the online materials
    not counted yet) and each paver's entry in the game's online ledger: `ledger none` for a paver the ledger has no
    share for (it takes nothing from the server), else `share F`, `after P (level L)` for the paver that must be built
    first, `room` per material (what the game would still take from other players: `round(need * F)` less all the
    paver holds, `-` for no cap) and `answered K:N taken T` per material the server has answered. `paver ID*10+K`
    delivers 100 of material K as this player, `paver 1000000+ID` all that is missing; adding 2000000 also queues the
    delivery for `devoteHighwayResources` as the terminal does. Research:
    [game_offsets.md](../../mod/game_offsets.md#why-an-answer-of-the-server-changed-nothing-2026-11-17-static-follow-up).
- `puppet.story`
  - Verbs: `save 1`, `state 0`, `watch S`, `load TYPE*100+SLOT`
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
- `puppet.handin`
  - Verbs: `trace on`, `trace off`, `block N`, `state`
  - In menu: Diagnostics. Test-only native hand-in gate; wins over `story_early_finish` while a block is set.
- `puppet.vehicle`
  - Verbs: `read`, `watch`, `off`
  - In menu: Vehicles.
- `puppet.environment`
  - Verbs: `read`
  - In menu: World.
- `puppet.zipline`
  - Verbs: `links`
  - In menu: Structures.
- `puppet.job`
  - Verbs: `load NAME [coop|race|hostile]`, `story ENTRY [coop|race]`, `go`, `abandon`, `unload`, `shove`, `battery`,
    `fetch ID`, `list`,
    `board [ID DIGEST]`, `like [ID]`, `publish NAME`, `page open|close|key NAME` (the job board,
    [as built](features/jobs.md#the-job-board-as-built)), `edit VERB ARGS` (Strandbox,
    [the edit lines](features/jobs.md#strandbox-as-built))
  - In menu: Job board, with `jobs`: `page open`, `list`, `go`, `abandon`; the board's own rows post `fetch`, `story`,
    `go`, `board` and `like`. Strandbox (job editor), with `strandbox`: `edit new`, `edit open last`, `edit open
    paste`; Strandbox's own rows post the other `edit` lines.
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
crates. **F7** opens/closes the debug menu.

### Config feature keys (startup-only)

Features constructed at mod startup cannot be toggled live (listed in the menu as `(not yet)`):

- **Group play:** `case_ledger`, `group_enemies`, `group_enemy_positions`, `group_enemy_authority`, `group_gazer_authority`, `group_voidouts`, `group_replays`,
  `group_bosses`, `group_boss_replays`, `group_pings`, `group_signals`, `group_shout`, `group_handover`, `group_load`,
  `group_pull_free`, `group_rescue`, `group_carry`, `group_footpaths`, `group_ziplines`, `group_scan`, `group_together`,
  `group_roster`, `group_board`, `group_orders`, `group_roads`, `group_wear`, `group_materials`, `group_signs`,
  `group_markers`, `host_fights`, `join_fights`, `fight_handoff`, `others`, `others_gear`, `others_carry`,
  `others_vehicles`, `others_carts`, `others_death_pose`, `parked_vehicles`, `rider_pose`, `vehicle_push`, `spectate`,
  `travel`, `gestures`, `player_colours`, `player_map`, `player_hud`, `player_stats`, `chat`, `quick_chat`,
  `server_info`, `help_page`, `notices`, `strand_notices`, `lost_cargo_notices`, `build_received`, `build_social`,
  `offer_strand`, `server_world`, `free_build`, `route`, `route_together`, `test_mode`, `debug_menu`.
- **Jobs:** `jobs`, `strandbox`.
- **Two-player link (legacy):** `partner`, `partner_gear`, `partner_marker`, `partner_vehicle`, `partner_likes`,
  `partner_tag`, `partner_shout`, `partner_scan`, `partner_vitals`, `partner_cart`, `partner_poses`, `carry_visual`,
  `share_*`, `share_environment`.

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
| Open-world spawners (`catcherat`, `catcherat_move`, `catcherat_end`, `mulereinforce`, `mulerelease`) | Bosses, Enemies |
| Timed rain (`rain S`) | World, time and weather |
| Checkpoints (`story save 1`) | World |
| Orders and units (`order`, `unit`) | Cargo |
| Structures (`construct`, `request`, `upgrade`, `supply`, `paver`) | Structures |
| Floating carriers (`cart`, `cartlink`) | Vehicles |
| Hand-over/carry/load (**H**), pings (**B**), likes (**L**), rescue/pull-free (**N**), quick chat (**X**), roster (**O**), gestures | Group features (key presses) |
| Chat (`chat open`) | Group features |
| Map test ring, HUD names and icons (`map ring`, `hudnames`, `hudicons`) | Group features, Diagnostics |
| UI state (`ui state`) | Diagnostics |
| Lockers, delivery board, rankings, wear, signs, death pose, Photo Mode | Driven through the game's own menus and feature paths; no menu entry |

## Debug actions (`puppet.debug`)

These actions take the run stamp last. They recheck a healthy, readable porter and gameplay state at execution; a
queued action is not a spawn claim. All native calls stay under the pinned-image and enforced-network game-thread
callback. Exceptions become explicit refusals.

| Action | Arguments | Behaviour |
|---|---|---|
| `porter.heal`, `porter.stamina`, `porter.battery` | none | [Gauges](#gauges) |
| `porter.health` | positive blood value | [Gauges](#gauges) |
| `porter.material` | index 0..5 | [Material crates and cargo by type](#material-crates-and-cargo-by-type) |
| `cargo.bytype`, `cargo.material` | catalogue key, material picker | [Material crates and cargo by type](#material-crates-and-cargo-by-type) |
| `vehicles.truck`, `vehicles.bike` | X Y Z | [Vehicles](#vehicles) |
| `bosses.replay_here`, `bosses.replay` | code 31..42 | [Boss Battle replays](#boss-battle-replays) |

### Gauges

`porter.heal`, `porter.stamina` and `porter.battery` set full blood, stamina or porter battery once, through the
real-gauge wrappers recorded live earlier; the readback is checked. The continuous **F3** switches are independent.
`porter.health` is a checked, non-lethal rescue setter, at most the current maximum. The setter is checked beside the
game when the actions are on; a value asked before that check is done is set when it is (at most 15 s). A differing
readback is reported rather than claimed.

### Material crates and cargo by type

`porter.material` makes real crates: crystals, metals, ceramics, chemicals, special alloys, resins (keys `0x3325515b`,
`0x485b9f46`, `0x09e6bb84`, `0x2b555a36`, `0x0f0cdc02`, `0x0ae5c9ac`). Unknown: each crate's pickup credit.
`cargo.bytype` makes real cargo 2 m behind the porter, 0.5 m up. The key may be decimal or `0x` hexadecimal in the
direct command; it is the catalogue lookup key, not a row or case-type enum, and needs a loaded definition with a
matching NameCode. Five seconds between requests, at most 20 tracked ground crates. The log names a matching new
(index, slot) record or a 10 s timeout. The Resins (40) key `0x0782598d` is also a useful catalogue-key probe.

### Vehicles

`vehicles.truck` and `vehicles.bike` take X Y Z in game axes (z up); in the menu: metres ahead of the porter's facing,
to his right, up (default 8 0 1; facing unreadable: ahead is north). They require `puppet_probe` (off by default),
in addition to the debug execution gate. They make an actor-backed online-vehicle request through `parked::nativeApi`:
four requests per porter and world, no automatic retries; the vehicle faces the way the porter faces.

After the request makes a new actor with the exact requested id within 3 m, a bounded body probe validates the native
call chain, unit ownership, source, pending spawn record, scene and loaded body resource. It calls the actor's body
creator once, checks the typed entity and its back-links, then asks the native LOD transition to finish only if the
body exists. Missing preconditions refuse without retry; loss of the execution gate cancels promotion.

`VEHICLEBODY` logs before and after, then samples LOD, entity/reference, source bits and id every second through
20 s, including after early success. The arrival log gives the distance, source bits, id and whether the id route
names the vehicle. A 20 s timeout reports any new actor at the asked spot without an entity. The request can be saved.
Debug ids stay outside the server's parked planner;
there is no actor-only removal action. Unknown: mounting, driving, charge defaults and save and reload behaviour.
Verification: [debug menu](../verification/tools.md#debug-menu).

### Vehicle body probe

The same sequence follows new parked-vehicle requests when `parked_vehicles` and `puppet_probe` (both off by default)
are enabled. It submits no additional spawn request and writes no save or strand records directly. The game's own
activation may affect persistence; use a disposable baseline. A loaded unit alone is insufficient: unresolved
DefaultSpecificData or an unexpected EntityResource refuses. The probe makes no speculative resource-loader call.
Design and tests: [Vehicle body promotion](features/vehicles.md#vehicle-body-promotion); native contracts:
[game research](../../mod/game_offsets.md#vehicle-body-promotion).

For a live check, enable `debug_menu`, `puppet_probe` and the validated game-thread callback with network enforcement,
enter healthy gameplay on foot, and send one stamped `puppet.debug` command:

```text
vehicles.truck X Y Z STAMP
```

Use a clear point about 8 m ahead, with game z up. Keep the porter on foot and outside menus and events for 20 s.
Expect `VEHICLEBODY ydebug-...` lines containing `resources ready`, `calling UNVERIFIED actor body creator
RVA 0x2f68b70 once`, `creator returned`, `calling UNVERIFIED native LOD promotion RVA 0x22f6e90 once`, and
`returned: LOD 2 ... typed body/back-links yes`. The literal `UNVERIFIED` remains in these diagnostic messages.
Samples at t=0..20 s include actor, LOD, entity, raw reference, source bits and id; `unknown` means the actor or its
fields were unreadable. A creator returning no typed, linked body must log `LOD promotion refused; no retry` and
never call the LOD wrapper. The final line is `observation complete (20 s); no further promotion`. Delayed frames
do not cause samples to catch up in a burst.

Before resource validation, expect `preconditions: locator actor+0x18=0x0, state actor+0x140=0x<record>,
parking actor+0x148=0x0, attachments count actor+0x160=0x0, attachment id actor+0x158=0x1fffff,
release pending (mask 0x8) actor+0x19e=0x<raw byte>`. Release bit 3 must be clear; unrelated bits may be set.
The game's spawn allocates the non-null state record before its body. A matching initialized record logs
`state actor+0x140 accepted: matching unbound pending body record (state+0x8c=0x4)` before `resources ready`.
An unsafe record, locator, parking controller, attachment or release bit produces
`refused: vehicle body unsafe preconditions: ...`, listing every active condition with raw values and offsets.
It must not reach the creator. Readable but unexpected records include their fields and offsets.

Read actor `+0x24/+0x68/+0x198`, the entity class and `entity+0x8a8/+0x898` independently from the process. Check
rendering, physics, interaction prompts, mounting, driving and dismounting separately. Repeat with
`vehicles.bike X Y Z STAMP` from a fresh baseline. Neither an actor nor LOD 2 alone establishes a drivable vehicle.

### Boss Battle replays

`bosses.replay_here` takes code 31..42 (31 octopus, 32 quad, 33 titan, 34 Higgs, 35 whale, 36 Cliff WW1, 36..38 Cliff's
three fights; 287..298 accepted as code+256). It uses the live-proven route only: inside the private room, once the
room has been controllable (PrivateRoom + StayPrivateRoom seen since entering), with the figures view of **4 Examine
Figures** open (it reads PrivateRoom + Cutscene), the code+256 goes through the porter flag call and the room's
blackboard, as `puppet.cargo replaycode` does. Asked in the controllable room before the figures view, the code waits
up to 60 s for it and is dropped on leaving the room, a changed porter, gate loss or the time limit. The room's entry
cutscene (also PrivateRoom + Cutscene, before the room was controllable), loading, pause, a menu or a running fight
refuse. The **F7** menu opens only in the world, so in the figures view a script uses `puppet.menu run
bosses.replay_here N` or the file; from the menu, ask in the controllable room, then press **4**.

`bosses.replay` is `bosses.replay_here` in the private room. Outside it is refused as research only: entering the room
from anywhere is not verified, and no room entry is made. `bosses.start` is listed as not yet for the same reason. The
earlier mission-number probe moved from menu id `bosses.replay` to `bosses.mission`; its `puppet.cargo replay` command
is unchanged. None of these changes unlock facts.

## Open-world spawners

Lab commands of `puppet.cargo` (`mod/spawners.h`; the offsets in `mod/game_offsets.md`, "Open-world spawners"). They
run only with `puppet_probe` on the game thread, in the world, not in a game event and not riding a vehicle (`SPAWN
refused: ...` otherwise); `missioncheck`, `catcherkept`, `arenadrop`, `arenarestore` and `catcherfar_drop` also run in
the private room. The direct MULE commands below log `MULEAT` and `MULECENSUS`; the other commands log `SPAWN`. Treat each as an experiment in a disposable copy.

| Command | What it does | Menu |
|---|---|---|
| `catcherat X Y Z [T]` | A BT catcher fight at the point ([details](#catcherat)) | Bosses: at X Y Z; N m east of me |
| `catcherat_move X Y Z [T]` | The same outside the territories, with the nearest loaded territory moved for the call | Bosses: N m east of me, outside the BT area |
| `catcherat_end 1/4/0/101/104` | Ends a catcher fight, with the cleared spheres logged; 101/104 take new ones out | Bosses: send it back, force it off, log |
| `catcherat_end 7/107` | Lab: ends the fight made here by releasing its catcher actor (a boss that does not answer command 1); a titan's entity is then taken out of the world (`SPAWN titan entity ...`), as after `catcherfar_drop 0`, and in a Game Over every lab titan fight is ended so before the load | none (lab files) |
| `roomload N` | Lab: asks the game to load save N from the settled private room; see [save-load research](../../mod/game_offsets.md#a-held-arena-across-a-save-load-2026-11-23-static--fake-unverified-live) | none (command files) |
| `roomexit [X Y Z]`, `roomexit_state` | Lab: leaves the private room by the game's exit event and puts the porter at the point (or the room's facility); reads the room/field state | none (lab files) |
| `catcherkeep [T]` | Keeps the nearest loaded territory of type T and its catcher unit alive | none (lab files) |
| `catcherkept` | Reads the kept territories (read only) | none |
| `catcherfar X Y Z [T [S]] [path=keep\|move\|toward\|hold]` | A catcher fight anywhere with a kept territory ([details](#catcherfar)) | none |
| `catcherfar_drop 0/1` | After the fight: the borrowed territory put back and unlisted | none |
| `catcherkeep_near` | For the jobs runner: keeps the nearest loaded octopus or quad territory | none |
| `arenakeep [1]`, `arenadrop`, `arenarestore` | Lab: references on a kept territory's arena; the arena listed again | none |
| `scenefact M 0/1/2` | Reads or sets a mission scene resource's activation fact | none |
| `missioncheck ID [F]` | The game's mission start check for ID, each condition apart (read only) | none |
| `missionstart ID` | Starts a Boss Battle replay mission where the porter is | none |
| `muleat KIND N X Y Z [weapon=0xNN]` (KIND: mule, demens) | Streams the unit and body directly, then creates a private pool of N at the point; no loaded camp or patrol path required. `muleat N` with one number stays the read-only log of the nearest MULEs. [binary findings](../../mod/game_offsets.md#mules-and-demens-without-a-camp) | Command file only |
| `mulecensus` | Prints loaded MULE-family pools, live counts, body streams and owned count (`MULECENSUS`) | Command file only |
| `muleat_release` / `muleat_drop` | Release only this spawner's actors; then drop its empty pools and streams (`MULEAT`). Both require `puppet_probe` | Command file only |
| `mulereinforce N [X Y Z]` | N (1..8) new MULEs from the game's reinforcement request | Enemies: N new MULEs; N new MULEs M m east of me |
| `mulerelease 0/1 [K]` | Removes the MULEs made here (under trap key K; none: the menu's own) | Enemies: remove; let the game expire them |
| `higgsinv`, `higgskept` | Read-only Higgs inventory and retained-state diagnostics | Enemies: log Higgs / retained references |
| `higgskeep`, `higgsrestore` | Hold in replay 34, restore in settled terrain; [contract and probe sequence](../../mod/game_offsets.md#higgs-lab-creation-in-the-open-world) | Enemies: keep / restore Higgs |
| `higgsat X Y Z [phase]` | Lab creation with an eight-point local ring; phase 0/1 only | Enemies: Higgs at X Y Z |
| `higgsrelease`, `higgsdrop` | Release the actor made here, then remove the restored unit and return holds | Enemies: release / return Higgs references |
| `humaninv` | Logs the loaded Higgs, Cliff and warrior unit resources, their actors and the mission gates (read only; [notes](../../mod/game_offsets.md#human-inventory-and-warrior-reinforcement-commands)) | Enemies: log loaded human bosses, warriors and mission gates |
| `spawn KIND N X Y Z [hold\|roam\|toward] [spread M] [yaw D] [tag K] [NAME=VALUE...]`, `spawned`, `despawn KEY\|all\|tag K` | The [spawn registry](features/spawn-registry.md): any boss or enemy kind placed at will, its unit streamed on demand, one group per key, given back by key, by a job trap's tag or all; refused kinds say why; `hands` only inside a registered BT area, once a gazer there hunts | Enemies: spawn any kind 20 m ahead (kind by number, count, behaviour); the registry's groups; give every group back |
| `targetinfo [N]` | Read-only: the porter (body 0) and the N (default 4, at most 12) nearest other-player bodies (the partner's body, the others' bodies, the lab crowd), each with its class, `+0x170` object, faction and hostility bytes, controller and components; then the AI of the four nearest live registry groups of walking kinds (alert and wanted levels, current target, threat records), bodies named by index (`TARGETINFO`) | none |
| `aitarget GROUP\|last BODY` | Experimental, lab only: the game's AlertForEntity with perfect threat info for every member of registry group GROUP (`last`: the newest live group) on body BODY of the last `targetinfo` (0 = the porter, the control); each member guarded and logged, its AI logged again 1 s and 5 s after (`AITARGET`) | none |
| `handswatch on\|off` | Logs, on change and twice a second (at most 400 lines), the hunter manager (`*(image+0x7becbd0)`, its first 0x170 bytes), the crowd it attaches (`+0x140`, its entity's first 0x200 bytes), the BT state (timefall, active BT areas, live gazers), the porter's catch and the nearest live gazer (its first 0x200 bytes), whatever was spawned: the game's own hands sequence for comparison | none |
| `huntnear` | The nearest live gazer already hunting (state `+0x24` 2, a registered BT area's own, within 300 m) put 2 m from the porter, so the game's own catch and hands can follow (lab) | none |
| `spawnmode on\|off` | The spawn mode without the Strandbox (as opening it does): every kind's files loaded with their pools sized up front, the memory logged; off gives every idle load back | none |
| `groundz X Y [Z]`, `groundz X1 Y1 [Z1];X2 Y2 [Z2];...` | The ground under each point from the game's own physics query (a vertical ray, the MULE ground projection's): logs `GROUNDZ x y z source`; with Z the highest surface at most 60 m above it, without Z the highest surface there; `none` when nothing was hit (ground not streamed in) | none |
| `spawnpreload KIND[,KIND...]` | Loads those kinds' arenas or humanload files ahead of their groups, kept ten minutes | none |
| `scenefog off\|on` | Off: each placed boss fight's parameter resource gets IsDisableWeatherControl (`+0xb7`, only when it reads 0, read back) while it fights, so the fight renews no rain of its own; put back once no placed fight uses it, at `on`; forgotten at a world change | none |
| `spawn KIND ... force` | The lab's own placement of a kind refused in this build (for probes; never from a job). A ghost's fight (this or `bossplace ghost`) logs `GHOSTTRACE` lines: every frame from its entity's first sight for 2 s and 1 s after its record goes, what changed, then which end path the traces point to | none |
| `ghostkeep` | A territory of the mod's own (mod memory) copied from a kept octopus or quad template, naming the resident ghost catcher's resource: `catcherfar X Y Z 4 1 [K]` then fights the ghost; freed by `catcherfar_drop 1` or at a world change, never touched after one ([notes](../../mod/game_offsets.md#titans-and-whales-at-will-bossapi)) | none |
| `bossplace titan\|whale\|octopus\|quad\|ghost N X Y Z [hold\|roam\|toward] [spread M]`, `bosses`, `bossrelease KEY\|all` | Titans, whales, octopuses and quads placed at will, any number up to 64: the arena load on demand, keyed far fights, whales one at a time (hold: anchored by the whale's own OverridePosition); the octopus and the quad roam or hold (held within 10 m by default, `hold R`: their actor, mover and entity writes clamped) ([notes](../../mod/game_offsets.md#titans-and-whales-at-will-bossapi)) | none |
| `humanscene higgs\|soldier`, `humanload`, `humanloaded`, `humanunload` | Higgs and the WW1 soldiers streamed by Location where the player is, no replay; the first is read only ([contract and live read](../../mod/game_offsets.md#human-bosses-streamed-by-location-humanload)) | Enemies: Higgs / soldiers files, stream, progress, give back |
| `warriorat N X Y Z [0xRESOURCE]` | N (1..64) of Cliff's battle warriors from the reinforcement request with the loaded warrior unit resource; refuses when none is loaded (research; [live limits](../verification/offsets.md#cliffs-soldiers)) | Enemies: battle warriors at X Y Z |
| `warriorrelease` | Removes the warriors `warriorat` made (its own ledger, apart from `mulerelease`) | Enemies: remove warriors made here |
| `warriorbody` | Logs LOD, body and body stream of each warrior made here; one the game left at LOD 0 with no body while the stream is loaded gets the unit update's own promotion (research; [live limits](../verification/offsets.md#cliffs-soldiers)) | Enemies: warriors made here: body check |
| `warriorkeep [0xRESOURCE]` | Lab, inside the Cliff replay: references on the battle warrior unit resource, its config objects and body data so they outlive the replay ([notes](../../mod/game_offsets.md#warriors-in-the-open-world)) | Enemies: keep the battle warrior resource |
| `warriorkept` | Logs the kept resource, every held object, its unit and body stream (read only) | Enemies: log the kept warrior resource |
| `warriorrestore` | Lab, settled open world: sets the kept resource's references that the replay's unload cleared to their held objects again, then makes its unit again, which asks for its body stream; `warriorat` is meant to work once `warriorkept` shows the body loaded, and that spawn is not verified live (research; [live limits](../verification/offsets.md#cliffs-soldiers)) | Enemies: make the kept warrior unit again |
| `warriordrop` | Takes away a unit `warriorrestore` made, clears the references it set and gives the references back; refused while warriors made here are live | Enemies: give the kept warrior resource back |

Catcher types T: 0 octopus, 1 quad, 2 whale, 3 titan, 4 ghost, 8 any (the default).

### catcherat

`catcherat` runs the guards (a fight runs, a cleared sphere), then the game's fight request at the point, then what
catcher command 0 does after it. It is refused outside every territory whose catcher unit is loaded. `catcherat_move`
moves the nearest territory with its catcher unit loaded (T 8: an octopus or quad one) to the point for the call and
puts it back right after it; the territory and both centres are logged. A territory is loaded only near a BT area, and
the game's own territory check (`0x2a15c00`) must pass at the point: catcher spawn points (BT-area world data) within
the territory's point range, no crater, the place streamed. So `catcherat_move` reaches points near a BT area's spawn
points; a point the check refuses is refused before the request, with the range logged per territory.

`catcherat_end` runs catcher command 1 (send it back, the area cleared) or 4 (force off, untested), with the fight
records (each active one's catcher id) and cleared spheres logged before and after (a new sphere's distance to the last
point and to the moved territory's own centre); 0 only reads. The command goes only to the fight the last `catcherat`
or `catcherfar` started: an active fight record must carry its catcher (record `+0x20`, inferred to be the catcher's
actor id; not yet read live), else it is refused and the game's own fights are left alone. A `catcherat` whose request
made no fight is refused, so a job's trap has nothing to end. 7 (and 107) sends no command: it releases that fight's
catcher actor, which ends its record by the game's own cleanup, for a boss that does not leave on command 1; it is
verified (the id gone, the record inactive) and leaves no cleared sphere ([game_offsets.md](../../mod/game_offsets.md),
"Ending a boss fight that does not answer the catcher command"). 101 and 104 do the same as 1 and 4, then for 60 s take every cleared
sphere that was not there before out of the catcher manager's list again while the porter stays in the world, so a trap
leaves none to be saved; nothing is written during a game event or a cutscene, and a load, a Game Over or another
world (porter or catcher manager) ends it, so a save's own spheres are never taken. A cleared sphere is {x, y,
radius, seconds left}: the territory's centre, its encounter radius and a 300 s countdown.

A trap's cleanup lines (`catcherat_end`, `mulerelease`) run while riding and in a game event too; during a load, a
Game Over or a cutscene they wait and run once the world is back (at most 120 s). `catcherend R` (an end
message with reason hash R to every catcher) is an older, different research command.

### catcherfar

`catcherkeep` keeps the nearest loaded territory of type T to the porter and its catcher unit resource alive with one
engine reference each, so they outlive their file: at a BT area for an octopus or quad, in a Boss Battle replay arena
for the titan (3) or whale (2). At most 4 are kept; the references before and after are logged. `catcherkept` reads
each kept territory: still the object kept (vtables, UUIDs, references), how often the catcher manager lists it,
whether its catcher unit is loaded. `catcherkeep_near` keeps the nearest loaded octopus or quad territory (its unit
loaded) unless an intact octopus or quad one is kept already; the runner can call it whenever the porter passes a BT
area so a far boss trap (`catcherfar X Y Z T 1`) can be armed later.

`catcherfar` runs the guards, then, when the territory's file is gone, lists it again as its file's load would (the
catcher manager's own handler, which also makes its catcher unit), moves it to the point, adds a catcher spawn point at
the point for the territory check and the request only, then makes the request. The territory stays at the point and
listed for the fight. It is refused when a kept object is no longer the one kept (freed with its file). A territory
whose BT area is gone has no scene record (`T+0x1e0` null), which the game's pick reads (a live run crashed at
`0x29fb885`): it is refused and unlisted at once unless S is 1, which sets a mod-owned stand-in record (the point, the
territory's radius) while it is listed. With S 1 a quad fight ran 1 km from its BT area and was put back cleanly. A
whale or titan territory away from its arena is refused even then: in a live run the fight began, then the game crashed
in the titan's damage component and the whale's strand-object controller, whose data went with the arena's file. A
whale or titan also needs its body data loaded (`arenarestore` re-streams it) unless S is 2; S 2 tries anyway (lab).
A whale or titan is refused, also with S 2, when its territory names no parameter resource (`T+0x88`, `R+0x60`; a
whale also needs the strand-object parameter) and `arenakeep` holds none for a titan; a new boss actor whose parameter
resource (`actor+0xf0`) is still null after the request is released at once and the fight refused. `catcherat` and
`catcherat_move` apply the same two checks to a loaded whale or titan territory.
For a titan, `path=` says what happens to the titan path the titan walks along (see [How a titan picks where to
go](../../mod/game_offsets.md#how-a-titan-picks-where-to-go-2026-11-24-static)): `move` (the default) moves its nodes
with the territory, `keep` leaves them where the game has them, `toward` lays them on a straight line from 30 m behind
the point through the porter's place at the command to at least 60 m past him (the job driver's choice). The titan walks
along the path towards the porter's nearest path point and does not set off while that point is within 15 m of it,
so with `move` a porter standing east or west of the point is never approached. `hold` leaves the titan path where it
is and gives this fight's titan a path of its own, a ring of 2 m around its point, as soon as its entity exists (see
[Each titan's own path](../../mod/game_offsets.md#each-titans-own-path-pathhold-2026-11-24-static)): several titans
made with `hold` at their own points each stay by their point instead of walking the one titan path together.
`multiboss` prints each titan's controller (the place it follows, its flags, the start and end move distances, its
move helper and the path it names) and what it would do with that path now, and for each `hold` fight its route and
the titan's distance from its point; `bossstate` has the same fields under `ai.titan_controller`.
`catcherfar_drop`, after the fight (`catcherat_end 1` or `101`, then no active record; refused while one runs), puts
the borrowed territory back at its own centre and, when `catcherfar` listed it and the catcher manager still lists it,
unlists it the game's way (which takes its catcher unit away too); 1 also gives the kept references back, and is
refused while `arenarestore` has a territory listed (`arenadrop` first: the reference is what keeps a listed territory
alive).

`arenakeep` takes one reference on each kept territory's arena scene (`T+0x1e0`), the scene's object collection
(`+0x80`) and its unit's body data (`R+0x38`), logged with counts; a whale or titan arena is refused unless
`arenakeep 1` (in a live run, holding the titan's arena crashed the game at the Game Over and load transition); `catcherkept` reads them; `arenadrop` gives them
back. For a whale or titan `arenakeep 1` also holds the boss's parameter resource and the objects it names;
`arenarestore` sets the references to them that read null after the arena's unload, and `arenadrop` nulls those again. `arenarestore` lists each kept territory whose arena scene `arenakeep` holds and which nobody lists, with its
scene record set to the held scene (no stand-in), the game's way (its catcher unit made, which asks for the unit's body
data again); listed, unit and body link logged. `arenadrop` unlists it first, and leaves a territory that is no longer
the kept object alone (nothing written to it). In a live run the held scene, collection
and body object outlived the titan's replay; its body link did not, and `arenarestore` re-streamed it in the room.

### Missions and scene facts

`scenefact M` reads (2) or sets (0/1, with the game's SetBooleanFact in the current fact context, then read back) the
activation fact of the mission scene resource M (a `DSMissionSceneResource`, address in hex). It is refused unless M is
a mission scene resource and its fact a BooleanFact. Unknown: whether setting it loads the scene in the open world.
`missioncheck ID [F]` runs the game's own mission start check (`0x33b0bc0`, which the start `0x33b80a0` asks first) for
mission ID and logs each of its conditions apart (record, kind, the flags rule, version, running or queued).
`missionstart ID` starts one of the 17 Boss Battle replay ids where the porter is, as the private room's replay node
does: the record reset (`0x3348020`), then the start (`0x33b80a0(S, ID, 0, 0)`); it is refused unless the id is a
replay id, none runs (fact 12), the save has its record and the game's own start check says yes. The room node's own
reset and the note to the nearest facility are not done; the end is the replay's own (Game Over, its first option).

### MULE reinforcements

`mulereinforce` asks the game's reinforcement request on the nearest loaded patrol path, no camp, for at most what the
default MULE unit still takes; with X Y Z each MULE is moved there (a ring of 2.5 m) with the MULE actor's own
teleport. The ids are logged and kept under the line's trap key K (none: 0, the menu's own); a load forgets them all,
since the ids name other actors in the next world. `mulerelease 0 [K]` releases the MULEs of that key only, each, and
removes it from the reinforcement lists and
the id-to-route map as the game's own expiry does (one that belongs to a camp is left); 1 sets their lifetime to a tick
so the game's expiry removes them, which it counts only while the MULE's actor `+0x11c` is 3..5 or bit 6 of `+0x120` is
clear (a live run: held, still listed 15 s later with the porter knocked out beside it). A job's cleanup uses 0 with
its trap's key.

### Jobs

The job runner's actions ([jobs.md](features/jobs.md#in-the-mod)) route to these commands: a boss trap with boss
`catcher` -> `catcherat X Y Z TYPE`, cleanup `catcherat_end 101`; a MULE trap -> `mulereinforce N X Y Z K`, cleanup
`mulerelease 0 K` (K: the trap's key; `spawners::CatcherAt`, `CatcherAtEnd`, `MuleReinforce`, `MuleRelease`). The `spawn` action goes through the [spawn registry](features/spawn-registry.md), which uses the code of
`catcherfar` (a boss anywhere through a territory kept beforehand, cleaned up by `catcherat_end 101` and
`catcherfar_drop`), `humanat`, `higgsat`, `cliffat`, `warriorat`, `muleat` and `btareas`; the titan and whale arena
traps run the [boss trap driver](features/jobs.md#titan-and-whale-traps). 

### Unit census (unitcensus)

A read-only lab command of `puppet.cargo`
(`mod/unitcensus.h`; layouts in `mod/game_offsets.md`, "Unit census"): every actor unit the world holds, with the file
its resource came from, for the spawn atlas's limits and Locations. It writes nothing and calls no game code. Refused
without `puppet_probe` and command files, off the game thread or outside a settled world (loading, Game Over):
`UNITCENSUS refused: ...`. Works in the open world, a replay and the private room. Not in the menu.

`unitcensus [json] [noloc] [lines=N] [muletype=N] [catcher=N] [WORD] STAMP`: `json` one `UNITCENSUS json {...}` line
instead of text; `noloc` skips the search of the streaming manager's loaded collections; `lines=N` (1..2000, default
300) caps the unit lines; `muletype=N` (0..4) and `catcher=N` (0..8) keep MULE-family or catcher units of that type
byte; `WORD` keeps units whose class, family, resource class, body Location or file Location contains it (any case).

Text lines, each starting with `UNITCENSUS`:

```text
UNITCENSUS unit #I ADDR class NAME family FAMILY vtable VT type id ID first F pool P live L realized R
    [mule: reinforcements made (+0x250) N reinforced live N camps N] [catcher: entity slots (+0x250) N territories N]
    | resource ADDR CLASS uuid ORIGINALUUID object OBJECTUUID R+0x20 P R+0x24 E default D
    [mule: R+0x78 M muletype T NAME config A unit config A low-LOD A variation A] [catcher: catcher type T NAME parameter A]
    | body loaded|linked|no link|unreadable ["LOCATION" uuid U data A]
    | file "LOCATION" uuid U (object I of scene S uuid U, collection A)|(template: object I of collection A has its UUID)
      |(object I of collection A)|none found|not searched
UNITCENSUS truncated: N more unit(s) matched; lines=N or a filter
UNITCENSUS fight #I id ID type T NAME active|ended entity A territory A effect slot S life P%
UNITCENSUS territory #I ADDR uuid U type T NAME centre X,Y,Z radius R resource A scene record A | file ...
UNITCENSUS ghost catcher unit: unit A pool P live L realized R R+0x24 E resource A | absent
UNITCENSUS jellyfish unit: ... | absent
UNITCENSUS managers: catcher A records N active N running R first parameter A cleared spheres N territories N; gazer A
    timefall B BT areas N active N; mule A camps N reinforcements N; hunter A crowd N; jellyfish manager A
UNITCENSUS summary: units N matched N shown N live actors N realized N fights N territories N; scenes N, streaming map
    B buckets E entries, C collections O objects searched, H holder(s) [TRUNCATED]; took T ms
```

(One line each; wrapped here.) The file is searched three ways, in order: the registered scenes' instance and
non-streaming collections (the Location is the scene's own objects file), the loaded file collections by address, and
by UUID (a file object whose UUID is the live resource's OriginalUUID: its template). The family is the unit's class or the family base it derives from by the game's type-id
range (catcher, jellyfish, gazer, mule, mulecamp, higgs, cliff, amelie, airplane, fixedgun, shelllauncher, deliverybot,
deliverypoint, baggage, cart, truck, motorbike, speedcar, player; `unknown` otherwise).

### Porter invulnerability (godmode)

A lab command of `puppet.cargo`
(`mod/godmode.h`; the evidence in `mod/game_offsets.md`, "Porter invulnerability for the lab (godmode)"), for showcase
screenshots among lab bosses without dying. Refused without `puppet_probe` and command files, off the game thread or
outside a settled world (`GODMODE refused: ...`). Not in the menu.

| Command | What it does |
|---|---|
| `godmode on` | Sets the game's own per-porter flags NO_DAMAGE, NO_DAMAGE_HIT and NEVER_DEAD and the game's debug god mode (On); holds them every game tick |
| `godmode off` | Clears the flags it added and puts the god mode back; also stops `lab_godmode` for the run |
| `godmode` or `godmode state` | Logs the state: flags held, blood, god mode, how often the game cleared a flag, refills, drag releases |

While on, blood below its maximum is set back to it (backup); a catch by any catcher (a titan's grab, the whale, a BT
catcher) is ended through the porter's caught state's own exit, so the catcher no longer holds him, cannot annihilate
him and keeps fighting (except a placed ghost's: its fight is the catch, so it is kept, and the patched eat event keeps him alive); while on, the catcher's eat event is patched (lab only, the exact original bytes checked,
put back at off) to its "holds nobody" branch, so a catch still held in that frame cannot annihilate him either; a BT drag in its struggle phase is let go at its release threshold. It switches off at a
world change (a load, another porter), not at an Annihilation or Game Over screen; the config key `lab_godmode` switches it on in every settled world instead. The
status JSON carries `godmode` (`on`, `flags`, `blood`, `full`, `god`, `reasserts`, `refills`, `releases`,
`catches_ended`, `eat_patched`, `annihilations`, `deaths`, `last_off`); an Annihilation logs which path asked it.

Covered (static evidence; live: catches ended, the ghost's grab ended at once, [VERIFICATION.md](../VERIFICATION.md#godmode)): blood loss and hit reactions from any damage message (gunfire,
explosions, BT and boss hits, Higgs), falls, blood reaching zero, a catcher's catch and the Annihilation it asks.
Not covered: Game Over or Annihilation asked by a mission without a catch (whether the whale's tar is one is not
known), scripted deaths.

### Ordinary BTs (btareas)

Lab commands of `puppet.cargo` (`mod/btareas.h`; live-checked 2026-11-24 and 2026-11-25: `btat` gazer and jellyfish,
`btarea` at a real BT area, release; [VERIFICATION.md](../VERIFICATION.md#spawn-registry); evidence and open questions in
[game_offsets.md](../../mod/game_offsets.md#ordinary-bts-in-the-open-world)). Refused without `puppet_probe` and
command files, off the game thread or outside a settled world (`BTAREA refused: ...`). Jobs and the Strandbox use the
same work through `btareas::Holder` without the lab switch.

| Command | What it does |
|---|---|
| `btinv` | Read-only inventory of the gazer (`0x7bebec0`), inferred hunter (`0x7becbd0`) and jellyfish (`0x7becbc0`) managers, registered and active BT areas, the BT actor units (`vt[+0x28]`, a free actor's `vt[+0xb8]`, `R+0x24`), and streaming-map holders |
| `btarea X Y Z RADIUS [N]` | The game's timed, non-saved rain at `(X, Y, Z)` with `RADIUS` (10..500 m), renewed every 15 s; inside a registered BT area that area activates. `N` gazers on a ring, as `btat gazer`. Refused inside a catcher cleared sphere or while another `btarea` is active; `move` is refused (not verified) |
| `btarea_state` | Read-only state of the active `btarea`, owned actors, `G+0x238` and active BT areas |
| `btarea_drop` | Releases the actors `btarea` made and expires its rain |
| `btat gazer\|jellyfish\|hands X Y Z` | One BT with no locator through `0x2dcff20` (the setups were read in `ds.exe`: both test for a null locator); a gazer raises the gazer resource's entity cap `R+0x24` by one. `hands` is refused here (no crowd-spawn call is known); the registry's `spawn hands` brings the nearest hunting gazer inside a BT area instead |
| `btrelease` | Releases every owned BT through `0x22fbd10`, checks the lookup and the live byte, and puts `R+0x24` back |

A world change (load, Game Over, another porter or manager) forgets the area, the owned ids and the `R+0x24` raise at
once, without writing to old objects or releasing old ids in the new world.

## Write watch (watch)

Lab commands of `puppet.cargo`
(`mod/writewatch.h`): which code writes, reads or runs at an address, through the CPU's four debug registers set on
every thread of the game. Usage, output, risks and the first questions:
[research/write-watch.md](../../research/write-watch.md). Refused without `puppet_probe` and command files, in a
release build and off Windows (`WATCH refused: ...`). Not in the menu. Lines start with `WATCH`.

| Command | What it does |
|---|---|
| `watch ADDR [STEPS] [LEN] [w\|rw\|x] [SECS] [HITS]` | Arms a free debug register (four at most) on the address: LEN 1, 2, 4 or 8 (default 4; `x` 1), `w` writes (default), `rw` reads or writes, `x` execution; cleared after SECS (default 30, at most 600) or HITS hits (default 5000), its table then printed |
| `watch off [SLOT]` | Clears one watch or all; the last one cleared removes the handler once every thread is cleared. `watch off` (all) also ends the run: the next watches take slots 0, 1, 2, 3 in order, and `hit S` refuses a slot armed before it |
| `watch selftest` | An execute watch on the frame loop's return (`image+0x263d2ae`, once a frame on the game thread) for 5 s or 300 hits; its table ends with `WATCH selftest slot N PASS` (hits) or `FAIL` (none) |
| `watch list` | Each slot (address, what it was asked as, hits, time left) and the threads armed, failed, foreign and armed since |
| `watchreport [SLOT]` | The table: one line per distinct (RIP, caller) with its count, threads, value before and after, registers and six stack frames |

ADDR: `0xADDRESS`, `image+0xRVA`, `porter`, `group G|last member M [actor|entity]`, `body N` (as `targetinfo`),
`gazer N` / `hunter N` (the Nth nearest resting or hunting gazer actor), `hit S REG` (a register at slot S's first
hit in this run; refused before that hit). STEPS: `+0xN`, `-0xN`, `*` (read the pointer there).

## Interaction prompt (prompt)

Lab commands of `puppet.cargo` (`mod/promptlab.h`; route (b) of [research/interaction-prompt-re.md](../../research/interaction-prompt-re.md)):
records in the game's own action-icon list (`DSPlayerSystem+0x206a0`), which the game's player-action update selects when the
porter is near and facing one, so the game's own prompt (label, icon, bound key) shows over a body the mod made. Registers
with `DSPlayerSystem_sExportedRegisterActionIconInfo` (`0x26e6fb0`) and removes with `...UnregisterActionIconInfo`
(`0x26e75a0`), both after a byte check of the two thunks. Refused without `puppet_probe` and command files, in a release build,
outside the game, when the byte check fails and for bad numbers. Not in the menu. Every command answers with one line
starting with `PROMPT`; every line ends with the stamp. The mod keeps at most 16 records and never removes one it did not make.

| Command | What it does |
|---|---|
| `prompt reg ID SLOT LABEL ARG5 FLAG [X Y Z \| body N] [angle DEG]` | Registers record ID (1 to 4294967295, never `0x265fb434`: the game's own cargo registration, which faults without a cargo object). SLOT (record `+0x48`) is the pad-action slot, 0 to `0x49` (3 `Action`, 2 `Access`, 9 `Sprint`, `0xa` `Pickup`): it chooses the bound key, not the text. LABEL (record `+0x4c`) is the localized label the game translates through its table: 0 to `0xe8` except `0xbc` (9 `Transfer`, `0x12` `Carry`, `0x23` `UsrLocation`, `0x28` `SendLike`; 0 draws no row). ARG5 is the mission-notification id sent when the prompt completes; FLAG (0 or 1) is the availability byte, 1 for an enabled prompt. A slot or label outside those ranges is refused (the game indexes its tables unchecked). The place is game axes (z up); `body N` is the N-th drawn other player (from 0, in the order of the player list) at chest height (1.2 m above his feet); without a place the record goes to body 0. DEG (1 to 180, default 45) is the cone the porter must face it within: the mod writes it, as radians, into the record the game's list holds for the id, at `+0x50` (the limit the selector tests), after the registration and again after every move; the copied input angle at `+0x40` is not read by the selector and stays at 45 degrees. A cone that cannot be written (the record is not found, or its memory is not writable) unregisters the record and refuses. The input block is 0x40 bytes: three f64 place at `+0x00`, zero `+0x18..+0x37`, the angle as an f32 in radians at `+0x38`; the mod keeps it until the record is cleared. The line reads the list back and refuses when the game did not take the id. |
| `prompt at ID X Y Z \| body N` | Moves a record of the mod's: the game has no move export, so it is unregistered and registered again with the same label, arguments and cone. |
| `prompt clear ID` / `prompt clear all` | Unregisters one record or all of the mod's own. |
| `prompt dump` | Logs the game's list (count, then up to 32 records: id, place, the copied angle (`+0x40`) and the limit (`+0x50`), slot (`+0x48`), label (`+0x4c`), `+0x55`, `+0x58`; the mod's are marked) and, when the player-action object is reached (porter, `+0x5460` controller, `+0x54a0` player state, `+0x828`, each by its vtable), the selected record pointer (`+0xbc8`, with its list index), the slot (`+0xbd0`), the internal action number (`+0xbd4`) and the selection counter (`+0xbf0`). When the object cannot be reached the line says why and the list is all. |
| `prompt follow ID N` / `prompt follow off` | Each tick moves record ID to body N's chest when it moved 5 cm, so the prompt follows a walking body. A body that is not drawn leaves the record where it is (logged once). |
| `prompt gates` | Read only (no function call, no write). Logs one `PROMPT gates ...` line per group, every value read with a checked read and printed `unknown` when its pointer or memory cannot be read: `object` (the player-action object `S` and its selection), `controller` (`C=*(S+0x28)`: `+0x54b8`, which must be 1, and `+0x54bc`, which must be 0 or 3 unless the context bit is set), `context` (`B=*(S+0x50)`, `*(B+0x428)` with its `+0x37c` and `+0x5b8`, and the `0x400000` bit), `contextlist` (the player system's count at `+0x202b0` and the first 16 entries' `+0xf0` bytes at `+0x202b8`; an entry `0x1c` is needed only when `+0x37c` is not 0), `cooldown` (`S+0xc24`), `porter` (`E=*(S+0x30)`: position `+0xc8`, forward `+0xec`, and the heading `atan2(-fx,fy)` the selector derives), and for each record of the mod's own `rec` (its `+0x50` limit, the planar angle the selector computes in single precision as `atan2(-dx,dy)` less the heading, `fmod` 2 pi, wrapped to plus or minus pi, the height difference against the 4 m limit, the distance) and `arb` (`P=*(S+0x60)`: `D(slot)=P+0x3720+0x60*slot` bytes `+0` and `+5`, the mapped label from the 235-entry table at `P+0x173f4`, the first `D` entry holding it and its `+5`, and whether step 10 passes). The heading formula is the reading of `0x25e48d0` (`atan2` of the negated x and y of the forward vector); the projection test (step 9) is not computed here, use `prompt project`. |
| `prompt project ID` | Calls the game's camera projection gate `0x26ec300` on the place of record ID (any record in the game's list) raised by 1 m, with limit 0.8, and logs the returned bool and the maximum magnitude written through the third argument. Refused unless the function's first 28 bytes read as build 13300582, outside the game, and for an id the list does not hold. Game thread only; the call reads the camera and writes nothing but the one output float. |
| `prompt row LABEL FUNCTION [body N RANGE]` | The direct HUD row (research "R3", "R4"): the mod adds its own row to the game's action HUD instead of registering a record, so no selection gate applies. The producer call at `0x27da09b` (`call 0x27d1460`, pad operator in `rcx`) is sent through the mod's own function after a check of the call's original bytes and target (and of the stub padding at `0x27da044`, the producer's first bytes and the six row helpers `0x30495b0`, `0x3046810/30/50/70`, `0x302fe70`); any difference refuses the verb and logs why. The original call runs first, then the mod writes a header built as `0x302b940` does (token `0x4f535201`, internal action found for LABEL in the pad operator's table at `+0x173f4`, label, first input descriptor {source byte, FUNCTION, style 0}), calls the adder `0x30495b0(A, i, header)` for the first inactive row `0 <= i < 8` (the row holding the token is reused), then sets caution (`+0x29`) 0, executed 0, feedback 0 and progress 0. `A=*(U+0x58)`, `U=*(image+0x7c00128)`. It is added again every frame because the producer clears the rows it does not use. LABEL is the localized label as in `reg` (0 to `0xe8` except `0xbc`); FUNCTION is an EDSFunction, 0 to `0x14a` (`0xf3` Action, `0x105` ChangeStance). The input source is read as the producer does, `*(*(P+0x1158)+0x3d10)+5`. Refused, logged once per change as `PROMPT row refused: ...` (or `stopped` when it was showing): the game not in play (no world, or `*(*(P+0x1158)+0x5369)==0`), the HUD's special mode (`A+0x220 != 0`), all eight rows in use, a null input device, input source 7, a label missing from the table. With `body N RANGE` the row shows only while the porter is within RANGE metres (planar, 0 to 1000) of drawn body N and faces it within 45 degrees (the heading as `gates` computes it, from the porter entity's `+0xec/+0xf0`); the mod's own selector. Presentation only: no cargo call, no mission notification, no key handling. Lab only; the hook is installed by the first accepted `row` command and the call goes back to the game's own when the module unloads. `PROMPT row on ...` answers the command; `PROMPT row showing: row I` and `PROMPT row stopped: WHY` come from the HUD's frames, once per change; while a row that is asked on stays refused or stopped, `PROMPT row still not drawn after N s: WHY` repeats once a minute, until it shows or `row off`. |
| `prompt row add LABEL FUNCTION` | Adds details row 1 after action row 0, using token `0x4f535202` (action: `0x4f535201`). Maximum two mod rows. The pair needs two inactive or mod-owned source indices, in ascending order; it refuses the whole pair when only one slot is available. Shares the action row's play/input/body/range/facing guards. Each row has its own label, internal action, function and text. Details hide both glyph images by default; the text keeps its native alignment above the action. A new action command resets both. |
| `prompt row off` | Stops adding both rows. Removes (`0x302fe70`) only active rows still holding either mod token; native rows that reused their indices are never erased. |
| `prompt row dump` | Logs `A`, the source mode `A+0x220` and the eight rows: active byte (`+0x28`), token (`+0`, the mod's marked), internal action (`+4`), label (`+8`), both descriptors (source byte, function, style) and `+0x28`/`+0x29`. Read only; works without the hook. |
| `prompt row text [N] [UTF16HEX]` | Sets the normal and caution text for logical mod row N (0 action, 1 details; default 0), after native renderer update. Four hex digits per UTF-16 code unit, at most 256 units; validates surrogate pairs and rejects embedded NUL and controls except LF (`000a`). LF does not increase spacing: use row 1 for details. No payload restores only that row's native label. Requires the requested row to be on. |
| `prompt row key VK` | Overrides action row 0's first glyph with the game's H normal keycap. VK is decimal 72 or `0x48`, translated to native `EKeyCode` `0x6b`; other keys are refused. Tries raw binding `{2,0,0,0x6b}` first. If unavailable, constructs one separate runtime entry and streams the H object's normal/hold references with the game's helpers. Never changes bindings or native table entries. Reports `PROMPT row H keycap requested`, `loaded`, `applied`, or a refusal. Keeps the original glyph while streaming or refused. Releases both owned streams on off, leaving play, HUD/resource replacement or module unload. Keyboard only; adds no input handling. A new `row LABEL FUNCTION` resets it. |
| `prompt row glyph N off\|on` | Hides or restores the glyph for logical row N (0 action, 1 details). Both HUDImage elements must have matching source/cached mod tokens, exact image types and exclusive row ownership. Off sets native fade opacity to zero after glyph refresh; it keeps the text layout and texture references. On restores saved opacity before native refresh, retaining any requested H override on action row 0. Reports `PROMPT row glyph N off applied`, `on applied`, or a changed refusal once. Off/removal and unload also restore opacity; native rows that reuse the items keep native glyphs. |
| `prompt row keycaps` | Logs the loaded normal keyboard keycaps again on the next native renderer callback, using tag 2's table at manager `+0x20/+0x2c` (tag 1 is mouse). Works without adding a row. An independently streamed H is deliberately absent from this native-table inventory. |
| `prompt row elements` | Queues an inspection on the next native action renderer callback, after its update: logic/source pointers, each source/cached token, both text pointers and current UTF-16 hex (bounded to 256 units), both glyph pointers with fade opacity (`+0xa8`) and callback thread id. Unreadable values are `unknown`. It installs the checked callback if needed, without adding a row or changing native elements. |

The records are dropped when the world changes or the game leaves play: unregistered when the game is still there and still lists
them, forgotten otherwise (`PROMPT dropped N record(s): ...`). Game-free coverage: `make -C mod promptlab-test` covers registration, row production, renderer ownership,
UTF-16 validation, VK translation, text restoration, H streaming/refusals/release, element inspection and target byte checks,
with mutants. The renderer callback wraps vtable slot 11 (`0x3e43900`, original `0x304ae20`). It restores the previous
glyph mask before the original update, then applies text, keycap and glyph overrides only to matching source/cached
mod tokens. It checks the current source, normal mode, element types and string handles afresh. Glyph masks keep at
most four opacity snapshots; cleanup re-reads each item attachment, element type, resource and UUID before restoring it.
Both hooks
are restored when the module unloads. `row off` clears overrides and removes both owned source rows; native setup
fills a reused item with its native text, and native glyph refresh runs every frame.

For an action and details row, append the command stamp to each payload:

```text
prompt row 9 0xf3
prompt row text 0 00480061006e00640020004f00760065007200200043006100720067006f
prompt row add 9 0xf3
prompt row text 1 0041006c00650078002000b700200033002000630061007300650073
prompt row key 0x48
prompt row keycaps
prompt row dump
prompt row elements
prompt row text 1
prompt row off
```

The texts are “Hand Over Cargo” and “Alex · 3 cases”, in separate native item instances. H uses the game's
keyboard texture, streamed independently when needed, and retains the native bound glyph on refusal. Source order
is action then details; the widget stacks upward, with details above the action. The heading has no glyph by default.
`prompt row glyph 1 on` restores its native function glyph;
`prompt row glyph 1 off` hides it again. Visual acceptance and cleanup follow the
[glyph visibility live plan](../../research/interaction-prompt-re.md#glyph-visibility-live-plan).

## Native UI probe (uiprobe)

In development (2026-12-04). Lab commands of `puppet.cargo` (`mod/uiprobe.h`) that show text through native UI channels
the mod does not use yet and read back what the game did, so one lab session can tell which channel works. Refused without
`puppet_probe` and command files, in a release build, off the game thread, and when the first bytes of any function the
probe calls differ from build 13300582 (one pinned list, checked when the first command binds the calls). Commands that
show or change something also need the porter in the world. Every answer line starts with `UIPROBE`; every command ends with the stamp.

| Command | What it does |
|---|---|
| `uiprobe state` | Read only: the UI hub `*(image+0x7c00128)` and its data objects (info log `+0x48`, tracker `+0x50`, timer `+0x70`, telop `+0xa0`, operation guide `+0xa8`, subtitles `+0xd0`, Orders `+0x188`, input `+0x340`), the subtitle gate (`+0x3f8` bit 6, `+0x420`), the telop busy word, the order-tracker logic and the timer list counts. |
| `uiprobe caption [TEXT \| off]` | The common telop (`0x3055f40`) with TEXT as its body, markup passed through; default `A <color name=red>B</color> <color name=green>C</color><br>D`. `\n` is a line feed. `off` hides it. |
| `uiprobe info COLOUR\|all [TEXT]` | One info-log line (`0x3084d10`) with colour byte COLOUR (0 to 15); `all` adds one line for each of 0 to 4. |
| `uiprobe timer show KIND SECONDS [TEXT]` / `off` / `dump` | One TimerHUD entry: allocator `0x30bbc40` (KIND 0) or `0x30bbd40` (KIND 1), purpose text by `0x30ccd70`, total at `+0x14`, seconds left at `+0x10` written each tick, shown by `0x30cce70`. The probe holds a reference of its own on the entry, as the game's owners do (the list's is otherwise the only one, so removing it freed the entry while the HUD still used it: a crash in the allocator in the next HUD frame), never released, at most 16 entries a process. It ends after SECONDS or on `off`: hidden, then removed by `0x30d4a40`. When the entry has left the TimerHUD's lists the mod forgets it without writing; a changed world stops it. `dump` lists the three lists' entries. |
| `uiprobe guide show FUNCTION STYLE SECONDS [TEXT]` / `off` / `dump` | `ShowOperationGuide` (`0x3055140`) of a `DSUIOperationGuideHUDTableGroupResource` the mod builds in its own never-freed memory: one table item with `PrimaryIcon` {FUNCTION (EDSFunction, 0 to `0x14a`), STYLE (0 normal, 1 hold, 2 mash)} and a `LocalizedTextResource` whose `+0x20` points at the UTF-8 text and `+0x28` holds its byte length; priority COMMON, DisplaySec SECONDS. At most 16 groups a process. `off`: `HideOperationGuide` (`0x3054ac0`) of the last one. `dump`: the guide data object's current group (`+0x30`), `+0x240`, `+0x122` and the input device byte. |
| `uiprobe tracker read` / `watch SECONDS` / `set I J TEXT` | The order tracker (`DSUIMissionTelopHUDLogic`, vtable `0x3e56d58`, found in player 0's HUD menu): its state (`+0x680`) and the text (`+0x150`) of every HUDText element it holds. `watch` logs the lines that change. `set` writes TEXT into to-do J of mission I and its background with `0x3646c40`, after checking both are HUDText elements; it runs on the game thread while the HUD job may draw (lab risk). |
| `uiprobe ds find [VTABLE]` / `dump [ADDR] [MAX]` | A read-only scan of committed private read-write memory, 32 MB a tick, for objects whose first qword is `image+VTABLE` (default `0x3e82998`, the Orders page's data source); each hit is checked as a DataSource (its `+0x90` node has hash `0x47774140` and parent `+0x28`). `dump` logs the string tree from `+0x28`, depth first, at most MAX nodes (default 4000). |
| `uiprobe subtitle [SECONDS] [TEXT]` | `ShowPrototypeSubtitle` (`0x30551a0`, text and float seconds, default 5) and the gate bits it reads. |
| `uiprobe input SECONDS` / `off` | The UI pad snapshot `*(hub+0x340)`, bit f = EDSFunction f in `u32[11]` sets: held (`+0x1750`), pressed this frame (`+0x177c`, what IsFunctionPressed reads), released this frame (`+0x17a8`). One line when the held set changes or an edge is seen, with the input device byte, and the seconds held (`float[331]` at `+0x1858`) of every held function each half second. Also one line each time the second snapshot's (`*(hub+0x348)`) held set or the builder's "any input" bytes (`+0x22b1` this frame, `+0x22b2`) change. |
| `uiprobe hud state` / `dump [MAX]` / `show LAYER [TEXT]` / `text TEXT` / `count SECONDS` / `off` / `life SECONDS` / `fields [ADDR]` / `set [clone] KEY=V[,V..]..` / `clone root\|infolog [TEXT]` / `clone off` | The HUD canvas (player 0's view `+0x610`). All but `state` and `life` first put in the probe's HUD update hook: the info-log logic's pre-update slot (vtable `0x3e50228` `+0x48`, a bare `ret` in the game), so element work runs inside the HUD update. `dump`: the element tree of both draw-root layers (`+0x1e58`: 0 normal, 1 PostMenu) with class, resource name, position, size, visibility, opacity, fade and text, at most MAX elements (default 1500); the game thread reads it instead when the update has not run for 2 s. `show`: the mod's own `HUDTextResource` (the info log's Typeface, Style and font size borrowed), made an element by `0x364f400` and a draw root of LAYER by `0x36fc1b0`; a new resource for each element, never freed (at most 64 a process). `text` sets it with `0x3646c40` (markup such as `<color name=cyan>` and `<ds-ficon name=actc_Decide>`, up to 1024 characters); `count` writes "OpenStrand test N" once a second; `off` hides it (`0x37028c0`) and takes it out of its list (`0x3700820`). A changed canvas drops the element without a call and makes a new one while it is wanted. The hook logs its first thread, and when the HUD update stops and starts. `life`: the canvas address read from the game thread, one line per change. A draw root's fade (`+0xa8`) is constructed 0 and nothing on the root path sets it, while HUDText's draw (`0x363bf00`) multiplies the colour's alpha by fade and opacity (`+0xa0`); `show` therefore hides, then shows the new element (fade 1). `fields`: the fields the draw walk (`0x36fdd90`) and the text draw read (parent chain, draw-root slot, visibility, colour, opacity, fade and its rate, layout flag, anchor, units, position, size, transform, typeface, style, font size, text layout, box) for the probe's element, its clone and a stock HUDText that is drawn (ADDR, else the first visible one with text), then each key where they differ. `set` changes the probe's element (or the clone): `pos=X,Y` (`0x3701e40`), `size=W,H` (vtable `+0x30`), `show=0\|1` (`0x37028c0`), `vis=`, `anc=`, `dirty=` (bytes `+0x70`, `+0x71`, `+0xd0`), `alpha=`, `fade=`, `opacity=` (floats `+0x8c`, `+0xa8`, `+0xa0`; `fade` also zeroes its rate), `snap=N`, `units=A,B,C,D`. `clone`: the info log's TextElements resource made a child (`0x36fb8b0`) of the layer-0 root or of the info log's first line slot's parent, shown and given TEXT; `clone off` hides it and takes it out of its parent (`0x3700750`); a clone its parent no longer lists is dropped untouched. |
| `uiprobe pause` | Read only: GameState bits (`*(image+0x7bf6e88)+0x10`, bit 28 SystemPause), the game module's pause counter (`*(image+0x7be6318)+0x20`) and time scale (`+0xc4`), the game's UI busy test (`0x3007d70`) and the hub's current and pending menu info. |
| `uiprobe dialog open PAUSE ROWS [TEXT]` / `close` / `read` | The common dialogue with ROWS rows (1 to 7), opened as the game's own `0x30f3540` does but with PauseGame PAUSE (0 or 1) to `0x300d700`; refused while the UI is busy. Rows past 3 are added to its DataSource after the game's fill (vtable `0x3e67b88` slot `+0x28`). OnDecide's reflected method slot (`0x4d0bb18`) is swapped: the focused row is logged, and the probe's own dialogue is quit there; any other dialogue goes on to the game's handler. Both slots go back when the dialogue has closed, and when the module unloads. While it is up the pause readings are logged on each change. `close` quits it. |
| `uiprobe pausemenu` | The pause menu opener (`0x3235df0` of `*(hub+0x2a0)`), and whether the game opened it or refused it, with the busy test before. |
| `uiprobe lock all\|dpad\|none SECONDS` / `off` | A player input lock with the probe's id on player 0's controller: every function (`0x26ba720`) or the D-pad set (`0x26ba330`); `none` locks nothing (the control run). The porter's position and what the controller has in effect (the OR of every lock: `+0x52d8`, `+0x5330`, `+0x5304`, `+0x5334`) each half second. Removed (`0x26b6010`) after SECONDS, on `off`, on a changed world and when the module unloads. |
| `uiprobe bridge on` / `off` / `read` | Bridge Link's cuff top-menu status byte (`*(hub+0x180)+0x29`) forced to 0 (Enabled) each tick while on; `off` writes the first value seen back. The cuff's opener also rewrites it each time it opens. |

Game-free coverage: `make -C mod uiprobe-test` (parser, text conversion, pins, the guide resource image, the readers, the
timer's life against a fake TimerHUD, the tracker set's element check, the bit diff, the scan, the HUD tree and the HUD
element's life across canvases with its fade, the field dump and diff, the tweaks, the clone's life, the dialogue's
restore, the lock's removal and its control run, and the Bridge Link restore, with mutants).

## Not yet implemented

Entries listed in the menu as `(not yet)`, refused on selection (`later(...)` in `mod/debugmenu.cpp`), and what each
requires. Entries that depend on game data show a working action instead when the data is known (**Make a material
crate behind me** when a material's item hash is known).

| Entry | Prerequisite |
|---|---|
| Watch a chosen player | Player picker (watching currently works from the player list: hold **O**, then **[** or **]**). |
| Spawn a stand-in player that walks on its own | Autonomous bot body (current stand-ins mirror the porter or a partner). |
| Teleport to another player | Player picker over relay positions. |
| Teleport to the map marker | The map marker's position is not read. |
| Make a material crate behind me | A material's item hash for this build (the entry is a working action when known). |
| Give a weapon or equipment | Use a loaded catalogue key with `cargo.bytype`; usability and the definition's default ammunition and durability need a live check; refilling an existing item is not established. |
| Charge my vehicle's battery | The riding vehicle's charge field (resource `+0x130` is capacity setting only). |
| Alarm the nearest camp | Identify the nearest camp (the existing `mule` test alarms every calm camp at once). |
| Start a chosen BT boss from anywhere | Entering the private room from anywhere (the request `0x3411950` with a facility) is not verified; use the private room and `bosses.replay_here`. A boss without the replay is placed by **Enemies: spawn any boss or enemy** (`spawn`, `bossplace`: titan, whale, octopus, quad and ghost anywhere, live 2026-11-24 and 2026-11-25). |
| Start a human boss fight (Higgs, Cliff) | Their combat is not recorded: `spawn higgs\|cliff` places them (live 2026-11-25 and 2026-11-26), and the story-boss readers for their fights are experimental ([story bosses](features/story-bosses.md)). |
| Place any structure kind from a list | Names mapped to the game's structure type numbers (`construct` takes raw numbers). |
| Set the time of day | Command wrapper around `Game_SetTimeOfDay` (`environment.h`); no command of its own yet. |
| Set the weather (clear, rain, snow) | Only timed rain (`rain`) is known. |
| Stop or start the day and night cycle | The cycle's switch is known but never called. |
| Switch a group feature on or off | Runtime start/stop lifecycle for features constructed at mod startup (the `group_*` settings are read once). |
| Send a chat line | Text input field in the menu; typing is chat's (**Y**). |
| Kick, mute or set a rule | Server administration belongs to `openstrand-server` and its [admin tools](../hosting/administration.md). |

Unit tests, mutants and live test results are recorded in
[Verification: tools and releases](../verification/tools.md#debug-menu).
