# Spawn atlas: every enemy and boss at will

Engineering reference for contributors building Strandbox (the in-game editor and jobs) and the lab spawners: one
row per enemy or boss kind of DEATH STRANDING DIRECTOR'S CUT, with the class the executable uses, how the game
makes it, what data must be loaded, what the mod has today, the cheapest route to "spawn it at will in the open world,
as many as wanted", the real limits on how many can exist at once and how to lift the artificial ones, and the first
live probe for each blocking unknown. Written 2026-11-24 as research; its effort column and probes are that day's
plan. What was built since, and how well each kind works live, is in the
[entity grid](../docs/status/entities.md) and [spawn registry](../docs/reference/features/spawn-registry.md).

Target: Steam build 13300582, executable SHA-256 `9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`.
Addresses are RVAs (image base `0x140000000`). `M = *(image+0x7bbb8c0)` is the actor manager, `C = *(image+0x7bee060)`
the catcher manager, `R` a unit resource (`GameActorUnitResource`), `T` a catcher territory. It builds on
[game_offsets.md](../mod/game_offsets.md), [Several bosses at once](multiple-bosses.md) and
[Higgs and Cliff in the open world](human-bosses-open-world.md); facts proven there are cited, not repeated.

Evidence marks, on every claim:

- **B** binary-proven: read in the pinned executable (instructions, vtables, reflection tables, strings).
- **L** live-proven: observed in a running game and recorded in [game_offsets.md](../mod/game_offsets.md) or
  [VERIFICATION.md](../docs/VERIFICATION.md).
- **I** inferred: deduced, neither read nor observed.
- **U** unknown.

- [Ranking](#ranking)
- [Identity and how the game makes each kind](#identity-and-how-the-game-makes-each-kind)
- [Route, limits and probes per kind](#route-limits-and-probes-per-kind)
- [Limits that apply to every kind](#limits-that-apply-to-every-kind)
- [What a Strandbox placement needs](#what-a-strandbox-placement-needs)
- [Boss Battle codes, areas and arena Locations](#boss-battle-codes-areas-and-arena-locations)
- [Classes found in the executable](#classes-found-in-the-executable)
- [Coverage gaps](#coverage-gaps)
- [Live probes that unblock the most](#live-probes-that-unblock-the-most)
- [Method](#method)

## Ranking

Order: value for players fighting together (big bosses first), then effort. Effort: **done** (works today, needs
hardening), **low** (existing machinery, one new datum), **medium** (a new keep/restore or Location), **high** (new
mechanism or script-driven), **unknown**.

| # | Kind | Route to "at will" | Effort |
|---|---|---|---|
| 1 | Titan (giant catcher, incl. its Higgs / Amelie riders) | `arenaload titan template [pool N]`, keyed `catcherfar ... path=hold` | done; harden the Game Over teardown |
| 2 | Whale | `arenaload whale template`, keyed `catcherfar`, whale requested last | done; harden the Game Over teardown |
| 3 | Quad (lion-like catcher, with subordinates) | stream its BT area's territory file by Location (as the titan), keyed `catcherfar` | low-medium |
| 4 | Octopus (the first catcher) | the same, from replay 287's arena or an octopus BT area | medium |
| 5 | MULEs (MuleType 0) | `mulereinforce` with any loaded patrol path; raise `R+0x78` | low |
| 6 | Homo Demens / terrorists (MuleType 2) | `mulereinforce` with an explicit Demens resource (as `warriorat`), kept or streamed | medium |
| 7 | Higgs (human phases) | `higgskeep`/`higgsrestore`/`higgsat` today; direct load by Location next | medium |
| 8 | Cliff's WW1 soldiers (MuleType 4, `WARRIOR_WW1`) | `warriorat` with the kept resource and its weapon parameter, or a world weapon | medium |
| 9 | Ghost catcher (type 4) | always-loaded unit; a territory whose resource byte is 4 | low probe, unknown value |
| 10 | WW2 and Vietnam soldiers, particle warriors (MuleType 3) | the WW1 route from replays 293/294 | medium |
| 11 | Gazers (ordinary BTs) and BT areas | rain over an existing area today; a streamed BT-area scene by Location for anywhere | high |
| 12 | Hunters (the hands that drag) | only through a gazer catch today | high |
| 13 | Catcher jellyfish | its always-loaded 400-actor unit; pool insertion with a null locator | low probe, unknown value |
| 14 | Cliff himself | his own unit with a held locator, config and local battle points | high |
| 15 | MULE camps and sensor posts | scene-placed only; borrow an existing camp | high |
| 16 | Fixed guns (Demens turrets, battlefield guns) | scene-placed with a locator; locator script exports | high |
| 17 | Airplanes and shell launchers (Cliff's battlefields) | locator-driven by mission script | high, low value |
| 18 | Amelie (beach) | her own unit; setup tolerates a null locator | unknown |
| 19 | Firing Range targets (DC) | Firing Range missions in their own area | high, low value |
| 20 | Voidout crater | the game's crater function; saved and destructive | not a spawn target |

## Identity and how the game makes each kind

Columns: unit vtable / actor vtable / unit-resource descriptor (all **B** from the reflection getters, see
[Method](#method), unless marked); the game's creation path; the data that must be loaded; a known Location.

| # | Kind | Unit / actor / resource | How the game makes it | Data that must be loaded | Location known |
|---|---|---|---|---|---|
| 1 | Titan | `DSCatcherGameActorUnit` `0x3daf530` / `DSCatcherGameActor` `0x3daf3e8` / `0x4c00310`; type byte `R+0x58` = 3 **B**. Components: `DSCatcherTitanComponent` `0x3dae7a0`, damage `0x3dac080`, Amelie / Higgs / tar-ball child entities (`DSCatcherTitanComponentResource` `+0x48/+0x50/+0x58`) **B**; Higgs stands at `EDSCatcherTitanHiggsLocation` 0 Stomach, 1 Shoulder, 2 Flank, 3 Chest **B** | catcher fight request `0x29fafb0` (story: entity self-registration `0x2a6aeb0`, source 3) **B** | arena objects file (territory template, `DSCatcherTitanPath`, tactical points), body data `R+0x38`, parameter resources reached through the file **B/L** | yes: `levels/worlds/_l400_area04/leveldata/gl_ld/gl_ld_mission/00610/enemy/scenes/scn_00610_titan_resource`, body `ds/entities/npc/catchers/pe_ctt_titan` **L** |
| 2 | Whale | same catcher classes, type 2 **B**; `DSCatcherWhaleComponent`, whale controller `DSStrandObjectControllerComponent` **B** | `0x29fafb0` **B** | arena objects file (with its non-streaming collection: tar sea), body `pe_ctw_whale`, strand-object parameter `P+0x28` **B/L** | yes: `.../_l100_area01/.../00640/enemy/scenes/scn_00640_bt_catcher_objects` **L** |
| 3 | Quad | catcher classes, type 1 **B**; `DSCatcherQuadComponent`, attacks named `CatcherQuad*Boss` and `CatcherQuad*Subordinate`, `BTCatcherQuadGroup` **B** (strings); a quad fight is a boss with subordinates **I** | `0x29fafb0` from a gazer catch (type 8, source 0) or catcher command 0 **B/L** | the BT area's territory and its unit resource; its spawn points (`Q`, key `0x2e8bd95a`) **B/L** | no (lives in the BT area's scene file; **U**) |
| 4 | Octopus | catcher classes, type 0 (`Octpus`) **B**; `DSCatcherOctpusBodyComponent` **B** | `0x29fafb0` **B** | its territory and unit resource **I** | no **U** |
| 5 | MULE | `DSMuleGameActorUnit` `0x3db71b8` / `0x3db7078` / `0x4c0dc60`, `MuleType` `R+0x58` = 0 **B** | world locators (`0x22fa0f0`) or `DSMuleManager::sRequestMuleReinforce` `0x2b2dce0` (direct `0x2dcff20` call at `0x2b2e321`); `sRequestReinforceForEachRoute` (second direct call at `0x2b2f215`, **I** by name) **B** | the MULE unit (default unit when argument 6 is null), a loaded `DSPatrolPath`, config / unit config / low-LOD data, body stream **B/L** | no; the default unit is loaded around camps **L** |
| 6 | Homo Demens | MULE classes, `MuleType` 2 **B**; `DSDemensComponent`, weapons `DemensAssaultRifle`, `DemensShotGun`, `DemensElectricalGrenade`, `EnemyDemensFixedGun` **B** (strings) | as MULE, with the Demens unit resource as argument 6 **B** | a Demens unit resource and its weapons' parameters (a weapon parameter missing from the world table faults realization, as for soldiers) **B/I** | no **U** |
| 7 | Higgs | `DSHiggsGameActorUnit` `0x3e2b878` / `DSHiggsGameActor` `0x3e2b738` / `0x4cac490`; kind 20 **B** | mission scene locators; unit `vt[+0x28]` = `0x2dcff20`; setup `0x2fc2610` accepts a null locator **B** | unit resource, config `DSHiggsConfig`, body data, weapon parameters `0x3c`, `0x4e`, 0 **B/L** | no (replay 290, mission 20615, area `Beach01`/`Nm*` **U**) |
| 8 | WW1 soldiers | MULE classes, `MuleType` 4 `Warriors_Battle` **B**; `DSWarriorComponent` with `EDSWarriorType` 0 `WARRIOR_WW1` **B**; `DSWarriorMechCommonComponent` (tanks or armour, **I**) **B** | reinforcement with an explicit resource (Cliff's script: `Cliff_RequestSummonWarriors`, `Cliff_WarriorsImmediateSummon`, `Cliff_WarriorsRespawn`) **B** | unit resource and its four references, body data, weapon parameter `0x40` and its weapon entity resource **L** | no (replay 292, area `Warrior01` 500 **I**) |
| 9 | Ghost catcher | catcher classes, type 4 **B**; `DSCatcherGhostComponent`, `DSCatcherGhostMapResource`, `GhostNeighborMapResources` **B**; the actor init skips the spawn-point query for type 4 (`0x2a0db30`) **B** | `0x29fafb0` with a territory of type 4 **I** | its unit is loaded in the open world, pool 1 (resource `71ace842...`) **L** | not needed for the unit **L**; a type-4 territory **U** |
| 10 | WW2 / Vietnam soldiers, particle warriors | MULE classes, `MuleType` 3 `Warriors_Particle` or 4; `EDSWarriorType` 1 `WARRIOR_WW2`, 2 `WARRIOR_VW` (3 `WARRIOR_AFG`, no scene known) **B**; `DSWarriorChiralParticleControlComponent` **B** | as WW1 **I** | as WW1, from replays 293/294 **I** | no **U** |
| 11 | Gazers | `DSGazerGameActorUnit` `0x3da58a8` / `0x3da5768` / `0x4bf0670` **B** | locators of a BT area's scene (`0x22fa0f0`); "stray" gazers made by the game for the rain and removed after (actor flag bit 20) **L**; no direct pool-insertion call in gazer code was identified **B** (bounded search) | the BT area scene (`DSGazerSceneObserver` registers the area in `G = *(image+0x7bebec0)`) and rain at the place (`G+0x238`) **B/L** | no **U** |
| 12 | Hunters | no actor unit: entities with `DSHunterComponent`, `DSHunterCrowdComponent`, `DSHunterMemberComponent`; manager `*(image+0x7becbd0)` (**I** by its use), parameters `DSCatcherHunterParameterResource` (`P+0x30`) **B** | the catch sequence of an active BT area **I** | the BT area, the catcher territory's hunter parameter **I** | no **U** |
| 13 | Catcher jellyfish | `DSCatcherJellyfishGameActorUnit` `0x3da81d8` / `0x3da79c0` / `0x4bfa5a0`; manager `*(image+0x7becbc0)`; `EDSCatcherJellyfishInitalState` 0 Floating, 1 Fixed, 2 Homing, 3 Divided; crystal drop and Normal/Red/Gold blasts **B**. What it is in the game: **U** | its manager, on a timer (`JellyfishSpawnIntervalTime`) **I**; setup `0x29aad00` tests the locator (null allowed) **B** | its unit, loaded in the open world with a pool of 400 **L** | not needed for the unit **L** |
| 14 | Cliff | `DSCliffGameActorUnit` `0x3e2a8b0` / `0x3e2c958` / `0x4cae690`; kind 23 **B** | mission scene locator only: setup `0x2fc10f0` dereferences the locator's config with no test **B** | locator, `DSCliffConfig`, `DSCliffBattlePointInfo`s, tar manager, escape effect, camp and soldiers **B** | no (replays 292-294) **U** |
| 15 | MULE camps, sensor posts | `DSMuleCPGameActorUnit` `0x3dbe8d0` / `0x3dbe790` / `0x4c16790` **B**; posts are entities (`MulePost`, `MuleSensor`) **B** (strings) | scene locators **B** | the camp scene **I** | no **U** |
| 16 | Fixed guns | `DSFixedGunGameActorUnit` `0x3ea61b0` / `0x3ea6058` / `0x4da8f70` **B**; uses the `R+0x24` entity cap (`0x32b653a`) **B** | scene locators; setup `0x32b5e10` calls the locator's virtuals **B** (untested null: **I**) | the scene, `DSFixedGunManagerResource` **I** | no **U** |
| 17 | Airplanes, shell launchers | `DSAirplaneGameActorUnit` `0x3e086e0` / `0x3e036f0`; `DSShellLauncherGameActorUnit` `0x3e03420` / `0x3e032e0` **B** | locator script exports: `DSAirplaneGameActorLocator_ExportedSpawnAirplaneEntity`, `...MoveAirplane`, `...AirplaneStrafe`; `DSShellLauncherGameActorLocator_ExportedLaunchVolley` **B** | the battlefield scene and its graph **I** | no **U** |
| 18 | Amelie | `DSAmelieGameActorUnit` `0x3e36f50` / `0x3e36e10` / `0x4cc06a0` **B**; strings `AmelieHandGun`, `AmeliePush`, `AmelieDemo_TarSwamp` **B** | scene locator **I**; setup `0x3006de0` passes a null locator on (`cmove`) **B** | unit resource, body **I** | no **U** |
| 19 | Firing Range targets | `EDSFiringRangeMissionTargetType`: 0 Target, 1 Mule, 2 Demens, 3 Gazer, 4 Catcher_Jellyfish, 5 Baggage **B**; area `Frange01` (700) **B** | `DSFiringRangeMissionResource` missions **B** | the Firing Range world **I** | no **U** |
| 20 | Voidout crater | `DSCraterEffectComponent`; catcher command 3 `AllowCreateCrater` **B** | a porter taken by a catcher; the crater ends every catcher fight **B/L** | none beyond the world | n/a |

No bandit-drone or other machine enemy class exists besides 16 and 17: the reflected class names hold no drone or
robot enemy (the robot names belong to delivery bots and the porter's robots) **B**. No Director's Cut-only enemy
class was found beyond the Firing Range's mission types and its area **B**; the Ruined Factory has no class of its own
**B** (by name; what its scenes place is **U**).

## Route, limits and probes per kind

"Limit" is what the executable or data enforces on simultaneous count; "lift" how to raise an artificial one. Mod
caps (MaxMules 8, `warriorat` 1..8, MaxKept 4, `multiboss cap` 4..16, the job runner's 2, 16 hold routes) are the
mod's own and are raised in the mod.

| # | Kind | Mod today | Cheapest route to at will | Real limit at once | Lift | Blocking unknown / first live probe |
|---|---|---|---|---|---|---|
| 1 | Titan | `arenaload titan template pool N`, keyed `catcherfar`, `path=hold` rings; titans by direct load, job traps and ten titans at once ran **L** (`path=hold` itself: no live record in game_offsets.md) | done | pool `R+0x20` and entity slots `R+0x24` (1 each in data) **B/L**; catcher records unbounded **B**; 4 effect slots, later fights get `-1` **B**; one global titan path slot `0x7befe48` (lifted per titan by `path=hold`) **B**; ids below `0x2000` **B** | write `R+0x20` and `R+0x24` before the listing (built) **B/L** | The Game Over teardown crash with titans (`MsgPrepareForRemoval`, game_offsets "A titan must leave"): run a held titan kill with the removal guard; the Higgs/Amelie riders: read the three child entities of a template titan (`bossstate`) **U** |
| 2 | Whale | `arenaload whale template`, keyed `catcherfar` **L** (per the 2026-11-24 runs) | done | as titan; its controller takes the newest fight's parameter (`0x2a07b10`), so one whale per request order **B** | request each whale last and wait for its entity **I**; a per-whale parameter write into `component+0xd8` **I** | Whether a whale kill's Game Over crashes like the titan's **I**; first probe: two whales from `pool 2` with the controller's `+0xd8` read per whale |
| 3 | Quad | `catcherat` in a BT area; `catcherkeep_near` + `catcherfar` anywhere after a BT area visit **L** | read the BT area territory's file Location once, then stream it like the titan (no visit needed) **I** | pool 4 in the open world **L**; entity slots `R+0x24` **B** (value **U**) | as titan **B** | The quad territory's Location: `arenascene` with the territory's scene UUID in the BT area by 668,252 (read only) |
| 4 | Octopus | `catcherat` where its territory is loaded; nothing kept **L** (the replay 287 fight ran shared) | Location from replay 287's arena, then `arenaload` **I** | **U** | as titan | Which BT areas have octopus territories, and replay 287's arena Location: `arenascene` inside replay 287 |
| 5 | MULE | `mulereinforce N X Y Z K`, `mulerelease`; job MULE traps **L** | done near any loaded `DSPatrolPath`; anywhere: a held path object (the request uses only its UUID match and nodes) **B** | pool `R+0x20`; `ReinforceMaxCount` `R+0x78` against `unit+0x250` (negative = none) **B**; entities `R+0x24`, read at every realization through `0x22f78f0` (`0x2ab4f64`, `0x2ae1f26`) **B**; realized only within 680/700 m, 236/256 m while a catcher fight runs **B** | `R+0x78 = -1` at any time **B**; `R+0x24` raised at any time (read live) **I**; the pool only by remaking the unit **I** | Pool, `R+0x24` and `R+0x78` of the default MULE unit (read only census); a request 2 km from any camp with a held path |
| 6 | Homo Demens | nothing beyond being MULEs in their camps **L** | `warriorat`-style explicit resource (argument 6) with MuleType 2 accepted; keep/restore when away from their region **I** | as MULE **B** | as MULE | Whether a Demens resource and its weapon parameters are loaded outside Demens camps: census at a Demens camp and 2 km away |
| 7 | Higgs | `higgskeep` in replay 290, `higgsrestore`, `higgsat X Y Z 0\|1`; registered weapons and `higgsat` ran without fault **L**; combat **U** | direct load by Location (the work in progress elsewhere): needs his unit resource's file Location, config, body Location and weapon parameters' files | pool 1 in data **I**; phase state per actor (`+0x154`), the global initial phase `0x7bff310` is applied only to phase 3 **B**; the pending phase through the game-state object `0x7bf6e88` **B** | raise `R+0x20`/`R+0x24` before `higgsrestore` lists the unit **I**; keep each Higgs at phase 0/1 **B** | Several Higgs at once: `higgsat` twice after a pool of 2; AI with rebased teleport rings for 60 s |
| 8 | WW1 soldiers | `warriorkeep`/`warriorrestore`/`warriorat`/`warriorbody`/`warriordrop`; realization faulted on weapon `0x40` and then on its weapon entity **L**; `weapon=0xNN` world weapon fallback built, not run **B** | `warriorat ... weapon=0xNN` with a weapon the world has, or the soldiers' parameter with its entity resource held | pool and `R+0x78` as MULE **B** | as MULE | Does a soldier with a world weapon realize, move and fire without Cliff (`DsWarriorsGetCliffPosition` unread): `warriorat 1 ... weapon=0xNN` in the open world |
| 9 | Ghost catcher | none | catcher request with type 4 once a type-4 territory exists; or a listed template territory whose `T+0x70` is the ghost resource **I** | pool 1 **L** | as titan (the unit is the game's own, made at start: pool only by remaking) **I** | What a ghost catcher is and does: read its unit, territory list and `DSCatcherGhostMapResource` (read only), then one request in a BT area |
| 10 | WW2/Vietnam soldiers | none | the WW1 route inside replays 293/294 | as MULE | as MULE | `humaninv` inside replays 293 and 294: MuleType, warrior type, weapon ids |
| 11 | Gazers, BT areas | rain over an existing BT area (shared rain) **L**; gazer kills shared **L** | stream a BT area scene by Location and move it (the scene route of `arenaload`), or borrow an inactive area's gazer actors **I** | pool 256 per unit **L**; entities `R+0x24` through `0x22f78f0` in the gazer unit update (`0x2997a99`, `0x2997c7a`) **B**; ten realized at once in one area **L** | raise `R+0x24` at any time (read live) **I** | Whether a BT area scene registers when streamed far from its place: `arenascene` of the 668,252 area's scene, then `arenaload ... scene` |
| 12 | Hunters | none (only inside a real catch) | a gazer catch at a spawned BT area **I** | **U** | **U** | The hunter crowd's creator: static read of `DSHunterCrowdComponent`'s message handlers first (game-free) |
| 13 | Catcher jellyfish | none | `unit->vt[+0x28]` with a 0x58-byte setup and a null locator (`higgsat`'s pattern) **I** | pool 400 **L**; entities **U** | **U** | Identity and behaviour: read its unit (pool, live actors) during a catcher fight and a whale fight, then one insertion |
| 14 | Cliff | none | a held locator and config plus local battle points (human-bosses research step 5) | pool 1 **I**; camp and battle-point state per actor **B** | **U** | `humaninv` inside replays 292-294: locator, config, battle points, camp actor |
| 15 | Camps, posts | `ForceSetCPPhase`, `DisableCPAndAllsMembers` on existing camps **L/B** | reinforcement with a camp (argument 8) only joins an existing camp **B** | **U** | **U** | Out of scope until a camp scene can be streamed by Location |
| 16 | Fixed guns | none | scene route with the camp **I** | entities `R+0x24` **B** | **U** | Census at a Demens camp |
| 17 | Airplanes, shell launchers | none | the battlefield scene and its graph **I** | **U** | **U** | Census inside replays 292-294 |
| 18 | Amelie | none | insertion with a null locator **I** | **U** | **U** | Which replay or scene has her unit (not in replays 295-298: those are the catcher arenas) |
| 19 | Firing Range | none | Firing Range missions **I** | **U** | **U** | None planned |
| 20 | Voidout | the crater from a real catch, shared **L** | not a spawn target: ends every catcher fight, is saved and destroys structures **B/L** | one per area list `C+0x280` **B** | n/a | n/a |

## Limits that apply to every kind

| Limit | Scope | Evidence | Lift |
|---|---|---|---|
| Actor pool `R+0x20` (MaxInstanceCount), read once when the unit is made (`0x22f7110`) | per unit | **B/L** | Write before the unit is made (the mod's own listing: `arenaload ... pool N`); a unit the game made at start or with its scene keeps its pool: remake it (`0x22fb000`, then `0x22facd0`) with no live actor **I** |
| Entities `R+0x24` (MaxEntityCount): the catcher unit sizes its slots once at init (`0x2a00260`); gazer, MULE, delivery-bot and fixed-gun units call `0x22f78f0` (returns `*(unit+0x80)+0x24`) at each realization | per unit | **B** | Catcher: before the listing (built). Others: write `R+0x24` at any time **I** (read live) |
| Actor ids: first id + pool below `0x2000` per class | per class | **B** | none needed below 8192 |
| Reinforcements `R+0x78` against `unit+0x250` | per MULE-family unit | **B** | `-1` |
| Catcher fight records: a growing array | catcher manager | **B** | none |
| Four effect slots; a fifth fight's slot is `-1` | catcher manager | **B**; what the slots drive **U** | none known |
| First fight's parameter `C+0xc0`, tar type, boss mode, fight area `C+0x1f0` | catcher manager | **B** | keep the first fight's data loaded until the drain ([Several bosses](multiple-bosses.md#rules)) |
| MULE-family realization radius shrinks to 236/256 m during any catcher fight | global | **B** | none found |
| Higgs initial phase `0x7bff310` | global, phase 3 only | **B** | use phases 0/1 per actor |
| Titan path slot `0x7befe48` | global | **B** | `path=hold` per titan (built) |
| Streaming and memory | per process | each copy about 3.5 GB **L**; 81 extra porter bodies ran **L**; ten titans held **L**; a ceiling for bosses **U** | measure with a census and the process's working set per added boss |

## What a Strandbox placement needs

One placement record, the same for every kind, so the editor and the jobs runner share it:

| Field | Meaning | Kinds that need it |
|---|---|---|
| `kind` | a row of this atlas | all |
| `variant` | catcher type 0..4; MuleType 0..4 with warrior type; a resource UUID when several are loaded | catchers, MULE family |
| `place`, `heading` | ground point (measured, not guessed) and facing | all |
| `count`, `spread` | how many, on a ring or a grid around the place | all; checked against the census before the first write |
| `behaviour` | `hold` (titan ring path, Higgs teleport ring, MULE lifetime off and no route), `roam` (titan `path=move`, a MULE patrol path), `chase` (titan `path=toward`, MULE alert phase) | all with movement |
| `phase`, `difficulty` | Higgs 0/1; catcher difficulty parameter (`P+0x38..+0x58`) | Higgs, catchers |
| `trigger` | always, on entering a radius, on a job stage | all |
| `release` | on kill, after N seconds (MULE lifetime arguments 4/5), on leaving a radius, at the job's end, at world change (forget, never write) | all |
| `key` | the owner's key for every id, fight and held object; released in reverse order with the drain | all |
| `share` | the game that owns the fight in group play (one owner per placement) | all |

Load order for one placement: resource (stream by Location or restore a keep), pool and entity slots raised, unit
listed, weapon parameters registered (human kinds), then the request, then the behaviour write. Release order is the
reverse, after the drain of catcher records.

## Boss Battle codes, areas and arena Locations

| Code | Boss | Mission | Area | Evidence |
|---|---|---|---|---|
| 287 | octopus | **U** | **U** | **L** |
| 288 | quad | **U** | **U** | **L** |
| 289 | titan | 20610 | 1400 `Nm04` | **L** (names from `EDSArea` **B**) |
| 290 | Higgs | 20615 | **U** | **L** |
| 291 | whale | 25640 | 1100 `Nm01` | **L**; an earlier read labelled 298 a whale: conflicting **U** |
| 292 | Cliff WW1 | 25320 | `Warrior01` 500 **I** | **L** |
| 293, 294 | Cliff WW2, Vietnam **I** (from `EDSWarriorType`, `EDSAreaChangeReason` WWII/Vietnam) | **U** | `Warrior02`/`Warrior03` **I** | **L** (Cliff) |
| 295..298 | The octopus, quad, titan and whale arenas (the ranking versions of codes 287, 288, 289 and 291; which code holds which boss is **U**, except 296: quad) | **U** | **U** | **L** (the census of 2026-11-24 named their files) |

The replay missions are 320, 500, 615, 630, 20130, 20430, 20610, 20615, 20640, 25130, 25320, 25430, 25500, 25610,
25615, 25630, 25640 **B**. `Nm` areas are the Boss Battle worlds (`DSMissionRankingCommand_sIsNightmareRankingMode`,
`Dialog_RetireNightmare`) **I**. The executable holds no resource paths: every Location comes from a live read **B**.

## Classes found in the executable

All actor unit classes (reflection, **B**): Airplane, Amelie, Baggage, Cart, Catcher, CatcherJellyfish, Cliff,
DeliveryBot, DeliveryPoint, FixedGun, Gazer, Higgs, MuleCP, Mule, Player, ShellLauncher, VehicleMotorbike,
VehicleSpeedCar, VehicleTruck; `DSFriendlyMuleGameActorLocator` places friendly porters in the MULE unit (**I**, by name and MuleType 1). Every
unit's `vt[+0x28]` is the pool insertion `0x2dcff20` and `vt[+0x30]` `0x2dcffb0` **B**. Direct callers of
`0x2dcff20`: `0x2b2e321` (MULE reinforcement), `0x2b2f215` (the MULE manager, second request), `0x2b7841c` (delivery
bots) **B**; the others go through `vt[+0x28]` **B**. Callers of the fight request `0x29fafb0`: `0x29b1d0d` (gazer
catch), `0x2a29a42`, `0x2a92a05` and `0x2a92b80` (catcher commands 2 and 0) **B**; `0x2a01b00` also from `0x2a6afc1`
(entity self-registration) **B**.

Setups and their locator: Higgs `0x2fc2610` null allowed; Cliff `0x2fc10f0` required; jellyfish `0x29aad00` tested;
Amelie `0x3006de0` passed on; gazer `0x2994b40` tested at `actor+0x18`; MULE `0x2aae2d0` (reinforcements pass null)
**B**. Fixed gun `0x32b5e10` calls two locator virtuals **B**, with no null test in the first instructions read **I**.

Enums used above (**B**): `EDSMuleType` 0 Normal, 1 Friendly, 2 Demens, 3 Warriors_Particle, 4 Warriors_Battle;
`EDSWarriorType` 0 WW1, 1 WW2, 2 VW, 3 AFG; `EDSCatcherType` 0 Octpus, 1 Quad, 2 Whale, 3 Titan, 4 Ghost, 5..7 Reserve;
`EDSArea` 0 Area00, 100/200/300/400 Area01..04, 500/510/520 Warrior01..03, 600 Beach01, 700 Frange01, 1100/1200/1400
Nm01/Nm02/Nm04; `EDSGazerMutationReason` Grenade, BulletOrMissile, UmbilicalCord, Any; `EDSMuleAttackCategory`
Melee, Javelin, StickyGun, Gun, Grenade.

## Coverage gaps

Work under way covers MULEs and Demens, the other catcher kinds, ordinary BTs and BT areas, and Higgs with his
soldiers by direct load. Not covered by any of them:

- Ghost catcher (type 4) and catcher jellyfish: separate from the catcher-kind work unless it takes them; both are
  always-loaded units, the cheapest unexplored probes.
- Hunters as a placeable kind (the hands), unless the BT-area work includes the catch.
- WW2 and Vietnam soldiers and particle warriors (MuleType 3), if the soldier work stays with WW1.
- Cliff himself, Amelie, fixed guns, airplanes, shell launchers, MULE camps and sensor posts.
- Replays 295..298: the census named their files (the four catcher arenas); the mapping of each code to its boss, difficulty and score is unknown. They are not the Higgs fistfight.
- The Game Over teardown with whales (titans have a guard; whales were left out of live scenes for this reason).
- Several whales (`pool N` with the newest-fight parameter rule) and several Higgs (pool and phase).
- A shared census command listing every unit's pool, `R+0x24`, `R+0x78`, live actors and resource Location, which
  every Strandbox limit check needs.

## Live probes that unblock the most

All read only, one copy, in this order:

1. **Unit census with Locations** at four places (BT area by 668,252; a MULE camp; a Demens camp; open ground 2 km
   from both): for every unit of `M+0x440`, class, type byte, `R+0x20`, `R+0x24`, `R+0x78`, live actors, and the
   Location and UUID of the file holding `R` (the streaming map search `arenascene` already does). Unblocks the
   limits of rows 3, 5, 6, 9, 11, 13, 16 and the Locations of quad, Demens and gazers.
2. **The same census inside each Boss Battle replay 287..298** (through `bosses.replay_here 31..42`): done 2026-11-24 ([record](../docs/VERIFICATION.md#unit-census)): 295..298 are the catcher arenas, 292 to 294 the
   soldier area files, Higgs has his own scene file; Amelie's unit is not named in the record (unknown). Unblocked
   rows 4, 7, 8, 10, 14, 17, 18.
3. **`arenascene` of the BT-area territory's scene** by its UUID (open world, 668,252): whether a BT area can be
   streamed by Location like the titan's arena. Unblocks rows 3 and 11.
4. **Ghost and jellyfish read**: during one catcher fight and one whale fight, their units' live actors, places and
   components. Decides whether rows 9 and 13 are worth building.

## Method

Read for this document: [game_offsets.md](../mod/game_offsets.md) (enemies, BTs, catcher life, boss replays,
open-world spawners, warriors, weapon parameters, Higgs lab creation, arena scenes and the titan sections),
[multiple-bosses.md](multiple-bosses.md), [human-bosses-open-world.md](human-bosses-open-world.md), `mod/spawners.h`,
the debug menu and jobs references, and the open-world spawner research. In the hash-matching executable (a private
copy, outside the repository): the strings; the reflection enum tables (descriptor `+0x8` count, `+0x10` name,
`+0x18` table of 0x28-byte entries, value then name); the class descriptors (name at descriptor `+0x40`), their
type getters (`lea rax,[rip+descriptor]; ret`) and the vtables holding them at slot 0; direct `call`/`jmp` targets
of the creation functions; the first instructions of each setup. Nothing was run in a game.
