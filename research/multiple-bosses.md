# Several bosses at once

Engineering reference for contributors building OpenStrand job traps with more than one boss alive at the same time
(a titan and a whale together, two or more catchers, two titans, a catcher boss with Higgs, Cliff's soldiers or MULEs).
It records what the catcher manager and the actor units allow, read in the executable, separates what is proven from
what is inferred, and gives a design and an ordered plan of live probes. Status: **In development** (2026-11-24):
steps 1 to 3 and step 6 of the plan are built behind the lab gate and tested game-free (see
[Wiring the reader](#wiring-the-reader)); nothing here has run in a game.

Target: Steam Director's Cut build 13300582, executable SHA-256
`9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`. Addresses are RVAs (image base `0x140000000`).
`C = *(image+0x7bee060)` is the catcher manager, `M = *(image+0x7bbb8c0)` the actor manager, `T` a territory
(`DSCatcherTerritoryLocator`), `R` its unit resource (`T+0x70`), `P` its parameter resource (`T+0x88`, else `R+0x60`).
Field names follow [game_offsets.md](../mod/game_offsets.md).

- [Findings](#findings)
- [Catcher manager: fight records](#catcher-manager-fight-records)
- [Unit pools and territories](#unit-pools-and-territories)
- [Per-fight and global world state](#per-fight-and-global-world-state)
- [Catcher bosses with Higgs, soldiers and MULEs](#catcher-bosses-with-higgs-soldiers-and-mules)
- [Design](#design)
- [Rules](#rules)
- [Implementation plan](#implementation-plan)
- [Wiring the reader](#wiring-the-reader)
- [Corrections to game_offsets.md](#corrections-to-game_offsetsmd)
- [Unknowns](#unknowns)

## Findings

| Question | Answer | Evidence |
|---|---|---|
| How many fight records at once | No limit in the manager: a growing array. The game itself starts one at a time (its callers check "any fight active" first); the request does not. | Binary |
| Per-fight resources with a limit | Four effect slots per manager; a fifth fight gets none (`-1`), which the game's code tolerates | Binary |
| `C+0xc0` with two fights | Set by the first fight of a run only; cleared when the last record is removed. Every reader of `C+0xc0` (the rubble update) uses the first fight's parameter while later fights run | Binary |
| A request while a fight is active | Appends a second record; no refusal, no replace, no merge | Binary |
| The game's own several-catcher cases | A catcher entity that receives its actor id registers its own record when none carries it, with no "fight active" check; getters list all active fights; end messages address one fight, the newest, or all | Binary; whether a story scene uses it: unknown |
| Titan or whale pool | `R+0x20` (MaxInstanceCount), read once when the unit is made; one unit per resource object | Binary; live: titan, whale 1, quad 4 |
| Second unit of one resource | Refused by the game (a unit already names that resource); a copy of the resource would make lookups by OriginalUUID ambiguous | Binary |
| A second titan | Raise `R+0x20` (actors) and `R+0x24` (MaxEntityCount: entity slots) before the territory is listed, so its unit is made with two actors and two entity slots. With `R+0x20` alone the second titan stays an actor without an entity | Binary; live mb4 (pool only: second titan without an entity) |
| Two territories listed | Any number, any types; the pick takes the nearest of the asked type containing the place, and may pick the same territory for two fights | Binary |
| Catcher command 1 / 4 | Ends every fight (command 1 sends to fight id `-1`; command 4 messages the manager entity) | Binary |
| Whale beside another fight | The whale's controller takes the parameter of the **newest active** fight: a whale must be the newest fight when its entity is made | Binary (getter), inferred (timing) |

## Catcher manager: fight records

**Binary-proven.**

- Records: `C+0x88` count, `C+0x8c` capacity, `C+0x90` array, stride `0x110`. The fight request `0x2a01b00` (wrapper
  `0x29fafb0`, call at `0x29fb012`) holds the manager lock `C+0xe8` for its whole body and appends a record
  (`0x2a023eb..0x2a024d3`, growing the array when full). It never reads an existing record's active byte.
- Record layout as the request builds it (stack copy at `rsp+0x120`): `+0x0` weak entity, `+0x18` the request's 4th
  argument, `+0x20`/`+0x24` actor id, `+0x28` type (`R+0x58`), `+0x29` no spawn spec, `+0x30` territory, `+0x38` and
  `+0x50` places, `+0xe0` `P+0x20` (ActiveAreaDistance), `+0xe8` a counted reference, `+0xf0` ended byte, `+0xf4` life
  percent, `+0x104` effect slot index.
- The request's steps: territory pick `0x2a0b790(C, place, type, source)` stored in `C+0x328` (one field, overwritten
  by every request: the last pick); unit lookup `0x22fac00(M, T+0x70)`; actor from the unit's `vt[+0x28]` (returns
  false when the pool is full: the request returns 0); `actor+0x100 = T`, `actor+0xc8` the territory centre; `C+0x98`
  += 1 (fights started), `C+0x9c` = the new id (the newest fight), `C+0xb8` = its type, `C+0xa0` = max(`C+0xa0`, 1),
  `*(image+0x7bee060)+0x26c` += 1; event `0x63db9ed5` reported with the id (`0x2a1c0e0`); `unit+0x248` = a second pick
  with source 0 (one field per unit).
- Only when `C+0x88` was 0 (the first record of a run, `0x2a022b6`): `C+0x478..+0x48f` zeroed, `C+0xc0 = P`,
  `C+0xc8 = P+0xb5` (IsBossMode), `C+0xc9 = P+0xbb` (IsSpawnAtEvent), `C+0xca = (P+0x90 == 1)` (TarType), and
  `0x2e13e30(*(image+0x7bf83b8))` (compacts a list in a game-wide object of `0x6a40` bytes; its purpose is unknown).
- With a territory: `C+0x1b0` = its centre, and when the list `C+0x1f0` is empty `0x2a00ab0(T, C+0x1f0)` fills it
  with the territory's area shape (`C+0x200 = 0`). The helper at `0x2a076b1..0x2a076df` samples random places inside
  `C+0x1f0`. So the fight area is one per manager, the first fight's.
- Effect slots: `C+0xd0` holds four `0x40`-byte objects (`0x2f26d30(*(image+0x7bfd940), 4)`, kind `0x1b` of that
  allocator), free indices at `C+0xd8` count / `C+0xe0`, filled 0..3. Each request takes the last free index into
  `record+0x104` and marks the slot with the fight serial (`0x2f3eb20`); with none free it stores `-1`. The record update
  (`0x2a02e43`) writes the slot's `+0x30`/`+0x34` and a place only when the index is not `-1`; the removal returns it.
- Removal, in the manager update (`0x2a724b2..0x2a726d5`): each record whose `+0xf0` is set has its actor released
  (`0x22fbd10`, after `0x2b974d0(*(image+0x7bf29b8), actor)`), its slot returned, its references released, and is
  removed by swapping in the last record (`0x29ef580`). When the count reaches 0 and `C+0x268` is 0: `C+0xa0 = 0`,
  `C+0xc0 = 0`, `C+0xc8..+0xca = 0` (`0x2a726be..0x2a726d5`). An ended record therefore lives until the next update.
- A second way in: `0x2a6d920(C, id, place, radius, x)` gives an existing catcher actor a record when no record
  carries its id (one that does only gets `+0xe0` and `+0x108` updated). Its only caller is
  `DSCatcherBaseComponent`'s `MsgSetGameActorId` handler (`0x2a53790`, message table entry `0x4c00918`). It has no
  "fight active" check and applies the same first-record rule, writing `C+0xc0` from `actor+0xf0` (`0x2a6dd3c`).
- The game's own fight starts refuse while any record is active: the natural start `0x29b1cd0` and catcher commands 0
  and 2 (`0x2a92ac3`, `0x2a9299d`) call `0x2a15050` ("any record with `+0xf0` 0") first.
- Several-fight getters: `0x2a089e0(C, list)` (entities of all active records), `0x2a08ab0(C, list)` (ids of all active
  records with an entity), `0x2a08960(C, id)` (the entity of the record with that id), `0x2a088d0` (`C+0xa0`, 7 callers).
- Ending: `0x2a6cf20(C, id, &reason, a, b)` sends the end message to the record with that id; id 0 means the newest
  (`C+0x9c`), id `-1` every active record with an entity. Catcher command 1 calls it with `-1` and `0x3dc0213f`
  (`0x2a92a8a..0x2a92aa4`): **it ends every fight**. Catcher command 4 sends `0x3d4cf4a9` to the manager's own entity
  (`0x2a1cbc0`, `C+0x250`). The crater function `0x2a003d0` ends every record with an entity. The actor release
  `0x22fbd10` -> `0x2a6ad30(C, id)` ends exactly one record.
- The last-active-record parameter `0x2a07b10(C)`: walks every record and keeps the **last** active one with an entity;
  returns its territory's `P`, else `*(*(C+0x68)+0x20)`. Callers: `0x2a9e8c1` (the whale's
  `DSStrandObjectControllerComponent`, stored at `component+0xd8`), `0x2abb936`, `0x2abc934`, `0x2abc983`, `0x2adcabf`
  (classes not identified).
- Per-record parameter use: the record update reads its own territory's `P` (`0x2a02e4c..0x2a02e7b`, `0x29be470`).

**Inferred.**

- Two fights of different types run side by side: two records, two actors updated by their own units, each record's
  own `P` for the per-record update. The data model was built for several (the getters, the slots, the id `-1`
  broadcast, the self-registering component); only the starts the game makes on its own are limited to one.
- The rubble update (`0x2ac8439`, the only reader of `C+0xc0` through the global) uses the first fight's difficulty
  parameter for every fight's rubble. It stays valid while the first fight's data is loaded; the crash recorded in
  game_offsets.md ("A catcher fight left running when its area unloads") is what happens when it is not.
- The tar type and boss-mode bytes (`C+0xc8..+0xca`) and the fight area (`C+0x1f0`) are the first fight's for the
  whole run: a second fight far from the first may get tar or rubble placed around the first.

## Unit pools and territories

**Binary-proven.**

- `0x22facd0(M, collection)` makes a unit for each `GameActorUnitResource` of the collection unless a unit of the same
  class already names that resource object (`unit+0x80`, by address). The first id is the highest `first + R+0x20` of
  the class; a unit that would pass `0x2000` is not made.
- The pool is allocated once, from `R+0x20` (`0x22f7110`, read at `0x22f713a`). Catcher unit ids are
  `(7 << 13) | index` (`0x19be0d0`).
- `0x22fac00(M, resource)` finds the unit by the resource's OriginalUUID, first match.
- Entities: the catcher unit's init (`vt[+0x48]` `0x2a00260`, called by `0x22facd0` right after the unit is made) sizes
  its entity slots (`unit+0x250`) from `R+0x24` (MaxEntityCount); its update (`0x2a85f30`) gives an entity only to an
  actor holding a slot, the nearest first, and with every slot in use swaps the farthest realized actor for a nearer
  one. More actors than slots: the others are live actors without an entity, their fight records' entity 0
  ([game_offsets.md](../mod/game_offsets.md#two-bosses-of-one-type-the-catcher-units-entity-slots-2026-11-24-static--one-live-run)).
- Listing: `C+0x308` is a plain array; `0x2a1cc50` appends any `DSCatcherTerritoryLocator` with a resource and makes a
  missing unit. The pick `0x2a0b790` scans every listed territory with `R+0x58` equal to the asked type (any when the type
  is 8 or more), containing the place (`0x29fb820`), passing the territory check (`0x2a15c00`) and, for source 0, not
  IsSpawnAtEvent; the nearest centre wins. Nothing excludes a territory that already has a fight.

**Inferred.**

- Different types at once: each has its own resource, unit and territory; no shared pool.
- Two catchers of a type whose pool is above 1 (quad, live "free 4"): two requests on the same territory, two records.
- Two titans: one unit per resource object, so the only route is a pool of 2 for the one titan unit. Writing `R+0x20 = 2`
  before the territory is listed (the mod lists it itself after `arenaload titan template`) makes the unit with two
  actors. Not traced: other readers of `R+0x20`; whether the titan's components share any state between two actors
  (its tactical points are arena data, read only); readers of `unit+0x248`, which the second request overwrites.
- A copy of the resource object (a second load of the same file) would give a second unit, but every lookup by
  OriginalUUID (`0x22fac00`) would find the first one: not a route.

## Per-fight and global world state

| State | Scope | Evidence |
|---|---|---|
| Fight record, actor, life percent, effect slot | Per fight (4 slots) | Binary |
| "A fight runs": `0x2a15050` (40+ callers outside the catcher code), `C+0xa0` (7 callers) | Global: on from the first request until the last record is removed | Binary; which callers are music, HUD and the porter's state: not identified |
| `C+0xc0` (difficulty, boss mode, spawn at event, tar type) | The first fight of the run | Binary |
| Fight area `C+0x1f0`, its centre `C+0x1b0` | The first fight of the run; where it is emptied was not found | Binary (set); unknown (clear) |
| Newest fight `C+0x9c` | Last request; addressed by end id 0 | Binary |
| Cleared sphere | One per fight end event (`0x2a1c0e0`, events `0x2fc57393`, `0x1fac9c2c`); list `C+0xa8` | Binary (list); per fight: inferred |
| Crater (annihilation, voidout) | Global: ends every fight with an entity, `C+0x2ac = 1` | Binary |
| Catcher command 1 / 4 | Global | Binary |
| MULE realization radius | Global: 236 m / 256 m instead of 680 m / 700 m while a catcher fight runs | Binary (game_offsets.md, "Realization") |
| BT area and timefall (`G+0x238`) | The weather map, not the catcher records | Binary |
| Game Over after the porter dies | Global (the whole world reloads) | Inferred |
| Boss life bar and music | Unknown: no caller of `0x2a15050` or `C+0xa0` identified as either | Unknown |

## Catcher bosses with Higgs, soldiers and MULEs

- Higgs: his own unit (vtable `0x3e2b878`, one actor, kind 20), created through `0x2dcff20`; no catcher record. His
  phase uses the global initial phase `0x7bff310` and the game-state object `0x7bf6e88`: one Higgs at a time (pool 1
  and shared phase state). Whether his AI reads "a fight runs": unknown. (Binary, game_offsets.md "Higgs lab creation".)
- Cliff's soldiers (`warriorat N`) and MULEs (`mulereinforce N`): MULE-class units with their own pools per resource,
  keyed by trap in the mod (`Made::mules`). Independent of the catcher records; shared only through the global
  realization radius above: during any catcher fight, soldiers or MULEs more than about 236 m from the porter are not
  realized. (Binary.)
- A crater from any catcher ends every catcher fight; whether it also kills soldiers and MULEs inside it: unknown.
- Targeting between a catcher and soldiers or MULEs: unknown.

## Design

The mod keeps one far fight, one arena load and one held arena today (`FarState::borrowed`, `Made::fight`,
`arenaload::State`, the guards `api.running()` and `state.borrowed.active` in `catcherat` and `catcherfar`). The design
keys each by what the game keys it by, and keeps the cleanup order the binary demands.

Data (mod side):

```text
spawners::FarState
  kept        vector<Kept>                    (unchanged: territories and resources held, MaxKept 4)
  fights      map<uint32 fightId, Far>        (replaces `borrowed`; Far gains trapKey, type, slot, firstOfRun)
  arena       vector<ArenaHold>               (unchanged)
  drain       bool                            (an end of the whole run is in progress; no new fight)
spawners::Made
  fights      map<uint32 trapKey, vector<uint32 fightId>>   (replaces `fight` / `sent`)
arenaload
  states      map<Boss, State>                (State per boss; Storage is already per boss)
  users       map<Boss, set<uint32 fightId>>  (fights on that boss's territory)
  pool        map<Boss, uint32 original R+0x20>             (only while raised)
multiboss::Census                             (read only, every command and every tick while fights > 0)
```

Commands (lab, stamped; job traps call the same functions):

| Command | Change |
|---|---|
| `multiboss` | New, read only: the census text (below) |
| `catcherat X Y Z [T] [K]`, `catcherfar X Y Z [T [S]] [K]` | With a trap key `K`, allowed beside other fights when `multiboss::refusal` is empty; without `K`, the old single-fight guard stays |
| `catcherat_end 2 ID` (new mode) | `0x2a6cf20(C, ID, &0x3dc0213f, 0, 0)`: command 1 for one fight |
| `catcherat_end 7 ID` | The release route for one fight id (today: the last fight only) |
| `catcherfar_drop 0 K` | Per trap; refused while any active record names that territory |
| `arenaload BOSS template [pool N]` | Per boss; `pool N` writes `R+0x20` before `arenaloaded` lists the territory and restores it at `arenaunload` |
| `arenaunload BOSS` | Per boss; refused while the boss is the first fight's (see the drain rule) or has users |

Job runner: a trap may name several bosses (`boss_trap` with a list, or several traps in one stage). Each trap keeps
its key; its fights are `Made::fights[key]`. Cleanup of a stage: end each fight by id (mode 2 or 7), then **drain**:
wait until the census shows no record at all (`C+0x88` 0, `C+0xc0` 0), and only then drop territories, give back kept
references and unload arenas, in reverse order. Convoys keep one boss fight shared per trap until fights.h is keyed by
fight id; a multi-boss trap runs in the game of the member who set it off only.

## Rules

Each rule is a refusal before any write, in `multiboss::refusal` (game-free, mutant per rule) or the command:

1. At most 4 active fights (effect slots); the job default is 2 until probe 3 has run.
2. No request while a record is ended but not yet removed (the next manager update releases its actor and slot).
3. The first fight's territory and parameter stay held (`C+0xc0` owner in the census) until no record exists; never
   unload, drop or give back the first fight's boss data while any fight runs. A census whose `C+0xc0` names no active
   fight's parameter refuses everything but ends.
4. A whale is requested last: no request while a whale record has no entity; after its entity appears, its controller's
   `component+0xd8` must equal its own `P` (to be added to the census in probe 2), else the whale is released.
5. The asked type's unit must have a free actor and an entity slot beyond its live actors (`unit+0x250`).
6. Never send catcher command 1 or 4 while more than one fight runs: end by id.
7. Never move a territory's centre while a fight uses it: a second fight on the same territory takes a spawn point
   within `T+0x80` of the moved centre, and the centre goes back only after the drain.
8. Raise a pool only for a resource the mod listed itself, before the unit exists, and restore it after the unit is
   gone.
9. One Higgs at a time; soldiers and MULEs of a mixed trap within 200 m of the trap while a catcher fight runs.
10. A porter moved or a world changed with fights active: end every fight and drain first (existing rule, now for N).

## Implementation plan

Each step is small and live-testable with one copy. The census lines are `multiboss::text` (this branch):
`MULTIBOSS manager .. records N active N running R started S newest 0x.. C+0xc0 0x.. owner #i|none free effect slots
F territories K`, then one `MULTIBOSS fight #i id 0x.. TYPE active|ended entity 0x.. territory 0x.. parameter 0x.. slot
S life L` per record and one `MULTIBOSS unit 0x.. TYPE resource 0x.. pool P (R+0x20 P) live L` per catcher unit.

**Step 1: two quads in one BT area (same territory, pool 4).** Cheapest: the game's own territory, unit and data; no
held data. Code: the `multiboss` command; `catcherat ... K` beside a fight; `catcherat_end 7 ID`.
Episode 3 save, the BT area by 668,252 (its quad territory, as in the earlier `catcherat` runs), porter 30 m from the
territory centre:

```text
multiboss                       -> records 0 active 0 running 0 ... C+0xc0 0x0 ... unit .. quad .. pool 4 ... live 0
catcherat X Y Z 1 1             -> SPAWN catcherat ... id A
multiboss                       -> records 1 active 1 running 1 ... owner #0 free effect slots 3; unit quad live 1
catcherat X+20 Y Z 1 2          -> id B != A
multiboss                       -> records 2 active 2 ... owner #0 free effect slots 2; fight #0, #1 slots differ,
                                   same territory, entities non-zero; unit quad live 2
(60 s, no fault record; bossstate: two actors of kind 1 at distinct places)
catcherat_end 7 B ; multiboss   -> release verified; records 1 active 1 owner #0
catcherat_end 7 A ; multiboss   -> records 0 running 0 C+0xc0 0x0 (proves the clear at 0x2a726c5)
```

Then the same with A ended first: after `catcherat_end 7 A` the census must show `owner none` with fight B active and
`multiboss` refusal "C+0xc0 names no active fight's parameter" (rule 3 seen live), and B still runs 30 s.

**Step 2: a titan and a whale (different types, held data).** Code: `arenaload` state per boss, `FarState::fights`,
`catcherfar ... K`, the whale controller check in the census. In the open world, settled:

```text
arenaload titan template ; arenaloaded (until "catcherkeep" asked)
catcherfar X Y Z 3 0 1          -> SPAWN catcherfar recreated boss: actor id A
multiboss                       -> active 1, C+0xc0 = fight #0 titan parameter, owner #0
arenaload whale template ; arenaloaded
catcherfar X+80 Y Z 2 0 2       -> id B (the whale is the newest fight)
multiboss                       -> active 2, owner #0 (titan), fight #1 whale entity non-zero within 10 s,
                                   whale controller parameter = fight #1 parameter, free effect slots 2
(60 s: both actors alive and acting in bossstate, no fault record)
catcherat_end 7 B ; catcherat_end 7 A ; multiboss -> records 0, C+0xc0 0x0
catcherfar_drop 0 2 ; catcherfar_drop 0 1 ; arenaunload whale ; arenaunload titan
```

**Step 3: two titans (one unit, pool 2).** Code: `arenaload titan template pool 2`, a second fight on a borrowed
territory without moving its centre.

```text
arenaload titan template pool 2 ; arenaloaded
multiboss                       -> unit .. titan .. pool 2 (R+0x20 2) live 0
catcherfar X Y Z 3 0 1          -> id A ; catcherfar X+40 Y Z 3 0 2 -> id B (same territory)
multiboss                       -> active 2, two titan fights on one territory, unit titan live 2
(60 s, both titans act, no fault)
catcherat_end 7 B ; catcherat_end 7 A ; drain ; catcherfar_drop 0 1 ; arenaunload titan
multiboss after the unload      -> no titan unit; R+0x20 restored (arenaunload logs the restore)
```

**Step 4: a catcher boss with Higgs.** Titan fight A as in step 2, then `higgsrestore`, `higgsat X Y Z 0` 60 m away;
census active 1 and the Higgs owned line; 60 s; `higgsrelease`, end A, drain.

**Step 5: with soldiers and MULEs.** Step 2's pair, then `mulereinforce 3 X Y Z K` and `warriorat 2` within 200 m;
census plus the MULE and warrior owned lines; end in the order MULEs, soldiers, catchers, drain.

**Step 6: job traps.** Two traps in one stage (titan, whale), the runner's per-key cleanup with the drain; the kit's
jobs smoke with a two-boss stage.

**Step 7: convoys.** fights.h keyed by fight id (announce, state and visitor copies per fight).

## Wiring the reader

Built (2026-11-24, game-free only):

- `multiboss` (`mod.cpp` `runMultiboss`, debug menu `bosses.multiboss`): the census text, then one `MULTIBOSS mod ...`
  line per fight, borrowed territory, kept territory and arena load the mod holds, and `MULTIBOSS next fight: allowed`
  or the first rule it breaks. `make -C mod multiboss-test` (8 mutants).
- Keyed lab commands (`mod/spawners.h`): `catcherat X Y Z T K`, `catcherfar X Y Z T S K` (the census's rules instead of
  the running-fight guard; a territory another far fight borrows is shared and never moved again),
  `catcherat_end 2|102 ID` (`0x2a6cf20` with that id only), `catcherat_end 7|107 ID`, `catcherfar_drop 0|1 K`.
  Commands 1 and 4 are refused while more than one record is active. A world change forgets every keyed fight.
- Rule 3: `multiboss::firstData` refuses the keyed drop, the give-back of kept references and `arenaunload` while
  `C+0xc0` names the territory's parameter.
- `arenaload BOSS template [pool N]`: a load per boss; `pool N` writes `R+0x20` before the listing and writes the
  original back at `arenaunload BOSS`.
- Jobs: a driver per boss, keyed fights beside another fight, each trap beaten by its own fight
  ([jobs](../docs/reference/features/jobs.md#titan-and-whale-traps)).

Not built: the whale controller's parameter check (`component+0xd8`, rule 4's second half: the component is not
found from the entity yet), Higgs, soldiers and MULEs beside a catcher fight in one trap (steps 4 and 5), convoys
(step 7).

## Corrections to game_offsets.md

- "A catcher fight left running when its area unloads": `C+0xc0` **is** cleared, by the manager update when the last
  record is removed and `C+0x268` is 0 (`0x2a726c5`), together with `C+0xa0` and `C+0xc8..+0xca`. It has a third
  writer, `0x2a6dd3c` in `0x2a6d920` (a catcher entity registering its own record), with the same first-record rule.
- "Real captures and the end-of-fight message": the second argument of `0x2a6cf20` is a fight id (0 the newest, `-1`
  all); catcher command 1 passes `-1`, so it ends every active fight, not only the mod's. spawners.h's `catcherat_end`
  description holds only while one fight runs.
- `C+0x328` is the last territory the request picked, not a per-fight field; each record keeps its own at `+0x30`.
- `C+0xa0` (the census's `running`) is a 0/1 flag, not a count: `max(C+0xa0, 1)` at each request, 0 when the last
  record goes. `running 1` with two active records is normal.

## Unknowns

- Purpose of the four effect slots (`*(image+0x7bfd940)` kind `0x1b`) and what a fifth fight lacks.
- Where `C+0x1f0` (the fight area) is emptied; what a second fight far from the first looks like (tar, rubble).
- Which callers of `0x2a15050` / `0x2a088d0` drive music, the boss HUD and the porter's fight state; whether two boss
  life bars can show.
- Readers of `unit+0x248` and of `R+0x20` besides the pool; whether two titan actors share component state (the
  titan path is one per game: two titans on one territory follow the same path).
- Whether any story scene runs two catchers at once (the self-registering path allows it).
- Whether Higgs's AI, soldiers or MULEs react to a running catcher fight beyond the realization radius.
