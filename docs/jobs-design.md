# Jobs: pieces of play anyone can start, and the job editor (design)

The owner's request (2026-11-23): take the main story and the side missions apart into **digestible pieces that can
be started at will, one piece at a time**, and build a piece creator and editor "cranked up to 11": a delivery
restricted to a route that spawns a boss when you enter an area, all of it recorded in the game by players who draw
the route, set the restrictions and place boss traps, BTs and MULEs for the runners to meet. Any number of players
can complete one together (co-op) or against each other (race, and later PvP).

Working name: **jobs**, **the job editor**. "Contract" is the strand contract (`world/README.md`), "mission" and
"order" are the game's own words. A **job** is one piece; a **run** is one attempt at it.

State: **design only** (2026-11-23). Nothing here is built. It builds on what exists: route challenges
([ROUTES.md](ROUTES.md): the corridor checker, the `DSR1`/`DST1` formats, starting together, the server's boards),
the debug menu and the one command path ([debug-menu.md](debug-menu.md), `mod/commands.h`), story bosses and Boss
Battle replays (`mod/README.md`, "Story bosses together", "Boss Battle replays together"), the relay's signals, the
world events, rankings, statistics, the delivery board and the dashboard (`world/README.md`).

- [What exists to build on](#what-exists-to-build-on)
- [1. The job model](#1-the-job-model)
- [2. The server](#2-the-server)
- [3. The mod: the job runner](#3-the-mod-the-job-runner)
- [4. The editor in the game](#4-the-editor-in-the-game)
- [5. Phases](#5-phases)
- [Open questions for the owner](#open-questions-for-the-owner)

## What exists to build on

| Piece | What it gives jobs | State |
|---|---|---|
| `mod/route.h` `Checker`, `verify` | the corridor (2-D capsules), progress along a route, grace, teleport and speed checks, no vehicles, carried cases, time limit, the track and its replay | game-free tests, one live solo run (2026-11-18) |
| Route recording (K, `route_record_key`) | sampling, Douglas-Peucker to 300 points, quantised | live once |
| `route_together` (SIGNAL RaceStart 111, RaceGo 112) | a start at one moment for everyone near, 5 s countdown | fake world through the real server |
| `coop-world` challenges (`challenges.h`) | publish, list, results replayed through `verify`, a board of best times per challenge, policy `challenges` | game-free, socket test |
| Debug menu (F7) and `commands::Inbox` | a telop panel with categories, number pickers, a log; every action is one command line through the path test drivers use | live once (2026-11-22) |
| Boss Battle replays (`privateroom 1`, `replaycode CODE`) | a story boss on demand: codes 287..298 started live (287 first catcher, 289 titan, 290 Higgs, 292..294 Cliff) | live probes 2026-11-22/23 |
| `group_bosses`, `group_boss_replays` | one boss life for every player near in the same fight (owner, visitors, hand-off) | live once for a catcher in replay 287 |
| Lab commands that already act | `catcher 0` (bring a catcher, inside a BT territory only), `rain S`, `mule K` (alarm camps), `mulegoal`/`mulegoto` (move MULEs), `ride goto` (teleport) | live through the menu |
| `testmode` crates (`CreateBaggage(hash, transform)`) | cargo made in the world; resins is the one material hash known, the debug menu branch adds cargo by type | live for resins |
| `vitals.h`, presence flags, `carry_visual.h` `readCarried` | down, caught, dead; vehicle and passenger; the carried cases | live |
| `hudmarkers.h` (a second marker set, kind 0x98) | a HUD marker at a place, not saved with the game | live for pings |
| `notice.h` info log, common telop | messages, a caption the F1 page, chat and the menu draw | live |
| `rankings.h`, `stats.h`, `board`, the dashboard | boards per server, counted totals, a P page, a web page with a coordinate map | game-free |

Not available yet, and researched in separate tracks: **open-world spawners** (a MULE group, a BT area, a terrorist,
a vehicle, a chosen boss outside its arena) and the **content catalogue** (the story's and the side orders' pieces,
what starts each, what it needs). Jobs are designed so both plug in without changing the job format.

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
- `forked_from`: `{"id","version","author"}` when a player edits someone else's job and publishes his copy.

### Kind

- `player`: made in the editor (or wrapped from a `DSR1-` string: a route challenge **is** a job with one stage
  "reach the finish", its route, its rules; the importer makes one, so every existing challenge string still runs).
- `content`: a piece of the game itself, `"content": {"catalogue": "ds-dc-13300582", "entry": "bossbattle-289"}`.
  The catalogue (a separate research track, its file versioned with the build) says what the entry is, how it
  starts (a Boss Battle code, a standard order's start request at its terminal, later a story mission), what it
  needs (a save past a point, a place), and how its end is read. A content job may add restrictions and triggers on
  top ("the titan replay with nobody below 50 % blood", "order 414 without vehicles in 20 minutes"). Phase 1 has the
  twelve Boss Battle codes that started live as the whole catalogue.

### Start

`at` and `radius` (2..50 m): where the run starts; `cases`: carry at least this many (the route rule);
`give`: cargo the job makes for each runner at the start (phase 1: only items with a known hash, through the test
mode crate path; anything else is refused by the editor and the parser); `countdown`: start together (`route_together`'s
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
| `content` | the catalogue entry's own end (an order completed, a replay beaten) | the catalogue's reader | 2 |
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
| `after` | seconds since the start or since the stage began |
| `down`, `caught` | a runner is down or caught by BTs |
| `cases_below` | carried cases fall below N (phase 1); `damage_above` N % (phase 2) |

`who`: `first` (the first runner of the team), `each` (once per runner), `all` (every runner of the team inside),
`team` (the team's merged state). In race each runner's game evaluates his own triggers only.

Actions are **named kinds, never command lines** (a job from a stranger must not run `loadsave` or `voidout`). The
mod maps each kind to one command of its own handlers through the one command path, with the numbers checked
against the same bounds as the menu's. Each kind has a **tier** the server's policy limits (below):

| Action | Does | Command path | Tier | Phase |
|---|---|---|---|---|
| `message` | a line in the info log and on the HUD | none (the runner's own) | message | 1 |
| `marker` | a HUD marker at a place for N s | `hudmarkers` | message | 1 |
| `rain` | timefall for N s (10..600) | `puppet.cargo rain S` | weather | 1 |
| `arena` | the porter goes to the private room and the Boss Battle replay `replay` starts; shared with the team by `group_boss_replays` | `puppet.cargo privateroom 1`, `replaycode CODE+256` | boss | 1 |
| `catcher` | bring a catcher to the porter (only inside a BT territory; refused elsewhere and logged) | `puppet.cargo catcher 0` | boss | 1 (writes the save: a cleared sphere or a crater; opt-in tier) |
| `alarm` | the calm MULE camps are alarmed | `puppet.cargo mule …` | enemies | 1 |
| `mules_to` | the MULEs near go to a place | `mulegoto`/`mulegoal` | enemies | 1 |
| `spawn_mules`, `bt_area`, `spawn_boss`, `spawn_vehicle` | the open-world spawners | the spawner's command, when it exists | enemies / boss | 2 |
| `weather`, `time` | weather kinds, the time of day | `environment` setter, when it exists | weather | 2 |
| `succeed`, `fail` | ends the run (with a reason) | none | message | 1 |
| `stage` | jumps to a stage | none | message | 1 |

**Who runs an action.** `where: "self"` (the game whose porter fired it), `"team"` (every member's own game: a rain,
a message), or `"one"` (one game for everyone near: spawns). For `one` the game that fired it runs it and the others
are told; an action that makes actors in one game only is useless to the others until the spawned actors can be
matched across games (a job-scoped key, for `group_enemy_positions`; phase 2, see the risks).

### Modes

- **coop**: one team, any number of players up to `team.max`. Objectives are the team's: a checkpoint counts when one
  member reaches it (`reach` with `"by": "any"`) or when all have (`"by": "all"`); `deliver` counts the team's cases;
  `defeat` is the shared boss. A member who fails `each` restrictions drops out with his reason and the others go on;
  a `team` breach fails everyone. The run ends when the last stage is done; everyone still in it finishes with the
  team's time.
- **race**: the same job, independent progress: every runner has his own state, his own triggers and his own result.
  The start is together (the countdown) or free; the server referees (below) and ranks the times. Arena actions in a
  race put every runner in his own replay at his own moment (the bosses of runners who trigger close together are
  shared, which is fine for a race: one life, more hands).
- **pvp**: reserved. `pvp` is `null` in format 1; the parser refuses anything else. The runner keeps a hook per tick
  (`interactions`: which other runners are near, their states) and the relay kinds are allocated, so the PvP research
  track can define stealing cargo, blocking and attacks without a format break.

## 2. The server

`coop-world` keeps jobs with the world (`jobs.h`, saved as `"jobs"` in the world file), beside the challenges, which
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
| `job_saves` | `on`, `off` (off everywhere) | whether actions that write the save (a catcher's crater or cleared sphere) are allowed |
| `job_board` | `on`, `off` | boards and ranks shown |

### Sharing and browsing

- The **in-game board**: a page on P (after the delivery board): the jobs here, newest, most run, most liked, near me
  (by start distance), with author, length, mode, team size, tier and the three best times; Enter picks one, which
  loads it into the runner and marks its start.
- The **launcher**: the Challenges tab becomes Challenges and jobs: list, details, **Run this job**, copy as a file
  (`<name>.dsjob.json`), import a file or a `DSR1-` string, publish, remove.
- The **dashboard**: a Jobs panel; on its coordinate map a job's route, checkpoints and areas, the runs under way as
  moving points (from the relay places it already shows), the boards. Read only.
- **Linked servers**: not carried in phase 1 (as challenges); a job file can be imported anywhere.

### Runs and the referee

A run starts with `job-run-start` (the server's clock, a run id, and for race and co-op a team id from the
countdown's signal), sends `job-run-event` lines while it runs (checkpoints, stages, triggers fired, restrictions
broken; at most one a second per player, batched), and ends with `job-run-result` (outcome, claimed time, events, the
track). The referee:

1. **Replays the track** through the same `jobs::Runner` the mod runs (as `route::verify` does): every checkpoint, the
   corridor with its grace, the speeds, the order of stages, the time limit, the restrictions it can see in a track
   (vehicle flags, cases count as sampled). The claimed time must match the replay's within 3 s.
2. **Compares with its own clock**: the events' arrival times must be in order and not earlier than the server's
   start; a finish whose result arrives sooner than the route's length at 60 m/s after the start is refused.
3. **Compares with the relay** (under identity keys, where a relay id is an account, as for statistics): the relay's
   place of the runner, about once a second, must lie within 30 m of the track's place at the same server time for
   at least 90 % of the samples while he was on the relay; checkpoints are also stamped by the server when the relay
   place enters them, and race ranks use the **server's** checkpoint and finish stamps when it has them.
4. Marks the result `verified` (1 to 3 passed), `track-only` (no relay places: identity none, or a player alone), or
   refuses it (403, the reason). Race boards show only `verified` under the public preset.

This stops edited times, teleports, vehicles where they are forbidden, and a track made up after the fact by a
player who was elsewhere. A modified mod that reports plausible places to the relay while really doing something else
is not stopped; nothing more is claimed.

### API (`…/coop/job*`, the launcher's signed calls, and the mod's token)

| Call | Who | What |
|---|---|---|
| `GET …/coop/jobs?sort=new\|runs\|likes\|near&x=&z=&mode=` | launcher, mod (token), dashboard | the list: id, version, name, author, mode, team, tier, length, runs, likes, best three |
| `GET …/coop/job?id=&version=` | all | one version's JSON and digest |
| `POST …/coop/job-publish` `{"player","job"}` | signed (launcher) or the job token (mod) | a new job or a new version of his own; checked whole, tier against `job_actions`; answers `id`, `version`, `digest` |
| `POST …/coop/job-remove` `{"player","id"}` | author, or the owner's signed call | hides it (runs and boards stay readable to their players) |
| `POST …/coop/job-like` `{"player","id"}` | token | one like a player and job |
| `POST …/coop/job-run-start` `{"id","version","digest","mode","team"}` | token | `run`, `server_ms` |
| `POST …/coop/job-run-event` `{"run","events":[…]}` | token | `ok`; the server's stamps for checkpoints it saw |
| `POST …/coop/job-run-result` `{"run","outcome","ms","events","track"}` | token | the verdict and the place on the board, or 403 with the reason |
| `GET …/coop/job-board?id=&digest=` | all | the board: name, ms, verified, when; the team for co-op |
| `GET …/coop/job-runs?player=` | his own (signed or token) | his runs |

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
- the porter is in the world, not in a game event other than the job's own arena, not down;
- at most one action of a kind every 5 s per game; `arena` once per trigger and runner.

**The arena action**, in order: the runner marks the run `suspended` with where the porter stood; posts
`privateroom 1`; when the private room is up, posts `replaycode CODE+256`; reads fact 12 and the boss through
`storyboss.h` (with `group_boss_replays` the team in the same replay shares one life); `AfterBeatBoss` makes the
`defeat` objective done, `GameOver` fails it (or the job's `retry` lets it start again); when the porter is back in
the world, the run goes on from the trigger's place (the corridor's grace starts again there). Where the game puts
the porter after a replay is **unknown** (below).

### Sync between team members

Through the broadcast relay's signals (free kinds today; to allocate in `core/broadcast.h`):

| Kind | Sent | Carries |
|---|---|---|
| RaceStart 111, RaceGo 112 | as now, the job digest's 32 bits for the route CRC | the countdown |
| JobJoin 113 | when a player loads a job and is at its start, every 2 s while there | digest, mode, his state |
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
| **Catalogue** | (phase 2) the content entries: pick one as a content job, then add rules and triggers on top |

While the editor is open the job's points near the porter are drawn as HUD markers (the nearest 16: start, finish,
checkpoints, area centres, polygon corners), so a player sees what he placed. The status line shows the draft: points,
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
  with a teleport, a vehicle, a skipped checkpoint, an edited time. Mutants such as `JOB_ORDER_IGNORED`,
  `JOB_ONCE_TWICE`, `JOB_POLYGON_OPEN`, `JOB_MERGE_DOUBLE`, `JOB_TIER_IGNORED`, `JOB_RAW_COMMAND` (an action that
  posts an arbitrary line), `JOB_SUSPEND_CHECKS`.
- `world/jobs_test.cpp` and `world/test_jobs.py` (the real server over HTTP, a Python encoder as the second reading):
  publish, versions, digest boards, policy and tiers, the job token's scope, the referee's three checks with stand-in
  relay places, limits, save and restore.
- `mod/test_jobs_world.py`: three to four copies of the real mod in the fake world through the real `coop-world`: a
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
terminal or a finish; the catalogue page and `content` jobs (Boss Battle replays first, then standard orders through
the start request `group_orders` uses, then story pieces as the catalogue finds how each starts at will); a web editor
on the dashboard's coordinate map for polygons and checkpoints (the same JSON).

**Spawns in co-op** are the hard part: each player's game is its own world. A spawn action with `where: "one"` runs in
the game that fired it; the others need the same actors. Plan: every game in the team runs the spawn itself with a
**job-scoped key** (job digest, trigger id, index) that `group_enemy_positions` uses instead of the locator UUID, so
one game holds the group and the others follow (as for camp MULEs today), and `group_enemies` shares who is down by
that key. Spawned actors are removed when the run ends, never saved.

Tests: each spawner's handler in the fake world (a stand-in actor list), the job-scoped keys through
`groupmules_test.cpp`, the catalogue's entries parsed and refused for a save that is not far enough; live: spawn a
group in two games and compare places (the MULE smoke's paired reads), a BT area's timefall in both.

Risks: spawned actors that persist in the save or break a camp's script; a boss outside its arena (tar, paths);
per-area actor limits; the catalogue's entries differing between saves (a menu row is another boss in another game).

### Phase 3: PvP

Owned by the PvP research track. The job format reserves `pvp` and the `custom` objective; the runner exposes the
`interactions` hook; relay kinds near 113..115 are left for it. Likely first pieces, all opt-in per job and per
server: races where runners may take cargo another dropped (the handover path), block the route with structures
(free build), or ping-ambush; never damage between porters until the research says how a hit could be made fair.

## Open questions for the owner

1. **Sharing a job outside a server**: a file (`.dsjob.json`) only, or also a pasted string like `DSR1-`? A job with
   triggers and polygons is several KB; a string would be long (about 5000 characters for a 300-point route with ten
   triggers).
2. **Writing from the game**: is a second, scoped job token acceptable, or should publishing stay in the launcher
   (the editor saves drafts; the launcher publishes)?
3. **Default action tiers**: the friends preset allowing bosses and the public preset only enemies, with save-writing
   actions (a catcher's crater) off everywhere until asked for. Agreed?
4. **Arena actions mid-route**: is a trip to the private room and back acceptable as a "boss trap" until real spawners
   exist, given that the porter may come back somewhere else (unknown until the first live run)?
5. **Race fairness**: count only relay-verified runs on public boards (players alone, or under identity none, get
   `track-only` results kept but not ranked)?
6. **Route challenges**: retire the `DSR1` path into jobs once jobs run live (the launcher's Challenges tab becomes
   Jobs), or keep both?
7. **Co-op rewards**: likes for every member of a finished team (as deliveries made together do), or nothing in the
   game beyond the board?

## Interfaces as built (server)

The server changes are in `world/jobs.h`, `jobs.cpp` and `job_document.cpp`. The shared core is
`mod/jobs.h/.cpp`: `parse`, `canonical`, `digestHex`, `tier`, `writesSave`, `usesFallback`, `importRoute`,
`decodePaste`, `decodeTrack` and `verify`. The server adapter calls that core directly; it has no second job parser
or runner. `JOB_CORE_DIR` in `world/Makefile` can select a shared-core snapshot for focused development checks.
Integrate the shared core before building the server.

The wire identifiers stay `coop`, `race`, `route`, `triggers`. Display names are **convoy**, **race**, **line**,
**traps**, **Strandbox**, **dry run**, **hostile mode** (reserved), and **OpenStrand link**. An abstract open-world
boss trap remains a boss-tier action. The temporary private-room replay fallback requires the separate
`job_fallback=on` policy (default off); the game also has to enable its fallback explicitly.

- All paths are under the existing secret prefix, `/coop/`. Every signed request still passes the existing complete
  signature/replay check in `Front`. Job token requests are `POST job-token {"player":ACCOUNT,"publish":false}`;
  omit `publish` for false, opt in with true for publishing from Strandbox. Under keys these requests must be signed
  by ACCOUNT; under identity none legacy account requests have the existing friends-server trust model.
- Send the job credential in `X-Coop-Job-Token` (or `X-Coop-Token` for a client with one credential-header path).
  A notice token is never a job credential. Job credentials are rejected by the gateway and all other token scopes.
  Expiry/replacement, persistence, kick and ban follow the notice-token lifetimes (30 minutes unused, 15 idle).
- `job-publish {"player":ACCOUNT,"job":DOCUMENT}` accepts a JSON object, a `DSR1-` line, or a compressed `DSJ1-`
  paste string from the shared core. `player` may be omitted when the credential names it. The server assigns the
  12-character id, version, author key and display name; to update, submit a fetched document with its server id;
  to fork, use a local id. Replies are `{id,version,digest}`. Stored signature text is the launcher's verified
  request signature; token publications have no author signature (the token proves their account).
- `GET jobs?sort=new|runs|likes|near&x=&z=&mode=coop|race&search=TEXT` returns `{format,jobs,job_actions,job_saves,
  job_board}`. `search` matches name, description or author. `GET job?id=&version=` returns `{job,digest}`; omit
  version for latest. Export the returned job object as `.dsjob.json`; the shared core makes its DSJ1 paste string.
- `job-run-start {id,version,digest,mode,team}` requires a job token or a signed call. `team` is a string (empty for
  an independent start; otherwise the countdown's id converted to decimal). Reply includes `run` and `server_ms`
  (UTC milliseconds). The first member establishes the common server start; another member may join the same
  job/digest/mode for ten seconds, up to the job's team maximum. One active run per account.
- `job-run-event {run,events:[...]}` is batched, at most once a second. An event is `{seq,ms,kind,id?,value?}`;
  `seq` increases per run; `ms` is elapsed since its server start. Kinds: checkpoint, stage, trigger, objective,
  breach, end. `id` is a document id and `value` a nonnegative integer. Up to 64 events/call, 4096/run. The server
  adds `server_ms` to each event. Reply `{ok,stamps}` includes relay-observed checkpoint/finish stamps.
- `job-run-result {run,outcome,ms,events,track}` ends only the caller's run, once. `outcome` is finished, failed or
  abandoned; `events` contains only events not previously acknowledged, with the same increasing sequence.
  Finished runs require a `DJT1-` string (`mod::jobs::encodeTrack`), with the same claimed `ms`. Shared `verify`
  replays it in the selected mode. Reply includes `verdict` (verified or track-only), `verified`, `place`, `likes`.
  Referee refusals return 403 with `message`. Failed/abandoned reports are retained without a board place.
- Relay places come only from the authenticated local broadcast relay under `identity=keys`, sampled once a second,
  in presence axes (x, up, z). Their UTC timestamps are compared to the track's relative timestamps from the run's
  server start, with linear interpolation, 30 m tolerance and at least 90% matching. Race finish times use the
  server's finish-zone stamp when available. An interrupted run is abandoned on restart; it cannot gain verification
  after its in-memory relay evidence has been lost.
- `job-remove {player?,id}` hides a job (author or signed owner); participants retain access to its history/boards.
  `job-like {player?,id}` is one catalogue like per account/job. `GET job-board?id=&digest=` returns `{on,board}`,
  ten rows by default, each with mode and team. Public race rows require verified relay evidence; friends show all.
  `job_board=off` hides ranks, while results remain in the player's history. `GET job-runs?player=ACCOUNT` is private
  to that signed/token account and includes events, stamps and submitted track. Successful convoy reports award
  their finisher one server like through the game's like history, once per run.

The world file stores a versioned `jobs` object alongside the unchanged DSR1 `challenges`; job tokens live in the
world's `job_tokens`. Jobs, versions, boards, runs and publish cooldowns survive restart. Nothing is exported through
OpenStrand links. The authenticated dashboard adds the catalogue and boards with display fields and geometry;
account credentials are excluded. Game-free coverage is in `world/jobs_test.cpp`, `world/test_jobs.py`, and the
focused jobs mutant family in `world/test_mutants.py`.

Integration check for the shared core: canonical documents must parse back with default `once:true` traps. An early
parallel implementation emitted `every:0` but rejected that value on parse; fix that in the shared parser before
integration. The server deliberately uses that parser rather than accepting a different subset on its own.
`DJT1` currently carries position, time, vehicle and suspension; cargo/vitals/boss outcomes absent from that format
remain unverified, as the shared runner's verifier reports them. A suspended trace with no permitted fallback is
refused by the server even if a replay runner would otherwise trust it.
