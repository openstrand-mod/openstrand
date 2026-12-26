# The world that is ready

A server where everyone has something to play (rule `open_play`) begins with quest lines, world events and a place to
meet, so nobody comes into an empty world. For server hosts. They are made by OpenStrand and come with the server's own
program.

## What is there

| | What | Where to find it |
|---|---|---|
| Bridges | Three jobs that open one after another: **Medicine**, **The missing porter**, **Hold the shelter** | **F11**, for whoever joined that [side](../reference/features/factions.md) |
| MULEs | **What they won't miss**, **Through their camps**, **This camp is ours** | the same |
| The Drowned | **Stay in the light**, **What they left behind**, **The one from the deep** | the same |
| World events | **MULE storm**, **Night of the whale** and **The titan's guard**, in turns, every 20 minutes (`job_events`) | the first card of **F11**, with **Sign up** |
| A hub | **The meeting place**: people to talk to, boards with the next event and the porters of the week, portals to homes | **F11**, **Homes** |

What your server does not allow is not there: with `job_actions=enemies`, for example, nothing with a boss.

## Turn it on, and off

It is on by default (`ready_world=on`), and shows as soon as there is something to play for everyone:

    policy open_play=on

On a server you host with the launcher there is a switch for it: **Host a game**, **More to play** (since v0.11.0). It
goes with a shared story as well as with each your own. Both rules are also in the owner's rules under **Story**:
**Something to play for everyone** and **The world that is ready**. With `ready_world=off` everything in the table is gone again; what players
made stays.

## Make it yours

- **Take a single job away**: remove it as the owner, like any other. It stays away, also after an update.
- **Change the hub**: as the owner, open its card under **F11**, **Homes**, and change it in the Strandbox. From then on
  it is yours, and an update leaves it alone.
- **Put your own hub**: the one that came with the server makes room for it.
- **Your own events**: every job with [More with more players](../reference/features/world-events.md) joins the row.

A new version of the server may bring better versions of these jobs. They take the place of the old ones; times on the
old ones stay with the old version, as with every job that changes.

What they do and cost is the same as for any published job: see [server rules](server-rules.md).
