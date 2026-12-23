# Co-op with the game's own online service

Status: in the downloads since v0.6.1 as something to try; what was tried is in [the record](../VERIFICATION.md#game-service). The owner's decision, 2026-12-23: friends can play the ordinary game together, each signed in to the game's own online service with their own
account, with the group's server beside it. Nothing goes out twice, and things in the game may be copied between the players of the group.

Ordinary group play stays as it is: there the game is signed in to the group's server and the game's own service is closed ([network_policy.h](../../redirect/network_policy.h)).

## The rules

1. **Each player's game signs in for that player.** The mod neither signs in nor points the game anywhere; the player agrees to that service's terms in the game's own menu.
2. **Each thing goes out once,** from the game of the player who did it. What the group's server brings into another player's game is a copy, and a copy is never uploaded.
3. **The service sees the game's own pace.** Everything of the mod that makes the game's online layer ask more often is off.
4. **What co-op would distort does not go out:** leaderboard entries.
5. **It is a choice of one player for themselves.** Others in the group may play without it.

## What goes out

The proxy reads every request the game makes to its service before the request exists (`redirect/game_service.h`), by the name of the call. It has to be HTTPS and a host under
`wws-gs2.com`; an answer that points to another host is not followed. A call that is not in this table is refused, so one of a later game version is never let through unread.

| Calls | |
|---|---|
| the sign-in, `getVersion`, `find…`, `get…`, `lookup`, `reverseLookup` | pass: they only ask |
| `createObject`, `updateObject`, `deleteObject`, `refreshObject`, `updateObjectsTag`, `setConstructionMaterials`, `setRecycleMaterials` | pass: what this player builds, changes and takes down |
| `sendLike`, `sendHighwayLikes`, `devoteHighwayResources`, `deleteHighwayResources` | pass: this player's likes and materials |
| `addMissions`, `addMissionOrder`, `setMissionProgress`, `deleteMissions`, `putWastedBaggages`, `deleteWastedBaggages` | pass: this player's lost and shared cargo |
| `setStrand`, `setPlayerProfile` | pass: this player's strand contracts and profile |
| `putRankingRecords`, `updateRankingRecords`, `deletePlayerRankingRecords` | **refused:** a delivery made with friends is no fair entry |
| `deleteAll` | **refused:** the game has the name and no use for it was found |
| `createRoad`, `reserveRoadUpload`, `refreshRoad`, `deleteRoads` | **refused:** walked paths are uploaded in two halves, the second to a host that is not known yet; half an upload is worse than none |

The game's telemetry hosts and every other address stay closed, as in every co-op start.

## What is off in the mod

`game_service` in the mod's config switches these off whatever else the config says, and the log names those that were on (`mod/config.cpp` `serviceOnly`):

- **Strandbox, jobs, the job finder, building without the game's rules, hostile mode.** Test tools refuse to start.
- **One cargo for the group** (the case ledger, the world's lost cargo, shared story cases, handing over and loading for others): a case that exists for two players could be lost, found or
  delivered twice.
- **One set of materials and durability** (roads, structures), and craters of other players' voidouts, which take structures down.
- **What changes the online layer's pace or needs the game on the group's server:** likes every three seconds, asking again for paths, offering older structures, notices about them, signs, zipline links, parked
  vehicles, a world that is only the server's.

On as in every group: seeing each other with gear, looks and names, vehicles and riding along, chat, pings and map markers, enemies and bosses together, orders taken together, rescue, the
comfort switches.

## Structures

Normally the game uploads what its player builds to the group's server. Here it uploads to its own service, so the mod tells the group's server (`mod/strandsay.h`, `POST …/coop/built`):

- **Said:** each of this player's own structures that the service has taken, under the id it gave it: kind, place, rotation, a rope's line or a bridge's angle. No materials, no texts, no accounts.
- **Copied:** the other players' games build it as they do in ordinary group play (`mod/livebuild.h`). The copy belongs to another player for the game, and the game uploads only its own player's.
- **Never twice:** the copy has the same id as the original. When the service hands the friend that structure too, the game's own stays and the copy goes.
- **Likes and materials** a friend gives to a copy go to the service once, by that friend's game, for the structure they were given to.
- **Taken down:** said while the builder stands within 120 m and the game shows it missing three looks in a row. The game's table also loses structures in a load.

Structures of strangers that the service handed to one player only are not passed on.

**Mixed groups.** What a friend without the switch builds is uploaded to the group's server and has an id from there. A game on its own service leaves such structures out (`livebuild.h` `onlySaid`): after a load it would ask the
service about ids it has never given. The other way round works: that friend sees what the others say.

## Whose save

A co-op save that was on a group's server holds structures and lost cargo under ids that server gave, and one taken from the host holds what the host built. On the game's own service the game would ask about things that service has
never heard of, or call the host's its own. So this has a save of its own (`launcher/playflow.h` `serviceSave`, `serviceLeave`):

- The first start asks, and makes a playthrough as a copy of the player's ordinary saves, which are only read. It is marked as the service's.
- Every start with the service on plays that one, and the host's save is never taken; the group's stories run side by side. Every group start without it goes back to the story that was played before.
- When a server's rules do not allow it (test mode, no token) the start is refused with a word about why, instead of playing that save without the service (`serviceRefusal`).

## Two halves that have to agree

The start ticket has one more field, `COOP_GAME_SERVICE=1`, and `mod.json` has `game_service`. With the field and without the key the start is refused: that mod would share cargo and run jobs in front of
the service. With the key and without the field the service is closed and the game plays offline. A variable left in the player's environment opens nothing.

## How it is checked

- Game-free: hosts, calls and paths with builds that break them (`redirect`: `portable-test`), the ticket (`launcher-core-test`), what the key switches off (`mod`: `unit`), what is said and how it comes back
  (`strandsay-test`, `world`: `built-test`).
- On Windows without the game: `make -C redirect service-proxy-test`, the real proxy and Windows' own HTTP client against a stand-in on the same PC.
- Two games with the network closed: `dskit smoke gameservice`. A second `openstrand-server` plays the service and logs every call. Passed 2026-12-23: a generator uploaded once, in the friend's game 1.5 s after the
  service had it, nothing uploaded for the copy, taken down in both, no call of a game on the group's server. The first run showed a call made several times a second; the cause was our server's own answer (a season's dates in
  the wrong unit), not the game or the mod, and the test now fails on any call that repeats like that.
- On the real service, with the go of the account's owner: one account, a new story, 2026-12-23. Two accounts at once: not done yet.

## Open

- Which hosts the upload and download of walked paths use.
- What the service answers to a like for a structure it never handed to that player. (`getQpidObjects` asks for a copy only after a load, under the structure's real id, as for any received structure.)
- The Epic Games Store and Xbox app copies.
