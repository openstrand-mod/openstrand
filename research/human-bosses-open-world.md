# Higgs and Cliff in the open world

Engineering reference for contributors investigating human-boss traps in OpenStrand jobs. This note maps actor
creation and its dependencies, then proposes experiments; it does not implement an open-world human-boss spawner.
The repository contains no game files or assets.

- [Findings](#findings)
- [Evidence and scope](#evidence-and-scope)
- [Actor creation](#actor-creation)
- [Higgs](#higgs)
- [Cliff](#cliff)
- [Soldiers without Cliff](#soldiers-without-cliff)
- [Mission and scene gates](#mission-and-scene-gates)
- [Ranked implementation plan](#ranked-implementation-plan)
- [Reproduction and remaining unknowns](#reproduction-and-remaining-unknowns)

## Findings

Both bosses use the generic actor-pool insertion function `0x2dcff20`, also used by MULE reinforcements. They need
their own loaded actor unit and body resources. The insertion function does not load a boss arena or supply its
mission logic. No human-boss counterpart to the catcher's complete fight request `0x29fafb0` was identified in the
code inspected here; this is a bounded search result, not proof that none exists.

| Candidate | Cheapest route to investigate | Main obstruction |
|---|---|---|
| Cliff's soldiers | Reinforcement request with an explicit `Warriors_Battle` MULE unit resource | Body streaming and AI dependence on Cliff/camp commands |
| Higgs | One actor from his unit, with an arena-derived setup and a single combat phase | Teleport candidates, stage marks, phase/sequence control |
| Cliff himself | One actor with his real locator/config and local battle-point data | Required locator, camp/soldier coordination, battlefield navigation |
| Complete human-boss encounter | Existing private-room replay | Changes scene; does not satisfy an open-world trap |

The soldier route is the strongest implementation lead, not a proven working trap. Higgs's initializer permits
a missing locator; Cliff's initializer does not. Neither fact establishes that the resulting AI works in the world.
Keep human `boss_trap` actions unavailable until the actor, AI, damage and cleanup probes below pass.

## Evidence and scope

Target: DEATH STRANDING DIRECTOR'S CUT, Steam build **13300582**, preferred image base `0x140000000`, executable
SHA-256 `9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`. Every address below is an **RVA** unless
explicitly described as an object-relative offset. Analysis date: **2026-11-23**.

- **Binary:** fresh read-only PE, reflected-type, vtable and instruction inspection of the hash-matching executable.
  A field name comes from reflection; a use comes from the cited instructions. Neither proves live behavior.
- **Source:** implementation in this checkout at `36b16457e1eed9805204f8301def236e80b4184c`.
- **Record:** existing binary/live findings in [game_offsets.md](../mod/game_offsets.md). No game ran in this pass.
  Later corrections in that record take precedence over its earlier theories.
- **Inference / Plan / Unknown:** deductions, proposed commands, and unresolved prerequisites are labelled explicitly.

Additional source notes were read with:

```sh
git show research/open-world-spawners:research/open-world-spawners.md
git show research/jobs-content --stat
git show research/jobs-content:research/jobs-content.md
```

Their tips when read were `8f397f7` and `386513f`, respectively. The former's initial ranking and mission-check
explanation are superseded in places by later findings in `game_offsets.md`; do not treat that ranking as an
impossibility proof. The jobs inventory supplies content identities, not a generic spawn API.

## Actor creation

**Record:** the loaded-object dispatcher `0x366aeb0` calls the actor manager's `0x22facd0` for an object collection.
`M = *(image+0x7bbb8c0)` owns the units at `M+0x440` (count), `M+0x448` (pointer array). For each
`GameActorUnitResource` (type `0x4af0e20`), the manager makes a missing unit using `0x22f73e0`, the resource's unit
class and the reflected factory `0x1a8eed0`. Unit initialization allocates its fixed pool. The unit has resource
`+0x80`, pool count `+0x40`, actor pointers `+0x48`, and first pool index `+0x30`.
The resource's `MaxInstanceCount` is at `+0x20`; a free actor slot and a loaded body resource are separate checks.

The same collection's `GameActorLocator`s go through `0x22fa0f0`. That path selects the unit, builds a setup through
locator virtual `+0xe8`, calls unit virtual `+0x28`, then records the returned actor ID on the locator. There is no
need to call a raw entity constructor. Actor LOD/body streaming follows separately.

**Binary:** the Higgs and Cliff unit vtables both put `0x2dcff20` at virtual `+0x28` and `0x2dcffb0` at `+0x30`.
`0x2dcff20` scans the pool for actor `+0x20 == 0`, sets that byte to 1, calls actor virtual `+0xb8` with the setup,
writes the actor's own ID (`actor+0x8`) to the supplied output, then calls unit virtual `+0x100`.

**Record:** the catcher request `0x29fafb0` instead operates through the catcher manager at
`*(image+0x7bee060)`, selects a loaded catcher territory/resource and calls the pool insertion as part of
establishing a catcher fight record. Its type selector names catcher species, not arbitrary actor classes.
Passing a new numeric type cannot make it select a Higgs or Cliff unit.

The base setup is `0x58` bytes: name hash `+0`, position `+8` (three doubles), rotation `+0x20` (nine floats),
locator pointer `+0x48`, and another field at `+0x50`. Base actor initialization `0x22f7ba0` copies the locator
to `actor+0x18`; `0x2dc9210` calls that initializer and unit virtual `+0x130` before either human initializer
continues. A stack setup may therefore contain a pointer whose pointee must survive the actor.

**Binary correction to older notes:** IDs encode actor **kind**, not position in the manager's unit array.
Higgs's ID constructor `0x2fbeb30` masks with `0x1fff` and ORs `0x28000` (kind 20); Cliff's `0x2facd00` ORs
`0x2e000` (kind 23). Multiple units can share a kind. Use the native `0x22fa980(M,id)` and validate the resulting
actor against the exact unit pool. Do not extend the array-index shortcut in `spawners::actorOf` to these bosses.

**Record:** release an owned actor through `0x22fbd10(M,&id)`, which reaches unit cleanup and actor cleanup.
Unit removal through `0x22fb000` and body-stream teardown through `0x22f7420` are distinct operations. A successful
spawn requires a complete ownership/teardown recipe; an actor ID alone is insufficient.

**Inference:** a collection holding a human unit resource and its locator can reach the same native creation
machinery outside the replay. What remains unknown is whether its data stays valid, its body streams and its AI
can run there. The exact human mission graph node that originally submits these objects has not been extracted.

## Higgs

### Unit, locator and config

**Binary:**

| Object | Type descriptor | Vtable / size | Relevant fields |
|---|---|---|---|
| `DSHiggsGameActorUnit` | `0x4cac3d0` | `0x3e2b878` / `0x240` | Generic pool insertion |
| `DSHiggsGameActor` | `0x4cac310` | `0x3e2b738` / `0x3b0` | Setup virtual `+0xb8 = 0x2fc2610` |
| `DSHiggsGameActorUnitResource` | `0x4cac490` | Size `0x58` | Inherited unit/body data |
| `DSHiggsGameActorLocator` | `0x4cac610` | `0x3e2a350` / `0xc0` | `Config +0xb0` |
| `DSHiggsConfig` | `0x4cac550` | Size `0x98` | Positions, facts and phase lives |

The locator's constructor `0x2faaec0` installs its vtable and clears `+0xb0`. Higgs's setup at `0x2fc2610`:

1. Calls `0x2dc9210`, clears the actor's teleport-position array `+0x130/+0x138`, and sets `+0x150 = 4`.
2. Tests `actor+0x18` (locator), then `locator+0xb0` (config). A nonnull config is retained with the engine refcount
   operation and stored at `actor+0x180` (`0x2fc2678..0x2fc26a6`).
3. Copies each `Config.TeleportCandidates` node's position into the actor's array at `+0x130/+0x138`
   (`0x2fc26ad..0x2fc277a`). Copies `Config.StageMarks` into `+0x140/+0x148` (`0x2fc2787..0x2fc284c`).
4. Copies config `P1Life/P2Life/P3Life` (`+0x40/+0x44/+0x48`) into actor `+0x160/+0x164/+0x168`.
5. If no config exists, constructs a default `DSHiggsConfig` at `0x2fc28d2..0x2fc29a3`: lives 6000 each, empty
   teleport, stage-mark and fact arrays. This is a config fallback, not evidence of functional arena-free combat.
   The life-array copies occur on the supplied-config path; verify actor full-life fields rather than assuming
   the fallback populates them identically.

Reflection also identifies `Config.Facts +0x30`, `StageMarks +0x50`, `CryptbiosisRecoverLife +0x68`, and tar-rate
and tar-attack arrays `+0x78/+0x88`. Body resources include `DSHiggsAiActionComponentResource` (`0x4cac720`),
weapon, damage and movement components. Holding the config does not establish that all their streamed dependencies
remain resident.

### Phase and arena dependencies

**Binary:** script export `DsHiggsGraphCommand_sExportedSetInitialPhase` is registered at `0x2fab541..0x2fab569`
with native `0x2ff1620`. That function writes the global byte `image+0x7bff310`; it accepts signed phase -1 and
0..2, otherwise stores -1. It does **not** create an actor or load a scene.

Higgs's update `0x2ff0010` sees phase byte `actor+0x154 == 3` and calls `0x2fe3320` with that global. A second
path at `0x2ff0075..0x2ff009c` applies pending phase `actor+0x188` when a game-state bit permits it. The phase
setter writes `+0x154`, clears `+0x172`, and initializes life `+0x158` from the phase's full-life field for 0..2.
Other values take a component-control path. The setter is not a safe standalone encounter-start API.

**Record:** damage reaches the actor through `DSHiggsDamageComponent` (`0x2fc8ce0`, `0x2fdb010`) and
`0x2fea2e0`. Phase 2 normally floors damage at 1 life until the scripted finish; phases 0 and 1 can reach 0.
The health reader/writer in [storyboss.cpp](../mod/storyboss.cpp) checks phase changes and keeps a nonzero floor.

**Binary names, not execution proof:** the AI symbols include `HiggsGetTeleportCandidates0` (`0x4c8e8fa`),
`HiggsGetStageMark0` (`0x4c8e922`) and `HiggsSequenceOccupied0` (`0x4c8ea9c`); action names include
`Higgs_PhaseEnd` (`0x4f3d9c0`) and `Higgs_TeleportAttackPrepare` (`0x4f3daac`). Together with the position copies,
these establish explicit arena inputs. The full graph's behavior with empty arrays was not traced.

**Inference:** moving only Higgs leaves copied teleport/stage positions at their authored coordinates. Keeping
the original config alive does not rebase these copies. Empty arrays may stall or fault an action; navigation,
weapon resources, tar effects and sequence completion can fail independently. No inspected initializer checks
mission ID 20615, but later callbacks may depend on mission state.

**Plan:** investigate one measured open-field combat phase, initially with its authored data still loaded. Confirm
the phase-to-combat-style mapping from process state; do not label phase 0 the gun phase solely from numbering.
Then rebase a private copy of the required positions around the trap and test it away from the arena. Avoid the
final scripted finish initially. A job can end on a measured damage threshold and release its owned actor.

## Cliff

### Required locator and battle data

**Binary:**

| Object | Type descriptor | Vtable / size | Relevant fields |
|---|---|---|---|
| `DSCliffGameActorUnit` | `0x4cae750` | `0x3e2a8b0` / `0x240` | Generic pool insertion |
| `DSCliffGameActor` | `0x4cac250` | `0x3e2c958` / `0x390` | Setup virtual `+0xb8 = 0x2fc10f0` |
| `DSCliffGameActorUnitResource` | `0x4cae690` | Size `0x58` | Inherited unit/body data |
| `DSCliffGameActorLocator` | `0x4cac190` | `0x3e2a4b8` / `0xc0` | `Config +0xb0`, `InitialBattlePointInfo +0xb8` |
| `DSCliffConfig` | `0x4cae510` | Size `0xd8` | Life, escape and warrior parameters |

Cliff's locator constructor `0x2fac750` clears its config and initial battle-point pointers. His setup
`0x2fc10f0` calls the common initializer, then at `0x2fc1137..0x2fc1168` reads `setup+0x48`, stores it at
`actor+0xb0`, **unconditionally** reads `locator+0xb0`, stores that at `actor+0xb8`, then dereferences the config
for life/stamina/endurance `+0x160/+0x164/+0x168`. A MULE-style null-locator setup would fault here.

At `0x2fc116e..0x2fc1184`, `actor+0xc0` becomes the address of its unit resource's body-stream reference `R+0x38`.
The initializer calls `0x2f269d0` and writes config marker type `+0x60` into the returned object's `+0x30`,
snapshots the spawn transform and queries the world registry. These are dependencies beyond the health float.

`DSCliffBattlePointInfo` (descriptor `0x4cae5d0`, size `0xa0`) is a world node with `OriginalUUID +0x70`,
`BattleAreaRadius +0x80`, and `TarAreaInfos +0x88`. `DSCliffSearchPoint` (`0x4caf4c0`) has `AreaRadius +0x70`
and `NavmeshAlignment +0x78`. `DSCliffComponentResource` (`0x4cae0b0`) refers to a tar-manager entity resource
at `+0x20` and escape-effect entity resource at `+0x50`, among other effects.

### Mission commands and coordination

**Binary:** the registration block `0x2faabb1..0x2faad41` binds these commands. Each inspected wrapper resolves
an existing actor through `0x2b7f880(*(image+0x7bf29b8), locator)` and `0x22fa980`; it is not a creator.

| Script command suffix (`DSCliffMissionCommand_`) | Native | Action inspected |
|---|---|---|
| `sExportedOverwriteBattlePointInfo` | `0x2ff1500` → `0x2ff16d0` | Type-checks point, invokes `0x2fe25f0` |
| `sExportedSetNextBattlePoint` | `0x2ff1590` → `0x2ff1b70` | Stores point at actor `+0x178` |
| `sExportedGetEscapeCount` | `0x2ff14a0` | Reads actor `+0x210` |
| `sExportedRequestSummonWarriors` | `0x2ff1520` | Resolves Cliff, invokes `0x2fe1140` |
| `sExportedSetSummonWarriorInfo` | `0x2ff1610` → `0x2ff1d30` | Resolves Cliff, processes supplied arrays |

`0x2fe25f0` uses Cliff's locator, optionally resolves the supplied point in its scene, keeps the selected point
at actor `+0x170`, copies its position to `+0x1c0/+0x1d8`, and radius to `+0x1f0`. Cliff's update `0x2fefa30`
can teleport them to that point (`0x2fefa72..0x2fefa9c`) and searches loaded camp actors via `image+0x7bf09d8`
and messages to establish actor `+0xd8` (`0x2fefaa0..0x2fefb63`). `RequestSummonWarriors` needs their realized
body and actor/component state; `0x2fe1140` examines the camp's soldier list and sends an entity message.
It is not a generic squad-spawn call that can be used without Cliff.

**Record:** damage `0x2fe9c10` uses config `MaxLife +0x20` and `LossLifeRateToEscape +0x3c`, plus escape count
`actor+0x210`. Threshold crossings request escape (`+0x1f8` bit 9); death can be floored until an ending is allowed.
Directly reducing `+0x160` can bypass the hit path's escape logic.

**Inference:** Cliff's full fight requires relocatable battle/search points, camp/soldier links, body/effect
resources, navigation and mission transitions. The WW1 encounter is a battlefield scene rather than ordinary
terrain dressed by one flag. Setting `WW1` does not stream its map. Exact battlefield scene UUIDs, file identities
and nav-area IDs remain unknown here. Recreating the WW map in the central world is a larger task than a boss trap.

**Plan:** ship no full-Cliff trap on this evidence. First pursue soldiers without him. If Cliff himself is
required later, preserve a valid locator/config, provide local battle points and prove one bounded combat segment
before attempting escape, summoning or death sequences.

## Soldiers without Cliff

**Binary:** Cliff's battlefield infantry belong to the MULE actor family, with dedicated warrior body components.
`DSMuleGameActorUnitResource` (descriptor `0x4c0dc60`, size `0x90`) exposes `MuleType +0x58`, config `+0x60`, unit
config `+0x68`, low-LOD data `+0x70`, reinforcement limit `+0x78`, and variation setting `+0x80`.
`EDSMuleType` descriptor `0x4c0e698`, enum table `0x3db7cf0`, gives:

| Value | Native enum name | Interpretation |
|---|---|---|
| 0 | `Normal` | Ordinary MULE family |
| 1 | `Friendly` | Friendly porter family |
| 2 | `Demens` | Terrorist family |
| 3 | `Warriors_Particle` | Particle warrior variant |
| 4 | `Warriors_Battle` | Battle warrior variant; first squad candidate |

The enum does not identify a particular loaded resource, uniform or weapon. Select the resource measured on a
real battlefield soldier, including its `DefaultSpecificData` and variation/config; do not change an ordinary
MULE resource's type byte and expect a skeleton soldier.

Body component descriptors include `DSWarriorComponent 0x4c17200`, `DSWarriorDamageComponent 0x4c1d6e0`,
`DSWarriorPatrolComponent 0x4c1d510`, and voice control `0x4c21580`. `DSWarriorComponentResource` (`0x4c17140`)
has `WarriorType +0x28` and `IsParticleWarrior +0x2c`. Its init handler wrapper `0x2b65590` reaches `0x2b4a9a0`,
which queries warrior damage and particle-control components. These resources are more than a model swap.

**Binary:** reinforcement `0x2b2dce0` accepts an explicit unit resource as argument 6. At `0x2b2dfeb..0x2b2e012`
it calls `0x22fac00(M,resource)`; with null it instead searches the default unit of kind 1. At `0x2b2e28b` it
sets the setup's locator to null and at `0x2b2e321` calls generic insertion `0x2dcff20`. Config and variation
overrides are arguments 7 and 10; argument 8 is an optional camp. The selected resource must already have a unit;
this call does not load one.

The proposed call shape, once all referenced objects have been validated, is:

```cpp
// Pseudocode: these are native arguments, not an implemented command.
// path: loaded DSPatrolPath with nodes; R: selected soldier unit resource.
// ids: writable {int32 count, int32 capacity, uint32_t* data}, initially empty.
reinforce(path, 1, false, false, 0.f, R, config, nullptr,
          "trap", variation, 5.f, 10.f, &ids);  // native RVA 0x2b2dce0
```

Use a loaded `DSPatrolPath` (type `0x4c1aa30`), whose node count is `+0x80` and pointer array is `+0x88`.
The request spawns at node 0 before the actor is moved. Copy the returned IDs, then free the native output buffer
with `0x19d5870`; a null output-list pointer is dereferenced by the request. The existing wrapper supplies that
list correctly. Resolve soldier IDs through `0x22fa980` too, rather than assuming kind equals unit-array index.

**Source:** [spawners.cpp](../mod/spawners.cpp) currently passes null for resource/config/camp/variation, chooses
the default MULE unit in `room()`, and moves returned actors to the requested point. Supporting soldiers needs an
explicit resource selection and capacity check in both the planner and native wrapper; changing just a call
argument would leave the capacity check looking at the wrong pool.

**Inference:** the existing reinforcement machinery can allocate a soldier once its own resource/unit is loaded.
A soldier may still wait for Cliff orders or depend on battlefield patrol data. AI names such as
`WarriorsGetCliffPosition0` (`0x4c8b7aa`) show a dependency to investigate, not proof of an unchecked dereference.
No Cliff-free combat has been established. Keep count 1 for the first probe and choose battle rather than particle
warriors until the difference is measured.

**Record/source:** cleanup must release each owned ID and remove its reinforcement-list and route-map entries,
as `mulerelease 0` does. Relevant globals are IDs `0x7bf0fe0`, identifier hashes `0x7bf0ff0`, lifetimes `0x7bf1050`,
camp map `0x7bf1060`, and route map `0x7bf1080`. Arguments 4/5 control **lifetime**, not speed; arguments 11/12
are a separate random timer. These corrections supersede the original open-world-spawners research.

## Mission and scene gates

**Record:** replay code 290 is Higgs, with menu code 34 and mission 20615. Code 292 is Cliff WW1, menu code 36,
mission 25320; 293/294 are the other Cliff replays. The whole accepted code range is 287..298. A replay code is not
a mission ID or resource UUID. See [Boss replays](../mod/game_offsets.md#boss-replays) and the later
[spawner corrections](../mod/game_offsets.md#open-world-spawners-the-calls-the-lab-commands-make-static-2026-11-23-unverified-live).

`0x33b80a0(S,id,0,ranking)`, `S = *(image+0x7c0aff8)`, first calls `0x33b0bc0(S,id,0)`. The record lookup
is `0x333b210(S+0xa8,id,0xff)`. Gates include a valid record, category/flags eligibility, the state read through
`0x333e020`, and not running/queued (`0x33a1890`). Replays have exceptions to the running-kind restriction.
`missioncheck ID` reports these gates. Do not adopt the earlier reversed category/flags branch interpretation.

The private-room replay node's state `0xfdc` (`0x2dd28d4`) resets the record with `0x3348020`, resets its own node
with `0x2dcdf80`, notifies the nearest facility graph with `0x2dd38d0(id)`, and starts the mission. Earlier states
include a menu, fade and game-flow changes. The mission queues are `S+0x814f0` (normal) and `S+0x81530` (deferred),
with running instances at `S+0x81500`; update `0x33c3aa0` consumes via `0x33b1750`.

Later recorded probes show replay IDs can pass the open-world start check. A directly started replay can be
queued, taken and immediately ended, with no arena load. Those observations concerned replay missions generally;
the exact Higgs/Cliff graph predicates have not been extracted. Fact 12 (`0x33acd40(S,12)`) reports an active replay;
it is not a replacement for the room's preparation or a spawn request.

**Record:** `DSMissionSceneResource` (`0x3ebe9e8`, getter `0x33642e0`) has scene reference `+0x20`, activation
fact `+0x30`, unloading fact `+0x38`. `scenefact M 2` reads; 0/1 change the fact. Earlier titan/whale probes found
no matching mission-scene entry for their arena scenes. Human arenas have not been matched here. Do not assume
setting an arbitrary scene fact loads Higgs or Cliff, or that a loaded scene can be placed at a trap transform.

**Source limitation:** `storyboss::readLocal` returns early when both `BossBattle` and replay state are absent.
Even an otherwise functional open-world Higgs/Cliff actor would currently escape that reader. Human readers also
remain separate opt-ins. Add an explicitly owned trap encounter path and identity before group testing; do not
set global `BossBattle`, `WW1` or `HiggsFistfight` bits merely to satisfy the mod reader. Locator-less soldiers
also need job-owned keys because ordinary MULE sharing uses locator identity.

## Ranked implementation plan

All commands introduced below are **Plan**, absent from the current parser. Existing commands are identified as
such. Add new commands only to the game-thread test-command interface, with supported-build/signature checks,
exact class checks, bounded counts, a loaded-world gate, an ownership ledger and refusal on stale/ambiguous data.
Use one disposable copy first, enforced network policy and isolated saves with the required before/after save
hash checks. Drive input through `pad.script`; read assertions from process state. No desktop input is needed.

### 1. Read-only actor, resource and mission inventory

Add `humanprobe higgs|cliff` and `warriorprobe`. Capture unit/resource/actor classes, UUIDs, pool/live/LOD state,
native ID lookup, body-stream handle/load state and body/component classes. Higgs: locator/config, candidate and
mark arrays, phase/full/current life, global initial phase, pending phase. Cliff: locator/config, initial/current/
next battle points, camp ID, summon arrays and escape count. Soldier: resource MuleType, config/variation, camp,
patrol route, weapon, target/AI state and warrior components. Identify owning scene/collection and nav data where
readable. Missing identities must be reported as unknown, never guessed from proximity.

Run in the open world, then each corresponding replay after its introduction, then the normal return. Existing
commands `missioncheck 20615`, `missioncheck 25320` and `catcherkept` can supply supplementary state; only the first
two are relevant to human mission gating. Pass: the exact resource/locator setup and phase timeline are captured,
and the probe distinguishes unregistered objects from freed or unloaded dependencies. Record scene UUIDs and
which data disappears on return. No writes or resource holds in this step.

### 2. One warrior through the existing reinforcement path

Add `warriorreinforce 1 X Y Z K`, initially allowed only while a measured `Warriors_Battle` resource/unit and
body data are loaded. Pass that resource as argument 6 to `0x2b2dce0`, camp null, identifier owned by the test,
valid output array, and keep the existing bounded move/release behavior. First run within the battlefield as a
creation control; then test in ordinary terrain only if the same resource is independently available there.

Pass: one new ID in the selected unit and reinforcement lists, live actor, realized warrior body at the point,
valid weapon and measurable autonomous movement/target/attack. Do not mistake a normal MULE body for success.
Existing `mulerelease 0 K` may be reused after registering the IDs under K; otherwise add equivalent keyed cleanup.
Assert native lookup and every ledger/map entry are gone after release, then one slot can be reused cleanly.

If no soldier resource exists in the world, stop at that result; proceed to resource-lifetime work before calling
this an open-world squad. If the AI only waits for Cliff, inspect the concrete wait/action predicates before
adding a `warrioralert K` command. Do not invoke `RequestSummonWarriors` as a substitute.

### 3. Resource lifetime without a live retained actor

Add `humanhold higgs|cliff|warrior`, `humanheld`, and `humandrop`, keyed by resource UUID and world generation.
Hold the unit resource, required locator/config, owning collection/scene and independently needed streamed body
dependencies using matched engine references. Determine the full streaming ownership protocol before adding
`humanrestore`; an ordinary object reference is not a streaming lease. First prove teardown and hold/drop in the
arena, and release any test-owned actors before scene unload. Do not release mission-owned human actors until
their mission's dependency on them has been inspected.

The [existing retention record](../mod/game_offsets.md#open-world-spawners-the-calls-the-lab-commands-make-static-2026-11-23-unverified-live)
includes null-resource crashes for retained titan/whale data. It establishes a failure mode to check, not that
human retention is safe. Do not call the catcher-specific `arenakeep` command on a human unit.

Pass: after a normal return, held objects retain their class/UUID, every required body link resolves, no actor
still updates against unloaded data, and drop balances references. Then `humanrestore warrior` can submit only
the needed unit resource to `0x22facd0`; verify pool creation and body streaming before repeating step 2 in the
world. Prefer this smaller dependency set to registering an entire battlefield and its scripts.

### 4. Higgs creation and one combat phase

Add `humanspawn higgs X Y Z K`, requiring their exact unit, body data and a validated arena-derived setup. Use
`unit->vt[+0x28]`, a valid out-ID pointer and the full initializer contract; never insert them through
`mulereinforce`, whose post-insertion code treats the result as a MULE. If the one-slot pool is occupied, refuse.
First attempt a fresh actor only when the arena's own actor has naturally been released and its data is still
available. Otherwise defer recreation until step 3; do not manufacture a free slot by clearing its live byte.

Add `humanphase K P` only after tracing the full phase contract. Prefer a keyed per-actor operation over changing
the shared initial-phase byte. Do not treat `0x2ff1620` as a per-actor setter. Validate P against the measured
combat segment and verify full/current life rather than assuming the default config initializes both.

Pass creation, then damage, then behavior separately: native lookup matches exact Higgs actor; LOD/body and
components materialize; ordinary attacks alter `+0x158`; AI moves and attacks on a local navmesh for at least
60 s; teleport destinations and stage marks stay within the chosen test region. Then move to ordinary terrain
using private rebased data, including the actor's copied arrays. Crossing the first phase boundary is a separate
probe. Finish the test by keyed `humanrelease K`, verifying lookup, entity and retained-resource cleanup.

### 5. Cliff himself, after soldiers and Higgs

Extend `humanspawn cliff X Y Z K` only with a valid locator/config and verified local battle-point graph. The
null-locator variant must be refused before native insertion. Track raw locator/config/battle-point pointers for
the whole lifetime. Start without summoning or escape transitions; record the camp-resolution result explicitly.
Do not satisfy it by borrowing an unrelated MULE camp.

Pass: body realization, autonomous combat, damage, local battle radius and cleanup without a mission transition.
Then separately test one escape with local next battle point, then a soldier association. Any teleport to the
authored battlefield, missing path, stalled script or invalid pointer ends that experiment. Full WW-map loading
and complete mission replay remain a later route requiring scene/graph identities not established here.

### 6. Job and group integration

After the single-copy probes pass, add a job action backed by owned IDs/resources and explicit trap state.
Test cancellation, leaving range, actor death, actor replacement, replay/load transition, retry after release
and failure midway through creation. Reset runtime identities on a new world without dereferencing stale IDs.
Do not award a job success merely because a spawn returned an ID or a replay mission accepted its request.

Human fight sharing needs the reader change described above; soldiers need stable trap/member keys. For
targeting verification, place owner and visitor farther apart than the largest measured splash radius, assert
that separation, the enemy's target and direct damage source. Include a host-only area-damage mutant that fails
with the visitor far away. Use one protection mutant for each new refusal/cleanup rule, with game-free fake
memory tests before live calls. Runtime damage/phase/escape synchronization remains a separate acceptance gate.

## Reproduction and remaining unknowns

For an owned executable with the SHA-256 above, inspect these ranges with a PE-aware disassembler at image base
`0x140000000`. Keep all binary/schema/disassembly artifacts outside the repository. Example:

```sh
sha256sum "<owned-executable>"
x86_64-w64-mingw32-objdump -d -M intel --no-show-raw-insn \
  --start-address=0x142fc10f0 --stop-address=0x142fc12d9 "<owned-executable>"
```

| Evidence | Inspect |
|---|---|
| Pool insertion and common setup | `0x2dcff20..0x2dcffa5`, `0x22f7ba0..0x22f7bed`, `0x2dc9210..0x2dc9234` |
| Higgs config/position copying | `0x2fc2610..0x2fc2a1c` |
| Higgs phase registration, command, update | `0x2fab541..0x2fab56e`, `0x2ff1620..0x2ff1637`, `0x2ff0010..0x2ff009c` |
| Higgs phase/life setter | `0x2fe3320..0x2fe33ec` |
| Cliff mandatory locator/config | `0x2fc10f0..0x2fc12d9` |
| Cliff command registration and wrappers | `0x2faabb1..0x2faad46`, `0x2ff14a0..0x2ff1637` |
| Cliff battle point and camp resolution | `0x2fe25f0..0x2fe267e`, `0x2fefa30..0x2fefb6d` |
| Warrior enum | `0x4c0e698`, table `0x3db7cf0`, five entries of `0x28` bytes |
| Reinforcement resource selection and insertion | `0x2b2dfeb..0x2b2e07c`, `0x2b2e28b..0x2b2e326` |

Fresh analysis established the native setup differences, position copies, phase-global behavior, Cliff command
semantics and warrior resource-selection route. It did not extract the serialized mission/AI graphs or prove an
arena-free human encounter. Unknowns to resolve are:

- Human arena scene/file UUIDs, exact spawning graph nodes and initial activation predicates.
- Concrete soldier unit/config/variation resources present on an ordinary save outside battlefields.
- Complete body-stream lifetime/teardown requirements and whether retention avoids all dependent-resource nulls.
- Higgs's phase-to-combat-style mapping and behavior with rebased or absent markers/facts/sequences.
- Warrior combat without Cliff/camp orders, and Cliff combat without battlefield navigation/transition scripts.
- Live health, phase and escape behavior of new actors, and successful cleanup through unload and pool reuse.

No builds, tests of runtime code, client launches or live calls were performed for this document. Proposed probes
are future work; existing replay observations are attributed to the research record, not repeated here.
