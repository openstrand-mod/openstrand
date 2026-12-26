# Something to play

The job finder: one key in the game that finds a job or match on the server, asks the others, takes you to its start and begins it. For
players, hosts and contributors. Status: Experimental; seen live with two game copies on one PC (2026-12-22).

## For players

It is on by itself on a server whose rule `open_play` is on, such as the main server (**Play online** in the launcher). The key is **F11**, and it
always does the next thing; a line at the top of the screen says what:

| When | F11 |
|---|---|
| Nothing is loaded | Opens **Find something to play** |
| Another player wants to play something | Joins them: the job is loaded and you are taken to its start |
| A job is loaded and its start is more than 60 m away | Takes you there. Whoever pressed **Play** on a job, joined somebody or signed up for an event is taken there from any distance |
| You stand at the start | Starts it for everyone there |
| A job is over | Opens **Right now**: **Play again** (the others are asked too), **I liked it** (once; its maker is told and it moves up the list), **Go back** |
| A job runs | Opens the list; **Right now** has **Leave** |

**Hold F11** for half a second and the list opens in every case, also while somebody asks you along or a job waits for you to go to its start.

The **job of the day** stands first and under **Right now**, with the best of today and how long it lasts. Under **Right now** whoever wants to play and whoever builds something with others comes before it. When nobody looks for players F11 opens on it.

**Who is here** lists everyone else on the server, the nearest first: how far away they are, what they do (in a job, looking for players, building), and
their likes, distance and deliveries as a porter. **Go to them** sets you
down beside them, and **Go back**, under **Right now**, brings you back. It needs you on foot, both of you out in the world and on the same map, and the server's rule `travel`. Who chose in
the launcher to see nobody, or friends only ([**Who I see**](../../players/launcher.md)), is not listed for others. They are told that you are coming. The message feed says when somebody arrives on the server while you play (`mod/arrivals.h`), at most every 20 s, not for who was there before you nor for who was gone for less than ten minutes.
**Del** (**X** on a controller) offers what else there is to do about the card. A player can be silenced, for you alone and until you turn it back: no chat, quick chat, calls, pings or invitations from them. A player or a job
can be reported to the server's owner ([reports](../server-api.md)). What playing
together needs (a rescue, a hand-over, a run you are both in) still comes. Kept in `mod/silenced.txt`, by the player's number on the server; text chat needs a server of this version.

The last shelf, **Porters**, begins with your own [porter level](porter-level.md), which stays for good. Then come the porters of the week, the ten players with the most points since Monday and your own place: a job done is 10 points (each job once a day), a match won 15, a best run
that beats somebody 25, and every other player who does a job you made 2. The first three have their place on their name tag and on their card under **Who is here**.

<a id="what-you-came-for"></a>**What you came for.** The launcher asks it on **Play online** (`play_as`). **Deliver in peace**: F11 opens on **Deliveries and races**, and no line asks you along; the
wishes of others still stand under **Right now**. **Meet people**: F11 opens on **Who is here**. **Build**: the first line of the game names the key of Strandbox. **Jobs and matches**: as described here.

In the list: the arrow keys choose, **PgUp**/**PgDn** change the shelf (**Right now**, **Who is here**, **Matches**, **Deliveries and races**, **Fights**, **Everything**, **Porters**), typing
searches, **Enter** plays, **Esc** closes. A controller works too. Afterwards **Right now** offers **Go back** to where you were before.

You are not taken anywhere while you ride, are down or watch a scene. Jobs on the other map (east or central) say so and cannot be reached.
In a **hostile match** the players may shove each other (**U**, or your own shove key); you take part by choosing one. It never costs blood or cargo there.

**Under way.** A convoy or a points match that goes on and is not full is listed under **Right now** (`running` in `GET jobs`: its members say so every ten seconds, and it leaves the list with the last of them). A run that is over for the player is not offered to him again. Joining
takes the player to its start and in, on the others' clock; they tell him what happened (`Glue::tellAgain`: Started, checkpoints, triggers, points; events may come twice or in any
order). In a team match he takes the smallest side. His run has no place on the boards. A plain race cannot be joined late.

**Change it.** Under **Right now**, for the job taken from the list last: it opens in the [Strandbox](strandbox.md#building-from-the-air), the player's own with its id (publishing makes
the next version), someone else's as a fork. `GET job` says `mine`.

**A job from above.** The card looked at for a moment shows the job's places on a small map, north up: start, way, checkpoints, zones, cover, vehicles, cargo and enemies
(`finder::planOf`, read once with `job`).

**Links.** Publishing a job on the main server copies its link. The link opens a page with **Open in the launcher**; the launcher then plays online and
the finder opens on that job. Pasting the link under **Join a friend** does the same.

## For hosts

| Rule | Does |
|---|---|
| `open_play=on` | Every launcher that joins turns jobs, the finder and, with `jobs=everyone`, the Strandbox on, with no setting of the player's |
| `job_events=20` | With a job that grows with its players on the list: a [world event](world-events.md) every 20 minutes, with signing up. Otherwise every 20 minutes the server itself invites everyone to one of its jobs or matches, the one that waited longest, when at least two players are on and nobody else asks. The invitation stands two minutes. Never a hostile match |
| `travel=everyone` (`friends`), `travel_cases=1000`, `travel_cooldown=15` | **Go to them** works, with the cargo on your back, every 15 seconds. The installer sets these with `--open yes` |
| `jobs`, `job_actions`, `hostile` | Who publishes, how far a job may go, whether hostile matches exist |

`openstrand-server --public-prefix NAME` opens a second address path beside the secret one, so nobody needs an invite; it needs `identity=keys`. The
installer does both with `--open yes` ([rented server](../../hosting/rented-server.md)).

## How it works

- **Who is here** comes with the travel answer the mod reads every second (`here` in `POST …/coop/travel`, [travel](travel.md)); the move itself is the finder's own: he is held at the place until the ground is
  under him (`Runtime::tickFinderMove`), as on the way to a job.
- `mod/finder.h` decides (pure, `finder-test`), `mod/mod_runtime_finder.cpp` reads and moves, `mod/overlay_ui.cpp` draws ([overlay](overlay.md)).
- The list is `GET /coop/jobs`, read every 45 s, every 10 s while open: with each job its start, map region and best result, and under `open_play`
  `asking`: who wants to play what, told in the last minute.
- A game with a job loaded says so every 10 s (`JobJoin` without a convoy, state loaded). Under `open_play` the relay passes one such wish every 10 s to
  everyone on the server, not only to players near.
- Far from here the ground is not loaded: the player is held at the start until the ground is there, at most 12 s, then set on it.
- Config: `job_finder`, `play_key` (122), `job_open` (a job id), `job_links`; the launcher writes them.

Live check: `JOBMATCH_PARTS=find dskit smoke jobmatch TAG`. Pictures without the game: `build/overlay-shot find|ask`.
