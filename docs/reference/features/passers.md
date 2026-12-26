# People on the way

Status: In development

The roads are not empty on a server. Now and then somebody comes towards you: a porter, somebody of the Bridges crew, a prepper. They walk to and fro on paths that players walked before, greet you, have a word to say and know what goes on.

## For players

- **Walk up to one** and press the key it shows to talk. Ask what is going on, and the list on **F11** opens on **Right now**.
- **Ask whether you can take something along.** They hand you a small crate for somebody who waits 250 to 1,400 metres away: at a home, at the hub, or where another path ends. Bring it, hear them out, and it is a delivery more on your [porter level](porter-level.md). It is a job of your own, so nobody else has to come along, and you can give it up like any other.
- They stand still while you talk, step aside when you come too close, and duck when an enemy is near.
- Everybody near sees the same person at the same place. After a few hours somebody else walks there.
- Nothing you do changes them, and they take nothing from you.

**Where they walk** comes from you. When you go some 140 to 420 metres on foot, your game sends that way to the server: the points of the path and nothing else, not your name and not the time of day. Not sent: what you walk during a job, in a vehicle, on a rope or a ladder, or near an enemy. Where somebody walks already, no second path is added.

**You want neither?** In the launcher, **Group settings**, **People on the way** (`people_on_way`). Turned off you meet nobody on the road, and nothing of where you walk is sent.

## For hosts

The rule [`passers`](../../hosting/server-rules.md) says how many of them walk near each player: 4 unless you change it, 12 at most. `0`: nobody walks, no path is kept, and none is asked for.

The server keeps 3,000 paths at most, the oldest goes first, and a path is replaced by a newer one beside it after two weeks. They are in the world file under `passers`, without a name. A new server has none: they come as people walk.

## How it works

- `mod/passers.h` (pure): `Trodden` takes down where somebody walks and ends a path where he drives, leaps, climbs or stops; `usable` is what the game and the server both ask of a path; `walking` makes of a path and the server's clock the person who is on it (body, name, lines), as things of a job.
- `mod/favours.h` (pure): `choose` picks for whom a parcel is, `parcel` makes an ordinary job of it (a crate everybody begins with, a finish, somebody who waits there). The runtime loads it for the player alone and says `POST /coop/favour` once it is done; the server counts it if the path is one of its own, the place is possible and there was time enough, 20 times a day at most.
- `world/passers.h`: the store, `GET /coop/walks` and `POST /coop/walk-put` ([server-api.md](../server-api.md#people-on-the-way)).
- `mod/mod_runtime_homes.cpp`: asks for the paths near him once a minute, and puts whoever walks there beside what stands in the [homes](places.md) near him. The people themselves are the [people of a job](../../design/people.md).
- **The same place in every game.** `strolls::Way::round` is how long one whole way there and back takes; the server's clock (sent with every answer) within that round is where they are. So people in a home or a hub who walk about or on a route are at the same place for everybody too.
