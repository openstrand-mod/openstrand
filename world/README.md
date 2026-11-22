# coop-world: the players' own shared-world server

The game's online layer (other players' structures, signs, likes, lost cargo, roads) talks to a server. `coop-world` is
a small server of our own for that layer, so a co-op group shares one world of its own. It never talks to the
publisher's service and holds none of its keys; modded copies stay refused there (network policy `enforce`).

Status (2026-11-11): the game signs in and stays signed in, two copies are two players, and built objects are stored
and handed to the other players of an area. Live: cairns one player built on the server were activated in another
player's game and stayed, and a ladder the game built with its upload flag was uploaded, kept and found by the
other player on the server. Between two copies of the game, a bridge one built stood as a net bridge record in the
other (see "Not done" for what is missing).

## Run

```
coop-world --port 8089 [--bind 127.0.0.1] [--data world.json] [--prefix SECRET] [--log events.log] [--trace calls.log] [--idle-exit SECONDS]
           [--owner KEY] [--name TEXT]
           [--max-connections 32] [--ip-connections 8] [--ip-rate 20] [--ip-burst 200] [--ip-strikes 30] [--ip-block 900]
           [--request-seconds 30] [--limit-loopback | --no-ip-limits]
```

(The relay's options are under "The relay", the ones for other servers under "Linked servers", the limits under
"Limits per address". A server on a rented machine: `../deploy/vps/README.md`.)

- `--bind`: the address to listen on (default loopback). For a partner on another PC, the address he reaches you at.
- `--data`: the world file, written after every change (temporary file, then rename). Without it nothing is kept.
- `--prefix`: a secret first path element. Requests without it get 404 and change nothing. Use one whenever the
  server listens beyond loopback: the Steam ticket is not checked, so the prefix is what makes someone a player.
- `--idle-exit SECONDS`: leave when no game has asked anything for that long (the launcher starts it with six hours).
- `--trace`: every call with its body, for research. Bodies name other accounts (the game looks up the Steam
  friends list); keep the file private. Neither the Steam ticket nor a launcher's sign-in ticket (`/t/`) is written,
  nor the answers that hand out tickets and tokens (`ticket`, `relay-token`, `notice-token`); a notice token travels
  in a header, which is not written.
- `--owner KEY`: the owner's public key (64 hex digits; the host's launcher gives its own). Saved with the world; a
  start with another key replaces it (whoever starts the server with the world file is its owner). The owner's signed
  calls are the owner's actions on the running server ("Identity").
- `--name TEXT`: this world's display name, the home its builders are shown with on linked servers ("Builder names"):
  1 to 12 characters, at most 16 bytes of UTF-8, no control characters, no space at either end. Saved with the world;
  `coop-world policy --data world.json --name TEXT` gives it to a stopped server.
- `--test-fast-timers`: test-only mode for automated smokes; shrinks all server polling hints (`wait_ms`), rate windows,
  cooldowns, relay heartbeats, and link intervals (off by default; refused in `COOP_RELEASE` builds). See
  [docs/FAST-TIMERS.md](../docs/FAST-TIMERS.md).

The launcher does all of this for a session when "Shared world" is on in its Settings (`launcher/README.md`). For a
group of more than two it starts the server with the relay as well ("Group server" in Settings): one port number for
TCP and UDP (49100 + slot), one key for the path and the relay, `--bind 0.0.0.0`; every game then gets `server`,
`relay`, `relay_key`, `player_id` and `online_server` (`mod/README.md`, "Group play"). Not run live. By
hand, each copy of the game gets the address in its `mod.json` (`mod/README.md`, "A private online server"):

```
"online_server": "http://127.0.0.1:8089/SECRET/auth/ds"             one Steam account per player
"online_server": "http://127.0.0.1:8089/SECRET/k/NAME/auth/ds"      the account is NAME (two copies, one Steam account)
"online_server": "http://127.0.0.1:8089/SECRET/t/TICKET/auth/ds"    identity keys: the account of the key the ticket was taken for
```

## What it speaks

The message shapes are the game's own, read from the executable's reflection data (`mod/game_offsets.md`, "Online
protocol"). With `online_server` the mod makes the bodies plain JSON, so nothing is encrypted on the wire: use it on
loopback, a LAN or a VPN.

| Call | Answer |
|---|---|
| `GET …/auth/ds?provider=steam&display_name=&code=TICKET` | the player (stable id per account) and a session: token and gateway address; under identity keys only at `…/t/TICKET/auth/ds` with a launcher's ticket ("Identity") |
| `…/gate/e/getVersion` | major 0, minor 12 (the game refuses anything else) |
| `createObject`, `updateObject`, `deleteObject` | stored; the new id is the type letter and 12 characters (the game reads the kind from that letter), or the id the upload brings ("An object's own id"); only the builder changes or removes an object; an upload the server policy does not let be shared is answered the same way and held for its builder ("Server policy"); over 4000 objects of one player, 403; the account names in an upload's materials are kept for this server's players only ("An object's own id") |
| `findQpidObjects` | the other players' objects in that area that every player is handed ("Server policy"), at most the asked number per type, never the asker's own, chosen as "Which objects a game is handed" says (his strand contracts' first) |
| `setStrand`, `getRelationships` | a player's strand contracts: made and cancelled, kept, read back with the players he met ("Strand contracts") |
| `getQpidObjects`, `reverseLookup` | from the stored objects and players |
| `lookup` | a builder's name: this server's players by name only, a builder from a linked server as "Name · Home" ("Builder names"), a player's collection builder as "Name · collection" ("Collections") |
| `sendLike`, `getLikeHistory` | a like is added to the object and to its builder's history (the last 2000 likes are kept); a player reads only his own history, after the time he names |
| `createRoad`, `getRoadData`, `deleteRoads`, and `ro` in `findQpidObjects` | the paths players walked: stored, and the others' handed, the most walked first ("Footpaths walked together") |
| `devoteHighwayResources`, `getHighwayResources`, `sendHighwayLikes` | what each player put into the game's auto-pavers, added up; each player is answered with what the others put in that the policy shares, and his own ("Roads paved together") |
| `addMissions`, `findMissions`, `setMissionProgress`, `getOrderedMissions`, `getMissionsInProgress`, `deleteMissions` | what players leave in a facility's shared locker, handed to the others there, the first who takes it has it ("Shared lockers"); lost cargo: what a player's game lost, handed to the others' games to deliver, one porter at a time, its owner told and liked ("Lost cargo"). A call with both kinds is split and its answers joined in order |
| `putWastedBaggages`, `getWastedBaggages`, `deleteWastedBaggages` | what a player's game wasted at a place, handed to the others' games that ask for that place, gone for everyone once one takes it ("Wasted cargo") |
| `getRankingSchedules`, … | empty lists |
| `getRankingSchedules`, `putRankingRecords`, `updateRankingRecords`, `getPlayerRankingRecords`, `getLatestRank`, `deletePlayerRankingRecords` | the game's leaderboards among this server's players ("Rankings") |
| `getWastedBaggages`, … | empty lists |
| anything else | `{}` and an `unhandled NAME` line in the log |
| `POST …/link/pull` with `Authorization: Link KEY` | not the game's: one page of objects for a linked server ("Linked servers") |
| `GET`/`POST …/coop/NAME` | not the game's: the launcher's API ("The launcher's API"), and the owner's calls ("Identity") |
| `GET …/coop/notices` with `X-Coop-Token` | not the game's: the mod's read of its player's own objects ("What the game is told") |
| `GET …/coop/built` with `X-Coop-Token` | not the game's: the mod's read of what other players built, while it plays ("What others build, at once") |
| `GET`/`POST …/coop/cargo` with `X-Coop-Token` | not the game's: cargo set down for the others, and what was taken ("Cargo set down for the others") |
| `GET …/coop/lost` with `X-Coop-Token` | not the game's: the mod's read of its player's lost cargo that others delivered ("Lost cargo") |
| `GET`/`POST …/coop/vehicles` with `X-Coop-Token` | not the game's: vehicles left for the others, taken, or driven back ("Vehicles left for the others") |

Limits: 65536 accounts a world keeps and 1024 players at once on its relay, 4000 objects built here per player, 20000 objects held from each other server, 4 MiB per body,
32 connections (`--max-connections`), and the limits per address below.

### Limits per address

A server beyond loopback is reached by anyone who finds its port: the prefix keeps strangers out of the world, not off
the port (`limits.h`). Per IPv4 address:

| Option | Default | What |
|---|---|---|
| `--ip-connections N` | 8 | connections at once; one more is closed unanswered (0: no cap) |
| `--ip-rate N`, `--ip-burst N` | 20, 200 | requests a second, and how many can be saved up; one more is answered 429 and its connection closed (rate 0: no cap) |
| `--ip-strikes N`, `--ip-block SECONDS` | 30, 900 | that many answers 404 (a path or prefix that is no one's) within a minute block the address that long: its connections are closed unanswered; the log says so once (0: never) |
| `--request-seconds N` | 30 | a request must arrive whole within this time from its first byte (every connection, not per address) |

Loopback (127.0.0.0/8) is exempt unless `--limit-loopback` (the host's own games, the launcher, and an administrator's
`call` over SSH); `--no-ip-limits` turns the limits per address off. At most 4096 addresses are remembered: an idle one
is forgotten for a new one (never a blocked one), and when every one is busy a new address is turned away. The relay's
UDP port is not limited per address (it answers nothing without a key or token, "The relay").

| Rule | Why |
|---|---|
| One address holds at most `--ip-connections` of the `--max-connections` | one address cannot take every connection from the players |
| Over the rate: 429 and the connection ends, the request is not handled | a flood costs one answer per connection |
| Unknown paths in a minute block the address | the prefix (one of 2^32 for a launcher's group) cannot be guessed from one address |
| A request whose bytes drip in is cut off | a slow sender keeps no connection |
| The table of addresses is bounded and never forgets a block early | memory stays bounded and a block holds |

Tests: `limits_test.cpp` (five mutants: `GATE_BLOCK`, `GATE_CONNECTIONS`, `GATE_RATE`, `GATE_STRIKES`,
`GATE_UNBOUNDED`) and `test_limits.py` over sockets (the cap, 429, the block and its end, the drip, and `keygen` and
`call`; the mutant `GATE_DRIP` must fail it).

### An object's own id

A structure that is already in a player's save may carry an id from the original online service. The game sends it
again with that id when asked to (its own "re-create": the upload's body and `"id"`), and keeps its own id whatever the
answer says. The player's mod asks it to for the save's older strand (`../mod/README.md`, "Offering your existing
strand"). So `createObject` with `"id"`:

- keeps the id when it has the game's shape: the type letter (the same as `t`, lower case) and 12 letters or digits,
  and no object here has it; the upload then goes through the policy as any other (shared, held, kept, waiting);
- answers the stored object, unchanged, when the same player already has an object here under that id (the same
  structure sent twice): no second object;
- refuses (403) an id another player's object has here, a remnant's, or an import's: the game would keep calling the
  structure by an id that names someone else's object;
- refuses (400) an id of any other shape (a capital first letter, which some ids of the original service have,
  included).

The id field itself is not stored in the body. What the game sends with an older structure also carries what the
original service knew of it:

- `mt` and `rmt` (materials delivered and repairs) name each contributor by account (`c`). An account that is not a
  player of this world (the original service's accounts, another server's players) is replaced by `""`, the form the
  game uses for the builder's own entry; the amounts stay. This is done when an upload is stored, when an object is
  handed to a game and when it is given to a linked server, so objects stored before are handed without them too.
- `tags` (`ps4`, `coop`: the game's own marks of the structure) are kept as they are.
- `lp`, the like count, is kept as the object's starting likes, as for any upload.

Built and tested without a game (2026-11-17). Not tried live: no game has sent a re-create to this server yet.

## Roads paved together

The game's auto-pavers take materials from the other players through the server: what a player delivers to a paver
is sent as his contribution, and every few minutes his game asks what the others put into its pavers and adds what
grew since the last answer (static research: `../mod/game_offsets.md`, "Roads, signs and lost cargo through the
server"). A paver is named by its construction id, the same in every game (52 pavers, ids 252 and 2031 to 2511); the
resources are the game's six material indices, of which roads take 0 (chiral crystals), 2 (metals) and 3 (ceramics).

| Call | Body | Answer |
|---|---|---|
| `devoteHighwayResources` | `{"ph":[{"ci":PAVER,"ri":RESOURCE,"n":AMOUNT}]}`, what he delivered since his last call | `{"e":0}`; each entry is added to what he put into that paver |
| `getHighwayResources` | `{"cds":[{"cid":PAVER,"lgd":TIME}],"rids":[0,2,3]}`, at most ten pavers at a time | `pr`: per asked paver and resource with anything in it, `n` what the other players put in, `un` his own, `id` `"PAVER_RESOURCE"`; `cs`: per asked paver the other players who put something in, the most first, each `u` (player id) and `l` (likes for their contributions); `ul`: his own such likes |
| `sendHighwayLikes` | `{"hls":[{"u":PLAYER,"l":N}]}` | `{}`; likes are added to a player whose contributions the others get; to anyone else (himself, nobody, a player whose contributions are not shared or who put nothing in) they are dropped |

- **`n` is a total that grows.** The game keeps the last `n` it saw per paver and resource and takes the difference; a
  smaller `n` takes nothing back. His own contributions are never in `n`: his game holds them already as his own, and
  would count them twice. The game takes at most a part of each requirement from others (a factor from its data, not
  read yet), and only for pavers in areas that are connected.
- **The policy.** A player's contributions reach the others exactly while an upload of his would be shared at once
  ("Server policy"): his choice (or the server's) is `offer_builds` yes, the server takes offers without review
  (`accept_offers` auto), and he may build here (`build`: everyone, or members and he is one). Nobody can be asked
  about a delivery and there is no review of one, so `ask`, `review` and `never` keep them his. `limit` counts objects
  only. The rule is applied when the others ask: a change applies to what he put in before too (his no hides it, his
  yes brings it back). His own `un` is answered whatever the policy.
- **Taking back.** A withdrawal of everything (`withdraw --all`, or the API's `all`) takes his contributions and their
  likes back, under `stay` as under `go`: a remnant of them would be counted as someone else's in his own game. What the
  others' games already took stays there (the game never takes materials back). The owner's `remove-player` takes them
  too.
- **Bounds.** A call holds at most 64 entries, each amount 1 to 100000, paver 1 to 999999, resource 0 to 5; a body in
  the wrong form is refused whole (400) and changes nothing. A player keeps at most 1024 pairs of paver and resource
  (403 beyond), each total at most 10^9.
- **Kept** in the world file (`highway`: player, paver, resource, amount; `highway_likes`: player, likes). A world
  file without them loads; one with an entry for an unknown player, out of range or twice is refused. A `coop-world`
  from before ignores them and drops them at its next save.
- **Not carried by linked servers** (the contributions are per server), and the `lgd` the game sends is not used.

Built and tested without a game (2026-11-17). Not run with a game: whether the game's ask and answer work as read,
the share it takes from others, and whether its last `n` per paver is kept in its save (if not, a restarted game takes
the whole `n` again, within its share). With the mod's `share_roads` on as well, two players' games in one session
also exchange paver materials directly; whether that counts the partner's materials twice is a live check.

## Lost cargo

Cargo a player lost (left lying, swept away, dropped when he died or was caught) turns up in the other players'
worlds as lost cargo they can deliver, as on the original service. The game does it with its own mission calls (static
research: `../mod/game_offsets.md`, "Lost cargo (missions)"); the server keeps the missions (`lostcargo.h`).

| Call | Body | Answer |
|---|---|---|
| `addMissions` | `{"ms":[...]}`: per mission `mt` (an `EDSMissionType` name: `LostObject` for lost cargo), `omt` (`Private` for ordinary cargo, `Dynamic` or `Static` for an order's, ...), `qid` the pot (a location id), `aid` the area, `mid`, `sid`, `eid`, `dsi`, `dei`, and `b` the cases (`nm` the item's name hash, `ui` the order's unit, `x`, `y`, `z` in centimetres, `a`, `am`, `ret`) | `{"ms":[...]}`: each mission in the order sent, with the server's id (`m` and 12 characters), `cr` its owner, `pr` `Available`, `rt` and `et` in milliseconds |
| `findMissions` | `areaId`, `qids` (the pots), `limit`, `targetIds` and `targetRate` (the players it prefers), `lpb`, `mlpp`, `plpp` (per pot: cases, order missions, other missions) | `{"missions":[...]}`: other players' lost cargo in those pots (in the area when no pot is named) that is there for anyone to take, his strand contracts' first ("Strand contracts"), then the preferred players' when a rate is given, then the newest; within the caps (0: none; at most 200) |
| `setMissionProgress` | `cr`, `id`, `pr` (an `EDSMissionState` name), `bgs`, `did`, `ddi`, `qid` | the mission as it stands after the change; 409 when someone else delivers it, 403 when it is not his to change, 404 when there is none |
| `getOrderedMissions` | | `{"missions":[...]}`: his own missions as they stand here, the latest changed first: a delivered one has `pr` `Success` and `wkr` the porter |
| `getMissionsInProgress` | | `{"missions":[...]}`: the lost cargo he is delivering |
| `deleteMissions` | `{"missions":[{"cr","id"}]}` | `{}`; only his own are removed |

- **Who may do what.** Its owner sets any state of his own mission (he took it back, delivered it himself, gave it
  up). Anyone else only of lost cargo (`mt` `LostObject`): one that is there for anyone (`Available`) he takes
  (`Progress`) or delivers at once (`Success`), and is its porter until he puts it back (`Available`); nobody else
  changes it meanwhile (409: the first wins). Other kinds of mission without a start place are stored and answered for
  their owner only.
- **Delivered.** When another player delivers someone's lost cargo (`Success`), its owner gets 10 likes, once, as a like
  in his like history (`getLikeHistory`: `oid` the mission, `lt` `lost_cargo`), his game's next `getOrderedMissions`
  says who delivered it, and the mod's read (`GET …/coop/lost` with the notice token, below) lists it.
- **The policy.** A player's lost cargo is handed to the others while the server shares cargo (rule `cargo` on; off in
  the solo preset), he has not said no to sharing what he makes here (`offer_builds` no keeps it his), and he may build
  here (`build`: everyone, or members and he is one). Nobody is asked about it or reviews it: `ask` and `review` do not
  hold it back, so a member's lost cargo is shared under the public preset. The rule applies when the others ask. A
  banned player's lost cargo is handed to nobody.
- **Never twice.** Cargo set down for the others (`cargo`, `group_cargo` in the mod) is already in the others' worlds as
  a crate. A lost cargo mission whose every case is one of its owner's crates on the server now (the same item hash,
  within 3 m) is marked when it arrives and never handed as lost cargo, whatever happens to the crate later.
- **Bounds.** A call holds at most 64 missions of at most 64 cases each; a body in the wrong form is refused whole (400)
  and changes nothing. A player keeps at most 256 missions here (403 beyond; his game keeps at most 10 `Dynamic`, 120
  `Private`, 50 `Static`), the world 20000. Lost cargo nobody delivered goes after 14 days; a delivered or ended mission
  7 days after that.
- **Taking back.** A withdrawal of everything takes his missions away (under `stay` as under `go`); the owner's
  `remove-player` too, and what that player was delivering is there for anyone again.
- **Kept** in the world file (`missions`, each in the game's shape with `registered`, `expires`, `delivered`,
  `delivered_by`, `as_cargo`). A world file without them loads; one with a mission of an unknown player or of a wrong
  shape is refused. Not carried by linked servers.

The mod's read, `GET …/coop/lost?since=VERSION` with `X-Coop-Token` (the notice token): `on` (the rule `cargo`),
`version`, `full`, and `delivered`: his lost cargo that another player delivered (`id`, `by` the porter's name, `cases`,
`likes`, `at`), every one on a first read or a `since` of another process, else those delivered since. 403 for a token
that is unknown or expired. The mod's `lost_cargo_notices` tells him in the game (`../mod/README.md`, "Lost cargo").

Built and tested without a game (2026-11-20; `lostcargo_test.cpp`, 28 mutants (two of them for the split with the shared lockers)). Not run with a game: whether the game
sends `addMissions` for cargo it loses and which kinds, whether it takes the answer's ids, whether it makes another
player's lost cargo from `findMissions` and sends `setMissionProgress` when it is taken and delivered, and what it does
with `getOrderedMissions` and the like.

## Wasted cargo

What a player's game reports as wasted cargo at a place turns up in the other players' games when they ask for that
place, as on the original service. The game's three calls and their shapes are its reflected classes (static research:
`../mod/game_offsets.md`, "Wasted cargo (static)"); the server keeps the cases (`wasted.h`). A place is a `qid`, the
game's id of a place such as a facility (the first ask seen live was for place 102).

| Call | Body | Answer |
|---|---|---|
| `putWastedBaggages` | `{"qid":PLACE,"wbs":[{"h","b","x","y","z"}]}`: the place and its cases (`h` the item hash, `b` the game's Broken field, `x`, `y`, `z` integers as the game sends them) | `{}`; each case gets an id of the server's (`w` and 12 characters) |
| `getWastedBaggages` | `{"qpids":[{"id":PLACE,"lgd":DATE}]}` | `{"ws":[{"qid","uid","bid","wb":{"h","b","x","y","z"}}],"ud":NOW}`: the other players' cases at the asked places put at or after that place's `lgd`, the newest first, at most 200; `uid` the owner, `bid` the case's id; `ud` the server's time in seconds |
| `deleteWastedBaggages` | `{"reqs":[{"uid","bid"}]}` | `{}`; each named case of that owner is gone for everyone |

- **Never his own.** A game is never handed its own player's cases (its own world has them).
- **What came since.** `lgd` (the game's LastLoginDate per place) is read as a time: 0 or none is everything; a value
  past 10^11 is taken as milliseconds. A game that sends back the `ud` it was given is handed only what came since. What
  the game really sends there after its first ask is unknown (the one ask seen live sent 0).
- **Taken.** A `deleteWastedBaggages` entry removes the case when `uid` is its owner and the asker is its owner or a
  player it is shared with now (the policy below); a wrong owner, an unknown id or a case not shared with him is left
  as it is. The first game to take one has it; there is no hold or porter as for lost cargo.
- **The policy.** The rule `cargo` and the owner's standing decide, exactly as for lost cargo ("Lost cargo": rule
  `cargo` on, he has not said no with `offer_builds`, he may build here, not banned), when the others ask.
- **Bounds.** A put holds at most 64 cases, a get at most 64 places, a delete at most 64 entries; a body in the wrong
  form is refused whole (400) and changes nothing. The server keeps at most 50 cases of one player at one place, 500
  of one player, 200 at one place and 20000 in all: one more drops the oldest of whichever is full (his own at that
  place first). A case goes after 7 days.
- **Taking back.** A withdrawal of everything takes his cases away (under `stay` as under `go`); the owner's
  `remove-player` too.
- **Kept** in the world file (`wasted`: each case in the answer's shape with `put`), read back in the order put. A
  world file without them loads; one with a case of an unknown player or of a wrong shape is refused. Not carried by
  linked servers.

Built and tested without a game (2026-11-21; `wasted_test.cpp`, 12 mutants: `WASTED_PARSE`, `WASTED_OWN`, `WASTED_AREA`,
`WASTED_SINCE`, `WASTED_FOREVER`, `WASTED_UNLIMITED`, `WASTED_RULE`, `WASTED_DELETE_UID`, `WASTED_DELETE_HIDDEN`,
`WASTED_SAVE_LOST`, `WASTED_WITHDRAW`, `WASTED_REMOVE`). Not run with a game: which of the player's actions make the game
send `putWastedBaggages` (cargo thrown away, left behind, dropped in the tar?) and at which places, whether it makes the
others' cases in its world from the answer (and how many: its parameter `WastesRealizeNumMaxPerRequest`), the unit of
`x`, `y`, `z`, what `lgd` it sends after the first answer, and whether it sends `deleteWastedBaggages` when its porter
picks one up.

## Footpaths walked together

The game records the path its porter walks between two of the game's own locations (delivery terminals and the other
places of the game) and uploads it as a "road"; it asks for other porters' roads near where it is and fetches the ones
it takes (static research: `../mod/game_offsets.md`, "Footpaths: the roads porters walk"). `coop-world` keeps them and
hands each player the others' walks, the most walked routes first.

| Call | Body | Answer |
|---|---|---|
| `createRoad` | `{"sid","eid","aid","ver","len","hdif","sq","eq","vq":[...],"data":"<base64>"}`: the two locations, the area hash, the data version (4), the length, the largest height difference, the areas at both ends and those passed, the path | the game's road answer: `id` (`o` and 22 characters, the shape of the game's road ids), `sid`, `eid`, `aid`, `ver`, `uid` (the id), `url` `""`, `cr` (the walker), `lp`, `sq`, `eq` |
| `findQpidObjects` with `ro` | `{"q":AREA,"aid":...,"ro":{"qe":[...],"rlid":LOCATION,"plid":LOCATION,"ver":4,"ct":N}}` | `n.ro`: other players' walks (the road answer each) that end at `rlid`, or start or end in `q` or one of `qe`, of the same `ver`; `plid`'s first. An ask with `ro` and no `o` (the road manager's own) gets no objects; one with both gets both |
| `getRoadData` | `{"id"}` | `{"data"}` as uploaded; 404 for a walk that is not his and not handed to him |
| `deleteRoads` | the ids of walks his game replaced (the key it uses was not read: every text in the body's lists, or an entry's `id`) | `{}`; only his own go |
| `GET …/coop/footpaths?since=V` with `X-Coop-Token` | not the game's: the mod's read (`group_footpaths`) | `format`, `on`, `version`, `full`, `wait_ms` (10 s), `count` (walks of others he may be handed that came after `V`, every one on a first read), `areas` (their end areas, at most 64) |

- **Which walks, in which order.** Never his own (his game has it). A route is the pair of locations, either way round.
  Walks are ranked by how many different porters walked their route, each porter counted by his newest walk and that
  walk weighted by its age (halved every half of `footpath_days`); then the newer. At most two walks of one route and at
  most `ct` (10) in one answer. The game then checks for itself that both ends are its own locations and that it has
  room for roads there, fetches each walk it does not have yet with `getRoadData`, and checks the path's digest (a key
  of the game's: the server cannot make or change a walk, only hand it on).
- **The policy.** `footpaths everyone|members|nobody`: whose walks the others are handed (a banned player's never);
  `footpath_days N` (0..365, 0 never): a walk older than that is no longer handed and is dropped. Presets: friends
  everyone and 30, public members and 14, solo nobody. Applied when the others ask: a change applies to what was
  walked before. His own walks are kept whatever the policy.
- **Bounds.** A walk's data 24 to 262144 base64 characters, at most 64 areas passed, locations positive int32; a body
  in the wrong form is refused whole (400). A player keeps his three newest walks of one route and 500 walks; the world
  20000; the oldest go first.
- **Taking back.** A withdrawal of everything and the owner's `remove-player` take his walks. What the others' games
  fetched stays in them until their game drops it.
- **Kept** in the world file (`footpaths`: id, walker, the road's fields, when it was walked, likes, data). A world file
  without it loads; one with a walk of an unknown player, a bad id or bad data is refused.
- **Not carried by linked servers**; likes for walks (the game's `lp`) are kept at 0: the game's like for a road was not
  read.

Built and tested without a game (2026-11-20, `footpaths_test.cpp`, fourteen mutants, and `test_server.py` over sockets). Not run with a game: whether the
game uploads through `createRoad` with these bodies, takes the answer, asks, fetches and draws the walks.

## The relay (`--relay-port`)

The real-time layer (players seeing and touching each other) is the presence core in `core/`. For more than two
players its datagrams go through this server instead of over one direct link: every game says where its player is,
the server works out who is near whom, tells both, and passes the core's datagrams on between players who are near
each other and nobody else. It is off unless `--relay-port` is given. The game mod uses it for group play (`relay`, `relay_mode` in
`../mod/README.md`), and so does the stand-in swarm below.

```
coop-world --port 8089 --relay-port 8090 [--relay-key TEXT] [--relay-enter 150] [--relay-leave 200]
           [--relay-timeout 10] [--relay-players 1024] [--relay-rate 200]
```

- `--relay-port`: the UDP port, on the same `--bind` address as the rest (loopback by default). With `--bind 0.0.0.0`
  both listen on every address of the PC, which the launcher's group server does, always with a key.
- `--relay-key`: the group's secret (at most 32 letters, digits, `-` and `_`); every HELLO must carry it. Default: the
  `--prefix`. Beyond loopback the server does not start a relay without one. Under identity keys the group's key is
  not taken: a HELLO carries the player's relay token, in the same field ("Identity").
- `--relay-enter`, `--relay-leave`: two players become near at `enter` metres or closer and stay near until they are
  farther apart than `leave` (straight-line distance; same area; both with a position).
- `--relay-timeout`: seconds without a HELLO after which a player is gone.
- With `--idle-exit`, players on the relay count as activity: the server stays while anyone is there.
- `--relay-players`: the most players at once (at most 1024). `--relay-rate`: datagrams a second a player may send
  for each player near him (a second's worth can be saved up); more is dropped.

The envelope, byte for byte, and the player's side are in `core/relay.h` and `core/CORE.md` ("Relay envelope"). What
the server holds to (`relay.h`):

| Rule | Why |
|---|---|
| A player's address is learned only from a HELLO with the key (under identity keys: with a relay token of that player id) | someone who merely reaches the port is not a player and is never answered |
| While a player is known, a HELLO for his id from another address is refused (REFUSED, id in use) | a second sender cannot take over a player; a game that restarts on a new port waits out the timeout or says BYE first |
| DATA from an address that has not said HELLO is dropped | the source id in what is passed on is the server's own record, never a field the sender wrote |
| DATA goes only to a player who is near the sender | a player cannot reach, or load, someone across the map |
| No HELLO for the timeout: gone, LEAVE for everyone near; DATA does not keep a player | the roster follows the players who are really there |
| ENTER and LEAVE are numbered and repeated until acknowledged | a lost ENTER would leave two players near each other unseen |
| Caps: players, datagram size (1268 bytes), rate per player | one datagram in makes at most one DATA datagram out, and nothing to a sender without the key |

Not done: the key travels in the clear (use loopback, a LAN or a VPN, as for
the HTTP side); in this mode (pairs) there is no cap on how many players may be near one player, so a crowd in one place
means every pair exchanges datagrams (the broadcast mode has one: "How many players one player sees"); under identity none the relay and the HTTP side do not know each other's players (the player id
in HELLO is whatever the game sends; under identity keys it is bound to the player's key, "Identity"); IPv4 only.

### Broadcast mode (`--broadcast-*`)

A game whose HELLO says envelope version 2 (`core/broadcast.h`, `core/CORE.md` "Broadcast envelope") is a broadcast
player: instead of a core session with every player near, it publishes one update a tick (its presence and its
animation sample), and the relay copies it to the players near, several to one datagram (FRAME), stamped on the
server's clock. The relay also keeps what each player only shows of himself (name, gear, carried cases and their
places), the latest version of each kind, and hands it out. The same port speaks both versions, and players of the two
are never near each other. The mod does not speak it yet.

```
coop-world --port 8089 --relay-port 8090 [--broadcast-full 30] [--broadcast-interval 200] [--broadcast-animation 50]
           [--broadcast-budget 1200] [--broadcast-flush 25] [--broadcast-rate 100] [--broadcast-build GAME:HEX]
           [--broadcast-near N] [--broadcast-near-margin 10]
```

- `--broadcast-full` (metres, 0..65535): every update of a player this near goes to the receiver.
- `--broadcast-interval` (ms, 0..5000): farther, but still near (`--relay-enter`, `--relay-leave`), at most one update
  in this many milliseconds; a teleport always goes. 0 sends every update to everyone near.
- `--broadcast-animation` (metres, 0..65535): animation samples only this near. The one-frame pulses of the samples
  the interval leaves out are merged into the next one sent, so a receiver between the two distances misses none.
- `--broadcast-budget` (bytes, 256..1200): the most bytes in one FRAME. An entry larger than the budget (a long
  animation sample) goes in a FRAME of its own, never past 1200 bytes.
- `--broadcast-flush` (ms, 0..200): the longest an update waits for others to share its FRAME. 0 sends every entry at
  once, alone.
- `--broadcast-rate` (10..100000): datagrams a second a broadcast player may send (a second's worth can be saved up);
  more is dropped. A player sends about 22: 20 PUBLISH and 2 HELLO.
- `--broadcast-build GAME:HEX`: the game build (decimal) and the 32 hex digits of the mod's 16-byte wire identity.
  Broadcast players of another build are refused (REFUSED, reason 3). Without it, players of different builds are
  only kept apart, and each WELCOME says how many players in reach that keeps away.
- `--broadcast-near` (0..1024): the most players near one player he is shown; 0 shows everyone near. Without it the
  world's policy setting `near_cap` is the cap (friends 32, public 16; "Server policy"), read again at each of his
  HELLOs, so the owner's change applies on the running server. Next section.
- `--broadcast-near-margin` (metres, 0..1000): a player shown stays until one who is not is this much nearer.

What the server holds to in broadcast mode, besides the rules above (`relay.h`):

| Rule | Why |
|---|---|
| The source of every entry and SHARE is the server's record of the sender's address; a PUBLISH, STATE or FETCH that names another player is dropped (counted as spoofed), and one from an address that never said HELLO is nothing | a player cannot speak for another |
| An update is taken in order: a later sequence and a later stamp than the last one taken | a repeat or a late datagram is not passed on |
| Its stamp is at most 2 s behind and 0.5 s ahead of the server's clock | the receivers interpolate on that clock; a stamp from elsewhere would be shown at the wrong moment |
| Within the full distance every update, beyond it one in the interval and a teleport always; animation only within the animation distance, the pulses of the samples left out carried by the next | the cost of a crowd falls with distance, and a teleport or a pulse is never lost to it |
| A receiver's entries go in FRAMEs of at most the budget, each within the flush time | the datagram fits the path, and packing adds at most the flush time of delay |
| State: the latest version of each kind, an older or repeated one refused; handed out on ENTER (each way, before anyone asks), to everyone near when it changes, and on FETCH from a player near (every kind, the empty ones too, at most one answer in 250 ms per pair) | a player who comes near shows the other's gear at once; a lost SHARE is repaired; FETCH reaches no one far away and cannot multiply traffic |
| Pairs players and broadcast players are never near each other, nor broadcast players of different game or mod builds | a receiver trusts the server for the build of the presence it decodes |
| A broadcast player whose HELLO says stream 0 is a game that started again: what it showed is dropped and the state of everyone near is handed to it again | a restarted game shows the others' gear without asking, and the others do not keep his old one |
| A broadcast player is told of, sent the updates and state of, and may FETCH only the players near he is shown (next section), at most his cap | a crowd beyond the cap costs him nothing |

Costs. A broadcast player sends the same however many players are near (and no PUBLISH while nobody is). For each PUBLISH the server does the interest check for each
player near who is shown him and appends at most one entry to each; each receiver gets at most one FRAME per flush time and one more
whenever the budget fills. A state change costs one SHARE (at most 1144 bytes) to each player near, a player coming
near one SHARE for each kind held each way, an answered FETCH four. The server keeps at most four times 1100 bytes of
state per player, in memory only. Measured in the tests: 24 players walking in one place, each sending presence and
a small animation sample 20 times a second (`broadcast_test.cpp`), receive about 60 datagrams and 50 kB a second each
(in pairs mode the server would pass each of them 460 presence datagrams a second and up to as many animation
datagrams); over loopback (`test_broadcast.py`) a player in a group of 16 with 8 more beyond 30 m receives about 67
datagrams and 32 kB a second with a 600-byte budget. With a cap ("How many players one player sees") what a player
receives no longer grows with the crowd: 100 players walking in one place, each sending presence 20 times a second,
in memory (`broadcast_test.cpp`) 42 datagrams and 27 kB a second each shown 16 of them, 162 datagrams and 162 kB a
second each shown all 99; over loopback with 100 `coop-swarm` stand-ins (`test_broadcast.py`) 40 datagrams and 25 kB
a second shown 16, 140 datagrams and 157 kB a second shown 99. The relay stays one thread: it wakes for a datagram,
for the next FRAME due, and four times a second.

The mod speaks it with `"relay_mode": "broadcast"` (`../mod/README.md`, "The broadcast mode") and `coop-swarm` with
`--mode broadcast`; live once on 2026-11-16 with two real games and 12 stand-ins (`../STATUS.md`, "Many players").

Not done (broadcast): fights with visitors have not run with a game (the fight channel, next section but one); the shown state is not saved; the server's cap and the players' choices are not run with a
game yet (stand-ins and players written by the tests only).

### How many players one player sees

Of the players near a broadcast player (the enter and leave distances above), the relay shows him at most a cap of
them: it tells him of exactly those (ENTER, LEAVE), sends him their updates and their state, and nothing of the others
near, not even the FRAME entries or SHAREs he would drop. A crowd beyond the cap therefore costs him nothing but the
server's own check. Who they are, chosen again at each of his HELLOs (twice a second) and whenever the players near him
change:

1. **His choice.** `everyone` (the default), `friends` (only the players on his friend list) or `nobody`. The server's
   record of his choice comes first: the launcher sets it (`POST …/coop/friends`, "The launcher's API"), under identity
   keys only. Without one, the choice his game sends in its HELLO (mod config `show_others`; `core/broadcast.h`, HELLO
   byte 65) applies. The choice is who he sees; it does not change who sees him.
2. **His friends first**, then the nearest (straight-line distance), at most the cap: `--broadcast-near`, else the
   policy's `near_cap`.
3. **No flapping.** A player shown counts `--broadcast-near-margin` metres (10) nearer than he is, so one who is not
   shown takes his place only when he is that much nearer. Two players about as far away do not swap with every step.
4. A player who starts being shown is handed his state with his ENTER, as when he comes near; the updates already
   queued for a player go out before a LEAVE, so no entry arrives from someone his roster no longer has. When a shown
   player leaves or goes away, the next one takes the slot at once.
5. A linked server's player ("Presence across linked servers") counts like any other, and is a friend by his id on his
   own server (under identity keys there, the id made from his key, as here).

Friends are known on the relay by relay id, and a relay id is someone's only under identity keys (made from his key,
"Identity"). Under identity none the relay id is whatever the game sends, so the server holds no choice and no friends
for anyone there: `friends` shows nobody, `everyone` and `nobody` work, and the cap applies.

What it holds to (`relay.cpp`, `select`):

| Rule | Why |
|---|---|
| At most the cap of the players near are shown to one player | what a player receives is bounded, whatever the crowd |
| Friends first, then the nearest | in a crowd he sees his friends and the players beside him |
| One shown stays until one not shown is the margin nearer | the roster does not change with every step |
| Nothing of a player near who is not shown: no ROSTER event, entry, SHARE or FETCH answer | a crowd beyond the cap costs him nothing |
| `friends` shows only his friends, `nobody` nobody; the server's record of his choice before his HELLO's | a player decides whom he sees, and the launcher's choice is not undone by an older config |
| A linked server's player counts for the cap | the cap holds across servers |

Not done: who sees a player (the choice is only whom he sees); a cap for a pairs player (one core session per player
near: use broadcast); friends under identity none.

### The fight channel (`--fight-visitors`)

Fights with visitors (`../mod/README.md`, "Fights with visitors"): one broadcast player's game owns a fight and other
players join it as visitors. The envelope is version 2's types 11 to 16 (`../core/CORE.md`, "Fight channel"): FIGHT
(the owner opens, keeps or closes a fight: kind, place, radius, how many visitors it takes), OFFER, JOIN, STATUS,
POST and DELIVER.

```
coop-world --port 8089 --relay-port 8090 [--fight-visitors 9]
```

- `--fight-visitors` (0..32, default 9: ten Sams): the most visitors one fight may have (the owner may ask for fewer).
  0: this server takes no fights; an owner's FIGHT is answered with STATUS Off.

| Rule | Why |
|---|---|
| A fight belongs to the player whose address sent its FIGHT (a FIGHT, JOIN or POST naming another player is dropped as spoofed) | nobody opens, joins or posts for somebody else |
| It is offered (OFFER, at most once in 900 ms, so with each keep of its owner) to every broadcast player of the owner's build in the same area within its radius of its place, by the server's own record of where each player is, who owns no fight (except for story boss kinds 110–114, where two simultaneous owners of the same story boss kind are still offered each other's fight so one can yield and merge), is not its visitor yet and whose choice of whom he is shown lets the owner through (not "nobody"; "friends" only a friend) | a fight reaches the players in reach and nobody else, simultaneous story boss owners converge onto one fight, and a game of another build is never sent a type it does not know |
| A JOIN is taken only for the owner's current fight, from a player of the same build in reach who owns no fight and visits none, while the fight has fewer visitors than its cap (the owner's number and `--fight-visitors`, whichever is less); the answer is STATUS Joined, or Full, Far, Busy or NoFight; a repeated JOIN is answered Joined again | the cap holds, and a lost answer costs nothing |
| The owner's POST (its own fight, a later version) goes to its joined visitors, each as a DELIVER with the owner as its source, and the latest is kept and handed to whoever joins later | only the owner's state reaches visitors, and a late visitor sees the fight at once |
| A joined visitor's POST (for the fight he visits, a later version than his last) goes to the owner and to nobody else, with the visitor as its source; any other POST (from a player who has not joined, for another fight, older) is dropped and counted (`fightRefused`) | only joined visitors' reports reach the owner, and a visitor cannot pass his report off as the owner's state |
| One role at a time: an owner joins nothing (Busy), and a visitor who sends a FIGHT of his own leaves the fight he visits | a player's game is either running a fight or showing one |
| With hand-off off, the visitors are released with STATUS Closed when the owner closes the fight or opens another, Gone when the owner leaves, times out, restarts (HELLO stream 0) or sends no FIGHT for 3 s, and a visitor with Released when he is more than 50 m beyond the radius; a visitor who asks to leave gets Left; the owner gets STATUS Open with the number of visitors after every change | nobody keeps visiting a fight that is over, and the owner knows who is there |
| Linked players may own or visit through a direct link when both policies say `--link-fights yes` | the original relay coordinates membership and hand-off; see "Fights across a direct link" |

Costs: an owner sends a FIGHT a second and a POST four times a second; each POST costs one DELIVER per visitor (at
most 32, 36 bytes plus the state, about 6 bytes for one catcher). A visitor sends a report when it changes (at most
four a second) and once a second unchanged, one DELIVER to the owner each. The server keeps one state per fight.

Tests: `fight_test.cpp` (next under "Tests").

### Bug marks (F2)

F2 in a broadcast player's game (`../mod/README.md`, "F2 bug marks") sends a MARK (`../core/CORE.md`, "Bug marks",
types 17 and 18) with the mark's number. The server writes one line to its log (the session log under "Session
diagnostics", and `--log` and the console as every relay line):

```
bugmark 1048577 from 0000000000000001 (Ann) at 1794945178124
```

the mark's number, the sender's relay id (16 hex digits, as in the relay's other lines; under player keys a relay id
is the player's, made from his key), his name as his HELLO gave it, and the server's UTC time in milliseconds. The
organiser finds every report of a session in this one file, and each player's own log has the same number.

| Rule | Why |
|---|---|
| A mark is from the player whose address sent it: a MARK from an address that never said HELLO (counted `unknownSource`), or naming another player (`spoofed`), is dropped; under player keys only a relay id the keys admitted has an address | nobody marks in somebody else's name, and a stranger writes nothing in the log |
| It goes, as MARKED with the server's record of the sender as its source, to the players near who are shown him (the players his updates go to), and to nobody else: not a player near who is not shown him (his cap or his choice), not a player far away, not a pairs player, not a linked server | a mark reaches the players who can see the porter who made it |
| At most one mark every 2 s and 30 in an hour from one player (`marksRefused` counts the rest; a player who leaves and comes back starts again) | a player holding the key or a broken game cannot fill the log or the others' logs |

`RelayStats` counts `marks` (taken and logged), `marksRefused` and `marksSent` (MARKED datagrams).

### Pings and likes

A broadcast player's ping, like and quick-chat bubble (`../mod/README.md`, "Pings and likes in group play", "Quick chat
in group play"; `group_pings`, `quick_chat`) are a SIGNAL (`../core/CORE.md`, "Pings and likes", types 19 and 20). Quick
chat (kind 3, target 1..8) fans out to the players near who are shown the sender like a ping, stamped with the server's
place of the sender, sharing the same per-player signal rate limit. They go through the relay, not through `…/coop/events`: the relay
already knows who is near whom and who is shown whom, so a ping reaches exactly the players who can see the porter who
made it, a player's choice of whom he sees (`show_others`, the cap) holds for pings and likes as for bodies, nothing is
stored, and it arrives within a datagram's time instead of the next two-second read. No policy setting: a server that
lets players see each other lets them ping and like.

| Rule | Why |
|---|---|
| A signal is from the player whose address sent it (`unknownSource`, `spoofed` as for every broadcast message) | nobody pings or likes in somebody else's name |
| A ping goes, as SIGNALLED with the server's record of the sender as its source, to the players near who are shown him, and to nobody else (not a player near who is not shown him, a player far away, a pairs player, a linked server unless both sides' link says signals: "Pings and likes across a link") | as a bug mark: a ping reaches the players who can see its porter |
| A ping's place is at most 300 m from where the server has the sender | a ping marks where a porter is or looks, not a place across the map |
| A like goes to the one player it names, while he is near the sender, shown him, and within 50 m of where the server has him; it carries that place, not the one the sender gave | a like is for a porter next to you, and the receiving game gives it as a real like |
| Blood for a downed or caught player (`group_rescue`; kinds 61 BloodGive and 62 BloodGiven, `../mod/README.md`, "Blood for a downed or caught player") goes like a like to the one player it names; an offer only within 8 m of where the server has him, its answer within 50 m | the helper's key reaches 3 m; the rest is movement between two presence updates. The helped player's game decides whether it gives the blood, and only its answer costs the helper |
| Carrying another player (`../mod/README.md`, "Carrying another player in group play"; kinds 73..76): the ask goes to the one player it names as a like does, only within 8 m of where the server has him; the answer, the end and the carrier's hold as a like | the key reaches 3 m; the rest is movement between two presence updates |
| At most one signal every 500 ms and 20 a minute from one player, pings and likes together (`signalsRefused` counts the rest, with the refused reaches and targets) | a held key or a broken game cannot flood the others |

`RelayStats` counts `signals` (taken), `signalsRefused` and `signalsSent` (SIGNALLED datagrams). Tests: `broadcast_test.cpp`
(`signalsRelay`, `rescueRelay`); mutants `RELAY_SIGNAL_RATE`, `RELAY_SIGNAL_REACH`, `RELAY_SIGNAL_HIDDEN`, `RELAY_SIGNAL_LIKE_ANY`,
`RELAY_RESCUE_REACH`.

An Odradek scan (`../mod/README.md`, "Odradek scans in group play"; `group_scan`) is a SIGNAL of kind 69 with what it
marked after the ping's bytes (at most 32 marks, 1072 bytes). The server passes it on unchanged under the ping's rules:
to the players near who are shown the sender, its place at most 300 m from where the server has him, under the same
rate; it is never taken as a like. Kinds 69..72 are reserved for scans. A server from before this refuses kind 69 as out
of range. A scan stays on its own server: a linked server is not sent it (the link's SIGNAL has no room for the marks).
Tests: `broadcast_test.cpp` (`scansRelay`), `link_signals_test.cpp`; mutants `RELAY_SCAN_LIKE` (a scan routed as a like),
`LINK_SCAN_ACROSS` (a scan sent across a link).

### MULEs in the same place

A broadcast player's game that holds an enemy group says where its MULEs are in a STEER (`../mod/README.md`, "MULEs in
the same place in group play"; `group_enemy_positions`; `../core/CORE.md`, types 106 and 107). The game decides who holds
a group (the nearest porter, with a 15 m hand-off); the relay only passes it on, under the rule `enemies`:

| Rule | Why |
|---|---|
| A STEER is from the player whose address sent it (`unknownSource`, `spoofed` as for every broadcast message) | nobody says MULEs in somebody else's name |
| It goes, as STEERED with the server's record of the sender as its source, to the players near who are shown him, and to nobody else (not a player near who is not shown him, a player far away, a pairs player, a linked server) | the games that can see his porter are the ones near his MULEs |
| None while the policy's `enemies` is off | the world's enemies are each player's own there |
| Every group's cell centre within 250 m (flat) of where the server has the sender | a game holds only groups whose MULEs are near its porter |
| At most one STEER every 400 ms from one player (`steersRefused` counts the rest, with the rule and the reach) | a broken game cannot flood the others; a holder sends two a second |

`RelayStats` counts `steers`, `steersRefused`, `steersSent` and the bytes in (`steerBytesIn`) and out (`steerBytesOut`).
Tests: `broadcast_test.cpp` (`steers`, and `steerBudget`: ten players at one camp of twelve MULEs, one holder, 600 bytes a
second to each other player against about 13 kB of presence frames); mutants `RELAY_STEER_RULE`, `RELAY_STEER_RATE`,
`RELAY_STEER_REACH`, `RELAY_STEER_HIDDEN`.
A route challenge started together (`../docs/ROUTES.md`, "Starting together") is a signal too: RaceStart (kind 111) from
a player at a challenge's start, within 300 m of where the server has him, at most one every 10 s; the relay answers at
once with RaceGo (kind 112, the same challenge id, him as source) to him and to every player near who is shown him and
within 100 m of him, never across a link; a RaceGo from a player is refused. `RelayStats` counts `races`. Tests:
`broadcast_test.cpp` (`raceRelay`); mutants `RELAY_RACE_EVERY`, `RELAY_RACE_REACH`, `BCAST_CLIENT_RACE_OWN`.

### A swarm of stand-in players (`coop-swarm`)

`mod/swarm.cpp` (built by `make -C mod build/coop-swarm`, or `build/coop-swarm.exe` with the Windows binaries) is K
players in one process, each with its own socket: they say HELLO, walk a circle, and run the real protocol core with
whoever the relay says is near, with the mod's wire identity like `coop-partner`. It is the tool for putting many
Sams around one game copy once the mod speaks to the relay, and it loads a server without any game today.

```
coop-swarm --relay 127.0.0.1:8090 --count 20 --centre X Y Z --radius 15 [--mode pairs|broadcast] [--key TEXT]
           [--session N] [--speed 1.6] [--area N] [--first-id 1001] [--only ID] [--role auto|host|client]
           [--seconds N] [--stop FILE] [--require-connected] [--replay FILE [--with-animation]] [--names] [--signals] [--pings]
```

`--mode broadcast` makes every stand-in a player of the relay's broadcast mode (the mod's `relay_mode`): one broadcast
client each (`core/broadcast_client.h`) instead of a core session per player near, with its name posted as the mod
posts it; `--session`, `--only` and `--role` are then refused. Its lines say `live` where pairs say `connected` (the
players near whose presence is being taken) and have no sessions; the last is
`SWARM done mode=broadcast online=8/8 near=56 live=56 accepted=4368`. In both modes every line also gives the last
second's traffic per stand-in on average, `in=24.6 in_bytes=11718 out=22.2 out_bytes=1986 heard=56` (datagrams and
bytes from and to the relay; heard: the stand-in and player pairs a presence sample arrived for), and a
`SWARM traffic` line before the last gives the same over the whole run, so the two modes can be compared under the
same crowd (those numbers: 8 stand-ins on a 10 m circle in broadcast; in pairs they received and sent about 160
datagrams, 23 kB, a second each). With `--names` (broadcast) the last lines give every player near a stand-in and the
name he shows, read from his state as the mod reads it: `SWARM name id=1203948 "Sam 1001 · north"`. A bug mark
the server passes to a stand-in (broadcast) gives a line at once, `SWARM mark id=1001 from=1 name="Ann" mark=1048577`,
and the last line then ends `marks=N`. With `--signals` (broadcast) the first stand-in goes through a 30 s cycle of
presence flags, down for 6 s, caught by BTs for 6 s, calling out for 1.5 s, and every stand-in publishes blood 80 % and
stamina 50 % in the presence's health and stamina bytes, for the mod's `group_signals` (`../mod/README.md`, "Signals of
the players near in group play"); each change prints `SWARM signals 1001: down|caught|calling|none`.
With `--pings` (broadcast) every stand-in pings where it stands every 2 s, each ping or
like the server passes to a stand-in gives a line at once, `SWARM signal id=1001 from=4318 name="Sam 1001 · north"
kind=ping`, and a line before the last says `SWARM signals sent=N got=N`.

`--centre` is in the core's axes (metres; x, y up, z). `--session` is the core session number every pair shares
(default 1); of two players the lower id is the host unless `--role` says otherwise. `--only ID` makes the stand-ins
talk to that one player only (a game copy), which keeps a large crowd cheap: without it K players in one place run
K*(K-1) sessions. It prints one line a second, for example
`SWARM t=3 online=8/8 near=56 sessions=56 connected=56 accepted=3008`, and with `--require-connected` exits 1 unless
every player was answered and every session was connected at the end. All options: the comment at the top of
`mod/swarm.cpp`.

`--replay FILE` takes the presence log of a real game (`presence-*.jsonl`, the file `coop-partner --replay` reads).
The players keep to their circle and walk it at the recorded player's speed of the moment: they stand when he stood
and sprint when he sprinted (`--speed` is not used). Player i starts i/K of the way into the recording, and it loops.
With `--with-animation` each also sends the animation samples recorded in the file (mod lab option
`record_animation`) at their moment of the recording, to every connected session, the controls only, as the mod sends
other players; without it the stand-ins send presence only and a game shows them gliding in the walking pose it picks
from their speed. The stand-ins read the animation frames they are sent (a real game's, or each other's): once there
are any, the lines end `animation_out=N animation_in=N animation_in_bytes=N` (samples sent, frames a session's core
took, and their sizes together), and with `--replay` the last line says how far the first player walked
(`walked=8.0`).

## Linked servers

Two groups, each with a server of its own, can hand each other what their players built: once, through a file, or
continuously while both servers run. It is off unless asked for, and each direction has a filter. Built and tested
without a game (2026-11-16): no game has been handed an imported object yet. Two linked servers that run the relay can
also show each other's players ("Presence across linked servers", 2026-11-17).

### What travels, and the filters

What a server stores is what can travel: the built objects (every kind the game uploads: the kind is the one letter
in `t`), each with its builder's player id and name, its area (`q`), its last change and its like count. Players,
sessions, account keys and the like history (who liked what) never travel. Paver materials ("Roads paved together")
stay on their server; road paths, missions and cargo are not stored by the server yet ("Not done"). Only what every player here is handed travels: an
object kept for its builder or waiting for an answer does not ("Server policy"); a remnant travels with the name of
the player who built it.

A filter is `all`, `none`, or terms separated by `;`. A term that is left out does not narrow.

| Term | Passes |
|---|---|
| `types=l,rope,e` | these kinds: the letter, or a name for the letters that are known: `post` p, `charger` c, `safehouse` s, `watchtower` w, `bridge` b, `shelter` n, `rope` r, `ladder` l, `bike` v, `cairn` e, `road` o, `mushroom` x, `chiralbridge` g, `jumpstand` j, `sign` t, `zipline` z, `catapult` a |
| `owners=Ann,zygo_…` | objects of these builders, by display name or by player id (a name with `,` or `;` in it: use the id) |
| `areas=226,227` | objects in these areas (the game's area number `q`) |
| `max-age=30d` | objects changed within this time (`s`, `m`, `h`, `d`), by the taking side's clock against the builder's server's time |
| `likes=no` | the objects without their like counts (default `yes`) |
| `imported=yes` | also objects that are themselves imports (default `no`, see "No loops") |

### Where an object is from

Every world has a **server id** (16 random characters, made once, kept in the world file as `server_id`). An object
that travels carries the id of the server it was **first built on** and its id there. That pair is its identity
everywhere:

- An imported object is stored with `origin`: `server` and `id` (that pair), `via` (the server it was received
  from; the same as `server` unless it travelled onward), `name` (its builder's name over there) and `likes` (the
  count it arrived with). An object without `origin` was built here.
- **Its id here is a new one**, in the shape the game requires of every id (the kind's letter and 12 letters and
  digits; the game reads the kind from the first letter). It is computed from the origin pair, so the same object
  gets the same id on every import and on every server that takes it, also after it was forgotten and taken
  again; if that id is taken, by anything, the next one in the sequence is used. The original id is not reused
  because two servers do make the same ids: an id is computed from the builder's player id and a counter.
- Taking the same object again changes nothing; taking a newer state replaces the data, time and builder name and
  keeps the id. Likes given here stay: the count is what the origin reports plus what was given here (likes given
  here do not travel back to the origin).
- **The builder's player id is kept as it is.** A player id is computed from the account, so the same Steam account
  is the same porter on every server, and, as on one server, a player is never handed objects he built himself (his
  game has them in its save). Accounts named in the address (`/k/NAME`) are only told apart by that name: two
  different people called `/k/ann` on two linked servers count as one porter and do not see each other's objects.
- Nobody on the taking server can change or remove an imported object through the game (`updateObject` and
  `deleteObject` answer 403, also for the same account): it changes when its own server changes it.
- The builder's name is given to the game's `lookup` call with his server's display name, "Name · Home" ("Builder
  names"); his account key is not known here.

### Builder names

A game shows a builder's name from the server's `lookup` answer (`displayName`). This server's own players get their
name only. The builder of an object from a linked server gets **"Name · Home"**: his name as his server gave it, a
middle dot, and the display name of the server the object was first built on (also when it came by way of another).
Home is, in this order:

1. the name that server gives itself (`--name`), carried by every object it exports (`home`) and passed on unchanged
   by a server that gives the object onward;
2. else the name of the live link to that server here (`--link NAME`): a server without a name of its own is called
   what the group that takes from it calls it;
3. else the first eight characters of that server's id.

The whole label is at most 24 characters and 32 bytes of UTF-8, so the game's name label does not cut it. When it is
longer, the name is cut (whole characters, never half of one) and the server's name is not; a home longer than 12
characters is cut to that first. The owner's list (`players`, `owner/players`) names a builder known only from linked
servers the same way.

The travelling form: an object exported by a server with a display name has an eighth field, `home`; one without a
name exports the seven fields of before, and a document from before (no `home`) is imported as it was, its builders
named by rules 2 and 3. A server that renames itself changes the name with the next import, and nothing else. A
`coop-world` from before refuses an object with `home` (an unknown field), so a server with a name needs this
version on the taking side. The world file keeps the name (`name`) and every import's `home` (in `origin`); `origins`
prints the home of each server.

Not done: no game has shown a builder from a linked server yet, so whether the game's label shows the middle dot and
a 32-byte name in full is unknown (the limits come from the label's size, not from a live check).

### Through a file

Run these while no server has the world file open (a running server writes the whole file after every change and
would overwrite what a command did).

```
coop-world export  --data world.json --out objects.json [--filter FILTER]     default: all
coop-world import  --data world.json --in objects.json [--filter FILTER] [--prune]
coop-world origins --data world.json
coop-world forget  --data world.json --server ID
```

- `export` writes the objects built on this server that pass the filter (with `imported=yes` also its imports,
  each under its first server). A world file from before linked servers gets its server id on the first command.
- `import` adds what passes the filter and updates what it already has. The same file twice changes nothing.
  With `--prune` the file is taken as everything that server shares now: objects held from it that are not in the
  file, or no longer pass the filter, are removed. The file is checked whole first; a file that is refused (not an
  export, an object in the wrong form or over 64 KiB, an object listed twice, more than 20000 objects from one
  server, the server's own export) changes nothing.
- `origins` prints this server's id and how many objects it holds from which server.
- `forget` removes everything that was first built on, or received from, that server, and nothing else.

### A live link

```
coop-world --port 8089 ... --link NAME --link-key KEY [--link-url http://ADDRESS:PORT[/PREFIX]]
                           [--link-export FILTER] [--link-import FILTER] [--link-every SECONDS]
```

`--link NAME` starts the description of one other server (up to 16; the name is for the log) and the options after
it belong to it:

- `--link-key`: required, 8 to 64 letters, digits, `-` and `_`, the same on both servers and different for every
  link. A server does not start with a link that has no key.
- `--link-export`: what that server may take from here. Default `none`.
- `--link-import`: what is taken from it. Default `none`; needs `--link-url`.
- `--link-url`: where that server listens, with its `--prefix` if it has one; a numeric IPv4 address.
- `--link-every`: seconds between two rounds (default 5).

Objects only move because the taking side asks. A server with `--link-url` and `--link-import` asks the other one
every few seconds (`POST /link/pull`, the key in the `Authorization` header, on a connection of its own); the other
one finds the link by the key and answers with the objects that pass its `--link-export` for that link, at most 500
objects or about 1 MiB a page. The asking side keeps what passes its `--link-import` and makes what it holds from
that server equal to it: new objects appear, changed ones change, and objects that were removed there, or no longer
pass either filter, are removed here. Each direction is configured on its own; a server that only gives needs no
address of the other.

Two servers, on a LAN or VPN, each run by one group:

```
coop-world --port 8089 --bind 10.0.0.2 --data north.json --prefix NORTHSECRET \
    --link south --link-key one-key-for-this-pair --link-url http://10.0.0.3:8089/SOUTHSECRET \
    --link-export "types=ladder,rope,bridge;max-age=30d" --link-import all

coop-world --port 8089 --bind 10.0.0.3 --data south.json --prefix SOUTHSECRET \
    --link north --link-key one-key-for-this-pair --link-url http://10.0.0.2:8089/NORTHSECRET \
    --link-export "owners=Bea" --link-import "areas=226,227"
```

The southern players then find the northern ladders, ropes and bridges of the last 30 days that stand in areas 226
and 227; the northern players find everything Bea built in the south. Nothing else crosses.

What it holds to:

| Rule | Why |
|---|---|
| No link without a key; `/link/pull` does not exist (404) on a server without links, for a key that is no link's, and for a game's session token | being able to reach the port, or being a player, does not make someone a linked server |
| Both filters default to `none` | a link that is only named moves nothing |
| An answer is taken whole or not at all: every page well formed, from the same server and the same state of its world | a server that changes between two pages, or sends garbage, leaves the other as it was; the next round starts again |
| A request or an object in the wrong form is refused (unknown fields too); requests are at most 4 KiB, objects 64 KiB, pages 500 objects, 20000 objects from one server | bounded work and memory for whatever arrives |
| After a restart of either side the first round takes everything again; otherwise a round costs one small request while nothing changed, and every ten minutes everything is compared again | catch-up needs no saved cursor, and an object that grew too old for a filter goes without anything having happened to it |
| A linked server asking does not count as activity for `--idle-exit` | two servers started for a session would keep each other alive |

### No loops

- An object is never imported by the server it was first built on, by any route.
- A server never gives an object back to the server it was built on or received from.
- Imported objects are not given on at all unless the giving side's filter says `imported=yes`, and not taken
  unless the taking side's filter says `imported=yes` too. With both, an object from a third server arrives under
  its first server's identity, so the same object by two routes is still one object (the copy that came first
  stays, a newer state replaces it). An object passed on this way goes when the server it was received from no
  longer gives it; if it still arrives by another route it is back in the next round.

### What is not protected

The link key, like the prefix and the players' session tokens, travels in the clear over plain HTTP, and so do the
objects: use loopback, a LAN or a VPN. There is no TLS and no signature: a linked server is trusted to say what was
built on it and by whom (it can invent objects and builders, up to the caps; it cannot touch objects built here or
taken from another server). Player ids travel with the objects; a player id is a plain hash of the account key, so
someone who has an id can test guesses of the Steam id behind it. Whoever has the key can read everything the
export filter passes. The server connects out only to the addresses given with `--link-url`.

### Presence across linked servers (`--link-presence`)

Two linked servers that both run the relay can also show each other's broadcast players: a player of one server who
stands near a player of the other sees him (body, animation, gear, carried cases, and his name with his server's) as
he sees the players of his own server, and the other way round. It is off unless both servers ask for it on that link.
Built and tested without a game (2026-11-17), then live once the same day: two real games, each on its own server's
relay in broadcast mode, saw each other across a link on loopback, each name carrying the other's server, and the
player of a stopped server left the other game within 9 s (`../STATUS.md`, "Linked servers").

```
coop-world --port 8089 --relay-port 8090 ... --link NAME --link-key KEY --link-presence yes
           [--link-relay ADDRESS:PORT] [--link-presence-budget BYTES] [--link-presence-players N]
```

- `--link-presence yes`: exchange broadcast players with that server (default `no`). It needs `--relay-port` here, and
  `--link-presence yes` on that server's link to this one, with the same key. Objects (`--link-export`,
  `--link-import`) are independent of it.
- `--link-relay`: that server's relay (its `--bind` address and `--relay-port`), a numeric IPv4 address. One of the two
  needs the other's; the side without it learns the address from the first HELLO that carries the link's tag, so a
  server behind NAT can be that side. With it, nothing from another address is taken.
- `--link-presence-budget` (bytes a second, 2000..100000000, default 250000): the most this server sends that one,
  everything counted; a second's worth can be saved up.
- `--link-presence-players` (1..1024, default 64): the most players this server sends that one, and takes from it.

The two servers of the example above, with presence as well (the south does not need the north's relay address):

```
coop-world ... --relay-port 8090 --link south --link-key one-key-for-this-pair --link-presence yes --link-relay 10.0.0.3:8090
coop-world ... --relay-port 8090 --link north --link-key one-key-for-this-pair --link-presence yes
```

How it works:

- **Transport: UDP between the two relays, on their relay ports.** The relay already is one thread on one UDP socket
  with a clock and the broadcast mode's packing; an update is worth nothing late (a lost one is replaced 50 ms later),
  where a TCP stream would hold every later update behind a lost one. The datagrams are envelope version 3 on the
  relay's port (`presence.h`): a 32-byte header, a body and an 8-byte tag. Updates, shown state and its repair travel
  as version 2 datagrams (FRAME, SHARE, FETCH) inside, read by the same parser as the players' own.
- **Who is sent (interest, on the sending side).** Twice a second each server tells the other where its broadcast
  players stand: the 8 m cells, per area, and nothing else. A server sends a player of its own while he is within the
  other's leave distance plus 25 m of one of those cells, and goes on until 25 m more, nearest first, at most
  `--link-presence-players`. A player far from all of them, in another area or without a position is not sent at
  all, not even his name. Twice a second, and at once when it changes, it sends the list of the players it sends: id,
  area, place, state generation, game and mod build, nickname.
- **What is sent of them.** Their updates, thinned as the broadcast mode thins them for a receiver at the nearest of
  the other's cells (every update within its full distance plus 25 m, beyond that one in half its interval, animation
  within its animation distance plus 25 m, a teleport always, the pulses of left-out samples carried by the next one),
  packed into datagrams of at most 1160 bytes within the flush time; their shown state: all of it when a player starts
  to be sent, each change, and all of it again when the other side asks (FETCH, when the generation in the list is not
  the one it holds).
- **The budget.** An update of a player beyond the other's full distance is sent only while a quarter of a second's
  budget is left, less the longer that player has waited (nothing reserved once he has waited a second), so the nearest
  players keep their rate and every player sent gets about one update a second. An update that does not fit loses its
  animation first (its pulses go with the next one), then is left out.
- **On the receiving side (interest again).** A linked server's player is a player of this relay like the others:
  near this server's players by this server's own distances (placed by the list until his updates come), told by ENTER
  and LEAVE, sent in FRAMEs with the same thinning, his state handed out on ENTER, on a change and on FETCH, kept apart
  from players of another mode or build. He is never sent anything, never near another linked server's player, and
  never sent on. His stamps are taken onto this server's clock (the offset of the quickest of the last 16 HELLO round
  trips between the relays) and checked as any player's: in order, at most 2 s behind and 0.5 s ahead.
- **His id** is one of this server's: made from his id there and a key of the link's, the next one when that is taken.
  A player of this server who says HELLO with an id a linked player holds takes it; the linked player leaves and comes
  back under another with the next list. Two servers' players with the same id are therefore no problem.
- **His name is his shown state.** The receiving server adds his home: his name (from his name state, kind 1, or his
  nickname when that is no name), " · " and the name this server gave the link (`--link`), so `Bea · north`. It goes
  into his ROSTER nickname and his name state, which the mod shows over his body unchanged. The link's name is cut to
  12 bytes, then his name so that everything fits the label's 24 characters and a nickname's 32 bytes. The suffix is
  this server's: the linked server can neither change it nor leave it out.

What it holds to (`relay.cpp`, "Linked servers' presence"):

| Rule | Why |
|---|---|
| Every datagram ends in a tag (SipHash-2-4, 64 bits) under a key made from the link key; one without the link's tag changes nothing (counted as forged) | only a server with the key speaks for the link; the key never travels on this port |
| A session is taken only from a HELLO naming this side's own session, never one given up before; anything else only in the session held, naming this side's, from the address held, with a sequence not taken before (a window of 64) | a recorded datagram played again changes nothing; a server that starts again is a new session, and the old one's players leave |
| A linked server's player has an id of this server's, never one held here, and a player here takes his id back | a linked player is never shown under a local player's id, and never keeps one out |
| Updates and state from a link change only that link's players, found by their ids there | a linked server cannot touch a local player's state |
| A linked server's player keeps his own build and mode; a server that pins its build does not take another | the build and mode separation holds across servers |
| A server sends only its own players | no loops (A to B to C to A): a player is one hop from his home server |
| A player near none of the other side's cells is not sent; a sent one is near a player here only by this server's distances | interest on both sides |
| The bytes a second sent on a link stay within its budget, the nearest players first | bounded bandwidth per link |
| A player no longer in the list leaves at once; a link silent for 3 s loses all its players (LEAVE to everyone near them) | nobody stands frozen where a player was |
| At most `--link-presence-players` from a link, 4000 of its datagrams a second, every message read by a strict parser | bounded work for whatever a linked server sends |

Costs. One player near one of the other server costs the link about 2.6 kB a second each way with his animation, the
lists and the HELLOs (`presence_test.cpp`); the list costs about 54 bytes per player sent, twice a second. Thirty
walking, animating players near one player of the other server would take about 51 kB a second; on a 35 kB budget the
link sent 36.5 kB a second over 4 s, the ten nearest got 78 or more of their 80 updates each and every one of the
twenty farther ones 7 to 20. Over loopback (`test_presence.py`) thirty stand-ins on a 20000-byte link: 8, 23 and 21 kB
a second in the server's 5 s reports (a full second's worth saved up lets one window reach 1.2 times the budget), and
each of the other server's four stand-ins was shown 32 of the 33 players near him (the friends preset's `near_cap`),
the thirty linked ones counted like his own, all live. The relay stays one thread.

Changed from the design that was here before: there, one server judged each pair across the link with a second event
stream, and every core datagram of a pair crossed with both ids kept (version 1 needs them for each pair's session).
In broadcast mode a player's update crosses once whoever is near, each server judges nearness for its own players with
its own distances (the sender only chooses coarsely, by cells), and ids can be this server's, since nothing is derived
from them. Places cross only for players near the other server, not for everyone twice a second.

What is not protected: the datagrams are clear UDP, like the relay's own port (where the group's key travels in the
clear). Anyone on the path reads the places, names and state of the players sent, and the cells where the other
server's players stand; the tag stops forging and replay, not reading. The link key does travel in the clear on the
HTTP side when objects are pulled (`Authorization: Link KEY`, "What is not protected" above): whoever reads it there
can make tags too; a link for presence only never sends it. A linked server is trusted for what it says of its own
players (where they are, what they show, their builds, within the caps); it cannot reach this server's players' ids,
states or addresses. A server sends link datagrams only to `--link-relay` or to the address of a HELLO with the tag.

Not done (presence): more than two servers in one place need every pair linked (a player is shown only through the
links of his own server: in a line A, B, C the players of A and C do not see each other); pairs-mode players are not
sent (they publish nothing to copy); both servers behind NAT; IPv4 only; the sequence of one session does not wrap
(about four billion datagrams, 50 days at a thousand a second); no game has seen a linked server's player.

### World events across a link (`--link-events-export`, `--link-events-import`)

What group play shares through `…/coop/events` ("What happens to the world's enemies", "Orders taken together", the
structure levels) can cross a link too, so that two groups playing near each other see the same MULEs down, the same
camps alarmed, the same rain and replays, each other's structure levels and orders taken together. Built and tested
without a game (2026-11-21); not run with a game. Off unless asked for, on each side and in each direction.

```
coop-world ... --link NAME --link-key KEY [--link-url http://ADDRESS:PORT[/PREFIX]]
               [--link-events-export KINDS] [--link-events-import KINDS]
```

- `KINDS`: `all`, `none` (the default for both), or kinds separated by commas: `mule`, `camp`, `gazer`, `rain`,
  `replay`, `bosslife`, `level`, `order`, `unit` (each once). Anything else stops the server at start.
- `--link-events-export`: what that server may take from here. `--link-events-import`: what is taken from it; needs
  `--link-url`. Independent of the object filters and of presence; the same key.
- The taking side asks (`POST /link/events`, the key in `Authorization: Link KEY`, as `/link/pull`) every
  `--link-every` seconds and takes the other's events whole: pages of at most 250 events and 1 MiB, at most 20000, all
  from the same server and the same state of its events, or nothing (the events it held from that link stay). A link's
  key stays with the server it first answered for: another server answering under it is refused.
- The mod needs nothing new: a linked server's events come in the same answer of `GET …/coop/events` as this server's
  own, with the same fields, and its `version` moves when they change.

What it holds to (`link_events.cpp`):

| Rule | Why |
|---|---|
| `/link/events` does not exist (404) without a link, for a key that is no link's, for a game's session token, and for a link that exports no events | being able to reach the port, or being a player, does not make someone a linked server |
| A server gives only the kinds its export filter names and its own rules share now (`enemies` on for the enemy kinds, `cargo` on for orders and units; levels always), and only its own events, never ones it took from a link | each server is the authority for what its players said, and nothing goes round (A to B to C) |
| A server takes only the kinds its import filter names, and hands them to its players only while its own rules share that kind | each server keeps its own rules, also when they change after an event arrived |
| A level travels only with its structure: given only for a structure handed to everyone here that passes that link's object export filter, under the structure's first server and id; shown on the taking side only for a structure it holds from that server (or one of its own the other holds) under its own id there, that its object filters pass and that this player may be handed | a level never reveals or reaches a structure the filters keep apart, and the remapped ids line up |
| Kept apart per link, in memory only, never saved and never given on; each kept for its kind's time counted from when it was said at home (its `age`), and a repeated list does not make it younger | an event lasts as long as at home and no longer |
| A link not heard for three rounds (at least 15 s) loses its events; a full answer replaces everything held from it, so an event gone there is gone here | nothing stays that its own server no longer has |
| A record said here wins over a linked one of the same kind and key while it lasts, except an order's success over a start here and a higher level than the one said here | a linked server cannot overwrite what a player here said |
| An order's party started by a linked server's player stays his: a player here may say its success and its units, which go back over the link, but not its start or its give-up (403 `order-party`) | the party's leader is on his own server, and only he gives it up for everyone |
| A request or answer in the wrong form is refused whole (unknown fields too, numbers out of the ranges `…/coop/events` takes) | bounded work for whatever arrives |

Not done: a linked server cannot be told an event at once (it asks every `--link-every` seconds, so it shows a MULE
down up to that much later); the events are not signed (the link key, in the clear, is the only credential, as for
objects: "What is not protected").

### Pings and likes across a link (`--link-signals`)

Two servers linked with presence (above) can pass their players' pings and likes ("Pings and likes") to each other:
a player of one pings, and the players of the other near him who are shown him see the ping; a like for a player of
the other server reaches him as a real like. Built and tested without a game (2026-11-21); not run with a game.

```
coop-world ... --relay-port 8090 --link NAME --link-key KEY --link-presence yes --link-signals yes
```

- `--link-signals yes` (default `no`): needs `--link-presence yes`, and the other side's link must say yes too: a server
  sends none of its players' signals on a link that says no, and takes none from it.
- On the wire: link envelope type 7, SIGNAL (`presence.h`): the sender's id on his server, the kind, the serial, a
  like's target by his id on the receiving server, and the place.

Each server is the authority for its own players, both ways (`relay.cpp`, `linkSignal`):

| Rule | Why |
|---|---|
| The sender's server takes his signal by its own rules (from his address, its rate, a ping within 300 m of where it has him), passes it to its own players as before, and sends it on a link only while it sends him there; a like for a linked server's player only if he is near the sender and within 50 m of where this server has him | a server speaks only for its own players |
| The receiving server takes a signal only on a link whose side here says signals, only from a player of that link it holds (an id there; never a player of its own), and keeps its own rate for him (one every 500 ms, 20 a minute) | a linked server, whatever it sends with the key, cannot speak for a player here, flood the players here, or pass anything on a link this side keeps closed |
| A ping goes to the players here near him who are shown him, if its place is within 300 m of where this server has him | a ping across a link reaches whom his body reaches here, by this server's own record of him |
| A like goes only to the player of this server it names, while he is near the sender, shown him and within 50 m by this server's places, with the place this server has the sender at | a like is for a porter standing next to him here, whatever the other side wrote |
| The game is told the sender under this server's id for him and with his server's name (`Bea · north`) | the game takes it as from the body it shows |

`RelayLinkStats` counts `signalsOut` (this server's sent on the link), `signalsIn` (taken from it), `signalsRefused`
and `signalsSent` (SIGNALLED to players here), and the link's five-second report line adds them. A server from before
this takes a type 7 datagram as malformed. Bug marks do not cross a link. Fights use the separate opt-in `--link-fights` channel below.

### Not done (linked servers)

- No game has seen an imported object. Unknown until one has: whether the game accepts the remapped ids in every
  list (roads have 23-character ids in a save, the server makes 13 for every kind), which ones a game takes when
  there are more than it asks for (imports take part in the server's choice like objects built here, "Which objects
  a game is handed"), and what a game does when an object it activated is removed on the server.
- A linked server can only be asked (pull). A server behind NAT that cannot be reached can take but not give.
- No exclusion terms (`everything but ...`), no filter by position inside an area, no per-builder caps.
- A removal is seen as "no longer listed", so `import` without `--prune` never removes, and an object that leaves
  and re-enters a filter keeps its id.
- The world file is written whole after every change; with tens of thousands of imported objects that is megabytes
  per change.

## Server policy

Which of the uploads the other players are handed, and what becomes of a player's objects when he takes them back.
The rule behind it: a player's save is his own. A server cannot stop anyone building in his own world; it only
decides what it shares. Built and tested without a game (2026-11-16), except one live check: a real game (an Episode 3
save) on a server with `build=nobody`, when uploads were still refused, built a ladder, was answered 403 for its
upload, did not ask again within 15 seconds, stayed up and had no fault. Whether it then took the ladder out of the
player's own world is unknown, and a malformed answer is already known to make the game delete its upload, so an
upload is no longer refused for the policy: it is answered as any other and held (below).

For a player an object on the server is one of three: his own; another player's of this server; another player's
from a linked server (an import: nobody here changes it, this server can only drop it). Every object records its
builder: his player id and the name he had when he built it (`name` in the world file; imports keep their first
server, their id there and their builder's name, "Where an object is from").

### Presets and settings

```
coop-world --port 8089 --data world.json [--policy friends|solo|public] [--policy-set KEY=VALUE]...
coop-world policy --data world.json [--preset friends|solo|public] [--set KEY=VALUE]...
```

- `--policy` is the preset of a new world (default `friends`). A world that exists keeps its own preset; the policy
  line the server prints at the start says so when `--policy` names another.
- `--policy-set` changes one setting, on every start, and the change is saved with the world.
- `policy` prints the policy, every setting with the preset's value where it differs. With `--preset` (the whole
  preset again) or `--set` it changes it; with `--preset` it also makes a world file that does not exist yet.
- A world file from before the policy is a friends server, and every object in it is shared.

| Setting | Values | `friends` | `solo` | `public` |
|---|---|---|---|---|
| `join` | `invite`, `open` | invite | invite | open |
| `build` | `everyone`, `members`, `nobody` | everyone | everyone | members |
| `accept_offers` | `auto`, `review`, `never` | auto | auto | review |
| `limit` | objects per player, 0 for none (up to 4000) | 0 | 0 | 200 |
| `withdrawal` | `stay`, `go` | go | go | stay |
| `players` | accounts the world takes, 1 to 65536 | 65536 | 1 | 65536 |
| `offer_builds` | `yes`, `no`, `ask` | yes | yes | yes |
| `offer_old` | `yes`, `no` | no | no | no |
| `order` | `newest`, `liked` | newest | newest | liked |
| `per_builder` | objects of one builder per kind in one answer, 0 for none (up to 1000) | 0 | 0 | 3 |
| `spread` | metres, 0 for off (up to 1000) | 20 | 20 | 20 |
| `identity` | `none`, `keys` | none | none | keys |
| `near_cap` | players near one player he is shown on the relay, 0 for no cap (up to 1024) | 32 | 32 | 16 |
| `jobs` | who publishes jobs (`/coop/job*` below): `everyone`, `members`, `owner`, `nobody` | everyone | everyone | members |
| `job_actions` | the highest action tier a job may use: `message` (messages, markers), `weather` (timefall), `enemies` (MULE traps), `boss` (boss traps) | boss | boss | enemies |
| `job_saves` | actions that change a player's save (the `catcher` action's crater): `on`, `off` | off | off | off |
| `job_fallback` | the private-room Boss Battle replay as a stand-in for a boss trap (`arena`, temporary): `on`, `off` | off | off | off |
| `job_board` | job boards and ranks shown: `on`, `off` | on | on | on |
| `import` | `everyone`, `members`, `owner`, `nobody` | everyone | everyone | members |
| `import_cost` | `free`, `materials` | free | free | free |
| `chat` | `on`, `off` | on | off | off |
| `map` | `on`, `off` | on | off | off |
| `world` | `save`, `server` | save | save | server |
| `cargo` | `on`, `off` | on | off | on |
| `enemies` | `on`, `off` | on | off | on |
| `lockers` | `on`, `off` | on | off | on |
| `free_build` | `off`, `on` | off | off | off |
| `together` | `on`, `off` | on | off | on |
| `test_mode` | `off`, `on` | off | off | off |
| `footpaths` | `everyone`, `members`, `nobody`: whose walked paths the others are handed | everyone | nobody | members |
| `footpath_days` | days a walk stays before it fades, 0 for never (up to 365) | 30 | 30 | 14 |
| `stats` | `everyone`, `own` | everyone | own | own |
| `rankings` | `on`, `off` ("Rankings") | off | off | off |
| `dashboard` | `owner`, `players`, `off` ("Live web dashboard") | owner | owner | owner |
| `voice` | `off`, `on` | off | off | off |
| `board` | `on`, `off` | on | off | on |
| `contracts` | `on`, `off` | on | on | on |

- `join`: recorded and shown, nothing more yet (there are no invitations).
- `build`: whose uploads are shared. `members` are the players the owner marked (`player-set ... member=yes`); anyone
  else's upload, and with `nobody` everyone's, is **held**: answered as any other, stored for its builder and
  handed to nobody else (the log names the reason).
- `accept_offers`: what becomes of an upload its builder shares: `auto` every player is handed it, `review` it waits
  for the owner, `never` it is kept for its builder.
- `limit`: a player's uploads beyond it are held. It counts what he shares and what waits; what is kept or held for
  him, and remnants, do not count. The hard cap of 4000 objects of every kind a player stores here stays a refusal
  (403): it protects the server's memory and disk.
- `withdrawal`: what a player's withdrawal does to what he shared (below).
- `players`: how many accounts the world takes, every player who has ever joined it; a new one beyond it is refused at
  sign-in, the ones the world has still sign in. A player who left keeps his place (`remove-player` takes his objects,
  not his place). How many play at once is the relay's `--relay-players` (at most 1024). The game's page says "Any
  number of players" at the most. Solo is a friends
  server for one player: a personal archive.
- `offer_builds`, `offer_old`: what a player who has chosen nothing has chosen (below).
- `order`, `per_builder`, `spread`: which of an area's objects a game is handed when there are more than it asks for
  ("Which objects a game is handed").
- `identity`: `none`, whoever has the group's key can sign in and act as any player (friends); `keys`, players are known
  by the key their launcher made, and nobody signs in, builds or withdraws in another's name ("Identity"). A world
  file from before this setting has `none`, whatever its preset.
- `import`, `import_cost`: who may import a [collection](../docs/COLLECTIONS.md) (`owner`: a call signed with the
  owner's key), and whether what its structures carried in materials is recorded on them (`materials`; nothing is
  taken yet). A `coop-world` from before them refuses a world file that has them (unknown setting).
- `near_cap`: how many of the players near one broadcast player the relay shows him ("How many players one player
  sees"), unless the server was started with `--broadcast-near`. A world file from before it has its preset's value; a
  `coop-world` from before it refuses a world file that has it (unknown setting).
- `chat`: `on` lets the players here talk with text chat ("Text chat", below).
- `map`: `on` shows every player here to the others wherever they are ("Players on the map", below), and the pins each puts
  on his map ("Map markers shared").
- `world`: `server` makes this server's structures the only ones that stand in a player's game here ("A world that is the
  server's", below); `save` keeps what each save holds and adds the server's.
- `cargo`: `on` shares cargo a player sets down here, and the vehicles he leaves, with the others until someone takes
  them ("Cargo set down for the others", "Vehicles left for the others"); `off` leaves them in the world of whoever left
  them.
- `contracts`: `on` puts the builders a player has a strand contract with first in what his game is handed, in shared
  lockers and in lost cargo ("Strand contracts"); `off` keeps the contracts and answers as if there were none. A world
  file from before it has it on; a `coop-world` from before it refuses a world file that has it (unknown setting).
- `lockers`: `on` hands what a player leaves in a facility's shared locker to the others there ("Shared lockers");
  `off` leaves it in his own world. A `coop-world` from before it refuses a world file that has it (unknown setting).
- `free_build`: `on` makes every game that joins here through the launcher switch off the game's rules on where a structure may
  stand (`../mod/README.md`, "Free build").
- `test_mode`: `on` puts every player's game here in test mode (`../mod/README.md`, "Test mode": material crates on U,
  blood and stamina kept full), for alpha testers. The server does nothing else with it: the player's launcher reads it
  with the rules before his game starts and writes the mod's `test_mode` into the game's config. Its line in words
  (`on`): "Test mode: unlimited materials (U), stamina and blood for everyone here. For testing: the game does not play
  as it should." A world file from before it is off; a `coop-world` from before it refuses a world file that has it.
- `rankings`: `on` makes the game's own leaderboards (the Director's Cut races, the firing range, ranking orders) this
  server's: every player ranked among the players here ("Rankings", below); `off` tells the game no season is open, as
  before. A world file from before it is on; a `coop-world` from before it refuses a world file that has it.
- `stats`: whose player statistics a game is shown ("Player statistics", below): `everyone` the leaderboards with the
  others' names and totals, `own` only the player's own totals. A world file from before it shows everyone's.
  Set it with `--policy-set test_mode=on` (or `coop-world policy --set test_mode=on`, or the Server owner window).

### The players' choices

Each player has two choices on each server, kept with the world:

```
coop-world player-set --data world.json --player ID [offer_builds=yes|no|ask|default] [offer_old=yes|no|default] [member=yes|no]
coop-world offer      --data world.json --player ID (--object ID | --all) [--no]
```

- `offer_builds`: is what he builds while connected shared with the others. `yes`: shared (then as
  `accept_offers` says). `no`: stored for him and handed to nobody else, like a personal archive. `ask`: it waits
  for his answer; `offer` is his answer (yes, or `--no`: kept for him).
- `offer_old`: whether the structures of his old strand (what his save holds from before) may be offered to this
  server, a standing yes or no (default no). The server tells his game's mod what applies ("What the game is told");
  with its option `offer_strand` (on in the launcher's group play) the mod then has the game upload them
  (`../mod/README.md`, "Offering your existing strand"). The server itself cannot tell an old structure from a new one and does not enforce it: what is offered
  goes through the policy as any upload.
- `default` goes back to the server's value. A change applies to uploads from then on.

What is kept or held for its builder, or waits, is handed to him only (the game asks for his own objects by id; it
never lists them): not to anyone else, by list or by id, no likes from others, and never to a linked server.

A **held** object is not his choice but the policy's (`build` or `limit`; `review` and `players` list how many and
why). It is shared only once the policy allows it: when he is made a member, the limit is raised, or a withdrawal
makes room. Then his `offer` shares it (as `accept_offers` says), or the owner's `review --accept` does (unless he
chose `ask` and has not answered). While the reason holds, both are refused. `offer --no` makes it his own kept one.

### Review

```
coop-world review --data world.json [--accept ID | --reject ID | --accept-player ID]
```

Without an option it lists what waits, and for whom. `--accept` hands an object that waits for the owner to every
player; `--reject` keeps it for its builder (it is not removed); `--accept-player` accepts everything of one player
that waits for the owner, and every held one the policy now allows. An object that waits for its builder's answer
is not the owner's to answer. Under `ask` and `review` both, the builder's yes puts it before the owner.

### Withdrawal

```
coop-world withdraw --data world.json --player ID (--object ID | --all)
```

A player takes back what he built here (only his own, and never an import):

- `withdrawal=stay` (the public preset): what was shared stays as a **remnant**. It keeps the name its builder had
  when he built it, every other player is still handed it, and it belongs to no account: nobody changes or removes
  it through the game (403, its builder too), likes for it are counted on it and reach nobody's history, and it is
  given to linked servers with its builder's name. It is not handed back to its builder (his game has it in its
  save) and does not count for his limit.
- `withdrawal=go` (friends and solo): it is removed for everyone.
- Either way, what was never shared (kept or held for him, or waiting) is removed.

### The owner removes a player's objects

```
coop-world players       --data world.json
coop-world remove-player --data world.json --player ID
```

`players` lists every player (id, name, how many of his objects are shared, waiting, kept, remnants, from linked
servers; member; his choices, `(server)` where he chose nothing), then every builder known here only from imports
("Name · Home", "Builder names").
`remove-player` removes everything one builder has here: built here in any state, remnants, and what came from him
through linked servers (only his: the other builders of the same server stay), and the likes history for those
objects. The account stays: he can sign in and build again. An imported builder's objects come back with the next
import from a server that still gives them, unless its filter leaves them out.

Like `export` and `import`, the policy commands work on a world file while no server has it open. While the server
runs, a player's own choices, offer and withdrawal go through the launcher's API (below).

What it holds to:

| Rule | Why |
|---|---|
| What is kept, held or waits is handed to its builder only: not in a list, not by id, no likes, never to a linked server | a player's no, the policy and the owner's review are not undone by asking another way |
| An upload the policy does not let be shared (`build`, `limit`) is answered as any other and held, never refused; only the hard cap of 4000 objects refuses (403) | a player's save is his own: the server decides what it shares, not what he builds, and a game that is refused may take its structure away |
| A held object is shared only when the policy allows it at that moment; `offer` and `review` check `build` and `limit` again | neither the builder nor the owner gets round the policy by answering |
| A new account beyond `players` is refused at sign-in (403) | a solo archive stays one player's |
| An object that waits for its builder is answered by `offer` for him, one that waits for the owner by `review`; `offer` and `withdraw` take only that player's own objects built here | nobody answers for someone else, and an import changes only on its own server |
| A remnant belongs to no account and its likes reach no one | a withdrawal is final for the builder too |
| `remove-player` removes that builder's objects only | the other builders of the same linked server are not touched |
| The world file keeps the policy, the choices and every object's state; it is format 2, which a `coop-world` from before refuses | an older server would hand out what is kept and let remnants be changed |
| A `coop-world` from before `order`, `per_builder` and `spread` refuses a world file that has them (unknown setting) | it would not choose as the owner set |

### Players on the map

The policy setting `map` (`on` in the friends preset, `off` in solo and public: under public rules strangers could follow
each other across the world). A game asks with its notice token, in the header `X-Coop-Token`:

| Call | Answer |
|---|---|
| `GET …/coop/map` | `format` 1, `on`, `wait_ms` (how long to wait before asking again: 2 s, up to 30 s for a crowd), `players`: at most 128 players the relay placed in the last 5 s (with `?x=&y=` the nearest, with `&area=` only that map), each `id` (the relay id, as text), `name`, `x`, `y`, `z` (game axes, metres, z up), and `yaw` (radians) and `area` (the map the player is in) when known. While `on` is false, none. 403 for a bad token |

The relay reports each player's place about once a second, so a player who has left drops off within seconds; players of
linked servers are not listed. Under identity keys the asker's own entry is left out and his choice of who he is shown
(`everyone`, `friends`, `nobody`, "How many players one player sees") holds; elsewhere a relay id is whatever the game says,
so the game leaves itself out. That choice is about who he sees: nobody can hide from the map but through the `map` setting.
Places are not encrypted and are not kept: only the latest one of each player is held, in memory.

Tests: `map_test.cpp`; mutants `MAP_TOKEN`, `MAP_OFF`, `MAP_STALE`, `MAP_SELF`, `MAP_CHOICE`, `MAP_AREA`, `MAP_NEAREST`.

### Map markers shared

Under the same setting `map`: the pins each player has on his game's map, for the others' maps (`../mod/README.md`, "Map
markers shared"; `pins.h`). Built and tested without a game (2026-11-20). A game talks with its notice token in
`X-Coop-Token`:

| Call | Answer |
|---|---|
| `POST …/coop/pins` `{"pins":[{"x","y","z","area","group","point"},…]}` | the whole set, which replaces his last: at most 50 pins, one per `group` 0..4 and `point` 0..9, places finite within 100 km on every axis, `area` 0..65535 or left out. `format` 1 and `pins` (how many). 400 another form, 403 a bad token or `map` off, 429 more than 30 sets a minute |
| `GET …/coop/pins[?x=&y=&area=]` | `format` 1, `on`, `wait_ms` (3 s), `players`: the others' sets said in the last 60 s, each `id` (player id), `name` and `pins` (`x`, `y`, `z`, `area` when known, `group`, `point`); with `x` and `y` the nearest players first (by their nearest pin), with `area` only that map's pins (a pin without one on every map); whole sets only, at most 128 pins in all. While `on` is false, none |

A set lives in memory only (the player's save keeps his pins) and goes when his game has not said it for 60 s; a game says
it again every 20 s. Never his own; a kicked or banned player's go at once; under identity keys his choice of whom he is shown holds
(`friends`, `nobody`). Places are not encrypted. Tests: `pins_test.cpp`; mutants `PINS_TOKEN`, `PINS_OFF`, `PINS_OWN`,
`PINS_STALE`, `PINS_CHOICE`, `PINS_AREA`, `PINS_NEAREST`, `PINS_PLACE`, `PINS_RATE`, `PINS_KICK`.

### A world that is the server's

The policy setting `world`. Under `server` (the public preset) a game shows what is on this server and nothing else: the
structures its save holds, the player's own and those of other players, stay out of the world for as long as it plays here.
They are not removed, and the save keeps them. The launcher reads the setting before the game starts and gives the game this
server's id; the rest is the mod's (`../mod/README.md`, "A world that is the server's").

- **Ids.** Every object id this server makes is the type letter and 12 letters or digits, as the game needs, and the last
  four are a keyed hash of the rest, keyed with the server's id (`idtag.h`). A game tells them from any other server's without
  asking. It is a label, not a proof: the server's id is public.
- **Other ids.** Objects kept under an id they came with (an offered old structure, an object from before tags, an import from
  a linked server) do not carry the tag. `GET …/coop/world-ids`, with the notice token in `X-Coop-Token`, answers `format` 1,
  `server`, `world`, `wait_ms` (60 s) and `untagged`: those of them this player may be handed.
- **A player's own builds.** They come back to him in `findQpidObjects`, told as his collection builder's. A game whose save
  has the object does not make it twice; a game whose save lacks it (an older save, another computer) builds it as another
  player's, where told as his own it would set it to Fail. It stands there, but he cannot change or remove it from that game.
  Asked by id, the answer still names him: that is the game's question about its own object. This holds for what is kept
  or held for him alone too (`build` members, a rejected offer): it is not shared with the others, but it stands in his own
  world.

Under `save` none of this happens, and the ids are tagged all the same. Tests: `serverworld_test.cpp`; mutants
`WORLD_ID_UNTAGGED`, `COLLECTION_ID_UNTAGGED`, `WORLD_NO_HAND_BACK`, `WORLD_BACK_AS_OWN`, `WORLDIDS_TOKEN`, `WORLDIDS_ALL`,
`WORLDIDS_UNSERVED`.

### What others build, at once

A game asks `findQpidObjects` only when it loads an area, and only for some kinds ("Which objects a game is handed"), so
what another player builds while you play there would appear at your next load of the area, or never (a generator). The
mod reads instead, every few seconds, what changed:

| Call | Answer |
|---|---|
| `GET …/coop/built[?since=VERSION]` with `X-Coop-Token: TOKEN` (the notice token) | `format` 1, `version`, `full`, `wait_ms` (3 s: when to ask again), `objects`: each as `findQpidObjects` answers it (`id`, `c`, `t`, `l`, `r`, `q`, …), `removed`: ids, and `more` (a full read lists at most 2000). 403 for a bad token |

- **What is listed.** Every object another player built here that this player may be handed (the policy's sharing:
  never what is held, kept or waiting), of a kind the game's construction manager makes (posts, generators, safe houses,
  watchtowers, bridges, rain shelters, ropes, ladders, chiral bridges, jump ramps, ziplines, catapults); never his own,
  never roads, signs (those are "Signs, at once"), cairns or bikes. Imported ones too.
- **Versions.** As notices: a version of this process lists only what changed after it; anything else (the first read, a
  server started again) is a full read, and the mod compares it with what it built.
- **Removed.** An object removed after the version (taken down by its builder, withdrawn, the owner's removal, a linked
  server's prune), or no longer handed to this player (held, kept), is listed by id. The last 4096 removals are
  remembered; a version older than those reads everything again.

- **Builder and likes** (2026-11-21). Each object also carries `builder_name`, the name the game's `lookup` would give
  for its `c` (the player's name; "Name · Home" for a linked server's; "Name · collection"), and `lp`, its likes. A like
  (`sendLike` with a count above 0) changes the object's version, so every game's next read brings the new count; the
  mod puts both on its copy (`../mod/README.md`, "Builder names and likes on received structures").
- **Like history for the builder.** The like goes into the builder's history as before (never his own likes; a
  remnant's likes stay on it). A history entry's `t` is at least one more than the previous entry for that builder,
  so a second like in the same second is not hidden behind the `since` the game already read, also after the server
  starts again; `lp` and `lp2` are each refused below 0 or above 100000, not only their sum.

Tests: `built_test.cpp`; mutants `BUILT_TOKEN`, `BUILT_OWN`, `BUILT_SINCE`, `BUILT_UNSERVED`, `BUILT_GONE`;
`structure_social_test.cpp` (the name, the count after a like, the history and its cursor through a restart); mutants
`SOCIAL_NAME`, `SOCIAL_STAMP`, `SOCIAL_CURSOR`.

### Signs, at once

What built leaves out, for signs (`t`): the signs other players put up here, read by each game while it plays, so a sign
stands in the others' worlds within seconds instead of at their next load of that area (`../mod/README.md`, "Signs at once").

| Call | Answer |
|---|---|
| `GET …/coop/signs[?since=VERSION]` with `X-Coop-Token: TOKEN` (the notice token) | `format` 1, `version`, `full`, `wait_ms` (3 s), `signs`: each as `findQpidObjects` answers it (`id`, `c`, `t`, `m`, `l`, `r`, `exp`, `st` the sign's kind, `cm` its comment, …), `removed`: ids, and `more` (a full read lists at most 1000). 403 for a bad token |

- **What is listed.** Every sign another player put up here that this player may be handed (the policy's sharing, as for
  structures: never what is held, kept or waiting), never his own. Versions and removals as built (the same list of
  removed ids: a game takes down only the signs it holds under one of them).
- **Likes.** A sign's likes on this server are its comment's `lp` wherever the sign is handed (here and in `findQpidObjects`):
  the game shows the comment's likes, not the object's. A like (`sendLike`) for a sign lists it again, so the other games
  show the new count; the like reaches the builder's like history as for any object.

Tests: `signs_test.cpp`; mutants `SIGNS_TOKEN`, `SIGNS_SINCE`, `SIGNS_KINDS`, `SIGNS_OWN`, `SIGNS_UNSERVED`,
`SIGNS_LIKES_UNSHOWN`, `SIGNS_LIKE_UNLISTED`.

### What happens to the world's enemies

The policy setting `enemies` (`on` in the friends and public presets, `off` in solo). Each game runs its own MULEs and
BTs; what is shared is who is down:

| Call | Answer |
|---|---|
| `POST …/coop/events` `{"kind":"mule\|camp\|gazer\|rain\|replay\|bosslife\|level","key":N,"value":V}` with `X-Coop-Token` | `format` 1. 403 when `enemies` is off (except `level` and `supply`, below), 429 past 20000 events at once (every kind together) |
| `GET …/coop/events[?since=VERSION]` | `format` 1, `on`, `version`, `full`, `wait_ms` (2 s), `events` (others' only: `kind`, `key`, `value`) |

One entry per kind and key (the newest wins), kept an hour; rain a minute; `replay` (a boss replay started: key the
mission and fight, value the Boss Battle menu code) and `bosslife` (that fight's boss's life in permille, key the
mission, fight and part) five minutes (`../mod/groupreplay.h`). Tests: `built_test.cpp`; mutants `EVENTS_OFF`,
`EVENTS_UNLIMITED`, `EVENTS_TOKEN`, `EVENTS_OWN`, `EVENTS_FOREVER`, `EVENTS_REPLAY_HOUR`.

### Cargo set down for the others

The policy setting `cargo` (`on` in the friends and public presets, `off` in solo). The game does not tell its service
about cargo set down, so the mod does, with the notice token:

| Call | Answer |
|---|---|
| `POST …/coop/cargo` `{"op":"place","hash":N,"x":…,"y":…,"z":…,"yaw":…,"area":N}` | `format` 1, `id`: the crate's id on this server (a tagged id starting with `k`). 403 when `cargo` is off, 429 past 200 crates of one player lying here |
| `POST …/coop/cargo` `{"op":"take","id":ID}` | `format` 1; 409 when someone took it first or it is gone |
| `GET …/coop/cargo[?since=VERSION]` | `format` 1, `on`, `version`, `full`, `wait_ms` (3 s), `crates` (others' crates: `id`, `hash`, `x`, `y`, `z`, `yaw`, `area`), `removed` (ids taken since), `more` |

The first take wins. A world keeps at most 4000 crates (the oldest goes) and each for a week (a crate delivered or
destroyed far from every player is never told). The world file keeps them (`cargo`). Tests: `built_test.cpp`; mutants
`CARGO_FOREVER`, `CARGO_OFF`, `CARGO_UNLIMITED`, `CARGO_TOKEN`, `CARGO_OWN`, `CARGO_SAVE_LOST`.

### Vehicles left for the others

Under the same rule `cargo`: what a player leaves in the world lies there for the others until someone takes it. A
vehicle a player gets out of and leaves is told here by his mod (`../mod/README.md`, "Vehicles left for the others"), and
the others' mods make it in their worlds as a real vehicle of the game; whoever gets in first has it. Built and tested
without a game (2026-11-20).

| Call | Answer |
|---|---|
| `POST …/coop/vehicles` `{"op":"park","kind":1\|2,"variant":N,"paint":N,"x":…,"y":…,"z":…,"rot":[9 numbers],"area":N,"pid":N}` | `format` 1, `id`: the vehicle's id here (a tagged id starting with `y`). Kind 1 a bike, 2 a truck; variant 0..63, paint 0..4095 as the game words them; `rot` the rotation row by row; `pid` the relay id the owner's mod gave (the others' mods hide his display vehicle while the real one stands there). 403 when `cargo` is off |
| `POST …/coop/vehicles` `{"op":"take","id":ID}` | `format` 1; 409 when someone took it first, it is gone, or it is his own (he drives it back instead) |
| `POST …/coop/vehicles` `{"op":"back","id":ID}` | `format` 1: the owner drives it again, it goes from the others' worlds; 403 when it is not his, 409 when it is gone |
| `GET …/coop/vehicles[?since=VERSION]` | `format` 1, `on`, `version`, `full`, `wait_ms` (3 s), `vehicles` (others' vehicles: `id`, `kind`, `variant`, `paint`, `x`, `y`, `z`, `rot`, `area`, `pid`), `removed` (ids gone since), `more` |

The first take wins, and the server keeps who took it (in memory, with the id among the gone ones; the log names
him). One player has at most 4 vehicles lying here: a fifth takes his oldest away (a vehicle left the day before is not
driven again by the game that left it, which knows it only for one session). A world keeps at most 1000 (the oldest
goes), each a week. The world file keeps them (`vehicles`); a `coop-world` from before ignores them. Tests:
`vehicles_test.cpp`; mutants `VEHICLES_FOREVER`, `VEHICLES_OFF`, `VEHICLES_BACK_ANYONE`, `VEHICLES_TAKE_OWN`,
`VEHICLES_UNLIMITED`, `VEHICLES_TOKEN`, `VEHICLES_OWN`, `VEHICLES_SAVE_LOST`. Not protected: as for cargo, a player with
the group's key under `identity none` can act as another; `pid` is the mod's claim, used only to hide a display.

### Orders taken together

Under the same setting `cargo` (what players carry is shared), the world events carry two more kinds for the mod's
`group_orders` (`../mod/README.md`, "Orders taken together in group play"): players who stand at one terminal when one
of them takes a standard order share that run of it, a **party**, numbered by the game that took it.

| Call | Answer |
|---|---|
| `POST …/coop/events` `{"kind":"order","key":MISSION,"value":1\|2\|3,"party":P,"place":[x,y,z]}` | 1 a start (with where the porter stands), 2 a success, 3 a give-up. 400 without a party 1..2^53-1 or with another value; 403 when `cargo` is off, and for a start or give-up of a party another player started |
| `POST …/coop/events` `{"kind":"unit","key":MISSION\|UNIT<<48,"value":1,"party":P,"data":[packed,life,life]}` | a unit handed in, with what the hand-in left in its row (at most three numbers) |
| `GET …/coop/events[?since=VERSION]` | as above, and `orders` (the rule); an order or unit also lists `party`, `age` (seconds since it was said), `place`, `data` |

One entry per kind, key and party (two players who take the same order apart are two parties), the newest wins, kept a
day. Only the player who said a party's start says its start again or gives it up for everyone; anyone may say its
success or a unit (a member's give-up is not said: he leaves alone). Whole numbers in `place` and `data` come back as
integers, so a unit's packed word is exact. Who stands where is the mod's decision (it is the one that knows its porter);
the server keeps nothing of an order in the world file. Tests: `built_test.cpp` (`orders`); mutants `EVENTS_PARTY` (one
entry per order), `EVENTS_LEADER` (a member gives the party up), `EVENTS_ORDERS_RULE` (the rule ignored).

### Cargo handed over

Under the same setting `cargo`, two players standing together pass cargo by hand (`../mod/README.md`, "Handing cargo
over in group play"). Each player's cargo is in his own save, so a hand-over is two changes in two games; the server
holds it and decides each step, one at a time, so that the item leaves the giver's game once and enters the taker's
once (`handover.h`):

| Call (with `X-Coop-Token`) | Answer |
|---|---|
| `POST …/coop/handover` `{"op":"offer","ref":R,"to":RELAYID\|"","me":RELAYID,"hash":N,"x":…,"y":…,"z":…,"area":N}` | `format` 1, `id` (tagged, starting with `h`), `state` `open`. The same `ref` again: the same hand-over. 409 while he offers something else, 429 past 4 under way, 400 to himself, 403 when `cargo` is off |
| `{"op":"accept","id":ID,"me":RELAYID,"x":…,"y":…,"z":…,"area":N}` | `accepted`: the first accept wins (409 after). 403 for the giver himself, for another player than the one named in `to`, or from more than 10 m of the offer's place or another area |
| `{"op":"withdraw","id":ID}` (the giver) | the offer is gone; 409 with `state` `accepted` when the taker was first |
| `{"op":"released","id":ID}` (the giver) | his game took the item out of its load: `released`. 409 with `state` `void` when it went void first |
| `{"op":"cannot","id":ID}` (the giver) | his game no longer has the item: before an accept a withdrawal, after it `void` |
| `{"op":"received","id":ID}` (the taker) | his game has it: `done` |
| `GET …/coop/handover[?relay=RELAYID]` | `format` 1, `on`, `wait_ms` (500 while a hand-over of his is under way or one is offered to him by name, else 2000), `mine` (his offers in every state), `forme` (the open offers to him or to anyone, at most 32, and the ones he took): `id`, `state`, `hash`, `ref`, `from`, `to`, `taker`, `x`, `y`, `z`, `area`, `age` |

States: `open`, `accepted`, `released`, `done`; `withdrawn`, `expired` (nobody accepted within 60 s), `void` (accepted,
not released within 2 minutes: the giver keeps the item), `lost` (released, not received within a week). An ended one
is forgotten 10 minutes later. Every step said twice answers the same, so a game that lost an answer asks again. The
relay id is the one the game says, except under identity keys, where the server's own (made from the player's key)
counts. Places are the games' own word (the server does not check them against the relay's record). A new offer or
accept needs `cargo` on; one under way finishes when it is turned off. The world file keeps every hand-over
(`handovers`). Tests: `handover_test.cpp`; mutants `HANDOVER_TWICE`, `HANDOVER_WITHDRAW_LATE`, `HANDOVER_NOT_YOURS`,
`HANDOVER_FAR`, `HANDOVER_VOID_RELEASE`, `HANDOVER_FOREVER`, `HANDOVER_SAVE_LOST`, `HANDOVER_OFF`, `HANDOVER_TOKEN`,
`HANDOVER_OWN`, `HANDOVER_REF`.

**Loads onto another player's vehicle** (`../mod/README.md`, "Loading cargo onto another player's vehicle") are
hand-overs with a destination: the offer adds `"dest":"vehicle"` (a truck or bike) or `"dest":"cart"` (a floating
carrier) and must name the vehicle's owner in `to` (400 without). Only his game accepts, with the same `dest` (409
otherwise; a hand-over's accept on a load and a load's accept on a hand-over are refused alike), the place of his vehicle
as his game reads it (within 15 m of the offer's place and the same area, 403 farther) and `"carrier":N`, the id of his
carrier it goes onto (0: none found); the server keeps it as `onto`, and an accept said again with another carrier is
refused (409 `handover-loaded`: one case, one vehicle). Offers, reads and answers carry `dest` and `onto`; the world file
keeps both. The rule `cargo` decides new loads as it decides hand-overs. The steps after the accept are the hand-over's.
Tests: `handover_test.cpp` `loads()`; mutants `LOAD_ANYONE` (a load without its owner named), `LOAD_TWICE` (a second
carrier taken), `LOAD_FAR` (the owner's vehicle far), `LOAD_OFF` (a load past `cargo` off).

### Shared lockers

The policy setting `lockers` (`on` in the friends and public presets, `off` in solo). Unlike cargo set down, this is the
game's own online layer: a signed-in game (`../mod/README.md`, "A private online server") tells its service what its
player leaves in a facility's shared locker, and asks it what others left there, with the gateway calls below
(`../mod/game_offsets.md`, "Shared lockers through the server"; `lockers.h`). The mod adds nothing.

| Call | What the server does |
|---|---|
| `addMissions` `{"ms":[...]}` | One answer per mission, in the order sent, as `{"ms":[mission]}`: an id (`m` and 12 letters or digits), `cr` the depositor, `pr` `Available`, `rt` and `et` in ms. A **locker's** mission is kept: a supply (`mt` `Supply`) or one that starts at a place (`sid` a facility's construction id, or `dsi` a structure's place): cases left in a shared locker or a postbox. Any other (lost cargo in the open) is answered and not kept here. 400 for more than 64, a mission without `mt` and `omt`, more than 16 cases or 8 KB |
| `findMissions` `{"qids":[...],"limit","mlpp","plpp","targetIds",...}` | The other players' open locker missions at the asked places (`qids`), at most `limit` (200), per place at most `mlpp`, of those a player left of his own cargo (`omt` `Private`) at most `plpp` (a number below 1: no cap of the game's); his strand contracts' first ("Strand contracts"), then the players named in `targetIds`, then the newest. Never the asker's own (his game holds them), never one taken, never one of a depositor whose cargo is not shared now |
| `setMissionProgress` `{"cr","id","pr",...}` | For a locker mission: its depositor sets its state at any time. Another player takes it with any state but `Available` or `Ready` and has it: **the first wins**, every later taker gets 409; he may put it back (`Available`, `Ready`) and go on (`Progress`, `Success`, ...). The answer is the mission. 403 when its depositor's cargo is not shared now, 400 for a state the game does not have. Any other mission id is answered as before |
| `getOrderedMissions` | The asker's own locker missions that changed (taken, ended), newest first, with `wkr` the taker |
| `getMissionsInProgress` | The locker missions the asker took and has `Progress` |
| `deleteMissions` `{"missions":[{"cr","id"}]}` | Its depositor's own go, with the likes given for them; any other entry is left |
| `sendLike` `{"oid":MISSION,"lp","lp2",...}` | Likes for a locker mission reach its depositor (`getLikeHistory`), never from himself |

**Likes.** A player's first take gives the depositor one like at once (an automatic one, `lp2` 1, in his like history).
The taker's game may send its own likes for the take (the game has a like target for it, `TakeShared`): they reach the
depositor only beyond what that player has already given for that mission, so a take is never liked twice by the server
and the game. Which likes the game sends, if any, is unknown until a live run.

**Kept.** At most 4000 locker missions in a world (the oldest goes) and 200 of one depositor (more are answered and not
handed out). One nobody took goes after 30 days; one taken or ended stays 7 days more for its depositor's game to read.
The world file keeps them (`lockers`: who took each and the likes given). The rule `off` hands out and lets take nothing
and keeps no new deposit; a banned player's deposits are handed to nobody; `remove-player` takes his deposits away with
their likes (what he took stays taken). Linked servers do not carry them.

**Unknown until a live run** (static research only): that the game sends `addMissions` when a case is put in a shared
locker (and with which `mt`, `omt`, `sid`), that a mission handed back shows in the other game's locker, which state a
take sends, what the depositor's game does with `getOrderedMissions`, and whether a supply's counted items (`si`, which
has no JSON keys in this build) carry anything. Tests: `lockers_test.cpp`; mutants `LOCKERS_OWN`, `LOCKERS_TAKEN`,
`LOCKERS_PLACE`, `LOCKERS_PER_PLACE`, `LOCKERS_SECOND_TAKE`, `LOCKERS_LIKE_TWICE`, `LOCKERS_LIKE_SELF`,
`LOCKERS_DELETE_ANY`, `LOCKERS_FOREVER`, `LOCKERS_RULE`, `LOCKERS_SAVE_LOST`.

### Materials and repairs on shared structures

What a porter puts into a structure short of a level, and his repairs, for the mod's `group_materials`
(`../mod/README.md`, "Materials and repairs on shared structures"): one more kind of world event, `supply`, under the
rule of roads paved together (a player's entries are taken and listed while what he puts into pavers would be shared:
he offers his builds, the server takes offers without review, and he may build here; whatever stops him now stops what
he put in before), whatever `enemies` says.

| Call | Answer |
|---|---|
| `POST …/coop/events` `{"kind":"supply","key":KEY,"value":0,"data":[m0..m5,r0..r5]}` | the structure's key (its online id's hash, as for `level`), his totals: six material and six repair counts, whole numbers 0..1000000. 400 otherwise; 403 when he may not contribute; 429 past 2000 structures of one player |
| `GET …/coop/events[?since=VERSION]` | as above; a `supply` event also lists `party` (the server's number for its player, the same for every structure) and `data` |

One entry per structure and player (the party is the server's, from the player's id: nobody can change another's
entry); the newest wins. The same counts again (a game says its totals after every start and after a full answer)
keep the entry and wake nobody. Kept half a year after it was last said, and in the world file (`supply`: key, player,
time, counts). The game's own `setConstructionMaterials` (sent after a delivery or repair at the structure's menu,
`{"id","mat","rmat"}`) is still answered as an unhandled call: the mod's totals are what the server keeps. Tests:
`built_test.cpp` (`supply`); mutants `EVENTS_SUPPLY_RULE` (the paver rule ignored), `EVENTS_SUPPLY_UNLIMITED`,
`SUPPLY_SAVE_LOST`.

### Deliveries made together

Under the setting `together` (on in the friends and public presets, off in solo), a porter who completes an order with
other players near him credits them (`../mod/README.md`, "Deliveries made together in group play"; `together.h`).

| Call | Answer |
|---|---|
| `POST …/coop/together` `{"order":MISSION,"number":N,"cases":C,"premium":B,"x":X,"y":Y,"z":Z,"helpers":[RELAY-ID,...],"me":RELAY-ID}` | `credited` (`id`, `name`, `likes`) and `refused` (`id`, `why`: `self`, `not near`, `already credited`). 400 for a malformed body or more than 16 helpers, 403 without a good notice token or while `together` is off, 409 when the server does not know the porter's relay id (`together-who`) or the relay did not have him near that place in the last minute (`together-away`), 429 past 60 deliveries in an hour |
| `GET …/coop/together?me=RELAY-ID[&since=VERSION]` | `on` (the rule), `known` (his relay id), `version`, `full`, `wait_ms` (5000) and his `credits`: `id`, `from` (the porter's name), `order`, `number`, `cases`, `premium`, `likes`, `with` (the others credited for it), `age` (seconds) |

- **Who was near is the server's own record.** The relay's places of every broadcast player (World::noteSpot, about once
  a second) are kept for 90 s per relay id. A helper is credited only when one of his places of the last 60 s is within
  30 m of the place of the delivery, or within 30 m of the porter's own place at about the same time (3 s: a rider is
  beside his driver, wherever they drive). The porter himself must have been within 30 m of the place he names in the
  last minute. The client's list only names whom to look at.
- **Once.** A helper is credited once per porter and order (a retry, or the same delivery said again, credits nobody);
  never the porter himself.
- **The likes.** Each credit gives the helper one like per case (at least one, at most 10; one more for a premium
  order) from the porter, in his like history (`getLikeHistory`: type `together`, the credit's id as the object, the
  porter's player id as `uid`), once. The helper's player id is known at once under identity keys (his relay id is
  made from his key); under identity none from the first call of his game that names its relay id (`me`), so a helper
  whose game has not yet read gets the likes at his first read.
- **Kept.** Credits a week, in the world file (`together`); the places only in memory.
- **Identity.** Under `keys` the porter's relay id is his key's, whatever his game says. Under `none` a game names its
  own relay id (`me`), and nothing protects a player who acts as another there (as everywhere under `none`).

Tests: `together_test.cpp` through the HTTP surface: three helpers near (one 25 m away, one who rode beside the porter
and stopped 45 m out) credited and not the one 500 m away, the one there 70 s before, the porter or an unknown id; once;
the read and the version; the likes in the history at once or at the first read; a premium order's cap; saved and read
back; a week; the porter not there, no relay id; the token, the rule, the solo preset; the hourly limit; identity keys.
Mutants `TOGETHER_FAR`, `_TWICE`, `_RULE`, `_TOKEN`, `_SELF`, `_AWAY`, `_OTHERS`, `_FOREVER`, `_SAVE_LOST`, `_UNLIMITED`.

### Timefall wear kept in step

The durability of a shared structure as each game reads it, for the mod's `group_wear` (`../mod/README.md`, "Timefall
wear kept in step"): one more kind of world event, `wear`, under the same rule as `supply` (a player's entries are
taken and handed while what he puts into pavers would be shared), whatever `enemies` says. Not kept in the world file:
the durability lives in each save, and a game says it again while its porter is near.

| Call | Answer |
|---|---|
| `POST …/coop/events` `{"kind":"wear","key":KEY,"value":0,"data":[DURABILITY,BUILT]}` | the structure's key (its online id's hash, as for `level`), the durability his game reads (0..10000000) and 1 when he built it (else 0). 400 otherwise; 403 when he may not contribute; 429 past 256 structures of one player at once |
| `GET …/coop/events[?since=VERSION]` | as above; per structure at most one `wear` event: the one to follow (`party`, `data`) |

One entry per structure and player (the party is the server's number for the player), refreshed by every say, kept two
minutes. **Who is followed** (decided here, so every game agrees): among the entries said in the last 60 seconds, the
builder's (an entry with `BUILT` 1; the lowest party if more than one says so), else the lowest party's. That is the
builder's game while he is near the structure, else the game with the lowest player number among the players near it
(a game says only the structures within 300 m of its porter). Only that entry is handed, and never to the game it came
from, so the followed game hears nothing for that structure. Tests: `built_test.cpp` (`wear`); mutants
`EVENTS_WEAR_RULE`, `EVENTS_WEAR_DATA`, `EVENTS_WEAR_UNLIMITED`, `EVENTS_WEAR_STALE` (an old entry still followed),
`EVENTS_WEAR_BUILDER` (the builder not preferred), `EVENTS_WEAR_AUTHORITY` (every entry handed).

### Text chat

The policy setting `chat` (`on` in the friends preset, `off` in solo and public until there is more moderation than kick and
ban). A game talks with the notice token its launcher took for the player, in the header `X-Coop-Token`:

| Call | Answer |
|---|---|
| `GET …/coop/chat[?since=N]` | `format` 1, `on`, `wait_ms` (how long a game should leave between reads: 2 s, up to 10 s for a crowd), `next` (what to give as `since` next time) and `lines` (`n`, `name`, `text`), at most 50, from `since` on. Without `since`: no lines, so a game that joins sees no history |
| `POST …/coop/chat` `{"text":...}` | `format` 1 and the line's `n`. 403 `chat-off` or a bad token, 400 `chat-text`, 429 `chat-rate` |

A line is 1 to 160 characters of well-formed UTF-8 without control characters, trimmed of spaces, under the name the player
signed in with ("Porter" without one). A player says at most 5 lines in 10 s. The server keeps the last 200 lines in memory
only, not in the world file, and writes each to its event log (`--log`), so its owner can see what was said. A kicked or
banned player's token ends at once. Lines are not encrypted, and players of linked servers do not see them.

### The launcher's API

Beside the game's gateway, under the same secret prefix, for the launcher and never the game (`api.h`). The launcher
shows the policy before a player's game connects, sends his choices, lists, offers and withdraws his objects, and
sets whom he sees and his friend list (`launcher/README.md`, "A group on one server"). Built and tested without a game and without a screen (2026-11-16).

| Call | Answer |
|---|---|
| `GET …/coop/policy` | `format` 1, the world's `server` id, its display `name` (`""` for none), `preset`, `players` (`count`, `limit`), with a relay `online` (`count` of the players connected now, `names`: at most 64, without those who gave none; linked servers' players not counted) and `settings`: every setting as `key`, `value`, the preset's value (`preset`) and one line in words (`text`) |
| `GET …/coop/me?player=KEY` | that player's id, `known` (has he signed in or chosen here), `name`, `member`, `choices` (his own, `""` for none), what `applies`, and counts of his objects built here: `shared`, `waiting_you`, `waiting_owner`, `held` by reason (`build`, `member`, `limit`), `kept`, `remnants`, and `likes` (on what is still his: a remnant's are nobody's) |
| `GET …/coop/mine?player=KEY` | his objects built here: `id`, `type` and `kind` (ladder, cairn, …), `area`, `state` (`shared`, `waiting`, `held`, `kept`, `remnant`), `waiting_for` (`you` or `owner`), `held` and `held_text` (why), `likes`, `updated`. Objects that came from linked servers are not his here, whatever builder id the other server names, and are not listed |
| `POST …/coop/choices` `{"player":KEY,"offer_builds":"yes\|no\|ask\|default","offer_old":"yes\|no\|default"}` | sets his choices (one or both) and answers as `me`. A key the world does not have yet becomes a player, as a sign-in would (within `players`), so the choices are in place before his game first signs in |
| `POST …/coop/offer` `{"player":KEY,"object":ID}` or `{"player":KEY,"all":true}`, `"answer":"no"` to keep it his | as `coop-world offer` (`--no`): `offered` (or `kept`) and `me` |
| `POST …/coop/withdraw` `{"player":KEY,"object":ID}` or `{"player":KEY,"all":true}` | as `coop-world withdraw`: `remnants`, `removed` and `me` |
| `GET …/coop/contracts?player=KEY` | his strand contracts as his game made them ("Strand contracts"): `on` (the rule), `most` (30), `contracts`, each with `id`, `name` and `since` (the server's seconds). Read only: the game makes and cancels them |
| `GET …/coop/friends?player=KEY` | who he sees: `show_others` (his choice here, `""` for none: his game's own applies) and `friends`, each with `key` (his account key), `id`, `short` (a key's short form, `""` for an account that is no key), `known` and `name` |
| `POST …/coop/friends` `{"player":KEY,"add":[…],"remove":[…],"show_others":"everyone\|friends\|nobody\|default"}` (one or more of the last three) | changes them and answers as the `GET`. A friend is an account key, or the short form of a key (`a1b2 c3d4 e5f6 a7b8`), which names the one player of this world whose key begins so (403 when none does); at most 256 friends, never himself. A key the world does not have yet becomes a player, as by `choices` |
| `POST …/coop/ticket` `{"player":KEY}`, signed | identity keys: a sign-in ticket for his game, `ticket` and `expires` ("Identity") |
| `POST …/coop/relay-token` `{"player":KEY}`, signed | identity keys: a relay token, `token`, `relay_id` (made from his key) and `expires` |
| `POST …/coop/notice-token` `{"player":KEY}` | a notice token for his game's mod ("What the game is told"), `token` and `expires`; taken as a change is (signed under keys) |
| `POST …/coop/collection` `{"player":KEY,"objects":[ID,…]}` or `{"player":KEY,"near":METRES}` | a [collection](../docs/COLLECTIONS.md) of his own objects built here: `collection` (the DSK string), `count`, `left_out`, `anchor` ("Collections" below) |
| `POST …/coop/import` `{"player":KEY,"collection":TEXT,"place":"here\|original"}` | the collection's structures made as his uploads: `imported`, `ids`, the counts by state, `left_out`, `anchor`, `materials` |

The policy also carries `time` (the server's clock, so a launcher whose clock is off signs with the server's time) and
`owner` (whether the world has an owner key). `KEY` is the account key the player's game signs in with: the `NAME` of
a `/k/NAME` sign-in address (two games on one PC), else the 64-bit Steam id from the ticket, and under identity keys
`ed25519-` and his public key in hex. Answers: 200; 400 for a request in the wrong form (an unknown field, a
value that is no choice, a key that is none, a body that names neither one object nor all, or both); 403 with the
reason when the server refuses it (another player's object, an import, a remnant, an object the policy still holds,
a full world); 404 for any other path or method.

**Under identity none there is no identity.** Whoever has the group's prefix can call this API for any player: read his
choices and his objects, change his choices, offer what waits for his answer, withdraw what he built. That is exactly
what he can do already by signing in to the gateway under another player's key (`/k/NAME`, or a Steam ticket the
server does not check). Use it on friends servers only. Under identity keys every call but the policy is signed, and
a signed call acts for its signer only ("Identity").

What it holds to:

| Rule | Why |
|---|---|
| Only under the prefix, never under `/k/NAME`, and only the calls above | the game's paths and the API do not mix, and nothing answers without the group's key |
| A change is a `POST`; a `GET` (or any other method) of a change is 404 and changes nothing | a link that is opened or fetched ahead never offers or withdraws |
| A body is one JSON object with only that call's fields, all checked before anything changes | a request in the wrong form changes nothing |
| `offer` and `withdraw` name one object or `all: true`, never neither | a body that forgot the object does not take back everything |
| `member` and the policy are not in its player calls | they are the owner's: `player-set` and `policy` on the stopped server, or the owner's signed calls ("Identity") |
| A new key by `choices` or `friends` counts against `players` | a solo archive stays one player's |
| A friend list and the choice of whom he sees are his own: under keys only his key's signed call reads or sets them; they are kept with the world (`friends`, `show_others` per player) | nobody sets whom another sees or reads his friends; a restart keeps them |
| `mine` and `me` count only his objects built here; `offer` and `withdraw` take only those (the world's own checks) | nobody acts on another's objects or on an import |

Owner actions (review, remove-player, members, policy) are commands on the world file while the server is stopped, and
signed calls of the owner's key while it runs ("Identity"), which the host's launcher makes from its Server owner window
(`../launcher/README.md`, "Server owner").

### What the game is told

The game is answered as always whatever becomes of its upload, so the player would not know that his ladder is held
for him alone, kept, or waits. The mod tells him in the game's info log (`../mod/README.md`, "Strand notices"); it
learns it here, with one call of its own (`api.h`, `front.h`; built and tested without a game, 2026-11-17):

| Call | Answer |
|---|---|
| `GET …/coop/notices[?since=VERSION]` with the header `X-Coop-Token: TOKEN` | `format` 1, the world's display `name`, a `version`, `full`, `objects`: his objects built here, each `id`, `kind` (ladder, cairn, …), `state` (`shared`, `held`, `kept`, `waiting`, `remnant`) and `why` (held: `build`, `member`, `limit`; kept: `choice`, `owner`, `server`; waiting: `you`, `owner`; else `""`), and `offer_old`: what applies to his older strand here (`yes` or `no`: his choice, else the server's) |

- **What is listed.** Every one of his objects (`full` true) on a first read, or when `since` is not a version of
  this process (the server started again, or a version it never gave); else only the objects whose state changed
  after that version (`full` false). A version is the process's epoch and a stamp that counts state changes: an
  upload, a review, an offer, a held object's reason, a withdrawal that leaves a remnant. What is removed is not
  listed again. Objects from linked servers are not his here, whatever builder id they carry, and are never listed.
- **Why kept.** Every kept object records why: his choice (`offer_builds` no, or his no to an offer), the owner's
  review (`review --reject`), or a server that takes no offers (`accept_offers` never). It is saved with the world
  (`kept`); a world file from before has none (the mod then says only "kept for you").
- **The notice token** is the call's only credential, because the mod holds no key. The launcher takes it just
  before the game starts by `POST …/coop/notice-token` `{"player":KEY}` for the account the game signs in as, as any
  change: unsigned under identity none (for any player, as every call there), signed by the player's key under keys.
  It is good until its first read, at most 30 minutes; then while reads keep coming, until 15 minutes after the last;
  a new one ends the player's older one. The time of its last read reaches the world file at most every 5 minutes, so
  a token outlives a short restart of the server. Under every identity it reads, and does nothing else.

What it holds to:

| Rule | Why |
|---|---|
| A token reads its own player's objects built here only: never another player's, never an import | a notice is about what is his |
| The token is no sign-in ticket, no session, no relay token and no API key; the call changes nothing | a token seen on the path gives nothing but those states |
| Only in the header, never in the address; `GET` only | `--trace` writes addresses; a link fetched ahead reads nothing |
| Unused 30 minutes, idle 15 minutes, a new one ends the older; kept in the world file | short-lived, and the game keeps its notices across a server restart |
| Answers go on from a version of this process only; anything else gets everything | the mod compares with what it knows, so nothing is missed or told twice |

Not protected: as for the rest of the API, plain HTTP: whoever sees the traffic reads the token and, while it is
good, the states of that player's objects.

### Not built (server policy)

- Identity under `identity none` (friends and solo): anyone who has the group's prefix can sign in under any account
  key (`/k/NAME`, or a Steam ticket the server does not check), so someone else can act as a player: build under his
  name, be handed what is kept for him, and through the launcher's API change his choices or withdraw his objects.
  There these rules hold against honest mistakes, not against a player who wants to break them. `identity keys`
  (public) closes that, within what "Identity" says it does not protect.
- Screens: the launcher shows the policy and sets a player's choices, offers and withdrawals through the launcher's
  API, and the host's launcher has a Server owner window for the owner's signed calls (`../launcher/README.md`,
  "Server owner"); both built game-free and not seen on a screen. The game itself cannot ask (it does not know of
  them); the mod tells the player in the game what became of his uploads ("What the game is told").
- `join` is recorded only. `offer_old` is acted on by the player's mod, not by the server (above). `remove-player`
  does not stop anyone building again: the owner's ban does ("Kick and ban", under "Identity").
- What a game does when its upload is refused (403) after it built the structure is not known in full: live, once,
  it did not ask again and stayed up; whether it took the structure out of the player's world was not checked. The
  policy no longer refuses uploads for that reason; the hard cap still does. Unknown too: what a game does when an
  object it had is no longer handed to it (withdrawn with `go`, removed by the owner).
- A setting that changes applies to uploads from then on: nothing stored changes its state.

### Route challenges (`/coop/challenge*`)

Players publish route challenges on the server and send their finished runs; each run's track is replayed through the
mod's own checker (`../mod/route.h` `verify`) before it counts, and every challenge has a board of best times
(`challenges.h`, saved in the world file as `"challenges"`). The calls, the policy setting `challenges`
(`everyone`, `members`, `owner`, `nobody`; public: members) and the limits are in
[../docs/ROUTES.md](../docs/ROUTES.md), "On the server". Tests: `challenges_test.cpp` (6 mutants) and
`test_challenges.py` (the real server over HTTP, with formats encoded in Python).
### Jobs (`/coop/job*`)

Jobs ([../docs/jobs-design.md](../docs/jobs-design.md)): pieces of play anyone can start, run alone, as a convoy (a team,
`coop` in the format) or as a race. The server (`jobs.h`, `jobs.cpp`, saved in the world file as `"jobs"`) keeps every
published version (at most 20 a job, 500 jobs a world, 50 a player), boards by **rules digest** (renaming a job keeps
its board, moving a checkpoint starts a new one), likes, the runs (the last 1000 that ended) and their events and
tracks. It reads a job only through the mod's own core (`../mod/jobs.h`: the parser, the canonical form, the digest,
the `DSJ1-` paste string, the `DJT1-` track and the `Runner` that replays it), so a game and the server never disagree
on what a job says. A route challenge's `DSR1-` line publishes as a one-stage job; the challenges stay as they are.

Calls (under the secret prefix; bodies checked whole, an unknown field is 400):

| Call | Who | What |
|---|---|---|
| `GET jobs?sort=new\|runs\|likes\|near&x=&z=&mode=coop\|race&search=` | anyone | the list (id, version, digest, name, text, author's name, modes, team, tier, traps, length, runs, likes, the best three) and `policy` (`jobs`, `job_actions`, `job_saves`, `job_fallback`, `job_board`) |
| `GET job?id=&version=` | anyone (a removed job: its author, its runners, the owner) | `job` (the canonical document), `digest`, `paste` (`DSJ1-`), `tier`, `traps` |
| `POST job-token {"player","publish"}` | signed under keys | a **job token**: runs and likes for that player, publishing too when `publish` is true (opt-in); the notice token's lifetimes; never accepted for anything else |
| `POST job-publish {"player"?,"job"}` | job token with `publish`, or a signed call | a JSON document, a `DSR1-` line or a `DSJ1-` string; the server sets `id`, `version` and `author`; a job with the id of one of his own is its next version; one a minute; refused above `job_actions`, with a save-changing action while `job_saves` is off, with `arena` while `job_fallback` is off |
| `POST job-remove {"player"?,"id"}` | its author, or the owner signed | hidden from the list; boards and runs stay readable to their players |
| `POST job-like {"player"?,"id"}` | token or signed | one like a player and job |
| `POST job-run-start {"id","version","digest","mode","team"}` | token or signed | `run`, `server_ms`; `team` is the convoy id of a start together (`Runner::teamId`, 0 alone); members of one convoy join within 10 s and share the first one's server start; one open run a player |
| `POST job-run-event {"run","events"}` | the run's player | events `{"seq","kind","arg","ms"}` (kinds `started`, `checkpoint`, `stage`, `trigger`, `delivered`, `objective`, `breach`, `area_in`, `area_out`, `finished`, `failed`; `arg` as the convoy's JobEvent carries it); one call a second, the sequence rising, no `ms` ahead of the server's clock; answers the server's own `stamps` |
| `POST job-run-result {"run","outcome","ms","events","track"}` | the run's player, once | `finished`, `failed` or `abandoned`; a finished run carries its `DJT1-` track and is refereed (below); answers `verdict`, `place`, `likes` and for a convoy its members |
| `GET job-board?id=&digest=` | anyone | ten rows: name, ms, verdict, when, mode, the convoy's names |
| `GET job-runs` | the player (token or signed) | his runs with their events, stamps, track and a refusal's reason |

**The referee** (a finished run): (1) the track is replayed through the mod's `Runner` (`mod::jobs::verify`: the
checkpoints, the corridor with its grace, the speeds, the stages, the time limit and the rules a track shows) and the
claimed time must match it within 3 s; a suspended stretch is refused unless the job uses the allowed fallback;
(2) the server's clock: the result may not arrive sooner than the line's length at 60 m/s after the start, nor carry a
track longer than the time since; a convoy needs `team.min` members started together; (3) under identity `keys` the
relay's place of the runner (once a second, by the relay id of his key) must lie within 30 m of the track's place at
the same server time for 90 % of the samples. All three: `verified`; no relay places (identity `none`, or not on the
relay): `track-only`. A race started together then ranks by the server's own finish stamp from the common start (its
penalties added); a free start keeps the replayed time. A refusal is 403 with the reason and **ends the run** (kept in
the player's runs, never on a board). A public server's race boards rank only `verified` runs; a friends server shows
every run. Convoy finishers each get the board place and one like (saved in the game's like history, once a run).

Not stopped: a modified game that tells the relay plausible places while doing something else. Not carried over a
link. The dashboard lists the jobs with their geometry (read only). Tests: `jobs_test.cpp` (the store, tokens, policy,
runs, clocks, relay, boards, limits, persistence; 30 mutants in `test_mutants.py`) and `test_jobs.py` (the real server
over HTTP, with the digest and the track encoded in Python).
### Collections

A player's own objects built here made into a DSK string, and a DSK string made into objects of the player who imports
it, at the original place or where his game is (`collections.cpp`, `collection.h`; the whole design, the format and its
rules are in [../docs/COLLECTIONS.md](../docs/COLLECTIONS.md)). Built and tested without a game (2026-11-18).

- **Who and what.** A collection holds only the caller's own objects built here (not a remnant, not an import), 1 to
  200, named or within 1 to 2000 m of his spot. An import is refused unless the policy's `import` lets him; the string
  is checked whole first (400); the hard cap of 4000 refuses the whole import (403); the rest goes through his choices
  and the policy as uploads do (shared, held for `build` or `limit`, kept, waiting).
- **Where.** Original place: as the string says. Here: his spot, turned by his heading minus the collection's, in the
  area (`q`), cell and map of the nearest object with a place within 1.5 km (409 when there is none, or no spot from
  the last 10 minutes).
- **What a game is handed.** An imported structure closer than `spread` to one of its kind (one this import made, one
  everyone is handed, or one of his own) is left out (`too-close`). An imported structure is his on the server (his
  limit, withdrawal, `mine`, likes, the owner's review and kick, ban and removal; exported to linked servers under him),
  but every game is told another builder: his **collection builder** (`collectionBuilderId`, an id of the player-id
  form made from his, never a player's), which `lookup` names "Name · collection" (cut like "Name · Home", "Builder
  names"). Live (2026-11-18), his own game set structures handed to it as its own player's to Fail and never built them
  (`mod/game_offsets.md`, "Own objects served back"); told another builder, every game, his too, gets them as another
  player's (`curate` hands nobody what is told as his own). A kept, held or waiting import is handed to its owner only
  (`Candidate::owner`); `per_builder` and the friends-first order count it as his.
- **The spot.** The relay gives the world each player's place, and a broadcast player's facing, about once a second
  (`RelayConfig::spotted`); under identity keys a player's spot is his key's relay id, under identity none the one the
  launcher names (`relay_id`). Not saved.
- **The world file** keeps each import's source (`collection`) and, under `import_cost=materials`, what it carried
  (`cost`). A `coop-world` from before refuses the file anyway (its policy has `import`, a setting it does not know).

Unknown, for the next live run (`collection_smoke` again): whether the importer's game builds them now that it is told
the collection builder, and whether a game places a structure with a neighbour's area and cell.

## Identity

**Names under player keys (2026-11-18).** The launcher's ticket call carries the name the player chose in the launcher (`name`, printable, at most 64 bytes); the server keeps that as the player's name. The game's sign-in with the ticket brings the Steam name as `display_name`: under player keys the server ignores it, so strangers on a public server never see each other's Steam names. A launcher that sends no name leaves the player as `Porter`. Tests: `keys_test.cpp` (mutants `TICKET_NAME`, `TICKET_STEAM_NAME`).

A server whose policy says `identity keys` (the public preset) knows its players by a key of their own instead of by
the group's key, so nobody can sign in, build or withdraw in someone else's name. There are no accounts and no
passwords: every launcher makes an Ed25519 key pair (RFC 8032) once (`player.key` beside `launcher.ini`), its public
key is the player, and the secret half never leaves his PC. The Steam id is not used: the game's Steam ticket is not
read, and no player's Steam id is stored or shown (`identity.h`; the launcher's side in `../launcher/README.md`).
Built and tested without a game (2026-11-17).

- **The account** of a player with a key is `ed25519-` and his public key in 64 hex digits. Such an account is made
  only by a call signed with that key: by name (`/k/NAME`) it is refused under every policy, and an unsigned API call
  never acts for one. A new key becomes a player on its first signed call, within the `players` setting.
- **Signed calls.** Under keys every call of the launcher's API but `GET …/coop/policy` is signed. The signature
  (headers `X-Coop-Key`, `X-Coop-Time`, `X-Coop-Nonce`, `X-Coop-Signature`) covers the method, the address as sent
  (prefix and query included), the world's server id, the time, a random nonce and the SHA-512 of the body. The server
  takes a call within 300 s of its own clock (the launcher signs with the `time` of the policy it read, so its own
  clock may be off), once: the nonce is remembered until the call's time leaves the window, at most 1024 per key and
  65536 in all; when full, signed calls are refused until room comes back, never by forgetting a nonce early. A
  signed call acts for its signer only: its `player` (or `?player=`) must be the signer's account.
- **The game's sign-in.** The game makes its own HTTP calls, which cannot carry a signature. Just before the game
  starts, the launcher takes a sign-in ticket by a signed `POST …/coop/ticket` and writes
  `online_server` as `http://ADDRESS:PORT/PREFIX/t/TICKET/auth/ds` (instead of a `/k/NAME` anyone could write). The
  ticket signs in its player only, and gives the game a session as any sign-in does. It is good until its first use,
  at most 30 minutes, then for 2 minutes more (a sign-in the game asks again); a new ticket ends the player's older
  one. Every other sign-in (`/k/NAME`, a Steam ticket) is refused (403), and a gateway session made before the world
  took keys is no session (401).
- **The relay.** The launcher takes a relay token by a signed `POST …/coop/relay-token`; the mod sends it in HELLO and
  BYE where the group's key went (`relay_key`: the same 32-byte field, so the envelope is unchanged), with the relay id
  made from the key (SHA-512 of the key, 49 bits, plus 1; `player_id`), so nobody can take another's id. The relay
  takes a HELLO only with a token of that id: good until its first HELLO, at most 30 minutes, then while HELLOs keep
  coming and 5 minutes after the last; a new token ends the older one. The group's key is not taken under keys: a
  mod that sends it (an older launcher's config) is not answered, as for any wrong key.
- **The mod's read.** The mod reads its player's objects' states with a notice token the launcher took for it by a
  signed call; the read itself is not signed ("What the game is told").
- **The owner.** `--owner KEY` (the host's launcher gives its own key) makes that key the owner's; it is saved with the
  world. The owner's calls, signed with that key and with no other, under every policy:

| Call | Answer |
|---|---|
| `GET …/coop/owner/players` | every player as `coop-world players` lists them: `id`, `name`, `key` (a player's key short, `""` for an account that is no key), counts, `likes` (on what is still his), `member`, his choices |
| `GET …/coop/owner/review` | what waits or is held, as `coop-world review` lists it, with `waiting_for` (`builder` or `owner`) |
| `POST …/coop/owner/review` `{"accept":ID}`, `{"reject":ID}` or `{"accept_player":PLAYER}` | as `coop-world review --accept`, `--reject`, `--accept-player` |
| `POST …/coop/owner/remove-player` `{"player":PLAYER}` | as `coop-world remove-player` |
| `POST …/coop/owner/member` `{"player":PLAYER,"member":"yes\|no"}` | as `coop-world player-set ... member=` |
| `POST …/coop/owner/policy` `{"preset":NAME,"set":["KEY=VALUE",…]}` (one or both) | the preset and settings changed on the running server (a value that is none: 400, nothing changed); answers the policy |

An unsigned owner call is 401, one signed with another key 403, and on a world without an owner key every one is 403.

What it holds to:

| Rule | Why |
|---|---|
| Under keys only a launcher's ticket signs in; `/k/NAME` and Steam tickets are refused, and older sessions too | an address or a Steam ticket the server does not check is anyone's to write |
| An account of the key form is made and acted for only with that key's signature, under every policy | nobody takes a key's account by naming it |
| A signed call is checked whole before the API sees it: signature over method, address, server id, time, nonce and body hash | a call changed on the way, sent to another server or to another address is refused |
| Within 300 s of the server's clock, each nonce once, the nonces bounded and never forgotten early | a call cannot be replayed, and memory stays bounded |
| A signed call acts for its signer only; under keys every API call but the policy is signed | nobody changes another's choices or withdraws his objects |
| A ticket signs in its own player only, is short-lived, and a new one ends the old | a ticket is not a standing password |
| A relay token admits only the relay id made from its player's key; under keys the group's key is no token | nobody says HELLO for another player |
| The owner's calls need the owner's key | the owner's actions are his only |
| The world file keeps the owner, the tickets and the tokens; a world file from before has `identity none` | a restart keeps the players in, and an older world does not lock its players out |

**What it does not protect.** HTTP and the relay's UDP are not encrypted. Whoever can see the traffic between a
player and the server (on the same network, or on the path) can read a sign-in ticket, a game's session token or a
relay token and use it within its lifetime: sign in once with the ticket in its first 30 minutes or within 2 minutes
of its use, use the session token as long as the session lasts (sessions do not expire), or take over the relay id
with the token after its player stopped saying HELLO (while he plays, his id is in use). He also reads everything the
calls carry. Signed calls cannot be replayed or changed, but their contents are not secret. So use a LAN or a VPN, as
for the group's key; encryption is a later step. Not protected either: a player's key file on his PC (whoever copies
it is him), a flood of signed calls from many new keys (it fills the nonce memory and the world's players; there is no
rate limit per key, only per address: "Limits per address"), and the owner trusting a linked server ("Linked servers").

### Kick and ban

The owner ends a player's play on the running server (signed calls of the owner's key, as the other owner calls):

| Call | Answer |
|---|---|
| `POST …/coop/owner/kick` `{"player":PLAYER}` | his game's session, sign-in ticket, relay token and notice token end at once (`ended`: how many); under identity keys the relay takes him off at its next tick (a LEAVE for everyone near) |
| `POST …/coop/owner/ban` `{"player":PLAYER,"ban":"yes\|no"}` | yes: a kick, and while it holds he gets no sign-in (403, by ticket or by name), no ticket, relay token or notice token, and no launcher call but reading the rules (403); no: lifted. Answers the players, each with `banned` |

On a stopped server: `coop-world player-set --data world.json --player ID banned=yes|no`. A ban is kept in the world
file (`banned` on the player); a `coop-world` from before ignores it and drops it at its next save. It follows the
account: under identity keys a key (someone banned can make a new key and join again while he has the group's key:
change the key, `../deploy/vps/README.md`); under identity none the account name or Steam id, and the relay, which
takes the group's key from anyone, does not know him there.

Tests: `ban_test.cpp` (only the owner kicks or bans; a kick ends all four and nobody else's, and he can come back; a
ban refuses every pass, sign-in and launcher call but the rules, is saved, and is lifted; identity none by name) and
`keys_test.cpp` (the relay takes a kicked player off at once). Mutants: `BAN_PASS`, `BAN_SIGN_IN`, `BAN_SAVE_LOST`,
`BAN_KEEP_SESSION`, `BAN_KEEP_PASSES`, `BAN_API`, `BAN_RELAY_KEEP`, `RELAY_EVICT`.

### Administration over SSH

A server whose owner is not at a launcher on the same PC (a rented machine) is administered on the machine itself:

```
coop-world keygen --out owner.key                     a key pair; prints its public half (for --owner); never overwrites
coop-world pubkey --key owner.key                     the public half again
coop-world call --key owner.key --port 8089 [--prefix SECRET] GET|POST CALL [BODY]
```

`call` makes one signed call, as a launcher signs it, to the server on 127.0.0.1 only: it reads the rules for the
server's id and clock, signs `CALL` (`owner/players`, `owner/ban`, `ticket`, …) and prints the answer; exit 0 for
200, 3 for anything else. The key file is the secret half in 64 hex digits, written with mode 0600.
`../deploy/vps/coop-admin.sh` wraps it.

Not done: tickets are taken for a game that may sign in again later in a session; whether the game ever does is
unknown (the mod asks it to sign in at most five times until it is signed in, 30 s apart), and one that does after
the ticket's two minutes is refused until it is started again from the launcher. No game has signed in with a ticket
yet. The owner's calls have a launcher window (`../launcher/README.md`, "Server owner"), not seen on a screen.

## Which objects a game is handed

When a game loads an area it asks `findQpidObjects` for it with a number per kind (`o.ct`), and only for some kinds.
Live (2026-11-16, one real game, an Episode 3 save, area 226): `t` 33, `x` 3, `b` 2, `v` 4, `n` 1, `h` 5, `e` 5, and
no ladders (`l`) at all. With 40 cairns on the server in that area, on a 4 m grid, the server handed the first 5 by
id; the game activated 1 and set the other 4 to Fail (it places an object by rules of its own, and these were close
together). An object the game had activated and the server then removed stayed in the game for at least 90 s: the
game asks again only when the area loads (`mod/game_offsets.md`, "What the game does with a served object").

So the server chooses. For each kind, at most the asked number (a kind not asked gets none; a request without `ct`
gets every kind with no number), from the objects of that area that every player is handed: built here by other
players, remnants and imported ones alike. Never the asker's own (his game has them in its save), and nothing kept,
held or waiting ("Server policy"), except to its owner what he imported from a collection ("Collections"). In this
order:

0. **The builders he has a strand contract with** ("Strand contracts"; while the rule `contracts` is on): their
   objects that were handed to him there before, then their others best first (as in 2, with the skips of 3). A
   contract made since the last answer takes room from what was handed before; with no contract this step is empty.
1. **What his game was handed there before**, while it is still on the server and handed to everyone, in the order it
   was handed. A structure that was there last time is there again, so structures do not change between sessions.
   Newer or more liked ones do not push it out. It counts for the cap per builder below and is not checked for spread.
2. **The rest, best first.** `order=newest` (friends and solo): the last changed first. `order=liked` (public): a
   friend's objects first, then the most liked, then the newest. A friend is a builder on the asker's friend list
   (`…/coop/friends`, "The launcher's API"). The same time, likes and friendship: by id.
3. Skipped on the way: an object of a builder who already has `per_builder` of that kind in this answer (0: no cap;
   public 3), so one player does not fill an area while others have built there; and an object closer than `spread`
   metres (straight line, at the position `l / 10^exp` the game reads) to one of its kind already in this answer, so
   the game is handed objects it can place rather than ones it fails (0: off). An object without a position is never
   too close. A skipped object is not handed in that answer, even when nothing else is left.

Measured (2026-11-17, one real game, an Episode 3 save, area 226, where the game asks for 5 cairns; `coop-world` on
loopback, a second player serving cairns on a grid, the game's own lists read from the process):

| Cairns on the server | Handed | Activated | Fail |
|---|---|---|---|
| 40 on a 4 m grid (the server's `spread` 8) | 5 | 1 | 4 |
| 3 on a 4 m grid | 1 (the server's spread left out the others) | | |
| 5, 20 m apart | 5 | 4 | 1 |
| 5, 40 m apart | | 4 | 1 |

So the game fails cairns closer than somewhere between 8 and 20 m to each other, and `spread` is 20 m in every preset.
One of five failed at 20 m and at 40 m alike; why is unknown (the ground there, or the save's own cairns, are
candidates). Only cairns were measured; whether other kinds keep the same distance is unknown. A world file saved
before keeps the value it was saved with (8): `coop-world policy --set spread=20` changes it.

What a player was handed is remembered per player and area: what the answer held, then what was remembered before and
is still there (a kind not asked this time, or the part of a kind beyond a smaller number, comes first again when it
is asked for). It is saved with the world (`picks`), at most 1000 objects per area and 128 areas per player (the areas
asked for longest ago are forgotten first). A world file without `picks` loads with nothing remembered. An object that
is removed, withdrawn with `go`, or no longer handed to everyone leaves every answer from then on; a game that has it
already is not told.

What it holds to (`curate` in `world.cpp`, a function of the asker, the area, the asked numbers, the area's objects,
what was handed before and the policy):

| Rule | Why |
|---|---|
| At most the asked number of each kind, none of a kind not asked | the game fails what it did not ask for |
| Never the asker's own, never what is kept, held or waits | his game has his own; a player's no and the policy are not undone here |
| What a game was handed in an area comes first while it is there and handed to everyone | structures do not change between sessions |
| At most `per_builder` of one builder per kind in one answer | one player does not fill an area |
| Nothing closer than `spread` to one of its kind in the same answer | the game fails objects that stand close together |
| The memory is bounded per player and area, and saved with the world | a long-running server does not grow without end, and a restart changes no answer |

Not built: choosing by distance from the player (the game does not say where he is when it asks).
Unknown: whether a game counts the objects it already has from the server against the number it asks for, and what
it does when one it was handed is no longer in the answer. Nothing of this has been run with a game yet.

## Strand contracts

A player makes a strand contract in his game with a player whose structure he liked or used, and cancels it there. The
game tells its service with its own gateway calls, and the server keeps each player's contracts and puts the builders
he has one with first in what his game is handed (`contracts.h`, the rule `contracts`).

| Call | Body | Answer |
|---|---|---|
| `setStrand` | `{"add":[ids],"del":[ids]}` (`OTGCSetStrandBody`): player ids to make a contract with and to cancel | `{}`. What it cancels goes first, then what it adds. An id is added when it is a player of this world (not banned), not his own, not already his contract, and he has fewer than 30; anything else is left out (the log counts it). 400 for any other form, or more than 64 ids |
| `getRelationships` | `{"uid":ID}` (`OTGCGetRelationshipsQuery`) | `{"strand":[{"uid","t"}],"history":[{"uid","t"}]}` (`OTGCGetRelationshipsResponse`): his contracts, oldest first, `t` when made; and the players he met, the latest first, at most 50: whose objects he liked and who liked his (the like history the server keeps), `t` the latest. Only his own: a `uid` naming another player of this world gets two empty lists; none, or one in a form the server does not know, is taken as his |

What a contract does, while `contracts` is on (all three presets):

- **Structures and signs** (`findQpidObjects`): the contracted builders' objects come before every other ("Which objects a
  game is handed", step 0), and also the players of this world that the game names in the body's `u` (`Users`), which
  the server takes as the game's own list of contracts. `per_builder` and `spread` still apply to them.
- **Shared lockers and lost cargo** (`findMissions`): their cases and lost cargo come first, before the players the game
  names in `targetIds` (whether or not the game gives a `targetRate`), then the newest.
- Nothing else: a contract is one player's choice and says nothing to the other, who is not told; likes, the like
  history and what a game uploads are as before. `off` keeps the contracts (the game reads them back) and answers as if
  there were none.

**Kept** in the world file (`contracts`: `player`, `with` each `id` and `since`); a world file without them loads with
none; one naming a player who is not in it, his own id, or the same id twice is refused. The owner's `remove-player`
takes a player's contracts away and every contract with him. Linked servers do not carry them: a builder known here only
from another server is no player here and is left out of `setStrand`.

**The launcher** reads them with `GET …/coop/contracts?player=KEY` ("The launcher's API"); its windows do not show them
yet.

**What the game does (static research, `../mod/game_offsets.md`, "Strand contracts").** The pinned build names both
calls (`otgc://gateway/e/setStrand`, `otgc://gateway/e/getRelationships`) and their message classes with the JSON keys
above. One function of its strand manager (it reads `DSNetStrandManagerConfig`) builds the `add` and `del` lists from
entries flagged to add or to cancel and sends `setStrand`, and asks `getRelationships` on a timer
(`StrandUpdateIntervalSec` of the game's network parameters); it holds at most 30 contracts. `findQpidObjects` carries
`u` and `findMissions` `targetIds`; that these are the contracts is likely, not shown.

**Unknown until a live run**: that the game's strand contract menu sends `setStrand` to this server (and with which
ids: the server's player ids, which it knows from the objects' `c`, are expected), when it asks `getRelationships` and
what it shows of `history`, whether `t` is read as seconds, and what it puts in `u` and `targetIds`. The server's
trace (`--trace`) shows all of it. Before this, the server answered `getRelationships` with two empty lists and
`setStrand` with `{}` and an `unhandled setStrand` line in the log.

Tests: `contracts_test.cpp` (twelve mutants: `CONTRACTS_DEL`, `CONTRACTS_SELF`, `CONTRACTS_UNKNOWN`, `CONTRACTS_CAP`,
`CONTRACTS_SAVE_LOST`, `CONTRACTS_REMOVE`, `CONTRACTS_CURATE`, `CONTRACTS_LOCKERS`, `CONTRACTS_LOST`, `CONTRACTS_USERS`,
`CONTRACTS_RULE`, `CONTRACTS_OTHERS_LIST`) and `test_contracts.py` (the built server over a socket, bodies in the game's
plain form, a restart, the rule set on the stopped world, `remove-player`). Built and tested without a game
(2026-11-21); not run live.

## Zipline networks across players

Ziplines keep kind `z` and the normal object upload, built stream and removal. Links are local weak handles made by
each game from the ziplines it holds; no link object or new wire type is needed. The opt-in mod option
`group_ziplines` checks and repairs those lists and sends the builder's levels through the existing `level` world
events. These levels work with the `enemies` rule off. The receiver keeps a level until its Net zipline arrives,
without raising a save's own zipline or echoing it. See `../mod/README.md`, "Zipline networks across players", for the
config and live checklist. Built and tested without a game; not run live.

`ziplines_test.cpp` runs the mod's keeper and level handling against the real strand API in process, with fake
construction lists: zipline uploads and removal, reciprocal links, levels 2 and 3, a late construction and a new
player, a gated step, and no echo. It requires no sockets. `../mod/test_ziplines_world.py` also checks the actual mod
runtime and courier through the HTTP server; it needs permission to create loopback sockets.
### Many players at once (`make swarm-test`)

`swarm.cpp` (`build/swarm-test`) is a group of stand-in players using the group-play features of one server at the
same time, in one process, without sockets: the server's own `Front` (every HTTP call as the game and the mod make
it, with the session and the notice token each player signed in for) and its broadcast `Relay` (HELLO, 20 Hz presence,
pings and targeted likes), the adapters joined as `coop-world`'s main joins them. Simulated time runs in 50 ms steps;
every ten simulated seconds each player starts a cargo cycle:

- adds a lost-cargo mission and a locker mission in one `addMissions`, offers a hand-over (and the same offer again:
  the same cargo), puts up a sign another player likes, sends a supply event;
- the next second two other players both `findMissions` and see the same cargo, then race: the winner accepts the
  hand-over and takes both missions (each twice: a retry), the rival gets 409 for each;
- then the giver releases the hand-over (twice), the winner receives it (twice) and delivers both missions (`Success`
  twice, the rival's `Success` refused);
- every other second every player reads the map, signs, events, hand-overs and lost cargo and the game's
  `getOrderedMissions` and `getMissionsInProgress`.

At the end, and again after one player has pushed every per-player cap to its edge with real requests (lost cargo,
lockers, signs and objects, supply events, live hand-overs; one beyond each cap must be refused), it asserts from the
server's state (`World::snapshot`): each handed-over item has exactly one owner and the server's record names the same
giver and taker; each lost-cargo mission was delivered once, by the winner, with exactly one 10-like reward; each locker
mission is the first taker's; no player is over a cap and no global cap is passed; every presence update, ping and
like was taken, every like reached only its target, a broadcast frame never passed 1200 bytes and no player was shown
more than the near cap. The world file is written, read back and restored three times (early, half-way, at the end)
and must give the same document. Then CPU time and memory against budgets.

```
make -C world swarm-test               # 30 players, 180 simulated seconds, seeds 713 1 2 (SWARM_SEEDS, SWARM_ARGS)
build/swarm-test --players 10 --seconds 20   # the short run inside make test
make -C world -j2 swarm-measure        # two full runs at once, budgets not enforced: for measuring again
```

A seed changes the order the players act in each step. `--players` is 3 to 128, `--seconds` a multiple of 10 up to
300, players times cycles at most 600 (so the bounded like history keeps every delivery). One 30-player run is about
39,500 HTTP calls and 120,000 relay datagrams and takes about 3 s.

Budgets (CPU time measured with `clock()` around each call; peak resident memory of the process): three times the
worst of six full runs made two at a time with `make -j2 swarm-measure` on the development PC while other workers
built (load average about 11 on 16 CPUs), 2026-11-21:

| | measured (worst) | budget |
|---|---|---|
| HTTP call, mean CPU | 41.6 us | 125 us |
| relay datagram, mean CPU | 6.34 us | 19 us |
| relay tick, mean CPU | 4.86 us | 15 us |
| peak resident memory | 61,976 KiB | 186,000 KiB |

The world file at the end is about 2.0 MB. The dearest calls in a 30-player run were `addMissions` (about 150 us, a
batch) and `createObject` and supply events (about 30 to 40 us); reads cost 4 to 20 us. Mutants: `LOCKERS_SECOND_TAKE`
(a second player takes a locker another already took) and `HANDOVER_TWICE` (a second player accepts a hand-over
already accepted) must fail the short run by its first-wins check, not by a budget (`test_mutants.py`).

Not covered: sockets and threads (the `coop-swarm` tests above do those, with fewer features), linked servers,
`identity keys` sign-in, and any game.

## Tests

Collections: `collection_test.cpp` (the DSK string and its fuzzer, under the sanitizers), `collections_test.cpp` (the
two calls, the policy, the transform, the spot), `relay_test.cpp` and `broadcast_test.cpp` (the spot the relay
reports), `test_collections.py` (the built server, stand-in games, the importer's game handed his imports as another
builder's, `lookup` naming "Name · collection"; a `MUTANT_COLLECTION_CREATOR_SELF` build must fail it). Twenty-two
mutants; the list is in `../docs/COLLECTIONS.md`, "Tests".

`make test`: the core (`world_test.cpp`), the HTTP surface without sockets (`front_test.cpp`), the built server over a
real socket (`test_server.py`), and a mutant for every protection (`test_mutants.py`): a call without a session, a
change by someone who is not the builder, an object handed back to its builder, both caps, the like range, the secret
prefix and the bearer token. An object's own id, in `world_test.cpp`: an upload with an id of the game's shape keeps it,
the same id again from the same player answers the same object (no second one), another player's id is refused and
the object stays its builder's, six ids of other shapes are refused, an upload without an id still gets a new one; the
other player is handed it under that id with the original service's accounts taken out of `mt` and `rmt` (amounts,
the builder's own entry, a player of this world and `tags` kept), the world file has neither account nor the id field,
and an object of an older world file is handed without them. Six mutants must fail it (`WORLD_ID_SHAPE`,
`WORLD_ID_AGAIN`, `WORLD_ID_TAKEN`, `WORLD_ID_KEEP`, `WORLD_STRIP_STORE`, `WORLD_STRIP_SERVE`).

Server policy: `policy_test.cpp` (the three presets and twenty-five settings that are refused, `near_cap` among them; `build` nobody and
members and the limit: uploads answered in the game's shape and held, handed to nobody else and never exported,
refused to `offer` and `review` while the reason holds and shared when it goes (a member, a higher limit, a
withdrawal), a held one whose builder is to be asked first, waiting objects that count for the limit and kept ones
that do not; one player; the builder's id and name on every object;
`offer_builds` no, ask with its answer, and the server's default; kept objects that do not use up the number a
player asks for; review, accept, reject, a whole player, never; withdrawal with stay and with go, a remnant nobody
changes and whose likes reach nobody, keeping its name after its builder renamed himself; the owner removing a
player and one of two builders from the same linked server; exports and link pages with nothing kept or waiting;
the saved world, a world file from before the policy, and eleven files that are refused). Eighteen mutants must fail
it (`POLICY_PLAYERS`, `POLICY_BUILD_NOBODY`, `POLICY_BUILD_MEMBERS`, `POLICY_LIMIT`, `POLICY_ASK`, `POLICY_REVIEW`,
`POLICY_PENDING_SERVED`, `POLICY_OFFER_NO_SERVED`, `POLICY_REMNANT_CHANGE`, `POLICY_REMNANT_LIKES`, `POLICY_PLAYER_ANY`,
`POLICY_WITHDRAW_STAY_REMOVES`, `POLICY_WITHDRAW_GO_KEEPS`, `POLICY_REMOVE_PLAYER_OTHERS`, `POLICY_EXPORT_PENDING`,
`POLICY_SAVE_LOST`, `POLICY_HELD_SERVED`, `POLICY_HELD_RELEASE`). `test_server.py` starts the built server as a
public server on loopback: an upload waits, the other player is handed nothing, by list or by id, until
`review --accept`, after a restart that keeps the preset; then `withdraw` leaves a remnant and `remove-player` takes
it; three start options are refused, and eight command lines that are refused leave the file as it was. Then a
server with `build=nobody`: the upload is answered 200 with an id of the game's shape, the other player is handed
nothing, `offer` is refused while nobody builds, and after `policy --set build=everyone` and `offer --all` the other
player finds it.

Which objects a game is handed: `curate_test.cpp` (the asked number of each kind for none, one, three and more than
there are, a kind not asked, a negative number, no numbers at all; the asker's own, a kept one and another area left
out; newest first, likes then newest, a friend first, and no friend first with `newest`; a builder capped at three
while another builder fills the rest, and no cap; 40 cairns on a 4 m grid of which two are handed, 20 m apart at least
(twelve with `spread=8`), three on a 4 m grid of which one, five 20 m apart all five, `spread=0`, exactly 20 m, another kind beside one, objects without a position; the same objects again
after newer and more liked ones came, one removed and one no longer shared replaced, fewer asked and a kind not asked
still remembered, an id twice, 1050 objects with 1000 remembered; then through the server's calls: the same answer
again, an object too close to a chosen one, a removed one replaced, the picks saved and the same answer from a
restored world after a newer object came, a world file without picks, five that are refused, 148 areas of which the
last 128 are kept). Nine mutants must fail it (`CURATE_OWN`, `CURATE_UNSHARED`, `CURATE_ORDER`, `CURATE_COUNTS`,
`CURATE_UNSTABLE`, `CURATE_BUILDER_CAP`, `CURATE_SPREAD`, `CURATE_SAVE_LOST`, `CURATE_UNBOUNDED`). `test_server.py`
builds 16 cairns on a 4 m grid and, a second later, two far away on a server on loopback: asked for three, the other
player gets the two newer ones and one of the grid, at least 20 m apart; two newer ones still do not change his
answer, nor does a restart (the picks are in the world file); after one of the three is removed the other two stay and
the newest takes its place.
Roads paved together: `highway_test.cpp` (two players' contributions added up per paver and resource for a third,
the most first among the contributors; each player's own apart from `n`; a total that grows; only the asked pavers and
resources; fifteen bodies of `devoteHighwayResources` and seven of `getHighwayResources` refused with nothing changed,
one of them with a good entry before the bad one; a call without a session; 1024 pairs of paver and resource and the
next one refused while an old one still grows, and a total capped at 10^9; under offer_builds no and ask, his yes over
the server's no, accept_offers review and never, build nobody and members (no member, member), and his no and yes
again for what he put in before; likes to two contributors counted, to himself, to a player who put nothing in, to an
unknown id and to a player whose contributions are not shared dropped, and seven like bodies refused; one object
withdrawn leaving his contributions and everything withdrawn taking them and their likes, under go and stay;
remove-player; the saved world, a world file from before, and fourteen that are refused; the kind names `sign`,
`zipline`, `catapult`). Twelve mutants must fail it (`HIGHWAY_OWN`, `HIGHWAY_ASKED`, `HIGHWAY_RANGE`, `HIGHWAY_WHOLE`,
`HIGHWAY_KEYS`, `HIGHWAY_CHOICE`, `HIGHWAY_REVIEW`, `HIGHWAY_BUILD`, `HIGHWAY_LIKES`, `HIGHWAY_WITHDRAW`,
`HIGHWAY_REMOVE`, `HIGHWAY_SAVE_LOST`). `test_server.py` on loopback: Ann's two deliveries (in the game's wrapped body)
reach Bob as one total with Ann as contributor, a bad resource refused, Bob's like reaching Ann's `ul`, the world file
and a restart keeping them, and `remove-player` on the stopped world taking them.
The launcher's API: `api_test.cpp` through the HTTP surface (the policy in words for the three presets and a changed
setting; a key that has not signed in, made a player by its choices before its sign-in and the same player after it;
fourteen bodies and six keys that are refused and leave the world as it was; a full world; a player's objects in every
state with `waiting_for` and the reason a held one is held, his offer (yes and no), the owner's review, likes, a
withdrawal with stay and with go, another player's object, an import with his builder id, and every change refused as
a `GET`; a friend list and the choice of whom he sees set before his game signs in, read back, eleven bodies that are
refused and leave the world as it was, a short key nobody here has, too many friends, the list and the choice in a
restored world and five world files that are refused, and a friend's two older cairns handed before a stranger's two
newer ones under `order=liked`). Ten mutants must fail it (`API_METHOD`, `API_KEY`, `API_STRICT`, `API_CHOICES_MEMBER`,
`API_CHOICES_ROOM`, `API_ALL_IMPLIED`, `API_MINE_OTHERS`, `API_MINE_IMPORTS`, `FRIENDS_SAVE_LOST`,
`CURATE_FRIENDS_NONE`), and `FRONT_PREFIX` must fail it too. `test_server.py` calls it
on the built server on loopback: the policy of a public server, a player's choices before his game signs in, his
upload waiting for his answer, his offer, the other player handed nothing, a `GET` of a withdrawal refused; after the
owner's `review --accept` and a restart, his withdrawal leaves a remnant, and the world file keeps every change.

What the game is told: `notices_test.cpp` through the HTTP surface (a first read with every one of his objects, the
display name and a version; then only what changed: held for a member's server, shared after he is made a member and
the owner accepts, a remnant; nothing when nothing changed, nothing of another player's even after a change of his;
every object again for a version of another process, a later stamp or garbage; the reasons held for the limit and for
nobody, kept for his choice, his no, the owner's review and a server that takes no offers, waiting for him and for the
owner; the reason saved and two world files refused; an import with his builder id never listed; no token, a wrong
one, one in the address, a `POST`, another path: nothing; the token as a sign-in ticket, a session and a relay token:
refused; the token call's bodies in the wrong form and a full world; a new token ending the older; unused and idle
expiry, a token kept good by reads, saved, taken again after a restart within the idle time, and a world file with a
token for an unknown account refused). Ten mutants must fail it (`NOTICES_OTHERS`, `NOTICES_IMPORTS`,
`NOTICES_TOKEN_TICKET`, `NOTICES_EXPIRY`, `NOTICES_STAMP`, `NOTICES_SINCE`, `NOTICES_KEPT_WHY`, `NOTICES_EPOCH`,
`NOTICES_SAVE`, `TICKET_REPLACE`), and `NOTICES_OFFER_OLD` (what applies to his older strand in every answer: the
server's no, his yes, the server's yes with his no, and his choice set back to the server's). `keys_test.cpp`: under keys the token is taken by a signed call for the signer
only (`API_UNSIGNED` and `API_SIGNER_PLAYER` fail it too) and read unsigned. `test_server.py` on loopback: a token,
a first read, a held ladder listed with its reason and nothing of another player's, the token in the address refused
and never in `--trace`; after `player-set` and `review --accept-player` on the stopped world and a start, the ladder
listed as shared in a full answer.

Identity: `identity_test.cpp` (Ed25519 against RFC 8032's tests 1, 2, 3 and SHA(abc), every one with a bit changed
in the message, the signature or the key; the account and key forms; the relay id; a signed call taken once, changed
on the way in each part, signed by another key or for another key, outside the window, and the nonces bounded per key
and in all), seven mutants (`SIGN_NO_VERIFY`, `SIGN_REPLAY`, `SIGN_WINDOW`, `SIGN_BODY`, `SIGN_TARGET`, `SIGN_SERVER`,
`SIGN_NONCE_CAP`). `keys_test.cpp` through the HTTP surface and the relay with real players' sides: under keys no
sign-in by name, Steam ticket or a key's name; a ticket for its own player, again within the grace and not after, an
unused one that expired, a new one ending the old, another player's, a full world; a session from before keys;
unsigned calls refused and nothing changed; a player made by his first signed call; a call for another player, sent
twice, changed, for another server, out of the window, to another address; no ticket or token under none; relay
tokens for their id only, not the group's key, expiring unused and after the last HELLO, ending the older one, and
real players' sides answered or not; the owner's calls with his key, another key and none (members, review, policy
with refused values, remove-player); the saved world with owner, tickets and tokens, a world file from before keys,
and two that are refused; identity none as before with a key's account refused by name; a friend list set and read
only by its player's key (unsigned, another key), a friend added by the short form of his key, the relay ids the
world gives the relay for a key's choice and friends (and nothing under identity none), four broadcast players on a
relay as the server runs it (only the friend shown, then everyone within a `near_cap` of 1), the list in a restored
world. Fourteen mutants must fail it (`IDENTITY_NAME_SIGN_IN`, `IDENTITY_KEY_NAME`, `IDENTITY_OLD_SESSION`,
`TICKET_EXPIRY`, `TICKET_REUSE`, `TICKET_REPLACE`, `RELAY_TOKEN_ID`, `RELAY_TOKEN_GROUP_KEY`, `RELAY_TOKEN_EXPIRY`,
`RELAY_ADMIT`, `API_UNSIGNED`, `API_SIGNER_PLAYER`, `API_OWNER`, `API_FRIENDS_ANY`), and `FRIENDS_SAVE_LOST` too. The loopback test with the built server and the launcher's side is
`../launcher/test_identity.py`. The other tests run their public servers with `identity=none`.

Builder names: `names_test.cpp` (display names that are and are not one; cutting in whole characters; the label for
short and long names in letters of one, two and four bytes and for a home longer than twelve; this server's players by
name only, with and without a name; an export with `home` and one of seven fields from a server without a name; an
import named by its server, a document from before named by the link and else by the id, the server's own name over
the link's, an object passed on with its first server's name, a renamed server, a long name cut with the home kept,
the owner's list, the saved world and three world files that are refused, five records whose `home` is none and one
with another eighth field). Three mutants must fail it (`LOOKUP_HOME_MISSING`, `LOOKUP_LOCAL_SUFFIX`, `LOOKUP_CUT`).
`test_names.py` runs two built servers on loopback that take from each other, one with `--name North` and one without:
each game is told its own players by name only, a builder from the other as "Ann · North" and "Bea · south" (the
link's name), a long name cut with the home kept; the name in the policy and the world file, every import's home,
`origins`, `policy --name` on the stopped server, and five names refused at the start and one on the stopped server. `keys_test.cpp` checks the owner's
list (a key short, likes).

Linked servers: `link_test.cpp` (every filter term on the giving and on the taking side; ids of the game's shape
that differ from the original and are the same in every world; the same export twice; an id that collides with a
local one; nobody changing an import; likes kept; changed and removed objects with and without prune; forgetting
one server; the triangle of three servers with and without `imported=yes`; some thirty documents that are refused
whole, the object over 64 KiB and the 20001st object among them; the saved world; then one server asking another
through the two calls a socket would carry: both filters, new, changed and removed objects, the other side away, a
restart of either side, an object that grows too old, 1200 objects in three pages, a world that changes between
two pages, ten answers and twelve requests in the wrong form, pages bounded in bytes, and two servers that take
everything from each other and settle). `front_test.cpp` has the key: the right one, eight wrong ones, a session
token, and a server without links. Eighteen mutants must fail them (`LINK_KEEP_ID`, `LINK_DUPLICATE`,
`LINK_PASS_IMPORTED`, `LINK_ECHO`, `LINK_IMPORT_OWN`, `LINK_IMPORT_OWNER`, `LINK_FILTER_TYPE`, `LINK_FILTER_OWNER`,
`LINK_FILTER_AREA`, `LINK_FILTER_AGE`, `LINK_NO_PRUNE`, `LINK_FORGET_ANY`, `LINK_CAP`, `LINK_SIZE`, `LINK_STRICT`,
`LINK_LIKES`, `LINK_VERSION`, `FRONT_LINK_KEY`). `test_link.py` runs the built server: links that do not start (no
key, a short key, a name instead of an address, an import without an address), the four file commands on two world
files (the second import leaves the file byte for byte, six files that are refused leave it too), and three
servers on loopback: two that take from each other with filters, where objects appear, go when they are removed,
never come back to their builder's server, and are caught up after either server was away, and one with the wrong
key that gets nothing.

The relay: `relay_test.cpp` runs it with a clock of its own and a network in memory, against real player sides
(`ds::relay::Client`) and raw datagrams from addresses that are not players: enter at 150 m and leave past 200 m,
height counted, areas, no position; nothing passed on to a far player; a source that never said HELLO, the wrong key,
a second address for a known id; ten seconds of silence, BYE; the rate cap and the player cap; a HELLO that arrives
late; a restarted server and a restarted game; and 100 players on a link that loses three datagrams in ten, in a
line, all in one place and all apart, with every roster and every delivery checked. Fourteen mutants must fail it
(`RELAY_NO_TOKEN`, `RELAY_REBIND`, `RELAY_ANY_SOURCE`, `RELAY_FORWARD_FAR`, `RELAY_SOURCE_ID`, `RELAY_NO_HYSTERESIS`,
`RELAY_AREA`, `RELAY_NO_POSITION`, `RELAY_NO_TIMEOUT`, `RELAY_NO_LEAVE`, `RELAY_NO_RATE`, `RELAY_PLAYER_CAP`,
`RELAY_HELLO_STALE`, `RELAY_ROSTER_ONCE`). `test_relay.py` runs the built server on loopback UDP: a HELLO written
byte by byte in Python is answered and anything without the key is not, then swarms of stand-in players find each
other through it (8 players, 56 core sessions, all connected; two groups apart; `--only`; the wrong key), and
stand-ins replaying a small recording written by the test: three of them and two plain ones connect all 20 sessions,
the plain ones take over 60 animation frames of 140 bytes and send none, the first replaying one walks the 8 m the
recording's speed gives in six seconds, and `--with-animation` is refused without a recording that has samples.

Broadcast mode: `broadcast_test.cpp` runs the relay with real broadcast players (`ds::broadcast::Client`, each on a
clock of its own) and raw datagrams: a walking, animating player seen by one within 30 m (every update, with its
animation), one at 40 m (one in 200 ms, with animation, and every pulse shown), one at 100 m (one in 200 ms, presence
only) and one far away (nothing); a teleport inside the interval; the shown state handed out on ENTER with no FETCH,
six changes while walking with no FETCH, an older version refused, FETCH answered and limited, FETCH for a player who
is not near, a game started again on either side; a PUBLISH, STATE and FETCH naming another player, and from an
address that never said HELLO; the order and the stamp window, and the sequence wrapping; pairs players, another mod
build and another game build in one place, and a server that pins the build; FRAMEs within a 400-byte budget and the
flush time; 24 players in one place. How many one player sees: ten walking, animating players 5 to 50 m from one with
a cap of 4 (the four nearest shown, though they have the highest ids; every update and pulse of those four and no
entry, SHARE or FETCH answer of the six others; a state change of one not shown not sent; the nearest leaving and the
fifth taking his slot with his name and no FETCH; nine shown without a cap; a cap and a margin out of range refused); a
cap of 1 with one player swinging 3 m about as far as the one shown (no change in 6 s), then coming 15 m nearer (he
is shown), the other coming back to 5 m farther (no change); friends only (two friends of five near, within a cap of
3), everyone from the server's record over the HELLO's friends (a friend 100 m away first, then the nearest), nobody
(no ROSTER, entry or SHARE), the HELLO's choice again when the record is dropped, a HELLO asking for nobody; 100
walking players with a cap of 16 and without (each shown 16 or 99, no entry from a player not shown); bug marks: one
F2 of a player with one player near and shown, one near who is shown nobody and one far away (the log line with the
relay id, the name and the UTC time; a MARKED to the first only, with the name his roster gave; none back to the
sender), a second within 2 s refused, one every 2 s until 30 in the hour, one more an hour after the first, a MARK
from an address that never said HELLO and two naming another player (nothing logged, nothing sent), a far player's
mark logged and sent to nobody, and a player the keys refuse whose marks go nowhere; pings and likes: a ping to the
players near who are shown the sender only, one 400 m from him refused, a like to its player only (with the server's
place of the sender), none to a player 80 m away, one not shown the sender, one far away or unknown, the rate, and
nothing from an address that never said HELLO or naming another player. Twenty-nine mutants (with `RELAY_SPOT_YAW` and
the four `RELAY_SIGNAL_*`) must fail
it (`RELAY_BCAST_MODE`, `RELAY_BCAST_BUILD`, `RELAY_BCAST_SPOOF`, `RELAY_BCAST_ORDER`,
`RELAY_BCAST_STAMP`, `RELAY_BCAST_ANIMATION_FAR`, `RELAY_BCAST_TELEPORT`, `RELAY_BCAST_INTEREST`, `RELAY_BCAST_ROSE`,
`RELAY_BCAST_BUDGET`, `RELAY_BCAST_ENTER_STATE`, `RELAY_BCAST_STATE_OLD`, `RELAY_BCAST_FETCH_FAR`, `RELAY_NEAR_CAP`,
`RELAY_NEAR_NEAREST`, `RELAY_NEAR_HYSTERESIS`, `RELAY_NEAR_HIDDEN`, `RELAY_NEAR_FRIENDS_FIRST`, `RELAY_SHOW_FRIENDS`,
`RELAY_SHOW_NOBODY`, `RELAY_SHOW_HELLO_FIRST`, `RELAY_MARK_FAR`, `RELAY_MARK_HIDDEN`, `RELAY_MARK_RATE`,
`RELAY_MARK_ANY_SOURCE`). `test_broadcast.py` runs the built server on loopback UDP with 26 players written byte by
byte in Python: options out of range refused; 16 in a group, 8 on a ring 80 m out and 2 far away, each publishing
20 times a second; every FRAME within a 600-byte budget and from a player near, more than three entries a FRAME,
every update with its animation within 30 m, one in 200 ms and no animation beyond, a STATE handed to the 23 players
near and nobody else, an update naming another player sent nowhere, a pairs player in the group near nobody, and a
server that pins the build refusing another; then 100 `coop-swarm` stand-ins in one place on a server with
`--broadcast-near 16` and on one with 0: 1600 and 9900 pairs shown and heard, and with the cap at most 26 kB a second
to each and less than a quarter of what each receives without it.

Fights with visitors: `fight_test.cpp` runs the relay with real players' sides (`ds::broadcast::Client`) and raw
datagrams: a fight with a 50 m radius offered to the players in reach once a second, and not to one 100 m away (near
for the relay, beyond the fight), the owner, or one who sees nobody; two joining and a third refused for a cap of 2,
one refused for being out of reach, another fight id refused; a visitor offered no more; the owner's state to both
visitors and nobody else; a visitor's report to the owner only, with the visitor as source; a report repeated, from a
player who has not joined, one naming another sender, and a visitor's POST naming himself the owner: nothing anywhere;
the latest state handed at once to a visitor who joins later; the owner joining another fight refused, a visitor who
opens a fight of his own leaving his visit; a visitor 40 m beyond the radius kept and 60 m beyond it released; the
fight closed, replaced, its owner silent for 3 s while still saying HELLO, its owner's BYE and timeout; a visitor
leaving the server; a server with `fightVisitors` 0 saying Off; an owner asking for one visitor; and ten Sams: nine
visitors each with every one of 20 states and the owner with every one of their 20 reports each. Ten mutants must
fail it (`RELAY_FIGHT_REACH`, `RELAY_FIGHT_OWNER_GONE`, `RELAY_FIGHT_ONE_ROLE`, `RELAY_FIGHT_CAP`,
`RELAY_FIGHT_STATE_ANY`, `RELAY_FIGHT_UNJOINED`, `RELAY_FIGHT_SOURCE`, `RELAY_FIGHT_VISITOR_STATE`,
`RELAY_FIGHT_SILENT`, and `RELAY_BCAST_SPOOF` again). With a game's side (`../mod/fights.h`) the same server runs in
`../mod/fights_test.cpp` (in memory) and `../mod/test_fights.py` (the built server).

Presence across linked servers: `presence_test.cpp` runs two and three relays in memory, each on a clock of its own
(up to 7 s apart), linked to each other, with real players' sides (`ds::broadcast::Client`) on each: the tag's
reference vectors, every byte of a datagram changed, the replay window, a list of 300 players in 22 parts, the name
state as the mod writes it and names that are cut; Bea in the north and Carl in the south seeing each other (ids of
the other server, names with the server's name, every update with its animation, every pulse, shown where they are)
while Fay far away in the north is never sent and Dup, who has Bea's id in the south, stays himself; a player sent
while near and not once he walks away or into another area; 30 players on a 35 kB budget (the ten nearest at their
full rate, every other one now and then); the link cut (its players gone after 3 s, back when it returns), a player's
BYE (gone at once), a server that starts again, a link of which only one side knows the address; a triangle and a
line of three servers; Hal of another build sent and not near, a server that pins its build, a pairs player not sent,
gear changes, half the link's datagrams lost, a game that starts again, Gus taking back the id a linked player had; a
list played again, a forged one, one with the key from another address, a server with the wrong key. Thirteen mutants
must fail it (`LINK_PRESENCE_MAC`, `LINK_PRESENCE_REPLAY`, `LINK_PRESENCE_REMAP`, `LINK_PRESENCE_LOCAL_FIRST`,
`LINK_PRESENCE_STATE_ANY`, `LINK_PRESENCE_BUILD`, `LINK_PRESENCE_NAME`, `LINK_PRESENCE_INTEREST`, `LINK_PRESENCE_BUDGET`,
`LINK_PRESENCE_TIMEOUT`, `LINK_PRESENCE_GONE`, `LINK_PRESENCE_REEXPORT`, `LINK_PRESENCE_CLOCK`), and `RELAY_NEAR_LINKED`
(linked servers' players shown besides the cap): Bea in the north with a cap of 3, Nia of her own server 30 m away and
five southerners 5 to 25 m away, sees the three nearest southerners and nothing of the other three, and with friends
only the one southerner on her list, by his id in the south. `test_presence.py` runs
two built servers on loopback, one knowing the other's relay: eight option lines that are refused; Bea, Fay and Carl
written byte by byte (each sees the other once, under another id, as `Bea · north` and `Carl · south`, about 20
updates a second; Fay never reaches the south); the north stopped and Carl losing Bea 3 s later; a new north and
`coop-swarm --mode broadcast --names` stand-ins with the same ids on both servers, each seeing its own four and the
other's four, whose names read as the mod reads them end with ` · north` (or ` · south`); thirty stand-ins in the north
on a 20000-byte link, within it, and each of the four in the south shown 32 of his 33 (the `near_cap` of a friends
server), all live.

Across links (2026-11-21): `link_events_test.cpp` runs two worlds through their real `Front` and `EventPuller`: every
kind both ways, the filters on each side, each side's rules (also changed afterwards), a local record and a local
party leader that a link cannot overwrite, a party led on the other server (success and units only), levels under the
remapped ids and only with their structure's filter, paging taken whole, a key pinned to its server, a silent link and
repeated lists that do not make an event younger; mutants `LINK_EVENTS_EXPORT`, `LINK_EVENTS_IMPORT`,
`LINK_EVENTS_POLICY_OUT`, `LINK_EVENTS_POLICY_IN`, `LINK_EVENTS_OBJECT_OUT`, `LINK_EVENTS_OBJECT_IN`,
`LINK_EVENTS_AUTHORITY`, `LINK_EVENTS_LEADER`, `LINK_EVENTS_TIMEOUT`, `LINK_EVENTS_ATOMIC`, `LINK_EVENTS_PEER`.
`link_signals_test.cpp`, on `presence_test.cpp`'s network: a ping and likes each way with the same id on both servers,
the receiving server's checks against link datagrams forged with the key (a far ping, a player it does not hold, likes
for a player not shown, too far, far away, unknown or linked, the place it writes, its own rate), and both sides'
switch; mutants `LINK_SIGNAL_SEND_OFF`, `LINK_SIGNAL_TAKE_OFF`, `LINK_SIGNAL_SOURCE`, `LINK_SIGNAL_RATE`,
`LINK_SIGNAL_REACH`, `LINK_SIGNAL_HIDDEN`, `LINK_SIGNAL_LIKE_ANY`. `test_link_events.py` runs two built servers linked
for objects, events, presence and signals with a `coop-swarm --mode broadcast --names --pings` stand-in of the same id
on each: option lines that are refused; a ladder through the object filters and its level under the remapped id; the
event filters each way; an order started in the north whose give-up the south may not say, and a unit and success
from the south back to the north; each stand-in seeing the other with its home's name and receiving its pings; the
north restarted and its events gone from the south while the south's come back.

## Not done

- A build through the game's own menus has not been driven yet (the upload was made with `CreateConstruction` and
  its upload flag). A game only takes the kinds its area still has room for: two copies of a crowded save exchange
  no ladders. Rain shelters are made by the receiving game and taken down again.
- Positions are `px, py, pz` divided by 10 to the power `exp` (2 when missing: centimetres), in the game's x, y, z.
  The server stores and returns what the builder sent.
- Road paths (`findQpidObjects` `ro`, `createRoad`, `getRoadData`), shared lockers (missions other than lost cargo are
  kept for their owner only), rankings, profiles, relationships (wasted cargo: "Wasted cargo", not run with a game). The game's shapes for paths and missions,
  and a plan for each: `../mod/game_offsets.md`, "Roads, signs and lost cargo through the server". Lost cargo: "Lost
  cargo" above, not run with a game. Signs (`t`) are uploaded and served as objects like any other
- Road paths (`findQpidObjects` `ro`, `createRoad`, `getRoadData`), missions of lost cargo in the open, rankings,
  profiles, relationships (shared lockers: "Shared lockers"; wasted cargo: "Wasted cargo"). The game's shapes for paths and missions, and a plan for each: `../mod/game_offsets.md`,
  "Roads, signs and lost cargo through the server". Signs (`t`) are uploaded and served as objects like any other
  kind (the sign's kind in `st`, its comment answered as `cm`); no game has been handed one yet.

## Session diagnostics

The Windows server writes UTF-8 session logs to
`%LOCALAPPDATA%\DeathStrandingCoop\logs\`; Linux uses
`$XDG_STATE_HOME/DeathStrandingCoop/logs` or `~/.local/state/DeathStrandingCoop/logs`.
`--max-log-mb N` sets the startup pruning budget (5–2000, default 200).
Existing `--log` output is unchanged. Windows unhandled exceptions create a
crash marker and a small minidump. See [shared diagnostics](../common/README.md).

## Player statistics

Built and tested without a game; not run live. The server counts, for each player, what it accepts from him, and the
game shows the totals on the server page (P, `../mod/README.md`, "Players on the server page").

**The route.** `GET [/PREFIX]/coop/stats` with the mod's notice token in `X-Coop-Token` (no token, a wrong or idle one:
403; any other method: 404). The answer: `format` 1, `others` (whether other players are shown), `top` (5) and
`boards`, one a statistic in a fixed order, each with `stat` (its key), `label` (its name in words), `leaders` (the top
five: `name`, `value`, `rank`, `own`) and `me` (the asking player's line, also outside the top five, with his rank).
Banned players are left out. Nothing in it is an account key, a token, an address, a place or a Steam id: the names are
the display names players already see here.

**Who sees what.** The policy's `stats`: `everyone` (the friends preset) shows the leaderboards; `own` (the solo and
public presets) gives empty `leaders` and rank 0, so the answer says nothing about anybody else. Set it with
`coop-world policy --data world.json --set stats=own`, or through the owner's policy call.

**What is counted** (keys in `stats.h`): `orders_taken` (orders this player started for a party, `…/coop/events` kind
`order` value 1: only the one who takes it says so), `deliveries` (orders given in with success, value 2: every member
says so), `units_delivered` (kind `unit`), `structures_built` (each `createObject` accepted, also an older structure
offered from a save), `level_1` to `level_3` (kind `level`: the highest level a player reported for each structure),
`likes_given` and `likes_received` (likes on structures and pavers given here, and likes between players near each other
through the relay), `road_materials` (paver materials accepted from `devoteHighwayResources`), `cargo_set_down` and
`cargo_taken` (`…/coop/cargo`), `mules_downed` (kind `mule`), and from the relay `walked_cm`, `driven_cm` and
`played_ms`. Totals only grow: removing a structure takes nothing off. Structures imported from a linked server, and
likes they arrived with, count for nobody. Order, unit, MULE and level reports and likes between players are counted
once each (a replay marker per report); a gateway like or a material delivery the game sends again counts again, as the
gateway itself counts it.

**Travel and time.** Taken from the broadcast relay's presence samples, under `identity=keys` only (that is what binds a
relay id to an account; a display name is never used to guess). With `player_stats` the mod sends its presence to the
relay twice a second while nobody is near too (no animation), so a player alone is counted. A step counts when it
follows the last within five seconds, in the same area, with neither in a private room nor a teleport, and not between
foot and vehicle; on foot at most 15 m/s, driving at most 100 m/s, or the step is dropped. `played_ms` is the time
between counted samples: time in the world with the relay, not menus, disconnections or private rooms. Where a player
was is never kept: the last sample is in memory only, so a restart starts a new journey.

**Storage.** Sixteen counters a player (players are bounded by `MaxAccounts`), each stopping at 10^12, and at most 256
replay markers a player (the oldest goes first, so a report replayed after its marker went counts again). Both are saved
in the player's `stats` in the world file; a counter or marker out of range refuses the file. A world file from before
has none: every total starts at zero, so totals are what this server saw, not a save's whole history. Statistics are not
exported to linked servers.

Tests: `stats_test.cpp` (counters, replay markers, saturation, travel, the route, privacy, saving), `broadcast_test.cpp`
(the relay's presence and like hooks) and `../core/tests/broadcast.cpp` (presence alone); mutants `STATS_TOKEN`, `STATS_PRIVACY`,
`STATS_REPLAY`, `STATS_SATURATE`, `STATS_TRAVEL_GAP`, `STATS_TELEPORT`, `STATS_SAVE`, `STATS_RELAY_HOOK`, `STATS_RELAY_LIKE`,
`BCAST_STATS_ALONE`. Unknown: whether the presence flags for a vehicle and a private room are set as `stats.cpp` reads
them in every case, so the walked and driven totals were never compared with what a porter did.

## Rankings


Off by default in every preset (2026-11-22): with rankings on, a live run of two games crashed one of them in the game's
own reader for gateway answers (ds.exe+0x19e6000, a value after the outermost object closed) once after the medals
fix; until a live run with `rankings on` passes, a server turns them on only on purpose (`--policy-set rankings=on`).
The game's own leaderboards (the Director's Cut ranking orders, the races and the firing range) go to this server, and
each player is ranked among its players. Built and tested without a game (2026-11-21); **not run live**. The calls and
their shapes are read from the executable (`../mod/game_offsets.md`, "Rankings: the Director's Cut leaderboards").
The store is `rankings.h`, saved in the world file as `"rankings"`.

| Call | Answer |
|---|---|
| `getRankingSchedules {"rn":4,"ct":T}` | four seasons `{"bi","s","e"}` (seconds), the second the current: season 1, 2020-01-01 to 2100-01-01, so every board is always open |
| `putRankingRecords`, `updateRankingRecords {"recs":[...]}` | each record (`mid` order, `d` difficulty, `c` category, `s` score, `tc`/`cc` tries and clears, `f` flags) kept as the player's best on its board (one board per order and difficulty; a higher score is better, as the game itself keeps them); answered with his record on each board named, ranked |
| `getPlayerRankingRecords` | every record of his, ranked |
| `getLatestRank {"mid":N}` | his records of that order, ranked (the game takes only `r` and `dr` from it); none when he has no score there |
| `deletePlayerRankingRecords {"sid":N}` | his records of that season go |

**The rank.** On each board the players are ordered by score, the earlier first on a tie; banned players do not count.
A player's `dr` is his place as a percentage, the players before him per hundred plus one (the best is always 1, the
second of two 51); `r` is the reward tier of the game's `DSRankingRankRewards` it falls in: 0 for the top 1 %, then 10,
30, 50, 60, 70, 80, 90, 95, 100 % (0..9); 12 when he has no score there. Rewards (`rw.ms`, medals) are always ten zeros:
the game reads ten medals from every records answer without checking the list's length (`0x3459890`, the array's data at
+0x10; `../mod/game_offsets.md` "Rankings"), and an empty list crashed both games in a live run (2026-11-22).

**The boards with names.** `GET [/PREFIX]/coop/rankings` with the mod's notice token in `X-Coop-Token` (no token, a wrong
or idle one: 403) answers `on` and the boards the player has a score on (`?all=1`: every board, under `stats=everyone`):
`mission`, `difficulty`, `category`, `players`, and `lines` (`place`, `name`, `score`, `percent`, `own`): the first ten
and his own. Under the policy's `stats=own` only his own line; the game itself never shows the others' names.

**Limits.** 64 records in one call, 4000 boards in a world, 1000 boards for one player (a record beyond is answered
unranked and not kept), a score up to 2^53. A malformed body is refused whole (400). `remove-player` takes his scores.

**Tests.** `rankings_test.cpp` (the calls with the game's own bodies, the ranks, the best kept, another difficulty, bad
bodies, the boards with names under both `stats`, the world file and a file naming nobody here, a season deleted,
`rankings=off`, a removed and a banned player, the limits) with 7 mutants (`RANKING_SEASON`, `RANKING_BEST`,
`RANKING_ORDER`, `RANKING_OWN`, `RANKING_SAVE`, `RANKING_POLICY`, `RANKING_NAMES`); `test_rankings.py` (the built server
over HTTP: three players, the bodies wrapped as the game sends them, kept over a restart, `--policy-set rankings=off`).

**Unknown, and the probe that settles each** (a live run against this server with `--trace`):
- What the game shows for `r` and `dr`: open the ranking page of a race after a run with two players' scores here; read
  `RS+0xe4` and `RS+0x108` (`RS = *(image+0x7c0dd60)`) and the page's text, and serve fixed `r` 0..12 to see each.
- Whether `s`, `e` are seconds: the season text on the ranking page ("Ranking_Season_Format_text") with this answer;
  1970 or 2100 dates there tell.
- Which category `c` a race and the firing range send, and whether their score is a time made higher-is-better: the
  `putRankingRecords` body in the trace after a race and after the firing range.
- When the game sends `updateRankingRecords` and `deletePlayerRankingRecords`, and the body of
  `getPlayerRankingRecords` (its season has no JSON key): the trace over a session with a finished race.
- Whether the game needs a reward (`rw.ms`) or a non-empty schedule list to open the menu at all: the ranking menu's
  greyed entries (`Deactive_RankingInterval`, `RankingOutOfTermText`) with this server.

## Live web dashboard

Built and tested without a game; not run live. Open `http://HOST:PORT/PREFIX/dashboard` (omit `PREFIX/` when none is
configured). The server bundles the page and JavaScript; no CDN, map tiles, game assets or third-party requests.
Paste a browser token and Connect. The page polls every three seconds, backs off on errors, clears data when access
ends, and keeps the token only in memory. Disconnect clears it. It makes no changes to the world.

The owner obtains a browser token through a signed call on the server:

```
coop-world call --key owner.key --port 8089 --prefix SECRET POST dashboard-token
```

Use the returned `token` in the page's password field. Never put it in a URL. The public owner key alone is not a
password: signed calls prove possession of its secret half. `GET …/coop/dashboard` also accepts a signed call from
the owner, for scripts using `coop-world call`. The unauthenticated page and script contain no world data.

The policy `dashboard=owner|players|off` defaults to `owner` in every preset. The owner can set `dashboard=players`
through `owner/policy` or the stopped server's `policy --set dashboard=players`. Registered players can then mint
their own browser tokens with a signed `POST …/coop/dashboard-token` (`coop-world call --key player.key …`, the key
beside their `launcher.ini`); their existing per-player notice token also
reads the dashboard with `X-Coop-Token`. Under `identity=none`, notice tokens have that mode's existing trust limits:
anyone with the group's prefix can request one for a player. Use `identity=keys` to establish individual identity.
Changing to `owner` or `off` takes effect on the next poll. Player browser tokens are revoked by kick/ban. Browser
tokens expire after 30 minutes unused, or 15 minutes without a read once used; minting a new one replaces that
player's previous browser token without replacing the game's notice token. Browser tokens are not saved: restart
requires a new one. Token replies are redacted from `--trace`, and credentials travel in headers, never the URL.
Use the same protected connection as other server calls (plain HTTP still needs a trusted network or HTTPS proxy).

The page shows:

- Online relay names and fresh positions (at most five seconds old). `map=off` hides positions from everyone,
  including the owner; a player's `show_others`/friends choice also filters the positions he sees.
- A coordinate map per game area, using X/Y on the ground and Z up in metres, matching `mapicons` and the relay's
  conversion. Players are circles, structures squares; hover for names and places. The viewport fits the records.
  Area IDs are shown as IDs: correspondence to named game regions is **unknown**. This is a coordinate plot without
  terrain or facility artwork. Players whose relay has no place still appear in the online list.
- Structures: kind, builder's public name, area, place, likes and last reported upgrade level. Position decoding is
  the same `px/py/pz / 10^exp` as the world's object selection. Levels come from `coop/events`' `level` records using
  the mod's 52-bit online-ID hash; no report means **unknown**, including a structure first seen already upgraded.
  The owner sees held/kept records too; players see only structures that the world may hand them. At most 2000
  structures are returned, with a truncation notice.
- Up to 200 recent unexpired world events, newest first, with public player names, kind, key, value and time:
  MULE downs, camps, gazers, rain, levels and orders (and replay events when present). Enemy and cargo rules filter
  their respective event kinds as they do for games. Up to 200 chat lines appear only with `chat=on`.
- TCP connections and a snapshot of relay players, linked players, received/forwarded datagrams, frames, frame
  bytes and rate drops. The relay thread publishes these counters every quarter second; the HTTP thread never
  reads the relay's mutable state directly.

Only explicit display fields leave this API: no account keys, Steam IDs, addresses, raw uploads, sessions or other
players' credentials. The page inserts text as text, never HTML. Responses disable caching, sniffing, referrers and
framing, with a same-origin content policy. Both assets and data pass through the existing connection/request
limits; no CORS access is enabled. Dashboard requests count as server activity for `--idle-exit`.

Game-free checks: `make -j2 test` includes `dashboard_test.cpp`, its access/privacy mutants in `test_mutants.py`, and
`test_dashboard.py` over real sockets (assets and headers, signed owner, tokens, health, trace redaction and 429s).
`test_dashboard_ui.js` runs the page's script under Node with a stand-in document (polling, text safety, map axes,
disconnect and access loss, without a browser); `make test` runs it when `node` is installed and says so when it is not.
Live check for the caller: connect two players on their own saves; mint browser tokens; move them in one area and
then change area. Compare plotted X/Y/Z and area to the mod/relay state, and verify a player disappears five seconds
after losing position updates. Build and upgrade a structure, give likes, down a MULE, trigger a camp/gazer/rain
update, take an order and send a chat line; compare the page with server records and each game's state. Toggle
`map`, `chat` and `dashboard` on the running server and kick a player: the next poll must hide the corresponding
data or clear/refuse the page. No game or browser rendering check has established those live paths yet.

## Proximity voice chat

The relay accepts separate launcher voice sockets when the owner explicitly sets
`voice=on` (`--policy-set voice=on`, or the policy owner API). It forwards 20 ms
G.711 audio frames only between opted-in local broadcast players within 30 m,
with volume falling linearly with distance, using the relay's fresh places and
receiver visibility. It never echoes a speaker, forwards to linked servers, or
learns a position from audio. Every preset defaults to off, and `/coop/policy`
reports the setting in words before joining.

Built and tested without a game; not run live. See
[the protocol, codec rationale, launcher WASAPI adapter and live checks](../launcher/VOICE.md).
`make -j2 voice-test voice-socket-test` exercises the pure router, the built
server over UDP with independent stand-in game/launcher sockets, and 10
protection mutants.

## Travel to another player

Travel is off in every preset: `travel=nobody`. Owners may set `travel=everyone` or
`travel=friends` (both players list the other as a friend), `travel_cases=0..1000`
(default 0), and `travel_cooldown=10..3600` seconds (default 60). These settings are
saved with the world, appended to the policy response, and can change while running.
Travel requires `identity=keys`; it refuses legacy accounts because their relay ids
cannot be tied to a notice token. Without player keys the route answers every report and
list with `"on":false` (so the mod asks only every ten seconds) and refuses a request. Players' `show_others` restrictions also apply in
both directions. Linked-server players cannot travel through this route.

`GET [/PREFIX]/coop/travel`, with `X-Coop-Token`, lists at most 128 eligible players
as string relay ids and names, and drains at most four private notices for the caller.
`POST` on that route reports `{"play":true,"vehicle":false,"cases":0}` once a second;
`cases:-1` means unreadable and refuses travel. A post with an additional string
`target` requests travel. No client-supplied coordinates authorize a move: the server
uses its relay position, checks both reported states and positions are no more than
three seconds old, requires the same known region, checks the rule and both carried
counts, and consumes the caller's cooldown before returning the destination and cargo
limit. A refused request returns 400, 403 or 429 and no destination. The target gets a
private “Name is travelling to you” notice even when chat is off. This is an approved
attempt; the requesting mod can still reject the landing. Reports and cooldowns are
in memory, retained across token renewal/disconnect but reset on server restart.
State reports are assertions by an authenticated mod; this is not an anti-cheat system.

Built and tested without a game; not run live (`travel_test.cpp` with eight mutants:
`TRAVEL_TOKEN`, `TRAVEL_POLICY`, `TRAVEL_FRESH`, `TRAVEL_STATE`, `TRAVEL_AREA`, `TRAVEL_FRIENDS`,
`TRAVEL_COOLDOWN`, `TRAVEL_KEYS_OFF`; and `test_travel.py` over real UDP relay and HTTP sockets). The mod's local
state, landing and native-call checks remain necessary; see
[the mod's travel notes](../mod/README.md#go-to-another-player-game-free).

### Voidout crater events

Built and tested without a game; not run live. The mod's opt-in `group_voidouts` uses `POST …/coop/events` with
`{"kind":"voidout","key":N,"value":1,"place":[x,y,z],"data":[radius,yaw,areaFlags]}` under the `enemies` rule.
The key is a stable 52-bit hash of area and position in centimetres; `areaFlags` is the 16-bit area plus the disabled
bit at bit 16. Coordinates must be finite and within 100000 m, radius strictly between 0 and 1000 m, yaw within
±pi, and area must be known (not 65535). Invalid payloads return 400; authentication and the shared event limit
apply as for other world events.

Reads include the geometry, `age` in seconds, and `name` from the authenticated sender's server record; the sender
never reads its own event. Craters are saved in the world file's optional `voidouts` array and kept across restarts,
without a wall-clock expiry. Older world files remain readable. No shared healing event exists: a game's story may
heal its own crater, and a fresh load can place retained server history again. This is an opt-in persistent terrain
change. Reads are capped at 2000 events, in change order; when more remain, the returned version resumes after
the last returned event on the next read. Tests: `voidouts_test.cpp` (server plus three fake games); mutants
`VOIDOUT_PAYLOAD`, `VOIDOUT_EXPIRES`, `VOIDOUT_SAVE`, `VOIDOUT_PAGE`. See `../mod/README.md`, “Voidout craters in
group play”, for the live checklist.
To repeat just these mutants: `MUTANT_JOBS=2 python3 -B test_mutants.py voidouts_test.cpp`.
### Delivery board

`board=on|off` controls the read-only group delivery board (`../mod/board.*`, opt-in `group_board`). It is on in the
friends and public presets, off in solo. GET and POST `[/PREFIX]/coop/board` require the player's notice token in
`X-Coop-Token`; an expired token, kicked player or banned player is refused. POST replaces only that player's entire
snapshot (`{"orders":[...]}`), never another player's row. An order has `id` (hex), `number`, `destination`, `cargo`,
`weight`, `premium` and `grade`; unresolved values say `unknown` (number/count may be -1, premium may be null).
At most 64 orders and 1024 players are held, only in memory. A changed row may be posted once every ten seconds (429
otherwise). An empty orders array clears it. Unknown fields, control characters and oversized summaries are refused.

GET returns `format:1`, `on`, `wait_ms:10000`, `self` (the authenticated player's ID) and `players` (ID, name and orders).
GET refreshes only its own row's liveness: an unchanged order need not be posted again. After sixty seconds without a
GET or POST from that player the row is removed; another player's reads cannot keep it. Nothing is shared while the
rule is off (POST 403, GET on:false and no rows). No board rows are saved, exported or exchanged with linked servers.
The live web dashboard does not show the board; the mod shows it on its P server/player page. Built and tested without a
game; not run live. `make -j2 board-test` covers the HTTP surface, owner isolation, rule, expiry, token and malformed
summaries; all four required protection mutants must fail. `make -j2 test` includes it.
## Player colours (I5, game-free foundation)

The first time an account joins, the server assigns the next entry in palette 1
(`colours.h`), wrapping after eight players. The index and relay id are saved on
the player in the world file, so reconnecting and restarting keep the assignment.
Old world files receive indices in their stored player order; their historical
join order is unknown. Explicit choices may match another player's colour.

During sign-in preparation, POST `coop/notice-token` also accepts `colour`
(`auto`, `blue`, `orange`, `purple`, `green`, `pink`, `olive`, `coral`, `teal`)
and, under identity none, `relay_id` as decimal text. Automatic keeps the existing
assignment. Under keys, the signed caller's key determines the relay id; a supplied
relay id cannot impersonate another player. Invalid choices are refused before
changing a player. This uses the existing account/signature rules. A relay id
names one player: under identity none, the newest account to claim an id takes
it from the older one (a reinstall keeps its player id), and the roster never
lists an id twice.

GET `coop/colours`, with `X-Coop-Token`, returns `format:1`, `palette:1`,
`wait_ms:5000`, and `players:[{id:"decimal relay id",colour:0}]` for accounts the
relay placed in the last five seconds. It carries neither names nor locations,
and works when map sharing is off. Chat lines carry the sender's colour at send
time, so duplicate names never resolve to the wrong colour. Linked servers do
not exchange these assignments yet.

`make -j2 colours-test` checks assignment, persistence, selection, token checks,
chat and one entry per relay id, with six mutants. Native game rendering is still pending; this is
not a claim that I5 is complete.

### Fights across a direct link (`--link-fights`)

`--link-fights yes|no` is a per-link policy, default `no`. It requires `--link-presence yes` and must be enabled on
both servers. It is independent of structure/event filters and `--link-signals`. For example, on each server add
`--link other --link-key KEY --link-presence yes --link-fights yes`, with `--link-relay ADDRESS:PORT` on at least one.
The mods still opt in with `host_fights`/`join_fights`, and optionally `fight_handoff` (see `../mod/README.md`).

The original owner's relay remains the coordinator. It checks build, area, distance, viewer choices, capacity,
joined membership and report versions for every visitor, including a linked player. Announcements find a fight's
coordinator; joins, owner states and visitor reports travel over the authenticated presence link. Explicit namespace
bits distinguish local and linked ids, including collisions. Combat packets consume the link's existing byte
budget, session checks and replay window. Only the directly linked server's own players take part; no fight is
forwarded around a triangle of servers.

With hand-off enabled, the coordinator alone elects the nearest eligible visitor, with relay id breaking ties. A
new fight id fences delayed traffic from the previous owner. Every participant receives the same transfer and
committed snapshot, retried until acknowledged. The coordinator also remembers reports across a visitor's leave
and rejoin; the mod retains cumulative accepted totals. Explicit close/replacement ends normally. If the link is
lost, its proxy roles are revoked and that side does not elect another owner; the coordinator can elect a remaining
local visitor. Losing the coordinating server releases the other server's participants. No cross-server authority
migration is attempted.

The participant's home relay also retries a transfer until the game acknowledges its new role. This covers a lost
last hop after the link delivered the election, including visitors who have opted out of taking ownership. A former
remote owner is demoted even if it still sends ordinary presence. Closing a remotely owned fight releases its home
relay's role, so the next fight can be coordinated there normally. Fight traffic is charged once to the link budget.

Wire additions use only kind 115 (broadcast TRANSFER, `../core/CORE.md`) and kind 116 (presence FIGHT). The latter
wraps a broadcast fight datagram with an eight-byte target (0 for a request/announcement), one byte of id namespace
bits, and seven zero bytes. HELLO byte 62 advertises the fights policy; byte 63 stays zero. The receiver checks its
own policy and its peer's advertisement. A transfer carries the previous owner/fight, successor, new fight description
and the committed mod snapshot. Tests: `fight_link_test.cpp` (colliding ids, clocks, late joins, remote successor,
link partition and default/off policy), `../mod/fights_test.cpp` and `../mod/test_fights_group.py` (real server and
mutant shared libraries). The linked tests also cover lost last-hop transfers, a remote owner that stops keeping
its fight, and a remote successor closing and starting another fight, with mutants for each protection. These
changes have not run with game clients; the real-server fake-world scenarios pass and their mutants fail them.


### BT struggle assistance signals

Opt-in `group_pull_free` on a group player's mod adds targeted SIGNAL kinds 125 PullFree, 126 PullHelped and
127 PullOrBlood. Both request kinds use the blood offer's `RescueReachMetres` (8 m, checked from server positions),
plus the existing authenticated group/build, near, shown and signal-rate rules. The acknowledgement uses the
existing targeted answer reach. The receiver's game decides whether its porter has an eligible struggle; an
acknowledgement confirms progress assistance, not release. PullOrBlood permits the existing blood transfusion as a
fallback, requiring `group_rescue`; its answer remains kind 62. Kinds 128 and 129 are not used.
