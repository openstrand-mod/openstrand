# dskit: probes, the live matrix, terminals and placement

For mod developers: how `dskit probe` works, what each probe reads, the live matrix, the smokes for group play and the
strand server, and exact-placement recipes for terminals and orders. Part of the dskit documentation (index:
[README](../README.md#probes)). Paths are relative to `tools/dskit`. Many probes on one kept game: see
[Warm probes](warm-and-fast.md#warm-probes).

- [How a probe runs](#how-a-probe-runs)
- [The probes](#the-probes)
- [showcase](#showcase)
- [census](#census)
- [huntertar](#huntertar)
- [The live matrix](#the-live-matrix)
- [The deploy guard](#the-deploy-guard)
- [Group play and server smokes](#group-play-and-server-smokes)
- [Terminals, orders and exact placement](#terminals-orders-and-exact-placement)
- [Traps](#traps)

## How a probe runs

`dskit probe NAME TAG [--steps a,b,c]` runs `kit/probe_NAME.py` under the live lock like `smoke` does. The probes are `ui
labcmd showcase census matrix huntertar strandfly`. `dskit probe NAME --list` prints the steps; `--dry` prints every `ds.py` invocation and the
config JSON without launching anything.

A probe is not a regression. It automates the one-copy steps of a feature's live checklist: the reads before anything that
writes, each new native call once and alone, and a record of what the mod logged. `probekit.py` is the shared runner:

- s0's baseline, the probe's config keys, the launch and `AUTO in game`;
- `tap C` twice before every step (an idle porter sits down; see [Traps](#traps));
- each lab command read from the log offset taken right before it, and the crash record after it;
- the regressions' own ending: stop by identity, `mod.json` back, saves compared, both slots verified, s0 on `ep1`.

The report and the log:

- `<evidence>/probe-TAG-NAME.json` is written after every record, so a killed run keeps what it had; progress goes to
  `probe-TAG-NAME.log`. The run's tag for `ds.py` is `TAG-NAME` (pictures `TAG-NAME-*.png`).
- A record has `step`, `what`, `command`, `lines` (the log lines, verbatim), `verdict`, `native` and `faults`. A verdict is
  `ok`, `unexpected`, `no line`, or `skipped` (a precondition was not met and nothing was sent).
- `stopped` says why a run ended early. Exit 0 only when the run reached its end and the ending checks held.
- A probe stops at the first fault record, `STALL` line, dead game or native call that did not answer `ok`. A read that
  shows something other than the checklist expects is `unexpected` and the run goes on: that line is the finding.
- A tag for a hand-run tool must be one no regression prefix can make. A regression's tag is PREFIX+TAG, so a probe whose own
  tag equals such a combination reads the old run's log (an `AUTO in game` of a game that was never started).

## The probes

- **`ui`** (`ep3-28h`, no extra keys): the UI state lines from the title on, `state`, `dump`, ESC, `waitui` met and failed,
  cargo, cuff links, the weapon wheel, and the Lake Knot terminal with a dump before and after one DOWN. Test:
  `tests/test_kit.py`.
- **`labcmd`**: sends the `LABCMD` lines (for example `spawn mule 2 1160 300;sleep 20`) through the mod's lab commands. A
  line is `VERB ARG..` to `puppet.cargo`, `FILE.VERB ARG..`, `ride goto X Y Z`, `pad A|B`, `sleep S` or `shot NAME`
  (`probekit.lab_line`). The only probe with a warm mode, because the others' steps assume a fresh load.
  `probekit.crowd(N)` puts the mod's lab crowd beside the porter (`LABCMD_CROWD`).
- **`showcase`**: one scene of every boss and enemy kind, with stand-ins around it. See [showcase](#showcase).
- **`census`**: the game's unit census at several stops. See [census](#census).
- **`strandfly`**: Strandbox from the air by the player's own buttons: F6 out of the body, checkpoints placed, one dragged and taken back, an area, back to Sam.
- **`huntertar`**: read-only A5 observation of nonempty hunter tar and crowd records during a natural BT hunt/grab. See [huntertar](#huntertar).
- **`matrix`**: every row of the matrix files in one launch. See [The live matrix](#the-live-matrix).

## showcase

`dskit probe showcase TAG` is a scene for looking at, not a regression. It runs on `ep3-28h` in group play on its own
`openstrand-server` (ports 47965 and 47966), with one scene of every boss and enemy kind the spawn registry places and 30
Sams around them. The probe's docstring has every number.

**Spawning.** Each group goes through the mod's lab line `spawn KIND N X Y Z BEHAVIOUR spread S`. The kinds table is the
mod's `spawnkinds.h`, read from the deployed checkout: an unknown or refused kind, a count over its ceiling or a behaviour it
does not take stops the probe before the launch. `spawned` is read every 3 s until the group is alive, refused or gone. The
wait per family is boss 150 s, human and MULE 90, BT 60 (`SHOWCASE_GROUP_WAIT` overrides). A refused group is logged and the
next is sent; `despawn all` runs in the cleanup.

**Lineup.** `SHOWCASE_LINEUP` (or `SHOWCASE_BOSSES`), `KIND:N[:behaviour][:spread]`, default
`titan:3:hold,whale:1:hold,octopus:1:hold?,quad:1:hold?,higgs:1,cliff:1,soldier:3,soldier_ww2:3,soldier_vn:2,soldier_afg:2,mule:4,demens:3,gazer:8,jellyfish:5,tank:1,launcher:1,plane_ww1:1,plane_ww2:1`.
`hold?` means hold where the mod's kinds table takes it, else roam, and roam again if the mod refuses the hold. The ghost and
hands are added only when asked: the ghost's grab ends at once under godmode, and hands need a gazer already hunting.

**Layout** around C (`SHOWCASE_CENTRE`, 1215 295; `SHOWCASE_SEED`):

- Big bodies (bosses, machines, Higgs, Cliff) are placed one by one, each with its own place. Crowds (soldiers, MULEs,
  Demens, gazers, jellyfish) are one group at 6 m spread.
- Spacing per kind (`SHOWCASE_FOOTPRINT KIND:m,...`, patterns allowed; the spread in `spawnkinds.h` is the fight's radius,
  not the body's): whale 35, titan 22, octopus 25, quad 18, plane_* 15, tank 10, launcher and guns 8, Higgs and Cliff 6,
  soldier, MULE and Demens groups 8, gazer and jellyfish groups 10. Two groups are at least the sum plus 2 m apart.
- The BT groups are packed under one BT area (`SHOWCASE_BTAREA`: the registry's `spawn btarea`, the lab line `btarea` if
  that is refused). Everything is packed largest first (32 seeded tries), turned so the whale is beyond C from the porter
  (east), the BT area around +y, the machines near the porter (210 degrees), people and MULEs leaning to their side, the
  enclosing circle centred on C: about 92 m for the default lineup (the bodies' areas alone make about 75).
- The porter and `SHOWCASE_SAMS` (29) stand-ins stand on a sporadic ring 15 m wide from `SHOWCASE_RING` (default the scene's
  radius plus 4 m, about 96 m; refused when it is not 4 m clear of the scene), all facing C. `coop-swarm` turns a `--count 1`
  player only by walking, so each gets a 4 m circle and a replay walk. They carry gear and 2 to 5 cases and a gun
  (`SHOWCASE_GEAR`, `SHOWCASE_WEAPON` hand, holster or off). There are no name tags over them (`SHOWCASE_TAGS=1` sets
  `partner_tag` in `mod.json`).
- `scenefog off` is sent once the first boss is alive and after the last group, which clears the fights' fog and rain
  (`SHOWCASE_FOG=on` keeps them).

**Ground.** Every point's height comes from the mod's `groundz X1 Y1;X2 Y2..` in batches (no goto; cached points are not
asked; the porter's one goto is to their ring point). A mod that does not answer `groundz` gets the drop survey: C, every ring
spot, every group's point, the BT area and the viewpoints are surveyed with one `puppet.ride goto` each, asked
`SHOWCASE_SURVEY_LIFT` (25) m above their first height so they drop onto the ground; a lifted goto sends them back at the lifted
height. Heights are cached per world save and map area in `<state>/showcase-ground.json` (`SHOWCASE_SURVEY`: cache, full,
off). A stand-in's spot more than `SHOWCASE_RISE` (10) m off C's ground, or where they slid, is redrawn, then moved beside a
good one, else left out (`ground_dropped`).

**Order.** Survey, the porter on their ring point, the stand-ins (they walk while the groups spawn), `godmode on`
(`SHOWCASE_GODMODE`, default on; also `lab_godmode`), the BT area, the groups. Then pictures (behind the porter, Photo Mode
pulled back and up, then from each `SHOWCASE_VIEWS` point outside the ring, default 60 and 300 degrees), the frame rate, and a
`[summary]` line per group (alive k of N, refused: why, gone: why). Then the hold (`SHOWCASE_HOLD`, default 3600 s, 0 none):
`puppet.ride off`, `spawned` each minute, until the time is up or `<evidence>/showcase-TAG.stop` exists (printed); then the
cleanup. dskit's limit for this probe is `SHOWCASE_HOLD` plus 5400 s.

From the ground step on, VITALS dead, UI PlayerDied, KnotSpace or GameOver, or a refused goto stops the run
(`porter_died`). A refused goto is not a death (Photo Mode can still be open): it is tried once more, then that place is
skipped. After Photo Mode off, the UI page is read until it is not Photo Mode's (F8 again, then Esc).

**Speed** (about 11 min from launch to the pictures). `godmode on`, the BT area and every group's `spawn` line go out at once
at the end of the ground step; a refused hold, asked with `hold?` or implied by no behaviour, is sent again at once as roam
(the human kinds hold once the mod takes it). The stand-ins start while the mod loads them, then one `spawned` every 2 s
serves all the groups. There are no fixed waits: the porter's goto and place are read until they stand, and frame rates are
marks read later (`[fps] ...`). Each step logs `[timing] STEP S s`, and before the hold `[timing] launch .., ground ..,
crowd .., spawns .., pictures .., total ..` (report `timing`). `SHOWCASE_PICTURES=0` goes straight from the spawns to the
hold.

Report keys: `layout`, `ground`, `ground_groups`, `crowd`, `btarea`, `groups`, `summary`, `pictures`, `fps`, `godmode`, `hold`,
`released`. `showcase_keep.py` holds the story-replay route that earlier versions used for soldiers and Higgs; the probe no
longer uses it. Test: `tests/test_showcase_keep.py`.

## census

`dskit probe census TAG` reads which units the game has loaded. It is read-only apart from the BT area's rain. At each stop
it takes the mod's `unitcensus json lines=2000` (how long each took to answer is recorded) and the process read
`spawners_read.py --json`, stored keyed by stop (`census`, and a compact `summary`: classes with units and live counts,
MuleTypes, Locations, territories, scene UUIDs). Stops (`CENSUS_STOPS`, default all, run in this order):

| Stop | What it does |
|---|---|
| `replays` | `CENSUS_CODES` (default 287-298). From the room save's facility, the bosses smoke's map route through `showcase_keep.py`'s namespace, codes 290 and 292 first. Once the fight is controllable, `humanscene higgs` (290) or `humanscene soldier`, then `humanscene cliff` (292), before anything else (output kept whole, by kind in `humanscenes`). Then the census, `arenascene` for each territory scene UUID it names, and out through the pause menu and the title's Load Game of the room save (after a Game Over, its Load). After the last code, the world save `manualsave0` |
| `open` | 1145 295 165 |
| `camp` | 1370 216 150, `muleat 12` |
| `demens` | No camp known: skipped unless `CENSUS_DEMENS_AT` is set |
| `bt` | 668 252 175, `rain 900`, `bt.py` until an area is active, the census, `arenascene` of the territory scene UUIDs the census names (or `CENSUS_BT_SCENE`) |

A replay that does not start, or a way out that lands elsewhere, is recorded and the copy is launched again (`TAG-census-rN`,
`CENSUS_RELAUNCHES` 3). The whole probe takes about 70 minutes (dskit's limit is 6600 s). `CENSUS_ONLY_HUMANS=1` runs replays
290 and 292 and the open ground only (about 16 minutes). `CENSUS_ONLY_CLIFF=1` runs replay 292 (code 36) alone with its two
`humanscene` reads and the census, then stops the copy (about 9 minutes). The probe's docstring has every option. Test:
`tests/test_probe_census.py`.

## huntertar

`dskit probe huntertar TAG` observes nonempty hunter tar (`HunterManager+0xc0/+0xd0`) and crowd (`HunterManager+0x50/+0x58`)
records on one disposable copy (`s0`, `ep3-28h`) during a natural BT hunt and grab. It reuses the existing BT grab scenario
(BT area `668 252 175`, timed non-saved `rain 900`, `bt.py` active-area and `lod 2` gazer poll, `walkto.py` into gazers) and
runs strictly read-only A5 sampling with no `force`, `hide`, `godmode`, `huntnear` or new memory offsets.

- **Config and safety**: adds only `game_thread`, `puppet_probe` and `virtual_pad`, clears `lab_godmode`,
  `group_gazer_authority`, `group_pull_free` and `group_rescue`, keeps the lab proxy's enforced network policy (`enforce`,
  offline, no `online_server`), and finishes with `probekit`'s standard save comparison, slot verification, clean `mod.json`
  restore and `ep1` restore.
- **Steps (`--steps area,baseline,hunt`)**:
  - `area`: `puppet.ride goto 668 252 175`, `rain 900`, poll `bt.py` up to `HUNTERTAR_BT_WAIT` (90 s) for active areas and
    `lod 2` gazers.
  - `baseline`: read-only pre-hunt `huntertar`, `btprobe list` and `bt.py` in the active BT area.
  - `hunt`: arms read-only `handswatch on`, walks into `lod 2` gazers (`walkto.py`, bounded by `HUNTERTAR_MAX_WALKS` 12 and
    `HUNTERTAR_CATCH_SECONDS` 600 s), and on the pinned transitions `HANDSWATCH state: ... attached 0x[1-9a-f]+` (`H+0x140 != 0`)
    or `VITALS known=1 dead=0 caught=1` stops the walker, holds the porter idle (`pad wait 1000`), burst-samples `huntertar`
    (`HUNTERTAR_BURST_SAMPLES` 3 every `HUNTERTAR_BURST_PERIOD` 2 s, firing immediately on a subsequent `caught=1` edge),
    takes `btprobe list` (`kind=hands` + `DSHunterCrowdComponent` + gazer rows), dumps `activeArea - 0x20` via read-only
    `group_play_read.py entitydump` (the component table; `entity` is pose-only) to cross-check `HUNTERTAR crowd comp`
    against Decima RTTI component classes, waits up to `HUNTERTAR_POST_WAIT` (60 s) for native release, takes a post-hunt
    teardown snapshot (`huntertar`, `btprobe list`, optional `unitcensus json lines=2000`), and disarms `handswatch off`.
- **Crowd fields**: each `HUNTERTAR crowd` row reports the pinned widths from `mod/bt_layout.h`: `vtable`/`class`
  prove the component is `DSHunterCrowdComponent` (base + `0x3da7f58`); `target` is the start
  request's `u32` actor id and `actorbits` is the game's own `(id & 0x1fe000) != 0` test (`0` means no target; `noactor`
  separately says whether it is `0x1fffff`); `kind` is the **one-byte** `DSHunterManagerResource` selector (`0` normal,
  `1` blocker, `2` gold, `3` catcher, `4` hideo) with `kindname`; `state` is `+0x108`; `flag` is `+0x151`. The old 32-bit
  read at `+0x150` also included uninitialised `+0x153`, which is where a live `0x41000000` came from, not a float kind.
  `tarpos/tarradius/tarheight` are the crowd's own `TarRecord` at `+0x288`, the record the game appends to the manager
  tar list; it is unlinked only by the component's `OnMsgPrepareForRemoval`, so a tar row can still be present right
  after the crowd is released.
- **Report**: `<evidence>/probe-TAG-huntertar.json` stores `huntertar` (raw parsed snapshots, `btprobe` batches, `entity_dumps`,
  walks) and `huntertar_summary` (`transitions_seen`, `nonempty_tar_observed`, `nonempty_crowd_observed`, `peak_tar_count`,
  `peak_crowd_count`, `crowd_class_matches`, `tar_owners`, `after_tar_rows`, `refusals`, `unknowns`). `tar_owners` /
  `after_tar_rows` tag each manager tar row with the crowd `comp` whose own `TarRecord +0x288` it matches. A crowd kind
  outside `0..4`, an unproven crowd class, or a line whose actor flags disagree with the mask is recorded in `unknowns`.
- **Launch and dry check**:
  ```sh
  dskit probe huntertar TAG --dry     # game-free plan check (no launch, no writes)
  dskit probe huntertar TAG           # live one-copy observation on s0
  ```
- Test: `tests/test_probe_huntertar.py`.

## The live matrix

`DS_MOD=<mod checkout> dskit probe matrix TAG` runs every row of the matrix files in one launch of s0 and prints a green and
red table at the end: one line a row, also `<evidence>/matrix-TAG.{txt,md,json}`, so nobody reads raw log lines. The mod
repository's `docs/design/strandbox-dream.json` has rows of the same shape and runs too: `MATRIX_FILE=matrix/strandbox.json,dream`.

A row is `{id, setup, wait_s, asserts: [{read, expect}], cleanup}`. Before each row `mreset` gives back every registry group and waits until the
world is clean. The reads are the mod's state lines (`mstate all`, `spawnmembers tag K`, `porterstate`; the mod's `mstate.h`),
other state reads (`spawned`, `bossstate`, `groundz`, ..) and `status:PATH`.

- Verdicts: PASS, FAIL, ERROR, SKIP, NOT RUN. Only a crash stops the run.
- Options: `MATRIX_ONLY=regex`, `MATRIX_FILE`, `MATRIX_AT`, `MATRIX_GODMODE`, `MATRIX_BASELINE`, `MATRIX_READS`,
  `MATRIX_READ_S`, `MATRIX_RESET_S`, `MATRIX_GRACE_S`. `MATRIX_TIME_SCALE` multiplies every wait (the row's `wait_s`, `sleep S`
  lines, the reset, read and grace waits, the row limit, the goto's 3 s) and the asserts marked `"scale": true` (the
  preload's `world.preload_ms<=20000`), for a slower PC. The grammars are in `matrix.py` and `probe_matrix.py`.
- The engine (`matrix.Matrix`) takes any game object with `send`, `text`, `alive`, `faults`, `status`, `job_exists`, `sleep`
  and `now`, so a warm session can run the rows without a launch.
- Tests: `tests/test_probe_matrix.py` (a fake game, mutants).

**Faster runs.** `dskit probe matrix TAG --keep` leaves s0 up as a warm probe session after the rows. `dskit probe matrix
TAG2 --warm` then runs the rows on that game: `despawn all` first, then each row's `mreset`, no launch and no ending, which
saves about 4 minutes a run. `dskit warm down` ends it with the save compare and the verifies. A row starts without the goto
back to the anchor (and its 3 s) when the row before used no `puppet.ride` and `porterstate` has the porter within 3 m; the
table's `anchor` column says `kept (D m)`, `goto` or `the row goes`. When `porterstate` gives no answer, every row gets a
goto. The mod log is read by appended bytes, and lab command files are written directly (no `ds.py` start, about 0.1 s a
command); `MATRIX_CMD_VIA_DS=1` takes the old way. Every crash check (smokes, probe endings, reload) reads only this run's
crash logs by name (`crashlog.py`: this process's run files, every launch of the run), never a scan of `crash-*.log`.
Tests: `tests/test_crashlog.py`, `tests/test_probe_matrix.py` (Anchor, Tail, DirectSend), `tests/test_warmprobes.py`
(MatrixWarm).

## The deploy guard

Every probe that launches s0 runs on the mod and proxy that are deployed in s0, so a stale deploy makes every new row fail
for nothing. `dskit probe NAME TAG` (cold or `--keep`) therefore builds first (before the live lock; skipped when nothing
changed), then `deployguard.py` compares s0's `mod.dll` and proxy with the checkout's build (the hashes `dskit status` prints
as `slot s0 mod ..` and `built mod ..`). When they differ it deploys first (`dskit deploy TAG-NAME-guard`, one line saying
so, checked again after), because the deploy is cheap and already under the probe's lock.

- `DSKIT_PROBE_DEPLOY=refuse` refuses instead: exit 2, the exact `DS_MOD=.. dskit deploy ..` command printed, nothing changed.
- `DSKIT_PROBE_DEPLOY=asis` runs what is deployed on purpose (said and recorded).
- A checkout with uncommitted changes gets one line (`DS_MOD has N uncommitted change(s)`).
- `--warm` probes never deploy (the game runs) and only warn when s0 differs.
- The record is the probe report's `build` and the matrix table's head (`mod HASH = the checkout's build, deployed first
  (COMMIT, N uncommitted)`).

Test: `tests/test_deployguard.py` (fake slots, mutants).

## Group play and server smokes

These smokes cover group play over the checkout's own server with no second program. Each starts the checkout's
`openstrand-server.exe` on loopback. The tag prefixes are in the `SMOKE` table of `kit/dskit`. Setups for the group feature
smokes are in [group-smokes.md](group-smokes.md).

- **`group`** (two copies and 12 stand-ins, about 6 minutes). The relay runs on loopback; s0 and s1 get group configs (player
  ids 101 and 102; s1 records the animation it sends). Both must be told the other is near, show them and draw their name; s1
  walks. Then `coop-swarm.exe --replay --with-animation` (`GROUP_SWARM`, default 12) replays s1's walk around s0, which must
  show all of them, and the stand-ins must receive s0's animation. `GROUP_MODE=broadcast` is the default and the only mode:
  the mod refuses `relay_mode pairs`. Trap: the presence log's last line can be an animation row with no `local`; read the
  last line that has one. Test: `tests/test_group_smoke.py`.
- **`broadcast`** (`group` with `GROUP_MODE=broadcast`). It is configured like the launcher's group play (`others_gear`,
  `others_carry` 4). Each game must show the other's gear and cases. A parked body, and one hidden for a quiet player (s1
  paused 5 s), must have none of their own parts visible (`children.py` flags). Both copies get `relay_mode` `broadcast`,
  the stand-ins run `coop-swarm --mode broadcast` (they hear all 13, not only s0), and both games' last `RELAY broadcast` line
  must count nothing malformed. The report keeps the swarm's `SWARM traffic` line (per stand-in and second). Measured
  datagram counts for 13 players, over one scenario: the former pairs mode had s0 send 10,761 and receive 12,416; broadcast
  1,092 and 3,080.
- **`launchergroup`** (about 4 minutes). The real launcher writes group configs (`--dev-direct --dev-start --prepare-only`,
  s0 `--group-host`, s1 `--group-join 127.0.0.1:49100`, key from `--dev-session`). The test starts `openstrand-server` with
  the launcher's group-host command line, bound to loopback. Both copies must meet through the relay (shown and labelled) and
  sign in to the shared world as two players. The server starts before the launchers: a joiner's launcher reads the server's
  rules first and refuses (exit 3) a server it cannot reach. Needs `DS_MOD` when run by hand outside `dskit`. Its evidence
  names the porter's real Steam account id (the shared world's player key): do not publish it.
- **`mainserver`** (about 5 minutes). One copy on a server open to everyone (the rules of `deploy/vps/install.sh --open yes`, on
  loopback), with the config the launcher writes for **Play online** (`--play-online --main-server`). Only `auto_continue` is added, so
  what depends on the debug menu, test mode or the scripted pad fails here. **F6**, **P**, a name, published, the link on the clipboard, **F11**, all with
  real key presses: the game has to stay in front. Then the job is played, and its trike has to be the same one eight seconds later. The settings the launcher
  wrote are kept for `DSKIT_PLAYER=1`, with which any other smoke runs with all that a player has switched on. `MAINSERVER_PARTS=meet`: both copies, as two players with keys of their own; s0 finds the
  other under **Who is here**, goes to them 900 m away, and goes back (the lab's lines are on in this one). `MAINSERVER_PARTS=strangers`: the same two
  side by side, one named in Cyrillic and Chinese, the other's mod in German: a ready line of the quick chat both ways, one silences and reports the
  other, the server's owner reads the report on the command line and closes it.
- **`linked`** (about 5 minutes). Two copies, each on its own `openstrand-server` ("north" for s0, "south" for s1), the
  servers linked with `--link-presence yes`, both games in broadcast mode pointed only at their own server. Each must show the
  other with their server in the name (the mod logs the name's length: 21 and 17 bytes), and stopping south must drop s1 from
  s0. Observed: the link carries about 1.1 kB/s each way, and the drop comes after 8.6 s.
- **`fight`** (about 5 minutes): fights with visitors over the broadcast relay. s0 (`host_fights`) and s1 (`join_fights`) are
  in group configs at the BT area 668,252, each making rain (`FIGHT_RAIN=owner`: only s0). s0 summons the catcher, s1 must
  join and show a copy, damage must cross both ways (both at 35 %), and s0's cleared fight must end s1's copy; s1's cleared
  spheres stay 0.
- **`strand`** (about 6 minutes): the strand server with one copy. s0 on the Episode 3 baseline is signed in with
  `build_received` and `offer_strand`. Another player's 30 m bridge (1030,490) and a rain shelter on the ground (1168,560,
  height 198.16) must be Activated at once and a minute later, and at least 20 of the save's own structures must reach the
  server under the porter, none refused. A served object's height must be the ground's there: the presence log's `local.y` is
  the height (shelters served at a guessed height were under the ground, and the game's floor check removed them).
- **`collection`** (about 5 minutes): needs a checkout with the collection calls. Two servers; a collection of a 30 m bridge
  and a rain shelter is made on A, imported by s0's own player at the original place on B; s0 signs in to B with
  `build_received`. The game puts both imports in its own list (third) as Fail (state 4) and keeps them: the game never builds
  an own object its save lacks (`mod/game_offsets.md` says so too). They are not deleted and no copy is uploaded. The server therefore
  keeps the importer as the owner of imported objects and gives them a collection-builder creator.
- **`extramod`** (one copy): a valid `extra-modules.txt` starts and is audited; a bad one ends the game at start.
- **`strand_probe.py TAG [COUNT]`** is research, not a regression; run it by hand with `DS_MOD`. One copy on the Episode 3
  baseline signed in to `openstrand-server`; a builder "Bea · North" serves COUNT cairns in area 226 (`SPACING` metres between
  them, default 4; `LADDER=1` serves one game-made ladder). It records listed and Activated counts, pictures by the first
  object before and after a scan, and what the game does when the builder deletes it. Findings: the game asks a count per kind
  (cairns 5: with 40 served on a 4 m grid, 5 were handed out, 1 Activated and 4 Fail); a deleted Activated cairn stayed 90 s;
  area 226 never asks for ladders; with 5 cairns 20 m or 40 m apart, 4 are Activated; with spread 8 and picks from a 4 m
  grid, 1.

## Terminals, orders and exact placement

- `puppet.ride place X Y Z HEADING` puts the porter exactly there (indoors too); `goto` snaps to the terrain. The Lake Knot
  terminal: `place 1054.34 411.51 143.63 180`. The Engineer's: `goto 2185 1189 180` (loads the area), then `place 2192.84
  1189.81 177.69 0`. `key F 2000` opens a terminal; holds of ENTER (1.5 s) confirm.
- Heading 270 faces -y.
- Two copies on the same save push each other off the spawn spot: move one away first.
- A case of a shared order, put down by the taker, made in the partner's game, picked up there (the taker's copy goes) and
  handed in at the Engineer's, delivers the unit in both games and the handed-in case is not made again. The recipes:
  - Put a case down without the cargo menu: `key LMB+RMB 5000`, and 3 s later `puppet.cargo hand 7`. It drops when the grip ends.
  - Pick a case up: `puppet.ride place X Y+0.9 Z 270`, then `tap E 200`, then walk a step; a pick-up is reported once the
    porter walks on.
  - A partial hand-in uses keys at the Engineer's terminal; then the taker hands in the rest and the order is a success in
    both games.
- An idle porter sits down to rest after a few minutes and stays seated through `puppet.ride place`. Seated, a held F is
  "sleep" and the terminal never opens. When the last `REST this porter ...` line says `sits down`, `tap C` stands them up; a
  C for a porter who stands makes them crouch instead, so two quick taps of C "to keep them awake" can leave them crouched.

## Traps

1. A tag prefix must be unique in `SMOKE`: two regressions with the same prefix refuse to launch.
2. After a failed proxy probe, a second `dskit deploy` prints "deployed" because the files are in place, but `.ds-probe.json`
   is stale and every launch then fails with "matching successful probe required". Compare its `proxy_sha256` with the
   deployed DLL.
3. `dskit deploy | tail` hides a failed build (a stale adapter identity) and the old DLL stays. Check that the "deployed mod"
   hash changed.
4. A porter standing inside the camp at 1400,230 is attacked and wakes at Lake Knot: stand 60 m or more away.
5. Do not wait for a run with `until ! pgrep -f "<its command>"`, or stop one with `pkill -f`, from a shell whose own command
   line holds that text.
6. Served objects need a height equal to the ground's there, or the game removes them (see `strand`).
