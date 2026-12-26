# Jobs

How to play a job: turning jobs on, loading a job, convoys and races, the countdown, checkpoints, rules, traps and
results. For players and testers. To make
a job, see [Strandbox](strandbox.md); the job format and the server's referee are described in
[Jobs (reference)](../reference/features/jobs.md).

- [What a job is](#what-a-job-is)
- [The easy way](#the-easy-way)
- [Turning jobs on](#turning-jobs-on)
- [Launcher Jobs tab](#launcher-jobs-tab)
- [Loading a job](#loading-a-job)
- [Convoy and race](#convoy-and-race)
- [The start and the countdown](#the-start-and-the-countdown)
- [While a job runs](#while-a-job-runs)
- [Rules](#rules)
- [Traps](#traps)
  - [Traps in a convoy](#traps-in-a-convoy)
- [Results and the board](#results-and-the-board)
- [Limits](#limits)

## What a job is

A job is one piece of play that anyone can start at will: a start zone, checkpoints to reach, optionally a line to
follow, rules, and triggers that show a message, bring timefall or spring a trap. The mod runs community jobs and
starts the game's own content for story jobs.

- **Community jobs** are made by players in [Strandbox](strandbox.md) and published to a server. **Story jobs**
  start a standard order available in your save or one of six Boss Battle replays from the built-in catalogue.
- A job is shared as a file (`<name>.dsjob.json`) or as a paste string (`DSJ1-...`). A route challenge string
  (`DSR1-...`) loads as a job with one stage ([Route challenges](route-challenges.md)).
- A job is played alone, as a **convoy** (players completing it together) or as a **race** (players against each
  other). Jobs that list hostile mode also allow an opt-in [hostile race](#hostile-races).

## The easy way

Choose **Play online** in the launcher and press **F11** in the game: [Something to play](../reference/features/job-finder.md). [The world online](online-world.md) says what there is to do there besides. Everything is on by itself there.
The rest of this page is for other servers and for the details.

What you see on the way:

- **The flight along it.** At the start of a job you have not played yet the camera flies along it once. Any key ends it.
- **Three, two, one, go.**
- **The card at the top:** your time and the best one, what to do next and how far, your place in a race, the checkpoints.
- **The best run** runs beside you as a light with its player's name. At each checkpoint you hear how far ahead or behind you are. Beat it, and yours is the one the others see.
- **The job of the day** stands first in the list: one job for everyone, with who did it best today.
- **World events** stand under **Right now** with their time. Sign up, and you are taken there when it begins; the more of you, the more enemies ([World events](../reference/features/world-events.md)).
- **Homes** has the places that stay on this server: go to anybody's, or build your own in the Strandbox ([Homes](../reference/features/places.md)).
- **A side to play for.** Under **Porters** you join Bridges, the MULEs or The Drowned; what you do counts for them, and your rank stands on your name ([Sides and quest lines](../reference/features/factions.md)).
- **A crew.** Under **Crews** you begin one with a name, join one, or ask whoever is here into yours. Its mark stands before all your names, and what each of you does counts for it ([Crews](../reference/features/crews.md)).
- **What comes next.** Some jobs open only after another one. Their card says which, and once you have finished that one the play key offers the next.
- **Porters** is the last shelf: your [porter level](../reference/features/porter-level.md) with its title and medals, which you keep for good, the porters of the week, and who did most of all time.

## Turning jobs on

On the main server (**Play online**) and in **Play solo** jobs are on, and so is building them. Nothing has to be set.

On a group server they are off until one of these applies:

- **A job chosen in the launcher:** **More**, **Jobs**, **Begin my next game with it**. Your next game on that server begins with it.
- **Publish jobs from Strandbox on group servers (opt-in):** a launcher setting, off by default. It turns jobs and Strandbox on in
  every group game and lets you publish there (**F6**). A server that does not take jobs stops the start with a message; turn the
  setting off to join it.
- **Test mode:** the server's rules turn it on for everyone. It also turns on the debug menu (**F7**).

| To | You need |
|---|---|
| Run a job from a `DSJ1-` string or a file, alone, as a convoy or as a race | Any of the above |
| Open Strandbox | **F6**, with publishing enabled; also **F7** in test mode |
| Have your result counted on the server | A job chosen in the launcher or found with **F11**, or the publishing setting |
| Publish from Strandbox | The publishing setting |

## Launcher Jobs tab

In the game **F11** finds and starts jobs. The launcher's page is for looking at them before, and for a job that should be there as the
game starts.

1. Open **More**, then **Jobs**. The list is that of the server you joined or hosted last; **Refresh** asks for it again.
2. Choose **New** or **Most liked**, and **Convoy**, **Race** or **Hostile** if you want only those.
3. Select a job to see what it is about, how many can play it, who is in the way and its rules. **Like** it, or take the like back.
4. Choose how to play it, then **Begin my next game with it**. Close the game if it runs, and start it again from the launcher. Go to
   the job's start to begin. **Begin without it** takes the choice back.
5. **A job somebody sent you:** paste its link or its text and choose **Look at it**. A link opens the job on the main server. A text
   shows the job here; it is checked and not published.
6. **Copy as text** gives you the job as one line of text to send to anyone. **Ideas for your own** opens [Job recipes](job-recipes.md).

The choice is kept when the launcher closes, and is used up by one start on that server; a failed start and a game alone keep it. The
launcher checks the server's rules again before it loads the job, and hides the ways of playing the server does not allow, with the
reason. A server may keep results to itself (`job_board=off`); its list stays. The rule `jobs` is about publishing only.
Looking at jobs and choosing one do not turn on **Publish jobs from Strandbox on group servers (opt-in)**.

## Loading a job

- **In-game job board:** with jobs on, use **F7** → **Job board** when the debug menu is enabled, or your configured
  `job_board_key` (off by default). **Left**/**Right** switches between **Community** and **Story**;
  **PgUp**/**PgDn** filters the mode. Select a row with **Enter**, then load as a convoy or race or start the loaded
  job. Community rows also offer the board and likes. Community jobs need a connection and a job token;
  **Story** lists the built-in catalogue and explains unavailable entries.
  A standard order must be available in your save. A Boss Battle story job requests the private room and starts the
  replay there; it can also start when you are already in the room.
- **In Strandbox** ([Opening Strandbox](strandbox.md#opening-strandbox)): on the Job page, **Open a DSJ1 string from
  the clipboard** or **Open a server job (type its id)**. Then on the Dry run page choose **Dry run: run the draft alone now**. A dry run
  is always alone and is never reported to the server ([Dry run](strandbox.md#dry-run)).
- **The `puppet.job` command file:** a run as a convoy or a race, and a run the server referees, are started through
  the mod's command file `puppet.job` in `%LOCALAPPDATA%\OpenStrand\redirect-data\mod\`: `fetch ID [coop|race]`
  (a job published on this server), `load NAME [coop|race]` (a file `jobs\NAME.dsjob.json`, or a `DSJ1-` or `DSR1-`
  string), `go` (the countdown), `abandon`, `unload`. Each line ends with the game's run stamp
  ([command files](../reference/debug-menu.md#inventory)).
- **Finding jobs:** the server's live dashboard lists its jobs with author, modes, length, tier, runs, likes and the
  three best times, where the server's `dashboard` rule lets players see it. A job's id is shown to its author on
  Strandbox's Job page after publishing.

The [launcher's Jobs tab](#launcher-jobs-tab) queues a community job before launch. The in-game job board loads
community and story jobs while the game runs.

When a job is loaded, the info log says `NAME loaded (convoy, 1 stage). Go to its start.`, the start is a HUD marker,
and the caption gives the distance to it.

## Convoy and race

| | Convoy | Race |
|---|---|---|
| Players | One team, between the job's minimum and maximum team size (1 to 32) | Each runner on their own |
| Checkpoints and stages | Shared: a checkpoint counts for the team when one member reaches it (or, if the job says so, all) | Each runner's own |
| Triggers | Fired once for the team, by the first member who sets them off | Each runner's own |
| Fast travel | As the job's rules say | Always fails the run |
| Result | Every member still in finishes with the team's time | Each runner's own time, ranked |

- In a convoy, a member who breaks a rule set for each runner drops out with the reason and the others go on; a rule
  set for the team fails everyone.
- Convoy members keep their merged progress anywhere on the server: the relay passes the convoy's events to every
  member, not only to the players near.

## The start and the countdown

1. Go to the start zone (a circle of 2 to 50 m). If the job asks for cases, carry at least that many.
2. A job with a countdown (every job made in Strandbox) starts on `go`, given by a player in the start zone. On a
   server, the start is sent to every player near who is shown that player; each game that has the same job loaded
   counts down 5 s. A convoy starts only when its minimum team size is in the start zone. Alone or offline, the
   countdown runs in your game only.
3. At the end of the countdown the clock starts. A player who is not in the start zone then is told
   `Not at the start of NAME when it started: go back and start it again.`
4. A job without a countdown starts when you leave the start zone.

If the server does not answer within 3 s, the info log says `No answer: this server cannot start jobs together.`

## While a job runs

- **Caption:** the job's name, stage, clock and time limit, and the next place, on the caption line the keys page
  (**F1**) uses. It appears while no other caption (the debug menu, Strandbox, chat, **F1**, the player list) is up.
- **HUD markers:** the next checkpoint and the finish. They are not saved with the game.
- **Info log:** `NAME reached.` for each checkpoint, `Stage 2/3.`, warnings, and the job's own messages.
- **Checkpoints:** in a job made in Strandbox, every checkpoint in the order placed, then the finish.
- **The line:** when the job's line must be followed, it has a corridor (2 to 100 m wide, measured flat). Leaving it
  shows `Leaving the line's corridor: 5 s. Corridor: 12 m away.`; returning shows `Back in the corridor.` Outside it
  past the grace (0 to 60 s), the run fails.
- **Stopping:** `abandon`, loading another job, or leaving the server ends the run as abandoned.

## Rules

A job's author sets each rule to warn, fail or penalty:

| Rule | Checked from |
|---|---|
| No vehicles | Riding a vehicle, or riding along on someone else's; speed on foot |
| Time limit | The job's clock (1 s to 12 h) |
| At least N cases | The cases you carry (1 to 40) |
| No death, never down, not caught by BTs | Your porter's state |
| No fast travel | Teleports and fast travel |

- **Warn:** the info log says `Against the rules: rode a vehicle.` and the result lists it.
- **Penalty:** the given seconds are added to your time (`Penalty 30 s: ...`).
- **Fail:** the run ends with the reason (`NAME failed: ...`).

A value the mod cannot read never fails a run; the result says so (for example, cases unverified). Rules the mod
cannot check (vehicle kind, cargo damage, weight, use of structures, equipment, time of day) are not offered.

## Traps

A trap is a trigger that brings enemies when a runner sets it off: by entering or leaving an area, reaching a
checkpoint, after a number of seconds, or when the runner is down or caught. Traps use the game's own open-world
spawning. In a convoy a trap fires once, for the member who sets it off, and reaches every member within 300 m of its
place ([Traps in a convoy](#traps-in-a-convoy)).

| Trap | What happens | Where it works |
|---|---|---|
| Catcher boss trap (any catcher, octopus or quad) | A BT catcher fight starts at the trap's place | Only inside a BT area loaded in your game |
| MULE trap (1 to 8 MULEs) | New MULEs come through the game's reinforcement request | Near a MULE patrol path loaded in your game |
| Titan or whale boss trap | The boss's arena is loaded around you before you reach the trap, then the titan or the whale comes at the trap's place | Anywhere in the open world, with `job_arena_bosses` (on in test mode) |

- A trap that cannot start says why in the info log (`They did not come: ...`) and the run goes on.
  A catcher that is not fighting within 30 s is reported as `The trap's catcher never came.`
- A catcher fight that ends without a game over counts as beaten (`Catcher beaten.`).
- When the stage the trap fired in or the run ends, the mod ends a trap's catcher fight, takes out the cleared area it
  leaves (so your save keeps none) and releases the trap's MULEs.
- A titan or whale is beaten only when its life runs out. If it leaves the fight with life left, the trap ends
  without a win and the run goes on; if it kills you, the run fails. When the trap's stage or the run ends, after a
  Game Over, or when you abandon the job, the mod sends the boss away and gives the arena back. In a convoy only the
  member who set it off has the fight: the others are told, and nobody can join it as a visitor.
- A titan and a whale trap may run at the same time (one of each boss); each boss is beaten by its own fight.
- BT traps and boss traps with Higgs or Cliff are Planned: the job runner refuses these kinds.
- The server limits traps by its `job_actions` rule: boss traps need `boss` (presets Friends and Solo), MULE traps
  `enemies` (every preset). A job above the server's limit is refused when published and when a run starts
  ([server rules](../hosting/server-rules.md#jobs)).

### Traps in a convoy

| Trap | The member who set it off | The other members within 300 m of the trap |
|---|---|---|
| MULE trap | MULEs at the trap's place | The same number of MULEs at the same place, in their own games |
| Catcher boss trap | The catcher fight, which they own | Join their fight as visitors: one fight, one catcher's life, damage from everyone |

- A member farther than 300 m from the trap's place when it fires does not get it.
- Joining the fight needs fights with visitors: **host** on the game of the member who sets the trap off, **join** on
  the others (`host_fights`, `join_fights`; the launcher's **Fights together** box writes both, on by default in group play since 2026-12-16), and a server that runs
  fights (`--fight-visitors`) ([Fights with visitors](../reference/features/fights.md#fights-with-visitors)). Without
  them the fight is only in the game of the member who set it off.
- When the trap's stage or the run ends, each game cleans up its own part: its MULEs released, the fight it owns or
  shows as a visitor ended, and the cleared area it leaves taken out. If a visit ends without the owner's clear,
  the mod sends the shown fight back at the next opportunity with the porter in play and removes its new cleared
  area. It leaves the player's own fight alone.

## Results and the board

At the end the info log says `NAME finished in 4:12.5.`, with any penalties, or why it failed. A run is reported to
the server when the game has a job token and the job was published on that server. The server referees a finished
run and answers with a verdict, shown in the info log and the caption:

| Verdict | Meaning |
|---|---|
| Verified | The server replayed your track, it fits the server's clock, and your places on the relay match the track |
| Track-only | The track and the clock passed, but the server had no relay places for you (a server without player keys, or you were not on the relay) |
| Refused | The run broke a check; the reason is given and the run is never on the board |

- **The board:** each player's best time per job, ten rows shown. Renaming a job keeps its board; moving a checkpoint
  or changing a rule starts a new one.
- **Races:** a race started together ranks by the server's own finish time from the common start, penalties added. On
  a server with the Public preset, race boards show only verified runs; on Friends servers, every run.
- **Convoys:** every member who finishes gets the board place and one like, saved in the game's like history.
- The server's `job_board` rule can hide boards and ranks.

## Hostile races

Queuing a job in **hostile** mode in the launcher's **Jobs** tab enables `hostile`
(off by default) for that group launch. The server must also enable its `hostile` rule, and the job must list that
mode. The server's `hostile_damage` rule says how hard players can hurt each other, and the tab names it before you queue:
**Hostile: stamina only** (a hit costs stamina at most, never blood or cargo, and gunfire at another player does nothing) or
**Hostile: full damage** (gunfire, punches and kicks cost blood; the shove still costs stamina; cargo is never damaged).
**Hostile: as the job says** is the rule most servers have: only in a [shoot-out](strandbox.md#shoot-outs) do players shoot each other, and it says so before you join. Queuing is your opt-in to that level only. If the server changes the rule, your queued race is refused at launch and you queue
it again to opt in to the new level. Start the job together. For a job loaded by command instead, enable `hostile` in the mod config, only when
you want contact with rivals, and load the job in hostile mode.

A shove reaches a shown rival within 3 m and takes 40 % of maximum stamina, leaving at least 20 %. A job can also
allow battery drain: the same reach, drain and floor, applied to battery charge. Neither action touches blood or
cargo, on any level. Use the configured shove key (`hostile_key`, off by default), or the stamped `puppet.job shove` and
`puppet.job battery` commands. Battery drain requires a job published on this server.

Both actions share a 1.5 s cooldown and 10 s of victim immunity. Contact is refused at the job's start and finish,
while loading or in a game event, when down or caught, and outside the running hostile race. A job that sets its own
hostile rules chooses which of the two actions it allows and never allows them between friends, even if the server
allows friendly fire.

The result and job board show hits landed/taken, time and observed boss damage share. The attacker counts a hit only
when the victim confirms it. Boss share is "unknown" when no readable boss damage was observed. These scores describe
this run; each new job starts them at zero. Cargo knock-off is Planned and is not built.

## Limits

- The launcher lists community jobs. Story jobs use the [in-game job board](../reference/features/jobs.md#the-job-board-as-built).
- Jobs are not carried over an OpenStrand link; a job string or file can be loaded anywhere.
- One open run per player on a server.
- A modified game that reports plausible places to the relay is not detected.
