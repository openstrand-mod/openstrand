# Roadmap

Where OpenStrand is going and what is left before a public release. For players, server hosts and contributors.
What exists today is in [STATUS.md](../STATUS.md); terms are in [GLOSSARY.md](GLOSSARY.md). Items marked
**(owner)** need a decision or an action from the project's owner.

- [Direction](#direction)
- [Closed alpha](#closed-alpha)
- [Jobs and Strandbox](#jobs-and-strandbox)
- [The OpenStrand link](#the-openstrand-link)
- [Before a public release](#before-a-public-release)
- [Later](#later)
- [Not developed further](#not-developed-further)

## Direction

Set on 2026-11-16, extended on 2026-11-23:

- **Your own save, your own story.** Each player plays their own game and completes their own orders. Story and order
  progress are not shared. In a boss fight one game owns the fight and the others join it as visitors.
- **An OpenStrand server run by the players.** It replaces the publisher's online service for the people connected
  to it and shares everything the game's Social Strand System shares (structures, signs, lost cargo, likes, roads),
  all of it rather than a selection.
- **Co-op when you meet.** When players are near each other they see each other and interact, for many players at
  once.
- **The OpenStrand link.** Servers can be linked: structures travel between them with filters for each direction,
  and players of linked servers see each other.
- **Jobs.** The story and the side orders taken apart into pieces that can be started at will, and new pieces made by
  players in Strandbox, played as a convoy or as a race.

## Closed alpha

Done:

- **(owner)** Rent the test server and deploy `coop-world` with `deploy/vps`. First run 2026-11-18: two PCs on one
  home network joined over the internet and met through the relay (24 ms round trip); F2 marks reached the
  server's log.
- **(owner)** Publish `v0.1.0-alpha.1` as a GitHub pre-release (2026-11-18).
- Other players' gear and carried cargo in group play; no Odradek arm left floating near a hidden player. Both ship
  in the next release.

Open:

- Players joining from other homes, behind ordinary routers.
- A real game crash caught by the crash recorder and read with `tools/diag_report.py`.
- Setup on a PC that downloaded it from GitHub: SmartScreen's wording, the firewall option's administrator prompt.
- `tools/diag_report.py --align` with marks from more than two logs.
- Live checks of the group-play features that are In development ([STATUS.md](../STATUS.md)).

## Jobs and Strandbox

A **job** is one piece of play that anyone can start at will: a delivery along a line, a boss to beat, a place to
hold. **Story jobs** are pieces of the game itself (the twelve Boss Battle replays first, then standard orders, then
story missions). **Community jobs** are made by players in **Strandbox**, the in-game job editor, tested with a
**dry run**, and published to the server's **job board**. A job is played alone, as a **convoy** (players completing
it together) or as a **race** (against each other, timed and checked by the server). Route challenges become jobs
with one stage; existing `DSR1-` strings keep working.

- **Phase 1, Experimental (live 2026-11-23).** The job format and the mod's job runner; the server's job store,
  referee and boards; Strandbox pages in the debug menu's panel; convoy and race runs; messages, markers, rain, camp
  alarms and MULE moves as actions; a Boss Battle replay as a temporary boss arena. In development: the [launcher Jobs tab](players/jobs.md#launcher-jobs-tab). Not done: jobs over an OpenStrand link.
- **Phase 2: open-world traps.** Catcher boss traps (octopus, quad) and MULE traps in the open world are built and
  were verified live on 2026-11-23 ([debug-menu.md](reference/debug-menu.md#open-world-spawners)). Planned: catcher
  traps far from a BT area in the runner (`catcherfar`, verified as a lab command), BT traps, Higgs and Cliff. In
  development: whale and titan traps through the arena load ([jobs.md](reference/features/jobs.md#titan-and-whale-traps)); more restrictions, the job's own cargo handed in at a terminal,
  and a web editor on the dashboard's map. Built, not yet verified in the game: story jobs from the built-in catalogue
  (six Boss Battle replays, standard orders the save has available) and the job board page in the game. Planned:
  story missions, premium orders, races and drills as story jobs.
- **Phase 3: hostile mode** (PvP), opt-in per job, per server and per player. Built (in development): hostile races
  with places and a shove that costs the shoved porter stamina, nothing else
  ([jobs.md](reference/features/jobs.md#hostile-mode)). Planned: taking cargo another runner dropped, blocking the
  line with structures, ambushes, the game's own tackle as the shove. No blood or cargo damage between players until a
  fair way to apply a hit is researched.

Decided (2026-11-23):

- Jobs are shared as a file (`<name>.dsjob.json`) and as a paste string (`DSJ1-...`).
- Strandbox may publish from the game with an opt-in, write-only job token; drafts are also saved locally.
- Actions are limited by server preset; actions that write the player's save are off everywhere.
- Boss traps use open-world spawning. The Boss Battle replay trip is only a fallback, off by default.
- Public race boards rank only runs the relay has verified; friends servers show every run.
- Convoy finishers share the board place and likes.

The full design document is added to this repository with phase 1.

## The OpenStrand link

Built: export and import between servers with filters by kind, builder, area and age, and players of linked servers
shown to each other with their home server's name (Experimental, [STATUS.md](../STATUS.md#hosting-and-administration)).
World events across a link (MULEs and camps, gazers, rain, boss replays and life, structure levels, orders taken
together) are built and tested without a game (In development).

Planned:

- Official servers in three regions (Asia-Pacific, Americas, Europe), linked so structures travel worldwide while
  real-time presence stays regional.
- Several servers per region when one fills (a relay takes up to 1024 players): the directory sends new players to
  the least full one; linked presence between a region's servers.

## Before a public release

Security and safety:

- **Encryption.** HTTP to the OpenStrand server and the UDP relay are plain: a sign-in ticket, session or relay token
  seen on the path can be reused within its lifetime. Planned: TLS for HTTP (a certificate per server, or a TLS
  front) and an encrypted relay keyed from the player's signed session.
- Friends servers without player keys hand the game's Steam ids to other players through `lookup`. Either answer
  without `boundAccount`, if the game accepts it, or require player keys on every public server.
- Rate limits per player key (today per address), and a cap on new accounts per address and day.
- Moderation: a nickname filter, a report button in the launcher and the game, bans shared across the project's
  servers, an owner's view of reports.
- Hosting that withstands attacks on a public UDP port; server addresses served by the directory, not printed on a
  website.
- **(owner)** A privacy policy (server logs keep addresses for 14 days; Australian privacy law, and the GDPR once
  players come from the EU) and a way to have data removed.
- Code signing for Setup and the binaries (`tools/release.sh` has `SIGN_CMD`; a certificate is needed).
- **(owner)** Consider how the game's publisher may view a public service: free, no game files or assets, never on
  the publisher's servers.

Service:

- A server directory: a static site and a small API. Servers register with heartbeats signed by their owner key; the
  directory checks that a listed server answers; region, rules preset, version, players.
- A "Public servers" list in the launcher, with its own ping to each server.
- Automatic updates: the launcher checks the release page.
- Router port mapping (UPnP, NAT-PMP) for players who host; Steam friends discovery.
- Controller navigation in the launcher; Steam Deck.
- Chain-loading another mod's `avrt.dll` instead of refusing to install beside it.
- The new names in the programs: `openstrand-server` for `coop-world`, and the installer and launcher names.

## Later

- Native custom orders: an order that appears at a terminal with its cargo and is handed in at another (needs
  research: creating order cargo, the order's state, the terminal's list).
- Collections without a server, and collections of cargo and equipment loadouts.
- Route challenge results from a game in test mode are marked and kept apart on boards.
- Received structures that respect the player's own structures (today the game's spacing check is skipped for them).

## Not developed further

- The two-player link and its story, order and reward sharing stay as opt-in settings.
- Developers who test the player build on the same PC as the lab copies must remove it before lab deploys.
