# World events

A time everybody knows, a list to sign up on, and enemies that grow with the number of players. For players, job makers, hosts and contributors. Status: Experimental.

## For players

**F11** shows the next world event first, under **Right now**: what it is, when it begins and who has signed up. **Enter** signs you up, once more takes you off the list. Five minutes before it begins, and again in the last minute and a half, the game
tells you too; the play key then signs you up without the list.

About 45 seconds before the time you are taken to its start. It begins by itself. Whoever comes later joins it under **Right now** while it is under way. Seeing it through is worth 40 points for your
[porter level](porter-level.md), besides those for the job, and counts for the medal **Event regular** (3, 25, 100).

## For job makers

Every convoy job can be one, once it grows with its players. Choose an enemy in the Strandbox and set **More with more players**: for each player after the first, so many percent more of it. A group gets larger, up to the most of its kind; a boss gets tougher, and stands in each of your games with one life for all.
Under **Begin with**, **MULE storm**, **Night of the whale** and **The titan's guard** are made for it.
Four MULEs with 50 % are four for one player, six for two, ten for four. It counts who plays at the moment the enemies are called. Those called at the very start come three seconds later, so that every game knows by then who plays. Once published, the job is in the row of events, unless it is for one [side](factions.md) only or comes after another job.

A match between the [sides of the server](factions.md) that ends by the clock is one too, played as the match it is: **Side against side**, for example. Then everybody who signed up plays for their side, and whoever is on none is dealt out.

## For hosts

`open_play=on` is enough: `job_events` is 20 unless you change it, and three events [come with the server](../../hosting/ready-world.md). That means every 20 minutes, by the clock (12:00, 12:20, 12:40), so the time is the same for everybody and stays so after a restart. The jobs that are fit take turns. While the server has none,
`job_events` asks for an ordinary job as before ([Something to play](job-finder.md#for-hosts)).

## How it works

- **`crowd`** (`mod/trapopts.h`, `0..400`): `Runner::sized` multiplies the count or the boss's life as a trigger goes off. Whoever sets it off sends how many play in the bits that a trigger that picks one of its actions
  uses (`TrapFire`), so all games make the same number. A job with it has format 8.
- **The timetable** (`Jobs::worldEvent`, `Jobs::eventAt`, `world/jobs.cpp`): the start is the server's clock divided by the interval; the job follows from the slot. The list of names is in memory only: a restart empties it.
- **`event` in `GET jobs`, `POST job-event`**: [server API](../server-api.md#job-call-fields).
- **Getting there and beginning** (`Finder::eventStep`, `mod/finder.cpp`): the game of whoever signed up fetches the job and goes to its start 45 s before. The first on the list who stands there begins it; if nothing happened, the
  next after six seconds more.
- **Seen through:** a run of the job that was due, begun from 30 s before to 15 minutes after its time (`Run::event`, set as it begins), finished, once for each time (`Jobs::did`).
