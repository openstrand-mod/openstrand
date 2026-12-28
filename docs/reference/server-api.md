# OpenStrand server API and protocol reference

Complete engineering reference for the OpenStrand server (`openstrand-server`, `world/`): HTTP game gateway, launcher and mod
`/coop/*` API, identity signing, UDP relay (broadcast, fights, signals, steer, voice), OpenStrand link
protocols and `world.json` persistence. For contributors and engineering reference.

Operational guides for server hosts live in [docs/hosting/](../hosting/group-server.md). Test suites, mutant lists,
measurements and open checks live in [Server verification](../verification/server.md).

- [Transport and global limits](#transport-and-global-limits)
- [Game gateway HTTP API](#game-gateway-http-api)
  - [Core endpoints](#core-endpoints)
  - [An object's own ID](#an-objects-own-id)
  - [Object curation and server-world tagging](#object-curation-and-server-world-tagging)
  - [Strand contracts](#strand-contracts)
  - [Roads paved together](#roads-paved-together)
  - [Lost cargo](#lost-cargo)
  - [Shared lockers](#shared-lockers)
  - [Wasted cargo](#wasted-cargo)
  - [Footpaths walked together](#footpaths-walked-together)
  - [Rankings](#rankings)
- [Launcher, owner and mod HTTP API](#launcher-owner-and-mod-http-api)
  - [Launcher API](#launcher-api)
  - [Owner API](#owner-api)
  - [Story checkpoint API](#story-checkpoint-api)
  - [Notice token and mod endpoints](#notice-token-and-mod-endpoints)
  - [World events](#world-events)
  - [Cargo, vehicles, hand-overs and deliveries](#cargo-vehicles-hand-overs-and-deliveries)
  - [Case ledger (`/coop/cases`)](#case-ledger-coopcases)
  - [Chat, map, pins, travel, board, colours and statistics](#chat-map-pins-travel-board-colours-and-statistics)
  - [Route challenges, collections and live web dashboard](#route-challenges-collections-and-live-web-dashboard)
  - [Jobs (`/coop/job*`)](#jobs-coopjob)
- [Identity keys and request signing](#identity-keys-and-request-signing)
- [Relay UDP protocol](#relay-udp-protocol)
  - [Connection rules](#connection-rules)
  - [Broadcast mode](#broadcast-mode)
  - [Near-cap selection and viewer choice](#near-cap-selection-and-viewer-choice)
  - [Fight channel](#fight-channel)
  - [Bug marks](#bug-marks)
  - [Signals (pings, likes, quick chat, rescue, carry, scans, races, struggle
    assist)](#signals-pings-likes-quick-chat-rescue-carry-scans-races-struggle-assist)
  - [MULE steering](#mule-steering)
  - [Enemy animation (ACT)](#enemy-animation-act)
  - [Shots (SHOT)](#shots-shot)
  - [Proximity voice chat](#proximity-voice-chat)
- [OpenStrand link protocol](#openstrand-link-protocol)
  - [Object origin, ID remapping and builder names](#object-origin-id-remapping-and-builder-names)
  - [HTTP structure pull (`/link/pull`)](#http-structure-pull-linkpull)
  - [HTTP world events pull (`/link/events`)](#http-world-events-pull-linkevents)
  - [UDP presence v3 (`--link-presence`)](#udp-presence-v3---link-presence)
  - [Link signals (`--link-signals`)](#link-signals---link-signals)
  - [Link fights and hand-off (`--link-fights`)](#link-fights-and-hand-off---link-fights)
- [World file format and persistence](#world-file-format-and-persistence)

## Transport and global limits

With `online_server` configured, the mod forces plain JSON bodies on the game's gateway calls (reflection shapes in
[mod/game_offsets.md](../../mod/game_offsets.md), "Online protocol"). Both HTTP and UDP travel unencrypted.

| Limit | Value | Notes |
|---|---|---|
| Stored accounts per world (`MaxAccounts`) | `65536` | Further capped by policy `players` (`1..65536`). |
| Concurrent relay players | `1024` | Configurable via `--relay-players` (`1..1024`). |
| Stored local objects per player | `4000` | Hard cap (`403`); separate from soft policy `limit`. |
| Imported objects held per linked server | `20000` | Enforced on file import and `/link/pull`. |
| HTTP request body size | `4 MiB` | Larger bodies are rejected. |
| Concurrent TCP connections | `32` default | Configurable via `--max-connections`. The per-address cap is checked first; when all places are taken the idle longest gives its place. A kept-alive connection waits `--idle-seconds` (60 default; 10 on the rented-server unit). |
| Per-address HTTP limits (`world/limits.h`) | See below | `127.0.0.0/8` exempt unless `--limit-loopback`. |

Per-address limits: 8 connections, 20 requests a second (burst 200), 30 `404` answers in a minute block the address for
900 s, and a request must arrive within 30 s. The IPv4 table holds at most 4096 entries; blocked entries are never
evicted early. `--no-ip-limits` turns this address gate off.

Account limits are saved policy settings, listed in `policy friends: ...` and `/coop/policy`:

| Setting | Default | Accepted values |
|---|---|---|
| `player_rate` | `20` requests/s | `0..10000`; `0` disables the account bucket. |
| `player_burst` | `200` requests | `1..100000`; maximum saved allowance. |
| `new_accounts` | `10` accounts per address per window | `0..65536`; `0` disables the creation cap. |
| `account_window` | `86400` s | `1..604800`; window duration from the first account. |

A player's HTTP token bucket spans all source addresses and credentials: verified launcher signatures, game
sign-in tickets and session tokens, and notice, job and dashboard tokens. Under `identity=none`, the account name
supplied in a sign-in or launcher call is the identity. Unknown credentials have no account bucket; the address
gate still applies. Over-budget requests receive `429` before dispatch. UDP limits are separate.

Every insertion of a new player consumes an address slot, including launcher choices, friend lists, imports and
token issuance. Returning players consume no creation slots. The peer address comes from the socket;
`X-Forwarded-For` is ignored. Creation windows retain up to 4096 addresses, never evict an unexpired window, and
refuse new addresses with `429` when full. Player buckets retain up to 65536 accounts, evict only refilled buckets,
and otherwise refuse new buckets. Both counters are transient and reset when the server restarts.

Loopback (`127.0.0.0/8`) is exempt unless `--limit-loopback` is set. `--no-ip-limits` affects the address gate only;
the policy settings independently control account limits. Raising `player_burst` does not refill a bucket;
lowering it clamps the allowance. Changing `new_accounts` preserves the count; changing `account_window` starts a
new window on the next creation attempt.

## Game gateway HTTP API

All routes sit under the optional `--prefix SECRET` path segment (requests without the prefix receive `404`).

### Core endpoints

- `GET .../auth/ds?provider=steam&display_name=&code=TICKET`: Signs in a player and returns stable player ID
  (`zygo_...`), fresh session token and gateway address. Under `identity=none`, `/k/NAME/auth/ds` uses `NAME` as the
  account key; otherwise the 64-bit Steam ID from `TICKET` is used. Under `identity=keys`, only `.../t/TICKET/auth/ds`
  with a launcher sign-in ticket is accepted (`403` for `/k/NAME` or Steam tickets).
- `.../gate/e/getVersion`: Returns major `0`, minor `12` (the game refuses any other version).
- `createObject`, `updateObject`, `deleteObject`: Creates, updates or deletes a structure. New IDs are `<type letter>` +
  12 alphanumeric characters (the last 4 characters are a hash of the rest of the ID, keyed with `server_id`;
  `idtag.h`), or the upload's existing ID ([An object's own ID](#an-objects-own-id)). Only the builder may update or
  delete (imports and remnants return `403`). Policy-blocked uploads (`build`, `limit`) return `200` and are stored as
  `held` for the builder; exceeding 4000 stored objects returns `403`. An object's data is at most 64 KB (`413`, also
  for an `updateObject` that would exceed it), and a world whose file reached 384 MB returns `403` (`world-full`).
  A gateway body is at most 512 KB (`413`) and every request body at most 65536 JSON values (`400`); `lookup` answers
  at most 512 ids and `reverseLookup` 2048, each id once.
- `findQpidObjects`: Returns other players' shared objects in the requested area (`q`), up to requested counts per type
  (`o.ct`), selected by `curate` ([Object curation](#object-curation-and-server-world-tagging)). If `ro` is present,
  returns footpaths (`n.ro`); an `ro`-only request without `o` returns no structures.
- `getQpidObjects`: The game's refresh of objects it was handed (every QpidUpdateIntervalSec, 600 s, up to 10 IDs;
  the server answers at most 64, each once).
  Answers in the `findQpidObjects` shape (`n.oa`, with empty `ro`, `m`, `ob`, `od`, `oe`, `op`); kept/held/waiting
  objects are returned only to their builder, and an object handed back is told as the collection builder's, as the
  find told it.
- `reverseLookup`: Looks up players by Steam ID. Under `identity=keys`, it finds no player.
- `lookup`: Returns builder display name (`displayName`): local players by name only; linked-server builders as `Name ·
  Home`; collection imports as `Name · collection`. Under `identity=keys`, `boundAccount` carries the public key rather
  than a Steam ID.
- `sendLike`, `getLikeHistory`: Adds likes (`lp`, `lp2` each validated in `0..100000`) to an object and its builder's
  history (last 2000 likes kept; own likes ignored; remnant likes stay on the remnant and enter no history). Each
  history entry's timestamp `t` is strictly greater than the previous entry for that builder (persisted across restarts)
  so same-second likes are not missed by `since`. A player reads only their own history after `since`.
- `setStrand`, `getRelationships`: Strand contracts ([Strand contracts](#strand-contracts)).
- `setPlayerProfile`, `getPlayerProfile`: A porter's grades, likes and medals ([Porter profiles](#porter-profiles)).
- `createRoad`, `getRoadData`, `deleteRoads`: Footpaths ([Footpaths walked together](#footpaths-walked-together)).
- `devoteHighwayResources`, `getHighwayResources`, `sendHighwayLikes`: Auto-paver materials and highway likes ([Roads
  paved together](#roads-paved-together)).
- `addMissions`, `findMissions`, `setMissionProgress`, `getOrderedMissions`, `getMissionsInProgress`, `deleteMissions`:
  Shared lockers and lost cargo ([Lost cargo](#lost-cargo), [Shared lockers](#shared-lockers)). A call containing both
  mission types is split and reassembled in input order.
- `putWastedBaggages`, `getWastedBaggages`, `deleteWastedBaggages`: Wasted cargo ([Wasted cargo](#wasted-cargo)).
- `getRankingSchedules`, `putRankingRecords`, `updateRankingRecords`, `getPlayerRankingRecords`, `getLatestRank`,
  `deletePlayerRankingRecords`: Leaderboards ([Rankings](#rankings)).
- Any other gateway call: Returns `{}` and logs `unhandled NAME`.

Positions stored in object payloads are decoded as `px, py, pz` (or `l`) divided by `10^exp` (`exp` defaults to `2`,
centimetres) in the game's `x, y, z` coordinates.

### An object's own ID

When a player offers structures already in their save (`offer_strand`), the game re-sends `createObject` with an `"id"`
field from the original service:

- Keeps `"id"` if it matches the game's lowercase shape (`<type letter matching t>` + 12 ASCII letters/digits) and is
  unused on this server; the upload then runs through normal policy handling.
- If the same player already owns an object with that ID here, returns the stored object unchanged (idempotent).
- Returns `403` if another player, a remnant or an import already uses that ID.
- Returns `400` for any other ID shape (including uppercase leading letters from the original service).
- The `"id"` key is stripped from the stored payload body.
- Contributor account names (`c`) inside `mt` (delivered materials) and `rmt` (repairs) that do not match a local
  player are rewritten to `""` (the game's builder-self convention) while preserving amounts. Scrubbing runs on store,
  serve and link export so legacy records are scrubbed too.
- `tags` (`ps4`, `coop`) and starting `lp` (like count) are preserved.

### Object curation and server-world tagging

`curate` (`world/world.cpp`) selects objects for `findQpidObjects` given `(player, area, counts, candidates, previous,
policy, friends, contracts)`:

- At most the requested count per kind; zero for unrequested kinds (missing `ct` returns every kind uncapped). Why: the
  game fails structures of kinds it did not request.
- Never returns the asker's own local objects (except collection imports, served under `collectionBuilderId`, and under
  `world=server`, where own builds also return under `collectionBuilderId` so saves lacking them can build them as other
  players'). Never returns kept, held or waiting objects to others. Why: prevents duplicate local builds and enforces
  privacy/policy.
- Priority order: (0) contracted builders (`contracts=on`, plus IDs in request `u`), previous first then best; (1)
  previously handed objects in this area still shared (counted toward `per_builder`, exempt from `spread`); (2)
  remaining objects (`newest`: latest updated; `liked`: friends first, then likes, then updated; ties by ID). Why: keeps
  worlds stable across sessions while honoring contracts and likes.
- Skips any candidate whose builder already has `per_builder` objects of that kind in the answer, or whose position lies
  within `spread` metres (3D straight line at `l / 10^exp`) of an already chosen object of the same kind. Why: prevents
  one builder dominating an area and prevents placement failures (`spread` default 20 m).
- Per-player selection memory (`picks`) stores up to 1000 objects per area and 128 areas per player (LRU area eviction),
  persisted in `world.json`. Why: bounds memory and preserves answers across restarts.

**Server-world mode (`world=server`, `world/idtag.h`):**

- Every newly minted object ID embeds a 4-character hash keyed with `server_id` in its last 4 characters, so a game
  tells this server's objects from any other server's without asking. It is a label, not a proof: the server's id is
  public.
- Objects without the tag (re-created IDs, pre-tag objects, linked-server imports) are listed by `GET
  .../coop/world-ids`.
- Under `world=server`, a player's own builds (including held/kept objects) are returned in `findQpidObjects` attributed
  to their collection builder ID (`Name · collection`) so a save lacking them builds them instead of marking them
  `Fail` (querying by ID still returns the player as creator). Under `world=save`, IDs are still tagged but self-builds
  are not returned in `findQpidObjects`.

**Policy invariants (`world/world.cpp`):**

- Kept, held and waiting objects are returned to their builder only: never in lists, by ID, in likes or on links. Why:
  policy and review cannot be bypassed through another endpoint.
- Policy refusals (`build`, `limit`) answer `200` and hold the object; only the 4000-object hard cap returns `403`. Why:
  prevents the game deleting structures from the player's save.
- Releasing a held object (`offer` or `review`) re-checks `build` and `limit` at release time. Why: neither builder nor
  owner can bypass active policy limits.
- New accounts past `players` return `403` at sign-in and on `choices`/`friends`. Why: keeps `solo` worlds strictly
  single-player.
- `offer` acts on builder-waiting objects; `review` acts on owner-waiting objects; `offer`/`withdraw` accept only local
  objects owned by the caller. Why: prevents acting on another player's objects or imports.
- Remnants have no owner (`403` on change/delete) and generate no like history. Why: withdrawal under `stay` is final.
- `remove-player` removes only that builder's objects (including their imports). Why: other builders from the same
  linked server remain unaffected.

### Strand contracts

Implemented in `world/contracts.h`, governed by policy `contracts=on|off` (on in all presets):

- `setStrand`
  - Request: `{"add":[ids],"del":[ids]}` (`OTGCSetStrandBody`)
  - Response and rules: `{}`. Cancels `del` first, then adds `add` if the ID is a non-banned local player, not self, not
    duplicate and total `< 30` (others silently skipped and counted in log). `400` on malformed body or `> 64` IDs.
- `getRelationships`
  - Request: `{"uid":ID}` (`OTGCGetRelationshipsQuery`)
  - Response and rules: `{"strand":[{"uid","t"}],"history":[{"uid","t"}]}` (`OTGCGetRelationshipsResponse`): contracts
    oldest first (`t` creation seconds) and up to 50 recent interaction partners newest first from like history.
    Querying another local player's `uid` returns two empty lists.

When `contracts=on`, contracted builders rank first in `findQpidObjects` (alongside request field `u`) and in
`findMissions` for shared lockers and lost cargo (ahead of `targetIds`). Contracts are one-sided, stored in
`world.json` (`contracts`), removed on `remove-player`, and not exported across linked servers.

### Porter profiles

Implemented in `world/profiles.h`; no rule turns it off.

- `setPlayerProfile`
  - Request: `{"id":"","b":{...}}` (`OTGCPlayerProfile`): once a session the game says its player's title, delivery grade, five evaluations,
    likes, distance, weight and pieces carried, medals and banner, as whole numbers under short names (`nm`, `dr`, `esp`, ...).
  - Response and rules: `{}`. The 28 numbers the game knows are kept with the player in `world.json` (`profile`); anything else, and a
    number below zero, is left out.
- `getPlayerProfile`
  - Request: `{"profiles":[{"id":PLAYER,"f":1}]}`, 20 at once; `f`: 1 the basic numbers, 2 the detail.
  - Response and rules: `{"profiles":[{"id","b","d"}]}` for the players of this world whose game said one. Others, banned players and the
    65th of a request are left out. The name of the detail (`d`) follows the game's type and has not been asked for by a real game.

### Roads paved together

Auto-paver aggregation for the game's 52 pavers (construction IDs `252` and `2031..2511`) and material indices `0..5`
(roads use `0` chiral crystals, `2` metals, `3` ceramics):

- `devoteHighwayResources`
  - Request: `{"ph":[{"ci":PAVER,"ri":RESOURCE,"n":AMOUNT}]}`
  - Response: `{"e":0}`. Adds each delta to the player's running total for `(paver, resource)`.
- `getHighwayResources`
  - Request: `{"cds":[{"cid":PAVER,"lgd":TIME}],"rids":[0,2,3]}` (up to 10 pavers)
  - Response: `pr`: per requested paver/resource with nonzero data, `n` (sum of other players' shared totals, never
    own), `un` (own total), `id` (`"PAVER_RESOURCE"`); `cs`: contributing other players sorted descending by
    contribution (`u`, `l`); `ul`: own highway likes. `lgd` is unused.
- `sendHighwayLikes`
  - Request: `{"hls":[{"u":PLAYER,"l":N}]}`
  - Response: `{}`. Adds likes only to other players whose contributions are currently shared and nonzero; others
    dropped.

- **Running total:** the game keeps the last `n` it saw per paver and resource (in its save too) and takes the
  difference, and at least enough to bring all the paver holds up to `n`; a smaller `n` takes nothing back. The game
  takes from others only up to a share of each requirement, `round(need * share)` less all the paver holds, their own
  deliveries included, and only for pavers in connected areas. The share is drawn per paver from the game's data and
  kept in the save. A paver the game's ledger has no share for, or whose paver-to-build-first is not built, takes
  nothing. Why a correct answer can still change nothing, and the live probe for it:
  [game_offsets.md](../../mod/game_offsets.md#why-an-answer-of-the-server-changed-nothing-2026-11-17-static-follow-up).
- **What the game reads of the answer:** per `pr` entry `cid`, `rid` and `n` (numbers; `n` an int64); `id` is not read,
  `un` only lists the player among the contributors, `cs` and `ul` may be absent. Plain JSON, no envelope.
- **Sharing rule:** evaluated dynamically at read time; a player's contributions are included in `n` iff an upload by
  them would be shared immediately (`offer_builds=yes`, `accept_offers=auto`, and `build` allows them). Own `un` is
  always returned.
- **Bounds:** at most 64 entries per call, `n` in `1..100000`, `ci` in `1..999999`, `ri` in `0..5` (malformed body
  rejected whole with `400`). At most 1024 `(paver, resource)` pairs per player (`403` beyond), each total capped at
  `10^9`.
- **Withdrawal and persistence:** `withdraw --all` (under both `stay` and `go`) and `remove-player` remove a player's
  contributions and highway likes. Stored in `world.json` (`highway`, `highway_likes`). Not exported across links.

### Lost cargo

Implemented in `world/lostcargo.h`, sharing the game's mission endpoints with [Shared lockers](#shared-lockers)
(mixed batches are split and answers rejoined in order):

- `addMissions`
  - Request: `{"ms":[...]}`: `mt` (`LostObject`), `omt` (`Private`, `Dynamic`, `Static`, ...), `qid`, `aid`, `mid`,
    `sid`, `eid`, `dsi`, `dei`, `b` (cases: `nm`, `ui`, `x`, `y`, `z` in cm, `a`, `am`, `ret`)
  - Response: `{"ms":[...]}` in input order with server ID (`m` + 12 chars), `cr` owner, `pr` `Available`, `rt` and `et`
    (ms).
- `findMissions`
  - Request: `areaId`, `qids`, `limit`, `targetIds`, `targetRate`, `lpb`, `mlpp`, `plpp`
  - Response: `{"missions":[...]}`: other players' `Available` lost cargo in requested pots (or area if `qids` empty);
    strand contracts first, then `targetIds` when `targetRate` set, then newest; capped by pot limits and `limit` (max
    200).
- `setMissionProgress`
  - Request: `cr`, `id`, `pr`, `bgs`, `did`, `ddi`, `qid`
  - Response: Updated mission. Owner may set any state; others only on `LostObject`: take `Available` -> `Progress` or
    `Success`, return to `Available`; `409` if already held by another porter, `403` if unauthorized, `404` if missing.
- `getOrderedMissions`
  - Response: `{"missions":[...]}`: caller's own missions, latest changed first (`pr: Success` carries `wkr` porter ID).
- `getMissionsInProgress`
  - Response: `{"missions":[...]}`: lost cargo the caller is currently delivering.
- `deleteMissions`
  - Request: `{"missions":[{"cr","id"}]}`
  - Response: `{}`. Deletes only the caller's own missions.
- `GET .../coop/lost?since=V` (`X-Coop-Token`)
  - Request: Mod read (`lost_cargo_notices`)
  - Response: `on` (`cargo` rule), `version`, `full`, `delivered` (`id`, `by`, `cases`, `likes`, `at`). `403` on
    bad/expired token.

- **Other missions:** missions of other kinds without a start place are stored and answered for their owner only.
- **Delivery reward:** when another player sets `Success`, the owner receives `10` likes once (`getLikeHistory`: `oid`
  mission ID, `lt` `lost_cargo`), reflected in `getOrderedMissions` and `GET .../coop/lost`.
- **Policy:** shared while `cargo=on`, `offer_builds != no`, `build` permits the owner, and owner is not banned (`ask`
  and `review` do not block lost cargo).
- **Deduplication:** a lost-cargo mission whose every case matches a case of the same owner lying on the ground in the case
  ledger (same item hash within 3 m) is flagged `as_cargo` on arrival and never handed out as lost cargo.
- **Bounds and expiry:** max 64 missions/call, max 64 cases/mission (`400` whole on malformed), max 256 missions/player
  (`403`), max 20000/world. Undelivered missions expire after 14 days; delivered/ended after 7 days. Removed by
  `withdraw --all` and `remove-player` (which also returns in-progress deliveries to `Available`). Stored in
  `world.json` (`missions`). Not exported across links.

### Shared lockers

Implemented in `world/lockers.h`, governed by policy `lockers=on|off` (on in `friends` and `public`, off in `solo`):

- **Classification in `addMissions`:** missions with `mt == "Supply"` or a starting place (`sid` facility ID or `dsi`
  structure place) are stored as locker missions (max 64/call, max 16 cases, max 8 KiB, requires `mt` and `omt`; `400`
  otherwise).
- **`findMissions`:** returns other players' open locker deposits at requested `qids`, up to `limit` (max 200), `mlpp`
  per place and `plpp` for `Private` cargo (`< 1` = uncapped); ordered by strand contracts, `targetIds`, then newest.
  Never the asker's own, never one taken, never one whose depositor's cargo is not shared now.
- **`setMissionProgress`:** depositor may set any state; another player claims with any state other than `Available` or
  `Ready` (**first wins**, subsequent takers receive `409`), and may return it to `Available`/`Ready`. `403` if
  depositor's cargo is not shared, `400` on unknown state.
- **Likes:** first take by another player grants 1 automatic like (`lp2: 1`) in depositor's history. Subsequent
  `sendLike` calls from that taker for the mission add only the excess above what they already gave, preventing
  double-liking with the game's `TakeShared` like.
- **Bounds and expiry:** max 4000 locker missions/world (oldest evicted), max 200/depositor (excess answered but not
  shared). Unclaimed expire after 30 days; claimed/ended stay 7 days for `getOrderedMissions`. Stored in `world.json`
  (`lockers`). Banned depositors hidden; `remove-player` deletes deposits and their likes (keeping items they took). Not
  exported across links.

### Wasted cargo

Implemented in `world/wasted.h`, governed by `cargo` and owner standing (identical to lost cargo):

- `putWastedBaggages`
  - Request: `{"qid":PLACE,"wbs":[{"h","b","x","y","z"}]}`
  - Response: `{}`. Assigns server ID (`w` + 12 chars) per case.
- `getWastedBaggages`
  - Request: `{"qpids":[{"id":PLACE,"lgd":DATE}]}`
  - Response: `{"ws":[{"qid","uid","bid","wb":{"h","b","x","y","z"}}],"ud":NOW}`: others' cases at requested places with
    `put >= lgd` (`lgd > 10^11` treated as ms; `0` = all), newest first, max 200.
- `deleteWastedBaggages`
  - Request: `{"reqs":[{"uid","bid"}]}`
  - Response: `{}`. Deletes named case globally if `uid` matches owner and caller is owner or eligible receiver.

- **Bounds and expiry:** max 64 cases/put, 64 places/get, 64 entries/delete (`400` whole on malformed). Caps: 50 per
  player per place, 500 per player, 200 per place, 20000 per world (oldest evicted, own-at-place first). Expire after
  7 days. Removed by `withdraw --all` and `remove-player`. Stored in `world.json` (`wasted`). Not exported across links.

### Footpaths walked together

Implemented in `world/footpaths.h` and `world/footpaths_world.h`, governed by `footpaths=everyone|members|nobody` and
`footpath_days` (`0..365`, `0` = never):

- `createRoad`
  - Request: `{"sid","eid","aid","ver","len","hdif","sq","eq","vq":[...],"data":"<base64>"}`
  - Response: Road record with ID (`o` + 22 chars), `sid`, `eid`, `aid`, `ver`, `uid`, `url: ""`, `cr`, `lp: 0`, `sq`,
    `eq`.
- `findQpidObjects` (`ro`)
  - Request: `{"q":AREA,"aid":...,"ro":{"qe":[...],"rlid":LOC,"plid":LOC,"ver":4,"ct":N}}`
  - Response: `n.ro`: others' walks matching `ver` that end at `rlid` or start/end in `q`/`qe` (`plid` first), ranked by
    distinct walkers on the unordered `(sid, eid)` route (each walker's newest walk weighted by age, halving every
    `footpath_days / 2`), then newest; max 2 walks per route, max `ct` (10).
- `getRoadData`
  - Request: `{"id"}`
  - Response: `{"data"}` as uploaded (`404` if not own and not shareable with caller).
- `deleteRoads`
  - Request: Lists of IDs or entries with `id`
  - Response: `{}`. Deletes only caller's own walks.
- `GET .../coop/footpaths?since=V` (`X-Coop-Token`)
  - Request: Mod read (`group_footpaths`)
  - Response: `format`, `on`, `version`, `full`, `wait_ms` (`10000`), `count`, `areas` (up to 64 end areas).

- **Bounds:** `data` 24–262144 base64 chars, max 64 areas in `vq`, positive int32 locations (`400` whole on malformed).
  Caps: 3 newest walks per route per player, 500/player, 20000/world (oldest evicted). Removed by `withdraw --all` and
  `remove-player`. Stored in `world.json` (`footpaths`). Not exported across links; `lp` stays `0`.

### Rankings

Implemented in `world/rankings.h`, governed by `rankings=on|off` (off by default in all presets):

- `getRankingSchedules`
  - Request: `{"rn":4,"ct":T}`
  - Response: Four seasons `{"bi","s","e"}` (seconds); second is active season 1 (`2020-01-01` to `2100-01-01`). Empty
    when `rankings=off`.
- `putRankingRecords`, `updateRankingRecords`
  - Request: `{"recs":[{"mid","d","c","s","tc","cc","f"}]}`
  - Response: Keeps player's highest score per `(mid, d)` board (earlier timestamp wins ties); returns ranked records.
- `getPlayerRankingRecords`
  - Response: Caller's ranked records across all boards.
- `getLatestRank`
  - Request: `{"mid":N}`
  - Response: Caller's ranked records for `mid` (`r` and `dr`).
- `deletePlayerRankingRecords`
  - Request: `{"sid":N}`
  - Response: Deletes caller's records for that season.
- `GET .../coop/rankings[?all=1]` (`X-Coop-Token`)
  - Request: Mod read
  - Response: `on` and boards (`mission`, `difficulty`, `category`, `players`, `lines`: `place`, `name`, `score`,
    `percent`, `own` — top 10 + own). `?all=1` and other players' lines require `stats=everyone`; `stats=own` returns
    only caller's own line. `403` on bad token.

- **Rank calculation:** banned players excluded. `dr = floor(better_players * 100 / total_players) + 1` (best is `1`,
  second of two is `51`). `r` maps `dr` to `DSRankingRankRewards` thresholds (`1, 10, 30, 50, 60, 70, 80, 90, 95, 100 %`
  -> tiers `0..9`; `12` if unranked). Every records response populates `rw.ms` with **ten zeros** because the game reads
  10 medal slots unchecked (`ds.exe+0x3459890`).
- **Bounds:** max 64 records/call, max 4000 boards/world, max 1000 boards/player (excess answered unranked and not
  stored), score `<= 2^53`. `400` whole on malformed body. `remove-player` deletes records. Stored in `world.json`
  (`rankings`).

## Launcher, owner and mod HTTP API

All `/coop/*` routes live under `--prefix` (never under `/k/NAME`). Unknown paths or wrong HTTP methods return `404`.
State-changing calls accept `POST` only with a strict JSON object (unknown fields return `400` and change nothing).

### Launcher API

Under `identity=keys`, every call below except `GET .../coop/policy` must be signed by the player's Ed25519 key and act
only for that signer (`ed25519-<64 hex>`). Under `identity=none`, `KEY` is `NAME` (from `/k/NAME`) or the 64-bit Steam
ID.

- `GET .../coop/policy`: `format: 1`, `server` ID, `name`, `preset`, `time` (server clock), `owner` (bool), `players`
  (`count`, `limit`), `online` (`count`, up to 64 `names`; local relay players only), `settings` (`key`, `value`,
  `preset`, `text`). The setting `characters` (`all`, `recommended`, `sam` or a comma list of character keys, kept in canonical text; Sam is
  always allowed) has these sentences: "Characters: players may appear as any offered character." (`all`), "Characters:
  players may appear as <the recommended characters>." (`recommended`), "Characters: everybody appears as Sam." (`sam`) and
  "Characters: players may appear as: Sam, ..." (a list). An unknown key is refused by name when the rule is set, and a world
  file from before the rule reads as `all`.
- `GET .../coop/me?player=KEY`: Player ID, `known`, `name`, `member`, `choices`, effective `applies`, local build counts
  (`shared`, `waiting_you`, `waiting_owner`, `held` by `build`/`member`/`limit`, `kept`, `remnants`), `likes`.
- `GET .../coop/mine?player=KEY`: Local builds only (no imports): `id`, `type`, `kind`, `area`, `state`, `waiting_for`
  (`you`/`owner`), `held`, `held_text`, `likes`, `updated`.
- `POST .../coop/choices`: `{"player":KEY,"offer_builds":"yes|no|ask|default","offer_old":"yes|no|default"}`. Creates
  player if new (subject to `players` cap); returns `me`.
- `POST .../coop/offer`: `{"player":KEY,"object":ID}` or `{"player":KEY,"all":true}`, optional `"answer":"no"`. Returns
  `offered` (or `kept`) and `me`.
- `POST .../coop/withdraw`: `{"player":KEY,"object":ID}` or `{"player":KEY,"all":true}`. Returns `remnants`, `removed`
  and `me`.
- `GET .../coop/contracts?player=KEY`: Read-only: `on`, `most` (`30`), `contracts` (`id`, `name`, `since`).
- `GET .../coop/friends?player=KEY`: `show_others` (`""` = game default) and `friends` (`key`, `id`, `short`, `known`,
  `name`).
- `POST .../coop/friends`: `{"player":KEY,"add":[...],"remove":[...],"show_others":"everyone|friends|nobody|default"}`.
  Accepts full keys or short key prefixes (`a1b2 c3d4 e5f6 a7b8`, `403` if unmatched); max 256 friends, never self.
  Creates player if new.
- `POST .../coop/ticket` (signed): `{"player":KEY,"name":...}` (`identity=keys` only). Returns `ticket` and `expires`;
  saves launcher display name ([player text](formats.md#player-text), max 64 B).
- `POST .../coop/relay-token` (signed): `{"player":KEY}` (`identity=keys` only). Returns `token`, `relay_id` and
  `expires`.
- `POST .../coop/notice-token`:
  `{"player":KEY,"colour":"auto|blue|orange|purple|green|pink|olive|coral|teal","relay_id":"..."}` (signed under keys).
  Returns `token` and `expires`.
- `POST .../coop/collection`: `{"player":KEY,"objects":[ID,...]}` or `{"player":KEY,"near":METRES}`. Returns
  `collection` (`DSK1-...`), `count`, `left_out`, `anchor`.
- `POST .../coop/import`: `{"player":KEY,"collection":TEXT,"place":"here|original"}`. Returns `imported`, `ids`, state
  counts, `left_out`, `anchor`, `materials`.

Error codes: `400` malformed body / unknown field / missing or conflicting `object`+`all`; `403` refused by policy or
ownership (other player's object, import, remnant, held object, full world); `404` unknown path/method.

### Owner API

Requires `--owner KEY` and a valid signature from that key under every policy (`401` unsigned, `403` wrong key or no
owner configured):

- `GET .../coop/owner/players`: All local players (`id`, `name`, short `key`, counts, `likes`, `member`, `banned`,
  choices) and import-only builders (`Name · Home`).
- `GET .../coop/owner/review`: Waiting and held objects with `waiting_for` (`builder` or `owner`).
- `GET .../coop/owner/reports`: What players reported, most reporters first: `id`, `player` or `job` (with `author`), `name`, `why`, `by` (names), `first`,
  `last`, optional `said`. `POST` `{"done":ID}` closes one.
- `POST .../coop/owner/review`: `{"accept":ID}`, `{"reject":ID}`, or `{"accept_player":PLAYER}`.
- `POST .../coop/owner/remove-player`: `{"player":PLAYER}`. Removes all objects and associated data of `PLAYER`.
- `POST .../coop/owner/reset-world-cargo`: `{"area":N}` (0–65535), un-retires ended map-cargo ids in the area; live cases stay with their holders.
- `POST .../coop/owner/member`: `{"player":PLAYER,"member":"yes|no"}`.
- `POST .../coop/owner/policy`: `{"preset":NAME,"set":["KEY=VALUE",...]}` (one or both). Validates whole (`400` on
  invalid value); returns updated policy.
- `POST .../coop/owner/kick`: `{"player":PLAYER}`. Ends session, sign-in ticket, relay token, notice token and browser
  token (`ended` count); evicts from relay on next tick under `identity=keys`.
- `POST .../coop/owner/ban`: `{"player":PLAYER,"ban":"yes|no"}`. `yes` kicks and blocks sign-in, tokens and launcher
  calls (`403`, except `GET .../coop/policy`); returns player list with `banned`.

### Notice token and mod endpoints

The mod carries no private key; the launcher fetches a notice token (`POST .../coop/notice-token`) and writes it to
`mod.json` (`strand_token`). Every mod route passes it in the `X-Coop-Token` header (never in the URL).

- **Token lifecycle:** valid 30 minutes unused, then 12 hours after the last read (a game that slept goes on where it was); minting a new notice token revokes
  the player's previous one; kick/ban revokes immediately. Last-read time flushes to `world.json` at most every 5
  minutes so tokens survive short restarts. Bad/expired token returns `403`.
- **Incremental `since=VERSION`:** `version` encodes process epoch and monotonic change stamp. An unrecognized or
  previous-process `since` returns `full: true` with all eligible items; otherwise `full: false` with changes since
  `since`.

- `GET .../coop/notices[?since=V]`: `format: 1`, `name`, `version`, `full`, `offer_old` (`yes`/`no`), `objects`
  (caller's local builds only, no imports): `id`, `kind`, `state` (`shared`/`held`/`kept`/`waiting`/`remnant`), `why`
  (`build`/`member`/`limit`; `choice`/`owner`/`server`; `you`/`owner`; or `""`). Kept reasons saved in `world.json`
  (`kept`).
- `GET .../coop/world-ids`: `format: 1`, `server`, `world`, `wait_ms` (`60000`), `untagged` (shareable untagged IDs for
  `world=server`).
- `GET .../coop/built[?since=V]`: `format: 1`, `version`, `full`, `wait_ms` (`3000`), `objects` (others' shared
  constructible structures, including imports; excludes own, roads, signs, cairns, bikes; each includes `builder_name`
  and `lp`), `removed` (last 4096 removals/unsharings remembered), `more` (full read capped at 2000). A `sendLike` (`>
  0`) bumps version so clients see updated `lp`.
- `GET .../coop/signs[?since=V]`: `format: 1`, `version`, `full`, `wait_ms` (`3000`), `signs` (others' shared signs `t`
  with `st`, `cm`; likes exposed as `cm.lp` here and in `findQpidObjects`), `removed`, `more` (full read capped at
  1000). A `sendLike` for a sign bumps version.

### World events

`POST .../coop/events` and `GET .../coop/events[?since=V]` (with `X-Coop-Token`):

- **Response of `GET`:** `format: 1`, `on` (`enemies`), `orders` (`cargo`), `version`, `full`, `wait_ms` (`2000`),
  `events` (others' events only; never caller's own). Global cap: 20000 active events across all kinds (`429` above).

- `mule`, `camp`, `gazer`
  - Payload: `key: N`, `value: V`
  - Rule: `enemies` (`403` if off)
  - Expiry / persistence: 1 hour (memory)
  - Special rules: Newest wins per `(kind, key)`.
- `rain`
  - Payload: `key: N`, `value: V`
  - Rule: `enemies`
  - Expiry / persistence: 1 minute (memory)
  - Special rules: Newest wins per `(kind, key)`.
- `replay`, `bosslife`
  - Payload: `key` (mission+fight / +part, or a gazer's key with bit 52 set), `value` (code / permille), for a gazer also `dealt` (permille this player took of it altogether)
  - Rule: `enemies`
  - Expiry / persistence: 5 minutes (memory)
  - Special rules: Newest wins per `(kind, key)`. A gazer said with `dealt`: what every player took adds up, `value` is the lower of the one said and what is left (at least 1), and
    who said it hears it too when others took more. A `gazer` event with its key ends the sum.
- `level`
  - Payload: `key` (52-bit online-ID hash), `value` (level)
  - Rule: Always allowed (even with `enemies=off`)
  - Expiry / persistence: 1 hour (memory)
  - Special rules: Used by structures and ziplines (`z`).
- `order`, `unit`
  - Payload: `order`: `key=MISSION`, `value=1|2|3` (start/success/give-up), `party` (`1..2^53-1`), `place: [x,y,z]`;
    `unit`: `key=MISSION|UNIT<<48`, `value=1`, `party`, `data: [packed,life,life]`. Story parties
    (`2^52 + mission`) may append `[item,name,flags,type]` for destination case creation; old three-value reports
    remain readable. Standard-order payloads retain the three-value limit. Story parties reject lifecycle events.
  - Rule: `cargo` (`403` if off)
  - Expiry / persistence: 1 day (memory)
  - Special rules: One entry per `(kind, key, party)`. Only the party starter may post start (`1`) or give-up (`3`)
    (`403` otherwise); any member may post success (`2`) or `unit`. Integer values preserved exactly.
- `caseready`, `finishask`, `finishvote` ([Shared story cases](features/group-orders.md#shared-story-cases))
  - Payload: `key` a mission id (`1..2^32-1`), `serial` (positive sequence), no `place`. `caseready`: `value` 0 withdrawn,
    1 under way, 2 at the destination, no `data`. `finishask`: `value` a question's number (`1..2^53-1`; 0 takes it back,
    without `data`), `data` 1 to 64 different unit numbers (`0..63`). `finishvote`: `value` that number (0 takes it back,
    without `data`), `data: [party]` of the asking player, or `[party, 1]` for a decline (a no; any other second number is
    refused). The server ignores a `party` and sets the sender's.
  - Rule: `cargo` (`403` if off)
  - Expiry / persistence: 1 day (memory); a reader counts a `caseready` for 120 s and a `finishask` for 60 s
  - Special rules: One entry per `(kind, key, player)`; an older or equal `serial` is refused (`409`). The caller's own
    entries are returned too (`own`), with `party`, `age` and `stamp` (the server's order); a `finishask` also with the
    asking player's `name`. Entries of linked servers are not exchanged.
- `supply`
  - Payload: `key` (online-ID hash), `value: 0`, `data: [m0..m5, r0..r5]` (integers `0..1000000`)
  - Rule: Paver rule (`offer_builds=yes`, `accept_offers=auto`, `build` allows)
  - Expiry / persistence: 180 days (`world.json` `supply`)
  - Special rules: One entry per `(key, player)` tagged with server `party`. Identical counts do not bump version. Cap:
    2000 structures/player (`429`).
- `wear`
  - Payload: `key` (online-ID hash), `value: 0`, `data: [durability (0..10000000), built (0|1)]`
  - Rule: Paver rule
  - Expiry / persistence: 2 minutes (memory)
  - Special rules: Cap: 256 structures/player (`429`). Authority chosen per structure among reports `< 60 s` old:
    builder (`built==1`, lowest `party` on tie), else lowest `party`. Only authority's entry is served, never back to
    authority.
- `orderdone` ([One hand-in for everyone](features/one-hand-in.md))
  - Payload: `key` a mission id (`1..2^32-1`), `value` (`1` handed in, `0` taken back), `data` empty or `[facility, state, limit]` (only with `value` 1;
    whole numbers: the facility's unit `0..1000000`, its connection `1..3`, the stars it may give `0..5`, `0` not known)
  - Rule: `cargo` (`403` `orders-off` when off; nothing is handed out then)
  - Expiry / persistence: 90 days, saved in the world file (`orders_done`)
  - Special rules: One entry per mission, party 0. The first to say it stays the sender. A later `1` adds the data: for the same facility the
    higher `state` and `limit` are kept, another facility or empty data changes nothing. `0` is taken only from that sender and stays as a `0` entry,
    so that everyone reads it. Read gives `age`, `name`, `own` and `data`; the sender's own entry comes back too. Cap: 1024 missions (`429` `event-limit`).
- `timer`
  - Payload: `key` (mission id shifted left 20 bits, or the timer id in the low 20 bits), `value` (the timer's state plus one:
    `0` not started, `1` running, `2` paused, `3` stand-by, `4` ended), `data: [timer id, limit s, elapsed s, display]`;
    the timer id must equal the key's low 20 bits, `display` is `0` none, `1` count down, `2` count up
  - Rule: `cargo` (`403` `timers-off` when it is off; nothing is handed out then)
  - Expiry / persistence: 30 seconds (memory); the mod says the timer again every second while it runs
  - Special rules: One entry per `(key, player)` tagged with server `party`, handed out with its `age` and the sender's
    `name`, never back to its sender. Cap: 16 entries/player (`429`); 60 says per 10 s/player (`429`).
- `cutplan`
  - Payload: `key` (52-bit hash of the cutscene row's play fact, or of its network when it has none), `value` (`1` an idle
    network's start, `2` a play fact, `3` the leader's cutscene is over, `4` and `5` as `1` and
    `2` when the leader's game has completed the order the scene belongs to, or could not read it), `data: [area, x, y, z]` (a whole area number -1..32000
    and the leader's place; an area number from 20000 up is the area plus 20000 and says the leader's move guard held, which
    the server passes on untouched, and an older mod reads it as another area and does not follow); a fifth number, when
    there is one, is the scene's transition integer as the leader's game set it (a whole number 1..1000000, `400` otherwise;
    passed on as it came; mod/cutfollow.h `scriptStart`)
  - Rule: `cutscene_skip` other than `each` and `cutscene_watch` other than `off` (`403` `cutplan-off`; nothing is handed out then)
  - Expiry / persistence: 30 seconds (memory); the mod says the plan again every 5 seconds while the leader's cutscene runs
  - Special rules: One entry per `(key, player)` tagged with server `party`, handed out with its `age` and the sender's `name`,
    never back to its sender. Cap: 8 entries/player (`429` `cutplan-limit`); 20 says per 10 s/player (`429` `cutplan-flood`).
- `fact`
  - Payload: `key` (52-bit FNV-1a hash of the fact's 16 GUID bytes, from `world/storyfacts_list.inc`; a fact not on the list is `400`), `value` (`0`/`1`; the one integer fact `0..100000000`), no data
  - Rule: `cargo` (orders), the same as the story state
  - Expiry / persistence: 90 days, saved in the world file
  - Special rules: One entry per fact, party 0. Merge: a rising fact (orders, earlier-demo flags, the integer) only rises; a scene condition is taken from the last writer, except within 3 s of the leader's write, which only the leader may change. Read gives `age`, `stamp`, `name`, `own` and `leader`; the sender's own entry comes back too. Flood: 400 says per 10 s/player (`429`).
- `orderclaim` ([Order gate](features/order-gate.md))
  - Payload: `key` a mission id (`1..2^20-1`), `value` (`1` this player holds the order, `0` lets it go), no data
  - Rule: `cargo` (`403` when off)
  - Expiry / persistence: 40 seconds (memory); the mod says a held claim again every 10 s
  - Special rules: One entry per `(key, player)`, tagged with server `party` and `since` (the stamp when the unbroken claim began;
    kept while the player says it again within 40 s). The holder of an order is the live claim with the lowest `since`, the lowest
    party on a tie (`world/orderflags.h` `holder`; the server does not refuse a second claim, the games read the holder). Read gives
    `party`, `age`, `since`, `name`, and the caller's own entries too. Cap: 16 entries/player (`429` `orderclaim-limit`); 30 says per
    10 s/player (`429` `orderclaim-flood`).
- `orderhide` ([Order hide](features/order-hide.md))
  - Payload: `key` a mission id, `value` (`1` hidden, `0` shown), no data
  - Rule: `cargo` (`403` when off); on read also the `orders` rule
  - Expiry / persistence: 120 seconds (memory)
  - Special rules: One entry per `(key, player)` with `party`, `stamp`, `age`; the latest stamp is the group's state (`orderflags::latest`); never back to its sender. Cap: 64 entries/player (`429` `orderhide-limit`); 30 says per 10 s/player (`429` `orderhide-flood`).
- `setting` ([Setting match](features/setting-match.md))
  - Payload: `key` a setting id (`1` difficulty; `1..15`), `value` `0..1000`, no data
  - Rule: none
  - Expiry / persistence: 120 seconds (memory); the mod says it again every 60 s
  - Special rules: One entry per `(key, player)` with `party`, `age`, `name`; never back to its sender; nothing is refused for a difference. Cap: 8 entries/player (`429` `setting-limit`); 20 says per 10 s/player (`429` `setting-flood`).
- `subtitle` ([Subtitle relay](features/subtitle-relay.md))
  - Payload: `key` (52-bit hash of the line's 16-byte key), `value` (`1` show, `0` remove), for a show `text` (valid UTF-8, no control characters but `\n`, at most 320 bytes, `400` otherwise), `speaker` (at most 64 bytes) and `data: [kind 0..3, word5, word6, mode 0..2]`
  - Rule: none
  - Expiry / persistence: 20 seconds (memory)
  - Special rules: One entry per `(key, player)` with `party`, `age`, `name`; never back to its sender. Cap: 8 entries/player (`429` `subtitle-limit`); 20 says per 10 s/player (`429` `subtitle-flood`).
- `titleflow` ([Title flow](features/title-flow.md))
  - Payload: `key` (52-bit session key, `1..2^52-1`; `1` default), `value` (`0` idle, `1` waiting, `2` ready for New Game, `3` start New Game, `4` gate Continue/Load, `5` allow Continue/Load), `data: [nonce, difficulty (0..4 or 255), save_type (0..15 or 255), save_index (0..999 or 1000)]`
  - Rule: `story_save=on` and `cargo=on` (`403` `titleflow-off` otherwise; nothing handed out on read when either is off)
  - Expiry / persistence: 60 seconds (memory); refreshed every 15 s while active on the title screen; removed on kick/ban
  - Special rules: One entry per `(key, player)` with server-stamped `party`, `age`, `stamp`, `own`, `leader` and `name`. When the server has an owner, only the owner may post phases `3..5` (`403` `titleflow-leader`). Older nonces for non-idle phases are refused (`409` `titleflow-stale`); identical repeats refresh expiry without bumping `stamp`. Caller hears own entries too. Cap: 4 sessions/player (`429` `titleflow-limit`); 20 says per 10 s/player (`429` `titleflow-flood`).
- `step`
  - Payload: `key` (mission id shifted left 32 bits, or the message hash; the mission id is 1..2^20-1), `value: 1`, no data
  - Rule: none (a record only; nothing replays it)
  - Expiry / persistence: 10 minutes (memory)
  - Special rules: One entry per `(key, player)`, handed out with `party`, `age` and `name`, never back to its sender. Cap:
    256 entries/player (`429` `step-limit`); 100 says per 10 s/player (`429` `step-flood`).
- `cutscene`
  - Payload: `key` (62-bit hash of the game's identity of the cutscene), `value` (state: `0` left, `1` in, `2` voted to
    skip, `3` waiting to start, `4` skipping by decision, `5` left after a decision), `data: [generation, flags, sequence,
    seconds in]`; `flags`: bits 0-1 kind (movie, realtime, acting), bit 2 skippable, bits 3-4 the sender's rule; the
    server ignores a `party` and sets bit 6 (the host) when it hands the entry out
  - Rule: `cutscene_skip` (`403` when `each`; nothing is handed out then)
  - Expiry / persistence: 2 minutes (memory); the mod says its state again every 5 s while it is in the cutscene
  - Special rules: One entry per `(key, player)` tagged with server `party`. A state replaces an earlier one only with a
    higher generation, or the same generation and a higher sequence (`409` otherwise); the same again keeps it. Cap: 16
    entries/player, a finished one (`0`, `5`) makes room (`429` otherwise); 24 says per 10 s/player (`429`). A kick
    removes the player's entries. Entries of linked servers are not exchanged.
- `cleared`
  - Payload: `key` (52-bit hash of the area and the whole-metre x, y), `value: 1`, `place: [x,y,0]`, `data: [radius, seconds left, area]`
  - Rule: `enemies`
  - Expiry / persistence: 300 s (memory only; not saved in `world.json`, not exchanged over links)
  - Special rules: A catcher's cleared sphere (`group_cleared`). `radius` 0 to 2000 m exclusive, `seconds left` 0 to 600, `area` an integer 0 to 65534, finite
    coordinates below 100000 (`400` otherwise). The read shows `age`; a receiver takes `seconds left - age` as what remains.
- `voidout`
  - Payload: `key` (52-bit area+cm hash), `value: 1`, `place: [x,y,z]`, `data: [radius, yaw, areaFlags]`
  - Rule: `enemies`
  - Expiry / persistence: Persistent (`world.json` `voidouts`, no TTL)
  - Special rules: Finite coords `

Zipline networks (`group_ziplines`) use normal `z` object upload/built/removal plus `level` world events (no new wire
type).

### Cargo, vehicles, hand-overs and deliveries

All endpoints require `X-Coop-Token` and respect `cargo=on` (or `together=on` for deliveries):

- **Vehicles left for others (`.../coop/vehicles`):**
  - `POST`
    `{"op":"park","kind":1\|2,"variant":0..63,"paint":0..4095,"x":...,"y":...,"z":...,"rot":[9],"area":N,"pid":N}` ->
    `format: 1`, `id` (`y`-prefixed). `403` when `cargo=off`.
  - `POST` `{"op":"take","id":ID}` -> `format: 1`; `409` if already taken, gone or own. First take wins; taker recorded
    in memory and logged.
  - `POST` `{"op":"back","id":ID}` -> `format: 1` (owner reclaims); `403` if not owner, `409` if gone.
  - `GET .../coop/vehicles[?since=V]` -> `format: 1`, `on`, `version`, `full`, `wait_ms` (`3000`), `vehicles` (others'
    only), `removed`, `more`. Caps: 4/player (5th evicts oldest own), 1000/world (oldest evicted), 7 days TTL, saved in
    `world.json` (`vehicles`).
- **Cargo handed over and vehicle loads (`.../coop/handover`, `world/handover.h`):**
  - `POST` `op`:
    - `offer`: `{"op":"offer","ref":R,"to":RELAYID\|"","me":RELAYID,"hash":N,"x":...,"y":...,"z":...,"area":N}` -> `id`
      (`h`-prefixed), `state: "open"`. Idempotent on `ref`; `409` if another offer is open, `429` past 4 active, `400`
      to self, `403` if `cargo=off`. For vehicle/cart loads, adds `"dest":"vehicle"\|"cart"` and requires non-empty
      `to` (`400` otherwise).
    - `accept`: `{"op":"accept","id":ID,"me":RELAYID,"x":...,"y":...,"z":...,"area":N}` -> `accepted` (first wins, `409`
      after; `403` if giver, wrong `to`, different area, or `> 10 m` away). For vehicle/cart loads: must carry matching
      `dest` (`409` mismatch), owner's vehicle within `15 m` in same area (`403` farther), and `"carrier":N` (stored as
      `onto`; repeating with a different carrier returns `409 handover-loaded`).
    - `withdraw` (giver): removes offer (`409` with `state: "accepted"` if already accepted).
    - `released` (giver): moves `accepted` -> `released` (`409` with `state: "void"` if timed out first).
    - `cannot` (giver): withdraws if `open`, moves to `void` if `accepted`.
    - `received` (taker): moves `released` -> `done`.
  - `GET .../coop/handover[?relay=RELAYID]` -> `format: 1`, `on`, `wait_ms` (`500` while active or directly offered,
    else `2000`), `mine`, `forme` (up to 32 open/taken offers; carries `dest` and `onto`).
  - State machine & timeouts: `open` -> `expired` (60 s); `accepted` -> `void` (2 min without release); `released` ->
    `lost` (7 days without receipt); ended entries pruned after 10 min. In-flight hand-overs finish even if `cargo` is
    switched off. The relay ID is the one the game says, except under `identity=keys`, where the server's own counts.
    Places are the games' own word; the server does not check them against the relay's record. Persisted in
    `world.json` (`handovers`).
- **Deliveries made together (`.../coop/together`, `world/together.h`, rule `together`):**
  - `POST` `{"order":MISSION,"number":N,"cases":C,"premium":B,"x":X,"y":Y,"z":Z,"helpers":[RELAYID,...],"me":RELAYID}`
    -> `credited` (`id`, `name`, `likes`) and `refused` (`id`, `why`: `self`, `not near`, `already credited`). `400`
    malformed or `> 16` helpers; `403` bad token or `together=off`; `409` unknown porter relay ID (`together-who`) or
    porter not within 30 m of `(X,Y,Z)` in last 60 s (`together-away`); `429` past 60 deliveries/hour.
  - `GET .../coop/together?me=RELAYID[&since=V]` -> `on`, `known`, `version`, `full`, `wait_ms` (`5000`), `credits`
    (`id`, `from`, `order`, `number`, `cases`, `premium`, `likes`, `with`, `age`).
  - Proximity uses server relay spots (`World::noteSpot`, 1 Hz, kept 90 s in memory): helper must be within 30 m of the
    delivery or within 30 m of the porter within 3 s during the last 60 s. Each helper is credited once per `(porter,
    order)` with `clamp(cases, 1, 10) + (premium ? 1 : 0)` likes (`getLikeHistory` type `together`). Credits persist
    7 days in `world.json` (`together`).

### Case ledger (`/coop/cases`)

`X-Coop-Token` identifies the caller. Both methods return `403` when `cargo=off`. The ledger is independent of
`/coop/handover`, which is still the offer flow for gear and orders. The earlier `/coop/cargo` endpoint was removed in v0.3.5 (404).

- `POST {"op":OP,"id":ID,"from":{"where":W,"holder":A},...}` returns
  `{"format":1,"case":CASE}`. Every movement except `make` needs `from`, including an empty `holder` for ground.
  A stale `from` returns `409 {"format":1,"code":"moved","case":CASE}` with the real case. Other refusals are
  `400` malformed input, `403` wrong holder, lease or proximity, `404` unknown or pruned case, and `429` caps.
- `make` takes `ref` (a nonnegative integer or a string of at most 64 bytes), `hash`, `item`, `life:[a,b]`,
  `where` (`ground` or `porter`), `x`, `y`, `z`, `area`, optional `yaw` (default 0), optional `mission`
  (default 0), optional `amount` (default 0 = the item's default) and optional `job` (1..4294967295: the run of a job whose
  crate it is, [A job's crates](../design/case-ledger.md#a-jobs-crates)) with `crate` (1..1000: which of the job's crates) and
  `start` (unix ms: when the caller began that run; 0 or left out: somebody else did). A crate that has been made in that run is
  given back as it is (`"existing":true`), and one that is gone for good is refused (`409 crate-gone`). Amount must be finite and within `0..1000000`.
  The server sets `owner` and a porter's `holder` to the caller's player account id.
  Repeating the same caller and `ref` returns that case's current state; after pruning it returns `404`.
  A story unit is made with a client-given `id` of the form `u<mission>.<unit>` (mission 1..4294967295 in decimal, unit
  0..63) instead of `ref`; `mission` must match the id, and `flags` (0..255) and `type` (0..255) are carried with it. The
  make is idempotent by id: the first caller's game makes the case, every later make of that id (any caller) returns the
  existing case with `"existing":true` and changes nothing. A case made by `ref` also answers `"existing":true` when repeated.
  The server retains the reference and counter so retries cannot recreate a retired case.
- MULE loot is made by `id: m<32 lowercase hex UUID bytes>.<round>`, `where: porter`, without `ref`. Rounds start
  at 0. A successful first claim advances that MULE's round and saves its restock deadline; an existing id returns
  its case with `existing:true`. An unavailable round returns `409`, code `mule-round`. `mule_restock_minutes`
  defaults to 120 minutes (0 opens the next round immediately). MULE cases are outside the ordinary case caps.
- Stolen cases use `put` to `where: mule`, `carrier: <MULE locator UUID>`. Their stored holder is the UUID and their
  carrier is empty. A case gathered from `ground` is taken when the reporting porter stands within 500 m of where it lay
  (`MuleGatherRange`: his game shows ground cases within 400 m of him), else `403 not-yours`. The reporting account is saved
  separately as custodian. A MULE is reported (`put mule`) only within 500 m of the reporting porter. The custodian may land
  it on the `ground` within 150 m of his porter or of where he last reported the MULE (it drops it where it walks). That account, or a game within 15 m
  of the last reported place, may report movement or a landing with `put ground`, `put post` or `put shelf`. Other games
  draw no copy while the case is on a MULE.
- A MULE's delivery is `put` to `where: post`, `carrier: post-<construction>-<slot>` (the MULE post's construction id and slot
  kind). A post case has no holder and every game near it reads it. It comes only from `mule`, `ground` (a case a MULE gathered
  between two reports) or another `post`, else `403 not-yours`. The custodian may land it within 250 m of the MULE's last
  reported place, also when its own porter walked on; a game whose porter is within 250 m of the MULE (the camp's new runner after
  a hand-over) may report it too. Other landings follow the MULE rules above (`403 far`). Its custodian, or a game within 15 m,
  reports a MULE taking it out again (`put mule`). Anyone takes it (`take`) within 30 m of it.
- `reserve` accepts ground, vehicle or cart cases within 10 m in the same area. A free case or the caller's existing
  lease receives a 10 s lease. Another player's unexpired lease refuses both reservation and take.
- `take` moves ground, post, or the caller's vehicle/cart/shelf load, to `porter` caller. Ground, shelf and server-named
  vehicle cases require 10 m in the same area; owner-local vehicle/cart cases use the holder and `from` checks
  because their saved place may predate driving.
  It clears the lease. Only the holder moves a carried case with the following operations:
  - `put`: `where` (`ground`, `vehicle`, `cart`, `shelf`) and a place; storage also needs `carrier`. The source
    may also be the caller's vehicle/cart/shelf; another holder's storage is refused.
  - `give`: `to` (the recipient's player account id) or `to_relay` (their relay id, 16 hex digits, as the games see each other; the server resolves the account, `404` when none), `dest` (`porter`, `vehicle`, `cart`), and `carrier` for a
    vehicle/cart. The recipient becomes the owner. Reach is 10 m, or 15 m for a vehicle, in the same area.
  - `deliver`: moves to `delivered`. For a story unit it also records `by` (the deliverer) and `delivered` (server
    time), and the case is final: every later operation on it answers `409 {"code":"delivered"}` with the case.
  - `lose`: moves to `lost` at the supplied place, with optional `mission`.
  - `gone`: moves to `gone`. A ground case instead needs a caller within 10 m in the same area, and destruction
    reports from two distinct accounts or one from its owner. The first non-owner report returns the ground case.
- Carrier ids contain 1..64 printable ASCII characters. Own vehicle/cart puts accept a saved owner-local carrier id
  (`+0x84`, decimal, below `0x1fffff`); their supplied place must be within 15 m (vehicle) or 10 m (cart) of the caller.
  Other vehicle ids must name that account's parked vehicle; named carts use their owner's place. Shelf puts use a
  facility name, `locker` when unknown, or `private-room`, with the supplied place within 10 m. Proximity uses the
  relay's last recorded place through `World::noteTravel`. A missing place refuses proximity operations.
- `release` drops the caller's own lease on the case (`200` with the case, also when they hold none); another
  player's lease is never touched. It takes no `from`.
- `POST {"op":"life","cases":[{"id":ID,"life":[a,b],"amount":N},...]}` validates the entire batch before changing it.
  Cases qualify when they are the caller's `porter` cases or are on the `ground` (any signed-in caller), at most 200
  per batch; any other case fails the batch with `403`, a missing one with `404`. A `ground` entry is applied only
  when its first `life` value is lower than the stored one and the second is equal: anything else for a ground case
  (a higher or equal value, a changed maximum) is skipped without an error, so it does not fail the porter entries,
  and its `amount` is ignored (the answer lists the stored case). Optional `amount` has the same bounds as `make`;
  omission preserves its current value. Condition and amount change together at most once per 5 s per case;
  an amount change alone also uses that limit. Faster reports return the existing values.
  The response is `{"format":1,"cases":[CASE,...]}`.
- `POST {"op":"hello","held":[{"id":ID,"hash":H,"life":[a,b]},...]}` returns
  `{"format":1,"answers":[{"i":N,"do":"keep|remove|adopt","case":CASE},...]}` (at most 200).
  `tag` may replace `id` (a story unit is named by `u<mission>.<unit>`); both are optional. An item without either is matched to a case of the same `hash` that the
  caller carries, or that their absence put on the ground and nobody has leased, each case to one item. `keep` names
  that case; a case their absence put on the ground goes back to `porter` caller. `remove` corrects a named case that is
  elsewhere, or a pruned id; `adopt` means a case the ledger does not know. Unknown and pruned answers omit `case`.
  Optional `where` (default `porter`) and `carrier` describe vehicle/cart/shelf records too. Untagged storage
  matches the same place and carrier. A kept stored case retains its place and carrier.
  Adoption leaves the case private; it does not create a ledger entry. Hello refreshes the caller's presence.
  Optional `job` is the run of a job the caller is in (0: none), with `start` as in a read; a crate of any other run is never matched.
  What a save holds ([design](../design/case-ledger.md#what-a-save-holds)): an item without `id` and `tag` may name the case it was when the save was
  written, `was` with `book`, the ledger's name. `keep` when the caller still has that case, else `remove`. `lying` lists what lies on the ground in the
  save, at most 200 of `{"id","book","hash","x","y","z","area"}`; the answer's `lying` has `{"i","do":"keep|remove","case"}`. `ended` in either means
  that the caller ended the case himself: what his save has of it is his, unless the journal has given it back. Entries of another `book` are left
  alone. Every answer names the ledger in `book`.
  Own things ([design](../design/group-story-save.md#keeping-your-own-things)): the request may add `own`, `{"undo":[BATCH,...],"take":{"batch","choice","fresh","apart","items":
  [{"hash","life","amount","where","carrier","slot","id"},...]}}`: what the player had in the save that another player's save replaced (up to 1000 items, and then `held` too).
  `choice` is `own`, `both` or `save`; `fresh` says that the save is still as it was taken; `id` names the case of this ledger the thing was (nothing is made for it: the ledger has it); `apart` false says that the group's cases are among the items. Each batch
  is carried out once per account. The answer carries `own` with `state` (`done`, `known`, `undone`, or `full` when there is no room), `kept`, `stored` (what stays in the lockers), `given`, `waiting`,
  `cases` (`{"case":CASE,"slot":N}`, to be made where they were) and `places` (`{"id":CASE_ID,"slot":N}`: where on the body cases the player has already belong) and, after an `undo`, `ended` (the ids of the cases those batches had made and that are over); an adopted item that becomes as worn as the player's own has `life` and `amount`. `undo` ends what the
  named batches made for the caller. A malformed `own` is `400`.
  Joiner cargo ([feature](features/joiner-cargo.md)): the request may add `origin` (`host-save`), `generation` (1 to 64
  characters of `A-Za-z0-9._:-`), `prefer` (`host`, `order`, `merge`: the player's standing answer, used under the rule
  `ask`), `answer` (`host`, `order`, `merge` or `timeout`, answering an open question) and, per held item, `amount` and
  `gear`. Only the first hello of a generation with an origin can put items aside. An answer then carries `first`,
  `do:"aside"` for an item put into the caller's stash (only untagged `adopt` items; the stash is saved before the answer
  is sent), `batch` and `aside` (the count). Under the rule `ask` with something to put aside, the answer carries
  `question:{"have":N,"order":N,"merge":N,"seconds":N}` instead and puts nothing aside until an `answer`; `decided` names
  the outcome once there is one. `{"op":"confirm","batch":"s1"}` says the game deleted that batch (restore needs it);
  `{"op":"restore"}` makes the caller's confirmed batches into cases of theirs with their condition and amount: a thing that lay in a private
  locker goes back into that locker (`shelf`), everything else to the porter. It answers `restored`, `stored` (how many of them went into lockers),
  `remaining` (no room yet), `waiting` (batches not confirmed), `cases`, and `places` (`{"id","slot"}`: the place on the body, where it is known). Rules: `joiner_cargo`, `joiner_cargo_fallback`, `joiner_cargo_gear`, `joiner_cargo_timeout_seconds`.
  `restore` with `batch` gives back that batch only, with `items` (`[1,3]`, numbers as `journal` lists them) those things of it.
  `{"op":"aside","ids":["c1a"]}` lets things the caller fetched that way wait again (`403 not-fetched` for any other thing, `403 not-yours` once
  somebody else has it).
- `GET .../coop/journal[?version=V][&where=1]` (`world/journal.h`): what happened to the caller's cargo and to the group's story: `version`, `lines` (the newest
  first, at most 300), `seen` (the last line the caller has read), `waiting` and `fetched` (the cases `aside` takes). With the version the caller has, `unchanged:true` and nothing else.
  A line has `id`, `ago` (seconds), `kind` (`taken`, `delivered`, `given`, `stolen`, `dropped`, `lost`, `gone`, `gear`, `fetched`, `aside`, `story`,
  `split`, `moved`), `mine` (the caller did it), `everybody`, `by` (a name, empty for a MULE or the time), `whom` (whose thing it was, when the caller did
  it), `hash`, `count`, `order`, `orders`, for `gear` `kept`, `made` and `waiting`, and `undo` (how many things can be given back) or `undone`.
  With `where=1` also `elsewhere`, at most 200: the caller's cargo that is not with them and the cases of orders under way, each with `id`, `hash`, `amount`,
  `where`, `order` and `unit` for an order's case, and either `who` has it or `x`, `y`, `z` and `area`.
  `waiting` lists batches: `batch`, `how`, `ago`, `ready` (the game has let go of them) and `items` (`n`, `hash`, `life`, `amount`, `where`, `carrier`, `slot`).
- `POST .../coop/journal`: `{"op":"seen","id":N}`, and `{"op":"undo","id":N}`: the things of a line `gone` or `lost` wait for whoever did it, once, within a
  week, under the rule `cargo_undo` (`403 cargo-undo-off`, `409 not-undoable`, `409 found` when somebody has picked up the lost case).
- `GET .../coop/cases?since=V&area=N&x=X&z=Z&r=R&job=N` returns `format:1`, `on:true`, numeric `version`, `full`,
  `more`, `wait_ms`, `cases`, `removed`, and `mules`. The complete MULE round metadata is included on every page:
  `[{"uuid":"...","round":1,"restock_in":7200}]`; the duration is remaining server seconds, independent of radius. Radius defaults to 1500 m and is capped at 3000 m. Selection uses area
  and horizontal distance, plus every `porter`, `vehicle`, `cart` or `shelf` case held by the caller anywhere. Omit `since` or use
  `0` for a full read. Each page contains at most 256 cases, in change order; continue with its `version` while
  `more` is true. A delta also removes cases that changed outside the reader's area/radius and pruned ids.
  Poll after `wait_ms`: 500 during the caller's lease or for 10 s after a give involving the caller, otherwise 3000.
  Optional `job` (0..4294967295) is the run of a job the caller is in, 0 for none: a run's crates stay while anyone is in it,
  and are `gone` with the last one out. Whoever began it adds `start` (unix ms); another `start` for the same `job` is another run, and what
  was left of the one before is gone. With a `job` the answer has all of that run's crates, however far away, names the run (`job`) and says
  which of its crates have been made so far, those that are gone too (`made`: their numbers).

Each case has `id` (`c` plus a base-36 counter, never reused), `hash`, `item`, `life:[a,b]`, `amount`, `owner`, `where`,
`holder`, `carrier`, `x`, `y`, `z`, `yaw`, `area`, `mission`, `unit` (-1 unless a story unit), `flags`, `type`, `by`, `delivered` (0 unless a delivered story unit), `dropped`, `lease`, `until`, `made`, `changed`, and `stamp`; a job's crate has `job` and `crate` too.
`holder` and `carrier` are empty when not applicable. Times are server seconds. States are `ground`, `porter`,
`vehicle`, `cart`, `shelf`, `mule`, `post`, `delivered`, `lost`, and `gone`. Storage retains both holder and carrier.
Caps are 200 live cases introduced by one account and 20000 live cases per world. Gifts do not reset the introducing
account's cap. `gone` and `delivered` records remain for 600 s, then are pruned; delivered story units are kept (at most 20000, the oldest dropped first) so a unit is never made again.

`case_absent_seconds` defaults to 600 s (0 keeps carried cases forever). On timeout, a porter's cases become ground
at their last recorded place, with ownership preserved and `dropped` set; anyone may take them. Hello before expiry
keeps them; vehicle/cart/shelf cases stay in storage throughout absence. Hello after expiry keeps those nobody took (they go back to their porter) and removes the others. Stored under `cases` in `world.json`, including idempotency references and feed removals.
Leases are cleared on restart. Older world files without `cases` load an empty ledger; saved cases without `amount`
load with amount 0 (the item's default).

### Chat, map, pins, travel, board, colours and statistics

All require `X-Coop-Token`:

- **Text chat (`.../coop/chat`, rule `chat`):** `quick` in the answer to `GET` says that the ready lines of the quick chat are taken; with the rule
  `chat=quick` they are all that is, and `on` is false.
  - `GET [?since=N]` -> `format: 1`, `on`, `wait_ms` (`2000..10000` scaled by crowd), `next`, `lines` (max 50: `n`,
    `name`, `text`, `colour`, `from`: the player's number, the `id` of the travel answer's `here`, by which a game leaves out
    whom its player silenced). Omitting `since` returns no history.
  - `POST {"text":...}` -> `format: 1`, `n`. `403 chat-off`, `400 chat-text` (1–160 valid UTF-8 chars, no control
    chars, trimmed), `429 chat-rate` (max 5 lines per 10 s). Last 200 lines kept in memory only; every line logged to
    `--log`.
- **Reports (`POST .../coop/report`, `world/reports.h`):** `{"player":RELAY ID,"why":"words|play"}` or `{"job":ID,"why":"words|broken"}` with the
  notice token -> `format: 1`, `again` (the caller said that before). `400 report-form`, `404 report-whom` (nobody or no job like that, or the caller
  himself), `429 report-rate` (10 per player per hour). One entry for each player or job and reason; for `words` about a player it keeps their last 10
  chat lines. Kept in `world.json` until the owner closes it, at most 300 and 90 days.
- **Players on the map (`GET .../coop/map[?x=&y=&area=]`, rule `map`):**
  - Returns `format: 1`, `on`, `wait_ms` (`2000..30000`), `players` (up to 128 local relay players placed in last 5 s;
    `id`, `name`, `x`, `y`, `z` in game metres Z-up, optional `yaw` radians and `area`). Under `identity=keys`, omits
    caller and honors `show_others`/friends. Memory-only; excludes linked players.
- **Map markers (`.../coop/pins`, `world/pins.h`, rule `map`):**
  - `POST {"pins":[{"x","y","z","area","group","point"},...]}` -> `format: 1`, `pins` count. Replaces caller's set. Max
    50 pins, unique `(group 0..4, point 0..9)`, finite coords within `±100 km`, optional `area 0..65535`. `400` bad
    form, `403` bad token or `map=off`, `429` past 30 sets/minute.
  - `GET [?x=&y=&area=]` -> `format: 1`, `on`, `wait_ms` (`3000`), `players` (others' sets from last 60 s, nearest
    players first when `x,y` given, whole sets only, max 128 pins total). Memory-only; evicted on kick/ban; honors
    `show_others` under `identity=keys`.
- **Travel to another player (`.../coop/travel`, rules `travel`, `travel_cases`, `travel_cooldown`; requires
  `identity=keys`):**
  - Without `identity=keys`, answers `on: false` (`wait_ms: 10000`) and refuses travel. Linked players cannot travel.
  - `GET` lists up to 128 eligible players (`id`, `name`) and drains up to 4 private notices (`"Name is travelling to
    you"`). `here`: up to 128 of everyone else the relay heard in the last 10 s and who sees the caller (`show_others`), with
    `id`, `name`, `metres` (to ten; absent on another map, and where both `map` and `travel` are off) and `why`: `""` they can be gone to, else `rule` (travel is
    off), `friends`, `region`, `you` (the caller's own state) or `busy`; `likes`, `walked` (metres) and `pieces` from their
    [porter profile](#porter-profiles) once their game has told one.
  - `POST {"play":true,"vehicle":false,"cases":0}` reports state (1 Hz; `cases: -1` unreadable refuses travel; `"open"`: others can come to
    this player, also while they rest, ride or carry; left out: in play and on foot). Adding
    `"target":"RELAYID"` requests travel: checks both players' states and relay positions are `<= 3 s` old, same known
    region, `travel` rule (`everyone` or mutual `friends`), mutual `show_others`, carried-case limit, and consumes
    cooldown before returning destination and limit (`400`/`403`/`429` on refusal). State/cooldowns are memory-only
    (survive disconnect/token renewal, reset on server restart). The target gets a private notice even when chat is
    off. An approved travel is an attempt: the requesting mod can still reject the landing. State reports are
    assertions by an authenticated mod; this is not an anti-cheat system.
- **Delivery board (`.../coop/board`, `world/board.h`, rule `board`):**
  - `POST {"orders":[...]}` replaces caller's snapshot (max 64 orders; `id` hex, `number`, `destination`, `cargo`,
    `weight`, `premium`, `grade`; unresolved fields `"unknown"`, `-1` or `null`). Rate limit: 1 changed post per 10 s
    (`429`); empty array clears row; strict field/control-char/size validation.
  - `GET` -> `format: 1`, `on`, `wait_ms` (`10000`), `self`, `players` (max 1024, memory-only). Refreshes caller's own
    60 s TTL (others' reads do not). `403` on POST and `on: false` when `board=off`. Not saved or linked.
- **Player colours (`GET .../coop/colours`, `world/colours.h`):**
  - Palette 1 assigns 8 indices (`blue`, `orange`, `purple`, `green`, `pink`, `olive`, `coral`, `teal`) round-robin on
    first join, persisted with relay ID in `world.json`. Selected via `POST .../coop/notice-token` (`colour`, and under
    `identity=none` decimal `relay_id`; latest claimant owns a relay ID under `none`).
  - `GET .../coop/colours` -> `format: 1`, `palette: 1`, `wait_ms: 5000`, `players: [{"id":"...","colour":0}]` for
    accounts placed by the relay in the last 5 s (no names or coordinates; works with `map=off`). Chat lines carry the
    sender's colour index at send time. Not linked.
- **Player statistics (`GET .../coop/stats`, `world/stats.h`, rule `stats`):**
  - Returns `format: 1`, `others`, `top: 5`, `boards` (`stat`, `label`, `leaders` top 5 with
    `name`/`value`/`rank`/`own`, `me`). 16 counters capped at `10^12`, 256 FIFO replay markers per player, persisted in
    `world.json` (`stats`). Presence travel (`walked_cm`, `driven_cm`, `played_ms`) counted under `identity=keys` only
    (step `<= 5 s`, same area, not private room/teleport/mode-switch, `<= 15 m/s` foot, `<= 100 m/s` driving).

### Route challenges, collections and live web dashboard

- **Route challenges (`/coop/challenge*`, `world/challenges.h`, rule `challenges`):** replays submitted `DST1-...`
  tracks through `mod/route.h` `verify` before recording on best-time boards, persisted in `world.json` (`challenges`);
  a track marked as made in test mode goes to the challenge's separate test-mode board (`test_board`).
  Full protocol in [route-challenges.md](features/route-challenges.md).
- **Collections (`POST .../coop/collection`, `POST .../coop/import`, `world/collections.cpp`, `world/collection.h`,
  rules `import`, `import_cost`):** exports 1–200 local builds (selected IDs or within 1–2000 m of relay spot) as a
  `DSK1-...` string. Imports validate whole (`400`), enforce the 4000 hard cap (`403`), check `spread` (`too-close`),
  and resolve `"place":"here"` via relay spot/heading (within 10 min) and nearest known object within 1.5 km (`409` if
  unavailable). Owned by the importer for limits/withdrawal/review/likes/export, but served to every game (including
  the importer's) under `collectionBuilderId` (`lookup`: `Name · collection`). World file stores `collection` source
  and `cost` (when `import_cost=materials`). Full format in [formats.md](formats.md#the-dsk-string-dsk1).
- **Live web dashboard (`GET /dashboard`, `GET .../coop/dashboard`, `POST .../coop/dashboard-token`,
  `world/dashboard.cpp`, rule `dashboard`):**
  - Bundled HTML/JS at `/dashboard` (zero external fetches; text-only DOM; `Cache-Control: no-store`,
    `X-Content-Type-Options: nosniff`, `Referrer-Policy: no-referrer`, `X-Frame-Options: DENY`, same-origin CSP, no
    CORS).
  - Auth: owner signed call on `GET .../coop/dashboard` or `POST .../coop/dashboard-token`; under `dashboard=players`,
    signed player `POST .../coop/dashboard-token` or notice token in `X-Coop-Token`. Browser tokens expire after 30 min
    unused / 15 min idle, memory-only, revoked on kick/ban.
  - Data: online relay players + 5 s fresh coordinates (respecting `map` and `show_others`), up to 2000 structures
    (owners also see held/kept; levels from `level` events), up to 200 recent events, up to 200 chat lines (`chat=on`),
    TCP connections and 250 ms relay health snapshot.
- **Group story state (`GET .../coop/story-state`, `world/storystate.h`, `world/dashboard.cpp`, rule `dashboard`):**
  the story orders, who is under way or ready, open early-finish questions and cutscene votes with their deadlines, the
  story units of the case ledger, typed blockers and the reader's options, as one document (format 1;
  [design](../design/group-story-state.md)). The dashboard's credentials and rule decide who reads it (`403`
  otherwise). Players are named by party, never by account. `?since=VERSION` (the `version` of the last answer) answers
  only `{"format","version","revision","changed":false,"wait_ms"}` while the group's state is unchanged.

### Jobs (`/coop/job*`)

Jobs ([jobs.md](features/jobs.md)): pieces of play anyone can start, run alone, as a convoy (a team, `coop` in the
format) or as a race. The server (`world/jobs.h`, `world/jobs.cpp`, saved in the world file as `"jobs"`) keeps every
published version (at most 20 a job; 500 jobs a world, removed ones included; 50 live jobs a player), boards by **rules
digest** (renaming a job keeps its board, moving a checkpoint starts a new one), likes, the runs (the last 1000 that
ended) and their events and tracks. It reads a job only through the mod's own core (`mod/jobs.h`: the parser, the canonical form, the digest, the
`DSJ1-` paste string, the `DJT1-` track and the `Runner` that replays it), so a game and the server never disagree on
what a job says. A route challenge's `DSR1-` line publishes as a one-stage job; the challenges stay as they are. Policy:
`jobs`, `job_actions`, `job_saves`, `job_fallback`, `job_board`, `hostile`, `hostile_damage`, `hostile_hit_cap`, `hostile_budget`, `hostile_round_blood` ([server rules](../hosting/server-rules.md)).

Calls (under the secret prefix; bodies checked whole, an unknown field is 400):

| Call | Who | What |
|---|---|---|
| `GET jobs?sort=new\|runs\|likes\|near&x=&z=&mode=coop\|race\|hostile&search=` | anyone | the list and `policy` ([fields](#job-call-fields)) |
| `GET job?id=&version=` | anyone (a removed job: its author, its runners, the owner) | `job`, `digest`, `paste`, `tier`, `traps` |
| `POST job-token {"player","publish"}` | signed under keys | a **job token** ([below](#job-call-fields)) |
| `POST job-trial {"player"?,"job"}` | as `job-publish`; rule `open_play` | a draft for others to try: `{"id","digest"}`, an id that begins with `try`. Only `GET job?id=` reads it and `GET jobs` lists it under `trials`; each account has one, for 3 hours, in memory; one every 5 s. No runs, boards or likes |
| `POST job-build {"id"?,"rev"?,"job"?,"at"?,"chosen"?,"leave"?}` | as `job-publish` | one job built by several at once. Without `id`: opens it with `job` (the draft's text). With it: `rev` is the revision he has, `job` his draft on top of it. Answers `{"id","rev","tail","by","mine","who"}` and, when he is behind, the newest `job`; his is not taken then. `at` `[x,y,z,heading]` and `chosen` (ids) are told to the others in `who`. `GET jobs` lists open ones under `builds`. In memory, gone 10 minutes after the last call; 64 at most |
| `POST job-publish {"player"?,"job"}` | job token with `publish`, or a signed call | a new job or version ([below](#job-call-fields)) |
| `POST job-remove {"player"?,"id"}` | its author, or the owner (signed or with their job token) | hidden from the list; boards and runs stay readable to their players |
| `POST job-like {"player"?,"id"}` | token or signed | one like a player and job, at most 500 a job |
| `POST job-run-start {"id","version","digest","mode","team"}` | token or signed | `run`, `server_ms` ([below](#job-call-fields)) |
| `POST job-run-event {"run","events"}` | the run's player | the run's events; answers the server's `stamps` |
| `POST job-run-result {"run","outcome","ms","events","track","score"}` | the run's player, once | `verdict`, `place`, `likes`, a convoy's members; a hostile run's `score` |
| `GET job-board?id=&digest=` | anyone | ten rows: name, ms, verdict, when, mode, the convoy's names, a hostile run's `score` |
| `GET job-best?id=&digest=&mode=` | anyone | the best run of a mode (default `race`) with its track: `name`, `ms`, `mine`, `track` (`DJT1-`); on a public server the best the relay saw. `404`: nobody finished it yet, or the server shows no boards |
| `GET job-runs` | the player (token or signed) | their runs with their events, stamps, track and a refusal's reason |

<a id="job-call-fields"></a>Details of the calls:

- **`jobs`:** each entry has id, version, digest, name, text, the author's name, modes, team, tier, traps, length, runs,
  likes and the best three; `policy` has `jobs`, `job_actions`, `job_saves`, `job_fallback`, `job_board`, `hostile`, `hostile_damage`, `hostile_hit_cap` and `hostile_budget` (an older server has none of the last three: `stamina`).
- **`today` in `jobs`** (rule `open_play`): the job of the day (UTC): `id`, `left` seconds, `players` who did it since it began, and `board`, its three best of today (`name` and `ms`, or `points` for a match).
  Which one it is follows from the day and the jobs' ids, so it is the same for everyone and after a restart; one published today waits until tomorrow.
- **`week` in `jobs`** (rules `open_play` and `job_board`): the porters of the week, from Monday 00:00 UTC: `left` seconds, `players` with points, `rows` the ten best (`place`, `name`, `points`, `jobs`, `wins`,
  `best`, `made`), and `me` the same for whose job token or signature asks. Worked out each time from the runs, matches and boards that are kept anyway, so nothing new is stored: a job
  done is 10 points, once a day each; a match won 15, at most ten a day; a best run set this week that beats somebody 25; each other player who did a job is 2 for its maker, at most 40 a job.
  Removed jobs count for nothing, and a public server counts only what its boards show. `goal` is the [goal of the week](features/porter-level.md#the-goal-of-the-week): `points` of `target`, `met`, `helped` (how many), `me` (whoever asks did).
- **`porters` in `jobs`** (rule `open_play`): the [porter level](features/porter-level.md): `me` with `points` and `deeds` (counts by `common/porterlevel.h`'s keys) for whose job token or signature asks; with the rule
  `job_board` also `here`, the `points` of everyone whose game told its place in the last minute by `id` (the number on the relay, as text), and `best`, the ten with the most points (`id`, `name`, `points`). Level and title follow from the points.
- **Sides in `jobs`** (rule `open_play`, [sides and quest lines](features/factions.md)): `porters.me.side` with `faction` (`""`: none), `standing`, `change_in` seconds and `earned` (what was done for each); `faction` and `standing` with everyone under `here` and `best`; `week.sides`: `id`, `points` and `players` of each since Monday; `week.lands`: `id`, `side` and `points` of each land a side holds (`common/lands.h`; seven days).
  A job has `faction` and `after` (with `after_name`) when its document has, `mine` for its maker, and `locked` (`faction` or `after`) for whoever may not begin it alone; `job-run-start` without a convoy answers 403 then.
- **`job-faction`** (`POST`, job token, `faction`: `bridges`, `mules`, `drowned` or `none`): the side that player plays for from now on; answers with the same as `porters.me.side`. 403 within three days of the last choice.
- **`crews` in `jobs`** (rule `open_play`, [crews](features/crews.md)): `rows`, the twenty with the most points since Monday (`id`, `name`, `mark`, `lead` and every other player by their number on the relay as text, `open`, `players`, `here`, `points`, `asked` for whoever waits for its answer);
  `invites`, those that asked this player along, with `by`; and `mine`, for who belongs to one, also with `place`, `leads`, `members` (`id`, `name`, `here`, `lead`, `points`) and, for who leads it, `asks` (`id`, `name`). `porters` has `crew`, the mark, with everyone under `here` and `best`.
- **`job-crew`** (`POST`, job token or signature): `do` is `make` (`name`, 3 to 24 characters; one a minute), `join` (`id`; into a closed one it asks), `no` (`id`; turns an invitation down), `leave`, `invite` (`who`), and for who leads it `take`, `refuse` and `out` (`who`), `open` and `closed`.
  The owner of the server has `away` (`id`): that crew is gone. Answers with `crews`; 403 with why, in words for the player.
- **`event` in `jobs`** (rules `open_play` and `job_events`, with a job on the list that is [fit for one](features/world-events.md)): the next world event: `id`, `name` and `digest` of its job, `mode` it is played in (`coop`, or `race` for a match between the sides), `start` (Unix seconds), `in`
  seconds until then, `every` seconds, `signed` (how many), `who` (the first 32: `id` on the relay as text, `name`) and `me`. It stays for a while after its start, for who is still on the way.
- **`job-event`** (`POST`, job token, `start` and `on`): signs that player up for the event of that time, or off again; answers with `event`. 404 when there is none at that time.
<a id="places"></a>

- **`places`** (`GET`, rule `homes`): the [places that stay](features/places.md): `serial`, `homes` (how many each player may have), `owner` for whoever owns the server or hosts the group (`--host-account`), and `places`, each with `id`, `name`, `by`, `hub`, `mine`, `version`, `region`, `at` and `metres`; `crew` when it is open to its maker's crew, `may` when whoever asks may change it, `last` when one of the crew changed it last (their name). With
  `since=SERIAL` of the last answer and nothing changed: `same` and no list. 404 while the rule is 0.
- **`place`** (`GET`, `id`): one of them and its `job`, a job document of what stands there.
- **`place-put`** (`POST`, job token for publishing or signature): `job`, a document or a `DSJ1-` string, and `id` to change one's own; `hub: true` is for the owner or whoever hosts; what a place is, it stays when it is changed. Whatever does not stay is taken out (`left`: how many). One in 5 s, 48 KB each. One of the crew it is open to
  changes it the same way, within 60 m of where it is. `version`: the one that was opened; 409 when it was changed since.
- **`place-crew`** (`POST`, `id`): for whoever made it. `crew: true` opens it to the crew they are in now, `false` closes it; `back: true` brings back what they had put there before one of the crew changed it.
- **`place-remove`** (`POST`, `id`): for whoever made it, and the owner.
<a id="people-on-the-way"></a>

- **`walks`** (`GET`, `x`, `z`, `region`; rule `passers`): the paths [people walk on](features/passers.md) within 1,500 m, the nearest 40: `walks`, each with `id`, `region` and `points` (`[x, y, z]`, y up), `passers` (how many people at most near one player) and `now`, the server's time in milliseconds. 404 while the rule is 0.
- **`walk-put`** (`POST`, job token or signature): `region` and 2 to 48 `points`, 140 to 420 m long, its ends 90 m apart. `kept: false` where somebody walks already. One a minute from each player; nothing of who sent it is kept.
- **`favour`** (`POST`, job token or signature): something was taken along for somebody on the path `walk` to `to` (`[x, z]`), 20 to 2,000 m from it: `counted` says whether it is a delivery more on that player's [porter level](features/porter-level.md) (20 a day). 429 before a minute is over, or sooner than anybody gets there.
- **`running` and `trials` in `jobs`** (rule `open_play`): `running` has the runs under way that take others (`team`, `digest`, `name`, `mode`, `since` seconds, `players`), told by
  their members' JobJoin with the state running and gone 25 s after the last; `trials` the drafts tried with others.
- **`job`:** `job` is the canonical document, `paste` its `DSJ1-` string.
- **`job-token`:** runs and likes for that player, publishing too when `publish` is true (opt-in); the notice token's
  lifetimes; never accepted for anything else. The game sends it as the header `X-Coop-Job-Token`.
  The launcher requests publishing scope only with its [job publishing opt-in](launcher.md#job-publishing-opt-in).
- **`job-publish`:** a JSON document, a `DSR1-` line or a `DSJ1-` string; the server sets `id`, `version` and `author`
  (the player's name as [player text](formats.md#player-text), at most 24 characters; `Porter` when
  nothing is left); a job with the id of one of the player's own is its next version; one a minute; refused above
  `job_actions`, with a save-changing action while `job_saves` is off, with `arena` while `job_fallback` is off.
- **`job-remove`:** a job the owner removed stays removed: its author's next version is refused (403). A job its
  author removed is shown again by their next version. Removed jobs do not count against the 500 and 50 limits; when
  the world holds 500 jobs, a new one purges the oldest removed job with its runs and boards.
- **`job-run-start`:** `team` is the convoy id of a start together (`Runner::teamId`, 0 alone); members of one convoy
  join within 10 s and share the first one's server start; one start every 5 s a player (429); a new start ends the
  player's open run as `abandoned`. Mode `hostile` (a hostile race,
  [jobs.md](features/jobs.md#hostile-mode)) is refused while the policy `hostile` is off and with `team` 0; it is
  refereed and ranked as a race.
- **`job-run-event`:** events `{"seq","kind","arg","ms"}` (kinds `started`, `checkpoint`, `stage`, `trigger`,
  `delivered`, `objective`, `breach`, `area_in`, `area_out`, `finished`, `failed`, `points`, `out`, `raid`, `talk`, `pick`,
  `lead`, `arrived`; `arg` as the convoy's JobEvent carries it); one call a second, the sequence rising, no `ms` ahead of
  the server's clock. What only the others in the run need (a trap's state, shoves, strands, who was caught, how far an
  escort is) is not reported; a call with a kind that is not in this list is refused as a whole.
- **`job-run-result`:** `finished`, `failed` or `abandoned`; a finished run carries its `DJT1-` track and is refereed.
  `score` is optional (null or missing: none) and only for a run in mode `hostile`: `hits_landed`, `hits_taken`,
  `boss_damage_milli`, `boss_total_milli`, `boss_share_bp` (null: no boss damage observed) and `ms`
  ([bounds](features/jobs.md#result-scores)). A score outside its bounds refuses the result (403).
  A refusal of the result's events (403) ends the run as a referee's refusal does. Only a finished run the referee
  took keeps its track (in the encoder's spelling); a failed, abandoned or refused one keeps none.

**The referee** (a finished run): (1) the track is replayed through the mod's `Runner` (`mod::jobs::verify`: the
checkpoints, the corridor with its grace, the speeds, the stages, the time limit and the rules a track shows) and the
claimed time must match it within 3 s (a convoy member's track does not finish alone: their claimed time must be its
span from the start within 3 s, penalties added). A track does not show that somebody went down, was caught or put the
cargo down: in a job where a rule costs time a longer claim is taken, and what it is longer by (in whole seconds) counts
as penalties. In a points match the score may be no more than all that gives points can give in the time since the start
(`mod::jobs::pointsMost`). A suspended stretch is refused unless the job uses the allowed
fallback, where it is taken only where one of the job's `arena` triggers fires, ending within 30 min and 250 m (on
the ground) of where it began, or the job is a story job's Boss Battle replay (within 30 min; its replay finishes
only at the track's mark of the boss beaten); (2) the server's clock: the result may not arrive sooner than the line's length at 60 m/s after
the start, nor carry a track longer than the time since, nor claim a time shorter than the line's length at 60 m/s (1,000 m/s in a job with leaps, jets, forces, giants or monsters to ride); a
convoy needs `team.min` players started together; (3) under identity `keys` the relay's place of the runner (once a
second, by the relay id of their key) must lie within 30 m of the track's place at the same server time for 90 % of the
samples, over the whole track (to the finish for a race, to the last point for a convoy member). All three: `verified`; no relay places (identity `none`, or not on the
relay): `track-only`. A race started together then ranks by the server's own finish stamp from the common start (its
penalties added); a free start keeps the replayed time. A refusal is 403 with the reason and **ends the run** (kept in
the player's runs, never on a board). A public server's race boards rank only `verified` runs; a friends server shows
every run. Convoy finishers each get the board place and one like (saved in the game's like history), at most one every
10 min a player and once a player and job version; the convoy's names list each player once, at most 32.

What the world file keeps of jobs is bounded so that it stays far below the 512 MB the server reads: a run's first
128 events (the rest are checked, not kept), board rows without events, track or stamps and at most 5000 of them on all
boards together (the oldest row goes first), and the documents' text and signatures at most 32 MB a server and 2 MB an
author (403 above). A damaged entry, run, board row or publish time in the world file is skipped, and the server logs
how many, instead of refusing to start; names, convoys, events and likes past these limits are trimmed.

The replay allows 0.5 m for half-metre track rounding when entering zones. A free start uses the opposite
tolerance when leaving the start zone so the first running sample still counts if it rounds onto the boundary.
Free starts report `team: 0`; a relay convoy id alone does not indicate a countdown. The game uses exact zones.

Not stopped: a modified game that tells the relay plausible places while doing something else. Jobs are not carried
over an OpenStrand link. The dashboard lists the jobs with their geometry, and its job editor ([jobs.md](features/jobs.md#the-web-job-editor)) publishes with the browser token: `job-publish` accepts a dashboard token in `X-Coop-Token` (no other job call does). Tests: `world/jobs_test.cpp`
(the store, tokens, policy, runs, clocks, relay, boards, limits, persistence; 48 mutants in `test_mutants.py`) and
`world/test_jobs.py` (the real server over HTTP, with the digest and the track encoded in Python).

### Story checkpoint API

The store in `world/storysave.h` keeps opaque checkpoints beside the world file in `<world-file>.story-save`.
The server never parses or trusts checkpoint contents. The portable client in `launcher/storysave.{h,cpp}` checks
the completed size, SHA-256 and checkpoint container before returning bytes. It writes only to a caller-supplied
temporary file. Installation through `saves::install` replaces the host's Steam account id inside the encrypted block
with the receiver's account id.

All calls use the group prefix. Reads require membership (the owner may also read); under `identity=keys` the
player's key signs the exact request. Under `identity=none` the group key and member's account identify the caller,
as with other member calls. A signed read acts only for its signer, and banned accounts are refused. Owner changes
always require the server owner's signed key, including under `identity=none`. Signature replay checks, per-player
request limits and socket address limits apply to every chunk. No store metadata or bytes appear in the dashboard,
logs or traces. The public policy still describes the two story rules.

| Call | Request | Response |
|---|---|---|
| `GET /coop/story-save?player=ACCOUNT` | Player of the group (members only where `build` is not `everyone`) | Metadata and `next_generation` |
| `GET /coop/story-save-range?player=ACCOUNT&generation=G&offset=N&size=S` | As above; decimal byte range | Raw `application/octet-stream`, exactly S bytes |
| `POST /coop/owner/story-save` | Signed JSON operation below | Metadata, `complete` and `offset` |

Metadata contains `generation`, `size`, lowercase `sha256`, sanitised `title` (at most 160 UTF-8 bytes), `created`
(UTC seconds) and `age` (nonnegative seconds). An empty store has generation and size zero and an empty hash/title.
`next_generation` is the durable highest committed generation plus one, including after removal. A range is at most
262144 bytes and must fit entirely inside the current checkpoint or the latest retained covered checkpoint; an unavailable generation returns `409`. There is no
endpoint listing retained checkpoints. `story_save=off` returns `403` for reads and uploads, preserving the store.

Owner operations:

```json
{"op":"begin","generation":1,"size":12345,"sha256":"<64 lowercase hex digits>","title":"Header title text"}
{"op":"chunk","generation":1,"sha256":"<same hash>","offset":0,"bytes":"<lowercase hex, at most 262144 decoded bytes>"}
{"op":"remove"}
{"op":"forget_finished"}
{"op":"shared_story","shared":true}
```

Completion-capable servers advertise `story_finish_host: true` in `/coop/policy`. `begin` optionally accepts a
`coverage` object of at most 1024 encoded bytes. The server keeps and returns it opaquely, with the same owner
authorisation and atomic commit as the bytes. The current launcher uses format 1: `instance`, host `playthrough`,
`server`, `timeline`, positive `sequence`, optional display name `host` and 1..32 distinct completed story-order ids in `orders`.
Metadata optionally includes `coverage`; the description also includes `finished`, the full metadata of the
latest covered publication. The server retains it within the existing three-save limit even as ordinary newest
saves arrive. A missing `coverage` or `finished` never implies a completed order. Earlier clients ignore these
fields. `forget_finished` clears all completion coverage while preserving checkpoints and the generation high
water mark; the host launcher uses it after a timeline reset. Guests stage verified, re-signed bytes outside
active saves and use the ordinary next-start adoption transaction.

`shared_story` is how the host's launcher says whether the host plays the group's one shared story (`true`) or each player their
own (`false`); it needs `story_save=on` (`403` otherwise) and the owner's key, and a non-boolean `shared` is `400`. The story save
description reports it as `host_shared` (false until the host's launcher says so; it is not kept across a server restart, the launcher
says it at every host start). A first-time joiner with no host save on the server joins the group's playthrough when it is true.

`begin` accepts one checkpoint of 1..16777216 bytes; the existing 4 MiB HTTP body limit stays unchanged. A generation
is a positive signed 64-bit integer below INT64_MAX. Older generations, conflicting reuse of a generation and
uploads older than the active upload return `409`. A resend of the current hash and size is a no-op. Repeating a
matching `begin` resumes the active upload at `offset`; repeating a received chunk is harmless. Only one upload is
staged at a time, in bounded memory; a restart discards partial bytes. Sequential chunks commit only after the full
size and SHA-256 match. The complete sidecar is written to a temporary file and atomically replaced, retaining the
newest and previous two checkpoints. The world file, old sidecar and replacement together must fit within the
512 MiB world disk limit (`507` on failure). A failed commit leaves the old checkpoint available.

`remove` is allowed while sharing is off and atomically empties the store without resetting the generation counter.
The launcher publisher requires two file observations with matching size, mtime and fingerprint, a parsed checkpoint
and a fingerprint different from the server's. While a game runs it offers at most one upload per 120 seconds; an
exit may publish immediately after the same stability check. Downloads retry missing or truncated ranges, resume
the caller's temporary file, pin a generation and re-read metadata before returning the complete bytes. Callers pass
their previously known generation to reject an older offer. The caller applies `story_start` and remembers first use.

### The group's story save

In development ([design](../design/group-story-save.md)). `world/groupstory.h` keeps the group's save, the two before it and at most one save of a split
in `<world-file>.group-story`, apart from the host's story save. Each is described with its `orders`: the ids of the finished main orders, ascending.

| Call | Who | Answer |
|---|---|---|
| `GET /coop/group-story?player=ACCOUNT` | As `story-save` | `epoch`, `rule`, `may_publish`, `save` (left out while there is none), `from_owner` (the server's owner brought it), `older`, `split` when open |
| `GET /coop/group-story-range?player=ACCOUNT&generation=G&offset=N&size=S` | As above | Bytes of the group's save; another generation is `409` |
| `POST /coop/group-story?player=ACCOUNT` | A signed player the rule `group_story` allows | The same state with `offset` and `verdict` |
| `POST /coop/owner/group-story` | The owner's key | The same state |

A saved game is described by `generation`, `size`, `sha256`, `title`, `created`, `age`, `by` (account), `name`, `store` (`steam`, `epic` or `xbox`) and `orders`;
`save` has `cases` too, the shared cases in it ([design](../design/case-ledger.md#what-a-save-holds)).

- `{"op":"begin","epoch":E,"size":N,"sha256":H,"title":T,"store":S,"orders":[…],"cases":[…]}` compares and opens an upload; `offset` says where to go on. Each
  player has one upload at a time, 4 are open at once on a server, one that stands still for 10 minutes is dropped, and 30 may begin in an hour.
- `{"op":"chunk","sha256":H,"offset":N,"bytes":HEX}`, up to 256 KiB. With the last one the save is compared again and stored.
- On a server without keys the call is signed too: the key is the launcher's own and tells the uploads apart, `player` names the account the game signs in with,
  and that account's name, membership and ban count.
- The `verdict` is `ahead` or `split` at the beginning, then `current` or `split`. Refused with `409`: `same`, `behind`, `moved` (another `epoch`), `split-open`
  (somebody else's split waits for the owner) and `begin` (start the upload again).
- The owner's `{"op":"choose","generation":G}` settles a split with the group's or the other save, `{"op":"rollback","generation":G}` goes back to an older one,
  `{"op":"remove"}` empties the store, also while the rule is off. Each raises the `epoch`, so progress from before cannot put itself back.

A full disk answers `507` and changes nothing. A damaged file answers `503` and is not replaced.

## Identity keys and request signing

Opt-in directory registration reuses these owner keys and signatures. Its separate API, signed answer endpoint
and launcher list schema are specified in [server-directory.md](server-directory.md).

Implemented in `world/identity.h` and `world/signatures.cpp` using vendored Monocypher Ed25519 (RFC 8032) and SHA-512:

- **Account key:** `ed25519-<64 lowercase hex digits>`. Created and acted on only via valid signature from that key
  under every policy (`/k/ed25519-...` is always refused).
- **Relay ID:** 49 bits of `SHA-512(public_key)` plus 1 (`player_id`).
- **Signed request headers:** `X-Coop-Key`, `X-Coop-Time`, `X-Coop-Nonce`, `X-Coop-Signature`. Signature covers HTTP
  method, full path as sent (including prefix and query), `server_id`, `X-Coop-Time`, `X-Coop-Nonce` and
  `SHA-512(body)`.
- **Replay and clock window:** `|now - X-Coop-Time| <= 300 s`. Nonces are retained until outside the window, capped at
  1024 per key and 65536 total; when full, new signed calls are refused rather than evicting nonces early.
- **Pass lifetimes:**
  - **Sign-in ticket (`POST .../coop/ticket`):** 30 min unused; after its first use 2 min, and for as long as its player's game is in touch (relay or notice
    token used in the last 5 min: a game signs in again when it was back at its title screen); a new ticket revokes the
    previous one. Sessions created before enabling `identity=keys` return `401`.
  - **Relay token (`POST .../coop/relay-token`):** 30 min unused, then 5 min after the last `HELLO` (kept alive by
    `HELLO`); a new token revokes the previous one. Sent in the 32-byte `relay_key` field of `HELLO`/`BYE`. Under
    `identity=keys`, the group key is never accepted by the relay.
  - **Notice token (`POST .../coop/notice-token`):** 30 min unused, 15 min idle after reads.

| Invariant | Reason |
|---|---|
| Under `keys`, only launcher tickets sign in; `/k/NAME`, Steam tickets and legacy sessions are refused. | Prevents unverified impersonation. |
| `ed25519-*` accounts require matching signatures under every policy. | Prevents squatting on a key account while `identity=none`. |
| Signature covers method, full URL, `server_id`, time, nonce and body hash; checked before API dispatch. | Prevents tampering, cross-server replay and path substitution. |
| 300 s window, single-use nonces, bounded table with fail-closed full behaviour. | Prevents replay with bounded memory. |
| Signed player calls act only for the signer; owner calls require `--owner KEY`. | Isolates player and owner authority. |
| Owner, tickets and tokens persist in `world.json`; legacy world files default to `identity=none`. | Preserves active sessions across restarts without locking out old worlds. |

## Relay UDP protocol

Implemented in `world/relay.h` and `world/relay.cpp` (single-threaded loop waking on datagrams, next `FRAME` flush, and
4 Hz timer). Wire envelopes are defined in `core/relay.h`, `core/broadcast.h` and [wire-protocol.md](wire-protocol.md).
The same UDP port serves broadcast (v2), linked presence (v3) and voice (`DSV1`). Envelope v1, the old pairs mode (one
core session per nearby pair, `DATA`/`RELAYED`), was removed in 0.3.5: a v1 datagram from anyone is counted (`wrongMode`)
and dropped with no reply.

### Connection rules

Common to every player (envelope `core/broadcast.h`, built on the `HELLO`, `WELCOME`, `REFUSED`, `ROSTER` and `BYE` of
`core/relay.h`).

- Address learned only from `HELLO` carrying `--relay-key` (or matching relay token under `identity=keys`); invalid
  senders receive no reply. Why: silent drop against port scanners and strangers.
- Active player ID from a different address receives `REFUSED` (ID in use). Why: prevents session hijacking; restarted
  games send `BYE` or wait out `--relay-timeout` (10 s).
- Anything but `HELLO` from an address that has not said `HELLO` is dropped (`unknownSource`), with no reply. Why: no
  amplification and no spoofed source.
- Version 1 datagrams (the retired pairs mode) and garbage are counted (`wrongMode`, `malformed`) and dropped, never
  answered.
- Near means enter `<= 150 m`, leave `> 200 m`, same area, both positioned, same game and mod build. Why: bounds traffic
  to local proximity.
- Silence for `--relay-timeout` sends `LEAVE` to nearby players (`PUBLISH` does not refresh liveness). Why: roster
  reflects live `HELLO`s only.
- `ENTER` and `LEAVE` are numbered and retried until acknowledged. Why: prevents missed proximity transitions.
- Caps: `--relay-players` (1024), 1268 B max datagram, `--broadcast-rate` (datagrams a second per player, 1 s burst;
  excess is counted as `rateDropped`). `--relay-rate` of the retired pairs mode is accepted and ignored with a note.

### Broadcast mode

Envelope v2 (`core/broadcast.h`): each game publishes once per tick (`PUBLISH`, ~20 Hz) plus `HELLO` (2 Hz); the relay
packs updates into `FRAME` datagrams stamped on the server clock and caches four display-state kinds (name, gear,
carried cases, places — max `4 * 1100 B` per player in memory) distributed as `SHARE` (max 1144 B).

- Source of every `FRAME` entry and `SHARE` is the server's record of the sender address; `PUBLISH`/`STATE`/`FETCH`
  naming another ID are dropped (`spoofed`). Why: prevents impersonation.
- Updates require strictly increasing sequence and timestamp within `[server_now - 2 s, server_now + 0.5 s]`. Why:
  protects receiver interpolation on the server clock.
- Thinning: every update within `--broadcast-full` (30 m); beyond, at most one per `--broadcast-interval` (200 ms),
  teleports always sent; animation only within `--broadcast-animation` (50 m) with omitted one-frame pulses merged into
  the next sent sample. Why: reduces crowd bandwidth without losing teleports or animation pulses.
- Packing: `FRAME`s stay within `--broadcast-budget` (256–1200 B; oversized single animation samples go alone `<= 1200
  B`) and flush within `--broadcast-flush` (25 ms). Why: fits MTU with bounded packing latency.
- State: strictly newer versions only; pushed on `ENTER` (both ways), on change to shown receivers, and on `FETCH` (from
  shown nearby peers only, max 1 reply per 250 ms per pair, including empty kinds). Why: immediate gear/name display and
  bounded repair.
- Build isolation: different game/mod builds stay separate (or
  refused with reason 3 when `--broadcast-build` is set; `WELCOME` reports filtered count). Why: receivers decode only
  matching wire builds.
- `HELLO` with `stream == 0` clears cached state for that player and re-pushes nearby players' state. Why: clean state
  recovery on game restart.
- Shown-set enforcement: players receive `ENTER`/`LEAVE`, `FRAME`, `SHARE` and `FETCH` only for players in their
  selected shown set. Why: crowds past `near_cap` cost receivers zero traffic.

### Near-cap selection and viewer choice

Recomputed on every `HELLO` (2 Hz) and proximity change (`world/relay.cpp` `select`):

1. **Viewer choice (`show_others`):** `everyone` (default), `friends` or `nobody`. Server record (`POST
   .../coop/friends`, `identity=keys` only) overrides the game's `HELLO` byte 65. Controls only whom the player sees,
   not who sees them. Under `identity=none`, no server friend list exists (`friends` shows nobody).
2. **Priority:** friends first (including linked players matched by their home-server relay ID), then nearest by 3D
   distance, up to `--broadcast-near` (if set) or policy `near_cap` (`friends`/`solo`: 32, `public`: 16).
3. **Hysteresis:** currently shown players count `--broadcast-near-margin` (10 m) closer to prevent flapping.
4. **Ordering:** queued updates flush before `LEAVE`; vacated slots refill immediately with `ENTER` + state `SHARE`s.

### Fight channel

Envelope v2 types `11..16` (`FIGHT`, `OFFER`, `JOIN`, `STATUS`, `POST`, `DELIVER`), cap `--fight-visitors` (`0..32`,
default `9`; `0` answers `STATUS Off`):

- Source spoofing dropped (`spoofed`).
- `OFFER` sent at most once per 900 ms to same-build broadcast players in the same area within fight radius who own no
  fight (exception: simultaneous owners of the same story boss kind `110..114` are offered each other so one yields and
  merges), are not already visiting, and whose `show_others` permits the owner.
- `JOIN` checks current fight, same build, reach, no existing role and visitor cap (`min(owner_cap, --fight-visitors)`),
  replying `STATUS Joined`, `Full`, `Far`, `Busy` or `NoFight` (duplicate `JOIN` replies `Joined`).
- Owner `POST` (increasing version) fans out as `DELIVER` to joined visitors and is cached for late joiners. Joined
  visitor `POST` (increasing version) forwards only to the owner; others dropped (`fightRefused`).
- One role at a time: an owner gets `Busy` on `JOIN`; a visitor sending `FIGHT` leaves their visit.
- Without hand-off: visitors receive `STATUS Closed` (owner closes/replaces), `Gone` (owner leaves, times out, restarts
  with `stream == 0`, or sends no `FIGHT` for 3 s), `Released` (visitor `> radius + 50 m`), or `Left` (voluntary leave).
  Owner receives `STATUS Open` with current visitor count on every change.
- Traffic: owner sends 1 `FIGHT`/s + 4 `POST`/s (`36 B + state` per `DELIVER`); visitor sends up to 4 `POST`/s on
  change and 1/s idle.

### Bug marks

Envelope v2 types `17` (`MARK`) and `18` (`MARKED`):

- Authenticated by sender address (`unknownSource`/`spoofed` dropped).
- Logs `bugmark <N> from <16-hex relay_id> (<name>) at <utc_ms>`.
- Forwards `MARKED` only to nearby local broadcast players who are shown the sender (never hidden, far or
  linked).
- Rate limit: 1 mark per 2 s and 30 per hour per player (resets on reconnect; `marksRefused` counts drops).
- `RelayStats`: `marks`, `marksRefused`, `marksSent`.

### Signals (pings, likes, quick chat, rescue, carry, scans, races, struggle assist)

Envelope v2 types `19` (`SIGNAL`) and `20` (`SIGNALLED`). Authenticated by sender address (`unknownSource`, `spoofed`).
Shared per-player rate limit (unless noted): **1 signal per 500 ms and 20 per minute** (`signalsRefused`). `RelayStats`:
`signals`, `signalsRefused`, `signalsSent`, `races`.

- Ping: Fans out to nearby broadcast players shown the sender; place must be `<= 300 m` from server's sender position.
- Like: Targeted to one nearby shown player within `50 m`; stamped with server's sender position.
- Quick chat (`kind 3`, `target 1..8`): Fans out like a ping, stamped with server's sender position; shares signal rate
  limit.
- Cases changed (`kind 80 CasesChanged`; [case-ledger.md](../design/case-ledger.md#the-poke)): "read the case ledger now".
  Target `0`, no payload (the 44-byte datagram). Fans out to nearby broadcast players shown the sender within `50 m`
  (`CasePokeReachMetres`) of the server's sender position, stamped with that position; never across links. Own rate
  limit, not the shared one: **4 per second and 120 per minute** per player (`CasePokesPerSecond`,
  `CasePokesPerMinute`); refused ones count in `casePokesRefused` and `signalsRefused`. `RelayStats`: `casePokes`,
  `casePokesRefused`, `casePokesSent` (also counted in `signals`, `signalsSent`). Mutants: `RELAY_POKE_RATE`,
  `RELAY_POKE_HIDDEN`, `RELAY_POKE_REACH`, `BCAST_CLIENT_POKE_RATE` (`world/broadcast_test.cpp`, `make -C world casepoke-test`).
- Rescue blood (`61 BloodGive`, `62 BloodGiven`): Targeted like a like; offer requires `<= 8 m`, answer `<= 50 m`.
- Carrying player (`73..76`): Targeted like a like; ask requires `<= 8 m`, answer/end/hold `<= 50 m`.
- Odradek scan (`kind 69`, `69..72` reserved): Payload up to 32 marks (1072 B) forwarded unchanged under ping rules (`<=
  300 m`, shown nearby, signal rate). Never routed as like; never sent across links.
- Race start (`111 RaceStart`, `112 RaceGo`): `RaceStart` within `300 m` of sender, max 1 per 10 s; server replies
  `RaceGo` to sender and shown nearby players within `100 m`, never across links. Client-sent `RaceGo` refused.
- Hostile mode (`116 HostileHit`, `117 HostileAck`, `118 HostileBattery`; [jobs.md](features/jobs.md#hostile-mode)): targeted; refused
  while the policy `hostile` is off; both players' last job signals name one convoy and job whose JobJoin said mode 3;
  a hit requires `<= 6 m` and, unless `friendly_fire` is on, that neither has the other among their friends; the answer
  `<= 50 m`. Own rate: one a second, 30 a minute. Never across links. `118` follows the rules of `116`, and both are
  refused when the rules (`pvp`) of the job the sender runs do not list the action; `118` needs a job this server holds.
- BT struggle assist (`125 PullFree`, `126 PullHelped`, `127 PullOrBlood`; `128..129` unused): Targeted; `125` and `127`
  require `<= 8 m` (`RescueReachMetres`), `126` uses targeted answer reach (`50 m`); `127` allows blood fallback (`kind
  62`).

### MULE steering

Envelope v2 types `106` (`STEER`) and `107` (`STEERED`):

- Authenticated by sender address; dropped while `enemies=off`.
- Forwards `STEERED` only to nearby local broadcast players shown the sender (never linked).
- Every group's cell centre must be within `250 m` (flat) of the server's sender position.
- Rate limit: at most 1 `STEER` per 400 ms per player (`steersRefused`).
- `RelayStats`: `steers`, `steersRefused`, `steersSent`, `steerBytesIn`, `steerBytesOut`.

### Driven vehicles (DRIVE)

Envelope v2 types `122` (`DRIVE`) and `123` (`DRIVEN`); the payload is opaque and the relay never reads it. Handled as `ACT` is, with no
rule of the server's:

- Authenticated by sender address; a linked server's players send nothing here. Refused (`drivesRefused`) while the relay has no place
  for the sender, or faster than one `DRIVE` per four fifths of 50 ms (the network's jitter). No reach check.
- Forwards `DRIVEN` (the sender's id as source) only to nearby local broadcast players shown the sender (never linked).
- `RelayStats`: `drives`, `drivesRefused`, `drivesSent`, `driveBytesIn`, `driveBytesOut`.
- Mutants: `RELAY_DRIVE_RATE`, `RELAY_DRIVE_HIDDEN` (`world/test_mutants.py`, `broadcast_test.cpp`).
- Wire layout: [wire-protocol.md](wire-protocol.md#driven-vehicles-drive).

### Enemy animation (ACT)

Envelope v2 types `116` (`ACT`) and `117` (`ACTED`); the payload is opaque and the relay never reads it:

- Authenticated by sender address; dropped while `enemies=off` (the same switch as `STEER`); a linked server's players
  send nothing here.
- Refused (`actsRefused`) while the relay has no place for the sender. No reach check.
- Forwards `ACTED` (the sender's id as source) only to nearby local broadcast players shown the sender (never linked).
- Rate limit: at most 1 `ACT` per 50 ms per player (20 ms with `test_fast_timers`; `world.relayActEveryMs`).
- `RelayStats`: `acts`, `actsRefused`, `actsSent`, `actBytesIn`, `actBytesOut`.
- Mutants: `RELAY_ACT_RULE`, `RELAY_ACT_RATE`, `RELAY_ACT_HIDDEN` (`world/test_mutants.py`, `broadcast_test.cpp`).
- Wire layout: [wire-protocol.md](wire-protocol.md#enemy-animation-act).

### Shots (SHOT)

Envelope v2 types `118` (`SHOT`) and `119` (`SHOTTED`); the payload is opaque and the relay never reads it. Handled exactly as
[ACT](#enemy-animation-act), with a rate of its own:

- Refused (`shotsRefused`) while the relay has no place for the sender, or faster than one `SHOT` per 50 ms per player (`world.relayActEveryMs`).
- Forwards `SHOTTED` (the sender's id as source) only to nearby local broadcast players shown the sender (never linked).
- `RelayStats`: `shots`, `shotsRefused`, `shotsSent`, `shotBytesIn`, `shotBytesOut`.
- Mutants: `RELAY_SHOT_RATE`, `RELAY_SHOT_HIDDEN` (`world/test_mutants.py`, `broadcast_test.cpp`).
- Wire layout: [wire-protocol.md](wire-protocol.md#shots-shot).

### Proximity voice chat

Implemented in `world/voice.cpp` and `world/voice.h`, gated by policy `voice=on` (off in all presets):

- Accepts separate launcher `DSV1` UDP sockets tied to authenticated local broadcast players.
- Forwards 20 ms G.711 audio frames only between opted-in local broadcast players within `30 m` (linear distance gain),
  using the relay's fresh positions and receiver visibility.
- Never echoes the speaker, never forwards across links, never learns positions from voice packets. Full codec and
  launcher design in [voice.md](voice.md).

## OpenStrand link protocol

Implemented in `world/link.h`, `world/link.cpp`, `world/link_events.h`, `world/link_events.cpp`, `world/presence.h` and
`world/relay.cpp`.

### Object origin, ID remapping and builder names

- Every world generates a 16-character random `server_id` once (`world.json`).
- Imported objects store `origin`: `server` (first server), `id` (ID on first server), `via` (immediate peer), `name`
  (builder display name), `likes` (origin like count) and optional `home` (origin server's `--name`, 8th export field;
  pre-name servers omit `home` and reject unknown fields).
- **Local ID derivation:** `<type letter>` + 12 chars deterministically derived from `(origin.server, origin.id)` (next
  in sequence on collision), ensuring stable IDs across re-imports and servers.
- **Builder ID:** kept as-is (`zygo_...`) so a player is never handed back their own objects imported via another
  server.
- **Likes:** served like count equals `origin.likes + local_likes` (local likes never propagate back).
- **Builder label (`lookup` and owner lists):** local builders show `Name`; imports show `Name · Home`, where `Home` is
  (1) `origin.home`, (2) `--link NAME`, or (3) first 8 chars of `origin.server`. Clamped to 24 characters and 32 UTF-8
  bytes (`Home` truncated to 12 chars first, then `Name` on whole UTF-8 character boundaries).

### HTTP structure pull (`/link/pull`)

`POST /link/pull` with `Authorization: Link KEY`:

- Returns `404` if server has no links, key matches no link, or caller sends a game session token. Why: separates link
  authority from players and strangers.
- Both `--link-export` and `--link-import` default to `none`. Why: named links move nothing unless explicitly
  configured.
- Atomic whole-snapshot replacement: every page must be well-formed, from the same `server_id` and same world version,
  or the entire round aborts without changing state. Why: prevents partial or torn imports.
- Strict validation (rejects unknown fields): max 4 KiB request, max 64 KiB object, max 500 objects / ~1 MiB per page,
  max 20000 objects per linked server. Why: bounds CPU and memory.
- First round after restart pulls full set; idle rounds send one small check; full comparison runs every 10 minutes.
  Why: no persistent cursor needed; expires aged-out objects automatically.
- Pulls do not reset `--idle-exit`. Why: prevents two idle linked servers keeping each other alive.
- Loop prevention: never import own `server_id`; never export back to `origin.server` or `origin.via`; transitive export
  requires `imported=yes` on both sides. Why: eliminates loops across arbitrary topologies.

### HTTP world events pull (`/link/events`)

`POST /link/events` with `Authorization: Link KEY`, polled every `--link-every` seconds:

- Pages up to 250 events / 1 MiB, max 20000 events, atomic replacement; link key is pinned to the first responding
  `server_id` (a different server answering with that key is refused).
- Returns `404` without a matching link exporting events.
- Export sends only local events (never re-exported) permitted by both `--link-events-export` and the exporting server's
  active rules (`enemies` for enemy kinds, `cargo` for `order`/`unit`; `level` always). Import filters by
  `--link-events-import` and serves to players only while local rules permit.
- `level` events export only for shared structures passing the link's object export filter (under origin server + ID),
  and apply on the taking side only to matching local/imported structures passing local object filters, under the taking
  server's remapped ID.
- Stored per link in memory only, aged from origin timestamp (repeated polls do not refresh age). Three missed rounds
  (at least 15 s) clear all events from that link.
- Authority: local events override linked events of the same `(kind, key)` except a linked `order` success (`2`)
  overrides a local start (`1`) and a higher `level` overrides a lower local one. An order party started on a linked
  server stays owned there (local players may post `unit` and `success`, never `start` or `give-up` — `403
  order-party`).

### UDP presence v3 (`--link-presence`)

Envelope v3 (`world/presence.h`) on the relay UDP port: 32-byte header, payload (carrying v2 `FRAME`/`SHARE`/`FETCH`
inner messages), and 8-byte SipHash-2-4 MAC derived from `--link-key`.

- **Interest (sender):** peers exchange occupied 8 m cell sets per area at 2 Hz. Sender transmits local broadcast
  players within `peer_leave + 25 m` (hysteresis `+25 m`), nearest first, up to `--link-presence-players` (default 64,
  `1..1024`), plus a 2 Hz (and on-change) roster list (ID, area, position, state generation, game/mod build, nickname).
- **Thinning & budget:** updates thinned using `peer_full + 25 m`, half `peer_interval`, `peer_animation + 25 m`, packed
  up to 1160 B within flush time. Outbound cap `--link-presence-budget` (default 250000 B/s, `2000..100000000`, 1 s
  burst): far-player updates send only while `>= 250 ms` of budget remains (decaying linearly to 0 over 1 s wait),
  dropping animation before dropping updates.
- **Receiver:** maps remote IDs into a local namespace (reclaiming IDs immediately if a local player connects with the
  same ID), converts timestamps using the fastest of the last 16 `HELLO` RTTs, appends ` · <link>` suffix (link name
  clamped to 12 B, whole label `<= 24 chars` and `<= 32 B`), and applies local proximity/thinning/`near_cap`.
- **Invariants:** forged MAC dropped (`forged`); strict session binding + 64-seq replay window; 3 s link silence drops
  all linked players (`LEAVE`); max 4000 link datagrams/s; strictly one-hop (never re-exported).

### Link signals (`--link-signals`)

Envelope v3 type `7` (`SIGNAL`), enabled only when both servers set `--link-presence yes --link-signals yes`:

- Carries sender's origin ID, signal kind, serial, target's receiver-side ID (for likes) and place.
- Sender forwards pings only while the sender is currently transmitted on that link, and likes only for linked players
  within `50 m`.
- Receiver accepts only for players currently held from that link, enforces its own per-player signal rate (500 ms / 20
  per min), checks `300 m` ping reach and `50 m` like reach against its own recorded positions, and delivers under its
  local remapped ID and `Name · link` label.
- `RelayLinkStats`: `signalsOut`, `signalsIn`, `signalsRefused`, `signalsSent`. Bug marks and Odradek scans never cross.

### Link fights and hand-off (`--link-fights`)

Enabled only when both servers set `--link-presence yes --link-fights yes` (advertised in `HELLO` byte 62; byte 63
zero). Uses broadcast kind `115` (`TRANSFER`) and presence kind `116` (`FIGHT`: wraps a broadcast fight datagram with
8-byte target, 1-byte ID namespace bits, 7 zero bytes). Charged once against `--link-presence-budget`.

- The original owner's relay remains the coordinator for build, area, distance, visibility, capacity, membership and
  report versions across both local and directly linked players (never forwarded across a triangle).
- With `fight_handoff`, the coordinator elects the nearest eligible visitor (tie-break by relay ID), assigns a new fight
  ID to fence stale traffic, and retries the `TRANSFER` + committed snapshot until acknowledged. The participant's home
  relay also retries the transfer on the last hop until acknowledged by the game, demotes any former remote owner, and
  releases local proxy roles on close.
- On link partition, proxy roles on the non-coordinating server are revoked without electing a replacement; the
  coordinating server may elect a remaining local visitor. Losing the coordinating server releases remote participants.

## World file format and persistence

`world.json` is written atomically (temp file + rename) after every persistent mutation. Current schema is **format 2**
(pre-policy format-1 worlds load as `friends` with all objects shared; pre-policy `openstrand-server` binaries reject format
2).

Persisted in `world.json`:

- `server_id`, `name`, `owner`, `policy` (unknown settings cause older binaries to reject the file).
- `players`: ID, account, name, `member`, `banned`, choices, `friends`, `show_others`, `stats`, `colours`/relay ID,
  `picks`, active sign-in tickets, relay tokens and notice tokens.
- `objects`: payload, state, `kept` reason, `origin`/`home`, `collection`/`cost`, like counts and like history.
- `highway`, `highway_likes`, `missions` (lost cargo), `lockers`, `wasted`, `footpaths`, `cargo`, `vehicles`,
  `handovers` (with `dest`/`onto`), `supply`, `together`, `contracts`, `challenges`, `rankings`, `voidouts`.

Memory-only (reset on restart):

- Active relay sessions, player positions and spots, broadcast display state (`SHARE`).
- World events (`mule`, `camp`, `gazer`, `rain`, `replay`, `bosslife`, `level`, `order`, `unit`, `wear`, `timer`, `cutplan`, `step`, `fact`) and
  linked-server events.
- Text chat lines (last 200), map positions, map markers (`pins`), delivery board (`board`).
- Travel state reports and cooldowns, browser dashboard tokens, HTTP rate-limit and nonce tables, active fights.

**Compatibility notes:**

- Adding new policy keys (`order`, `per_builder`, `spread`, `near_cap`, `import`, `import_cost`, `contracts`, `lockers`,
  `test_mode`, `rankings`, etc.) causes older `openstrand-server` binaries to refuse loading the newer `world.json` (strict
  unknown-setting check).
- Older `world.json` files missing optional sections (`picks`, `highway`, `missions`, `wasted`, `footpaths`, `vehicles`,
  `supply`, `together`, `contracts`, `voidouts`, `stats`, `rankings`) load cleanly with empty defaults; older worlds
  default to `identity=none`, `spread=8` (update via `policy --set spread=20`), `contracts=on`, `test_mode=off`,
  `rankings=on` (older files only), `stats=everyone`, and player colour indices assigned in stored player order.
- Older `openstrand-server` binaries silently ignore unknown top-level/player fields such as `highway`, `vehicles` or `banned`
  and drop them on their next save.

### World cargo in the case feed

Map-placed cases use `w<32 lowercase hex digits>`, GUID bytes in record order. `make` by this id is idempotent and
world cases do not count toward a porter's case limit. The rules `cargo` and `world_cargo` must both be on.

The case feed also carries `world_on`, `world_set` (claimed world ids on this page, including distant ids) and
`retired` (ended map entries in the requested area and radius). They use the case feed's `version` and `more` cursor.
A full read enumerates the whole world set over bounded pages; readers merge new ids immediately and replace the
old cached set only after the last page. A delta read adds ids to that set. Ended map records leave `cases` after
600 s but remain in `retired` in the world file. The owner reset forces the next case read to be full.
