# dskit: BTs, carts and the wheel

For mod developers: the one-copy smokes that write to the game through the mod's spawner and job commands, the extra
modes of the `bosses` smoke, and game facts on carriers and the weapon wheel. Part of the dskit documentation (index:
[README](../README.md#regressions-smokes)). Paths are relative to `tools/dskit`; every smoke here also answers `--dry`
(the plan, game-free).

- [Reading what a spawner needs](#reading-what-a-spawner-needs)
- [spawnprobe](#spawnprobe)
- [Jobs](#jobs)
- [spawntest](#spawntest)
- [spawnfar](#spawnfar)
- [vehdrive](#vehdrive)
- [strandbox](#strandbox)
- [bosses: held arenas, warriors, Higgs](#bosses-held-arenas-warriors-higgs)
- [Saves that the game refuses](#saves-that-the-game-refuses)
- [Weapon wheel](#weapon-wheel)
- [Floating carriers](#floating-carriers)

## Reading what a spawner needs

`spawners_read.py PID [--paths] [--json]` is a read-only reader. In one read it gives every actor unit's pool, live and free
counts and its resource (a MULE unit's `ReinforceMaxCount` and used count, a catcher unit's type), the catcher territories
with their type and whether their unit is loaded (`catcher_types_spawnable_here`), fight records, cleared spheres and the MULE
reinforcement list. With `--paths` it adds the loaded DSPatrolPaths (a heap scan by vtable). The mod's research notes are
in `research/open-world-spawners.md`. Test: `tests/test_spawners_read.py`.

## spawnprobe

`dskit smoke spawnprobe TAG`: one copy, read-only. s0 stands on `ep3-28h` at each place of `SPAWNPROBE_AT` (default the BT
area 668,252,175; Lake Knot 1145,295,165; 70 m west of the MULE camp, 1330,216,150, 107 m off). The format is
`X,Y,Z;name=X,Y,Z`, at most eight places. A porter 67 m from the camp is attacked.

Per place:

1. Wait until the UI state is the world with nothing over it. `AUTO in game` comes during the load, and a first goto sent
   then is refused.
2. `puppet.ride goto` (retried up to three times, `goto_answers`), then `SPAWNPROBE_SETTLE` s (20).
3. Where he landed (`muleat 1`), then `spawners_read.py --json` and, unless `SPAWNPROBE_PATHS=0`, `--json --paths`
   (`SPAWNPROBE_PATHS_TIMEOUT`), each saved as `<runtag>-spawners-<place>[-paths].json`.

The report has a `summary` per place: the territories with a loaded unit, the ones holding the place, `spawnable`, the MULE
units' reinforcement room, the paths and the nearest one, `whale_or_titan_loaded`. Per-place steps are soft (`soft_failed`).
Test: `tests/test_spawnprobe_smoke.py`.

The same reads inside the boss replays: `BOSSES_MAP=1 BOSSES_SPAWNPROBE=1 BOSSES_MAP_CODES=33,42 dskit smoke bosses TAG`
(the titan, 289, and the whale, 298, start as code+256) gives `spawners`, `spawners_paths` and their summaries per code.

## Jobs

`dskit smoke jobs TAG`: one copy; it WRITES the game. It needs a mod with the job runner and the spawner commands. s0 is on
`ep3-28h` with jobs (`job_actions boss`). The steps are soft, with a picture each. `JOBS_PARTS` selects parts (race, traps,
server, board, story, arena, spawn; default `race,traps,server,board,story`).

| Part | What it does and asserts |
|---|---|
| `race` | A job file written where the porter stands. Along the way W takes him: Ridge 20 m, Pass 40 m, End 60 m, and an area at 30 m that says a line and posts `rain 60`. `puppet.job load smoke race`, `go`, W for 26 s: the states, both checkpoints, the rain posted and taken, `JOB result finished`. `JOBS_MOVE=goto` runs a convoy job of one moved by `puppet.ride goto` |
| `traps` | Goto the BT area by 668,252; a convoy job of one whose first stage fires a boss trap (a catcher at 728,252.5,159.8): `catcherat` posted, the fight started, `catcherat_end 101` at the stage's end and no cleared sphere added. Goto the camp by 1370,216: a MULE trap (`mulereinforce 2 1330 216 150`), MULEs made, `mulerelease 0` at the end and the ids out of the list; `JOB result finished` |
| `server` | `openstrand-server.exe` on loopback (`JOBS_PORT` 47909) with a job token that may publish; `online_server` and `job_token` set before the launch. The race job is published (`puppet.job publish`), fetched by its id and run: `JOB report: run start`, `JOB verdict` place 1, the caption, `JOB board 1:` and the server's board |
| `board` | Starts the server too. The job board page: `puppet.job page open` (`JOBBOARD open`, the server's list with the published id, a picture of the page); `page key enter` twice loads the newest community job (`JOB fetched ID`); `down, down, enter` asks its board (`JOB board`); `back, right, enter, enter` loads the story job `boss-octopus` from the story list (not started); closed, unloaded |
| `story` | `puppet.job story JOBS_STORY coop` (default `order-372d7`, available on `ep3-28h`): ready (no "cannot start here"); `go` posts `puppet.cargo order 226007` and `JOB story order under way`; the lab's `order 1000226007` forces success: `JOB story order completed`, `JOB result finished`. A Boss Battle entry (`JOBS_STORY=boss-octopus`, from the world: `privateroom 1`, then `replaycode` if the room comes) is soft and abandoned at the end |
| `arena` | Only when asked (`JOBS_PARTS=arena`; `job_arena_bosses` set; runs before `story`). A titan trap (`JOBS_ARENA_BOSS=whale`: the whale) through the arena load, no replay. See below |
| `spawn` | Only when asked (`JOBS_PARTS=spawn`; the job action `spawn`, format 2; starts the server; `job_arena_bosses` set for boss kinds). See below |

**arena.** Goto the area (`JOBS_ARENA_AREA`, 100 m east of the open ground) and the trap's place (`JOBS_ARENA_AT`, 45 m
short of the area) for their ground, then back to the start (`JOBS_ARENA_START`, the open ground). A convoy job of one with
one stage: reach the area's checkpoint, `defeat` t1; t1 on entering the area is the boss trap. Stages, each a step with
pictures:

1. `arena-preload`: `load arena coop` gives `ARENATRAP titan load: ok`, `poll: ok`, `ARENATRAP loaded`, `mod_status`
   `arena_trap.phase` ready and `job.arena_preload`; nothing fired yet.
2. `arena-go`, then `arena-fight`: goto the area gives `-> the arena driver`, `spawn: ok`, `SPAWN far catcher fight started`
   within 30 m of the place, phase fighting, `job.arena_fight` above 0, pictures and `bossstate` at 3 s and 10 s.
3. `arena-beat`: `bosshit 25` at once after the spawn and again to the floor gives `JOB Titan beaten.` and `JOB result
   finished`. A Game Over first is a finding and takes the Game Over branch.
4. `arena-cleanup`: `end`, `dropfar`, `dropkept`, `unload` ok in that order, `ARENATRAP released`, `catcherkept` 0 kept,
   phase idle.

`JOBS_ARENA_LOSE=1` sends no hits. After the spawn the porter goes `JOBS_ARENA_NEAR_M` (35; 0 stays) from the boss on the
area's side: a titan 45 m off stays passive for minutes. Expected: `JOB result failed .. (the titan won)`, the Game Over menu
(`JOBS_ARENA_GAMEOVER_DOWNS` downs, 0, then ENTER; confirm, Resume and Skip as in `bosses`, and the cutscene's Pause dialog:
RIGHT, ENTER) until the world, `JOBS_ARENA_SETTLE_S` (10) of open-world play, then no driver step between the failed result
and `ARENATRAP another world`, and the release without `end`. `JOBS_ARENA_ABANDON=1` sends `puppet.job abandon` 12 s into
the fight, then the cleanup. A failed arena step keeps the last 80 ARENATRAP, ARENALOAD, SPAWN, JOB and BOSS lines
(`arena.lines`).

**spawn.** On the open ground with `godmode on`. A format-1 job (no spawn) still runs through the server (its copy is format 1,
`JOB result finished`). A spawn job saying format 1 is refused at load (`a spawn action needs format 2`). A format-2 convoy
job of one is published and fetched (the server's copy: format 2, traps [spawn], its tier), and its stages spawn groups at
each stage's start (`JOBS_SPAWN_STAGES`, default `soldier 3;titan 2 hold,quad 1;soldier_ww2 2`, 40 m north of checkpoints 80
m apart east). Per stage: `spawn KIND N .. tag K` posted, `spawned` shows each group alive N of N with owner `tag:K` and no
despawn yet; goto its checkpoint (the last: `JOB result finished`; `JOBS_SPAWN_END=abandon`: `puppet.job abandon`, `JOB result
abandoned`); `despawn tag K` posted, the registry's release line, each group gone. At the end `spawned` holds nothing and no
unit loads.

Other switches: `JOBS_STORY`, `JOBS_MOVE`, `JOBS_BT`, `JOBS_CATCHER`, `JOBS_CAMP`, `JOBS_MULES_AT`, `JOBS_WALK_MS`,
`JOBS_FIGHT_S`, `JOBS_MULES_S`, `JOBS_CLEAR_S`; `JOBS_ARENA_*` (BOSS, LOSE, ABANDON, START, AREA, AT, METRES, GAP, RADIUS,
HIT, AWAY_M, NEAR_M, GAMEOVER_DOWNS, LOAD_S, FIGHT_S, LOSE_S, RELEASE_S, SETTLE_S, ABANDON_S); `JOBS_SPAWN_*` (STAGES, END,
START, STEP, SIDE, WAIT_S, GONE_S, FORMAT1). Test: `tests/test_jobs_smoke.py`.

## spawntest

`dskit smoke spawntest TAG`: one copy; it WRITES the game and needs a mod with the spawner commands. Soft steps (`steps`,
`soft_failed`), a picture each. Parts (`SPAWNTEST_PARTS`: bt, move, off, mules):

- `bt`: `catcherat` 60 m from the porter in the BT area by 668,252 (fight started, the chosen territory, the catcher nearer
  the point than the porter) and `catcherat_end 101` (no cleared sphere may stay: read for 70 s).
- `move`: no goto, because a territory is loaded only near a BT area (none at Lake Knot). `catcherat_move` to the territory's
  centre plus radius plus 20, 60 and 120 m east in turn until the game takes one. At 120 m nothing was picked: the game's
  territory check wants catcher spawn points in range, and `tries` has each refusal. Then moved, put back, no `READ BACK
  DIFFERS`, `catcherat_end 1` and where the sphere lands.
- `off`: the same west, `catcherat_end 104` (`command_4_wrote_a_sphere`; none observed).
- `mules`: `mulereinforce 2` with a place (`actors.py`), `mulerelease 0`, then `mulereinforce 1` and `mulerelease 1` (expired,
  or held: `+0x11c` and `+0x120` recorded, then again away at Lake Knot).

MULEs placed are the mod's read right after the teleport (`walked_off_m` 3 s later). `mulerelease 1` never expired a MULE:
jobs clean up with `mulerelease 0`. Blood, craters and cleared spheres are recorded around each part; `world_changes` lists
what the run added (s0 goes back to `ep1` at the end). A cleared sphere is `{x, y, radius, seconds left}` (300 s).
Switches: `SPAWNTEST_PARTS`, `SPAWNTEST_BT`, `_CATCHER_AT`, `_MOVE_TO`, `_OFF_AT`, `_CAMP`, `_AWAY` (X,Y,Z), `_OUTSIDE_M`
(list), `_KEEP_CLEAR_S`, `_SETTLE`, `_FIGHT_S`, `_EXPIRE_S`. Test: `tests/test_spawntest_smoke.py`.

## spawnfar

`dskit smoke spawnfar TAG`: a catcher fight far from every BT area. One copy; it WRITES the game and needs a mod with
`catcherkeep`, `catcherkept`, `catcherfar` and `catcherfar_drop`. Parts (`SPAWNFAR_PARTS`: none, keep, far):

- `none`: before anything is kept, `catcherfar` 40 m east of the porter is refused.
- `keep`: goto the BT area by 668,252, `catcherkeep` (one more reference on the territory and its unit resource),
  `catcherkept` (intact, listed 1, unit loaded).
- `far`: goto Lake Knot's edge (1145,295,165). `catcherkept` (`kept_after_leaving`: the references outlive their file).
  `catcherfar` 40 m east without S is refused: the territory's scene record `T+0x1e0` is null there, and the game's pick
  crashes on it. Then with S 1 (`SPAWNFAR_STAND_IN`: a stand-in record while listed): listed again, unit made, fight at the
  point, the catcher nearer the point than the porter. `catcherkept` during the fight, `catcherat_end 101` (no cleared sphere
  may stay), until no fight, `catcherfar_drop 1` and `catcherkept` (0 kept).

Switches: `SPAWNFAR_BT` and `_AWAY` (X,Y,Z), `_AHEAD_M` (40), `_TYPE` (8), `_SETTLE`, `_FIGHT_S`, `_KEEP_CLEAR_S`. Test:
`tests/test_spawnfar_smoke.py`.

For the titan and the whale: `BOSSES_MAP=1 BOSSES_SPAWNFAR=1 BOSSES_MAP_CODES=33,42 dskit smoke bosses TAG` (`catcherkeep
3` or `2` in the arena, a goto to `BOSSES_SPAWNFAR_AT`, `catcherfar` with that type; `map[CODE].spawnfar`).

- `BOSSES_SPAWNFAR_DATA=1` (alone or with `BOSSES_SPAWNFAR`) adds `bossdata_read.py PID [RESOURCE..]` (read only): the unit
  resource's body-data link `R+0x38` resolved as the game does, the titan damage component and the whale controller, each
  pointer classed null, image, object, readable or unreadable. It runs in the arena, after the keep and after leaving
  (`spawnfar.data`).
- `BOSSES_SPAWNFAR_ROUTE=room` leaves the replay the clean way instead of the goto: `BOSSES_SPAWNFAR_QUIT` pad steps (quit
  the replay), Return to Private Room, `BOSSES_SPAWNFAR_EXIT` pad steps (out of the room), until the world is played
  outside the room (`spawnfar.route`, every step pictured). Both recipes are first guesses.
- `--missions` also lists each mission scene record's scene and fact UUIDs and, per listed whale or titan territory, which
  record its Scene object names (`mission_matches`).
- `BOSSES_SPAWNFAR_SCENE=1` (with `_DATA`; the mod's `scenefact`) then, after leaving: `scenefact M 2`, `scenefact M 1`,
  60 s, a read (`scene-on`: the territory listed again means the arena loaded), `catcherkept`, a picture, `scenefact M 0`,
  a read 30 s later (`scene-off`); `spawnfar.scene`.

## vehdrive

`dskit smoke vehdrive TAG`: a truck and a bike from the debug menu, got into, driven and got out of. One copy; it WRITES the
game (two debug vehicles; the save is put back to `ep1`) and needs a mod whose debug vehicles have a body. s0 (`ep3-28h`)
has `debug_menu` and `virtual_pad`. Per kind (`VEHDRIVE_KINDS`, default `truck,bike`):

1. Goto `VEHDRIVE_OPEN_AT` (1145,295,165, open ground); `VEHDRIVE_HEADING` places him facing that way. The bike is made
   facing away from the truck when it stands within 30 m.
2. `puppet.menu run vehicles.KIND 8 0 1`: the posted X Y Z, `queued`, `observed: actor and entity (actor 0x..)`, that actor's
   body in the actor manager (`bossprobe_read.py`, LOD 2) and its pose (`vehicles2_read.py rider`).
3. He is faced (`puppet.ride place`) and walked to with pad W legs (`VEHDRIVE_LEG_MS` 700, at most `VEHDRIVE_LEGS` 6, while
   nearer; `VEHDRIVE_MOVE=place` skips the walk).
4. Placed at a door (truck left then right of the cab, bike left then right) facing the seat, pad F: `RIDE local kind=2`
   (truck) or `1` (bike) within 12 s, `Is_Vehicle` and `Vehicle_Type` read, the RIDE vehicle is the spawned body.
5. Pad W for `VEHDRIVE_DRIVE_MS` (10000, a picture half-way): the vehicle moved more than `VEHDRIVE_MIN_M` (10) m.
6. Pad S, pad F until `RIDE local kind=0`, `Is_Vehicle` clear, the vehicle stays.

Soft steps with pictures; `vehicles` and `drove` sum it up. Test: `tests/test_vehdrive_smoke.py`.

## strandbox

`dskit smoke strandbox TAG`: the job editor end to end. One copy; it WRITES the game (a MULE trap) and needs a mod with
Strandbox and the checkout's `world/build/openstrand-server.exe`. The server runs on loopback (`STRANDBOX_PORT` 47919, a
tag prefix of its own) with a job token that may publish. s0 (`ep3-28h`) has `jobs`, `strandbox` and `debug_menu`.

1. `puppet.menu run strandbox.new` opens the editor (picture); `key down, down, enter` opens the Points page (picture).
2. Goto `STRANDBOX_OPEN_AT` (1145,295,165, open ground; a wall stands 2.6 m from the spawn) and two probe legs
   (`STRANDBOX_PROBE_MS`). A leg that moves him under 1 m turns the camera and tries again (`STRANDBOX_TURNS`).
3. `puppet.job edit name Smoke box`, `edit rec start`, three pad walks of `STRANDBOX_SEGMENT_MS` (5000) with `edit cp 8`,
   then `edit area 8` and `edit message 0 0 30 Strandbox smoke.`, then `edit cp 8` and `edit mule 2 2 2 30 0` between them;
   `edit rec stop`, width 30 (`STRANDBOX_WIDTH`), grace 60.
4. `edit save` (`jobs/draft-smoke-box.dsjob.json`, checked), `edit copy` (`STRANDBOX copied DSJ1-` and the `.dsj1.txt`).
5. Goto the start, `edit dry` (the mod's countdown, running), the walks again (gotos to the noted places when they do not
   finish it; `STRANDBOX_MOVE=goto` for gotos only): `JOB result finished`, the message, `mulereinforce 2` posted,
   `STRANDBOX dry run finished in`; `edit back` if it is still on.
6. `edit publish`: `JOB published ID (Strandbox)` and the server's `job?id=` document.

Soft steps with pictures. Test: `tests/test_strandbox_smoke.py`. `BOSSES_MISSIONCHECK=1` runs the mod's `missioncheck` for the
17 replay ids, flag 0 and 1, in the world and in the room.

## bosses: held arenas, warriors, Higgs

These modes of `dskit smoke bosses` run in map mode (`BOSSES_MAP=1`, one copy) and test what the mod can keep of a replay
boss's arena, and warriors and Higgs outside it. The basic modes are in [group-smokes.md](group-smokes.md#bosses). All
observations are soft unless a require is named; `soft_failed` lists failed checks, `blocked` explains a stopped route, and
every step has its UI line and a picture (pictures are discovery records, not proof).

### Warriors

`BOSSES_WARRIORS=1` (code 36, Cliff WW1, unless `BOSSES_MAP_CODES` says otherwise) runs the live acceptance sequence of
`humaninv`, `warriorat` and `warriorrelease` as named steps of `map[CODE].warriors.steps`: `warriors-world`, `-replay`,
`-inventory`, `-spawn`, `-release`, `-spawn-again`, `-release-again`, `-end`, each with its log lines. The porter's place
comes from `muleat 1`, and the way out is `BOSSES_ARENAKEEP_QUIT`. Pass (`warriors_route`): no crash or fault record, the
open world's `warriorat` refused before the native request, every later step done or refused cleanly. `findings` says which
of spawn and release worked; a failure stores `log_tail`.

`BOSSES_WARRIORS=world` keeps a battle warrior past the Cliff replay and makes it again in the open world, as named steps:

1. `warriors-world`, `-replay`, `-inventory` as above.
2. `warriors-keep`: `warriorkeep` gives a `references N -> N+1` line per object and `warriorkeep ready`; `warriorkept` is
   intact with the held body and no owned warrior.
3. `warriors-exit-replay`: the pause-menu quit, each key step with its UI line and picture. At the title, the same Load Game
   of `BOSSES_STORYLOAD_SAVE` as the storyload route below, so the world is the jobs smokes' own. (The title's first row
   can load some other world; the camp's coordinates then leave the porter hanging over mountains.) Then `storyload-landed`
   (from a landing in the room: `storyload-room-settled`, `storyload-request`, as there), `roomexit-world`,
   `roomexit-fact12-zero`, `warriors-landed` (the ground check against the save's place). `BOSSES_WARRIORS_EXIT=first` is the
   old way: the title's first row, then `roomexit-room-settled`, `-request`, `-world`, `-fact12-zero` (`roomexit_leave`).
4. `warriors-ground`: `puppet.ride goto` `BOSSES_WARRIORS_AT` (default 1370,216,150, the jobs smoke's MULE camp; the request
   needs a loaded patrol path), then the ground check; a hanging porter fails it. `warriors-kept-world`.
5. `warriors-restore`: `warriorrestore`, then `warriorkept` every 5 s up to `BOSSES_WARRIORS_BODY_WAIT` (120) s for `body
   stream loaded`.
6. `warriors-spawn-world`: `warriorat 1 X Y Z` `BOSSES_WARRIORS_M` m from the porter gives an id of kind 1 and no `bad state`
   line; `warriorbody` 3 s later, `humaninv`, then `BOSSES_WARRIORS_OBSERVE` (45) s alive with no fault record, pictures at 3,
   20 and 40 s.
7. `warriors-cleanup`: `warriorrelease`, `warriordrop`, `warriorkept` shows nothing kept. It also runs after any failed step
   once `warriorkeep` was sent, in the replay if the porter is still there.

Pass (`warriors_world`): no crash or fault record, every step done or refused cleanly. A clean refusal of `warriorrestore` or
`warriorat` ends the route as a finding, and a body that never streams or is never realized is a finding too. `findings`
says how far it got (kept, exited, restored, body_loaded, spawned, realized, released, dropped, `reached`); a failure stores
`log_tail` (80 lines).

### Higgs

`BOSSES_HIGGS=1` in map mode (code 34, Higgs) is the Higgs probe inside the replay, as named stages of `map[CODE].higgs.steps`:
`higgs-replay`, `-inventory` (`higgsinv`), `-keep` (`higgskeep`), `-kept` (`higgskept`), `-spawn` (`higgsat X Y Z PHASE`,
`BOSSES_HIGGS_M` 15 m east of the porter; refused in the replay, which is a finding), `-release` (`higgsrelease`), `-end` (the
pause-menu quit), `-drop` (`higgsdrop`, after the replay). In replay mode `BOSSES_HIGGS=1` still means `group_boss_higgs`.

`BOSSES_HIGGS=world` runs the whole sequence, leaving through the title's Load Game of `BOSSES_STORYLOAD_SAVE`:
`higgs-exit-replay`, `storyload-landed` to `roomexit-fact12-zero`, `higgs-landed`, `higgs-ground` (`BOSSES_HIGGS_AT`, default
1145,295,165), `-kept-world`, `-restore` (`higgsrestore`, `higgskept` up to `BOSSES_HIGGS_BODY_WAIT` (120) s for a fresh
body), `-spawn` (watched `BOSSES_HIGGS_OBSERVE` (45) s with `bossstate`, `higgsinv` and the boss probe, pictures at 3, 20 and
40 s), `-release`, `-drop`. A clean refusal is a finding. A crash, a fault record, an unanswered command, a failed way out
or a created actor left unreleased fails (`higgs_probe`, `higgs_world`). Release and drop run after any failure once
`higgskeep` was sent; `log_tail` has the last 80 SPAWN, HIGGS, HUMANINV and REPLAY lines on failure.

### Mission start

`BOSSES_MISSIONSTART=ID[,ID..]` (the mod's `missionstart`) replaces the menu codes with one launch per id. From the world the
mod starts that replay mission where the porter is. The load is followed as a replay's, then the porter's place, the boss
read, the probe and spawner reads and pictures, up to `BOSSES_MISSIONSTART_WAIT` (240) s for the Game Over and its first
option. `missionstart[ID]` has the result; the boss per id is in `missionstart_bosses`.

### Arena data after releasing a replay boss

`BOSSES_MAP=1 BOSSES_MAP_CODES=33,42 BOSSES_ARENAKEEP=1 BOSSES_ARENAKEEP_FORCE=1` selects the titan and the whale. The release
command is `arenakeep 1` itself, sent after `catcherkeep 3` (titan) or `catcherkeep 2` (whale): it releases the native actor,
verifies the idle unit, then holds the scene, collection and body data. Before any exit input the smoke requires both receipts:

- `SPAWN arenakeep release verified: titan/whale unit live 0, native ids gone, no catcher slot links; holding data only`
- `SPAWN arenakeep ready: actor release verified where required, arena data held; replay may end`

Missing receipts or a refusal stop the route and attempt guarded cleanup. A mod that only holds, without the release, cannot
pass. The released boss cannot be relied on to cause Game Over, so `BOSSES_ARENAKEEP_QUIT` is a pad recipe: `|` between
pictured steps, `;` between pad lines within a step, like `BOSSES_ROOM_STEPS`. The default recipe is `tap ESC;wait 2500|tap
UP;wait 800|tap ENTER;wait 2500|tap ENTER;wait 3000` (pause, select the last Quit or Retire entry, choose, confirm). Unknown:
the actual menu entries, focus and confirmation; the default is a first guess, not a verified replay exit. Each step records
the keys, the pad result, the UI and a picture in `map[CODE].arenakeep.quit.room_steps`; replace the recipe from those
pictures if it selects something else. The smoke stops further recipe input when loading or the settled room appears. It
follows Resume Game and room cutscenes without an unconditional Game Over ENTER, and requires `PrivateRoom+StayPrivateRoom`
with no setup, load, pause, cutscene or BossBattle flag before the post-replay reads or the restore.

`python3 -B kit/bosses_smoke.py TAG --dry` with the same environment shows the route without games. Routes
(`BOSSES_ARENAKEEP_ROUTE`):

| Route | What it does |
|---|---|
| `room` (default) | Quit to the private room. Non-release holds keep the old Game Over room and load routes, `BOSSES_GAMEOVER_DOWNS_<CODE>`, `BOSSES_LOAD_ROW` and `BOSSES_ARENAKEEP_WAIT` (300 s, used only for Game Over). `arenarestore` is world-only with the `roomexit` command, so a restore in the room is refused by such a mod |
| `load` | For a released boss, override `BOSSES_ARENAKEEP_QUIT` with a pause-menu Load recipe to an open-world save; the default Quit or Retire recipe returns to the room and fails the world gate. The world restore and the far-fight experiment follow only a verified world destination |
| `roomexit` | The mod's gated lab command `roomexit` (the game's own private-room exit) |
| `storyload` | A world save is loaded with the arena held, instead of leaving the room through `roomexit` (which lands the porter barefoot) |

**The `roomexit` route.** Same keep, release and replay end as the room route; then these named steps
(`map[CODE].arenakeep.steps`, `roomexit-*`, each with its log lines, UI line and picture; the order and results are in
`route_steps`):

| Step | Requires |
|---|---|
| `roomexit-room-settled` | `PrivateRoom+StayPrivateRoom`, no menu or figures page, twice in a row, and the watcher's last `REPLAY boss replay runs 0 ... private room 1` |
| `roomexit-request` | `roomexit` answered `ROOMEXIT accepted: native listener scheduled state 2`; asked again at most `BOSSES_ROOMEXIT_TRIES` (3) times and only after a refusal the mod made before writing anything |
| `roomexit-world` | `UI state: gameplay ... world=1` without the room flags, twice in a row, within `BOSSES_ROOMEXIT_WAIT` (240) s; alive |
| `roomexit-fact12-zero` | The watcher's last line: runs 0, BossBattle 0, GameOver 0, private room 0 |
| `roomexit-restore` | `arenarestore` |
| `roomexit-holds` | `catcherkept` until the body link is loaded (90 s); holds the same objects |
| `roomexit-catcherfar` | `catcherfar` 40 m east of the porter, type T, no S; requires `SPAWN catcherfar recreated boss` and `SPAWN far catcher fight started` |
| `roomexit-observe` | `BOSSES_ROOMEXIT_OBSERVE` (60) s: alive and no fault record are required; boss life, movement and porter damage are soft `findings` |
| `roomexit-end` | `catcherat_end 101`, no active catcher, `catcherfar_drop 0` |

Then the usual `drop` (`arenadrop`, `catcherfar_drop 1`). A failed stage stops the route (`route_failed`, `blocked` and
`log_tail`, the last 60 SPAWN, ROOM, JOB, FIGHT and REPLAY lines); the drops and the standard ending still run, and once
`catcherfar` was sent its end always does. The run's require is `arenakeep_roomexit` (`roomexit_route[CODE]`).
`BOSSES_ROOMEXIT_SETTLE` is an optional pad script sent once before the settled-room wait (a key that closes the figures
view, if a run shows one is needed).

```sh
BOSSES_MAP=1 BOSSES_MAP_CODES=33,42 BOSSES_ARENAKEEP=1 BOSSES_ARENAKEEP_FORCE=1 BOSSES_ARENAKEEP_ROUTE=roomexit \
  dskit smoke bosses TAG
```

**What the `arenakeep` report holds** (`map[CODE].arenakeep`; each observation has a UI line and a picture in `steps`):

| Step or fields | What the run shows |
|---|---|
| `hold`, `hold_ready`, `release_verified`, `release_lines` | Keep names the boss's resource; release verifies unit live 0; the ready receipt follows |
| `data.arena`, `kept_arena` | Three held data objects; no retained live actor. The body link is read from the kept resource |
| `quit.room_steps`, `destination_ready`, `room_state` | Pause's actual Quit or Retire and confirmation, a load, then the settled private room; no Game Over dependency |
| `snapshots.room`, `data.room`, then `room_late` after 30 s | Scene, collection and body object still the same (`objects_same`); `body_links_loaded` records whether the stream link survived (false is an observation, not a failure) |
| `restore`, `snapshots.restored`, `data.restored`, then `restored_late` after 20 s | The territory is listed again with its held scene, the catcher unit remade, the body link re-streamed; no boss actor is needed in the room |
| `drop`, `kept_after`, `alive` | `arenadrop`, then `catcherfar_drop 1`; no refusal, zero kept, game alive. Cleanup also runs after blocked routes |

**The `storyload` route.** The titan's fight in the open world with the porter in his normal field state, by loading a WORLD
save with the arena held. Set `BOSSES_MAP=1 BOSSES_ARENAKEEP=1 BOSSES_ARENAKEEP_FORCE=1 BOSSES_ARENAKEEP_ROUTE=storyload`
(one copy; game offsets in `mod/game_offsets.md`, "A held arena across a save load").

- The slot is seeded with the room save and `BOSSES_STORYLOAD_SAVE` (`savebase.py SLOT full --only ROOM,WORLD`; default
  `manualsave0` of the `full` baseline). That save is the `ep3-28h` baseline of the jobs, jobconvoy, spawnfar and spawnprobe
  smokes: the distribution centre south of Lake Knot City, the porter at 1052.25,410.97,143.63. It is older than the room
  save, so the launch still continues into the room.
- `BOSSES_STORYLOAD_VIA`: `title` (default: at the title screen the quit reaches anyway, row `BOSSES_STORYLOAD_TITLE_ROW` is
  Load Game; the list is sorted by date, newest first, and the saves the run writes are newer than any seeded one, so the
  world save's row is counted from the list's END: UP wraps to the last row, once more per seeded save older than it, by the
  saves' header dates; `BOSSES_STORYLOAD_LIST` overrides; ENTER, then the confirm; each step is pictured), `room`
  (`roomload N` from the settled room), `world` (`roomexit`, then `puppet.story load N`). A landing in the room after `title`
  goes on as `room`; a `roomload` the game does not take goes on as `world`.
- After the pick, a title screen again means the game refused the save: the text is "Save data is corrupted, and cannot be
  loaded." over the loading screen (pictured as `-title-loading`; ENTER is its OK). `storyload-landed` fails with that reason
  and no other row is tried.
- Then `storyload-standing` (the ground check against the save's known place, `BOSSES_STORYLOAD_NEAR`: another save's world
  fails here), `storyload-ground` (`puppet.ride goto` `BOSSES_STORYLOAD_AT`, default the open ground 1145,295,165, and the
  ground check), `storyload-holds` (`catcherkept` before anything is listed), and the room-exit route's stages from
  `arenarestore` on (the fight 40 m east of him), with `catcherat_end 107`. Pass adds `arenakeep_storyload`.
- **The ground check** (`porter_ground`, both world routes, after every load or goto): `muleat 1` every 4 s until two reads
  agree (six at most), then the porter must be near the asked place on the map (`BOSSES_GROUND_RADIUS` 15 m for a goto, 60 m
  for a save's place) and within `BOSSES_GROUND_TOL` (30) m of the asked height. The smokes' gotos land 12 to 16 m below
  the asked height; a porter that hangs hundreds of metres above it stands still. A goto that fails is made once more after
  `BOSSES_GROUND_WAIT` (20) s; `BOSSES_GROUND_HOP_M` goes in legs. A hanging porter fails the step with the reason.

**The far-fight watch** (roomexit and storyload routes, stage `roomexit-observe`; needs the mod's `bossstate`).

- `bossstate` is asked once after `catcherfar`. An older mod does not answer: the watch runs as before and
  `arenakeep.bossstate.supported` is false. Then `bossstate` at each sample, `bosshit BOSSES_FAR_HIT` (5; 0 none) after the
  watch with the life read again, and with `BOSSES_FAR_KILL=1` `bosshit BOSSES_FAR_KILL_HIT` (25) down to the mod's floor
  (its writer never writes zero), `BOSSES_FAR_KILL_WAIT` (30) s watched, `catcherat_end` only while a fight is still active.
- A fight the game itself ended (the whale: `catcherat_end before: 0 record(s), 0 active`, the release refused, the game on
  its own Game Over screen and `bossstate` refused for an unsettled world) is `ended_by_the_game` in `roomexit-end`: no
  release is required, the stage holds when the drops do, and `kill_ends_fight` is true (`kill_game_over` says the UI line
  had GameOver). A record still active after the kill sequence makes `kill_ends_fight` false (the titan alive at the floor,
  released by the route).
- `BOSSES_FAR_NEAR_M=N` moves the porter to N m from the boss's actor after the first sample (default 0).
- Findings (`arenakeep.findings`): `boss_moved_m` (the actor transform), `ai_fields_changed`, `damage_registers`,
  `porter_hurt`, `kill_ends_fight`. Only a crash or a fault record fails.

## Saves that the game refuses

A re-signed checkpoint that the game reports as "Save data is corrupted" has damaged last bytes. `dsresign.xor` of the kit
before 2026-11-24 gave a file's last n%8 bytes the first half of the 16-byte key whatever came before them; the checkpoints
the game wrote itself show that the key simply repeats to the last byte. Checkpoints re-signed with the old code can carry
the damage.

- `python3 kit/dsresign.py check FILE..` says which re-signed checkpoints the game will take.
- `python3 kit/dsresign.py repair BASELINE_DIR [--originals DIR] [--out DIR]` writes a whole set into a NEW folder
  (`BASELINE_DIR.repaired`): whole files are copied, damaged ones are rebuilt from `--originals` when that has them, else by
  undoing the old mistake in the last 7 bytes (taken only when the body ends in its 6-byte period again). `REPAIR.json`
  lists every byte changed and nothing else is touched. No repaired file is known to have been loaded by the game: try one
  with `dskit savebase.py s0 BASELINE.repaired --only SAVE` first.
- The `bosses` smoke refuses a damaged `BOSSES_STORYLOAD_SAVE` before any launch (`BOSSES_SAVE_CHECK=0` asks anyway).

## Weapon wheel

- `key 1 700` opens the wheel. `key 1 900 mouse DX DY` pushes quickly toward the item. `key 1+LMB 250 mouse DX DY` equips;
  releasing alone does not. E drops the hovered item.
- The anti-BT handgun on the Episode 3 baseline: `mouse 3000 2400`.
- Page 2 (grenades): `wheel 1 300 1` while the wheel is open (pad `wheel N MS [KEYS]`; the proxy and the mod are both needed).
- Aim `key RMB`, charge `key RMB+LMB 1300`, Q scans.

## Floating carriers

- Get one in the game: Fabricate Equipment, Vehicles and Bots, Floating Carrier, then the locker's Offload. Or use the lab
  commands: `puppet.cargo cart N` (a cart N m east of the porter), `cartmove N`, `cartdel ID`, `tocart N` (the top N back
  cases onto the nearest attached cart).
- Attach: stand 2 m from the cart facing it and `tap F 150`. Holding F opens the terminal when one is near.
- In carrier records, type 2 is a cart and bit 0 of the flags is attached.
- At Lake Knot, (1046,411) is behind a wall; (1064,409) is open floor east of the terminal.
