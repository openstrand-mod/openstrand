# Porter level

What you do on a server, kept for good. For players, hosts and contributors. Status: Experimental.

## For players

Your **porter level** belongs to you on that server, not to a save: it is the same whatever save you play, and it never goes down. Find it under **F11**, **Porters**, on the first card,
with your title, what is missing to the next level, and your medals. Everybody's level stands behind their name in the game (**Lv 12**) and on their card under **Who is here**. The game
tells you when you reach a level, a new title or a medal.

| What counts | Points |
|---|---|
| A job done (each job once a day) | 10 |
| A match won (ten a day) | 15 |
| A best run that beats somebody (each job's board once a day) | 25 |
| Another player does a job you made (at most 20 for a job each day) | 2 |
| A [world event](world-events.md) seen through | 40 |
| A delivery of the game's own orders | 10 |
| A structure built / raised by a level | 2 / 3 |
| A kilometre walked / driven | 2 / 1 |
| [The goal of the week](#the-goal-of-the-week) reached together, if you helped | 50 |
| A like from another player | 1 |
| A MULE brought down | 1 |

A level asks for 50 points more than the one before: level 2 begins at 50 points, 5 at 500, 10 at 2,250, 20 at 9,500, 50 at 61,250.

| From level | Title | From level | Title |
|---|---|---|---|
| 1 | Newcomer | 30 | Seasoned porter |
| 5 | Runner | 40 | Veteran porter |
| 10 | Courier | 50 | Master porter |
| 15 | Porter | 75 | Great deliverer |
| 20 | Trusted porter | 100 | Legend |

**Medals** come in bronze, silver and gold:

| Medal | For | Bronze, silver, gold |
|---|---|---|
| Job runner | jobs done | 10, 100, 500 |
| Match winner | matches won | 5, 50, 250 |
| Event regular | world events seen through | 3, 25, 100 |
| All together | goals of the week you helped to reach | 1, 5, 20 |
| Deliverer | the game's own orders delivered | 10, 100, 500 |
| On foot | kilometres walked | 50, 250, 1,000 |
| On the road | kilometres driven | 100, 500, 2,000 |
| Builder | structures built | 10, 100, 500 |
| Job maker | others doing your jobs | 5, 50, 250 |
| Well liked | likes from others | 100, 1,000, 10,000 |
| MULE breaker | MULEs brought down | 25, 250, 1,000 |

The **porters of the week** ([Something to play](job-finder.md)) stand on the same shelf and begin again each Monday; the ten who did most of all time come after them.

### The goal of the week

From Monday to Sunday everybody on a server works for one goal: so many points, brought in by all of you together. The card **Everyone together** under **F11**, **Porters**, shows how far you are and how many
helped. When it is reached, whoever helped gets 50 points, and so does everybody who still helps that week. The next week asks for a tenth more than you brought in this one, never for less than 300.
What counts is what counts for the porters of the week: jobs, matches, best runs, others doing your jobs, and world events. On a sign, `[the goal]` shows it.

## For hosts

On with the rule `open_play`; the lists of others need `job_board` too. Nothing to set up: the server keeps the count in the world file (`jobs.careers`), so a new version or a restart takes nothing
away. Distances and structures need player keys (`identity=keys`).

## How it works

- `common/porterlevel.h`: what counts, the levels, titles and medals; used by the server and the game.
- `Jobs::tally` (`world/jobs.cpp`): what each day brought, taken as the most it ever came to that day. A day is closed when the next one begins. So a job that is removed, a best run that is beaten or an old
  run that is dropped takes nothing away. Days nobody looked at are worked out from the runs still kept, so a server from before starts with what it still has.
- The rest comes from the player's statistics on the server (`World::porterFacts`), which never fall either.
- The goal (`common/weekgoal.h`, `Jobs::together`) is kept in the world file (`jobs.goal`): its week, what it asks for, the most it came to and when it was reached. A job that is removed takes nothing from it. `week.goal` in
  `GET jobs` tells it.
- `porters` in `GET jobs` ([server API](../server-api.md#job-call-fields)); `Finder::standing` and the name tags show it.
