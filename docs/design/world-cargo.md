# One shared world of cargo

Design for group play through the OpenStrand server: cargo the game itself puts in the world (cargo placed with the map,
lost cargo it generates, what MULEs carry, drop and store) becomes one object for the whole group, on top of the
[case ledger](case-ledger.md). Engineering reference, for contributors. Status: In development (2026-12-05). Phase 3
(generated lost cargo) is built and passed its live check (see [Built: generated lost cargo](#built-generated-lost-cargo)).
Phases 1 and 2 (map-placed cargo, creation veto and local cache), phase 4 (MULE rounds, stolen cases and the census)
and phase 5 (MULE posts and lockers as holders) are built with game-free tests; their live checks remain open: map GUID
equality, tag duplicate suppression, the creation hooks, the MULE associations and the post construction id are
unknown. Game addresses are RVAs in `ds.exe` build 13300582.

- [The problem](#the-problem)
- [The rule](#the-rule)
- [Labels used here](#labels-used-here)
- [Cargo families](#cargo-families)
- [Map-placed cargo](#map-placed-cargo)
- [MULE cargo](#mule-cargo)
- [Generated lost cargo](#generated-lost-cargo)
- [MULE posts and lockers](#mule-posts-and-lockers)
- [Persistence: load, streaming, area change](#persistence-load-streaming-area-change)
- [The design](#the-design)
- [Tests](#tests)
- [Live checks](#live-checks)
- [Phases](#phases)

## The problem

Every player runs their own copy of the game, and each copy makes its own world cargo from the same map data. Two
porters can each take the same crate lying by the road, each loot the same MULE post, and each deliver the same lost
cargo. The case ledger shares only what a porter brought in themselves (a crate they set down, a story unit): a world item a
porter picks up is their own until they set it down, and the other games keep their copy of it.

## The rule

**An untouched world item is in every game. The first porter to take it holds the one real object; every other game
removes its copy and never makes it again until the ledger says where it is.** The ledger keeps claimed cases and
the chosen item for an untouched MULE round, separately from those cases.

That needs, per family:
1. an id that is the same in every game for the same item, read from the record when it is taken;
2. a way to keep a taken item out of a game that has not seen it yet (load, streaming, area change);
3. the ledger's ordinary flows (take, put, give, deliver, lose, gone) once the item is a case.

## Labels used here

**Known**: read in the code (decompiled C or disassembly) or seen live, with the address. **Hypothesis**: inferred, with
the live check that settles it ([Live checks](#live-checks), `W1`...). Record offsets are in the `DSBaggage2` record
(0x240 bytes, array at `DSBaggage2Manager+0x20`, manager `*(image+0x7bf4968)`), see
[research/cargo-identity-re.md](../../research/cargo-identity-re.md#the-dsbaggage2-record).

## Cargo families

| Family | Made by | Category `+0x104` | Same id in every game | Ledger id |
|---|---|---|---|---|
| Map-placed cargo (crates, materials, equipment lying in the world) | `DSBaggage2Locator` at stream-in, `0x2cb7f10` | 0 (hypothesis) | **yes** (known mechanism; equality across copies `W1`): origin GUID `+0xde` | `w…` |
| Generated lost cargo in the world (with or without a destination; BT- and MULE-area variants) | lost-cargo generators, `0x3443810` | 0 or 7 (DynamicOffline) | **the generator** (`UniqueId`); the item only when seed history matches (`G1`) | `g…` |
| Generated lost cargo waiting at a post or terminal | `DSLostBaggageGeneratorToPostResource`, `0x2cd2040` | (not read) | the generator | `g…` |
| A MULE's carried cargo (dropped when knocked out) | MULE init `0x2aae2d0` -> `0x2c47290` | 4 (5 Friendly MULE) | **the MULE** (locator ObjectUUID); the item usually not (`M3`) | `m…` |
| A downed MULE's spawned item | `0x344c8a0` | 16 (SpawnFromMule) | the MULE | `m…` (same round) |
| Cargo a MULE stole from a porter | the porter's own case moved to carrier 8 | its own | its own case id | unchanged, new place `mule` |
| MULE post / camp container contents | players, missions, MULE deliveries, post generators | various | per item | the item's family |
| Order cargo lying in the world (the prologue's scattered cargo) | mission system `0x33a1aa0` | 1, 2 | static orders: (order, unit) | `u…` (exists) |
| Dynamic order cargo | mission system, counter ids (`0x33a39d0`) | 1, 2, 7 | no | per game |
| Cargo set down by a porter | the porter (`CreateBaggage` for copies) | (not read; kind byte `+0x20` 7) | ledger | `c…` (exists) |
| Other players' lost cargo, shared lockers | the game's online missions through the server | 3 OnlineMission (hypothesis) | server | unchanged ([lost cargo](../reference/features/lost-cargo.md)) |
| Chiral crystals dropped by BTs | `DSCrystalEntity`, by drop probability | not cargo | no | per player (decided 2026-12-05) |
| A BT catcher's carried item | `0x29ab360` | 0 | no (null GUID) | per game |

## Map-placed cargo

**Known.** The map places cargo with `DSBaggage2Locator` objects (0x80 bytes; `+0x8` ObjectUUID, `+0x20` transform,
`+0x70` `BaggageListItemNameHash`, `+0x74`/`+0x75` cutscene flags).

| Step | Where | What it does |
|---|---|---|
| Stream-in | world resource listener `0x366aeb0` (slot 2 of `0x3f22678`) -> `0x2c6b9a0` -> `0x2c6b720` | for every resource that loads, appends each `DSBaggage2Locator` in it to the manager's queue (`+0x46d1c0` count, `+0x46d1c8` array) and sets bit 2 of `+0x46d1d8` |
| Queue | manager update `0x2cb7f10` | for each queued locator builds a creation record: transform, item hash (`+0x48`), location 1, and **the locator's ObjectUUID at creation `+0x84`**; calls `0x2c470e0` (call site `0x2cb812a`); clears the queue |
| Create | `0x2c470e0` | allocates the `+0x18` handle and appends the creation to the pending list (`+0x46d1e0`) |
| Fill | `0x2c843a0` | **if the creation's GUID is not null and any in-use record has it at `+0xde`, the creation is dropped**; otherwise the new record gets the GUID at `+0xde..+0xed` |
| Save | writer `0x2ca7140`, reader `0x2c993f0` | `+0xde` is written and read back (16 bytes) |
| Free | reset `0x2ca4710` | writes the null GUID; the delete path keeps no list of used-up GUIDs |

So the record of a map-placed item carries its **origin GUID** at `+0xde` for its whole life, through a save and a
load, and the game's only protection against a second copy is "a record with this GUID exists now".

Consequences:
- **Identity (hypothesis, high):** the GUID is the ObjectUUID of an object in the shipped map data, the same in every
  copy of the build (`W1`). A ledger id `w<32 hex digits>` names the item in every game.
- **Held items are never made twice (known):** a taken item that still exists anywhere in that game (on a back, a
  vehicle, a shelf, the ground elsewhere) blocks its locator.
- **Freed items come back (hypothesis, `W3`):** an item used up, delivered and freed, or deleted, is made again at its
  map place the next time a resource holding its locator streams in, or after a load. Whether the game means this as
  respawn of map resources is not known.
- **A tagged copy blocks the locator (hypothesis, `W4`):** a record the mod makes and then writes the GUID into
  `+0xde` should block the locator like the original does, because the fill compares only `+0xde` of in-use records.
- The prologue's scattered cargo (`ep1` quicksave1, units 2 and 3 of order 1) is order cargo (`+0xb0` mission, unit
  `+0xdc`), not map-placed: it is a story unit (`u<mission>.<unit>`) in Shared story and each porter's own in
  side-by-side story.
- `+0x84` on map-placed records (values `0x2003`, `0x202e`... seen on 2026-11-07) is the carrier id field, not an
  identity.

## MULE cargo

**Known (static):**

| What | Where |
|---|---|
| A MULE's cargo is made when its actor is initialised, not at the drop | `DSMuleGameActor` init `0x2aae2d0`: a new carrier of type 8 (Mule) whose id is the actor's GameActor id (`actor+0xe58`), then one item through `0x2c47290` (call `0x2aae9fd`) into slot 3 or 0x18 (`MuleBackPack`); `actor+0xea4` bit 25 "has cargo" |
| The item is rolled | `0x344ba40` (only caller the thunk `0x345fbb0`, called from init and from the refill `0x2acc940`): the locator's `PersonalBaggageGenerator` (`+0xd8`, or by porter friendship from `+0xe0`); candidates filtered by story facts, catalogue unlock and friendship; picked with the same generator as lost cargo on a state seeded by the generator's authored `Hash` and saved (loader `0x34467c0`); fallback the locator's `DeliveringBaggage` (`+0xd0`) |
| The record | category 4 (5 Friendly MULE; quota 147 and 96 for the whole game: a full quota gives a MULE no cargo), carrier type 8, **null GUID**, handle from the cargo manager's counter, `+0xfc` the MULE actor's name hash (saved) |
| Despawn | release `0x2aa6990` deletes every record still on the MULE's carrier (`0x2c4e320`); the next init rolls again, with no check for an older record |
| Restock | a message-driven counter (`actor+0x1051` to 7, a 43200.0 timer at `+0x104c`) runs `0x2accd70`: deletes the old category 4 records and rolls again |
| Knock-out item | a downed MULE (kinds 0 and 2) may spawn a category 16 (SpawnFromMule) item beside it, `0x344c8a0`, from the generator's `UnconsciousResource` on a second seeded stream; cooldown 7200.0 per MULE; handle from the mission-system counter; null GUID |
| Camps and posts | the camp locator (`DSMuleCPGameActorLocator`) has no cargo of its own: each member's locator has its generator. A MULE post is a construction point (`DSMulePostConstructionPoint`) whose carrier (type 9) id is a per-game array index; no generator that stocks a post was found |
| MULE's own save state | the retained snapshot (`0x2b2ba90`) has no cargo |

**Identity.** Nothing in a MULE's cargo record is the same in two games, and two games roll different items whenever
their story facts, unlocks, friendship or draw counts differ (hypothesis `M3`, likely). The MULE is the same: its
locator's ObjectUUID is authored, and group play already names MULEs across games by it (world MULE
authority, `worldmules`). So the ledger names **the MULE's loot round**: `m<locator uuid>.<k>`.

**Flows.**
- A porter takes an item from a MULE (after the knock-out drop, from its back, or the knock-out item): the game
  reports `make m<uuid>.<k>` (claim). The server moves the MULE to round `k+1` and records when it may restock
  (the server's rule `mule_restock_minutes`; the game's own restock time is not established, `M6`).
- Every other game deletes its own item of that MULE's round `k`, wherever it is (on the MULE, on the ground), and
  until the restock time keeps the MULE without cargo: delete after its init (first), or return 0 from `0x2c47290`
  for that carrier (second; the game treats it as "no cargo" and sets no flag).
- One item for the group: the MULE's authority reports an untouched carried roll (its single carried category 4 record; never category 5, 16 or a second record) with `fix`, fixing that round's
  item hash and amount without claiming it. The first writer wins. Other games request replacement when their
  carried roll has a different item hash; a claimed round always follows keep-out instead. The replacement uses the
  game's own MULE fill call; see [Untouched MULE item agreement](#untouched-mule-item-agreement) for what the live
  check must still confirm.
- Stolen cargo: a ledger case a MULE takes from a porter moves to carrier 8. Today the core reads that as the case
  leaving their back. New place `mule` (holder: the MULE's uuid): the authority game of that MULE reports `put` to
  `mule` and, at the drop or the post delivery, `put` to `ground` or `post`; the other games show nothing on
  their asleep copy (the case is drawn by nothing until it lands).

**MULE authority.** With world MULE authority one game simulates each MULE and the others keep an asleep copy that
the game's own defeat puts down too, so every game makes a knock-out drop. The round id makes those one object: the
first take wins in every game, whoever is the authority.

### MULE round implementation

The carried item and the category 16 knock-out item share one id, `m<32 lowercase hex UUID bytes>.<round>`.
Rounds start at 0. Taking either spends that MULE's whole round: the remaining local rolls in every game are deleted,
even if they have different item hashes. There is no separate `.d` round in this implementation.

The server advances the round once per successful claim and saves the next round and the absolute restock time in
`world.json`. `mule_restock_minutes` defaults to 120 minutes; 0 opens the next round immediately. This is a server
rule, independent of the game's unverified restock timers. Every case feed carries the round metadata with the
remaining seconds (`mules: [{uuid, round, restock_in, item?, amount?}]`), including when the case is outside the page or radius.
The mod converts the duration to its local monotonic clock; it needs no matching wall clock. A fresh MULE roll after
restock belongs to the next round; a record already named as an older round stays old. Restock permits the game's
next roll; it does not force the game to refill an empty MULE. Native records have no saved ledger round tag: after
a full restart past restock, an older saved native record can be treated as a fresh roll. Durable per-record round
tags remain open. Ended MULE cases follow the generated-case retention
rule, and the round counter survives pruning of an older case.

`mulecargo.*` reuses `enemies::readMules` and the locator UUID used by world MULE authority. Carrier 8 is matched to
the actor's actual `+0xe58`, not an actor-manager array index. Detached category 4/5 records use a unique originating
name hash (`+0xfc`). The tracker remembers the UUID by handle through a drop or theft. Category 16's creation path
(`0x345ff00` -> `0x344c8a0`) receives only a generator and position, with no originating actor fields. A new category
16 ground record is associated only when exactly one downed MULE is within 3 m. Unknown or ambiguous origins remain
per game. Unknown: whether that distance identifies every knock-out item in the real game.

Deletion runs after init through the ledger's existing `DeleteBaggage` action. No creation hook or return-0 patch is
installed. `share_world_cargo` (on by default with `case_ledger` in group play) controls native MULE loot claims and
keep-out; stolen ledger cases use the ledger whenever it is enabled.

A stolen case has `where: mule`, `holder: <locator UUID>`, and no local carrier id on the server. The MULE's authority
reports `put` with `where: mule`, `carrier: <UUID>`; carrier 8 never counts as the porter holding it.
A case gathered from `ground` is reported this way only by the game whose porter is the nearest to the case: at once when it runs
the MULE, else when the server still says `ground` 2 minutes later (`Config::theftWaitMs`: a camp that changed hands after the
theft; the new runner's MULE never had it). A MULE runs in every game whose porter is near enough (a far game may not know the near
game's claim), so a farther game whose own copy of the MULE took its copy never reports it (live mf1, mf4: it did, and the crate
vanished in front of the near porter); its record stays on its MULE until the nearer game says where the case is. The server takes it from a porter within 500 m of the case (`MuleGatherRange`: a game shows
ground cases within 400 m of its porter; live mcs1 the porter stood 155 m off and the old 150 m rule refused the theft, as it did
about half the time at the smoke's standoff). A case on the porter's own back is reported at once.
The case's position follows the MULE. The server remembers the reporting account as custodian so it can report a distant
landing; a nearby game may take over reports on an authority change. Other games create no case until a `put` to
`ground` or `post`. A custodian absent for `case_absent_seconds` (the rule porter cases use) is cleared; while a stolen case
has no custodian, the next game that reports the MULE (`put` to `mule`) becomes custodian, with no distance check against the
stale place.
A case leaves the MULE (`put` to `ground`, `shelf` or `cart`) only at a place within reach of the reporting porter's own
position (`MuleLandRange` 150 m for the custodian, 15 m for anyone else near the MULE), never at a place the client only names;
on the `ground` the custodian may also land it within 150 m of where he last reported the MULE, which he reports only within
500 m of his porter (live mf2: the MULE dropped it at its post 173 m from the porter and the landing was refused). A refused
landing is asked again later while the record stays where the MULE put it (it was deleted until the home 8 minutes later).
A game reports where a stolen case lands only when its porter is the nearest to where the server has the MULE; a farther game,
whose own copy of the MULE may have put its copy down long before (live mf3: the far game's MULE put its copy in the post 6
minutes before the near game's MULE took the case, then reported it delivered at once), waits as long as a home by another game
(8 minutes) and keeps its record meanwhile.

**Home to the post.** A MULE's delivery is the place `post` (`carrier: post-<construction>-<slot>`, no holder): every game near
the post reads it, the game whose MULE delivered it keeps its record in the post, every other game makes its copy at the post
and puts it in the post's private slot with the game's own calls (`worldpost::place`: the remove and add of `wcargo take`, the
other way; a copy the game does not take there lies at the post, recognised within 5 m), and any porter within 30 m takes it
(`take`), for everyone. The landing is checked against the MULE's last reported place
(the post within 250 m of it), not against the custodian's porter, who may have walked on; the game whose porter is within 250 m of
the MULE may report it too (the camp's runner after a hand-over). Live (before this change), the game's own MULE delivered once in three thefts: it
fights on while a porter is in sight (smoke ms2: 13 minutes 15-30 m from a porter it could not knock down), loads the case onto
the camp's truck, which drove its round with it for 12 minutes (i1; the ledger then said `vehicle` of the porter); and after a
hand-over of the camp (by the code, not seen live) the old runner's game deletes its record (that MULE is now another game's) and
the new runner's MULE never had it, so nothing ever delivers it. So the game that runs the MULE takes a case home itself
(`caseledger.cpp` `home`): `mule` for 4 minutes (`Config::homeAfterMs`), no porter within 40 m of the MULE (this game's or a
drawn body), the MULE post nearest where the server has the case (the MULE or its truck as last reported) within 240 m
(`worldpost::points`, the construction manager's objects whose carrier is of type 9; the server takes a home within 250 m of that
place); it reports `put post` and, once the server says so, moves its record from the MULE or its truck into the post with
the same calls (or, when that does not take within 5 s, deletes it, and its copy is made at the post as in every other game). For a
MULE nobody claimed (it runs in every game near it), a game whose record is on that MULE or its truck goes first; any other waits
8 minutes and then only the one whose porter is nearest the MULE.

**The MULEs' truck is MULE custody.** A record that goes from a MULE straight onto a vehicle (carrier 3; live: id 131081) is on
the MULEs' truck (`Local::muleTruck`), the MULE's whatever the porter does: reported `put mule` from there when the server still
says `ground` (live mcs1: the theft report was refused, then the truck drove its round with the case for 15 minutes while the
ledger, reading it as the porter's vehicle 152 m away, said nothing), its place followed while it drives, taken home as on a MULE.
A vehicle the record reaches any other way (the porter's own truck after he took it back) is his. A porter who takes it off a MULE
or its truck with the cargo menu reports `put ground` where he stands, then the ordinary take. A refused `CASES` request is
logged whole: what was asked (from, to, place), where the porter stood, and the server's entire answer.

### Untouched MULE item agreement

Status: In development (2026-12-05). The server protocol, the mod decisions, the native replacement and the amount write are implemented; the replacement and the amount await their live check.

`POST /coop/cases` accepts `{"op":"fix","id":"m<uuid>.<round>","item":123,"amount":125.5}`. Here `item` is the
catalogue name hash (`Record.hash`, the `hash` of a case's `make`), not a case's numeric `item` type. It must be a
nonzero 32-bit unsigned integer; `amount` is required, finite and between 0 and 1000000. No position, `from`, `ref`
or holder is needed. Only the current round after its restock wait accepts a fix. It creates no case and does not
advance the round. An identical report succeeds idempotently; a different item or amount returns 409. Both answers
carry `{"format":1,"code":"mule-fixed","mule":{"uuid":"...","round":0,"restock_in":0,"item":123,"amount":125.5}}`.
A spent, future or waiting round returns 409 `mule-round` with the current `mule` metadata.

The feed includes optional `item` and `amount` in each fixed `mules` entry, even for round 0. The server saves them in
the existing `mules` map. A successful take through `make` advances the round and clears the fix along with the
ordinary restock wait; the next open round can choose a new item. The fix never enters `world_set` or the case caps.

With `case_ledger` and `share_world_cargo` enabled, the mod reports only category 4/5 records still carried by their
MULE, and only in that MULE's authority game (`Local.muleAuthority`). It waits for the first feed and for `hello`
reconciliation. A fixed different hash requests `ReplaceMule` (once per round per session, for that one category 4 record; a MULE with zero or several carried category 4 records is skipped and logged once) with the local record index, handle and carrier, the
chosen hash and amount, and the friendly category. Equal hashes, detached loot and category 16 records are left
alone. A fix reply, including a competing writer's 409, updates the local round metadata. Failed reports retry;
replacement attempts are spaced by the existing ledger retry interval. Claimed or spent rounds always keep out their
local rolls, including when only the round metadata or `world_set` reveals the claim.

`nativeMuleCargoReplace` runs on the game thread. It checks the bytes of three game functions once (a mismatch logs
`MULECARGO fix replacement unavailable` once and keeps the record), then `mulecargo::replace` runs this order: look the
item up by hash (`0x33c8ce0`; it must carry that name hash and no mission), find the MULE's carrier (the actor's pointer
at `+0xe58`) and the local record (index still holding the handle); only then delete the record (`0x2ca00d0(manager,
record)`, as the game's own restock does) and call `0x2c47290(carrier, item, slot type, friendly)`, which queues the
item and returns a non-zero handle. The slot type is 3 for an item whose `+0x3e` is 0, else 0x18. The call sets no
amount: the new record first carries the item's default. The returned handle arms a short watch: on each following
tick (at most 8) the record is found by that handle; only if its item hash, category (4) and carrier are those just created,
and the ledger's amount is finite, above 0 and different from the record's, the f32 at record `+0x100` is written (never the
catalogue's `item+0x48`) on the game thread and read back. No game setter exists after creation. A record that does not
show in time, or does not match, is left alone and logged. The decision code is tested through fake native interfaces,
including that a missing item, carrier or record deletes nothing and that nothing is written to an unvalidated record.

Still to confirm live (a MULE at a camp, two games):

- The record is detached cleanly from the carrier and the new record appears within a tick or two: one record on that
  carrier, the chosen hash, in the carried state (the post-attach location and flags are not verified).
- The attach works while the old record is still draining, and running it twice makes no duplicate or second roll.
- A fixed item outside the MULE's usual candidates (the creator skips the catalogue unlock filter) is accepted by the
  UI and the save; the cargo quota (category 4) is not full (a full quota gives no cargo).
- The catalogue lookup is safe once a save is loaded and the item pointer stays valid across loads.
- A friendly MULE's extra delivery item is not disturbed. Dropping the MULE and saving/loading keeps the chosen item.
- The ledger's amount (now applied by the watch above; the live check is pending): the `MULECARGO fix amount set ...` line shows the written value read back, and the cargo menu shows that amount on the MULE's item in both games.

## Generated lost cargo

The lost cargo found lying in the open world (with or without a destination) comes from **generators**, not from the
map's cargo locators.

**Known (static):**

| What | Where |
|---|---|
| Resources | `DSLostBaggageGeneratorBaseResource` (`+0x90` `UniqueId`, `+0x94` `RegenerationPeriod`, `+0x78`/`+0x80`/`+0x88` enable, MULE-or-BT-area and force-disable facts, `+0x9a` `MuleDoesNotTake`, `+0xa0` `RespawnDistance`); `DSGenericLostBaggageGeneratorResource` adds `+0xb0` Locator and `+0xbc` Radius; `DSLostBaggageGeneratorToPostResource` puts its cargo into a post or terminal (`0x2cd2040`) instead of the world |
| Manager | `*(image+0x7c0e468)` (ctor `0x342fed0`); one 0x20-byte slot per generator at `+0x58` (count `+0x50`): `+0` history list, `+8` the generator's random seed, `+0xc` `UniqueId`, `+0x10` generator index, `+0x12` live node count, `+0x16` flags (bit 3 generated, bit 7 disabled), `+0x18` time |
| History node (0x40) | `+0x20` the record's handle, `+0x28` time made, `+0x34` item hash, `+0x3c` candidate list id |
| Saved | the slots and nodes, in their own save section (`0x3456c80` save, `0x3445b00` load); the record in the cargo section |
| When | `0x3454400` asks a spatial index for generators near the porter and calls `0x3451fb0` per slot: the facts must allow it; a slot that has generated waits `RegenerationPeriod` (0 = never again) after its item is picked up or removed (from its making, for delivery generators), and only once its old record is gone |
| What | item, history text, place (locator plus an offset within Radius, then a ground ray) and amount (by weather) from the slot's seed with the generator `s*0x19660d+0x3c6ef35f`; **the seed starts as the `UniqueId`** and is saved after every draw (`0x3452730`, `0x342ca20`, `0x343a830`) |
| Creation | job `0x3443810` calls `0x2c470e0` at `0x3443d3d`; category 0 (simple pickup) or 7 DynamicOffline (with a destination); the handle is a dynamic-order id from a counter (`0x33a39d0`: `(10000000+counter) & 0xffffff` with bit 61); **no GUID** |
| Removal | the record free path `0x2c948e0` queues the handle for the generators (`0x345ea30`); `0x3447eb0` unlinks the node and starts the regeneration time |

**Identity.** The record carries nothing that is the same in two games: its handle comes from a counter and its GUID is
null. The generator is: `UniqueId` is resource data, and the game makes at most one item per generator at a time (its
old record must be gone first; hypothesis `G2`). The mod finds a record's generator by its handle in the slots'
history nodes. The ledger id is `g<UniqueId>` while that item lives. Whether two games make the same item at the same
place depends on the seed history (the number of draws since the start) and on catalogue unlocks and weather: for two
players at a similar point of the story it is likely (hypothesis `G1`); the design does not need it, because the id is
the generator, not the item.

**Respawn as the game does it.** When a `g` case ends (delivered, used up), the server retires the id until
`RegenerationPeriod` seconds later (the generator's own value, sent by the game that ended it; 0 = for good). While it is
retired every game keeps that generator's item out; after it, the next item any game makes is untouched again. Two
ways to keep it out:

| Way | How | Verdict |
|---|---|---|
| Delete | `DeleteBaggage` of the game's item: its own free path then starts that game's regeneration time, as if it was picked up | first (no new call) |
| Disable | set slot flag bit 7 (`0x80`; checked at the top of `0x3451fb0`, kept by the flag clears in `0x3454400` and `0x3443810`), clear it when the retirement ends | second; the flag is saved with the slot, so it must be cleared when group play ends (hypothesis `G4`) |

**Other order cargo.** Order cargo the mission system makes (`0x33a1aa0` and its siblings) has the order id at `+0xb0`
and a handle with the unit in bits 48..53: static for the story's orders (the story units), counter-based for dynamic
orders, which stay each porter's own.

**Not cargo records.** Chiral crystals dropped by BTs are `DSCrystalEntity` objects with a drop probability (the game's
random numbers, not a seed). Decided: they stay per player. Each game keeps its own crystal drops and pickups, and nothing
about them is shared: a crystal has no record identity to share, and it credits a currency rather than a carried item. The BT catcher's carried item (`0x29ab360`) is a cargo record of
category 0 with no GUID: unknown identity, left per game. Map-placed crystals and BT drops are both entries of the
game's collectible manager ([game_offsets.md](../../mod/game_offsets.md#chiral-crystals-in-the-world-collectibles));
the lab reader `wcargo crystals [near R]` lists them.

### Built: map-placed cargo and creation veto

Phases 1 and 2 use `share_world_cargo`, the existing default-on world-cargo setting under `case_ledger`.
The server's `world_cargo` rule follows `cargo` and defaults to on. Map ids use GUID bytes in record order,
without UUID byte swapping. Ended map cases leave the case list after 600 s; a separate persistent retired list
keeps their identity, condition and last place without a count limit. An owner can reset retired map ids in an area.
Generated cases retain the existing seed-round behavior below.

Every case feed includes `world_set`, claimed map and generator ids through the same bounded pages and version
cursor as the case feed, plus `retired` entries changed within the requested area and radius. A full read lists every
world id; games retain their old cache until its last page, merging new claims as pages arrive. This keeps the local
creation veto ready for a distant locator. The cache is scoped to endpoint and credential digest and read before
world loading. A first connection without a cache still needs its first server feed; a changed server world clears
stale claims on that feed. The veto blocks original creations; mod copies are made with no origin and then tagged
only after they match the core's expected creation, with a checked readback. Untagged records cannot match map cases
by item hash.

Generator history is linked after creation, so a byte-checked wrapper on `0x3443810` supplies its slot's UniqueId
and the job's final seed (`+0x74`) through thread-local context to the `0x2c470e0` veto. The game's generator job
continues its bookkeeping when a creation is suppressed. Unknown: whether that bookkeeping needs additional cleanup
in the real game. A restored save record bypasses creation and is handled by census reconciliation.

### Built: generated lost cargo

Phase 3 was built before phase 1 (two live copies of the prologue showed that its loose lost cargo is generated: records of
kind 0, category 7, no GUID, handles from the dynamic-order counter, linked from a generator slot, identical in both copies).
It differs from the design above in two ways, both because the game does not say whether a generator makes its item again:

- The ledger id is `g<UniqueId>.<seed>` (both decimal; the seed is the slot's `+0x8` while its item exists), not `g<UniqueId>`
  with a server retirement time. A later round is another id, so no id is ever reused; the server keeps an ended `g` case for
  good (oldest first beyond the same bound as delivered story units) and a late game is told to remove its copy. A game whose
  draws differ gets another seed and simply keeps its copy (not shared, nothing refused).
- The claim is read from the record alone: the core names a record at first sight through its generator link, so it works
  whether the game unlinks the node on pick-up or not, and a record linked to a claimed round is deleted each time it appears
  (the same round made again, or streamed in late). The `WCARGO` log lines report what the game does (G2, G3).

Reference: [group-cargo.md](../reference/features/group-cargo.md#generated-lost-cargo-share_world_cargo). Key: `share_world_cargo`.

## MULE posts and lockers

A MULE post is a place, not a cargo origin. It is a `DSMulePostConstructionPoint` (a `DSConstructionPoint`) whose
carrier type is 9 (`MulePost`), and the cargo records on it keep the family of whatever made them.

| What a record on a post shows | Where | Meaning |
|---|---|---|
| Carrier type | `+0x80` | 9, `MulePost` |
| Carrier id | `+0x84` | a per-game index into the construction manager's object array, not stable across copies |
| Slot | `+0x90` | the carrier slot object |
| Slot kind | `slot + 1` | 19 private, 20 public, 22 supply |

**Known.** The construction id is read the way the game's own postbox path (`0x2c692c0`) reads it: the object at
`*(image+0x7bf4960) + 0x80 + (carrierId & 0x1fff) * 0x710`, its id at `+0x30`. A record whose carrier id is
`0x1fffff` is on no carrier and is skipped, and a slot kind other than 19, 20 or 22 is left unknown.

**The ledger.** A case in a post is `where=shelf` (the place shared lockers already use), held by the account, and its
`carrier` is `post-<construction id>-<slot kind>`. The local carrier id is never sent: two copies of the build give the
same post different indices. When the construction cannot be read the storage text stays `locker`, as it does for a
terminal shelf (the record alone does not establish a terminal facility's construction id).

**Contents.** A post's contents are ordinary cargo records, so each keeps its family: a map item `w`, a generated
item `g`, a MULE item `m`, an order unit `u`, or a porter's own case. A world item taken from a post is claimed like
any take when it reaches the porter's back (`make`), and every other game's copy goes. When a MULE's authority
delivers a stolen ledger case to a post it reports `put` to `post` with the post's carrier; every game near shows it there
([Home to the post](#mule-cargo)). A post's contents are never named in a porter's `hello`.

**Lab.** `wcargo posts [near R]` lists the records on MULE posts: the local carrier id, the construction id and slot
kind it maps to, the record index and the id family. No server id family and no case schema change.

## Persistence: load, streaming, area change

| Event | What the game does | Known / hypothesis |
|---|---|---|
| Save and load | every record of the 7832 is written and read back in its slot, with `+0x18`, `+0xde`, place, condition, amount | known (`0x2cce980`, `0x2c9b1d0`; H1, H9 live) |
| Resource streams in | its map locators are queued; each is made unless an in-use record carries its GUID | known (above) |
| Area change / load fix-up | `0x2c96d30` (from `0x2cb7f10`) walks the records: rebinds carried records to their carrier by the saved carrier name hash `+0x88` (the actor's `+0xc`), frees records whose carrier is gone or that belong to another area under some conditions, keeps story records | known for the code, meaning of each branch hypothesis |
| Entity | records exist for the whole world; only records near the porter get a `DSBaggage2Entity` (263 of 264 entities were a sleeping pool in Episode 1) | known (2026-11-03 live) |

The record array is global, so a game holds records of map cargo far from its porter, made when the resource holding
the locator streamed in. Keeping a taken item gone therefore has three possible hooks:

| Option | How | Cost | Verdict |
|---|---|---|---|
| Continuous reconcile | each tick, a record whose origin id the ledger gives to another holder, or has retired, and that is not this game's ledger copy, is deleted (`Action::Delete`) | no new hook; a freed copy is made again at the next stream-in and deleted again; a short window after a load before the first feed | **first**: uses only verified calls (H5) |
| Tag the ledger's copies | a copy the mod makes for a ledger case gets the origin GUID at `+0xde` | one field write, saved with the record | **with the first**: no duplicate from the game's own locator while the copy exists (`W4`) |
| Creation veto | wrap `0x2c470e0` (13-byte prologue, no rip-relative bytes) and drop a creation whose GUID (creation `+0x84`) is in the retired or held-elsewhere set | one inline hook on a function with about 45 callers, under the manager's lock | **second**: no record, no flicker, no window; needs the set before the first stream-in (a local cache) |
| The game's own "collected" flag | none found: no used-GUID list in the delete path | — | not available |

## The design

### Ids

A world case has a deterministic id, built by every game from the record alone, so the first game to report it makes
it and every other game names the same case (the story-unit precedent, `u<mission>.<unit>`).

| Family | Id | Read from | Lives |
|---|---|---|---|
| Map-placed | `w<32 hex>` | origin GUID `+0xde` | until it ends; then retired for good |
| Generated lost cargo (world or post) | `g<UniqueId hex>` | the generator slot whose history node holds the record's handle | while that item lives; retired for the generator's `RegenerationPeriod` |
| MULE carried cargo | `m<32 hex>.<k>` | MULE locator ObjectUUID (actor `+0x18` -> locator `+0x8`) of the carrier (`+0x80` = 8, `+0x84` = the MULE's actor id); `k` the MULE's loot round on the server | until taken; round `k+1` opens after the restock time |
| MULE knock-out item (category 16) | `m<32 hex>.d<k>` | the MULE whose actor handle the game stored at the spawn | as above, own round |
| Order cargo of a shared order | `u<mission>.<unit>` | unchanged ([case ledger](case-ledger.md#story-units-in-the-ledger)) | unchanged |

A record that has none of these keeps today's rule (a porter's own until they set it down; then a `c` case).

### Which records

The core takes a record as a world item when it has a world id and it is not order cargo (`+0xb0` set: a story unit
when the order is shared, the porter's own otherwise). The category is not a filter: map-placed records are made
with category 0 (the locator path never sets `+0x4c`; hypothesis, `W1`), the same value as a porter's private items.
"No GUID" is the all-zero GUID (the fill compares with a 16-byte global in `.bss`, `0x4f6be68`, which no code writes).

### Flows

| Event | This game | Ledger |
|---|---|---|
| A porter picks up a world item | `make` with its id, `where` porter (the claim), in the frame it reaches their back; poke | first `make` creates the case `porter` them; a later one answers the existing case (`existing`) |
| The claim answers another holder | delete the copy from their back, notice "Ann has it" | unchanged |
| The claim answers `ground` elsewhere (someone set it down there) | delete their copy; the convergence loop shows the ledger's | they may `take` it there |
| Set down, give, vehicle, shelf, deliver, lose | the case ledger's flows, unchanged | as for any case |
| Used up, broken, delivered and freed | `gone` / `deliver` | the case ends and its id is **retired**: kept for good |
| Another game streams the item in | reconcile deletes it (phase 1) or the creation veto drops it (phase 2) | — |
| The ledger shows the case on the ground | `Create` at the ledger's place, then write the origin GUID to `+0xde` (tag) | — |
| A load | `hello` names tagged and carried items by id (exact, as units) | keep / remove |

### Server

- `/coop/cases` `make` with an `id` of a world form is idempotent by id, as `makeUnit` is; the server checks the form
  (prefix and length) only, because no game can prove where its item came from.
- World cases do not count toward the 200 cases a player brings in. The total of live cases is not capped (the server
  logs a warning above 20000), but one claimer may have at most 5000 live generated, map and MULE cases: their further
  claims are refused with 429 (a flood bound, far above any real play; logged once). Ended generated and MULE cases are
  kept in a done set of their own (20000, oldest first out) so they never push delivered story units out of theirs.
- **Retired ids**: an ended world case leaves the case list after the 10 minutes as today, and its id with its place
  (x, z, area) goes into a retired list saved in `world.json`. The feed carries `retired` (ids changed since the
  version, within the radius; a full read gives all in the radius). At most 20000 retired ids are kept, the oldest go first
  (logged once). The feed's `mules` rows are only those changed since the client's cursor (all on a full read); a client keeps
  each MULE's last row, so old clients work as before.
- Admin: `openstrand-server` gets a rule `world_cargo` (on by default in group play, the server's `cargo` rule must be
  on too) and an admin command to un-retire ids of an area (a world reset of its cargo).
- Linked servers: world cases and retired ids stay on their server (like cases today).

### Mod

- `cargo::Record` gains the origin GUID (`+0xde`), category (`+0x104`), `+0xf0`/`+0xf4` and `+0x88`.
- The core's world set: ids held by another porter, stored by another, or retired, within the feed's radius plus the
  porter's own; a record in the set that is not this game's ledger copy is deleted (outside the 15 m veto rule: the copy
  is usually far away when it streams in).
- A world-item take is reported without the 0.5 m walk (the frame rule the ledger already uses).
- Cache (phase 2): the world set is written beside the mod config per endpoint and credential digest and read at start, so the creation veto
  works before the first feed after a load.
- Config: `share_world_cargo` (on with `case_ledger` in group play; `false` is the kill switch: world items stay per game, as
  today).

### Interplay

- **Story units:** a record with an order this game shares is a unit (`u…`), never a world item; map cargo is never
  order cargo by itself.
- **Lost-cargo missions:** a world item a porter loses on death is `lose` as any case; the game's own lost-cargo mission
  shows it to the others, and the server's rule against a mission whose cases lie on the ground already covers it.
- **MULE authority:** see [MULE cargo](#mule-cargo).
- **Lost cargo at posts and terminals** (`DSLostBaggageGeneratorToPostResource`): the same `g` ids; a MULE post's
  contents are whatever records lie on its carrier (type 9), each with its own family's id; the carrier id itself is
  not shared.
- **Shared lockers and postboxes:** a world item put in a shared locker is a `shelf` case of its holder; the game's
  locker missions stay the transport for other players' items (unchanged).
- **Strandbox and jobs:** cargo a job makes is not a world item (no world id); a job may mark its own cases.

## Tests

Game-free first; each protection has a mutant that must fail.

| Layer | Tests | Mutants |
|---|---|---|
| Server (`world/cases.h`) | world `make` by id: first makes, the rest get `existing`; form check per prefix; world cases outside the per-player count; retired list saved and loaded, in the feed by area and radius (`since` and full read); a `g` retirement that ends at its time; a `m` round that moves to `k+1` on a claim and reopens at its restock time; warnings past the soft limits, never a refusal; admin un-retire | world make not idempotent; retired id pruned after 10 minutes; retired list missing from a full read; a world case counted against the 200; a round not advanced on a claim; a `g` retirement that never ends |
| Mod core (`mod/caseledger.h`) | world id from a record (GUID, generator node, MULE carrier); claim in the frame of the pick-up; a claim answered by another holder removes the copy; the world set deletes a streamed-in copy, never this game's own ledger copy; the tag written once to a ledger copy; `hello` by world id after a load; the kill switch | loser keeps their copy; a retired id made again is kept; the tag not written; the ledger's own copy deleted; hello names a world item by item hash only |
| MULE fix (`world/cases_test.cpp`, `mod/mulecargo_test.cpp`, `mod/caseledger_test.cpp`) | first writer, competing 409, feed, save/load, restock clearing; authority report, different-item replacement, equal-item no-op, retries and claimed-round keep-out | fix overwritten or allowed for another round; fix omitted from feed/save or retained at restock; authority, carried-record, equal-item or claimed-round checks removed; report or replacement omitted |
| Fake world (`mod_test_cases`) | new commands: `place GUID HASH X Y Z` (a map locator), `stream` (the game's stream-in with the fill's rule: a locator is made unless an in-use record has its GUID), `gen ID HASH X Y Z` (a generator item), `mule UUID HASH` (a MULE carrying an item), `consume HASH` (used up) | `fake-world-no-tag.so` (copies not tagged: the stream makes a second one) |
| Socket (`test_world_cargo.py`, two and three fake games on the real server) | `first` two porters at one map item: one keeps it; `stream` the other game streams the item in again and it is removed; `reload` the holder loads and keeps it; `consume` a used-up item never comes back in any game; `putdown` set down elsewhere, every game shows it there and nowhere else; `regen` a generator item retired for its period, then back; `mule` a MULE's drop taken in one game is gone from the other's asleep copy; `kill` `"world_cargo":false` leaves every game its own | the mutant builds above, and the server mutants through the socket |

## Live checks

Each is one hypothesis with what to read and what proves or disproves it. The session 1 readers are lab commands of a
copy started with `puppet_probe` (`puppet.cargo` lines; refused in a release build), in `mod/worldlab.h` and
`mod/recprobe.h`: `rec INDEX` prints `+0xde` (`guid`), `+0x104` (`cat`), `+0xc4`, `+0x88`, `+0xf0`, `+0xf4`, `+0xfc`, `+0x23c`
and the item's own hash; `wcargo census guid|used [near R | at R X Y Z]` and `wcargo census find GUID` list every record in use
(far ones included) as one line each, with digests of the GUID set for comparing two copies; `wcargo gen [all]` is the
generator census (manager `*(image+0x7c0e468)`, slots at the pointer `+0x58`, stride 0x20: `UniqueId`, seed, flags, node count,
node handles with the cargo record that has each handle); `wcargo counter` reads the mission-system counter; `wcargo tag INDEX
GUID` and `wcargo untag INDEX` are W4's guarded write. `wcargo mule [near R] STAMP` lists MULEs within R metres of the
porter (default 150 m), with locator UUID,
actor address, GameActor id read at `+0xe58`, name hash, and records on carrier 8 (index, category, handle, item hash,
`+0xfc`). Nearby category 16 ground records are listed separately as candidates, not proven ownership.

**Map checks: two copies, `ep3-28h`, near GUID-bearing map cargo.** Keep an untouched GUID item for comparison.
W0 is a separate prologue check; the prologue loose cargo is generated or order cargo, not a map-item baseline.

| Id | Hypothesis | Read and do | Proves / disproves |
|---|---|---|---|
| W1 | Map items carry their locator GUID, the same in both games | census of GUID records in both copies (the record array is global: far records count too); compare GUID, item hash, place | same GUID with same hash and place (within 1 cm) in both: proves; GUIDs differ or none on map items: disproves (then hash + place) |
| W0 | The scattered cargo is order cargo, not map cargo | `rec` of units 2 and 3 | `+0xb0` the order, null GUID, category 1 or 2 |
| W2 | A held map item is never made twice | s0 picks up a GUID item (E), goes 3 km away (`goto`) and back | one record with that GUID after the return |
| W5 | The GUID survives a load | s0 still carrying it: save, title, Continue | carried record `+0xde` unchanged, still one record |
| W3 | A freed map item comes back at the next stream-in | s1 `delete`s another GUID item, goes 3 km away and back; then the same with save, title, Continue | a record with that GUID at its map place: respawn (the ledger must keep it out); none: the game keeps a used list we have not found |
| W4 | A tagged copy blocks the locator | s1 deletes item X, `create`s a crate 20 m away, `field` writes X's GUID to its `+0xde` and `+0xe6`, away and back; then deletes the crate, away and back | X not made while the crate lives; X back after it is deleted |
| G0 | The generator slots read as described | generator census in both copies | `UniqueId`s sorted, seeds equal in both (same save), flags and nodes readable; any generated item's handle found in one node |
| C1 | The mission-system counter is saved | read `*(image+0x7c0aff8)+0xa8` before and after the W5 load | equal: saved; reset: not |

**Session 2: two copies, `ep3-28h`, a MULE camp and open ground.**

| Id | Hypothesis | Read and do | Proves / disproves |
|---|---|---|---|
| M1 | MULE cargo exists from the MULE's init, one record per MULE | MULE census at the camp in both copies | a category 4 record on a type 8 carrier per MULE, null GUID, `+0xfc` equal to the actor's `+0xc` |
| M7 | The MULE's names are the same in both games | MULE census: locator UUID and `+0xfc` per MULE | equal per locator: proves |
| M3 | The two games roll different items | compare the item hashes per MULE | differ: the round design is needed; equal: one item comes free for a shared save |
| M5 | The knock-out drop is the same record | knock a MULE out; `rec` its cargo | same `+0x18`, location 2 -> 1, carrier 8 -> 0, no new record; a category 16 record beside it when the spawn conditions hold |
| M4 | Stream-out deletes, stream-in rolls again | go 3 km away and back | the old handle gone, a new record (maybe another item) |
| M11 | MULE posts hold generated lost cargo | records on a type 9 carrier at the camp: category, handle bit 61, generator node | handle in a `ToPost` generator's node: `g` covers posts; a GUID: map-placed; neither: player or mission cargo |
| G1 | A generator makes the same item at the same place in both games | walk both porters to a generator's locator; census after it makes its item | same hash and place within 1 m: proves for equal progress |
| G2 | One live item per generator | generator census | no slot with more than one node |
| G4 | Slot flag bit 7 stops a generator and is saved | set `+0x16 \|= 0x80` on a slot whose item is gone, wait past its period near it, then save and load | no new item; the flag still set after the load |

### MULE round live procedure

Two disposable copies at an Episode 3 MULE camp, one fresh server world, `case_ledger` and `share_world_cargo` enabled.
Use each process's own stamp for `puppet.cargo` and `pad.script`; all coordinates below are game axes.

1. Both copies: `wcargo mule near 150 STAMP`, then `rec INDEX STAMP` for each cargo row. Compare UUIDs, actor name
   hashes and category 4/5/16 records. Record any unmatched or ambiguous category 16 drop.
2. A: `mule 0 STAMP` knocks out the nearest standing MULE. Both copies: repeat the census and record reads. Follow
   the old handle through the drop; record any new category 16 handle separately.
3. A: stand at the dropped case and run a pad script with `pad STAMP`, `key E 1500`, `wait 1000`. Read its record to
   confirm carrier 1. Read the case feed: one `m<uuid>.0`, holder A, next round 1. B's matching origin records must
   be absent, including a knock-out item that the identity reader can associate.
4. Before restock, B leaves by 3 km and returns; repeat `wcargo mule near 150 STAMP` and `wcargo census used near 30
   STAMP`. Re-init may briefly make cargo; reconcile must delete it. Save and reload B and repeat.
5. Use a short server `mule_restock_minutes` for a separate round test. After the feed's `restock_in` reaches 0,
   stream B out and in. If the game makes a fresh roll it remains and claims `.1` on take. No forced restock is
   expected if the game makes none.
6. Let an awake authority MULE steal an already claimed case from A; read carrier 8 and the same handle. The feed
   must say `where: mule`, holder the UUID. B must draw no case. Knock the thief out with `mule 0 STAMP`; once the
   real record is on the ground the authority must report `put ground`, and both games must have one case there.
   Repeat with a MULE's delivery to a camp post (carrier 9): `put post`, a copy at the post in B, B's take. Repeat after an authority
   handoff. Do not simulate theft by rewriting only the record's carrier fields: that bypasses the game's carrier.
   The smoke `mulesteal` runs this step for a crate lying in the camp (recipe and unknowns:
   [Live MULE theft](#live-mule-theft-the-recipe-and-the-unknowns)).

### MULE post live procedure

Two disposable copies at the Episode 3 MULE camp at `1370,216,150`, both on the same save, `case_ledger` and
`share_world_cargo` on. Stand at least 60 m from the camp: nearer, the porter is attacked. Send each command with the
process's own stamp.

| Id | Hypothesis | Read and do | Proves / disproves |
|---|---|---|---|
| P0 | A post's contents are records on carrier type 9 in slots 19/20/22 | Both copies: `wcargo posts near 80 STAMP`, then `rec INDEX STAMP` for each row | carrier 9 rows exist and their construction ids, slots, categories, hashes and families compare; a fresh camp with no rows in either copy is empty (no pre-stock) |
| P1 | The construction id is the same in both copies while the carrier index is not | Compare `construction=` and `cid=` for the same post in both copies; save, load, compare again | same construction id: a safe ledger holder; different: the carrier stays `locker` and the next candidate is the camp or post locator |
| P2 | A stolen case delivered to a post keeps its record | Let a MULE steal a ledger case and deliver it to a post; follow `rec` each second and the case feed | the same handle and case id, location 2, carrier 9 and the post's construction id and slot: one record moved; a new handle: the origin id must carry the case |
| P3 | A world item taken from a post is claimed once | Find a `w`, `g` or `m` row with `wcargo posts`; take it in one game; read the feed and both censuses | one `make` for the id, the other copy gone, and the post is not the item's identity |
| P5 | A post or terminal fed by a ToPost generator holds a `g` item | `wcargo gen all`; match a node's handle to a record on a post; take it | a node to record link: the family is `g<UniqueId>.<seed>`; no node: the post holds only player or mission cargo |

### Live MULE theft: the recipe and the unknowns

P2 needs the game's own MULE to take a ledger case and carry it to its post. `wcargo gather` (the game's take-baggage method
`0x2acc050`) puts the record on the MULE (location 2, carrier 8, same handle, matched through the record's slot to the actor's
carrier at `+0xe58`), but the MULE then kept it for 15 minutes and never delivered: the native take alone gives it no errand.
The smoke `mulesteal` (`dskit smoke mulesteal TAG`, tools/dskit) asks two questions in two runs. Its default makes the theft with
that take call and judges the mod's part: the ledger, the post (the game that runs the MULE takes the case home) and the take-back.
`MULESTEAL_RECIPES=natural` forces nothing and lets the game's AI act.

What the game does (static, from the AI's data names and the actor code; not verified live except the third point):

- The theft is behaviour data: `mule_chase_baggage_pickup`, `mule_notice_discovery_baggage_pickup`, `sticky_gun_baggage`,
  `rob_truck_baggage`, `pickup_baggage`, `mule_deliver_baggage` (to the camp's post) and `give_up_pickup_baggage`, with the terms
  for a MULE's backpack or temporary baggage and for the cargo a MULE is picking up. The pick-up moves the record into the MULE's
  `MuleBackPack` slot (24) of its carrier; delivery moves it to a post carrier (type 9) or drops it when the MULE is downed.
- It is fed by the baggage radar and the MULE's Odradek (knowledge 0x53, radar baggage; 0x88, temporary baggage, from the
  actor's `+0xea4` bit 1). A MULE with its own sensors also notices cargo the camp's phase calls for. Whether the radar counts a
  crate lying alone or only cargo on a porter or vehicle is not known.
- Seen live (a lab session with the porter's invulnerability off): the camp beat the porter, his cases fell, and a MULE picked
  up a cargo record lying near it by its own AI. The porter then died and the game took his cargo, so delivery was never seen.
  With the porter's invulnerability on (`godmode`) the game skips the whole hit, so he is never knocked down and a carried case
  is never robbed; a crate lying on the ground is not affected.

What the kit can drive: a crate on the ground (`puppet.cargo create`), exact places (`puppet.ride place`, `goto`), every camp on
alert (`puppet.cargo mule 9`, the game's own phase function), the porter's invulnerability, `worldmules` (which game runs each
MULE), `wcargo mule|posts|census|take`, `rec`. It cannot read a MULE's task, its actor flags or its camp's phase outside
`wcargo gather`'s own line, so the smoke follows the MULE's place and its distance to the post as the proxy for "carrying it".

The recipe (a ladder; the first theft ends it). Two copies at the Lake Knot camp (`1370,216,150`), `case_ledger`,
`share_world_cargo`, `group_enemies` and `group_enemy_authority` on (the nearer Sam's game runs the camp; without authority
both games' MULEs act on their own copy of the crate and both report), the porter's invulnerability on:

1. calm: a crate lies 3 m from the camp's central MULE; the porter stands 90 m away (the other 150 m), so only the radar and the
   camp's own sensors can send a MULE to it. Wait 4 minutes.
2. alert: every camp put on alert; wait 5 minutes.
3. near: the porter 35 m from the camp for 3 minutes (the camp fights him, nothing hurts him), then away for 2.
4. carried (opt-in): the porter carries the crate with invulnerability off, 35 m from the camp, until it leaves his back or a
   minute passes. The only way a porter's own load is robbed; the porter died once this way, and then the case is lost cargo.

Then the record is followed every 15 s for up to 15 minutes (the lab's 15 minute gather never delivered): on a MULE carrier
with the same handle, `mule` on the server (holder the MULE's locator UUID), no copy in the other game; on a post carrier with the
post's construction id and slot, `shelf` with carrier `post-CONSTRUCTION-SLOT` held by the game that runs the MULE, still no copy
in the other game; then `wcargo take INDEX` puts it back on that porter and the ledger says `porter`. No second record in either
game at any time (45 s grace for the server's changes).

Option not taken: forcing the steal task natively (writing the actor's flags `+0xea4` bit 1 or 25 and `+0x120`, or the HTN's
baggage target, then forcing a destination with `mulegoal`/`mulegoto`). It would only reproduce what the lab already shows and
bypass the logic under test; a flag set without the AI's plan leaves a MULE holding cargo it never delivers, and a forced
destination skips the game's own post logic. If the AI answers no rung, the next steps are a lab line that prints a MULE's
`+0xea4` and its camp's phase (so a MULE that holds the cargo but waits can be told from one that never saw it), and the
carried rung on a lab save with a porter who may be beaten.

Unknowns the first run reads: which rung (if any) the real AI answers and after how long; whether the ledger reports `put mule`
for a ground crate taken while the porter stands 90 m away (the 150 m rule) or only after the move; the delivery time; whether
the other game shows the case on the post (by design not: a shelf held by another account is drawn by nothing); whether the alert
camp comes for the porter and so away from the crate.

## Phases

Estimates in engineer-agent days, tests and mutants included; each phase ends with its live check.

| Phase | What | Days | Needs |
|---|---|---|---|
| 0 | Lab readers (rec fields, GUID census, generator census, MULE census); live session 1 | 0.5 | — |
| 1 | **Map-placed cargo** (`w`): server world make, retired list, feed, rule `world_cargo`, server-page warnings; mod: origin GUID in the record, claim on take, the world set with delete, the tag on ledger copies, `hello` by id, kill switch; fake-world locator model; socket tests | 4 | W1, W3, W4 |
| 2 | Creation veto on `0x2c470e0` (GUID and generator keys) and the local cache: no flicker, no window after a load | 1.5 | phase 1 |
| 3 | **Generated lost cargo** (`g`): handle -> generator map, claim, retirement for the period, delete (then slot disable) | 2 | G0-G2, G4; live session 2 |
| 4 | **MULE cargo** (`m`): rounds, the `mule` place for stolen cases, keep-out after a take, the knock-out item; untouched-round item fixes and replacement decisions, with native replacement through the game's MULE fill call | 3.5 | M1-M7; world MULE authority |
| 5 | MULE posts and post generators, from M11's answer | 1-2 | phase 3 |
| 6 | Chiral crystals (`DSCrystalEntity`): researched; decided per player, nothing shared | done | — |

Ships first: phase 1. Its identity and the game's own duplicate rule are read in the code, it uses only calls that
have run live (create, delete, field write), it covers the most visible case (the same crate taken twice), and every
later family reuses its server and core parts.
