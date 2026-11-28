# Open-world spawners: bosses, MULEs and BT areas on demand

> **Research record as of 2026-11-23.** Written on that date; the text below is not rewritten.
>
> **Since then.** The probes planned here ran on 2026-11-23 and later. Catcher fights at a trap position and far from a BT area, MULE
> reinforcements and their release passed live; whale and titan came through the arena load, not the routes ranked
> here. See [Open-world spawners](../docs/VERIFICATION.md#open-world-spawners), [Titans and whales at
> will](../docs/VERIFICATION.md#bosses-at-will), the [spawn atlas](spawn-atlas.md),
> [game_offsets.md](../mod/game_offsets.md#open-world-spawners-the-calls-the-lab-commands-make-static-2026-11-23-unverified-live)
> and [STATUS.md](../STATUS.md#enemies-weather-and-fights). Higgs and Cliff were later made outside their replays
> ([human bosses](human-bosses-open-world.md)). Treat the ranking and the probe plan as history.

Static research, 2026-11-23, for player-made jobs with traps ("a delivery restricted to a route that spawns a boss
when you enter an area; boss traps, BTs and MULEs the players run into"). Target: Steam Director's Cut build
**13300582**, executable SHA-256 `9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`. Every address
is an RVA. Nothing here was called in a game. **Established** = read instruction by instruction in the pinned
executable; **live** = earlier live evidence in `mod/game_offsets.md`; **inferred** is marked. Builds on
[debug-spawners.md](debug-spawners.md) and [boss-on-demand.md](boss-on-demand.md).

## Ranking (most feasible first)

| # | Trap | Mechanism | Feasibility |
|---|---|---|---|
| 1 | BT catcher fight (octopus / quad) at a trap position | the catcher manager's own fight request `0x29fafb0`, called with the trap's transform; inside a loaded territory as is, anywhere by moving a loaded territory's centre for the call | high: the same call command 0 makes (live), new only in its position argument |
| 2 | MULE group at a trap position | the game's mission command `DSMuleManager::sRequestMuleReinforce` (`0x2b2dce0`): new MULE actors from the unit pool, no world locator, then the existing actor teleport | high for "new MULEs appear"; their AI without a camp is unknown |
| 3 | BT area (gazers) | none in the game: a BT area is a streamed scene. Owned rain over an existing area (live) is the route; "gazers anywhere" only by borrowing gazer actors (speculative) | low for "anywhere"; the catcher trap (1) is the BT threat that works anywhere |
| 4 | Whale / titan in the open world | the same request with type 2/3 needs a territory of that type **and** its catcher unit loaded; both come with the story/replay scenes | not without the scene: refused unless a live read shows such a unit loaded |
| 5 | Higgs / Cliff in the open world | their actor units (`DSHiggsGameActorUnit` `0x3e2b878`, `DSCliffGameActorUnit` `0x3e2a8b0`) existed live only during replays; no open-world creator | not feasible; the replay route stays |

## How the game makes actors (applies to all four)

**Established.** Every MULE, gazer, catcher and story boss is a *GameActor* in a fixed pool owned by a
`GameActorUnit` (actor manager `M = *(image+0x7bbb8c0)`, units `M+0x440/+0x448`). A unit's `MaxInstanceCount`
(unit resource `+0x20`) actors are allocated when the unit is; an actor is "live" while its byte `+0x20` is set.

- **Adding an actor:** `DSGameActorUnit` vtable slot `+0x28` = `0x2dcff20(unit, const Setup* spec, u32* outId)`:
  takes the first actor whose `+0x20` is 0, sets it, initialises it from the spec (`actor->vt[+0xb8](actor, spec)`),
  writes the actor id (`(unit index << 13) | index`) and returns true; false when the pool is full. Slot `+0x30`
  (`0x2dcffb0`) does the same for a given id. Every concrete unit class (MULE, MULE camp, gazer, catcher, Cliff, ...)
  inherits these two.
- **The spec** (`GameActorSetup`-like, 0x58 bytes base): `+0` name hash, `+8` position (3 f64), `+0x20` rotation
  (9 f32), `+0x48` locator (or null), `+0x50` 0. The MULE's is 0x70 bytes (`DSMuleGameActorSetup`, below).
- **World data path:** a `GameActorLocator` world node (e.g. `DSMuleGameActorLocator` 0x110 bytes,
  `DSGazerGameActorLocator`, `DSMuleCPGameActorLocator`) streamed in with its scene is registered by
  `0x22fa0f0(M, locator)` (called from `0x22facd0`, which collects the scene's locators by type `0x4af1330`): it finds
  the unit (`unit->vt[0]` type == `locator->vt[+0xe0]`, default unit or the locator's own `+0x108`), builds the spec
  with `locator->vt[+0xe8]`, calls slot `+0x28`, stores the id at locator `+0x7c` and sets `+0x78`. The inverse
  (`0x22fb000`) releases with `0x22f8df0(unit, id)` (`unit->vt[+0x108]`, `actor->vt[+0xd0]`, entity cleanup).
  `0x22fbd10(M, &id)` is the manager-level release the game itself uses for runtime actors.
- **Entities** are made by the actor system at LOD 2 near the porter; nothing here creates an entity directly, so the
  quarantined raw creators (`0x2380920`, `0x2374400`) are not needed.

So the game already has the shape a spawner wants: *a free pool slot + a spec*. It uses it at runtime in exactly
two places found here: catcher fights and MULE reinforcements.

## 1. A BT catcher fight at the trap (top candidate)

**The fight request (established).** `u32 0x29fafb0(C, const Transform* at, u8 type, void* entity, u32 source)`,
`C = *(image+0x7bee060)`: takes `C+0xe8`, calls `0x2a01b00` and returns the new catcher's actor id (the command
masks it with `0x1fffff`). `Transform` is the 0x3c-byte `puppet::Transform` (3 f64, 9 f32; command 0 fills the
rotation with the identity at `0x4591d70`/`0x4591d90`). Command 0 (`0x2a928c0` -> `0x2a92b80`, live) passes the
porter's `entity+0xc8` position, `type 8` (any), `entity 0`, `source 1`, after two guards it makes itself:
`0x2a15050` (a fight already runs) and `0x2a158e0(C, &position)` (inside a cleared sphere).

Inside `0x2a01b00`:
1. `0x2a0b790(C, at, type, source)` picks the nearest streamed territory (`C+0x308/+0x310`) whose sphere (centre
   `+0x20` 3 f64, radius `+0x80`) contains `at`, whose unit resource (`T+0x70`) has catcher type `+0x58 == type`
   (8 takes any), that no crater covers; stored at `C+0x328`. None: no fight, return.
2. The unit: `0x22fac00(M, T+0x70)`, which matches units by the resource's **OriginalUUID** (`+0x40`), not by address.
   None loaded: no fight.
3. The spawn point: a spatial query (`0x2e69f10`, key `0x2e8bd95a`) around the territory centre; the result nearest
   `at` within the territory parameter's range (`*(T+0x88 or *(T+0x70)+0x60)+0x20/+0x24`) wins, else **the
   territory centre** is the spec position.
4. `unit->vt[+0x28](unit, spec, &id)`: the catcher actor comes from the pool (open world: a pool of 1, live
   2026-11-12 "units of 256 and 1"), then the fight record (`C+0x88`, stride 0x110) and the tar/ruins follow.

**What this gives.** A catcher fight that starts at a trap without a gazer catch, wherever a territory of a loaded
type contains the trap point. That covers BT areas as the world defines them. For "anywhere":

**Territory relocation (proposed, the implementation sketch).** Territories are world-data nodes, not save data.
For one request the mod moves a loaded territory's centre to the trap and puts it back:

```
// game thread, gameplay world, not in a vehicle/event; one fight at a time (catcher pool of 1)
if (fightRunning(C) /*0x2a15050*/ || inClearedSphere(C, trap.pos) /*0x2a158e0*/) refuse;
T = pick from C+0x308: unit_loaded(T) && type(T) in {octopus, quad}   // spawners_read.py shows both
saved = T->centre (+0x20, 3 f64)
lock C+0x300? (0x2a0b790 takes it itself; write between frames from the game-thread tick instead)
T->centre = trap.pos
id = 0x29fafb0(C, &trap, 8 /*or the territory's type*/, nullptr, 1)
// restore now (variant A) or when the fight ends (variant B), see below
check: (id & 0x1fffff) != 0x1fffff, C+0x88 has an active record (+0xf0 == 0), actor (0x22fa980(M,id)) at the trap
```

- **Required state:** world loaded (`M`, `C` non-null), a territory whose unit is loaded (the catcher unit's pool has a
  free actor), no running fight, trap point not in a cleared sphere, no crater at the territory.
- **Variant A (restore at once)** keeps world data correct; later fight logic that reads the territory (annihilation
  area shape `+0x110` with its own transform `+0x90`, blocking shapes, the cleared sphere "at the territory") then uses
  the original place. **Variant B (restore at the end)** keeps the fight's areas around the trap but leaves the
  territory moved for the whole fight (its original BT area loses its catcher meanwhile). The first probe decides.
- **Cleanup / despawn:** command 1 `ForceOrderToReturn` (live: ends the fight, leaves a saved cleared sphere of about
  280 m with a countdown from 300); command 4 `ForceDeactivate` (message `0x3d4cf4a9`) is the untested "no cleared
  sphere" lead. Killing it as players do is the normal end. Never write the catcher's life to 0 (unkillable; floor 0.05).
- **Group play:** the catcher fight is already shared by `storyboss.h`/`fights.h` (kind 110, one owner, one life):
  each player's game runs its own request at the same trap; the existing election makes one owner.
- **Risks:** a caught porter -> voidout crater (saved, destroys structures); the cleared sphere is saved; the fight
  writes tar and may pull nearby structures/vehicles; story scripts listen to `MsgSceneCatcherNotify`; a relocated
  territory far from its BT area may lack navigation for the quad (inferred). Refuse near delivery points and
  in cities. Saves are isolated in the lab copies; the player build needs an explicit trap opt-in.

**Whale / titan.** The same call with `type 2/3` needs a territory with that resource and the whale/titan catcher unit
loaded. In the replay arenas (live) the catcher unit holds one actor of the boss's type; in the open
world only the octopus/quad unit has been seen. Changing `T+0x70` to a whale resource does not help unless that unit
is loaded (step 2). The whale also needs its tar sea and `DSWhaleMovePath`/`DSWhaleAttackPath` nodes, the titan
`DSCatcherTitanPath` (inferred from the types). So: refused until `spawners_read.py` shows a whale/titan unit loaded
in the open world. A story mission's boss entity registers itself through another door: `DSCatcherBaseComponent`'s
`MsgEntityUpdate` handler `0x2a56d30` calls `0x2a6aeb0(C, entity, 0)` (source 3) for a catcher *entity* without an
actor id, i.e. one a mission scene spawned. That is how story fights start; it needs the scene.

**Human bosses.** No open-world unit, no runtime creator, mission scripts only (`DSCliffMissionCommand_*`,
`DsHiggsGraphCommand_sExportedSetInitialPhase`). Keep the Boss Battle replay for them.

**The direct mission start, for the record.** `0x33b0bc0(S, id, flag)` refuses unless: the record's kind
(`resource+0x46`) is free of a running mission of that kind (replay ids skip this), the record's resource
flags allow it (`+0x44/+0x46/+0x74` bits 7/12), `0x333e020(record+8)` (= `*(rec+0x10)+0x2c`, u16) is 1, and
`0x33a1890(S, id)` finds it neither running (`S+0x81500` list) nor queued (`S+0x814f0`, flags `& 0x37`). Which of
these refused the open-world replay start (2026-11-20) is a read away (probe 6); bypassing them would still load an
arena, not an open-world fight.

## 2. MULEs at the trap: the game's reinforcement request

**`DSMuleManager::sRequestMuleReinforce`** (name `0x3db8b48`, registered at `0x2ae8a95` with the implementation
`0x2b2dce0` passed directly): the mission command that brings MULE reinforcements. Its arguments, read from the
uses (inferred names, established offsets; entry `rsp+0x28` = first stack argument):

| # | Use in `0x2b2dce0` | Meaning |
|---|---|---|
| 1 rcx | matched by ObjectUUID (`+8/+0x10`) against the loaded `DSPatrolPath`s (`0x141a8fab0` over the world registry `*(image+0x578c120)`, type `0x4c1aa30`); needs `+0x80` nodes > 0 | the route; node 0's transform (`0x2b7f820(path,0)`, `+0x20` pos, `+0x38` rot) is the spawn place, nodes 0->1 the heading |
| 2 edx | loop count | how many MULEs |
| 3 r8b | `actor+0xea4 |= 0x50 | (b<<5)` | a flag |
| 4 r9b | chooses argument 5 or a constant | use speed |
| 5 float | spec `+0x68`, `actor+0x3a0` | speed |
| 6 ptr | `0x22fac00(M, it)`; null = the default MULE unit (unit type 1, resource `IsDefaultUnit`) | unit resource |
| 7 ptr | spec `+0x58` -> `actor+0xb8` (null: unit resource `+0x60`) | MULE config override |
| 8 ptr | a camp locator: the camp actor whose locator OriginalUUID (`+0x88/+0x90`) matches; null = no camp | camp |
| 9 char* | `"Human_Reinforce_%s_%d"` name and the identifier hash (`GetMuleReinforceCountByIdentifier`) | identifier |
| 10 ptr | spec `+0x60` -> `actor+0xc8` (null: unit resource `+0x80`) | variation override |
| 11, 12 float | `actor+0x39c` = random in [a, b] | a timer range |
| 13 ptr | **dereferenced without a check**: an `Array<u32>` (count, capacity, data) the new ids are appended to | out ids |

Per MULE it allocates the 0x70-byte spec with **locator null**, calls `0x2dcff20` (a new actor from the pool, no
world locator, so no locator UUID for the save), appends the id to the reinforcement lists
(`image+0x7bf0fe0` count / `+0x7bf0fe8` ids, `+0x7bf1050` speeds, `+0x7bf0ff0` identifier hashes, the id->route map at
`+0x7bf1080`), and with a camp sends the camp actor message `0x3dba070` (via `0x22fb870(M, campId, &msg, 1)`), whose
answer goes to `actor+0x374`. Capacity: it stops when `unit+0x250` (spawned so far) reaches the unit resource's
`ReinforceMaxCount` (`+0x78`, a negative value means no limit) or the pool is full.

**Despawn (established).** The game removes reinforcements in its MULE reset (`0x2b15d30`, reached from the mission
and area resets) and in `0x2b2a0f0`, both with `0x22fbd10(M, &id)` and by dropping the id from the lists above. A mod
despawn must do the same two things (release, then remove the id from `+0x7bf0fe0` and the maps) or let the area
reset take them; releasing alone leaves the lists naming a pool slot that the next spawn reuses.

**Implementation sketch.**
```
path = nearest loaded DSPatrolPath to the trap (spawners_read --paths shows them; in-process: 0x141a8fab0)
Array<u32> ids{}                                   // mod-owned, freed by the mod (0x1419d5870 is the game's free)
0x2b2dce0(path, n, false, false, 0.f, nullptr, nullptr, nullptr /*no camp*/, "coop", nullptr, 5.f, 10.f, &ids)
for id in ids: actor = 0x22fa980(M, id); actor->vt[+0x40](actor, &trapTransform, 1)   // 0x2ad20a0: onto the navmesh
optionally: ForceSetCPPhase is camp-only; alert the new MULEs with AIIndividualComponent_ExportedAlertForEntity (0x34ef1e0)
despawn: 0x22fbd10(M,&id) + remove id from the reinforcement lists, or leave it to the area reset
```
- **Required state:** a loaded patrol path (any; the MULE is moved after), a MULE unit with free actors and
  reinforcement capacity (`spawners_read.py`), gameplay world, game thread.
- **Risks / unknowns:** what a camp-less reinforcement's plan does (likely walks its route or heads for the porter:
  the id->route map is kept for it); whether teleporting it at once fights the route; its cargo theft and the
  "Human_Reinforce" name in the logs; dead reinforcement bodies (necrosis into BTs: `StillExistDeadBodyBecomingGazer`);
  partner games make their own MULEs (the shared-enemy code keys MULEs by locator UUID, which these do not have:
  `share_enemies` must skip them or give them a mod key). The alternative without new actors stays
  "borrow and restore" ([debug-spawners.md](debug-spawners.md)).
- A whole camp is not makeable: a `DSMuleCPGameActorLocator` (0x1f0 bytes) carries posts, zones, searchers, guards,
  parkings and tent shapes from world data.

## 3. BT areas

**Established:** a BT area is a **scene**. The gazer manager (`G = *(image+0x7bebec0)`) adds an area to
`G+0x320/+0x328` in `0x299ed10` and removes it in `0x299f430`, the handlers of `DSGazerSceneObserver`'s
`MsgAddedToScene` / `MsgRemovedFromScene` (table `0x4bf73a0`): the observer is an object inside the BT area's scene.
The scene record keeps the area's position `+0x20`, radius `+0x22c` and UUID `+0x98`, and the save keeps per-scene
gazer counts (`G+0x1750`, hashed by that UUID; `0x299eb70` asks "is this point in an area with gazers left").
Gazers are actors from `DSGazerGameActorLocator`s in that scene; no runtime gazer creation was found (the direct callers of the unit add are the reinforcement, the catcher request
and the delivery bots; no gazer code calls slot `+0x28`). Gazer "stray" actors, flag bit 20, are gazers whose config
is the unit resource's `StrayConfig` (set at init, `0x2994de5`); inferred: the unit's `0x29977c0`, which releases
actors, removes them.

- **What works:** owned rain over a registered area (live 2026-11-12: `weather::Api::influence`, map < -0.5,
  `G+0x238` timefall, active list `G+0x330`). A trap can be "a job route that crosses a BT area, and the trap makes it
  rain there" with no new mechanism.
- **"Gazers anywhere", speculative:** borrow loaded gazer actors of an inactive area and move their actor transforms,
  plus the scene record's `+0x20`. The gazer's activation and its area link (`actor+0x3a0`, found at init by
  containment) are unread; this writes world data the save is keyed on. Not proposed before the catcher trap works.
- The BT *threat* that works anywhere is section 1: a fight request at the trap without gazers (the gazer catch
  itself calls the same `0x29fafb0`, `0x29b1cd0`, type 8 source 0).

## Also found

- `WorldEncounterManager` (Horizon's encounter system: `WorldEncounter`, `WorldEncounterCollection`,
  `..._sExportedStopAllWorldEncounters`) is compiled in. Whether Death Stranding's world data has any encounter is
  unknown (one read of the manager's lists would tell); its spawn setups end in the retail stub `0x18f5a20`.
- Sequences can hold actors (`GameActorSetupSequenceEntityVariableInstance`, vtable `0x3d3cf98`, releases with
  `0x22fbd10`): cutscene/mission sequences make and drop actors through the same manager.
- `DSCatcherTestFunctionsComponent` (`0x4c01360`) exists in the catcher entity: a developer test component, unread.

## Live probe plan (in this order; one copy each; 1-2 and 3-5 can run on two machines at once)

Every probe: disposable copy, enforced network, isolated saves, saves hashed before/after, crash records checked.

1. **Read only, open world** (`ep3-28h`, porter at the BT area by 668,252, then at Lake Knot city, then at a MULE camp
   1437,216): `kit/spawners_read.py PID --json` (and once `--paths`). Record: catcher units and their types, territories
   and which are `unit_loaded`, `catcher_types_spawnable_here`, MULE units' `reinforce_max/used`, pool free counts,
   patrol paths near each place. Decides whether whale/titan exist outside the replays (expected: no).
2. **Read only, in a replay arena** (codes 289 titan, 298 whale, from the room as in the bosses smoke): the same read.
   Shows the whale/titan territory and unit, i.e. what the open world lacks.
3. **Catcher request at a point inside a territory, not at the porter** (new lab command, e.g. `catcherat X Y Z`:
   guards `0x2a15050`/`0x2a158e0`, then `0x29fafb0(C,&t,8,0,1)`). Porter 60 m from the point, inside the territory.
   Pass: returned id valid, record active, catcher actor/entity near the point (not at the porter). End with command 1.
4. **Territory relocation, variant A** (`catcherat` with `relocate`): porter on open ground 1 km from any BT area; move
   one loaded territory's centre to a point 50 m ahead, request, restore at once. Pass: fight record, catcher at the
   point, tar there, no fault; then command 1; then read where the cleared sphere landed (original territory or the
   point). Repeat with variant B (restore at the end) only if A's fight misbehaves. Run command 4 once on a separate
   fight and read whether a cleared sphere is written.
5. **MULE reinforcement** (new lab command `mulereinforce N`: nearest loaded patrol path, no camp, then teleport the
   new actors 30 m ahead of the porter): pass: N new ids in the reinforcement list, actors live with no locator,
   entities appear, they move (read `mulegoal`), and a release + list removal makes them go. Then once with the
   nearest camp's locator as argument 8. Watch `share_enemies` (off for the first run).
6. **Mission check** (read only): for a replay id, read the record (`0x333b210`-found) `*(rec+0x10)+0x2c` and the two
   `S+0x814f0/+0x81500` lists in the world and inside the room, to name the condition that refuses the open-world start.

What the mod builds after 3-4 pass: a `trap` job step that, on entering the trap radius, runs probe 3/4's
request in each nearby player's game (one owner by the existing fight election) and the same for probe 5's MULEs.

## Whale and titan in the open world: what loads their unit (static, 2026-11-23, with live reads sp1/sp2)

**Live reads (the live spawn probe and the bosses map mode, 2026-11-23).** In the open world (ep3-28h,
Lake Knot and 70 m off the MULE camp) the catcher units were a one-actor **ghost** catcher unit (catcher type 4,
resource OriginalUUID `71ace842 4e244160 9c252ed1 644e6529`) and the jellyfish unit (400); no territory away from BT areas.
Inside the replays each arena streamed exactly one territory whose `T+0x70` **is the boss unit's resource** (same address):

| Replay | Territory UUID | Centre | Encounter / annihilation r | Unit resource OriginalUUID | Pool |
|---|---|---|---|---|---|
| 289 titan | `25077d01fc7d3cc5a0e6b02e0e77d380` | -560.16, 300.18, 125.28 | 400 / 107 | `6238ad22 16aa404e b021e0d0 48bcfae4` | 1 (live 1) |
| 298 whale | `7506205c5d4933c09ab82d917f223e75` | 1286.17, 844.05, 142.84 | 200 / 10 | `4b2a1f8e 3c6e47a8 a2a639b6 7fb3e698` | 1 (live 1) |

The ghost unit was there too in both replays. The arenas are placed in world coordinates.

**How a catcher unit comes to exist (established).** Every manager hears of new objects through the world's loaded-objects
dispatcher `0x366aeb0` (a virtual, vtable slot at `0x3f22688`; `r8` = the loaded file's object collection), which calls each
manager in turn; the actor manager's `0x22facd0(M, collection)` at `0x366b39f`, the catcher manager's handler through its
vtable (`0x3daf2e8` -> `0x2a1cc50`).
- `0x2a1cc50(C, collection)`: takes the collection's `DSCatcherManagerResource` (type `0x4c004e0`) into `C+0x68` (its
  `+0x78`/`+0x80` refs into `C+0x248`/`C+0x2a0`); then, under the lock `C+0x300` (`0x1a03f20`), every
  `DSCatcherTerritoryLocator` (type `0x4c003d0`) with a unit resource at `T+0x70`: **appended to `C+0x308`**
  (`0x1904030`, `C+0x340 = 0`); `0x22fac00(M, T+0x70)` asks for its unit; a territory whose unit is loaded also goes to
  `C+0x318`; the unit resources **not loaded yet** are gathered into a local object collection (0x28 bytes on the stack:
  vtable `image+0x3b880f8`, four zeroed qwords; `0x1907200` find, `0x1c17b40` add, count at `+0x18`), which is finished with
  `0x1907da0` and handed to **`0x22facd0(M, &collection)`**, then destroyed (`0x19064f0`). Then `0x2a1cfa0(C+0x460, collection)`
  (the rest of the scene's catcher data; not read).
- `0x22facd0(M, collection)`: for each `GameActorUnitResource` (type `0x4af0e20`) of the collection (`0x1907360`): skipped when a
  unit of the same class already has that resource (`unit+0x80 == R`); otherwise the first index is the largest `first +
  MaxInstanceCount` of the units of that class, refused above `0x2000`; **`0x22f73e0(R)`** makes the unit (`R->vt[+0x20]` gives
  its class, `0x1a8eed0(*(image+0x578c128), class)` builds it, `unit+0x34 = R+0x50`, `unit+0x80 = R`), `unit+0x30 = first`,
  `unit->vt[+0x48]` (allocates the pool), `unit->vt[+0x38]` (its sort key, looked up in `M+0x458`), inserted in order into
  `M+0x440` (`0x19042b0` / `0x1904030`). Then the collection's `GameActorLocator`s are registered (`0x22fa0f0`, the path in
  section "How the game makes actors").
- The unit's entity data is a **streaming reference**: `0x22f7420` (the unit's teardown) releases `R+0x38`
  (`DefaultSpecificData`) through the streaming manager `*(image+0x7ae90e0)` `vt[+0x38]` when the handle's flags
  (`*(*ref+8) >> 52`) say it is held; the load is the same manager's `vt[+0x28]` (as the porter's body variant, game_offsets.md
  "Who dresses the resident double").
- The inverse: catcher code calls `0x22fb000` (the locator/unit release) at `0x2a27700` (inferred: its scene-removed side; not read).

**So the titan or whale unit exists exactly while an object collection holding its `CatcherGameActorUnitResource` is loaded**
(the arena's file), and a territory of that type exists exactly while its `DSCatcherTerritoryLocator` is. Nothing in the open
world holds either; the ghost unit is the only catcher unit that is always there (inferred: from the always-loaded catcher
manager resource).

**The routes, most feasible first (none implemented):**

1. **Keep the arena's two objects alive and bring them back (retention).** In a replay the mod takes one reference on the
   boss unit resource R and on its territory locator T (`lock xadd [obj+0x18], 1` is the engine's add-ref, `0x19f5e50` its
   release; every `RTTIRefObject` here is counted). After the replay, back in the open world:
   - unit: an object collection as `0x2a1cc50` builds it (vtable `0x3b880f8`, `0x1c17b40(&c, R)`, `0x1907da0(&c)`), then
     `0x22facd0(M, &c)` and `0x19064f0(&c)`: the game's own unit creation, pool of R's MaxInstanceCount (1);
   - territory: either T itself appended to `C+0x308` under `C+0x300` with its centre at the trap (taken out again after
     the fight), or, simpler, a loaded BT territory whose `T+0x70` is set to R for the one `catcherat_move` call and put back
     with its centre (the request then picks it with type 3 or 2 and `0x22fac00` finds the new unit by R's UUID);
   - the request: `catcherat_move X Y Z 3` (titan) or `2` (whale).
   Unknowns (each a probe): whether R and T survive their file's unload with a reference held (inferred yes: refcounted
   objects; the file's own references go, ours stays), whether R's `DefaultSpecificData` reference can still stream the
   titan's entity resource after its file is gone (the reference names its own file: inferred it reloads that file's part on
   demand, unknown), and what the fight needs from the rest of the arena: `DSCatcherTitanPath`/`DSCatcherTitanPathNode`
   (`0x4c09f40` name), `DSWhaleMovePath` (`0x4c86f20`), the whale's tar sea, `0x2a1cfa0`'s part, the mission scripts that set
   BossBattle. Expected without them: a titan that stands or wanders, a whale with no sea. A crash is possible: lab copy only.
2. **Load the arena's file in the open world.** If the file that holds R and T is loaded, the dispatcher above registers
   both by itself and the arena's paths with them; the titan's territory stays at its own place (-560,300), so the fight is
   there or at a moved centre. The load needs the file's identity: the streaming manager `*(image+0x7ae90e0)` loads by a
   `StreamingRef` (type name `StreamingRef` at `0x3c1cfd0`, `StreamingRefTarget`; handle flags in `*(handle+8) >> 52`) and
   nothing here makes a new reference to a file by name. Lead: scenes are activated by facts
   (`SceneActivationFact`, descriptor name pointer `0x4dc9638`; `ESceneActivationType` `0x4b27840`;
   `SceneActivationCollisionTrigger`): if the arena is a world scene behind an activation fact, setting that fact in the
   open world loads it the game's way. Not read yet.
3. **A ghost catcher anywhere (by the same swap, no loading).** The ghost unit (type 4) is loaded everywhere with a free
   actor; a loaded BT territory with `T+0x70` set to the ghost resource for one `catcherat_move ... 4` call would make the
   game spawn a ghost catcher at the trap. Only inside a BT area (a territory must be loaded to borrow); unknown what a
   ghost catcher's fight is.

**Probe plan (one copy, in order; 1 and 2 read only):**
1. In replay 289 and 298 (bosses map mode): for R and T, read the refcount `+0x18`, R's `+0x38` reference and its handle's
   flags, and find the collection that holds them: `findref.py PID <T>` for the arrays that point at T, then read each
   array's owner (its vtable and any path string near it). Reported: the file/collection object, whether it names a path,
   whether a scene object owns it and what activates that scene (activation type, fact).
2. Same replay, after `replaylog`'s end (back in the open world): are R and T still there (vtable, UUID, refcount)?
   Expected no without a reference: they are freed with the file.
3. Retention (a lab command, not built): in the replay `+1` on R and T; leave; read them again (alive, refcount 1); then
   the collection call `0x22facd0`: a titan catcher unit appears in `M+0x440` (spawners_read: class Catcher, type titan,
   pool 1, free 1); release with `0x22fb000`-equivalent or leave it to the next reload.
4. With that unit: `catcherat_move` 60 m from the porter with type 3 on a borrowed BT territory (`T+0x70` swapped for the
   call): the record, the actor, its entity streaming in (its LOD and body), what it does for 60 s (pictures), then
   `catcherat_end 1`. The same for the whale (type 2) once the titan's result is known.
5. Route 3 once: the ghost (type 4) at a borrowed BT territory, same reads.
