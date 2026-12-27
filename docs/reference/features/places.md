# Homes and other places that stay

What you build in the Strandbox can stay in a server's world for good: everybody sees it, also while you are away, and nobody has to play a job for it. For players, hosts and contributors. Status: Experimental.

## For players

1. Fly where you want to live and build in the **Strandbox**: buildings, scenery, lamps, signs, portals, and people with something to say.
2. Open **Save and share** and take **Let it stay here**.

That is your home. It is in the game of everybody within 900 m of it. **F11**, **Homes**, lists every place of the server: the hub first, then your own, then the nearest. **Enter** takes you there, **Go back** under **Right now** returns you.

- **Change it:** **Del** (**X** on a controller) on its card, then **Change it**. It opens in the Strandbox; **Put your home back** shows everybody the new one.
- **Build it with your crew:** **Del** on its card, **My crew may build on it**. Everyone in your [crew](crews.md) can change it then, where it stands. The card says who did so last, and **As I left it** brings back what you had. Only you take it down. **Only I change it** ends it, and so does leaving the crew.
- **Take it down:** the same way. The draft on your PC is kept if you saved it.
- **Hide it:** a home you do not want to see is hidden in your game only, the same way.

## Portals

A portal (shelf **Forces**) stays in a place as well.

- **Two of them** lead to each other: from the gate up to your roof, say. On foot, in the air or at the wheel, as in a job.
- **One alone** leads out of a home to the hub, and out of the hub to somebody's home. Which one changes every ten minutes and is written over it; whoever goes in together comes out together. **F11**, **Go back** under **Right now**, returns you.

While you play a job, the portals of the places near you are gone. A place that stands on the ground of your job is gone altogether, for you, from the moment you have the job until it is put away.

## A hub

A server has one hub, the place where its people meet. **F11** offers the way there under **Right now** and lists it first under **Homes**.

If the server is yours, or you host the group, **Save and share** has one more card: **Make it the hub**. A hub may be larger than a home, 200 m to each side. **Begin with**, **A place to meet**, is one to start from. What makes a hub useful also works in a home and in a job:

- **People who show the way.** Give somebody something to say and choose **Opens the list**: once they were heard out, the list of what there is to play opens on that page. If they ask something, the first answer opens it.
- **Boards with the news.** On a sign, `[next event]`, `[porters of the week]` and `[players here]` are replaced by what is true right now, in the language of whoever reads it. The same words also work in what somebody says: "What comes next, you ask? [next event]."

Some things only work in a job and stay out of a home: enemies, things to pick up, vehicles, areas, and scenery that moves. People may walk about their place, or on a route within it. The Strandbox says how many were left out. Everything has to stand within 60 m of the start; 300 things and 12 people fit.

## For hosts

The rule [`homes`](../../hosting/server-rules.md) says how many places each player may have: 1 by default, up to 20, `0` for none. As the owner you may take any of them down with the call [`place-remove`](../server-api.md#places).
Between the grounds of two places 20 m stay free, so nobody builds into somebody else's home. The server keeps 2000 places at most.

## How it works

- **A place** (`mod/places.h`) is a job document of which only what stands by itself is left (`places::of`). The server and the game read it with the same code, so what one takes the other shows.
- **The server** (`world/places.h`) keeps them in the world file and tells the list with a number that goes up with every change; a game that has the newest number gets a short answer. [Server API](../server-api.md#places).
- **The game** (`mod/mod_runtime_homes.cpp`) asks for the list every 20 s, fetches those within 900 m and drops them beyond 1100 m, the nearest 12 at most. They stand beside whatever job is played (one that stands within 8 m of something of the job makes way: `places::inTheWay`), made by the same code as the pieces of a job,
  so none of it gets into a save.
- **People** in a place can be talked to at any time. An answer has no consequence but the list (`talk.opens`, `mod/personkinds.h`).
- **Portals** in a place are the ones of a job ([party.md](../../design/party.md)). `forceart::placeDoors` lets one that has no other lead on, and `places::beyond` says where to, by the server's clock.
- **Signs with news** (`signkinds::Live`, `Finder::board`) are filled in on each player's screen, a few times a second.
