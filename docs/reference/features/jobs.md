# Jobs

The design of jobs and the interfaces as built: the job format, the mod's job runner, the server's job store and
referee, and Strandbox, the in-game job editor. For contributors (engineering reference). Status:
[STATUS.md](../../../STATUS.md#orders-races-and-jobs); evidence: [VERIFICATION.md](../../VERIFICATION.md#jobs). The
server's calls are in [server-api.md](../server-api.md#jobs-coopjob), its settings in
[server-rules.md](../../hosting/server-rules.md#presets-and-settings), the mod's keys in
[configuration.md](../configuration.md#jobs-and-strandbox), the editor's use in [strandbox.md](strandbox.md).

The request (2026-11-23): take the main story and the side missions apart into **pieces that can be started at will,
one piece at a time**, and build an editor for them: for example a delivery restricted to a route that spawns a boss
when a runner enters an area, recorded in the game by players who draw the route, set the restrictions and place boss
traps, BTs and MULEs for the runners to meet. Any number of players can complete one together (a convoy) or against
each other (a race or hostile mode).

Terms: a **job** is one piece; a **run** is one attempt at it. "Contract" is the strand contract
([server-api.md](../server-api.md#strand-contracts)); "mission" and "order" are the game's own words. Jobs build on
route challenges ([route-challenges.md](route-challenges.md): the corridor checker, the `DSR1`/`DST1` formats,
starting together, the server's boards), the debug menu and the one command path ([debug-menu.md](../debug-menu.md),
`mod/commands.h`), story bosses and Boss Battle replays ([story-bosses.md](story-bosses.md)), the relay's signals, the
world events, rankings, statistics, the delivery board and the dashboard ([server-api.md](../server-api.md)).

Sections 1–5 preserve the initial design. The current format and behavior are under
[Interfaces as built](#interfaces-as-built) and the sections that follow it.

- [In the mod](#in-the-mod)
- [What exists to build on](#what-exists-to-build-on)
- [1. The job model](#1-the-job-model)
- [2. The server](#2-the-server)
- [3. The mod: the job runner](#3-the-mod-the-job-runner)
- [4. The editor in the game](#4-the-editor-in-the-game)
- [5. Phases](#5-phases)
- [Owner decisions (2026-11-23)](#owner-decisions-2026-11-23)
- [Interfaces as built](#interfaces-as-built)
- [Interfaces as built: the server](#interfaces-as-built-the-server)
- [Strandbox as built](#strandbox-as-built)
- [Story jobs as built](#story-jobs-as-built)
- [The job board as built](#the-job-board-as-built)
- [The web job editor](#the-web-job-editor)
- [Hostile mode](#hostile-mode)

## What exists to build on

| Piece | What it gives jobs | State |
|---|---|---|
| `mod/route.h` `Checker`, `verify` | the corridor (2-D capsules), progress along a route, grace, teleport and speed checks, no vehicles, carried cases, time limit, the track and its replay | game-free tests, one live solo run (2026-11-18) |
| Route recording (K, `route_record_key`) | sampling, Douglas-Peucker to 300 points, quantised | live once |
| `route_together` (SIGNAL RaceStart 111, RaceGo 112) | a start at one moment for everyone near, 5 s countdown | fake world through the real server |
| `openstrand-server` challenges (`challenges.h`) | publish, list, results replayed through `verify`, a board of best times per challenge, policy `challenges` | game-free, socket test |
| Debug menu (F7) and `commands::Inbox` | a telop panel with categories, number pickers, a log; every action is one command line through the path test drivers use | live once (2026-11-22) |
| Boss Battle replays (`privateroom 1`, `replaycode CODE`) | a story boss on demand: codes 287..298 started live (287 first catcher, 289 titan, 290 Higgs, 292..294 Cliff) | live probes 2026-11-22/23 |
| `group_bosses`, `group_boss_replays` | one boss life for every player near in the same fight (owner, visitors, hand-off) | [live evidence and limits](../../VERIFICATION.md#story-bosses-in-group-play) |
| Lab commands that already act | `catcher 0` (bring a catcher, inside a BT territory only), `rain S`, `mule K` (alarm camps), `mulegoal`/`mulegoto` (move MULEs), `ride goto` (teleport) | live through the menu |
| `testmode` crates (`CreateBaggage(hash, transform)`) | cargo made in the world; six material keys and loaded-catalogue cargo through the debug actions | [live evidence and limits](../../verification/tools.md#debug-menu) |
| `vitals.h`, presence flags, `carry_visual.h` `readCarried` | down, caught, dead; vehicle and passenger; the carried cases | live |
| `hudmarkers.h` (a second marker set, kind 0x98) | a HUD marker at a place, not saved with the game | live for pings |
| `notice.h` info log, common telop | messages, a caption the F1 page, chat and the menu draw | live |
| `rankings.h`, `stats.h`, `board`, the dashboard | boards per server, counted totals, a P page, a web page with a coordinate map | game-free |

Open-world spawners provide catcher and MULE job traps; the debug menu also requests trucks and trikes. The story
catalogue provides standard orders and six Boss Battle replays. New BT areas, terrorists, vehicles and a chosen boss
outside its arena other than a catcher remain unavailable as job actions; jobs are designed so they plug in without
changing the job format. See [In the mod](#in-the-mod) and [Story jobs as built](#story-jobs-as-built).

## 1. The job model

A job is **one JSON document** (UTF-8, at most 64 KB, canonical form: keys in the order below, no extra fields; an
unknown field or kind is refused with the reason, as the route parser does). The same parser runs in the mod, the
server and the launcher (`mod/jobs.h`, pure, like `route.h`).

```json
{
  "format": 1,
  "id": "j3k9q2m7x1ab",
  "version": 4,
  "author": {"key": "ed25519-…", "name": "Ann"},
  "forked_from": null,
  "name": "Mountain express",
  "text": "Two cases over the pass. A catcher waits at the top.",
  "kind": "player",
  "content": null,
  "modes": ["coop", "race"],
  "team": {"min": 1, "max": 8},
  "start": {"at": [1520.0, 210.5, -880.25], "radius": 10, "cases": 2,
            "give": [{"item": "resins", "count": 2}], "countdown": true},
  "route": {"points": "DSR1-…", "width": 5, "must_follow": true, "grace": 5},
  "checkpoints": [
    {"id": "c1", "at": [1610.0, 260.0, -950.0], "radius": 8, "name": "Ridge"},
    {"id": "c2", "at": [1700.0, 410.0, -1010.0], "radius": 12, "name": "Pass"}
  ],
  "areas": [
    {"id": "a1", "circle": {"at": [1690.0, 400.0, -1000.0], "radius": 40}},
    {"id": "a2", "polygon": [[1500, -900], [1540, -880], [1530, -840]], "y": [150, 260]}
  ],
  "stages": [
    {"id": "s1", "objectives": [{"reach": ["c1", "c2"], "order": true}]},
    {"id": "s2", "objectives": [{"defeat": "t1"}]},
    {"id": "s3", "objectives": [{"deliver": {"cases": 2, "to": "finish"}}]}
  ],
  "finish": {"at": [1850.0, 300.0, -1200.0], "radius": 10},
  "restrictions": [
    {"rule": "no_vehicles", "on": "fail"},
    {"rule": "time_limit", "seconds": 1200, "on": "fail"},
    {"rule": "no_death", "on": "fail", "who": "each"}
  ],
  "triggers": [
    {"id": "t1", "when": {"enter": "a1"}, "who": "first", "once": true,
     "do": [{"message": "Something is coming."}, {"arena": {"replay": 289}}]},
    {"id": "t2", "when": {"checkpoint": "c1"}, "do": [{"rain": {"seconds": 120}}]}
  ],
  "pvp": null
}
```

### Identity and versions

- `id`: the server's (12 base32 characters), or `local-<crc>` for a job that was never published. `version` counts
  from 1; publishing a change makes a new version and keeps the old ones (at most 20) so a run is always checked
  against the exact job it ran.
- **The rules digest**: SHA-512 (Monocypher, already vendored) of the canonical JSON **without** `name`, `text`,
  `author`, `forked_from` and `version`, first 16 bytes. A board belongs to a digest: renaming a job keeps its board,
  moving a checkpoint starts a new one. Runs name `id`, `version` and the digest; the race signal uses its first
  32 bits as route challenges use the route's CRC.
- `forked_from`: `{"id","version","author"}` when a player edits someone else's job and publishes their copy.

### Kind

- `player`: made in the editor (or wrapped from a `DSR1-` string: a route challenge **is** a job with one stage
  "reach the finish", its route, its rules; the importer makes one, so every existing challenge string still runs).
- `story`: a piece of the game itself, `"content": {"catalogue": "ds-dc-13300582", "entry": "boss-titan"}`. The
  catalogue (versioned with the build) says what the entry is, how it starts (a Boss Battle code, a standard order's
  start request, later a story mission), what it needs, and how its end is read. A story job may add restrictions and
  triggers on top ("the titan replay with nobody below 50 % blood", "order 414 without vehicles in 20 minutes"). As
  built: [Story jobs as built](#story-jobs-as-built).

### Start

`at` and `radius` (2..50 m): where the run starts; `cases`: carry at least this many (the route rule);
`give`: cargo the job makes for each runner at the start (crates of `mod/cargokinds.h`, none of its arms and gear; see
[Cargo of one's own](#cargo-of-ones-own)); `countdown`: start together (`route_together`'s
signal) or each runner on leaving the zone. `team.min`/`max` (1..32): co-op needs `min` players at the start before
the countdown is allowed. Positions use the presence axes of `route.h` (`x`, `z` on the ground, `y` up, metres,
quantised to 0.25 m on save).

### Objectives and stages

A job is a list of **stages**; a stage is done when all its objectives are (`"any": true` on the stage: one of them).
Kinds:

| Objective | Done when | Read from | Phase |
|---|---|---|---|
| `reach` | the checkpoints named, in order (`order`) or in any order | porter position | 1 |
| `follow` | the route from its start to its end, by the route's progress rule | `route.h` | 1 |
| `deliver` | at least `cases` cases carried into `to` (the finish or a checkpoint); with `give`, the job's own cases | `readCarried` (count; the job's records by their record address and item) | 1 (count), 2 (the job's own cases, a real order's hand-in) |
| `defeat` | the boss of an `arena` or `spawn_boss` action is beaten | `storyboss.h` life, `AfterBeatBoss` | 1 (arena) |
| `survive` | `seconds` pass with no fail; optionally inside an area | the clock, vitals | 1 |
| `hold` | at least `players` of the team stay inside an area for `seconds` | positions | 1 (co-op) |
| `story` | the catalogue entry's own end (an order completed, a replay's boss beaten) | the entry's reader ([Story jobs as built](#story-jobs-as-built)) | 2 |
| `custom` | reserved for PvP and later kinds; the parser refuses it in format 1 | | 3 |

### The route

`points` is a `DSR1-` string's points (so the recorder, the format and the fuzzed parser are reused); `width`
2..100 m, `grace` 0..60 s. `must_follow: false` makes the route a guide only (shown, not checked): the runner may go
any way between checkpoints. More than one route segment (one per stage) is a later format version; phase 1 has one.

### Restrictions

Each restriction has `on`: `warn` (a notice, and the result lists it), `fail` (the run fails; in co-op the runner
or the team, below), or `penalty` (`seconds` added to the time). `who`: `each` (every runner's own) or `team`
(one breach fails the team). **A rule the mod cannot check is not offered** (the route challenge's rule): the
parser accepts only rules marked checkable in this build, and the editor greys the rest with the reason.

| Rule | Checked from | Phase |
|---|---|---|
| `corridor` (the route's width, grace) | position | 1 |
| `no_vehicles` | presence flags Vehicle, Passenger; speed on foot | 1 |
| `time_limit` | the clock from the start | 1 |
| `min_cases` | `readCarried` | 1 |
| `no_death` (also `no_down`, `no_caught`) | `vitals.h` | 1 |
| `no_fast_travel` | the teleport check (always on for race) | 1 |
| `vehicle` (only a truck, only a trike) | the riding vehicle's kind (`puppet.vehicle read` exists; the kind read is not confirmed) | 2 |
| `cargo_damage` (at most N %) | a case's damage, not verified (`game_offsets.md`) | 2 |
| `max_weight`, `min_weight` | the porter's load, not read | 2 |
| `no_structures` (use none of the network: ziplines, bridges, ladders) | not read; building is seen through the player's own uploads only | 2 |
| `equipment` allow / deny | the equipped items, not read | 2 |
| `night`, `timefall` (start only at night, only in rain) | rain is read (`environment.h`); the time of day is not | 2 |

### Triggers and actions

A trigger is `when` (one condition), `who`, `once` (or `every` with a cooldown, at least 10 s) and `do` (a list of
actions, run in order). Conditions:

| `when` | Meaning |
|---|---|
| `enter`, `leave` | an area: a circle (radius 2..500 m) or a polygon (3..32 corners, on the ground, optional height band `y`) |
| `checkpoint` | a checkpoint reached |
| `stage` | a stage starts or ends |
| `after` | seconds since the start or since the stage began; with `once: false` again every `every` seconds |
| `down`, `caught` | a runner is down or caught by BTs |
| `cases_below` | a runner who carried N cases or more carries fewer now (whoever never had so many has lost nothing) (phase 1); `damage_above` N % (phase 2) |

`pick: true`: of what the trigger places only one comes, chosen anew each time the job is played. Whoever sets it off picks, and the others are told with the event (its argument's bits above the trigger's index).
Only with `once`, and with two things to place or more.

`who`: `first` (the first runner of the team), `each` (once per runner), `all` (every runner of the team inside),
`team` (the team's merged state). In race each runner's game evaluates their own triggers only.

Actions are **named kinds, never command lines** (a job from a stranger must not run `loadsave` or `voidout`). The
mod maps each kind to one command of its own handlers through the one command path, with the numbers checked
against the same bounds as the menu's. Each kind has a **tier** the server's policy limits (below):

| Action | Does | Command path | Tier | Phase |
|---|---|---|---|---|
| `message` | a line in the info log and on the HUD | none (the runner's own) | message | 1 |
| `marker` | a HUD marker at a place for N s | `hudmarkers` | message | 1 |
| `song` | one of the game's own songs, by its number in the game's music player (0: silence); each game plays it for its own player, until it is over or the run is | none (`mod/music.h`) | message | 1 |
| `light` | the world in another light: `{"to": NAME, "seconds": N}`; `night`, `evening`, `alarm`, `frost`, `gloom` (`mod/lightkinds.h`), or `own` for the game's own; N (0..120, 4) for the change. A name this version does not know is the game's own light. Over with the run | none (`mod/worldlight.h`, `mod/ambience.h`) | message | 1 |
| `move` | pieces of scenery that move are told to: a list of their ids. It goes to everyone in the run, in a convoy as in a race, whatever `where` says; a trigger that does nothing else may repeat every second | none (`mod/motion.h`) | message | 1 |
| `rain` | timefall for N s (10..600) | `puppet.cargo rain S` | weather | 1 |
| `boss_trap` | a boss (`boss`: `catcher`, `whale`, `titan`, `higgs`, `cliff`) at a place (`at`): a **boss trap** in the open world | the open-world spawner's command (`spawnboss`, when it exists); refused "needs the open-world spawner" until then | boss | 1 (format), 2 (runs) |
| `arena` | **temporary fallback, off by default** (`job_arena_fallback`): the porter goes to the private room and the Boss Battle replay `replay` starts; shared with the team by `group_boss_replays` | `puppet.cargo privateroom 1`, `replaycode CODE+256` | boss | 1 |
| `catcher` | bring a catcher to the porter (only inside a BT territory; refused elsewhere and logged) | `puppet.cargo catcher 0` | boss | 1 (writes the save: a cleared sphere or a crater; opt-in tier) |
| `alarm` | the calm MULE camps are alarmed | `puppet.cargo mule …` | enemies | 1 |
| `mules_to` | the MULEs near go to a place | `mulegoto`/`mulegoal` | enemies | 1 |
| `place` | objects of the job by their ids; an object is `count` (1 to the kind's ceiling) of any [spawn registry](spawn-registry.md) kind (`kind`: `titan`, `whale`, `octopus`, `quad`, `ghost`, `gazer`, `jellyfish`, `btarea`, `hands`, `mule`, `demens`, `mule_friendly`, `soldier`, `soldier_ww2`, `soldier_vn`, `soldier_afg`, `higgs`, `cliff`, `cliff_ww2`, `cliff_vn`, `gun_ww1`, `gun_demens`, `gun_rubber`, `launcher`, `launcher_b`, `launcher_ww2`, `launcher_vn`, `tank`, `plane_ww1`, `plane_ww2`, `plane_vn`, and the refused ones) at a place, with `behaviour` and `spread`; format 2; with `options`, format 3. `hands` must be placed inside a BT area (refused outside one; waits up to 60 s for a hunting gazer there) | `puppet.cargo spawn KIND N X Y Z BEHAVIOUR spread S tag K`, cleanup `despawn tag K` | boss for a boss kind, else enemies | 2 (format 2) |
| `spawn_mules`, `bt_area`, `spawn_boss`, `spawn_vehicle` | reserved names, refused (`spawn` above replaces them) | | enemies / boss | 2 |
| `weather`, `time` | weather kinds, the time of day | `environment` setter, when it exists | weather | 2 |
| `succeed`, `fail` | ends the run (with a reason) | none | message | 1 |
| `stage` | jumps to a stage | none | message | 1 |

**Who runs an action.** `where: "self"` (the game whose porter fired it), `"team"` (every member's own game: a rain,
a message), or `"one"` (one game for everyone near: spawns). For `one` the game that fired it runs it and the others
are told; an action that makes actors in one game only is useless to the others until the spawned actors can be
matched across games (a job-scoped key; the trap members' authority below).

### Modes

- **coop**: one team, any number of players up to `team.max`. Objectives are the team's: a checkpoint counts when one
  member reaches it (`reach` with `"by": "any"`) or when all have (`"by": "all"`); `deliver` counts the team's cases;
  `defeat` is the shared boss. A member who fails `each` restrictions drops out with their reason and the others go on;
  a `team` breach fails everyone. The run ends when the last stage is done; everyone still in it finishes with the
  team's time.
- **race**: the same job, independent progress: every runner has their own state, their own triggers and their own result.
  The start is together (the countdown) or free; the server referees (below) and ranks the times. Arena actions in a
  race put every runner in their own replay at their own moment (the bosses of runners who trigger close together are
  shared, which is fine for a race: one life, more hands).
- **hostile**: a race in which the runners may shove each other ([Hostile mode](#hostile-mode)). Never a default mode:
  a job lists it. `pvp` chooses the allowed contact actions; `null` keeps the original shove only.

## 2. The server

`openstrand-server` keeps jobs with the world (`jobs.h`, saved as `"jobs"` in the world file), beside the challenges, which
stay as they are; `job-publish` accepts a `DSR1-` string too and wraps it.

### Storage

Per job: `id`, author (account key and name), the versions (the canonical JSON and its digest, when, the author's
signature under identity keys), `removed`, likes, run counts. Per run: run id, job, version, digest, mode, team id,
the players, the server's start time, the outcome, the claimed time, the events, the track, the referee's verdict.
Results keep each player's best per digest (as the boards do now) plus the last 1000 runs of the world.

Limits: 500 jobs a world, 50 a player, 20 versions a job, 64 KB a version, 200 checkpoints and 64 triggers a job; a
board keeps 100 players, ten shown.

### Policy

| Setting | Values (presets: friends, solo, public) | What |
|---|---|---|
| `jobs` | `everyone`, `members`, `owner`, `nobody` (everyone, everyone, members) | who may publish |
| `job_actions` | `message`, `weather`, `enemies`, `boss` (boss, boss, enemies) | the highest action tier a job may use here; a job above it is refused at publish, and a runner refuses it when the server says it is above |
| | | (what is wild in a job, its tar, powers, forces and arms, is no action: it holds for the run of whoever started it and ends with it, on every tier) |
| `job_saves` | `on`, `off` (off everywhere) | whether actions that write the save (a catcher's crater or cleared sphere) are allowed |
| `job_board` | `on`, `off` | boards and ranks shown |

### Sharing and browsing

- The **in-game board**: a page on P (after the delivery board): the jobs here, newest, most run, most liked, near me
  (by start distance), with author, length, mode, team size, tier and the three best times; Enter picks one, which
  loads it into the runner and marks its start.
- The **launcher Jobs tab**: newest or most liked, mode filter, details, DSJ1 copy and import, like/unlike, and a
  server-scoped queue for the next group launch. The existing `jobs`, `job` and `job_mode` config path loads it once.
  It rechecks `job_actions`, `job_saves`, `job_fallback` and `hostile`; `jobs` restricts publishing only, and
  `job_board` hides results and ranks. Import does not publish.
- The **dashboard**: a Jobs panel; on its coordinate map a job's route, checkpoints and areas, the runs under way as
  moving points (from the relay places it already shows), the boards. Read only.
- **OpenStrand link**: not carried in phase 1 (as challenges); a job file can be imported anywhere.

### Runs and the referee

A run starts with `job-run-start` (the server's clock, a run id, and for race and co-op a team id from the
countdown's signal), sends `job-run-event` lines while it runs (checkpoints, stages, triggers fired, restrictions
broken; at most one a second per player, batched), and ends with `job-run-result` (outcome, claimed time, events, the
track). The referee:

1. **Replays the track** through the same `jobs::Runner` the mod runs (as `route::verify` does): every checkpoint, the
   corridor with its grace, the speeds, the order of stages, the time limit, the restrictions it can see in a track
   (vehicle flags, cases count as sampled). The claimed time must match the replay's within 3 s.
2. **Compares with its own clock**: the events' arrival times must be in order and not earlier than the server's
   start; a finish whose result arrives sooner than the route's length at 60 m/s after the start is refused. A job that makes people faster than any vehicle of the game (`mod/jobs.h` `swift`: leaps, jets, forces, a giant's legs,
   monsters to ride) is measured at 1,000 m/s instead; tar, gates or a last one standing alone change nothing.
3. **Compares with the relay** (under identity keys, where a relay id is an account, as for statistics): the relay's
   place of the runner, about once a second, must lie within 30 m of the track's place at the same server time for
   at least 90 % of the samples while they were on the relay; checkpoints are also stamped by the server when the relay
   place enters them, and race ranks use the **server's** checkpoint and finish stamps when it has them.
4. Marks the result `verified` (1 to 3 passed), `track-only` (no relay places: identity none, or a player alone), or
   refuses it (403, the reason). Race boards show only `verified` under the public preset.

This stops edited times, teleports, vehicles where they are forbidden, and a track made up after the fact by a
player who was elsewhere. A modified mod that reports plausible places to the relay while really doing something else
is not stopped; nothing more is claimed.

### API (`…/coop/job*`, the launcher's signed calls, and the mod's token)

| Call | Who | What |
|---|---|---|
| `GET …/coop/jobs?sort=new\|runs\|likes\|near&x=&z=&mode=` | launcher, mod (token), dashboard | the list: id, version, name, author, mode, team, tier, rules summary, traps, length, runs, likes, best three |
| `GET …/coop/job?id=&version=` | all | one version's JSON, digest and paste string; likes and the caller's `liked` state |
| `POST …/coop/job-publish` `{"player","job"}` | signed (launcher) or the job token (mod) | a new job or a new version of their own; checked whole, tier against `job_actions`; answers `id`, `version`, `digest` |
| `POST …/coop/job-remove` `{"player","id"}` | author, or the owner's signed call | hides it (runs and boards stay readable to their players) |
| `POST …/coop/job-like` `{"player","id","liked"?}` | signed or token | idempotent like (`liked` omitted or true) or unlike (false) |
| `POST …/coop/job-run-start` `{"id","version","digest","mode","team"}` | token | `run`, `server_ms` |
| `POST …/coop/job-run-event` `{"run","events":[…]}` | token | `ok`; the server's stamps for checkpoints it saw |
| `POST …/coop/job-run-result` `{"run","outcome","ms","events","track"}` | token | the verdict and the place on the board, or 403 with the reason |
| `GET …/coop/job-board?id=&digest=` | all | the board: name, ms, verified, when; the team for co-op |
| `GET …/coop/job-runs?player=` | their own (signed or token) | their runs |

The notice token stays read-only. Writing from the game (publish from the editor, run reports) uses a **job token**
the launcher takes before the game starts (`POST …/coop/job-token`, signed under keys), scoped to that player's own
jobs and runs, with the notice token's lifetimes. Bodies are checked whole; unknown fields 400; rate: 1 publish a
minute, 1 event call a second, a result once a run.

## 3. The mod: the job runner

### Parts

| File | What | Game |
|---|---|---|
| `mod/jobs.h/.cpp` | the format: parse, canonical form, digest, the checks; `Runner` (one runner's state machine) and `Team` (the merged state of a team) | none (shared with the server and the launcher) |
| `mod/jobaction.h/.cpp` | action kinds to command lines, their bounds, tiers and the gates | none |
| `mod/jobrunner.h/.cpp` | the glue: samples, the HUD, the notices, the relay signals, the server calls, posting actions to the inbox | the game provider, `game_thread` |
| `mod/jobeditor.h/.cpp` | the editor's panel (below) on the debug menu's telop and number pickers | as the menu |

The route challenge's `route.h` `Checker` stays and is used inside `Runner` for the corridor and the progress.

### The runner's states

`idle` (no job) → `loaded` (a job picked; its start shown as a HUD marker; "go to the start: 340 m") → `ready` (in the
start zone with the cases; co-op: the team's count shown) → `held` (the countdown, as `route_together`) → `running`
(stage i; the clock runs) ⇄ `suspended` (an arena action, a loading screen, a cutscene: the corridor is not checked,
the clock runs) → `finished` | `failed` (the reason) | `abandoned` (the player stopped it, or left the server).

Each tick in the world the runner gets one sample: position and facing, the clock, Vehicle/Passenger, the carried
cases (twice a second), the vitals state, the game event flags, `BossBattle`/fact 12/`AfterBeatBoss`, the
environment's rain. Geometry runs every tick; triggers are evaluated at 10 Hz against a grid of the job's shapes
(64 m cells), so 64 triggers and 200 checkpoints cost a few distance checks. Everything is pure: the same samples give
the same events, in the game, in the fake world, and in the server's replay.

### Restrictions while running

A breach first shows a warning with the time left when the rule has a grace (the corridor: "Leaving the corridor:
5 s. Corridor: 12 m to your left."), then acts by `on`: a warning line, a penalty added and shown, or the run's end
with the reason. Unreadable inputs never fail a run: the result says `cases unverified` as challenges do.

### Actions through the one command path

`jobaction` turns `{"rain":{"seconds":120}}` into the line `rain 120 <stamp>` for `puppet.cargo` and posts it to the
inbox; the handler runs it as it runs a test driver's or the menu's. So a spawner the research track adds later is a
new command handler, a menu entry and a job action kind with its bounds, in that order, and nothing else changes.
Gates, checked before posting (the refusal is logged and shown, and the run goes on unless the action was `fail`):

- the action's tier is within the server's `job_actions` (and `job_saves` for save-writing ones);
- the handler is on in this game (`puppet_probe` for the cargo commands; otherwise "off here", as in the menu);
- the porter is in the world, not in a game event other than the job's own arena, not down; a `spawn` or a `rain` waits
  until he is (`Glue::handle`, at most until its stage is over), so what `down` and `caught` set off comes once he is up;
- at most one action of a kind every 5 s per game; a `spawn` counts by its group (its trigger and place), so one trigger
  may make several groups of one kind; `arena` once per trigger and runner.
- a spawn that did not start (refused, or its line not taken) is said with its reason. When nothing of its trigger was
  made and a stage ahead needs that trap beaten, the run fails with the reason (alone or in a race; in a convoy another
  member's game may have made it).

**Boss traps** (owner, 2026-11-23) use open-world spawning: `boss_trap` names a boss and a place and goes to the
spawner's command when the research track adds it; until then a job may carry one, the editor and the parser accept
it, and the runner refuses it when it fires ("needs the open-world spawner"). The private-room trip below stays only
as the explicitly labelled fallback `arena`, off unless the game's config allows it.

**The arena action (temporary fallback)**, in order: the runner marks the run `suspended` with where the porter stood; posts
`privateroom 1`; when the private room is up, posts `replaycode CODE+256`; reads fact 12 and the boss through
`storyboss.h` (with `group_boss_replays` the team in the same replay shares one life); `AfterBeatBoss` makes the
`defeat` objective done, `GameOver` fails it (or the job's `retry` lets it start again); when the porter is back in
the world, the run goes on from the trigger's place (the corridor's grace starts again there). The trip must end within
`ArenaMaxMs` (30 min) of the trap and the porter be back within `ArenaBackMetres` (250 m, on the ground) of where it
fired, or the run fails; the server's replay holds a track to the same bounds and takes a suspended stretch only where
one of the job's `arena` triggers fires (`mod::jobs::verify`). Where the game puts the porter after a replay is
**unknown** (below): a place farther than 250 m would fail every such run.

### Sync between team members

Through the broadcast relay's signals (free kinds today; to allocate in `core/broadcast.h`):

| Kind | Sent | Carries |
|---|---|---|
| RaceStart 111, RaceGo 112 | as now, the job digest's 32 bits for the route CRC | the countdown |
| JobJoin 113 | when a player loads a job and is at its start, every 2 s while there | digest, mode, their state |
| JobEvent 114 | each team event: checkpoint, stage, trigger fired, objective progress, breach, end | digest, team id, event id, a sequence number |
| JobLeave 115 | abandoned, failed out, left | digest, team id |

Team state is a **merge of events**, not a leader's word: a set of checkpoints reached (by whom), the highest stage
done, cases delivered per member (each member's own count, summed), triggers fired (by id, with `once` honoured by the
lowest sequence and then the lowest player id), breaches. Every member computes the same state from the same events,
in any order; a lost or repeated signal changes nothing (idempotent by player and sequence; the server's
`job-run-event` copy fills gaps for a member who rejoins). The relay passes them only to players near who are shown
the sender, as pings, plus to members of the same team id anywhere (a new relay rule: a team spread over the map still
counts as one). Rate: 4 events a second per player.

### The HUD

The common telop (the caption F1, chat and the menu use) shows the job while it runs and no other caption wants it
(the menu, chat, F1 and the player list come first; the job line returns when they close):

```
Mountain express · stage 2/3 · 07:42.5 (limit 20:00)
Reach the Pass: 312 m ahead, 4 m to your left
Ann ✓ Ridge · Bob ✓ Ridge · Cee … · no vehicles
```

The next checkpoint and the finish as HUD markers (`hudmarkers.h`, not saved with the game); events and warnings in
the info log (`notice.h` kind Job, without needing `notices`); the result at the end with the place on the board.
`mod_status` has `job` (state, id, version, digest, stage, elapsed, team, last events) for tests and the launcher.

## 4. The editor in the game

The editor is a mode of the debug menu's panel (same telop, keys and number pickers, so nothing new to learn and the
same tests): **F7 → Jobs**, or the config key `job_editor_key` (default off; the launcher's group play may set one).
It needs the game provider and `game_thread`; recording and dropping points work without `puppet_probe`, testing
actions needs it. Text (names, messages) is typed with the chat's line input. Pages:

| Page | Actions |
|---|---|
| **Job** | new, open (mine here, mine on the server, any server job to fork), name, text, modes (coop, race), team min/max, save draft (`jobs\draft-<id>.json` beside the routes), publish, publish as a new version |
| **Route** | K starts and stops recording (as now) while the editor is open; width (2..100), must follow yes/no, grace (0..60); undo the last 50 m; clear |
| **Points** | set start here (radius picker 2..50), drop checkpoint here (radius 2..50, named "CP n" until renamed), set finish here, move the nearest point here, delete the nearest, the order of checkpoints (up/down) |
| **Areas** | circle here (radius 2..500); polygon: start, drop a corner where you stand (up to 32), close; height band from the porter's height ± picker; delete the nearest |
| **Triggers** | new trigger: pick its condition (enter or leave the nearest area, a checkpoint, a stage, after N s, down, caught, cases below N), who, once or every N s; then add actions |
| **Actions** | per trigger: message (typed), HUD marker here, rain N s, arena (a list of the Boss Battle replays by name: "Catcher 1", "Titan", "Higgs", "Cliff WW1", …, codes underneath), catcher here, alarm camps, MULEs to here; greyed with the reason when not available (spawn MULEs, BT area, a chosen boss here, a vehicle: "needs the open-world spawner") |
| **Rules** | each restriction with its picker and on warn/fail/penalty; the unverifiable ones listed, greyed, with why |
| **Test** | run alone from here (the draft, nothing published, results kept locally); in test mode "go to the start" (the `ride goto` teleport); show what fires (every trigger firing logged in the panel); dry run (actions logged, not posted) |
| **Catalogue** | (phase 2) the story entries: pick one as a story job, then add rules and triggers on top |

While the editor is open the job's points near the porter are drawn as HUD markers (the nearest 16: start, finish,
checkpoints, area centres, polygon corners), so a player sees what they placed. The status line shows the draft: points,
length, checkpoints, triggers, tier needed, and what is missing before it can be published ("no finish").

The editor checks the draft as the parser does before it saves or publishes, and says what is wrong ("trigger t3: area
a9 does not exist"). Published jobs are signed by the launcher's key through the job token, so an author is always the
player who made it on that server.

## 5. Phases

### Phase 1: buildable now

**What a player can do:** record a route with checkpoints, areas and triggers in the editor; set the checkable rules;
attach messages, markers, rain, camp alarms, MULE moves and a Boss Battle replay as an **arena**; test it alone;
publish; others find it on P, the launcher or the dashboard; run it alone, in co-op (any number, merged objectives)
or as a race (start together, server timing and referee, boards). Existing `DSR1-` challenges run as jobs.

Components: `jobs.h` (format, digest, `Runner`, `Team`), `jobaction.h` (kinds, bounds, tiers), `jobrunner` (glue,
HUD, signals, calls), `jobeditor` (panel pages), `world/jobs.h` (store, policy, referee, the API), relay team routing and
kinds 113..115, the job token, the P page, the launcher's tab, the dashboard panel.

Tests (game-free first, one mutant per protection):

- `mod/jobs_test.cpp`: the parser fuzzed (random documents, every truncation, every field type wrong, unknown fields
  and kinds refused), canonical form and digest stable across key order and rename; the runner: each objective and
  restriction, triggers by shape (circle, polygon edge and corner, height band), `once` and cooldown, stages, suspended
  states, the arena's sequence on fake facts; `Team` merges in any order, duplicates and losses; `verify` on tracks
  with a teleport, a vehicle, a skipped checkpoint, an edited time, a convoy member's time shorter than their track, an
  arena trip where no arena trap fires, back far from it or too long; the glue taking a convoy's events only from its
  members. Mutants such as `JOB_ORDER_IGNORED`, `JOB_ONCE_TWICE`, `JOB_POLYGON_OPEN`, `JOB_MERGE_DOUBLE`,
  `JOB_TIER_IGNORED`, `JOB_RAW_COMMAND` (an action that posts an arbitrary line), `JOB_SUSPEND_CHECKS`,
  `JOB_ARENA_TRUST`, `JOB_ARENA_BOUND`, `JOB_COOP_SPAN`, `JOB_MEMBERS_ONLY`.
- `world/jobs_test.cpp` and `world/test_jobs.py` (the real server over HTTP, a Python encoder as the second reading):
  publish, versions, digest boards, policy and tiers, the job token's scope, the referee's three checks with stand-in
  relay places, limits, save and restore; the world file's bounds (tracks, events, board rows, likes, documents, the
  purge of removed jobs), a lenient restore, names, convoy rows, convoy claims and likes, a new start ending the open
  run, the owner's removal staying. `world/broadcast_test.cpp`: convoy membership at the relay (`RELAY_JOB_MEMBER`).
- `mod/test_jobs_world.py`: three to four copies of the real mod in the fake world through the real `openstrand-server`: a
  co-op job finished with `by: any` and `by: all`, a member failing out, a race with server stamps ranking the runners,
  an arena trigger posting `privateroom 1` and `replaycode` lines to the inbox (asserted from `mod_status`), a job above
  the server's tier refused; mutant builds that must fail.
- `debugmenu_test.cpp` additions: the editor's pages, pickers and draft checks.

Live smokes (in the order they depend on each other; each only the touched paths):

1. Solo: the editor records a 300 m route with two checkpoints and a circle area with a message trigger, publishes;
   a run finishes; the board on the server has the time; leaving the corridor fails it.
2. Two copies, co-op: both at the start, the countdown, checkpoints by different players merge, one finish.
3. Two copies, race: the server's stamps and the ranks; one copy rides a bike on a no-vehicles job and is refused.
4. Arena: entering the area starts replay 287 for both, the shared catcher is beaten, both return, the job finishes.
5. Rain and camp alarm actions fire once each; a job above `job_actions` refuses.

Risks: where the game puts the porter after a replay, and whether the private room opens from anywhere in the world
(the lab command did in the tests so far; a job may fire it far from any facility); the telop's contention with the
other captions; actions that write the save (`catcher`: off by default behind `job_saves`); a team spread across
the map needs the relay's new team routing; the job token is one more credential on plain HTTP until encryption.

### Phase 2: spawners and the catalogue

Needs the open-world spawner research and the content catalogue research (both running separately).

Components: action kinds `spawn_mules` (a group of N at a place, patrol to a point, alarm on sight), `bt_area`
(radius, density, timefall), `spawn_boss` (a catcher type at a place, when a territory can be made or borrowed),
`spawn_vehicle`; `weather` and `time`; the restrictions that need new reads (vehicle kind, cargo damage, weight,
equipment, structure use, time of day); `deliver` with the job's own cases tracked by record and handed in at a
terminal or a finish; the catalogue page and story jobs (Boss Battle replays first, then standard orders through
the start request `group_orders` uses, then story pieces as the catalogue finds how each starts at will); a web editor
on the dashboard's coordinate map for polygons and checkpoints (the same JSON).

**Spawns in co-op** are the hard part: each player's game is its own world. A spawn action with `where: "one"` runs in
the game that fired it; the others need the same actors. Plan: every game in the team runs the spawn itself with a
**job-scoped key** (job digest, trigger id, index) in place of the locator UUID, so one game holds each member and the
others follow ([the trap members' authority](#authority-the-engaged-sams-game-owns-a-member)), and `group_enemies`
shares who is down by that key. Spawned actors are removed when the run ends, never saved.

Tests: each spawner's handler in the fake world (a stand-in actor list), the job-scoped keys through
`trapsteer_test.cpp`, the catalogue's entries parsed and refused for a save that is not far enough; live: spawn a
group in two games and compare places (the MULE smoke's paired reads), a BT area's timefall in both.

Risks: spawned actors that persist in the save or break a camp's script; a boss outside its arena (tar, paths);
per-area actor limits; the catalogue's entries differing between saves (a menu row is another boss in another game).

### Phase 3: hostile mode

The mode `hostile`, the places in a race, the shove, the battery drain, a job's own rules for them and the result's
score are built ([Hostile mode](#hostile-mode)). Planned:
taking cargo another runner dropped (the handover path), blocking the line with structures (free build), a shove from
the game's own tackle, knock-downs. The `custom` objective remains reserved. The `pvp` rules choose the contact actions already implemented.

## Owner decisions (2026-11-23)

The open questions of the first draft, answered:

1. Sharing: a file (`<name>.dsjob.json`) **and** a compressed paste string (`DSJ1-…`, below).
2. Writing from the game: a write-scoped job token is fine (opt-in); drafts are also saved locally.
3. Action tiers: as proposed (friends: boss, solo: boss, public: enemies; save-writing actions off everywhere).
4. Boss traps: **open-world spawning**, not the private-room trip. `boss_trap` (a boss and a place) is the design's
   kind and goes to the open-world spawner when it exists; the Boss Battle replay trip stays only as the temporary
   fallback kind `arena`, off by default.
5. Public race boards rank only relay-verified runs; friends servers show every run.
6. Route challenges stay beside jobs for now; a `DSR1-` string imports as a one-stage job.
7. Convoy finishers get the board place and likes.

Names in text a player reads: a co-op run is a **convoy** (the players who run it together, too), the race mode is a
**race**, PvP is **hostile mode**, a recorded route is a **line**, a trigger that spawns enemies is a **trap**
(boss trap, BT trap, MULE trap), the editor is **Strandbox** and its test run a **dry run**. Identifiers in the format,
the code and the config keep their names (`coop`, `route`, `arena`, ...).

## In the mod

A job is a JSON document ([Interfaces as built](#interfaces-as-built)) with a start, stages of objectives (reach
checkpoints, follow a line, deliver cases, defeat a trap's boss, survive, hold an area), rules the mod can check
(corridor, no vehicles, time limit, cases, death, down, caught, fast travel; warn, fail or penalty) and triggers (enter
or leave an area, a checkpoint, a stage, after N s, down, caught, cases below N) whose actions are named kinds, never
command lines. `mod/jobs.h` is the format and the runner (pure, shared with the server); `mod/jobaction.h` maps the
kinds to `puppet.cargo` lines with the debug menu's bounds and gates them (the server's tier, `job_actions`;
save-writing actions, `job_saves`; the private-room fallback for a boss, `job_arena_fallback`, off); `mod/jobrunner.h`
is the glue.

- **Loading:** from the config (`job`: a `DSJ1-` or `DSR1-` string, or a file of the mod folder's `jobs\`) or
  `puppet.job` (`load NAME [coop|race|hostile]`, `go`, `abandon`, `unload`, `shove`, `battery`).
- **Convoy and race:** a convoy starts together (RaceStart/RaceGo with the job's digest) and merges its members'
  events (JobJoin, JobEvent, JobLeave, relay signals 113..115); a race keeps each runner's own.
- **What the player sees:** the runner's lines go to the info log, its objective and clock to the common telop while
  no other caption is up (hidden before each show, at most one show a second, only on a change), the next place to the
  HUD.
- **Traps:** boss traps use the open-world spawner: a catcher boss trap is `catcherat` at its place and a MULE trap
  `mulereinforce` (`mod/spawners.h`, [debug-menu.md](../debug-menu.md#open-world-spawners)), cleaned up
  (`catcherat_end 101`, `mulerelease 0 K`) when their stage or the run ends. A titan or whale boss trap loads the
  boss's arena where the porter is and fights it at its place with `catcherfar` ([Titan and whale
  traps](#titan-and-whale-traps)). In a convoy a trap reaches every member near its place ([Traps in a
  convoy](#traps-in-a-convoy)).
- **The server:** with `job_token` the server's job policy wins over the config, `puppet.job fetch ID`, `list`,
  `board`, `like`, `publish NAME` reach the server, and a run of a published job is reported (start with the convoy
  id, events, the result and its track); the verdict shows in the caption.
- **Story jobs:** the game's own content from the built-in catalogue (`mod/storyjobs.inc`): the six Boss Battle
  replays that started live and standard orders the save has available ([Story jobs as built](#story-jobs-as-built));
  `puppet.job story ENTRY [coop|race]` loads one.
- **The job board:** a telop page (F7 **Job board**, `job_board_key`, or `puppet.job page open`) of the server's
  community jobs and the story catalogue, filtered by mode; a row loads, starts, shows its board or likes the job
  ([The job board as built](#the-job-board-as-built)).
- **The last run (lab):** `lastrun` (puppet.cargo, stamped; `puppet_probe`; refused in a release build) prints one
  `LASTRUN {json}` line: the last run that ended in this game (finished, failed or abandoned), kept after the job is
  unloaded and over later loads until another run ends: `run`, `outcome`, `started` (false: loaded and given up before
  it started), `serial`, `id`, `name`, `digest`, `mode`, `time_ms` (finished: the result with penalties; failed: the
  time it ran; abandoned: the clock), `reason`, `verdict` (the referee's, for this run), `stage`, `stages`, `ended_ms`,
  `ago_ms`, `dry` (a Strandbox dry run), `loaded`, `current`; `{"run":false,"outcome":"none"}` before any run ended.
- **Tests:** `make -C mod jobs-test` (the runner, the gates, story jobs and the board with their mutants; the last run
  kept over an unload, mutant `LASTRUN_UNLOAD`),
  `make -C mod bosstrap-test` (the titan and whale trap driver), `mod/test_jobs_world.py` (the fake world through
  `openstrand-server`: convoy, member out, the arena fallback and the MULE trap, titan traps, the server round trip, the board
  and story jobs; mutant builds).

Jobs are made in the game with [Strandbox](strandbox.md).

### Traps in a convoy

A trap (`boss_trap` with a catcher kind, `mule_trap`) fires once for the convoy, in the game of the member who sets it
off, whatever its `where`; the convoy's JobEvent (kind 4, the trigger) tells the others, and `Runner::remote` hands
them the trap's actions as `remote` dispatches (never in a game that fired the same trigger itself: one copy per game
and trigger). `jobrunner.h` (`Glue::handle`) makes this game's part only when its porter is within
`ConvoyTrapMetres` (300 m, flat, the reach of a fight's offer `bts::FightRange`) of the trap's place:

| Trap | The member who set it off | Each other member near |
|---|---|---|
| `mule_trap` | `mulereinforce N X Y Z K` | The same line with a key of its own, through the same gates: its own MULEs at the same place |
| `boss_trap` (catcher) | `catcherat X Y Z TYPE`; the fight is their game's, offered with `host_fights` | No second fight: joins the offered fight as a visitor with `join_fights` ([fights.h](fights.md#fights-with-visitors)) |
| Cleanup (the trap's stage ends: the one it fired in or the one that must `defeat` it; or the run) | `catcherat_end 101`, `mulerelease 0 K` | `mulerelease 0 K` (its own key); `catcherat_end 101` only while this game shows a fight as a visitor |

- **Why MULEs are made again, not shared:** MULEs of the reinforcement request (`0x2b2dce0`) belong to a unit's pool,
  not to a locator, so they have no locator UUID that `group_enemies` (put down by UUID) or `group_enemy_authority`
  (keyed by UUID) could match in another game; the other games do not have them at all. Each member's game makes its
  own at the trap's place instead. What one member does to their MULEs is not seen in the others' games.
- **Why the boss is not made again:** two catcher fights would be two catchers with two lives. The fight one game owns
  is shared through fights with visitors, which already carry the catcher's life, the visitors' damage and the end.
- **The stage of a convoy member's trap** is the convoy's (`Team::stagesDone`), which this runner may not have taken
  yet when the trigger arrives; the cleanup comes when that stage ends here.
- **The visitor's cleanup** (`Post::visit`): `mod.cpp` posts it only while `fights` says this game visits a fight or
  still shows the copy it started for one (`fightVisiting`), so a fight of the player's own is never ended by another
  member's trap. It ends the copy the visit started, including one still running after the owner's fight ended
  without a clear, and takes out the cleared area it leaves for 60 s. Ending the visit also schedules this cleanup
  without a trap command; it waits until the porter is in play and never ends a fight of the player's own.
- **Needs:** `host_fights` on the game that sets the trap off, `join_fights` on the others, and a server with
  `--fight-visitors`; without them the catcher fight is only in the game of the member who set it off. The launcher
  writes neither yet. A member farther than 300 m when the trap fires gets nothing of a boss trap or `mule_trap`, also later; a `spawn`
  comes in their game once they are near, if it is not over by then (`Glue::late`).
- **Tests:** `jobs_test.cpp` `convoyTraps` (two glues through a made-up relay: Bob's MULEs at the trap's place, no second
  catcher fight, nothing of a trap 500 m away, both cleanups at the stage's end; mutants `JOB_TRAP_SELF_ONLY`,
  `JOB_TRAP_COPY_ANYWHERE`, `JOB_BOSS_TRAP_TWICE`, `JOB_TRAP_COPY_KEPT`); `test_jobs_world.py` `traps` (three convoy
  members through the real `openstrand-server` with fights: the owner's fight joined by a visitor, each game's cleanup; mutant
  build `MOD_MUTANT_JOB_VISIT_UNGATED`).

### Spawn traps in a convoy (trapsync)

A `spawn` without the option `games` keeps the rule above: a non-boss kind is made again in each member's game within
300 m, and so is a boss, as with `games` `all` (`jobs::everyones`, since 2026-12-27): one life for everybody, and who dies does not take
it along. In a race or a match a boss is only in the game of the member who set it off. With `games` ([trap options](spawn-registry.md#trap-options))
the trap says which games make it (`Glue::makesHere`):

| `games` | Made in |
|---|---|
| `all` | The game of who set it off and every member's game within `range` m (300 by default) of its place, bosses too: each game its own copy at the same place (the members' points are the same ring; each game puts them on its own ground) |
| `trigger` | Only the game of who set it off |
| `host` | Only the convoy's host: the member who started it together (RaceGo's sender; alone, this player) |
| `player` | Only the game of the player named by `player` (their name, case ignored) |
| `nearest` | The game of whoever of the run is nearest its place then. Clearly nearer is 4 m; of two who stand together the lower number has it, and in between both make it rather than nobody. Who has left the run does not count. In a race it is the game of whoever set it off, as without the option |

The copies stay one trap through three JobEvent kinds of the convoy's (`EventKind`; never reported to the server):

- **TrapLife (12):** a boss member's life in the sender's game, sent when it fell by 1 % or more, at most once a second
  per trap (arg: trigger 6 bits, member 3 bits, percent 7 bits: the first 8 boss members of a trap share their life).
  Each other game lowers its copy of that member to it (`traplife K M P`: the registry's member M of trap K, through
  `bossstate::hit` and the story bosses' writer: never raised, never to zero). One life for the convoy: the lowest.
- **TrapCleared (13):** the trap beaten in the sender's game. The others take it as cleared (the `cleared` condition and
  the trap's `defeat`: once for the convoy) and give their copies back.
- **TrapGone (14):** every group of the trap given back in the sender's game by its lifetime (`until.seconds`,
  `until.far`). The others give theirs back.
- **TrapDespawned (15):** every group of the trap given back in the sender's game by a despawn: `despawn tag K`,
  `despawn KEY|all` or the Strandbox's despawn now (the registry's `Group::despawned`; never the job's own cleanup, a
  load or a Game Over). The others give theirs back at once (`Trap despawned (by the convoy).`, logged as "despawned in
  a member's game"); it is not counted as cleared. Any game that holds a copy may send it: with `games` `all` every
  member's, with `trigger`, `host` or `player` only the one game that makes the trap.

Each game sends TrapGone or TrapDespawned once per trap, and acts on either once: not after its own copy was given back
by the other event, was beaten, or already went (both despawned at once: each sends one and ignores the other's). The
convoy's merge drops a repeated event (same player and sequence).

A race keeps none of this: each runner's traps are their own. The same events serve a later structure or prop family:
TrapCleared, TrapGone and TrapDespawned name a trap, not a kind; TrapLife is for assets with a life.

### Trap members in the same place

With `games` `all` one game owns the trap (`owner`: `trigger`, the member who set it off, the default; or `host`, who
started the convoy) and says where each member is; every other game moves its own copy there (`mod/trapsteer.h`):

- **On the wire:** the relay's STEER (types 106 and 107, also used by `group_enemy_authority`): at most 12 members a
  STEER, one STEER every 400 ms, the members that were said longest ago first, so 12 members are said 2.5 times a
  second and more take turns. A member's key: the convoy's id, the trigger, its index in the trap (the trap's groups by
  key, each counted by its asked count); flags alive, attacking, caught. The server passes a STEER on only while its
  rule `enemies` is on, to the players near who are shown the sender (250 m of the members' cells).
- **The others:** a member's place is carried forward by its speed (at most 400 ms) and dropped after 1.5 s without
  news; poses of a trap from anyone but its owner move nothing. A soldier, MULE or Demens walks to it by the game's
  forced destination beyond 2 m and is put there (its actor's teleport) beyond 12 m; a boss is placed there (its
  entity and catcher actor) beyond 12 m. Other kinds (Higgs, Cliff, guns, BTs) are not moved yet.
- **Targets:** each game's copy still has its own AI. What the owner's member chases (its porter or, with the
  multi-target work, another player's body) is the owner's; the others follow its place.
- **Any number of players:** each owner says only its own traps; each game follows each trap's owner. A structure or
  prop family uses the same keys, Owner and Mirror.
- **Tests:** `make -C mod trapsteer-test` (three games: the owner's members followed, nobody else's poses taken, a
  silent owner moves nothing, every member its turn; four mutants), `jobs_test.cpp` `coopTraps` (the owner by trigger or
  host in both games; mutant `JOB_STEER_OWNER_SELF`).

### Authority: the engaged Sam's game owns a member

Status: Experimental; live record in [VERIFICATION.md](../../VERIFICATION.md#jobs) and [STATUS.md](../../../STATUS.md). An
asleep copy that is moved follows the authority's animation records, so it walks and fights in step with the awake copy.

Enemy AI chases only its own game's porter (`research/multi-sam-targeting.md`), so with the owner's place alone every
other game's copy of a member chases its own Sam and fights the steering. With `games` `all`, a walking kind (soldiers,
MULEs, Demens) defaults to `sync=authority`; `sync=owner` keeps the owner's place (the section above). Under
`sync=authority` each member has its own authority, and only that game's copy thinks (`mod/authority.h`):

- **Who:** the game of the Sam the member engages: the nearest live Sam to the member's authoritative place. Another
  Sam takes over once it is within 80 m of the member, more than 8 m nearer than the authority's Sam, and has been for
  1.5 s; with no Sam within 80 m the member stays. Ties go to the lowest player id. A member starts with its trap's
  owner. A game does not claim a member while its authority still speaks and the authority's Sam is not among the Sams
  this game knows (nobody can say it is farther); every connected player counts at their last known place.
  Also counted, as a player would expect: a Sam that hit the member counts 10 m nearer per point of threat (4 points
  at most; a score that halves every 6 s, broadcast to every game), is a candidate out to 150 m, and takes the member
  after 0.3 s instead of 1.5 s; a Sam that cannot be fought (down, dead, caught, in a cutscene or menu) is never
  chosen and hands its members to the best able Sam in range after the hold; a member just handed over is kept 2.5 s
  against a mere 'nearer'; the members of one trap share out between Sams (3 m per member of the trap a Sam already
  holds, at most 9 m); a member nobody holds yet goes at once to the nearest able Sam within 80 m.
  Who can be fought: this game's own Sam is not while down, dead, caught, in a game event or cutscene, in a private room
  or loading; another player's is read from the presence flags they already send (down, caught, private room, which a
  cutscene also sets). A Sam says it in the ACT container too (section 6, one byte) when their game knows better than their
  flags (loading, the lab override) and for 1.5 s after it stops differing; a game hears it for 3 s. Each hand-over
  line logs the threat of every Sam (`player P threat T [unable]`).
- **An attack begun ends in its game** (`mod/enemyattack.h`): the authority's copy is read every frame, and its
  `Combat` record, set for one frame as an attack starts (a MULE's jog attack or swing, a soldier's or a Demens's burst),
  or a shot of its weapon, holds the member 2.5 s; the authority says it in its STEER poses (the `Attacking` flag) and
  a game that hears it takes the member neither for being nearer nor for a hit until the authority says the attack is
  over, or 1 s passes with no word (a Sam that cannot be fought, a silent authority, a pin and a first claim still take
  it). The hold is at most 8 s in a row, then open 3 s whatever is seen: a Demens fires every 0.9 s, and one that never
  stops would otherwise stay with a Sam 40 m off while another stands beside it (live 2026-12-15). `ENEMYATTACK` lines
  log it. Live (mulesam engage and switch, no godmode): a MULE's two attacks and a soldier's held, the hand-overs fell
  between them.
- **Agreement:** every game computes the same rule, but only the game whose Sam wins claims the member: the epoch one
  up, carried in bits 40 to 47 of its STEER poses' keys. A game takes a member's poses from its authority only; a later
  epoch, or the same epoch from a lower player id, is the authority from then on. An authority not heard for 3 s is
  replaced by the nearest other live game.
- **The authority's copy:** awake and native: it chases its own porter, which is the engaged Sam. It says its place
  through the STEER path above (the epoch in the key).
- **Puppets:** every other game's copy has its AI asleep (`MsgSleepAIIndividual`, the `aware` `calm` call) and moves as
  the authority's copy does (`mod/enemyanim.h`): the authority reads its awake copy's animation records every game frame
  (each record's type and value: bools, floats, vec3, vec4; a bool set for one frame is kept) and, once a tick, says
  them with the copy's place, heading and aim point through the relay's ACT (types 116 and 117, at most one every 50 ms,
  to the players near who are shown it). A puppet's records are written through the game's own setters every frame
  from the latest sample its authority said (samples from anyone else are dropped), its AI body gets the aim point,
  and it is placed between its last two samples' places (one sample interval behind). Measured across two games
  (2026-12-02): after a hand-over in a fight a MULE puppet's 54 moving joints are 3.0 degrees (mean; 2.2 median) from
  the authority's copy, against 7.7 (5.8) without the final joint poses; a soldier's 1.8 median against 13.4. The rest
  is the stream's delay (about 125 ms). Without fresh samples (an older build, a lost authority) the puppet is put
  toward the authority's STEER place by the MULE actor's teleport every 50 ms, at most 12 m/s (0.6 m a step), at once
  beyond 40 m, not within 0.3 m, facing its walk.
- **Hits:** a player hits the copy in their own game, which on a puppet is asleep and not the enemy that thinks. Each
  tick the game thread polls every copy's life, stamina and condition (`mod/enemyhit.h`): a drop, or a change from up to
  down, on a puppet is a hit by this game's player. It is queued (`ENEMYHIT said key 0x.. seq N life .. stamina .. cond
  ..`), sent to the authority in the ACT container and resent every 150 ms until acked (3 s at most), and the puppet gets
  back its authority's life and stamina at once (it must not die of the blow alone). The authority applies each (sender,
  seq) once to its awake copy: life and stamina lowered, never raised, not below 0.5 unless it was lower; the game's
  own defeat when the hit's condition is down or the hit takes the life (dead) or the stamina (knocked) to 0
  (`ENEMYHIT applied key 0x.. from P seq N life A -> B ... cond C`). A hit on a member that became this game's by a
  hand-over is fed to this game's own receiver and applied after 0.8 s (the old authority's acks may still arrive).
  Every game records the threat of every hit it hears for the sender (and its own at once), whether or not the member is
  its own. The authority's own hits on its awake copy are told to the others as threat-only hits (flag 4, sent 3 times,
  never applied to a life).
  Native hits (`mod/mulehit.h`, `research/mule-hits.md`; In development, 2026-12-02, not yet verified in a running
  game) replace the polling when the game's build matches the pinned bytes and vtable slots of the MULE damage
  component (`MULEHIT installed` in the log; otherwise `MULEHIT unavailable (why)` and the polling above stays). The
  mod wraps the component's record builder and its rejection predicate. On a puppet the wrap rejects every incoming
  blow, so the puppet's own life never changes, and copies the game's own 0x90-byte damage record (attack id, life and
  conscious damage, joint, impact point, normal, impulse) when the porter of this game dealt it (its actor id; a record
  without a source counts when the porter is within 60 m) and the game would have accepted it. The copy rides the hit
  (flag 8, 48 more bytes: a hit is 26 bytes, a native one 74, and the hits section is cut at 450 bytes, so at most 16
  plain or 6 native hits go in one payload; the rest waits for the next). The authority appends the record, rebuilt
  fresh with the sender's body as its damager when this game shows one, to its awake copy's queue, so the game's own
  update does the damage, the reaction and the down state (`ENEMYHIT replayed key 0x.. from P seq N attack 0x..`);
  the copy's condition is said after that update ran (100 ms or a change). Ordinary blows are replayed (rifles, shotguns,
  grenades, fists, gloves, kicks, tackle, cargo); vehicle, bola and strand attacks only send the amounts and the
  condition and take the path of the pools. A hit the authority cannot replay (the pins differ, the copy does not
  read as expected) takes the path of the pools too (`replay_failed`). On this game's own awake copies the wrap only
  records the threat. A puppet's own attack modes (close combat, throw) are cut at the source so its copied animation
  cannot hurt this game's porter; its gun's bullets are not (open). `mulehit stats` in the lab prints the counters.
- **Conditions:** the authority says each of its members' condition (up, knocked, fainted, asleep, dead) and life in
  permille twice a second and when it changes. A puppet follows after the difference has lasted 0.4 s: the game's own
  defeat with the kind (`ENEMYHIT condition key 0x.. down KIND`), which also counts it for the trap's `beaten` in
  both games. No native get-up is known, so a puppet down while its authority says up stays down and is counted
  (`ups_unsupported`); a member removed or gone is skipped. The member rows of `mstate` and `spawnmembers` carry `cond`.
- **Noticing:** a MULE made by the spawner has no camp and its visual sensor list is empty, so its own game's porter can
  stand in front of it unnoticed, and a copy woken by a hand-over has the same blindness. The mod gives an awake member
  the game's own knowledge of the Sam (`mod/muleengage.h`, `research/mule-engage.md`): two notices, PlayerVisual and
  InCombat, written into the AI's notice store with the game's `AddNotice` (the prologues pinned, the store's class
  checked). The sight rule (every 0.2 s, this game's Sam): in front (within 60 degrees) he is noticed at once within 4 m,
  in about 1 s at 15 m and more slowly out to 35 m (terrain between, sampled with the ground query, hides him); crouching
  halves those distances; behind or hidden he is heard within 6 m walking or running, 2 m crouching, 1 m standing still,
  12 m in a vehicle; a Sam that is down is neither. Suspicion fades over 4 s, a noticed member is lost after 20 s without
  seeing or hearing him beyond 60 m. A hit by this game's Sam (his threat against the member rising), `aware` `alert`, or
  the wake of an `aware` `calm` member is noticing at once; `aware` `calm` and `target` `none` are never noticed by sight.
  While noticed the notice is written again every second (every 3 s while the member fights, so it does not forget them).
  The authority says each member's engagement (calm, suspicious, fighting: its phase and `Combat`, `CombatID` and
  `Posture_Alert` records) in the conditions section, one byte; at a hand-over the new authority wakes a member whose old
  authority said suspicious or fighting (or whose claim came by threat) already noticing them, written at the wake and
  again 0.2 s later, and a member that was calm is first reset (combat notices removed, phase, timer and target cleared).
  Experimental (2026-12-02): the notice struct, the pinned calls and the reset are static readings of the image, not yet measured live.
  Lab: `muleengage notice|calm tag K member M STAMP`, `muleengage off|on STAMP` (the sight rule; hits, hand-overs and the
  notice verb stay); the `authority` lines, `mstate` and `spawnmembers` rows carry `engaged`, `noticed`, `suspicion`.
- **Payload:** one ACT payload carries it all (`mod/enemyhit.h`, `enemyact`): magic `0x41`, then sections `[u8 id][u16
  length][bytes]`: 1 animation samples, 2 hits, 3 acks, 4 conditions (each with its engagement byte), 6 able. An unknown id is skipped; a plain
  animation payload of an older build still decodes. A game with no awake copy sends hits, acks and its able too.
- **Not yet exactly like the authority:** the remaining pose difference is the stream's delay (about 125 ms); legs and
  feet differ by a few degrees where each game's ground differs.
- **Hand-over:** the game that claims a member wakes its copy (the `move.engage` wake call) from where the puppet
  stood; the old authority hears the later epoch and puts its copy to sleep. The woken copy was a puppet and took no
  blow, so it starts from what the old authority last said of the member (life and stamina in permille, heard within
  3 s): lowered to that, never raised (`ENEMYHIT carried key 0x.. from P life a -> b stamina a -> b`); without it a
  member came back to full at every hand-over and the blows that made the hand-over (threat) were lost. Life is still
  shared by the trap's `shared_life` (`traplife`).
- **A trap started again:** its members get the same keys as the last run's. Each member's authority belongs to the
  spawn that made it, so a new spawn starts over with the trap's owner at epoch 0 in every game. Before this, a game
  that still held the last run's authority took the other game's copy for the awake one while that game took its copy
  for the awake one, both stayed asleep until the stale rule (3 s), and the late stale claim could land just as a fight began.
- **Lab:** `authority [tag K]` prints a line per member: `AUTHORITY tag:K group G KIND member M key 0x.. player P epoch
  E mine yes|no handovers N claims N pin P|- heard_ms N puppet yes|no asleep yes|no steps N snaps N sleeps N wakes N`,
  `threat_pP T` per Sam with a score, `cond`, `life` and `stamina` of the copy (now/full), `sams pP:D,..` (the Sams this
  game decides with and their distance in metres to the member's place as this game knows it, `!` unable; `noplace` when
  it knows none), then `AUTHORITY N member(s), this game player P,
  poses ignored N, able yes|no`. `authority give tag K [member M] PLAYER|me|auto` pins the authority (run it in every
  game; `auto` unpins). `authority able yes|no|auto` overrides whether this game's Sam can be fought (the other games
  hear it). `enemyhit tag K member M LIFE STAMINA KIND [up|knocked|fainted|asleep|dead] STAMP` simulates this game's
  player hitting its copy of the member (next tick): on a puppet it is sent like a detected hit, on the authority's copy
  it is applied and told as threat. The ENEMYANIM line every 10 s is followed by `ENEMYHIT said N heard N applied N
  acked N dropped N threat_said N witnessed N downs N ups_unsupported N ...`. `mstate` and `spawnmembers`
  rows carry `auth`, `auth_epoch`, `auth_mine`, `puppet`, `puppet_steps`, `cond`, `engaged`, `noticed`, `suspicion`.
- **Tests:** `make -C mod authority-test` (three games: hand-over after the hold, every game agrees, hysteresis, a
  moment nearer, two claims at once, a silent authority, nobody near, the lab pin, the epoch in the key, puppet steps,
  threat, able, the lab verbs, a trap started again; 28 mutants); `enemyhit-test` (the container and its able section, resend, once-only
  application, threat-only hits, hit detection, the plan for a hit, the pools carried at a hand-over, conditions, the lab verb; 34 mutants); `muleengage-test` (the state from the fields, the notice byte by byte, the sight rule, terrain, the keep-alive, the pinned calls on fake memory, the lab verbs; 24 mutants); `trapsteer-test` (a member's poses from its own authority; mutant `TRAPSTEER_MEMBER_IGNORED`).

### Titan and whale traps

A `boss_trap` with `boss` `titan` or `whale` runs the boss in the open world without a replay, the private room or a
save load: the boss's arena objects are streamed where the porter is (`arenaload BOSS template`, `mod/arenaload.h`),
the arena's territory is kept (`catcherkeep 3` or `2`), and the fight is made at the trap's place (`catcherfar X Y Z
TYPE`, `mod/spawners.h`). `mod/bosstrap.h` is the driver; `jobrunner.h` (`ArenaWant`) says what the job wants; `mod.cpp`
(`tickArenaTrap`, on the game thread) runs each step through the same guarded functions as the lab commands, with
their gates, pins and checks. No command line is posted. The lab commands keep working beside it; an arena the lab
loaded is never given back by the driver, and the driver's load is refused while the lab holds one.

| When | What the driver does |
|---|---|
| The run is loaded, ready or under way and the porter is within `job_arena_preload_metres` (default 500 m, flat) of a titan or whale trap's place whose trigger has not fired | Loads the arena ahead (`Load`, then `Poll` once a second until the territory is listed, its body data is in and it is kept); 100 m of slack once loading |
| The trap fires | Makes the fight at the place once the arena is loaded (`Spawn`, for a titan with `path=toward`: the titan path laid from the place through the porter, so it sets off towards them); refusals are tried again every 2 s for 20 s, then said as the trap's message (the run goes on) |
| The fight runs | Nothing; the runner reads the fight's record and the boss's life by its actor id (`bossstate.h`) twice a second |
| The trap's stage ends, the run ends (finished, failed, abandoned), the job is unloaded or another is loaded, or the trap moves out of reach before it fires | Releases: `catcherat_end 107` (the fight's actor released, no cleared area), `catcherfar_drop 0`, the kept references of the boss's type given back, `arenaunload BOSS`; for a keyed fight (below) `catcherat_end 107 ID` and `catcherfar_drop 0 K` |
| A load or a Game Over (the game's loading, Game Over, Annihilation or PlayerDied flags, or the Game Over menu open) | Nothing runs until the world is back |
| The run ends while the world is going (the boss won: the Game Over flag, a load, or the porter dead, possibly before the driver's own read shows it) | Taken as a Game Over: nothing runs, the fight is not ended in this world, except a titan's (next row) |
| A titan's fight, once the Game Over shows while its world still stands (no load flag, the same porter entity and catcher manager since the boss won) | `catcherat_end 107` (this fight only, by its id), then the titan's entity out of the world (below), again every 250 ms while refused, never once a load began: left to the load, the titan is removed after its child entities and the game crashes reading one ([game_offsets.md](../../../mod/game_offsets.md#a-titan-must-leave-before-its-world-is-torn-down-2026-11-24-static--live-crash)); the rest waits for the world after it. A whale's fight is left to the load |
| The world is back after one (or the porter entity or the catcher manager changed) and has stayed loaded with the porter in it (no cutscene or event) for 5 s (`SettleMs`) | The fight it made is forgotten: its actor id names another actor there and is never released; the rest is released with every object checked again; a trap still ahead is loaded again |

- **A titan's entity:** the actor's release leaves the titan's entity in the world (live tgo1), so after every
  release of a titan fight the driver takes its entity out with the engine's removal (`0x235b8f0`), only while it is in
  the world with its titan component and its three children attached (`bosstrap::titanEntity`); the line `ARENATRAP
  titan entity ... taken out of the world: removed ...` or `... left in the world: <why>`.
- **Beaten:** a titan or whale trap's boss is beaten when its life reads at most 0.5 % while it fights or as its fight
  ends (`ArenaBeatenPercent`); a fight that ends with more life left is "left the fight", not beaten. A Game Over in
  the fight fails the run ("the titan won"). It must be fighting within 120 s of the trigger (`ArenaTrapFightMs`):
  the arena may still be streaming when it fires.
- **Release order and refusals:** each release step that refuses is tried again, backing off from 1 s to 30 s, and
  is never skipped: `arenaunload` refuses while the territory is kept or borrowed, and `catcherfar_drop` while any
  catcher fight runs. A load that does not complete in 90 s is given up and released; a refused load is not asked
  again for 30 s.
- **After a load:** the stream the mod asked for is the mod's own reference; the territory, its unit resource and the
  record are held by it and by `catcherkeep`'s references, so they outlive a load. Before any call, `arenaunload`
  checks that the streaming manager and the mod's link are the same and that the engine's entry still names the
  arena's Location and UUID; when not (a load dropped it), the receipt is cleared and nothing is called. The listing
  is taken back only where the current catcher manager lists the same object, and the record is nulled only while it
  is the mod's.
- **Several at once:** a titan trap's and a whale trap's fights may run at the same time, also from one trigger
  (`"do":[{"boss_trap":{"boss":"titan",...}},{"boss_trap":{"boss":"whale",...}}]`): one driver per boss
  (`mod.cpp` `arenaTraps`), each with its own arena load. A driver that makes its fight while another fight of the
  spawner lines runs asks for it keyed (`catcherfar X Y Z T 0 K`, K `0xfffff0` titan, `0xfffff1` whale) under the
  rules of [several bosses at once](../../../research/multiple-bosses.md#rules): at most two fights for a job, no
  ended record waiting for removal, no request while a whale has no entity yet (its controller takes the newest
  fight's parameter), a free actor of the type. Each trap is watched and beaten by its own fight's id and life
  (`jobs::Sample::arenas`, `arenaKey(trigger, boss)`); a trigger's `defeat` is done once every trap it fired is
  beaten, not when one leaves the fight. A second trap of a boss whose fight runs is refused with its message; one of
  each boss every 5 s. The first fight's data stays until no fight record is left (`C+0xc0`, research rule 3): its
  `catcherfar_drop`, give-back and `arenaunload` are refused and tried again until then, so a titan trap whose stage
  ends while the whale still fights is given back after the whale's fight. Two titans at once are a lab route only
  (`arenaload titan template pool 2`, [spawners](../../../mod/spawners.h)).
- **Convoy:** the member who sets the trap off runs the fight. The others are told (`A convoy member set off a titan
  trap: the fight is in their game only.`) and make nothing: a visitor's shown copy is the catcher command at the
  porter, which would be another boss. While the driver's fight runs, `fights` takes it as a boss fight: never
  offered, never joined. A member whose own arena was loaded ahead gives it back once the trap fired for the convoy.
- **Gates:** the `boss` tier (`job_actions`, the server's policy), `job_arena_bosses` (on in test mode, off
  otherwise), `puppet_probe` (the spawners' gate) and the game thread; every native call behind the arena load's and
  the spawners' pins. No server policy key of its own: the policy is tiered, and the titan and whale traps are boss
  tier like the catcher traps; the referee, the digest and the track are unchanged.
- **Tests:** `make -C mod bosstrap-test` (the driver on its sandbox: preload, fight, release in order, abandon, a
  refused step retried, another world, nothing in a load, the boss's win before the Game Over shows, nothing before
  the world after a Game Over settled, a titan's fight ended in its Game Over before the load and never once a load
  began or the porter changed, a whale's left to the load; mutants `BOSSTRAP_LOADING`, `BOSSTRAP_WORLD`,
  `BOSSTRAP_ORDER`, `BOSSTRAP_SKIP`, `BOSSTRAP_RELEASE`, `BOSSTRAP_LOST`, `BOSSTRAP_SETTLE`, `BOSSTRAP_DYING`,
  `BOSSTRAP_DYING_LOADING`; the titan's entity check: `BOSSTRAP_LEAVE_WORLD`, `BOSSTRAP_LEAVE_CHILDREN`), `jobs_test.cpp` `arenaTraps` (the gate, beaten by life, the
  want ahead and in the fight, refusals, abandon and unload, the convoy; mutants `JOB_ARENA_LIFE`, `JOB_ARENA_UNGATED`,
  `JOB_ARENA_VISIT`), `arenaload_test.cpp` (the entry dropped at a load: `ARENALOAD_ENTRYGONE`), `spawners_test.cpp`
  (the give-back of one type: `SPAWNERS_GIVEBACK_TYPE`), `test_jobs_world.py` `bosstraps` (the fake world's arena:
  preload, fight, beaten, release; a Game Over and its load, the titan's fight ended in the Game Over; the failed result before the world changed, the gap
  after the Game Over menu and the load: nothing asked until the world settled; abandon; a convoy; mutant builds
  `MOD_MUTANT_ARENA_TRAP_OFFERED`, `MOD_MUTANT_ARENA_LOST`).

## Interfaces as built

Phase 1, part A (the format and the mod's runner, branch `feat/jobs1`). The server side builds against these.

**Code.** `mod/jobs.h/.cpp` (namespace `mod::jobs`, pure): `parse`, `canonical`, `rulesText`, `digest`/`digestHex`/
`digest32`, `localId`, `tier`, `writesSave`, `importRoute`, `encodePaste`/`decodePaste`, `Runner`, `Team`,
`encodeTrack`/`decodeTrack`, `verify`. It needs `mod/route.cpp`, `world/json.h` and Monocypher's SHA-512
(`vendor/monocypher/monocypher.c`, `monocypher-ed25519.c`): the server links `../mod/jobs.cpp ../mod/route.cpp $(MONO)`.
`mod/jobaction.h/.cpp`: action kinds to command lines, tiers, gates (mod only).

**The document** (format 4; 5 where something of it is wild: a force, a machine, `powers`, `tar`, a `gate`, the objective `outlast`, a monster with the option `lead`, arms and gear; 6 with bases, a shoot-out, light, people, cameras, signs, pick-ups or scenery that moves; 7 with a strand, a shove, a portal, catching each other or an escort; 8 with a rope from one to the next, shared pain or [cargo of one's own](#cargo-of-ones-own). A job is written as the lowest that holds it and keeps its digest (`formatOf`); an older OpenStrand says that it needs a newer one). Required: `format`, `name`, `start`, `stages`; every other field has the default below,
and `id` missing is the local id. Keys may come in any order; an unknown key anywhere is refused. What a job places is in
`objects`; a trigger's `place` action names them, so one object can be moved, named and changed on its own. A document of
formats 1 to 3 is read as well and written as format 4: each old `spawn` action becomes an object (`o1`, `o2`, ... in the
order met) and a `place` action. Its digest changes with that; a server that reads an old world file moves the job's
runs and boards to the new digest.

| Field | Type, range, default |
|---|---|
| `id` | 12 characters `0-9 a-z`, or `local-` and 8 hex digits (`localId`: CRC-32 of the rules text without the id) |
| `version` | 1..1000000, 1 |
| `author` | null or `{"key": 1..128 printable, "name": 1..24 characters}` |
| `forked_from` | null or `{"id","version","author"}` |
| `name`, `text` | 1..48 and 0..280 characters of [player text](../formats.md#player-text) |
| `kind`, `content` | `"player"` (default) with `content: null`, or `"story"` with `content: {"catalogue", "entry"}` ([Story jobs as built](#story-jobs-as-built)) |
| `modes` | non-empty, from `"coop"`, `"race"`, `"hostile"`, each once; canonical order coop, race, hostile; default coop and race (never hostile) |
| `team` | `{"min": 1..32, "max": min..32}`, 1 and 8 |
| `start` | `{"at": [x,y,z], "radius": 2..50 (10), "cases": 0..40 (0), "give": [] (at most 4 `{"item": a crate of `mod/cargokinds.h`, "count": 1..20}`, 40 in all), "countdown": true}`; a story job may give `null` (or leave it out): started where the porter is, by the countdown |
| `route` | null, or `{"points": "DSR1-…" (2 or more points), "width": 2..100 (10), "must_follow": true, "grace": 0..60 (5)}` |
| `paths` | at most 16 patrol routes `{"id", "points": "DSR1-…" (2 or more points), "mode": "loop"\|"pingpong"\|"once" (loop)}`, re-encoded as `Path`; a spawn's `move.route`, a person's `walks` and a piece of scenery's `moves` name one |
| `checkpoints` | at most 200 `{"id", "at", "radius": 2..50 (10), "name": 0..48 ("")}`; `"gate": {"yaw": 0..359, "tilt": 0..90, "up": 0..2000}` makes one a ring in the air, its middle so many metres over `at`, that has to be gone through (`mod/gate.h`) |
| `powers` | null, or what everyone is and can do: `{"leap": 0 or 10..1000 metres (0), "again": 0..5 leaps in the air (0), "glide": false, "size": 25..600 percent (100), "giant": 0 or 150..800 percent, for whoever starts it (0), "strand": 0 or 20..300 metres (0), "shove": 0 or 3..100 metres (0), "tied": 0 or 5..60 metres from one player to the next (0), "pain": 0 or 10..100 percent of what another loses of his blood (0)}` (`mod/leap.h`, `mod/giant.h`, [party.md](../../design/party.md)) |
| `tar` | null, or tar that comes `wait` 0..3600 seconds (20) after the start in one of these ways: `{"from": -1000..3000 metres over the start (-3), "to": over that (500), "rise": 1..600 metres a minute (10)}`; `{"ground": true}`, all bare ground, with a `rise` as well if wanted (0); `{"spread": 10..6000 metres a minute}` from the start over the land, alone. Whoever it has for 1.5 s is out (`mod/jobs.h` `Tar`, `mod/tarsea.h`) |
| `areas` | at most 64 `{"id", "circle": {"at", "radius": 2..500}}` or `{"id", "polygon": [[x,z]…] 3..32 corners, "y": null or [low, high]}`; either with `"capture": true` (a zone) or `"side": 1..4` (a base) |
| `objects` | at most 1000 `{"id", "asset": a [spawn registry](spawn-registry.md) kind, "count": 1..the kind's ceiling (`spawnkinds.h` `limit`), "at", "behaviour": "hold"\|"roam"\|"toward" (roam), "spread": 0..500 (the kind's own), "options", "name": 0..48, "group": an id}`; `name` and `group` are the player's own and not part of the digest. A building (`mod/buildkinds.h`), a vehicle, cargo or weather has `asset`, `at` and what fits it (`yaw`, `radius`) only. Cargo to deliver is made once for everybody in the run, by the first of them to come within 300 m of its place; the others have it through the case ledger, and it is gone with the last one out ([A job's crates](../../design/case-ledger.md#a-jobs-crates)). The game's own scenery is `{"id", "asset": "scenery:PIECE" (mod/scenerykinds_data.h), "at": the middle of its foot, "yaw": 0..359, "lift": -500..2000 decimetres (0), "tilt": -90..90 degrees, its front up (0), "shine": a colour or "off" ("": a lamp shines, nothing else does)}`; the colours are in `mod/lampkinds.h`, and one a game does not know is the first of them there. All of these stand while the job is loaded and no trigger names them, but for scenery that moves: `"moves": {"as": "slide"\|"door"\|"bridge"\|"round"\|"mill"\|"wheel", "on", "side", "up": decimetres as it faces (slide: -2000..2000; round: `on` 0..2000, how far off the middle of its circle is), "turn": -360..360 degrees on the way (door, bridge 90) or in `seconds` (round, mill, wheel 360; not 0), "far": its hinge is at the other edge (door: the right, bridge: the front), "seconds": 1..600 one way or a round, "wait": 0..600 at both ends, "after": 0..600 before it begins}`, or along one of the job's `paths` `"moves": {"as": "route", "path": an id of `paths`, "pace": 5..600 decimetres a second (40), "level": true to stay level where it climbs (false), "train": true to follow it by itself as far behind as it stands (false: as one with whatever names the same path), "with": 4..60 metres (left out: it goes by itself; then without "wait" and "after": it only goes on while somebody is so near to it, [party.md](../../design/party.md)), "wait", "after"}` (format 7; `mod/track.h`) (`mod/movekinds.h`, [moving.md](../../design/moving.md)); a trigger that names it in `move` tells it, and then it moves only when it is told. A force (`mod/forcekinds.h`: `low_gravity`, `high_gravity`, `well`, `repulsor`, `updraft`, `slipstream`, `launch_pad`, `cannon`; at most 64) has `radius` and `strength`, and where it points `yaw` and `tilt`. A vehicle may have `"machine": {"jets": 0..100 metres a second each second, "wings", "hover", "wheels": 5..80 tenths of its own size (10), "train": 0..20 wagons, "changes"}`. Arms and gear (`mod/cargokinds.h`, `own`: `rifle`, `blood_bag` ...; at most 60 things) are cargo that every player's game makes for itself: `"count": 1..8 (1)`, `"back": 0 or 10..600 seconds until another lies there (0)`; they never count for a delivery. A titan, whale, quad or octopus may have the option `"lead": "ride"\|"boss"` |
| `stages` | 1..32 `{"id", "any": false, "objectives": [1..8]}` |
| `finish` | null or `{"at", "radius": 2..50 (10)}` |
| `restrictions` | at most 16 `{"rule", "on": "fail", "who": "each", …}`: `corridor` (needs `route.must_follow`), `no_vehicles`, `time_limit` (`"seconds"` 1..43200), `min_cases` (`"cases"` 1..40), `no_death`, `no_down`, `no_caught`, `no_fast_travel`; `on: "penalty"` needs `"penalty"` 1..3600 s. Phase 2 rules are refused "not checkable in this build" |
| `triggers` | at most 500 `{"id", "when", "also": [1..7 more conditions] (left out: none), "who": "first", "once": true, "every": 0 or 10..3600, "do": [1..8 actions]}`; `once: false` needs `every`. With `also` it fires once `when` and each of them has come true at some time in the run (`enter`, `checkpoint`, `stage`, `after`, `cleared`; `once` only; what any member of a convoy did counts). `cleared` may have `"beaten"`: so many of its members are enough |
| `pvp` | null (shove only), or `actions` listing `shove` and/or `battery`, each once; `friendly_fire` must be false |

Ids (`paths`, `checkpoints`, `areas`, `objects`, `stages`, `triggers`): 1..16 of `a-z 0-9 _ -`, unique across the whole job; `start` and
`finish` are reserved. Positions: three numbers (polygon corners two), within 200 km, stored in quarter metres.

Objectives (one kind key each): `{"reach": [ids], "order": true, "by": "any"|"all"}`, `{"follow": true}` (needs a
route), `{"deliver": {"cases": 1..40, "to": "finish"|checkpoint id, "each": true (left out: together), "condition": 1..100 (left out: any; format 8)}}`, `{"defeat": trigger id}` (a trigger with a
`boss_trap` or `arena` action, or a `place`: done once every group of its traps is beaten, read from the
registry as `Sample::spawns`; a release or a lifetime's end is not a defeat), `{"survive": {"seconds": 1..43200, "in": area id or null}}`, `{"hold": {"area": id,
"players": 1..32, "seconds": 1..43200}}`, `{"outlast": true}` (done when nobody else is left in the run), `{"escort": "ID"}` (a piece of scenery whose `moves` has `with` is at the end of its route), `{"story": true}` (a story job only: exactly one, in its first stage).

`when` (one condition key): `{"enter": area}`, `{"leave": area}`, `{"checkpoint": id}`, `{"stage": id, "at":
"start"|"end"}`, `{"after": seconds, "since": "start"|"stage"}`, `{"down": true}`, `{"caught": true}`,
`{"cases_below": 1..40}`, `{"near": 20..400}` (a runner is within so many metres of something the trigger places; Strandbox gives it to
an enemy placed with no trigger, at 200), and `{"cleared": trigger id}` (another trigger with a `place`: true once every
group of its traps in this game is beaten, waves and respawns included; the runner takes it only for a trap this run set
off; a server's replay of a track does not see it).

Actions (one kind key and `"where": "self"|"team"|"one"`, default `self`): `{"message": text 1..120}`, `{"marker":
{"at", "seconds": 5..600}}` (message tier), `{"rain": {"seconds": 10..600}}` (weather), `{"alarm": true}` (enemies: every
calm camp, `mule 9`), `{"mules_to": {"east": 1..50}}` (enemies: the nearest walking MULE that many metres east,
`mulegoto`; a place is not reachable by the existing handler), `{"mule_trap": {"count": 1..8, "at"}}` (enemies: a MULE
trap, `mulereinforce N X Y Z`), `{"boss_trap": {"boss": "catcher"|"octopus"|"quad"|"whale"|"titan"|"higgs"|"cliff",
"at"}}` (boss: a catcher kind is `catcherat X Y Z TYPE`, type 8 any, 0 octopus, 1 quad, which the game starts only inside
a loaded BT area; a whale or the titan runs through the arena load ([Titan and whale traps](#titan-and-whale-traps));
Higgs and Cliff are refused "needs the open-world spawner" until one exists), `{"arena": {"replay": 287..298}}` (boss, fallback), `{"catcher": true}` (boss, writes the
save), `{"succeed": text}`, `{"fail": text}`, `{"stage": id}` (message), and `{"place": [object ids, each once]}` (boss for a boss kind,
else enemies: any [spawn registry](spawn-registry.md) kind; a behaviour the kind does not take is refused, a BT area's
spread is its radius, 10..500; a kind refused in this build is accepted and refused when it would run, with its reason). `options` (`trapopts.h`, the [trap options](spawn-registry.md#trap-options)):
an object of options by name, a group's members in one object (`{"move": {"radius": 25}, "weather": "off", "until":
{"seconds": 600}}`), each option once; an unknown option, a value out of its range, an option of another kind, a
`move.radius` without hold, `move.route` without `move.mode` `route` (or the reverse) and a route to no path are
refused; an option whose effect is not built is accepted and refused when the trap fires ("not built yet: NAME=VALUE").
The canonical form writes only the options not at their default, in the table's order, and no `options` when there are
none. Phase 2 kinds (`spawn_mules`, `bt_area`, `spawn_boss`, `spawn_vehicle`,
`weather`, `time`) are refused "needs the open-world spawner".

**Canonical form and digest.** `canonical`: every field in the order of the table above (and the order shown in the
first example for nested objects), no whitespace, defaults written out; numbers: integers plain, positions as the
shortest decimal of the quarter metre (`%.2f` with trailing zeros and point removed, `-0` as `0`); the route's points
re-encoded as a DSR1 string named `Job` with no author and default rules. `rulesText`: the canonical form without
`name`, `text`, `author`, `forked_from`, `version`. `digestHex`: the first 16 bytes of SHA-512 of `rulesText`, lower-case
hex. `digest32`: its first 8 hex digits as a number (0 becomes 1); it is the signals' serial.

**Paste string.** `DSJ1-` and Crockford base32 (as DSR1) of: CRC-32 (4 bytes LE) of the rest, then the canonical JSON
compressed: a stream of tokens, a byte `0..127` = that many + 1 literal bytes follow; a byte `128..255` = a match of
length `(byte & 127) + 3` at a distance given by the next two bytes (LE, 1..65535) back in the output.

**Convoy signals** (`core/broadcast.h`, SIGNAL as pings, 44 bytes): serial = `digest32`; place = where the sender stands
(within `PingReachMetres` of the server's place); target (u64): bits 0..23 the convoy id (`Runner::teamId`: 24 bits of
a mix of the starter's relay id and `digest32`, never 0; JobJoin may carry 0), bits 24..31 JobJoin's mode (1 coop, 2
race, 3 hostile) / JobEvent's kind (1 started, 2 checkpoint, 3 stage done, 4 trigger, 5 delivered, 6 objective done, 7 breach,
8 area in, 9 area out, 10 finished, 11 failed, 12 trap life, 13 trap cleared, 14 trap gone) / JobLeave's reason (1 abandoned, 2 failed out, 3 finished, 4 left),
bits 32..47 the argument (JobJoin: the runner's state, `stateName` order), bits 48..63 JobEvent's sequence (from 1, per
player and run; 0 for the others). The relay (`world/relay.cpp`, built here): JobJoin to the players near who are shown
the sender. A JobJoin naming a convoy (at the countdown) makes its sender a member: of the group of a member near them,
or of a new group. A member's JobEvent and JobLeave go to the players near who are shown them and to every member of
their group (anywhere on the server); a JobLeave ends their membership. Naming a convoy in a JobEvent does not join it:
a non-member's events reach only the players near who are shown them, and the glue (`mod/jobrunner.cpp`) takes a
convoy's events only from players whose JobJoin at the countdown named it. Their own rate: the mod sends one every 250 ms
and 120 a minute; the server takes up to 8 in any second and 120 a minute per player (two that left 250 ms apart can
arrive closer, and a refused JobEvent is lost to the convoy), apart from the pings' rate. Never across a link.

**The mod's side** (`mod/jobrunner.h/.cpp`, the glue; `tickJobs` in `mod.cpp`). Config: `jobs` (off; on in test mode;
needs the game provider and `game_thread`), `job` (a job to load at the start: a `DSJ1-` or `DSR1-` string, or a file
name of the mod folder's `jobs\` without `.dsjob.json`), `job_mode` (`coop`, `race`, `hostile`), `job_actions`, `job_saves`,
`job_arena_fallback` (off), `job_arena_bosses` (on in test mode), `job_arena_preload_metres` (500). The command file `puppet.job` (through `commands.h`, so the menu and the editor can post the
same lines): `load NAME [coop|race]`, `go` (start together: the convoy's `team.min` counted from JobJoin, then RaceStart
with serial `digest32`; alone and offline a countdown in this game only), `abandon`, `unload`, each with the run's
stamp. Actions go to `puppet.cargo` as `rain N`, `mule 9`, `mulegoto CM`, `catcher 0`, `privateroom 1` then
`replaycode CODE`, `catcherat X Y Z TYPE` and `mulereinforce N X Y Z K` (spawners.h; metres in the game's axes, x and y on
the ground, z up, from the job's presence axes; K a key of the trap's own). A trap is cleaned up when the stage it fired
in (the stage running when its trigger fired, also when the same sample ends that stage) ends, or the later stage whose
`defeat` names its trigger (a trap set off by the checkpoint that ends its stage, beaten in the next: that stage's,
whichever sample fired it; `jobrunner.h` `Glue::trapStage`), or the run ends
(finished, failed, abandoned, unloaded): `catcherat_end 101` (that trap's fight ended, the cleared spheres it adds taken
out, so the save keeps none) and `mulerelease 0 K` (that trap's MULEs only). Cleanup lines run while riding or in a game
event and wait out a load. The spawner handler's refusal (outside a loaded BT area, no patrol path, no fight made, ...)
is the trap's message in the info log and `refused`; the run goes on. A catcher boss trap is beaten when the game's
catcher fight (spawners.h `readFight`) ran and stopped without a game over; that completes a `defeat`. `mod_status` has `job`: `on`, `state`, `id`, `version`, `digest`, `mode`, `stage`,
`stages`, `elapsed_ms`, `result_ms`, `penalty_ms`, `reason`, `team`, `together`, `members`, `active`, `events_out`,
`events_in`, `queued`, `dropped`, `arena_step`, `breaches`, `cases_verified`, `fired`, `posted`, `refused`, `reached`.
The mod log has `JOB ...` rows (`JOB result finished|failed|abandoned MS ms`; `JOB brought N of M to PLACE, K by him` whenever a delivery's count changes). The caption: the common telop at
y 760 while no other caption is up, hidden before each show (also when Strandbox's caption has the telop: one owner of
the common telop between the two), at most one show a second and only when the text changed
(the clock in whole seconds; live 2026-11-23: shown four times a second, the game's telop queue grew under its HUD task and the
game crashed); the next place, the finish and `marker` actions on the HUD's pings set (ids tagged
`0x4a42`).

**The mod and the server** (`mod/jobclient.h/.cpp`, 2026-11-23): with `job_token` (the launcher's job token, sent as
`X-Coop-Job-Token`) and `online_server`, the mod reads `GET jobs` at the start and takes its `policy` over the config
(`job_actions`, `job_saves`, `job_fallback`; a loaded job above it is unloaded); `puppet.job fetch ID [coop|race]`
loads a published job (`GET job?id=`), `list` logs the list, `board` the loaded job's board, `like` likes it,
`publish NAME` publishes `jobs\NAME.dsjob.json` as its `DSJ1-` string (the token must allow publishing; refused here
when the policy says `nobody`). A run of a published job is reported: `job-run-start` when it starts running (after the
countdown, or on leaving a free start; `team` the convoy id for a start together, 0 for a free start), its own
events `{seq,kind,arg,ms}` (ms on the run's clock) at most 64 a call and one
call a second (again after a 429), and `job-run-result` once (`finished` with the `DJT1-` track, `failed`, or
`abandoned`, also when another job is loaded or the job is unloaded). A run is told from the next by a number the glue
gives each load, never by the runner's address. A call posted while 64 wait is answered at once as "no answer" (status
0), so a report never waits for an answer that will not come. The verdict (`verified`/`track-only` with the place and likes, or
`refused` and why) is said in the info log, shown in the caption after the time and logged as `JOB verdict ...`. A
convoy member's track holds only their part: `verify` in `coop` checks the rules over it and that the claimed time is
not longer than its span (the convoy's objectives are not in one track). The digest a run names is the document's as
given (`Runner::digest`): the rules a mode adds to the runner's own copy (a race's `no_fast_travel`, a line's corridor)
are not part of it (live 2026-11-23: a race's run start was refused, "job digest does not match version"). Before this round the text below held:

**What the mod did not do in part A**: the run calls (`job-run-start`,
`-event`, `-result`), the job token, likes, the board. Until then the tier limit comes from the config:
`job_actions` (`message`, `weather`, `enemies`, `boss`; default `enemies`, `boss` in test mode) and `job_saves`
(default off); the launcher is expected to set both from the server's policy (proposed: `GET …/coop/jobs` answers
`"policy": {"jobs", "job_actions", "job_saves", "job_board"}`). The run's result for the server would be
`{"run","outcome":"finished"|"failed"|"abandoned","ms","events":[{"seq","kind","arg","ms"}],"track":"DJT1-…"}` with the
kinds named as above (`started`, `checkpoint`, `stage`, `trigger`, `delivered`, `objective`, `breach`, `area_in`,
`area_out`, `finished`, `failed`). `team` in `job-run-start` is the convoy id (integer, 0 alone).

**Track** (`DJT1-`): base32 of `u32 digest32 | u32 claimed ms | u16 points |` per point `u32 ms/100 | i32 x*2 | i32 z*2 |
i16 y | u8 flags` (1 vehicle, 2 suspended, 4 the story entry's end reached), positions relative to `start.at`, at most
1024 points. `verify(job, track,
mode, together)` replays it ("" when it holds).

## Interfaces as built: the server

Phase 1, part B (branch `feat/jobs1-server`): `world/jobs.h`, `jobs.cpp` (the store, the API, the referee) and
`job_document.cpp` (the adapter to the shared core: `parse`, `canonical`, `digestHex`, `tier`, `writesSave`,
`usesFallback`, `importRoute`, `encodePaste`/`decodePaste`, `decodeTrack`, `verify`, `Runner`). There is no second
parser: the server builds `../mod/jobs.cpp` and `../mod/route.cpp`. The calls and the referee are in
[server-api.md](../server-api.md#jobs-coopjob), the policy in [server-rules.md](../../hosting/server-rules.md); what
the mod needs from them:

- **Policy.** `GET …/coop/jobs` answers `"policy": {"jobs", "job_actions", "job_saves", "job_fallback", "job_board"}`
  (the launcher sets the mod's `job_actions`, `job_saves` and `job_arena_fallback` from it). Tiers: `message` (messages,
  markers, the run's own `succeed`/`fail`/`stage`), `weather` (timefall), `enemies` (MULE traps: `alarm`, `mules_to`,
  and `spawn` of a kind that is not a boss), `boss` (boss traps: `boss_trap` by open-world spawning, `spawn` of a boss
  kind, the `catcher` action, and the `arena` fallback). `arena` also needs `job_fallback=on` (off in every preset) and
  `catcher` needs `job_saves=on` (off in every preset). The server reads documents with the same parser. The
  list and `GET job` name each job's `traps` (`boss_trap`, `mule_trap`, `arena`, `catcher`, `spawn`) and
  `tier`. A job above the server's settings is refused at publish and at `job-run-start` (403).
- **The job token.** `POST …/coop/job-token {"player", "publish": true|false}`, signed under keys (the launcher, before
  the game starts); the game sends it as the header `X-Coop-Job-Token`. Without `publish` it may start runs, send
  events and results and like; with it, it may also publish (Strandbox). Lifetimes as the notice token's.
  The launcher's [publishing setting](../launcher.md#job-publishing-opt-in) fetches this credential and enables
  `jobs` and `strandbox` for the group game; it is off by default.
- **A run.** `job-run-start {"id","version","digest","mode","team"}`: `team` is `Runner::teamId` of the start together
  (integer, 0 alone); call it when the run starts (at the go of a countdown: the server's start is the common one for
  ranking). Answers `run` and `server_ms`. Events `{"seq","kind","arg","ms"}` with the kinds named as in "Interfaces as
  built", at most 64 a call and one call a second; the answer carries the server's `stamps` (`{"id","server_ms"}` for
  each checkpoint and the finish its relay place entered). `job-run-result {"run","outcome","ms","events","track"}`
  once; `track` a `DJT1-` string of `encodeTrack` (required for `finished`), `ms` its claimed time. A 403 ends the run
  (`verdict: "refused"`, `reason`); the answer otherwise has `verdict` (`verified` or `track-only`), `place` (0: not
  ranked), `likes` (1 for a convoy finisher) and `convoy` (the members' names).
- **Sharing.** `GET …/coop/job?id=&version=` answers the canonical `job` (save it as `<name>.dsjob.json`) and its
  `paste` (`DSJ1-`). `job-publish` takes either, or a `DSR1-` line.
- **Not done:** the OpenStrand link (jobs are not
  carried over one) and the launcher's tab.

## Strandbox as built

Phase 1 of section 4 (branch `feat/strandbox`): `mod/jobeditor.h/.cpp` (namespace `mod::jobeditor`, pure) and its glue
in `mod.cpp`. Config `strandbox` (off; on in test mode when `jobs` is on; needs `jobs`), `strandbox_key` (117, **F6**,
when `strandbox` is on, else 0; 0 turns it off): the key shows and hides Strandbox, or opens the last or a new draft,
without the debug menu (mutant build `MOD_MUTANT_STRANDBOX_KEY_MENU`; config mutant `CONFIG_STRANDBOX_KEY_DEFAULT`). How
to use it: [strandbox.md](strandbox.md).

**One source of truth.** The draft is a `jobs::Job`. After every edit the editor writes the canonical document (a
draft never published carries its local id) and parses it again with `jobs::parse`; the parser's sentence is the
problem shown ("! trigger t1: area a1 does not exist"). Save, copy, publish and the dry run are refused while there
is a problem. The editor's own check: a stage with no objective is "nothing to do yet".

**A managed draft.** A job made in Strandbox has one stage whose objectives are derived after every edit: `reach`
every checkpoint in the order placed (`order: true`, `by: any`), then `follow` the line when one is recorded. The
start and the finish are the line's first and last points (the finish's radius is a picker; the start can be set
elsewhere). A document opened with other stages or objectives keeps them (not managed): new checkpoints are not added
to its stages.

**The edit lines** (`puppet.job`, `edit VERB ARGS STAMP`; the telop posts the same lines; positions are where the
porter stands):

| Verb | Arguments |
|---|---|
| `new` | a new draft, the start here |
| `open` | `NAME` (`jobs\NAME.dsjob.json`), `server ID`, `paste` (the clipboard), `last`, or a `DSJ1-`/`DSR1-` string |
| `show`, `hide`, `close`, `undo` | the telop; the last 32 edits can be undone |
| `name`, `text` | the rest of the line |
| `mode M` | 0 convoy, 1 race, 2 both, 3 race and hostile, 4 all three |
| `hostile SHOVE BATTERY` | each 0 or 1; chooses the allowed hostile actions, with team friendly fire off |
| `team MIN MAX` | 1..32 |
| `fork` | a published job made the player's own (`forked_from`, no id) |
| `rec start\|stop\|undo`, `line clear` | record the line (continues an existing one); undo cuts the last 50 m |
| `width W`, `follow 0\|1`, `grace S`, `finish R` | the line's corridor, must follow, grace, the finish's radius |
| `start R`, `cp R` | the start, a checkpoint (`c1`, `c2`, ... named "CP n") here with this radius |
| `cphere N`, `cpdel N` | checkpoint N (1-based; 0 the nearest) moved here, deleted |
| `cpname N NAME` | checkpoint N named (up to 48 characters; no name: "CP N") |
| `cpmove N`, `cplater N` | checkpoint N one earlier, one later |
| `area R`, `areadel N` | a circle here (2..500 m); area N deleted (0 the nearest) |
| `poly start`, `corner`, `undo`, `cancel` | a polygon placed corner by corner where the porter stands (3 to 32, kept to a quarter metre; the same place twice is refused) |
| `poly close [HALF]` | the polygon becomes an area; HALF 1..500: a height band of the porter's height minus and plus HALF; refused with its corners in a line or two in a row at one place, noted when it crosses itself (the web editor's checks) |
| `poly move N K`, `ins N K`, `del N K` | corner K of polygon N (0 the nearest polygon) moved here, a corner added after it here, deleted (3 stay); the same checks |
| `band N HALF` | polygon N's height band from the porter's height; HALF 0 takes it off; refused for a circle |
| `arena REPLAY WHEN WHICH S` | an arena trap (jobs.h `ReplayFirst`..`ReplayLast`; a replay not verified in the story catalogue is refused with its reason); the result says it needs `job_arena_fallback`; `defeat` takes an arena too |
| `trigwho N WHO`, `trigevery N S` | trigger N (0 the last): who 0 first, 1 each, 2 all, 3 team; every S s (0: once, else 10..3600) |
| `trigwhen N WHEN WHICH S` | trigger N's condition; WHEN 7 a stage starts, 8 a stage ends (WHICH its number, 0 the last), 9 cases below (S the cases) |
| `actadd KIND N ...`, `actdel N M`, `actwhere N M WHERE` | an action added to trigger N (at most 8): `message TEXT`, `rain S`, `marker S AT`, `alarm`, `catcher`, `mules EAST`, `boss KIND AT`, `mule COUNT AT`, `spawn KIND COUNT BEHAVIOUR SPREAD AT`, `arena REPLAY`, `succeed TEXT`, `fail TEXT`, `stage N`; action M deleted (a trigger keeps one); who it reaches (0 self, 1 team, 2 one) |
| `stageadd`, `stagedel N`, `stageany N 0\|1` | a stage added (the draft then has its own stages: the first keeps its objectives and is no longer rebuilt), deleted (one stays), any or all objectives |
| `obj reach S ORDER ALL N...`, `follow S`, `deliver S CASES TO`, `defeat S TRIGGER`, `survive S SECONDS AREA`, `hold S AREA PLAYERS SECONDS`, `objdel S K` | objectives of stage S (own stages only; checkpoints and areas by number, TO 0 the finish, AREA 0 anywhere); `finishhere R` sets the finish (own stages) |
| `story ENTRY` | the draft becomes a story job of a catalogue entry (`order-HEX` for a standard order by its id; not verified: refused with the reason); no line, start, finish or checkpoints of its own, rules and triggers on top |
| `boss KIND WHEN WHICH S [AT]` | a boss trap: KIND 0 catcher (any), 1 octopus, 2 quad, 3 whale, 4 titan; 5..6 Higgs, Cliff are refused "needs the open-world spawner" |
| `mule COUNT WHEN WHICH S [AT]` | a MULE trap of 1..8 |
| `spawn KIND COUNT BEHAVIOUR SPREAD WHEN WHICH S [AT]` | a spawn trap ([spawn registry](spawn-registry.md)): KIND the registry's index (`spawnkinds.h` order), COUNT 1..the kind's ceiling, BEHAVIOUR 0 hold, 1 roam, 2 toward, SPREAD 0 the kind's own; a refused kind is refused with its reason |
| (every place "here") | the porter's place in the presence axes, their height as y (posted as the game's z); refused while their height is still changing (a fall: `HeightWatch`, more than 1.5 m within 1.5 s), so no trap or checkpoint keeps a height they only passed through |
| `message WHEN WHICH S TEXT`, `rain SECONDS WHEN WHICH S` | a message (`where: team`), timefall |
| `spawnopt N OPTION VALUE` | an option of trigger N's spawn (0: the last spawn trap): OPTION its name or its `trapopts.h` index, VALUE its text (JSON-quoted for names with spaces, e.g. `spawnopt 0 player "Porter D"`), or a number (an enum's index, a patrol route's number; -1 or `-`: back to its default); `move.route` sets `move.mode` route too, and taking either away takes both |
| `rec path`, `pathmode N M`, `pathdel N` | record a patrol route (`r1`, `r2`, ...; `rec stop` keeps it); route N's mode (0 loop, 1 pingpong, 2 once); route N deleted (0 the last; refused while a spawn walks it) |
| `trigdel N` | trigger N (0 the last) |
| `rule ROW ON VALUE PENALTY` | ROW 0 no_vehicles, 1 time_limit (VALUE s), 2 min_cases (VALUE), 3 no_death, 4 no_down, 5 no_caught, 6 no_fast_travel; ON 0 off, 1 warn, 2 fail, 3 penalty |
| `dry`, `back`, `goto` | the dry run, its end, the test-mode teleport to the start (`puppet.ride goto`) |
| `save`, `copy`, `publish` | `jobs\draft-SLUG.dsjob.json`; the `DSJ1-` string; `job-publish` with the job token (the server's id goes to the draft that was published; a draft opened, made or forked since keeps its own) |

WHEN: 0 enter an area, 1 leave an area, 2 reach a checkpoint, 3 after S seconds from the start, 4 down, 5 caught, 6 a
spawn trap cleared (WHICH: its trigger's number, 0 the last spawn trap); `defeat N`: the managed stage's
`defeat` of trigger N's trap (0 the last trap; again: taken out);
WHICH: the area's or checkpoint's number (0 the last placed). AT: 0 here, N at checkpoint N. Each trigger is `who:
first`, `once: true`; ids `t1`, `t2`, ... never reused while their item exists.

**The telop.** Title "Strandbox" and the page; level 0 the twelve pages (Stages, Actions and Story after Share), level 1 a page's rows (eight shown), level 2 a
row's number pickers (Left/Right step, PgUp/PgDn ten steps), level 3 typing a text row. Under the rows: what the page
holds, the summary line, up to two problems and the last three edits. Drawn on the common telop as the job's caption is
(`jobrunner.h` Caption: hidden before each show, at most one show a second, only on a change); the job's caption and the
debug menu yield to it. Hidden during a game event, chat typing, spectating and the
dry run.

**The dry run.** `dryRunDocument`: the draft with `team.min` 1 and `start.countdown` true, loaded into the runner in
its first mode (refused while another job is under way). At the start the mod starts it itself with the 5 s countdown
in this game only (as `puppet.job go` alone and offline). Its actions run as in a real run. The draft cannot be changed
meanwhile; it can be saved, copied and published. When the run ends, the result is logged (`STRANDBOX dry run finished
in M:SS.s`), the job is unloaded and the editor shown again after 3 s; `back` stops it at once (the job unloaded, its
traps' cleanup lines posted).

**Tests.** `mod/jobeditor_test.cpp` (pages and pickers post the edit lines; the line, points, areas, traps, messages,
rules, undo; problems shown and fixed; the documents parsed back identical; the dry run's document finishes in the
`Runner` with its MULE trap; the paste string has the same digest; HUD places; a publish answer goes to its own
draft), five mutants (`STRANDBOX_NO_CHECK`, `STRANDBOX_SAVE_INVALID`, `STRANDBOX_TRAP_ANY`, `STRANDBOX_UNDO_KEEPS`,
`STRANDBOX_PUBLISH_ANY`); `mod/test_strandbox_world.py`
(the real mod in the fake world through the real `openstrand-server`: opened from the debug menu, keys, a line walked, two
checkpoints, an area with a message, a MULE trap, save, copy, the dry run to the finish, publish, the server's document;
off without `strandbox`, mutant build `MOD_MUTANT_STRANDBOX_UNGATED`); `unit.cpp` (the config; `CONFIG_STRANDBOX_DEFAULT_ON`).

**Polygons, stages, actions, story** (2026-11-29, game-free and fake-world tests only; live test: `strandbox-editor` in
`docs/status/features.toml`). A polygon is placed through the editor's `poly` verbs (the pending corners are HUD markers
and in `status`); a band is the porter's settled height ± a picker (`HeightWatch` as for any place). A managed draft
stays managed until `stageadd`: then its stages are the author's (`managed_` false, shown "its own stages"), the first
stage keeps its objectives, and `obj`, `stageany` and `finishhere` work; the draft never becomes managed again in the
session (opening a one-stage document does). A trigger's `who`, `every`, condition and several actions are edited by
index (0 the last); a `defeat` objective is kept only while its trigger still has a spawn, boss trap or arena. A story
draft is `jobs::storyJob` of the entry, unmanaged; the verbs that would give it a line or places are refused. New tests
in `mod/jobeditor_test.cpp` (polygons and bands, names, who and every, actions, stages, arena, story, every row's verb
known) and twelve more mutants (`STRANDBOX_POLYGON_SAME`, `_POLYGON_LINE`, `_ARENA_ANY`, `_MANAGED_EDIT`, `_EVERY_ONCE`,
`_STORY_PLACES`, `_ACTION_LAST`, `_DEFEAT_KEPT`, `_STAGES_REBUILT`, `_BAND_FLIPPED`, `_CORNER_QUANT`, `_CLEARED_SELF`);
`test_strandbox_world.py` property `shapes`.

**Not done:** editing a number of an objective or of an action in place (delete and add again), conditions that
combine, a wait between actions, and the live check of all of the above.

## Story jobs as built

Phase 2, part 1: story jobs in the format (`mod/jobs.h`, shared with the server), their start
and end in the runner, the order watch and the start lines in the glue (`mod/jobrunner.h`, `mod/jobaction.h`), the
catalogue as a data file (`mod/storyjobs.inc`).

**The document.** `"kind": "story"`, `"content": {"catalogue": "ds-dc-13300582", "entry": ID}`; `start` may be `null`
(or left out): the run starts where the porter is, by the countdown (`puppet.job go`; a convoy's start together); one
`{"story": true}` objective in the first stage, other stages, restrictions and triggers as for any job. The canonical
form writes `"start": null` for such a start. A player job with a `story` objective, a story job without exactly one,
an unknown catalogue or entry, and an entry that is not verified are refused with the reason (the entry's own
`why`). `jobs::storyJob(entry)` is the job a board row loads (the entry's name, both modes, team 1 to 8, started
anywhere). The tier: a Boss Battle replay is `boss`, a standard order `message`; the server's `job_actions` applies
as to any job (the public preset's `enemies` refuses Boss Battle jobs).

**The catalogue** (`mod/storyjobs.inc`, one JSON document; `jobs::storyCatalogue()`). Each entry has `id`, `kind`,
`name`, `verified` and either `evidence` (verified) or `why` (not). No game text: names are the mod's own.

| Entry | Kind | Start | State |
|---|---|---|---|
| `boss-octopus`, `boss-quad`, `boss-titan`, `boss-higgs`, `boss-whale`, `boss-cliff1` | `boss_replay` | replay 287, 288, 289, 290, 291, 292 (code + 256) | verified |
| `boss-cliff2`, `boss-cliff3` | `boss_replay` | 293, 294 | not verified: the fight and its end were not checked as a job |
| `boss-ranked` | `boss_replay` | 295..298 | not verified: which boss and difficulty each code starts is unknown |
| `order-36330` | `standard_order` | native id 0x36330 (display no. 414) | verified |
| `order-HEX` (the family entry `order-*`) | `standard_order` | any native id of 1 to 8 hex digits, at most 999999999 | verified as a mechanism; each order is checked in the save before it starts |
| `story-orders`, `premium-orders`, `races-drills` | | | not verified: no start on any save, no premium flag in the start request, no start from a job |

**A Boss Battle replay.** At the run's start the runner suspends the run and asks for the private room (`privateroom
1`); in the room, `replaycode CODE` (the arena's steps, without `job_arena_fallback`: this is the job, not a trap). A
story replay may also be loaded and started in the private room (its start counts the room as in the world): then
`replaycode CODE` is posted at once, with no room request. The story objective is done when the game says the boss
was beaten (`AfterBeatBoss`), not when the fight starts, and the run ends there, wherever the game puts the porter
next; a game over fails the run ("the boss won"); a room that does not open in 30 s fails it. A track marks the point
where the boss was beaten (flag 4); the server accepts the suspended stretch of a story replay (`jobs::suspends`) and
its replay finishes only at that mark.

**A standard order** (`jobrunner::OrderWatch`). While the job is loaded and its run needs it, the mod reads the order
record and its cargo units once a second (`orders.h`). `go` is refused until the order is read, is a standard
delivery or collection (category 2 or 3) and is available (state 1) in this save; the reason is said once and in
`job.story.order_ready`. At the start the glue posts `order ID` (the game's start request, `puppet.cargo`). The order
must be under way (state 4) within 15 s, or the run fails. After that: completed (state 16, or result 4 while not
failed) finishes the story objective, with "N of M cases delivered" from the units; failed (8), cancelled (32), given
up (back to 1) or gone fails the run. A completed state seen without the order ever having been under way is not
taken. The hand-in is the game's own, so its evaluation is the game's; the mod does not grade it.

**Gates.** `jobs` (config); the server's `job_actions` tier (with `job_token` its policy); the start lines need the
cargo commands (`puppet_probe`) and, for the first line, the porter in the world, no game event, not down. A refused
start fails the run with why ("the story start was refused: ...").

**Status.** `mod_status` `job.story`: `entry`, `kind`, `done`; for an order `order`, `order_state`, `order_ready`,
`asked`, `started`. Log rows `JOB story ENTRY (...)`, `JOB story order under way|completed: ...|failed: ...`.

**Tests.** `mod/jobs_test.cpp` (`storyFormat`, `storyBoss`, `storyOrder`) with the mutants `STORY_UNVERIFIED` (an
unverified entry accepted), `STORY_BOSS_NO_BEAT` (the fight begun counts as beaten), `STORY_ORDER_NO_PROGRESS` (completed
without having been under way) and `STORY_ANY_DETAIL` (a main or sub order started); `world/jobs_test.cpp`
`storyRuns` (the tier, an unverified entry refused at publish, a story replay's track verified with its mark and
refused without it); `mod/test_jobs_world.py` `story`.

**Not done.** Main and sub orders, premium orders, races and drills; a story job's start from a place (the order's
terminal); the catalogue in Strandbox; story jobs in the
[launcher's Jobs tab](../../players/jobs.md#launcher-jobs-tab) (it lists community jobs only; story jobs use the
in-game board). Unknown: whether `privateroom 1` from the open world puts the porter where the replay's code is taken (a replay was started live only from the room's figures view).

## The job board as built

`mod/jobboard.h/.cpp` (namespace `mod::jobboard`, pure) and its glue in `mod.cpp`. With `jobs` the board exists;
it is opened by F7's **Job board** category, by `job_board_key` (0 by default) or by `puppet.job page open`. It is a
telop page, drawn as Strandbox's (the common telop, paced by `jobrunner::Caption`), and closes in a game event, while
typing chat, while spectating, and when Strandbox or the debug menu takes the telop.

- **Lists.** Community (the server's `GET jobs` answer: name, modes, tier, runs, likes; asked again each time the
  board opens, with `job_token` and `online_server`; without them the list says so) and Story (the catalogue's
  entries but the `order-*` family; an entry that is not verified is shown "not available" and its row says why).
- **Keys** (keyboard or pad, as the debug menu): Up/Down choose; Left/Right switch the list; PgUp/PgDn (LB/RB) the
  mode filter (all, convoy, race); Enter opens a row's actions or runs one; Esc goes back, then closes.
- **A row's actions**, each one `puppet.job` line through the command path: load as a convoy or as a race (`fetch ID
  coop|race`, `story ENTRY coop|race`), start the loaded job (`go`), show its board (`board ID DIGEST`, shown under
  the row: place, name, time, verdict) and like it (`like ID`). A row that cannot be loaded offers nothing.
- **`puppet.job`** gains `story ENTRY [coop|race]`, `page open|close`, `page key up|down|left|right|enter|back|pgup|pgdn`,
  `board ID DIGEST` and `like ID` (without them, `board` and `like` act on the loaded job as before).
- **Status.** `mod_status` `job_board`: `on`, `shown`, `drawn`, `source`, `filter`, `level`, `row`, `selected`,
  `visible`, `community`, `story`, `server`, `posts`, `refused`, `log`.
- **Lab read.** `boardstate` (puppet.cargo, stamped; `puppet_probe`; refused in a release build): one `BOARDSTATE
  {json}` line: `on`, `open`, `drawn`, `source`, `filter`, `level`, `row` (the selected row's index in `rows`, `null`
  when empty), `selected` (that row or `null`), `rows` (the list shown, filtered: `id`, `name`, `mode` convoy, race or
  both, `source`, `tier`, `version`, `why`), `community`, `story`.
- **Tests.** `mod/jobs_test.cpp` `board` (the list, the filter, the lines posted, a row that cannot be loaded posts
  nothing: mutant `JOBBOARD_UNUSABLE_LOADS`); `mod/labreads_test.cpp` (`boardstate`: rows, modes, the selected row,
  the filter; mutant `BOARDSTATE_MODE`); `mod/test_jobs_world.py` `story` (opened by `page open`, the server's
  list, a community job loaded and its board asked, a story job loaded and started from the board; no board without
  `jobs`); `mod/unit.cpp` (`job_board_key`).

## The best run, to run against

The server keeps the checked track of the best run of each mode beside its board row (`bestTracks`, `world/jobs.cpp`; the other rows have none) and gives it out with `GET job-best`.
Once a server's job is loaded the mod asks for it (`Runtime::rivalTick`), and `mod/rival.h` turns it into places and times:

- **His clock.** A track counts from its first point, his time from when he left the start zone; the difference (`lead`) is taken off, so both clocks begin together.
- **Where he is.** A track has a place every 2 s; between them he runs a curve through them, on this game's own ground. Not shown while he was in an arena, nor over a jump.
- **At each checkpoint** the difference is said for 6 s: how far ahead of him or behind. When he reached it is worked out from the track.
- **The light.** `overlay::Racer`: a column of light as high as a man with his name and time and his way of the last 3 s. The scene is published ten times a second with where he will be,
  and the drawing runs him along between, so he moves at the picture's own rate.

The card of a run (`cards::run`, `overlay::Run`) says the clock, what to do now and how far, the place in a race, the checkpoints, the time to beat; at the end the time and how it compares.
With it the game's own caption, which lies over the gauges, is not shown. Points matches have their scoreboard instead and no best run.

## The web job editor

The editor on the server dashboard's map (`world/dashboard_editor.h`, served as `/dashboard-editor.js`; plain JavaScript, no
libraries, no `innerHTML`). For contributors (engineering reference). It makes the job document Strandbox makes, in a browser.

- **Use:** connect the dashboard with a browser token, then use the Job editor section. Tools: Select (drag a place or corner to move
  it), Start, Finish, Checkpoint, Circle, Polygon (clicks, then Close polygon, with an optional height band), Route (clicks; two
  points make it). Drag pans, the wheel zooms. Forms set the name, description, modes, team, the start's radius, cases, resins and
  countdown, the finish, checkpoints (name, radius, order), areas, stages with their objectives, triggers (every condition and action
  of the format, including `spawn` of any registry kind; a spawn's `options` are kept as read but not edited), the rules and
  `pvp`. Heights of new places come from one field. The map shows the dashboard's players and structures of the chosen area.
- **Checks:** every edit writes the canonical document and parses it again with a port of `mod/jobs.cpp` (`parse`, `canonical`) and
  `mod/route.cpp` (`DSR1-`), so the problem shown is the parser's sentence. The server's job policy (`job_actions`, `job_saves`,
  `job_fallback`, `jobs=nobody`) is read from `GET jobs` and applied as `allowed` does; upload is off while there is a problem.
  Deleting a checkpoint, area, stage or trigger also removes what cannot stand without it and says so. A polygon needs 3 to 32
  corners, no zero-length edge and corners not in a line; a self-crossing polygon is allowed with a note. The format rises to 2 or
  3 with what the draft uses, never down.
- **Share:** download `NAME.dsjob.json`, copy or show the `DSJ1-` string (the same bytes as `encodePaste`), import a `.dsjob.json`
  file or text, a `DSJ1-` string, or a `DSR1-` string (it becomes the draft's route), open a published job from the dashboard's list,
  fork it. A story job is refused (made in the game).
- **Upload:** `POST ../coop/job-publish` with the dashboard token in `X-Coop-Token`. The server accepts a dashboard token for
  `job-publish` only (`World::dashboardAccount`; no likes, removals or runs), while the token lives and the `dashboard` rule
  lets the account in; the `jobs` rule and the one publish a minute apply as for any publisher. The answer's id and version are
  kept in the draft, so the next upload is a new version.
- **Tests:** `make -C world job-editor-test`: `world/job_vectors.cpp` and `job_vectors.py` run about 670 documents, routes and strings
  through the C++ code; `world/test_job_editor.js` holds the JavaScript port to those answers (acceptance, reasons, canonical
  form, paste bytes, limits, spawn kinds), tests the editing operations, the polygon checks, the map view and the page on a fake DOM, and
  kills 35 editor mutants; `world/jobs_test.cpp` `dashboardEditor` and four mutants (`JOB_DASH_ANY`, `JOB_DASH_EXPIRED`,
  `JOB_DASH_OFF`, `JOB_DASH_POLICY`). Run in a real browser against the server on 2026-11-29: a job drawn and uploaded.
- **Not done:** editing a spawn's trap options and patrol `paths` (kept when imported), story jobs, duplicate keys in an imported file
  (the server catches them), the rules digest in the browser.

## Points matches

An objective `{"points": {"to": 100, "seconds": 600, "teams": 0, "back": 8}}` makes a job a match: it ends for everyone when a runner (or a team,
2 to 4) has `to` points or `seconds` are over (0: no end). An area with `"capture": true` gives a point a second while one side
alone is in it; a checkpoint 10, once; a trap beaten 25, one with a boss 100. In a convoy the points are everybody's together. A
match allows dying and fast travel unless its rules say otherwise. Who is dead or in the Seam holds no zone and contests none.

<a id="the-jobs-crates"></a>**The job's crates.** Each has a number, its place among the objects that are cargo to deliver, and counts once by it, whichever game made it ([A job's crates](../../design/case-ledger.md#a-jobs-crates)). A crate counts when it lies in the zone, or when whoever has it with them stands in it: on their back, or on a vehicle they drove in this run or a floating carrier within 10 m of them (`Runtime::jobCrateAt`). In a race, and with `each`, only a crate that somebody has had themselves counts for them. What is brought is told as `brought` (kind 27: the goal, a block of eight crates and which of them, `broughtArg`); the convoy's total is all of them together, so two who bring the same one, each in their own game, bring one. From the 257th crate and the ninth goal on it is the number each member has brought that counts (`delivered`). Where only the others have what is still missing, the line of the goal says to meet them there. Log: `JOBCARGO` (asked for, where each lies, lost; `N of M there, K carried, L with others`).

<a id="cargo-and-saves"></a>**Cargo and the save.** No save has a job's cargo in it (`mod/jobsaves.h`): the game writes all its cargo records through one call, and for a record that is the run's the writer gets a free one instead. What he carries stays as it is. When a save is loaded while the run goes on, everything of the run's that is not in it is made again: the job's crates at their places, what he began with where he is then. The job's structures have been left out of saves in their own way before (`mod/stageset.h`).

<a id="handle-with-care"></a>**Handle with care.** With `condition` in a `deliver` goal a crate counts only with at least so many percent of what is in it
unharmed: the content's value of its record (the ledger's `life[1]`) of what the game gives that item (`DSGameBaggageListItem.DurabilityOfContents`,
read from any crate of the kind that is here; until then it counts as whole). The marker passes over one that is worse, whoever carries it is told
once, and with too few left that could count for 10 s (`CareMs`) the run is over. In a race over crates that lie there it is not: another may have
what is missing.

<a id="cargo-of-ones-own"></a>**Cargo of one's own.** What `start.give` lists every runner has as the run begins (format 8 as soon as an item is not `resins` or a goal has `each`): their own game makes it (`Runtime::tickJobCargo`, `mod/cargoset.h`, ids `+1`, `+2`, ...), in rings around where they stand once the run is under way and a side has gone to its base, and asks the game to load each onto their back as far as it fits (`Runtime::jobGivenOn`, `mod/vehicleload.h`, the same request as a truck's). The others never hear of these records: they are left out of the case ledger like arms and gear. One that is destroyed or gone for 5 s is made again where its owner began; all of them are taken away when the run is over. `{"deliver": {..., "each": true}}` is done once every active member of the run has brought so many of their own (in a race: oneself); without `each`, given crates count only in a job that has none placed. The editor writes such a goal by itself once there is a delivery point: `set give N`, `set giveof KIND`. Log: `JOBGIVEN` (each crate: onto his back, does not fit, stays on the ground; then how many are on it), `JOBGEAR` for making and taking away.

**The sides of the server against each other.** `"teams": 3, "factions": true` (format 8) makes the three teams the sides of the [server](factions.md): blue is Bridges, orange the MULEs, green The Drowned, and so are `side` 1, 2 and 3 of the bases. Everybody plays for the side they are on (`Runner::faction`): each says it with their own start, as whoever joins late does, so all games deal out the same, and somebody who is on none, or plays without a server, is dealt out as in any other match. Who changes sides while it runs plays it to its end. Winning is every side's own kind of work (`factions::Shared`).

**Crates to steal.** With `crate` (10 to 500 points, format 6; it needs `teams` and an area with `side` for each) every side has a crate in the middle of its base. Whoever of another side brings it into a base of their own has the points
(event 18, `raid`). How it works: [raid.md](../../design/raid.md). Code: `mod/raid.h` (pure), `Runner::stealing`, `mod/mod_runtime_raid.cpp`.

**People.** An object `{"id", "asset": "person:KEY", "at", "yaw", "lift", "pose", "looks", "talk": {"lines", "answers", "call"}, "name", "group"}` is somebody who stands there from the beginning (format 6, at most 40; `KEY` of `common/characters.h`). A trigger's
`{"talk": "ID", "answer": 1..3}` (without `answer`: with any, or when there is none to give) and the objective `{"talk": "ID"}` refer to them; both need somebody with at least one line. Whoever heard them out tells the others (event 19, `talk`: the low six bits which of
the job's people, the next two the answer). How it works: [people.md](../../design/people.md). Code: `mod/personkinds.h`, `mod/acting.h` (pure), `Runner::talked`, `mod/mod_runtime_people.cpp`.

**People who walk.** `"walks": {"as": "about", "within": 2..60 (8)}`, `{"as": "route", "path": "PATH", "wait": 0..600}` or `{"as": "along"}` on a person, with `"pace": "walk" | "hurry" | "run"`, `"told": true` (only once they were heard out; whoever comes along always is) and `"answer": 1..3`; `"guides": true` on a route with `told`: they wait for whoever sent them. `"shine": COLOUR` on a person is a light they carry. The objective `{"bring": "ID", "to": "finish" | "CHECKPOINT"}` and
the condition `{"arrived": "ID"}` refer to them; a job is refused when their way never comes to that place, or has no end. Events 21 `lead` (the low six bits which of the people, bit 6 whether they come with the sender; for somebody who was sent off the high nine bits are how long ago, in twos of seconds) and 22 `arrived`. How it works: [people.md](../../design/people.md#walking).
Code: `mod/walkkinds.h`, `mod/strolls.h`, `mod/walking.h` (pure), `Runner::lead`, `Runner::arrived`, `getsThere`, `Runtime::peopleWalk`.

**Somebody who opens the list.** `talk.opens` (Format 8): a page of F11 that opens for whoever heard this person out; with `answers`, for whoever gave the first. One of `now`, `people`, `matches`, `deliveries`, `fights`, `all`, `homes`, `porters`, `crews` (`personkinds::Shelves`); needs at least one line.

**For one side, after another.** `"faction"`: `bridges`, `mules` or `drowned`, only they are offered it; `"after"`: the id of another job of the server, it opens for whoever finished that one (both Format 8; left out: open to everyone). The server says why a job is closed and refuses a run begun alone; with others it can be played. The game itself does not check either, so a draft can be tried ([sides and quest lines](factions.md)).

**Enemies of the world.** `"calm": true` (left out: not; Format 8): the enemies who live in the world take no notice of whoever plays the job, while it runs for them. In the player's own game the records of such players leave the enemies' sensor results before the game reads them
(`perceive::Sensor::leaveAlone`), what the game tells their MULEs of the porter past their eyes (his place by a message or by the camp's order, his noise, their own alarm) is not put into what they know (`mod/muletold.h`: the one insert all of it goes through, `0x2ea0370`, for the awake MULEs within 250 m; a MULE's own note of where he lost the porter still goes in, or he would stand in his fighting stance for good), what those who were after him already knew is emptied once a minute, and a camp's scan pole that finds them tells nobody (`mod/poles.h`). On the Xbox app's build neither of the last two is in place yet (their places are not in its map). Each says it of themselves with the presence flag `Calm` (bit 13), so the games of the others, which may run the same camp, leave them alone too. Enemies the mod made in a game (a job's own) notice everybody.
An alarm that is on already is taken back twice a second (`Runtime::settle`: the camp's phase to 0 with the game's own `0x2b649a0`, and what each MULE within 150 m knows), so a camp that was after somebody goes home when the job begins, and whoever hits one there is left alone again at once; not while a player without the rule is within 250 m, whose fight it may be. Nor does a hand-over between games pass an alarm on (`tickEngage`).
Not covered: BTs. The log says `CALM players left alone N`. Code: `Runtime::leaveAlone` (`mod/mod_runtime_perceive.cpp`).

**Back at the last checkpoint.** `"falls": 3..50` (metres, 0 or left out: not) sets whoever drops that far below where they stood last back to the last checkpoint they reached themselves, or to the start; the action `{"back": true}` does it to whoever sets it off (it may come again every second). Format 6. The place is where they
first stood firmly after reaching it, on a moving piece too. Such a jump is no fast travel (`Runner::returned`, for the replay of a track as well). Code: `mod/returns.h` (pure), `mod/mod_runtime_returns.cpp`.

**Cameras.** An object `{"id", "asset": "camera", "at", "yaw", "tilt": -89..89, "seconds": 2..20 (5), "move": "nearer" | "still" | "back" | "left" | "right" | "up" | "round", "lens": "wide" | "normal" | "long", "text": 0..160, "name", "group"}` (format 6, at most 40; `at` is where it is itself) and an
action `{"show": ["ID", ...], "where"}` that shows them one after the other to whoever set it off (`"where": "team"`: to the whole convoy). Those that no action shows are the opening of the job. How it works: [film.md](../../design/film.md). Code: `mod/shotkinds.h`, `mod/film.h` (pure), `jobs::opening`, `mod/mod_runtime_film.cpp`.

**Things to pick up.** An object `{"id", "asset": "pick:crystal" | "pick:leap" | "pick:speed" | "pick:shield" | "pick:blood" | "pick:giant" | "pick:surprise", "at", "lift": 0..2000 (decimetres over the ground, 11), "back": 0 or 5..600 seconds (its kind's own), "name", "group"}`, a crystal with
`"worth": 1..100 (5)` and `"tint": "gold" | "blue" | "green" | "red" | "violet" | "white"`, any other with `"first": true` (format 6, at most 300). The objective `{"collect": COLOUR | "any", "count": N}` and the conditions `{"crystals": COLOUR | "any", "count": N}` and `{"picked": "ID"}` ask for them.
A signal (event 20, `pick`) says of eleven of them at a time whether their taker has had each an odd or an even number of times, so one that is lost is made good by the next. How it works: [picks.md](../../design/picks.md). Code: `mod/pickkinds.h`, `mod/picks.h` (pure), `Runner::picking`, `mod/mod_runtime_picks.cpp`.

**Sounds.** The run plays short sounds of the game's own for what the game itself plays them for: a crystal, a memory chip, a cryptobiote, a race's hologram, its countdown, its start and its end, a like. They are named by file and UUID (`mod/cues.h`), asked for while a job is loaded and let go 20 s after it; nothing of them is in the mod.

**Knocked out, not dead.** With `back` (seconds, 0 to 60, 8 unless said; in Strandbox "Knocked out for") a lethal hit does not lead through
the Seam, which took about two minutes: the player stands at the start again with full blood, is kept there unhurt for that long, scores
and contests nothing until then, and plays on. In a job where dying is not allowed it counts as a death. A start more than 400 m away is
not used: he comes back where he stood a few seconds before. A catcher's catch and a voidout still end the game's own way, and so does
every death with `back` 0. Code: `mod/comeback.h` (pure), `tickJobBack`.

Each game counts its own points and tells the others at most once a second (`JobEvent` kind 16, the total so far); the last one always
goes out. Game and relay have to know kind 16: they ship together.

**The ladder.** `job-run-result` of a race or hostile race with points is not ranked by time. The server keeps what everyone of one
start scored (from the run's `points` events) and works out the winner from that at every read: the side with the most points wins,
nobody wins alone or in a draw. `job-board` and the listing give `ladder`: rows of `place`, `name`, `wins`, `played`, `best`, most wins
first, then the best score. More points than the job can give in the time since the start are refused (403). On a public server only
relay-verified results count. Kept: the last 100 matches of a job version, 4000 results in all (`matches` in the world file).

Tests: `jobs-test` in `mod` (`pointsMatch`, `teamMatch`) and in `world` (`ladders`); two games: `dskit smoke jobmatch`.

## Hostile mode

Hostile mode is the competitive job mode with contact: a job that lists `hostile` among its modes can be run as a **hostile race**. It is a race (independent
progress, the server's referee and boards) started together, in which a runner may **shove** a rival standing within
3 m. A shove costs stamina; an optional battery drain costs battery charge. How much else hurts is the server's rule `hostile_damage`
([Damage levels](#damage-levels)). Code: `mod/hostile.h/.cpp` (pure), the glue in
`mod/jobrunner.h/.cpp` and `mod.cpp`, the relay in `world/relay.cpp`, the referee in `world/jobs.cpp`.

### Consent and gates

Off by default at every layer. A shove lands only when every gate below passes.

| Layer | Gate | Default |
|---|---|---|
| The job | `hostile` among its `modes` (never a default) | not listed |
| The server | policy `hostile` (`on`, `off`), in every preset | `off` |
| The server | policy `friendly_fire`: shoves between friends | `off` |
| The server | policy `hostile_damage` (`job`, `stamina`, `full`) and the caps `hostile_hit_cap`, `hostile_budget`, `hostile_round_blood` | `job`: what the job says, which is `stamina` for all but a shoot-out |
| The shoved player's game | config `hostile` (also off in test mode); with `job_token`, the server's `hostile` too | off |
| The shoved player's game | config `hostile_damage`: the level this player opted in to; a server above it switches their hostile mode off | `stamina` |
| The run | loaded in mode `hostile`, started together (a convoy id), under way | |

**The server's relay** (HostileHit 116, HostileAck 117, HostileBattery 118; `core/broadcast.h`) passes a shove only while `hostile` is on,
when the sender and the runner it names last said the same convoy and job (JobJoin, then JobEvent) and that convoy's
JobJoin said mode 3 (hostile), when the runner is near, shown the sender and within 6 m of where the server has the
sender (the shove reaches 3 m; the rest is movement between two presence updates), and when neither has the other
among their friends unless `friendly_fire` is on. Its own rate: one every 1 s and 30 a minute from one player. The
answer (HostileAck) goes to the shover under the like's rule. Never across an OpenStrand link.

**The shoved runner's game** (`hostile::Gate`) refuses a shove when this player did not opt in, when its own run is
not a hostile race under way (at the start, in the countdown, suspended, over), when it names another convoy, when the
porter is not in the world (loading, a cutscene, a menu event), down, caught or dead, when they stand in the job's
start or finish zone, when the same shove arrived before (by sender and serial), and for 10 s after a shove landed (no
stun-lock).

### The effect

The shoved porter's stamina (`S+0x110` of `S+0x104`, the status component `S = *(entity+0x54e0)`; game_offsets.md,
"Blood, stamina and battery") drops by 40 % of its maximum, never below 20 % (`hostile::drained`), written through the
test mode's checked writer (the game thread, the porter readable, no game event, not dead or caught). The game
refills stamina by itself. A shove never writes blood, cargo, the save or anything that can kill: no death, no voidout.
While a hostile race runs, `group_voidouts` neither says nor adds craters (held until the run ends). The shoved player
reads "NAME shoved you."; the shover "Your shove landed on NAME." (only after the answer).

### Damage levels

The server's rule `hostile_damage` says how hard runners of a hostile race can hurt each other. It applies only to opted-in runners
of one hostile race, and every gate above still applies on the victim's side (both opted in, a hostile run under way, not in the
start or finish zone, not down, the server rule on).

| Level | What it costs | Default |
|---|---|---|
| `job` | What the job says ([shoot-outs](../../design/shootout.md)): `full` in a job whose `pvp.actions` has `shoot`, `stamina` in every other. Whoever finds such a job in **F11** reads that players shoot each other in it before they join. | yes |
| `stamina` | A shove costs stamina (above). No blood, no cargo. Gunfire between players does nothing: the victim's game drops the replayed hit and does not turn it into a stamina cost, because the stamina path belongs to the shove's gate (serial, immunity, answer) and a replayed bullet has none of those. A shoot-out does not load here. | no |
| `full` | In every hostile race a round that hits costs blood ([shot-sync.md](shot-sync.md#hostile-damage-on-our-sam); punches, kicks and other blows between players are not relayed yet: [design](../../design/hostile-melee.md)): what its weapon takes, or `hostile_round_blood` for every weapon, each hit at most `hostile_hit_cap` (default 100), all hits on one player together at most `hostile_budget` (default 450) in a second. The shove still costs stamina. Cargo is never damaged by players. | no |

A player sees the level before they opt in: the Jobs tab names it in the mode (**Hostile: stamina only**, **Hostile: full damage**) and
shows the server's own words for the rule. Queuing the mode is the opt-in, and it is for that level: the launcher keeps it with the
queued job (`queued_job_damage`) and writes it as the config key `hostile_damage`. A launch on a server whose rule is now another
level refuses with a reason and asks the player to queue again. In the game, a server whose level is above the player's
`hostile_damage` switches their hostile mode off (the job does not load as hostile), and an older server that does not say the level
is `stamina`. The consent never carries over to another server: the queue is bound to one server already. On a server with `open_play` the launcher writes the
server's own `job` or `stamina`; `full` still has to be queued.

### Shoot-outs

How it works: [shootout.md](../../design/shootout.md). A job is one when `pvp.actions` has `shoot`; it is played in mode `hostile` and needs a `points` objective. An area with `side` 1..4 is that side's base (no capture zone): its players are set down in it when the run begins and after each
knock-out, and nobody of that side is hurt in it; without sides the bases are dealt out in the order of the player numbers. Whoever hit somebody last when they are knocked out has 20 points for it (event 17, `out`, with the number of that player: `playerTag`), and so does their side. A document with `shoot` or a base is written as
format 6. Log: `JOBBASE`, `SHOTAT` (each round judged: hit, in a base, beside him, behind something ...), `JOBBACK`. Lab: `puppet.cargo shotat WEAPON*1000+ROUNDS`. Check: `jobmatch_smoke.py`, part `shoot`.

### The shove

`puppet.job shove` or the key `hostile_key` (0 by default: no key). The target is the nearest player the game shows
within 3 m who sent events of this convoy (a rival still running). At most one shove every 1.5 s from one game. The
signal's serial is the convoy id (24 bits) and a sequence (8 bits); the target is the shoved runner's relay id.

### Job rules and battery drain

The optional `pvp` object is part of the rules digest and paste string:

```json
"pvp": {"actions": ["shove", "battery"], "friendly_fire": false}
```

`actions` may contain either action, both, or neither. Omitted or `null` keeps the original shove only. Unknown or
repeated actions, unknown fields and `friendly_fire: true` are refused by the shared parser. With explicit rules,
friends are protected as team members even when the server's `friendly_fire` policy is on. Hostile runners remain
rivals; being in the same hostile race alone does not make them teammates.

`puppet.job battery STAMP` asks for a close-range battery drain. It uses the same opt-in, target, safe zones,
1.5 s action cooldown, relay rate limit and 10 s victim immunity as the shove. Switching actions does not bypass
immunity. The battery writer reads `*(entity+0x54c8)`, charge `+0x4810`, maximum `+0x4814`, and applies the same
40 % drain and 20 % floor. It never writes stamina or blood. Success requires a lower gauge readback above the floor.
The victim reads "NAME drained your battery."; the attacker reads "Your battery drain landed on NAME."

Battery actions require a job published on the current server: the relay checks its actions against the job digest.
Unpublished jobs retain the original shove. Strandbox's Rules page chooses both actions and keeps team friendly fire
off (`edit hostile SHOVE BATTERY`, each 0 or 1).

### Result scores

A hostile run's result caption and board show hits landed, hits taken, boss damage share and time. Landed hits count
only acknowledgements of pending actions; taken hits count successful local gauge writes. Counters start at zero for
each loaded job and stop when it ends. `mod_status.job.score`, `JOB hostile score` and the result request's `score`
carry `hits_landed`, `hits_taken`, `boss_damage_milli`, `boss_total_milli`, `boss_share_bp` and `ms`.

Boss damage is observed through the existing catcher and story-boss life readers. A thousand damage units mean one
percentage point of one boss part's life; shares compare damage observed during this run. The observer updates its
baseline after remote writes, so mirrored damage contributes to the total without crediting this porter. New parts,
missing readers and phase changes establish a new baseline. No observed damage means share `null` (shown as
"unknown"), never an invented zero. These are observed shares, not a complete accounting of unobserved final hits.

The server stores scores with runs and board rows and restores them with the world. It bounds counters by run time
and cooldowns, requires own boss damage not to exceed observed total, limits each damage total to 100,000 percentage
points, checks score time against the result and server clock, and computes the share itself. These are sanity
checks on client reports; the server cannot prove engine damage. Old results without scores remain readable.

### Places and rivals

In a race or hostile race started together, each game ranks the runners from their own events: a runner is ahead who
finished first, or who has reached more checkpoints and stages while neither has finished; runners out (failed,
abandoned) are not counted. The caption's third line shows it: "Hostile race - place 2 of 3". `mod_status` `job` has
`place`, `field` and `hostile` (`on`, `shoves`, `landed_out`, `hits_in`, `hits_landed`, `hits_refused`,
`immune_until`, `why`). The relay shows a player the runners of their own convoy first, as it does friends, so rivals
are not left out of the near cap in a crowd (their choice of who they are shown still applies).

### The server

`GET …/coop/jobs` `policy` has `hostile`, `hostile_damage`, `hostile_hit_cap`, `hostile_budget` and `hostile_round_blood`. `job-run-start` with mode `hostile` is refused (403) while `hostile` is off,
for a job without that mode, and without a convoy id (a hostile race starts together). The run is refereed and ranked
as a race; `GET jobs?mode=hostile` lists the jobs with the mode.

### Tests

`make -C mod jobs-test` (the mode and the `pvp` rules in the format, the drain and its floor, the battery writer
against made-up memory, the damage ledger, the target, the gate, places, the score, two glues through a made-up relay;
mutants `HOSTILE_FLOOR`, `HOSTILE_ANYONE`, `HOSTILE_UNCONSENTED`, `HOSTILE_MODE`, `HOSTILE_SAFE_ZONE`, `HOSTILE_ONCE`,
`HOSTILE_STUNLOCK`, `HOSTILE_DEFAULT_ON`, `HOSTILE_ACTION_RULE`, `HOSTILE_TEAM_RULE`, `HOSTILE_BOSS_ECHO`,
`HOSTILE_SCORE_RESET`, `HOSTILE_BATTERY_STAMINA`, `HOSTILE_WRITE_UNCHECKED`, `HOSTILE_READBACK`);
`make -C mod hostile-world-test` (`mod/test_jobs_world.py` property `hostile`: the real mod in the fake world through
the real `openstrand-server` with `hostile=on`: both actions, the shared immunity, each action's own gauge, the result's
score and the board's rows; a mutant build that drains stamina for a battery drain must fail it); `unit.cpp`
(`CONFIG_HOSTILE_DEFAULT_ON`); `world/broadcast_test.cpp` (`RELAY_HOSTILE_POLICY`, `RELAY_HOSTILE_RATE`,
`RELAY_HOSTILE_CONVOY`, `RELAY_HOSTILE_REACH`, `RELAY_HOSTILE_FRIENDS`, `RELAY_HOSTILE_ACTION`, `RELAY_NEAR_CONVOY`);
`world/policy_test.cpp` (`POLICY_HOSTILE_DEFAULT`, `POLICY_DAMAGE_DEFAULT`); `mod/samdamage_test.cpp` (`HOSTILEDMG_LEVEL`, `HOSTILEDMG_CONSENT`, `HOSTILEDMG_SETTINGS`); `launcher/jobboard_test.cpp` (`JOBS_DAMAGE_ASK_AGAIN`); `world/jobs_test.cpp` (`JOB_HOSTILE_POLICY`, `JOB_HOSTILE_ALONE`,
`JOB_SCORE_BOUNDS`, `JOB_HOSTILE_RULES`); `make -C world hostile-test` runs the server's hostile checks alone.

### Limits

- Unknown: whether the game shows anything when the stamina drops this way (no stagger: the porter's reaction is not
  driven); whether the porter's own recovery hides a 40 % drop quickly.
- A shove is a key or command, not the game's tackle: other players' bodies have no collision or damage component.
- Unknown: what the game shows when the battery drops this way, and how fast it recharges.
- The battery drain has no key: `puppet.job battery` only.
- The launcher's Jobs tab sets `hostile` and `hostile_damage` for a queued hostile job; there is no separate launcher switch.
- Not done: a default key, cargo knocked off, blocking, hostile runs over a link.
