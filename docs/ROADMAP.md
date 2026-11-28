# Roadmap

Where OpenStrand is going and what is left before a public release. For players, server hosts and contributors.
What exists today is in [STATUS.md](../STATUS.md); every open piece of work, with what a contributor or tester does
next, is in [TASKS.md](TASKS.md). This file keeps the direction and the decisions, and groups planned features by goal
with links to their rows. Terms are in [GLOSSARY.md](GLOSSARY.md). Items marked **(owner)** need a decision or an
action from the project's owner.

- [Direction](#direction)
- [Closed alpha](#closed-alpha)
- [Jobs and Strandbox](#jobs-and-strandbox)
- [The OpenStrand link](#the-openstrand-link)
- [Before a public release](#before-a-public-release)
- [Later](#later)

## Direction

Set on 2026-11-16, extended on 2026-11-23 and 2026-11-28. OpenStrand has two parts, and features that serve both
([STATUS.md](../STATUS.md#story-mode) lists them by part):

- **Story mode: playing through the story together.** Two variants, both kept open:
  - **Shared**: one playthrough progressed together. The two-player link (the guest starts from the host's save and
    catches up with the host's story; orders, rewards, structures, MULEs and BTs shared over a direct link) is its
    starting point.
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
- **The OpenStrand link.** Servers can be linked: structures travel between them with filters for each direction,
  and players of linked servers see each other.

## Closed alpha

Done:

- **(owner)** Rent the test server and deploy the OpenStrand server with `deploy/vps`. First run 2026-11-18: two PCs
  on one home network joined over the internet and met through the relay (24 ms round trip); F2 marks reached the
  server's log.
- **(owner)** Publish `v0.1.0-alpha.1` as a GitHub pre-release (2026-11-18).
- Other players' gear and carried cargo in group play; no Odradek arm left floating near a hidden player. Both ship
  in the next release.

Open: the live tests in [TASKS.md](TASKS.md), first [players from other homes](../STATUS.md#other-homes), a
[real crash caught by the crash recorder](../STATUS.md#crash-recorder), [Setup downloaded from GitHub](../STATUS.md#setup)
and [diagnostics aligned across more than two logs](../STATUS.md#bug-marks).

## Jobs and Strandbox

A **job** is one piece of play that anyone can start at will: a delivery along a line, a boss to beat, a place to
hold. **Story jobs** are pieces of the game itself (the twelve Boss Battle replays first, then standard orders, then
story missions). **Community jobs** are made by players in **Strandbox**, the in-game job editor, tested with a
**dry run**, and published to the server's **job board**. A job is played alone, as a **convoy** (players completing
it together) or as a **race** (against each other, timed and checked by the server). Route challenges become jobs
with one stage; existing `DSR1-` strings keep working. **Hostile mode** (PvP) is opt-in per job, per server and per
player; no blood or cargo damage between players until a fair way to apply a hit is researched. Design:
[jobs.md](reference/features/jobs.md).

The phases, each feature's state and its next step: [STATUS.md, post-story mode](../STATUS.md#post-story-mode).
Planned: [more story jobs](../STATUS.md#story-jobs-more), [more job rules](../STATUS.md#job-restrictions-more),
[a job's own cargo](../STATUS.md#job-cargo), [jobs over an OpenStrand link](../STATUS.md#jobs-link),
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
across a link ([STATUS.md](../STATUS.md#foundation-link)). Planned: [official servers in three
regions](../STATUS.md#official-servers) and [several servers per region](../STATUS.md#region-scaling).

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
- The new names in the programs: `openstrand-server` for `coop-world`, and the installer and launcher names.
- Developers who test the player build on the same PC as the lab copies must remove it before lab deploys.

## Later

[Collections without a server](../STATUS.md#collections-without-server),
[collections of cargo and loadouts](../STATUS.md#collections-loadouts), [route results from test mode kept
apart](../STATUS.md#route-test-mode-marks), [received structures that respect the player's
own](../STATUS.md#received-respect-own), [cutscenes together](../STATUS.md#cutscenes-together).
