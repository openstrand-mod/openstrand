# Roadmap

Where OpenStrand is going and what comes next. For players, server hosts and contributors. What exists today is in
[STATUS.md](../STATUS.md); every open piece of work, with what a contributor or tester does next, is in
[TASKS.md](TASKS.md). This file keeps the direction and the decisions, and groups planned features by goal with links
to their rows. Terms are in [GLOSSARY.md](GLOSSARY.md). Items marked **(owner)** need a decision or an action from the
project's owner.

- [Direction](#direction)
- [Where it stands](#where-it-stands)
- [Next](#next)
- [Jobs and Strandbox](#jobs-and-strandbox)
- [The OpenStrand link](#the-openstrand-link)
- [Before a public release](#before-a-public-release)
- [Later](#later)

## Direction

Set on 2026-11-16, extended on 2026-11-23, 2026-11-28 and 2026-12-23. OpenStrand has two parts, and features that serve both
([STATUS.md](../STATUS.md#story-mode) lists them by part):

- **Story mode: playing through the story together.** Two variants, both kept open:
  - **Shared**: one playthrough progressed together on the group's server (Shared story). The two-player link that
    began it was retired on 2026-12-07.
  - **Side by side**: each player plays their own save and story and completes their own orders, with the others on
    an OpenStrand server. In a boss fight one game owns the fight and the others join it as visitors.
- **Post-story mode: a free open world apart from the story.** Jobs: the story and the side orders taken apart into
  pieces that can be started at will (story jobs, such as boss replays), and new pieces made by players in
  Strandbox, played alone, as a convoy, as a race or in hostile mode, with traps and enemies spawned at will.
- **Co-op when you meet, in both parts.** When players are near each other they see each other and interact, for many
  players at once.
- **An OpenStrand server run by the players.** It replaces the publisher's online service for the people connected
  to it and shares everything the game's Social Strand System shares (structures, signs, lost cargo, likes, roads),
  all of it rather than a selection.
- **The normal game too.** Who only wants the comfort switches, or friends beside them, stays on the publisher's online
  service with their own account; nothing is sent to it twice.
- **In every player's language.** The launcher and the mod speak the language of Windows and of the game, names and jobs take any letters,
  and players correct the translations without tools ([translating](contributing/translating.md)).
- **The OpenStrand link.** Servers can be linked: structures travel between them with filters for each direction,
  and players of linked servers see each other.

## Where it stands

As of 2026-12-26, v0.10.0, an alpha:

- **A main server is open to everyone.** **Play online** in the launcher needs no invite. **F11** finds jobs and matches there and asks the others.
- **The story together.** A group plays one story on its own server, from the launcher's **Host a game**. Bosses, cutscenes, orders and cargo are shared. It has been
  played live by test copies up to order 16; the rest of the story is being played through.
- **Strandbox.** Anyone builds jobs from the air with the game's own scenery, enemies, bosses, vehicles, weather and songs, alone or together, and publishes them. In some of them the usual rules of the world do not hold: vehicles fly, players leap a kilometre, swing on strands, step through portals, ride the monsters or are one, and ships sail through the sky. Others tell a story, with people who talk and walk, or are matches with bases, crates and shots, or games of catch.
  The full list of what it should do, item by item, is [strandbox-dream.md](design/strandbox-dream.md).
- **The normal game.** Two ways to stay on the publisher's own online service: with only the comfort switches chosen, and, for testers, in co-op with friends.
- Steam and the Epic Games Store; the Xbox app copy is experimental and has no building from the air.

## Next

In this order, unless testers find something that matters more:

1. **Meeting people on the main server.** [Who is here, and go to them](../STATUS.md#travel); each other's [porter profiles](../STATUS.md#porter-profiles); a game that signs in again is let in.
   In v0.7.0; what is left is to try it with many players at once.
2. **Two friends on the game's own online service.** [Two accounts at once](../STATUS.md#game-service) have to be tried by players with stories of their own.
3. **More than two players in one place, for real.** Up to 100 simulated ones hold; three game copies were the most in a match.
4. **The story to its end**, order by order, with a host and at least one friend.
5. **Strandbox:** an order handed in at a real terminal ([native orders](../STATUS.md#native-orders)), BTs that notice every player as MULEs, Demens, soldiers and bosses do ([gazers](../STATUS.md#group-enemy-authority-gazers)), the world's own enemies kept away from a job that runs, jobs over a link.
6. **The Xbox app copy** level with Steam.

## Jobs and Strandbox

A **job** is one piece of play that anyone can start at will: a delivery along a line, a boss to beat, a place to
hold. **Story jobs** are pieces of the game itself (the twelve Boss Battle replays first, then standard orders, then
story missions). **Community jobs** are made by players in **Strandbox**, the in-game job editor, tested with a
**dry run**, and published to the server's **job board**. A job is played alone, as a **convoy** (players completing
it together) or as a **race** (against each other, timed and checked by the server). Route challenges become jobs
with one stage; existing `DSR1-` strings keep working. **Hostile mode** (PvP) is opt-in per job, per server and per
player; only in a **shoot-out** does a hit cost blood, and cargo is never damaged by players. Design:
[jobs.md](reference/features/jobs.md).

The phases, each feature's state and its next step: [STATUS.md, post-story mode](../STATUS.md#post-story-mode).
Planned: [more story jobs](../STATUS.md#story-jobs-more), [more job rules](../STATUS.md#job-restrictions-more),
[cargo handed in at a terminal](../STATUS.md#job-cargo), [jobs over an OpenStrand link](../STATUS.md#jobs-link),
[native custom orders](../STATUS.md#native-orders), [a web editor](../STATUS.md#job-web-editor), hostile
[contact](../STATUS.md#hostile-contact), [ambushes](../STATUS.md#hostile-ambushes) and
[hits](../STATUS.md#hostile-hits).

Decided (2026-11-23):

- Jobs are shared as a file (`<name>.dsjob.json`) and as a paste string (`DSJ1-...`).
- Strandbox may publish from the game with an opt-in, write-only job token; drafts are also saved locally.
- Actions are limited by server preset; actions that write the player's save are off everywhere.
- Boss traps use open-world spawning. The Boss Battle replay trip is only a fallback, off by default.
- Public race boards rank only runs the relay has verified; friends servers show every run.
- Convoy finishers share the board place and likes.

## The OpenStrand link

Built: export and import between servers with filters, players of linked servers shown to each other, world events
across a link ([STATUS.md](../STATUS.md#foundation-link)), and [several servers per
region](../STATUS.md#region-scaling) (placement through the directory, presence links; in development). Planned:
[official servers in three regions](../STATUS.md#official-servers).

## Before a public release

Security and safety: [encryption](../STATUS.md#encryption), [no Steam ids through
`lookup`](../STATUS.md#lookup-steam-ids), [rate limits](../STATUS.md#rate-limits),
[moderation](../STATUS.md#moderation), [hosting that withstands attacks](../STATUS.md#attack-resistant-hosting),
[code signing](../STATUS.md#code-signing). Service: [a server directory](../STATUS.md#server-directory),
[a Public servers list](../STATUS.md#public-servers-list), [automatic updates](../STATUS.md#auto-updates),
[router port mapping](../STATUS.md#port-mapping), [controller navigation](../STATUS.md#launcher-controller),
[chain-loading another mod's `avrt.dll`](../STATUS.md#avrt-chain-load).

Not features:

- **(owner)** A privacy policy (server logs keep addresses for 14 days; Australian privacy law, and the GDPR once
  players come from the EU) and a way to have data removed.
- **(owner)** Consider how the game's publisher may view a public service: free, no game files or assets, never on
  the publisher's servers.
- Developers who test the player build on the same PC as the lab copies must remove it before lab deploys.

## Later

[Collections without a server](../STATUS.md#collections-without-server),
[collections of cargo and loadouts](../STATUS.md#collections-loadouts), [route results from test mode kept
apart](../STATUS.md#route-test-mode-marks), [received structures that respect the player's
own](../STATUS.md#received-respect-own), [cutscenes together](../STATUS.md#cutscenes-together).
