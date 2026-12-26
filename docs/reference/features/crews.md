# Crews

Status: Experimental

A crew is a group of players that stays together on a server: a name, a mark before each of their names, and what one does counts for all. It is there again tomorrow, unlike a group that you play with for an evening.

## For players

**F11**, **Crews**.

| You want to | How |
|---|---|
| Begin one | **Begin a crew**, type its name, **Enter**. With a controller, take one of the names beside it |
| Join one | Its card, **Join**. Where one has to ask, whoever leads it answers when they are here |
| Ask somebody along | **Who is here**, their card, **Del** (X on a controller), **Ask them into your crew**. Everybody in a crew can do that |
| Answer | The card of whoever asks is under **Right now** and under **Crews**: **Enter** says yes, **Del** no |
| Build a home together | Whoever has the [home](places.md): **Homes**, its card, **Del**, **My crew may build on it** |
| Go to somebody of your crew | Their card under **Crews** |
| Leave it | Your crew's card, **Del**, **Leave this crew** |

- **The mark** is made from the name: *Ghost Riders* is GR, *Wolves* is WLV. It stands before the name of everyone in the crew, for all to see. No two crews of a server have the same name or the same mark.
- **Points.** What each of you does since they joined counts for the crew, from Monday to Sunday: a job done is 10 points, a match won 15, a best run that beats somebody 25, a [world event](world-events.md) seen through 40. The cards of the crews are in that order.
- **Who leads it** decides whether anybody may join or has to ask first, answers those who ask, and can send somebody away. When they leave, whoever has been in the crew longest leads it. When the last one leaves, the crew is gone.
- You can be in one crew at a time, and for any [side](factions.md): a crew has none.
- A name that does not belong here: the crew's card, **Del**, **Report its name**.

## For whoever builds

On a [sign](../../design/signs.md), `[the crews]` shows the first three of the week. A person can open the page of the crews for whoever listens to them (**Opens the list**, [people](../../design/people.md)); the ready-made [hub](places.md#a-hub) has one who does.

## For hosts

Crews are there with the rule `open_play`; nothing has to be set up. How many belong to one has no limit. As the owner of the server you can take a crew away (`job-crew` with `away`, [server-api.md](../server-api.md)).

## How it works

- `world/crews.h` (pure) has the crews and who may do what; `world/jobs.cpp` has the call `job-crew`, tells them in the list of the jobs and keeps them in the world file.
- The points come from the same count as the [porters of the week](../server-api.md#job-call-fields) and are worked out each time; a crew stores none. Only what somebody did after they joined counts.
- In the game, `mod/finder.cpp` has the cards and `mod/mod_runtime_events.cpp` the mark on the name tags. The names and texts of the answers are the server's; the game says them in the player's language.
