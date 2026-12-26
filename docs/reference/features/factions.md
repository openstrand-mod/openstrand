# Sides and quest lines

Status: Experimental

On a server open to everyone you can play for a side. What you do counts for it, and earns you a rank that others read beside your name.

## For players

**F11**, **Porters**, has a card for each side. **Enter** joins it. Until you have one, **Right now** has the card **Choose a side**.

| Side | Who they are | Their own work, which counts twice |
|---|---|---|
| Bridges | They carry what others need, and build the way there | Deliveries, races, escorts, standing up to MULEs |
| MULEs | They take what others carry, because they cannot stop | Matches against others, raids, stolen cargo |
| The Drowned | They follow the tar, and what lives in it | BTs, nights, everything that comes out of the tar |

| What | Points for your side |
|---|---:|
| A job done, each job once a day | 10 |
| A match won, at most ten a day | 15 |
| A [world event](world-events.md) seen through | 40 |

| From | Bridges | MULEs | The Drowned |
|---:|---|---|---|
| 0 | Recruit | Stray | Listener |
| 100 | Carrier | Lookout | Wader |
| 400 | Pathfinder | Raider | Tar walker |
| 1,000 | Line keeper | Ringleader | Caller |
| 2,500 | Captain | Camp boss | Voice of the deep |
| 6,000 | Pillar of the network | King of the road | Tide bringer |

- **Your rank** stands on your name tag after your level, and on your card under **Who is here**. It gives you a name and work, never power over anybody.
- **Changing or leaving** is possible three days after you joined. What you did for the side before stays yours and is there again when you come back. **Del** (X on a controller) on your own side's card leaves it.
- **This week** the cards show what each side did since Monday, and how many players did it.
- **Land.** The country around every city and prepper can belong to a side. What is done in a job counts for the land the job begins in, and the side that did most there in the last seven days holds it: two jobs are enough where nobody else has been. As much as another side did is not enough, and then nobody holds it. You are told in a line when you come into land that somebody holds; the cards of the sides say what is theirs, and the card of a job whose land it begins in. Holding land gives no points and keeps nobody out.
- What you did before you joined counts for nobody's side. It still counts for your [porter level](porter-level.md).

**Jobs of a side.** Some jobs are only for one side: their card says so. Others can play them together with somebody of that side.

**Side against side.** Some matches are fought by the sides themselves: whoever is a MULE plays for the MULEs, with all the others who are. It counts twice for each of the three, and on a server with a timetable it can be the next [world event](world-events.md). If you are on no side, you are dealt out to one for that match.

**Quest lines.** A job can come after another one. Its card says which, and it opens as soon as you have finished that one, whenever that was. You are told, and the play key offers it next.

## For whoever builds

**Teams**, **The sides of the server**, in the rules of a match makes its teams the three sides. **Side against side** on the shelf **Begin with** is a whole one: a base for each, and four zones between them.

Two more rules of a job in the Strandbox, under **Rules**, and on the server's web page:

- **Who it is for**: everyone, or one side.
- Each side has a line of three jobs that [comes with the server](../../hosting/ready-world.md).
- **Comes after**: one of the jobs you published on this server. Publish the first part, then the second with **Comes after** on it, and so on. A job that is taken away holds nobody up: what came after it is open.

People who talk can tell the story in each part, and **Opens the list** at the end of what they say leads on ([people](../../design/people.md)). On a [sign](../../design/signs.md), `[the sides]` shows how the three stand this week, and `[the land]` whose land the sign stands in.

## For hosts

Sides are there with the rule `open_play`; nothing has to be set up. `common/factions.h` has the names, ranks and points.

## How it works

- `common/factions.h` (pure): the sides, their ranks, what work is worth, how long until one may change.
- **Whose own kind of work** a job is follows from what is in it (`jobs::workOf`): BTs, bosses, the tar and jobs at night belong to The Drowned, matches with sides, chases, hostile races and raids to the MULEs, everything else to Bridges. A job for one side is that side's work.
- `world/jobs.cpp`: the side is part of what the server keeps for the porter level (`Career`), with what was done for each side and the ids of the jobs somebody finished (2,000 at most). It is counted from finished runs, matches and events, as the level is, and only from when somebody was on that side.
- **Land** (`common/lands.h`, pure): 18 places of the game that take deliveries, with where they are; a spot belongs to the nearest within 1,600 m, on the same map. The server goes through the last seven days each time it is asked for the list, so nothing is stored, and a job that is taken away takes its points with it. A job without a known map (`start.region` 0) counts for no land. The answer has `lands` under `week`.
- **Closed jobs** are told by the list (`locked`), and a run begun alone is refused. A run of a convoy is not: whoever may play it takes the others along. For those it is closed to it counts when somebody it is open to finishes it in the same convoy (`Run::closed`).
- A job document has `faction` and `after` ([jobs.md](jobs.md)); the calls are in [server-api.md](../server-api.md).
