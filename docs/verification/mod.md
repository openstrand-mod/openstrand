# Verification: the mod's features

Dated evidence and former status notes for the mod's feature documents, moved from `mod/README.md` on 2026-11-23 when
that file was split into [docs/reference/features/](../reference/features/),
[docs/reference/configuration.md](../reference/configuration.md),
[docs/contributing/testing.md](../contributing/testing.md) and
[docs/contributing/architecture.md](../contributing/architecture.md). For contributors and for anyone who wants to
check a status claim; [STATUS.md](../../STATUS.md) has the current status of each feature and
[VERIFICATION.md](../VERIFICATION.md) the main log. The text is unchanged except that internal run labels were removed
and paths are given from the repository root.

- [Architecture](#architecture)
- [Configuration](#configuration)
- [Presence](#presence)
- [Two-player link](#two-player-link)
- [Test mode](#test-mode)
- [The F1 page](#the-f1-page)
- [The server page](#the-server-page)
- [Text chat](#text-chat)
- [Map markers shared](#map-markers-shared)
- [A world that is the server's](#a-world-that-is-the-servers)
- [What others build, at once](#what-others-build-at-once)
- [Signs at once](#signs-at-once)
- [Zipline networks across players](#zipline-networks-across-players)
- [Cargo in group play](#cargo-in-group-play)
- [Handing cargo over](#handing-cargo-over)
- [Lost cargo through the server](#lost-cargo-through-the-server)
- [Vehicles in group play](#vehicles-in-group-play)
- [The world's enemies in group play](#the-worlds-enemies-in-group-play)
- [Story bosses together](#story-bosses-together)
- [Materials, repairs and wear](#materials-repairs-and-wear)
- [Orders taken together](#orders-taken-together)
- [Strand notices](#strand-notices)
- [Pings and likes in group play](#pings-and-likes-in-group-play)
- [Gestures](#gestures)
- [Signals of the players near](#signals-of-the-players-near)
- [Helping a downed or caught player](#helping-a-downed-or-caught-player)
- [Deliveries made together](#deliveries-made-together)
- [The player list](#the-player-list)
- [Carrying another player](#carrying-another-player)
- [Other players](#other-players)
- [Fights with visitors](#fights-with-visitors)
- [Strand server client](#strand-server-client)
- [Route challenges](#route-challenges)
- [Go to another player](#go-to-another-player)
- [Watching another player](#watching-another-player)
- [Jobs and Strandbox](#jobs-and-strandbox)

## Architecture

Document: [../contributing/architecture.md](../contributing/architecture.md).

### The mod library (`mod.dll`)

Section: [The mod library (`mod.dll`)](../contributing/architecture.md#the-mod-library-moddll).

**Status in the former heading:** The former opening heading called it the "Design A in-process skeleton (private, game-free milestone)".

## Configuration

Document: [../reference/configuration.md](../reference/configuration.md).

### A group config

Section: [A group config](../reference/configuration.md#a-group-config).

**Status in the former heading:** Built 2026-11-16, not run live (as the former heading said).

## Presence

Document: [../reference/features/presence.md](../reference/features/presence.md).

### Read-only live discovery

Section: [Read-only live discovery](../reference/features/presence.md#read-only-live-discovery).

**Status in the former heading:** Runtime still unproven (as the former heading said).

### Game-thread dispatch and the one-shot actor probe

Section: [Game-thread dispatch and the one-shot actor probe](../reference/features/presence.md#game-thread-dispatch-and-the-one-shot-actor-probe).

**Status in the former heading:** Experimental (as the former heading said).

## Two-player link

The two-player link was retired on 2026-12-07; these records are kept as history. Its design document was removed with it
(see [CHANGELOG.md](../../CHANGELOG.md)).

### Session progress and join-at-host

Removed in 0.3.5 ([retired keys](../reference/configuration.md#retired-keys)). The record below is historical.

**Status in the former heading:** Experimental (as the former heading said).

### Shared time, rain and environment

`share_environment` was retired with the link; the record is historical.

**Status in the former heading:** Rain verified live 2026-11-09.

### Delivery rewards and connection levels

Removed in 0.3.5 ([retired keys](../reference/configuration.md#retired-keys)). The record below is historical.

Run live: the read, the add routine alone, and two copies (one facility's point added in one game reached the other,
which added the shortfall with its own routine; both read the same total, nothing bounced). Adding points up to a
facility's cap left its level at 2: static reading (`game_offsets.md`, "Why points at the cap left the level at 2")
shows the add routine does recompute the level, but never above the facility's level cap, a fact the story
changes; the mod reads the right field and has nothing else to call. Both were then seen live: that facility's
level cap reads 2, and a facility below its cap (level 3, cap 5) went to level 4 with one point added and to level 5
at its points cap, in the add call itself, without a fault. A real delivery between two copies ran on 2026-11-16
(step 4 below): an order handed in in parts by both players at the Engineer's left that facility at 793 points in
both games (the game that had paid less added 86), and nothing bounced. Each game paid its own porter for the order:
183 likes to the one who handed in three cases, 97 to the one who handed in one.

### MULEs in the same place

Removed in 0.3.5 ([retired keys](../reference/configuration.md#retired-keys)). The record below is historical.

Run live, two copies about 60 m from a camp: the guest's game moved its MULEs to the host's places (20 moves in 40 s);
one MULE stayed within 0.3 to 3.7 m of the host's. Seen and not solved: the guest's own MULE walks off again after
each move (its game gives it another goal), so a MULE that the two games send different ways is put back about every
2 s, which shows as a jump of 4 to 5 m. Position alone is not enough for those; their goal has to follow too. Outside
the range the two worlds differ freely (the same patrol group was 100 to 296 m apart).
What gives a MULE its goal, and the ways to make it follow the host's, are read from the code in `game_offsets.md`
("What gives a MULE its goal"): the best supported is the game's own forced destination for a walk in progress. None
is implemented; that section has the live checks that come first.

### Story within a session

`story_resync`, `story_key` and `share_story_orders` were removed in 0.3.5 ([retired keys](../reference/configuration.md#retired-keys)); the record below is historical.

Run live: `story_resync` in key mode between two copies (the guest's key, the host's checkpoint written, fetched,
put in place, loaded in 2 s, the guest standing where the host saved, the two seeing each other again), and steps 1
to 5 of the checklist below on one copy. Not run live: `auto` mode, `share_story_orders`, and a resync across an
episode change.

## Test mode

Document: [../reference/features/test-mode.md](../reference/features/test-mode.md).

**Status in the former heading:** Built 2026-11-18, live once the same day.

Live (2026-11-18, one real game, Episode 1 save, `"test_mode":{}`): U dropped six crates beside the porter, read back from
the game's cargo records: Chiral Crystals (32), Metals (1000), Ceramics (800), Chemicals (600), Special Alloys (1200),
Resins (800) (the hashes in `mod/testmode.cpp`, taken from the game's item list).

Live (2026-11-19, one real game): **the gauges of v0.1.0-alpha.1 did nothing.** That build wrote the status block at
player + 0x2b0, which only holds copies the game rewrites every frame (a value written there was gone within a second, the
real one unchanged); its "read full during a sprint" was a porter who had not tired. The mod now writes the real values
and each was checked: with its switch on, a value lowered from outside is back at its maximum within a second, and a
5.5 s sprint leaves stamina at 1000 of 1000; with its switch off (F3) a lowered value stays down.

### Live checklist

Section: [Live checklist](../reference/features/test-mode.md#live-checklist).

**Status in the former heading:** Live checklist for an operator; as of the move, nothing of it had run.

## The F1 page

Document: [../reference/features/help-page.md](../reference/features/help-page.md).

**Status in the former heading:** Live 2026-11-19.

## The server page

Document: [../reference/features/server-page.md](../reference/features/server-page.md).

**Status in the former heading:** Live 2026-11-19.

## Text chat

Document: [../reference/features/chat.md](../reference/features/chat.md).

### Quick chat in group play

Section: [Quick chat in group play](../reference/features/chat.md#quick-chat-in-group-play).

**Status in the former heading:** Built 2026-11-21, not run in a game.

## Map markers shared

Document: [../reference/features/map-markers.md](../reference/features/map-markers.md).

**Status in the former heading:** Built 2026-11-20, not run in a game.

## A world that is the server's

Document: [../reference/features/server-world.md](../reference/features/server-world.md).

Live once (2026-11-19, two games on one server under public rules, Episode 3 save): the save's 76 structures stayed Inactive
and the game's 144 places stood; the server's bridge and rain shelter stood in both games; a save asked in each game left
exactly those two out (`SERVERWORLD save: left out 2`), and the visitor's game opened later with the server out of reach held
neither; a generator built there was saved with this server's id and stood once at the next load. What another player builds
reaches a game only when it loads that area, and only for the kinds the game asks for there ([Which
objects a game is handed](../hosting/server-rules.md#which-objects-a-game-receives)): a generator never does.

## What others build, at once

Document: [../reference/features/live-build.md](../reference/features/live-build.md).

**Status in the former heading:** Live once, 2026-11-19.

### Builder names and likes on received structures

Section: [Builder names and likes on received structures](../reference/features/live-build.md#builder-names-and-likes-on-received-structures).

**Status in the former heading:** Built 2026-11-21, not run in a game.

## Signs at once

Document: [../reference/features/signs.md](../reference/features/signs.md).

**Status in the former heading:** Built 2026-11-20, not run in a game.

## Zipline networks across players

Document: [../reference/features/ziplines.md](../reference/features/ziplines.md).

**Status in the former heading:** Built 2026-11-20, not run in a game.

## Cargo in group play

Document: [../reference/features/group-cargo.md](../reference/features/group-cargo.md).

**Status in the former heading:** Live once, 2026-11-20.

## Handing cargo over

Document: [../reference/features/cargo-handover.md](../reference/features/cargo-handover.md).

### Loading cargo onto another player's vehicle

Section: [Loading cargo onto another player's vehicle](../reference/features/cargo-handover.md#loading-cargo-onto-another-players-vehicle).

**Status in the former heading:** Built 2026-11-21, not run in a game.

### Handing cargo over in group play

Section: [Handing cargo over in group play](../reference/features/cargo-handover.md#handing-cargo-over-in-group-play).

**Status in the former heading:** Built 2026-11-20, not run in a game.

## Lost cargo through the server

Document: [../reference/features/lost-cargo.md](../reference/features/lost-cargo.md).

**Status in the former heading:** Not run in a game, except the seeded smoke `lostcargo`: a seeded lost mission reached the other game, was delivered there, and its owner got one notice. The game's own sending of its porter's lost cargo is not seen yet; a carried case freed in a voidout is lost cargo in the ledger (built, tested without a game; smoke `voidoutcargo` not run yet).

## Vehicles in group play

Document: [../reference/features/vehicles.md](../reference/features/vehicles.md).

### Vehicles left for the others

Section: [Vehicles left for the others](../reference/features/vehicles.md#vehicles-left-for-the-others).

**Status in the former heading:** Built without a game, 2026-11-20.

## The world's enemies in group play

Document: [../reference/features/enemies.md](../reference/features/enemies.md).

### MULEs in the same place in group play

Section: [MULEs in the same place in group play](../reference/features/enemies.md#mules-in-the-same-place-in-group-play).
Retired after v0.3.7 (superseded by `group_enemy_authority`); the record below is historical.

**Status in the former heading:** Built 2026-11-21, run live 2026-11-22.

Live 2026-11-22, two copies 8 m apart about 60 m from the camp at 1437,216 (the smoke's paired reads, eight rounds):
the same MULEs in both games, one holder per group the whole run, the forced destinations taken (6 refusals in 40 s);
the two followed MULEs 0.6 to 14 m apart, median about 5 m, before the edge and snap changes above. With them (a second
run): paired reads median 4.65 m, max 10.75 m; the follower's own error median 3.3 to 5.5 m; 6 teleports and 29
refusals as not walking; one copy given a new destination at every STEER hardly moved for 12 s. Then aiming ahead,
running and the out-of-view teleport above (not run live yet).

## Story bosses together

Document: [../reference/features/story-bosses.md](../reference/features/story-bosses.md).
Latest live evidence: [co-op Boss Battle replay regression](../VERIFICATION.md#story-bosses-in-group-play).

**Status in the former heading:** Built without a game, 2026-11-21.

### Boss Battle replays as story bosses

Section: [Boss Battle replays as story bosses](../reference/features/story-bosses.md#boss-battle-replays-as-story-bosses).

**Status in the former heading:** Built without a game, 2026-11-22.

### Boss Battle replays together

Section: [Boss Battle replays together](../reference/features/story-bosses.md#boss-battle-replays-together).

**Status in the former heading:** Built without a game, 2026-11-20.

## Materials, repairs and wear

Document: [../reference/features/structure-upkeep.md](../reference/features/structure-upkeep.md).

### Materials and repairs on shared structures

Section: [Materials and repairs on shared structures](../reference/features/structure-upkeep.md#materials-and-repairs-on-shared-structures).

**Status in the former heading:** Built without a game, 2026-11-20.

### Timefall wear kept in step

Section: [Timefall wear kept in step](../reference/features/structure-upkeep.md#timefall-wear-kept-in-step).

**Status in the former heading:** Built without a game, 2026-11-21.

## Orders taken together

Document: [../reference/features/group-orders.md](../reference/features/group-orders.md).

### Orders taken together in group play

**Status in the former heading:** Not run in a game.

## Strand notices

Document: [../reference/features/strand-notices.md](../reference/features/strand-notices.md).

**Status in the former heading:** Live once, 2026-11-17.

## Pings and likes in group play

Document: [../reference/features/pings.md](../reference/features/pings.md).

**Status in the former heading:** Built 2026-11-20, not run in a game.

## Gestures

Document: [../reference/features/gestures.md](../reference/features/gestures.md).

**Status in the former heading:** Built 2026-11-20, not run in a game.

## Signals of the players near

Document: [../reference/features/signals.md](../reference/features/signals.md).

### Signals of the players near in group play

**Status in the former heading:** Built 2026-11-20, not run in a game.

## Helping a downed or caught player

Document: [../reference/features/rescue.md](../reference/features/rescue.md).

### Blood for a downed or caught player

Section: [Blood for a downed or caught player](../reference/features/rescue.md#blood-for-a-downed-or-caught-player).

**Status in the former heading:** Built 2026-11-20, not run in a game.

### Helping a caught player struggle free

Section: [Helping a caught player struggle free](../reference/features/rescue.md#helping-a-caught-player-struggle-free).

**Status in the former heading:** Not run live.

## Deliveries made together

Document: [../reference/features/deliveries-together.md](../reference/features/deliveries-together.md).

### Deliveries made together in group play

**Status in the former heading:** Built 2026-11-21, not run in a game.

## The player list

Document: [../reference/features/roster.md](../reference/features/roster.md).

### The player list in group play

**Status in the former heading:** Built 2026-11-21, not run in a game.

## Carrying another player

Document: [../reference/features/carrying-players.md](../reference/features/carrying-players.md).

### Carrying another player in group play

**Status in the former heading:** Built 2026-11-21, not run in a game.

## Other players

Document: [../reference/features/others.md](../reference/features/others.md).

**Status in the former heading:** First live run 2026-11-16.

### The broadcast mode

Section: [The broadcast mode](../reference/features/others.md#the-broadcast-mode).

**Status in the former heading:** Live once, 2026-11-16.

**Live** (2026-11-16/17): two real games and 12 stand-ins replaying a recorded walk, all near each other, each game
showing the other 13 with names (the group regression in broadcast mode), and two real games on two linked
servers ("Presence across linked servers" in [server-api.md](../reference/server-api.md)). The launcher's group configs use it since
2026-11-17. Gear and cases ran live in broadcast mode on 2026-11-18 (two real games, each showing the other's). Not
yet looked at live: the poses of players beyond the server's full distance (one update in 200 ms by default: with loss the pose stops for a moment; the client measures
that interval and waits for it: `adaptDelay` in `core/broadcast_client.cpp`).

### Bodies far away

Section: [Bodies far away](../reference/features/others.md#bodies-far-away).

**Status in the former heading:** Built 2026-11-20, not run in a game.

### Other players' gear and carried cases

Section: [Other players' gear and carried cases](../reference/features/others.md#other-players-gear-and-carried-cases).

**Live with two real games; what a longer run must still check.** Each game has shown the other player's gear and
cases (2026-11-16 in the since removed pairs mode, 2026-11-18 in broadcast mode), but never for several real players at once. A run with
more real players must look at:

## Fights with visitors

Document: [../reference/features/fights.md](../reference/features/fights.md).
Latest live evidence: [convoy fight visits and their ending](../VERIFICATION.md#fights-with-visitors).

**Status in the former heading:** Live once, 2026-11-17.

### What a live run must check

Section: [What a live run must check](../reference/features/fights.md#what-a-live-run-must-check).

**Status in the former heading:** The former heading marked this list as research for the lead.

## Strand server client

Document: [../reference/features/strand-server-client.md](../reference/features/strand-server-client.md).

### Shared lockers

Section: [Shared lockers](../reference/features/strand-server-client.md#shared-lockers).

**Status in the former heading:** Built 2026-11-20, not run in a game.

### Received structures built

Section: [Received structures built](../reference/features/strand-server-client.md#received-structures-built).

**Status in the former heading:** Live for bridges and rain shelters, 2026-11-17.

**Rain shelters live (2026-11-17).** With the change to the answer's requests that also marks the area check done
("RECEIVED answer requests changed: served structures are made without the range, placement and area checks"), a
served rain shelter at a place on the ground was Activated, its record built (state 2) and still standing about three
minutes later, unloaded at 1.2 km and built again on return, the porter standing 12 m from it; no fault, saves
unchanged. Every shelter served in the earlier runs had been placed about 40 m under the ground (a height taken from
cairns, not from the ground there), and the game's floor check removes such a structure: those runs say nothing about
the area check alone. A real build is uploaded at its real height.

**Live (2026-11-17).** With the scan alone, a served 30 m bridge was found in state 0 on the first scan (0.28 ms) and
built at once. With the change to the answer's requests ("RECEIVED answer requests changed"), a served bridge was
built straight from the answer with no scan write, unloaded at 1.3 km and built again on return. A served rain
shelter was removed in both runs with no record left: the range and placement checks are not what takes received
shelters down. No fault, saves unchanged. Why (static, `game_offsets.md`, "Why received rain shelters are removed"): a
received shelter is told to recheck its floor about a second after it is made (bridges never are), and then meets the
area check the game runs on other players' structures (not inside an unconstructable or a construction-offline area)
and its floor check. The request change now also marks the area check done, as the save's received structures have
it. Not run in a game yet: whether a served shelter now stands.

### Offering your existing strand

Section: [Offering your existing strand](../reference/features/strand-server-client.md#offering-your-existing-strand).

**Status in the former heading:** Live once, 2026-11-17.

**Live (2026-11-17, one real game on the Episode 3 save, signed in to `coop-world` on the same PC, the player's
`offer_old` set to yes).** The mod logged "OFFER 13 own structures to upload, 13 to send again with their ids, 4 left
out", had the game send the 13 with ids of the original service again (ladders, posts, climbing ropes, a charger, in
areas 102 to 205), which the server kept under those ids, and then upload the 13 others (ladders, a climbing rope, two
chargers, a 30 m bridge, a safe house), each record taking the server's id. 26 objects under the player, none refused,
no `deleteObject` from the game, about 3 minutes in all, records far from the porter included; no fault, saves
unchanged. Not seen yet: another player's game receiving them.

## Route challenges

Document: [../reference/features/route-challenges.md](../reference/features/route-challenges.md).

**Status in the former heading:** Built 2026-11-18, not run in a game.

## Go to another player

Document: [../reference/features/travel.md](../reference/features/travel.md).

**Status in the former heading:** Game-free (as the former heading said).

## Watching another player

Document: [../reference/features/spectate.md](../reference/features/spectate.md).

Live 2026-11-22: the stack held only the porter's camera, the first version copied it and the game crashed;
the route now refuses then (`push_refusal` "no plain camera to copy", free fallback). A later probe found no camera
to copy in play: the stack holds only the porter's camera (its third-person component is the DS subclass; both type
records are checked) and the player has no game camera of its own; a third probe: the porter camera's resource carries the DS
third-person component resource and the DS porter parameter block is empty. The watch therefore always refuses in play
and the roster shows the map marker (`game_offsets.md`, "Where this leaves the watch": what is missing). Unknown: whether a plain camera
is ever on the stack in play, that the copied camera is moved by nothing but the mod, and how streaming
and the audio listener follow a camera away from the porter.

## Jobs and Strandbox

Feature references: [Jobs](../reference/features/jobs.md), [Strandbox](../reference/features/strandbox.md).
Live records: [jobs, story jobs, the in-game board and convoy traps](../VERIFICATION.md#jobs),
[hostile actions, job rules and scores](../VERIFICATION.md#hostile-mode),
[Strandbox's editor loop](../VERIFICATION.md#strandbox), and
[far catcher fights](../VERIFICATION.md#open-world-spawners).
