# The online world

What makes a server a place to live in, not only a list of matches. For contributors. Status: every part of the plan is built and was
seen live with two players on one PC; what comes later is at the end.

The rule for all of it: **the server is what remembers.** A player's save is how they get in, with whatever gear they like; what they did, what they own, which side they are on and what stands in the world
belong to the server. So the ready-made save is as good as one's own, and nothing here ever writes into a save.

| Part | For the player | State |
|---|---|---|
| [The way in](../reference/launcher.md#the-save-for-play-online) | Choose a save (everything unlocked, or one's own) and what one came for | Built, seen live |
| [Porter level](../reference/features/porter-level.md) | Points, levels, titles and medals for good | Built, seen live |
| [World events](../reference/features/world-events.md) | A time everybody knows, sign up, waves and bosses that grow with the players | Built, seen live |
| [Homes and other places](../reference/features/places.md) | What you build stays in the world for everybody | Built, seen live |
| [Hub](../reference/features/places.md#a-hub) | One place to meet, with people, boards and the way to everything | Built, seen live |
| [Sides and quest lines](../reference/features/factions.md) | Bridges, MULEs, The Drowned: work that counts for them, ranks on the name tag, jobs of their own, jobs that open one after the other | Built, seen live |
| [Crews](../reference/features/crews.md) | Players who belong together for good: a name, a mark before their names, points for all of them each week | Built, seen live |
| [People on the way](../reference/features/passers.md) | Porters and preppers on the paths players walked, with news and something to take along | Built, seen live |
| [The goal of the week](../reference/features/porter-level.md#the-goal-of-the-week) | Everybody on a server works for so many points together | Built |
| [The world that is ready](../hosting/ready-world.md) | Quests for each side, events and a hub from the first start, on every server that has something to play | Built, seen live |

## World events

**For the player.** F11 shows the next one first: what it is, when it begins, who has signed up. **Enter** signs you up. Shortly before it begins everyone signed up is taken there, a countdown runs, and it starts by itself. Who comes
late can still join while it is under way. The more players, the more enemies and the tougher the bosses. Seeing it through is worth 40 points for the porter level and counts for the medal **Event regular**.

**It is a job.** An event is an ordinary convoy job, so everything the Strandbox can build works in one, and anybody can make one: a job becomes fit for an event when an enemy in it has the option **More with more players**.

| Piece | How |
|---|---|
| `crowd` (enemy option, percent) | For each player after the first so many percent more: of a group its number, of a boss its life. Whoever sets a trigger off tells how many play, in the bits a trigger that picks uses, so every game makes the same |
| When | Rule `job_events` (minutes): the server's clock divided by it, so the time is the same for everybody and after a restart. Which job follows from the slot, each of the fit ones in turn |
| Signing up | `POST job-event`; kept in memory until the event is over. `GET jobs` tells `event`: the job, its start, who signed up |
| Getting there | The game of whoever signed up loads the job and goes to its start 45 s before |
| Beginning | The first of the list whose game stands at the start begins it; if nothing happened after some seconds, the next |

Two events, a line of three jobs for each side and a hub come with every server that has `open_play` ([The world that is
ready](../hosting/ready-world.md), rule `ready_world`).

With no fit job on the server, `job_events` does what it did before: it asks for an ordinary job.

## Persistent building and homes

Built as [places](../reference/features/places.md): a circle of ground whose middle is the start of a Strandbox draft. People walk about in them by the server's clock. Still open: scenery that moves. [Portals](../reference/features/places.md#portals) lead from a home to the hub, and from there to the homes. A home can be
opened to the crew of whoever made it (`place-crew`); what they had before is kept, so nobody can spoil it for good.

## Hub

A place that belongs to the server: made with the same tools by its owner, with people who open the list on the right page and signs that tell the news. Still open: a portal to the next event. [People on the way](../reference/features/passers.md), who walk where players walked, greet and tell what goes on, make the rest of the
world less empty, and hand over small parcels for somebody else.

## Factions and quest lines

Built as [sides and quest lines](../reference/features/factions.md): three sides with ranks, jobs for one side only (`faction`), and jobs that open after another (`after`). What a rank gives is a name and work, never power over others.
Land around each city and prepper belongs to the side that did most there in a week. In a match with `factions` the teams are the sides themselves. Still open: a look for each side, the land shown on the game's own map, and ready-made quest lines that come with the mod.

## Crews

Built as [crews](../reference/features/crews.md). One names a crew, asks others along or lets them ask, and what each does counts for all. A crew has no side: its members may play for different ones. Still open: jobs only for a crew, and matches of crew against
crew.

## Later

- A job only for a crew, and crew against crew.
- MULE camps a side can hold.
- Something of a side to wear, not only its name on the name tag.
- More than one place to meet: one in each part of the map.
