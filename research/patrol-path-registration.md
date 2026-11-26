# Patrol path registration and runtime routes

Engineering reference for contributors investigating how the game registers patrol paths, how MULE and soldier AI follow
them, and how OpenStrand can register and remove its own runtime patrol paths for job traps.
Status: **In development**, 2026-11-26. Static research (2026-11-25); the mod code built on it
([mod/patrolpath.h](../mod/patrolpath.h), lab-only) has not run in a game. This repository contains no game files.

Target: DEATH STRANDING DIRECTOR'S CUT (PC), Steam build 13300582, `ds.exe` SHA-256
`9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`.
Addresses are RVAs; add the loaded image base (preferred `0x140000000`). Checked again in `ds.exe` on 2026-11-26
for the mod code: the 14 prologues and 7 type and vtable pointers `patrolpath.h` pins; `0x2baa3f0` (unclaim) does not
read its actor id argument and drops the path's whole claim entry by UUID; the `MsgDSSetPatrolPath` handler
`0x2ae7350` writes only the actor's own fields (`+0x348`, `+0xf08..+0xf12`) while the actor is not realized.
Related context: [gap 6 in boss and trap options](../docs/design/boss-trap-options.md#gap-list-in-build-order),
[open-world spawners](../mod/game_offsets.md#open-world-spawners-the-calls-the-lab-commands-make-static-2026-11-23-unverified-live)
and [MULEs and Demens without a camp](../mod/game_offsets.md#mules-and-demens-without-a-camp).

- [World object registry and path layout](#world-object-registry-and-path-layout)
- [When registration and removal run](#when-registration-and-removal-run)
- [Creating and unregistering a mod-owned path](#creating-and-unregistering-a-mod-owned-path)
- [How MULE and soldier AI follow and switch paths](#how-mule-and-soldier-ai-follow-and-switch-paths)
- [Live probe plan](#live-probe-plan)
- [Unknowns](#unknowns)

## World object registry and path layout

### Registry structure and add/remove functions

The world object registry is the `0xa0`-byte object `W = *(image+0x578c120)` (vtable `0x3bae880`). The world startup
factory `0x1a8ef70` (called at `0x262c33f`) allocates `W` through `0x1a0d9d0(0xa0)` and constructs it with `0x1a8bd80`.
World teardown destroys `W` via `vt[+0x00] = 0x1a8d490` (`0x1a8c930`) and clears `image+0x578c120` at `0x26285ad`.

| Field on `W` | Type | Purpose |
|---|---|---|
| `+0x08` | `CRITICAL_SECTION` | Registry lock (`0x3b3a578`, `0x3b3a588`, `0x3b3a570`) |
| `+0x30` | `int32_t` | Defer depth; non-zero queues adds/removes instead of mutating buckets |
| `+0x38/+0x40` | `Array<PendingEntry>` | Deferred adds (`0x10`-byte `{ObjectManager*, RTTIRefObject*}`) |
| `+0x48/+0x50` | `Array<PendingEntry>` | Deferred removes |
| `+0x58/+0x60` | `Array<ObjectManager*>` | All managers, ending with the fallback `RTTIRefObject` manager (`0x1a8bd10`) |
| `+0x78` | Hash map | `const RTTI* -> ObjectManager*` (exact manager cache) |
| `+0x88` | Hash map | `const RTTI* -> Array<ObjectManager*>*` (managers holding type `T` or subclasses) |
| `+0x98` | `bool` | Teardown in progress |

`W+0x88` is populated lazily on first registration of a type and queried by `0x1a8fab0`, `0x1a8f740` and `0x1a8e470`.
Each `ObjectManager` (`G`, RTTI `0x486bf90`, vtable `0x3bae7f8`) holds:

| Field on `G` | Type | Purpose |
|---|---|---|
| `+0x20` | `CRITICAL_SECTION` | Manager lock |
| `+0x48` | `const RTTI*` | Managed base type (`0x45969f0` `RTTIRefObject` for `DSPatrolPath`) |
| `+0x50` | `int32_t` | Generation counter incremented on every add or remove |
| `+0x58/+0x60` | `Array<TypeBucket>` | Hash-sorted `0x20`-byte buckets `{u32 hash, u32 pad, RTTI*, i32 count, i32 cap, RTTIRefObject**}` |

`DSPatrolPath` has no dedicated `ObjectManager` subclass; it lands in the fallback `RTTIRefObject` manager created by
`0x1a8bd10`.

| Operation | RVA | Behavior |
|---|---|---|
| Thread-safe add | `0x1a8d7b0(W, obj, activate)` | Locks `W+0x08`, calls `W->vt[+0x10] = 0x1a8dcd0`, unlocks |
| Internal add | `0x1a8dcd0(W, obj, activate)` | Resolves `G` via `0x1a90880(W, obj->GetRTTI())`; calls `G->vt[+0x70]` or queues in `W+0x38` |
| Type registration | `0x1a94820(W, rtti)` | On `W+0x78` miss, walks bases (`0x19f2f10`), finds `G`, inserts into `W+0x78` and `W+0x88` |
| Manager add | `0x1a8d5a0(G, obj)` | Locks `G+0x20`, finds/adds bucket (`0x1a99a30`), appends (`0x1904030`), `lock xadd [obj+0x18], 1` (`0x1a8d766`) |
| Thread-safe remove | `0x1a95430(W, obj, deactivate)` | Null-checks `obj`, locks `W+0x08`, calls `W->vt[+0x18] = 0x1a955f0`, unlocks |
| Internal remove | `0x1a955f0(W, obj, deactivate)` | Deactivates if requested, drops pending add or calls `G->vt[+0x78]` |
| Manager remove | `0x1a952b0(G, obj)` | Locks `G+0x20`, removes `obj` (`0x1904230`), frees empty bucket (`0x19d5870`), calls `0x19f5e50(obj)` (`0x1a953e6`) |
| Contains check | `0x1a91c50(W, obj)` | Locks `W+0x08`, calls `W->vt[+0x20] = 0x1a91cc0` -> `0x1a91bc0` |

When `activate == 1` (or `deactivate == 1`) and `obj` derives from `CoreObject` (`0x486b340`), `0x1a8dcd0` calls
`obj->vt[+0x58](obj, W)` (`0x1a89090`) and `0x1a955f0` calls `obj->vt[+0x60](obj, W)` (`0x1a890e0`). Both call
`obj->vt[+0x48]()`, which on `DSPatrolPath` is `0x18f5a20` (`xor eax, eax; ret`), a no-op.

### `DSPatrolPath` class and layout

- **RTTI**: `DSPatrolPath` at `0x4c1aa30`, size `0xf0`, alignment 16.
- **Bases**: `ParentWorldNode` (`0x4a81ce0`) -> `WorldNode` (`0x4a81c20`) -> `CoreObject` (`0x486b340`) ->
  `RTTIRefObject` (`0x45969f0`) -> `RTTIObject` (`0x4596930`) at `+0x00`; `IObjectActivationSet` (`0x4a76d40`) at
  `+0x60`; `DSWorldNodeEditableController` (`0x4c1cdd0`) at `+0x70`.
- **Vtables**: `+0x00 = 0x3dc4550` (`vt[+0x00] = 0x2b80850` GetRTTI, `vt[+0x08] = 0x2b77150` deleting dtor),
  `+0x60 = 0x3dc4630`, `+0x70 = 0x3dc4658`.
- **Constructor / destructor**: `0x2b6d600` -> `0x2b75360` / `0x2b75f90` (deleting dtor `0x2b77150` runs `0x2b75f90`
  then `0x19d5870`).

| Offset | Type | Field | Notes |
|---|---|---|---|
| `+0x08` | `GGUUID` (16 B) | `ObjectUUID` | Matched by `Reinforce` (`0x2b2ddc0..0x2b2ddd1`) and `DSPatrolPathManager` |
| `+0x18` | `uint32_t` | Refcount | Low 22 bits; atomic `lock xadd`; `0x19f5e50` releases |
| `+0x20` | `WorldTransform` | `Orientation` | `+0x20` `WorldPosition` (3 x `double`), `+0x38` `RotMatrix` (9 x `float`, identity `0x4591d70`), `+0x5c` flags (`0x08000000`) |
| `+0x68` | `bool` | `ChildTransformsRelative` | Initialized to `1` |
| `+0x78` | `uint8_t` | Controller flag | Initialized to `1` by `DSWorldNodeEditableController` |
| `+0x80` | `Array<Ref<DSPatrolPathNodeBase>>` | `Nodes` | `+0x80` `int32_t` count, `+0x84` `int32_t` cap, `+0x88` `DSPatrolPathNodeBase**` |
| `+0x90` | `Array<Ref<DSPatrolPathLookat>>` | `LookAtTargets` | Optional look-at targets |
| `+0xa0` | `uint8_t` | `PathType` | `EDSPatrolPathType` (`0x4c18e90`): `0`=None, `1`=Mule, `2`=MuleVehicle, `3`=Warrior, `4`=Cliff |
| `+0xa1` | `bool` | `IsBackAndForth` | `0` = loop, `1` = ping-pong back and forth |
| `+0xa8` | `uint64_t` | Tag / sentinel | Initialized to `0xe5cd8afb` in `0x2b75360`, zeroed in `0x2b75f90` |
| `+0xb0` | `GGUUID` (16 B) | `OriginalUUID` | Source asset UUID; zeroed in ctor |
| `+0xc0` | `Array<Ref<DSPatrolPathLocator>>` | `Locators` | Optional linked locators |
| `+0xd0` | `UUIDRef` (24 B) | `VehicleLocator` | `UUIDRef<VehicleGameActorLocator>`; zeroed in ctor |

### Patrol path node classes and layout

`DSPatrolPathNodeBase` (`0x4c1ae40`, abstract, size `0xc0`) derives from `ParentWorldNodeOverridable` (`0x4c65c60`) at
`+0x00` and `DSWorldNodeEditableController` (`0x4c1cdd0`) at `+0x80`.

| Offset | Type | Field | Notes |
|---|---|---|---|
| `+0x08` | `GGUUID` (16 B) | `ObjectUUID` | Node UUID |
| `+0x18` | `uint32_t` | Refcount | Atomic refcount (`0x19f5e50` releases) |
| `+0x20` | `WorldTransform` | `Orientation` | `+0x20` 3 x `double` world position, `+0x38` 9 x `float` `RotMatrix` |
| `+0x68` | `bool` | `ChildTransformsRelative` | Initialized to `1` |
| `+0x70` | `Ref<WorldNode>` | `Overrider` | Optional override node; null by default |
| `+0x90` | `uint8_t` | `MoveTypeToThisNode` | `EDSPatrolMoveType` (`0x4c18e50`): `0`=Walk, `1`=Run, `2`=WalkLookAround, `3`=Sprint, `4`=AlertWalkLookAround, `5`=FireWalk, `6`=AutoRunWalk, `7`=FireWalkLookAround |
| `+0x91` | `bool` | `SquatStop` | Crouch on arrival |
| `+0x92` | `bool` | `CanMoveToThisNodeDirectly` | Initialized to `1` |
| `+0x94` | `float` | `StopHeading` | Yaw in radians when `UseStopHeading` is set |
| `+0x98` | `bool` | `UseStopHeading` | Turn to `StopHeading` on stop |
| `+0x99` | `bool` | `StopPrecisely` | Selects `!ds_patrol_walk_precise` |
| `+0x9b` | `uint8_t` | `CoverType` | `EDSPatrolPathCoverType` (`0x4c19558`): `0`=None, `1`=CoverLeft, `2`=CoverRight, `3`=StandCoverLeft, `4`=StandCoverRight, `5`=CoverUnderFire |
| `+0xa0` | `uint64_t` | Tag / sentinel | Initialized to `0xe5cd8afb` |
| `+0xa8` | `GGUUID` (16 B) | `OriginalUUID` | Source asset UUID |

Concrete node subclasses:

- **`DSPatrolPathNode`** (`0x4c1c7d0`, size `0xe0`, align 16, ctor `0x2b6d290` -> `0x2b75620`, dtor `0x2b6d320` ->
  `0x2b760d0`, deleting dtor `0x2b77340`, vtables `+0x00 = 0x3dc41d8`, `+0x60 = 0x3dc42c0`, `+0x80 = 0x3dc42e8`):
  - `+0xc0`: `Array<Ref<DSPatrolPathNodeAction>> Actions` (wait, turn, look-at and gesture actions at this node).
  - `+0xd0`: `Ref<DSPatrolPathNodeActionList> ExternalActionList`.
- **`DSPatrolPathNodeAction`** (`0x4c1ad80`, size `0x58`): `+0x20` `PathType`, `+0x22` `ActionIndexWithMask`, `+0x24`
  `float Time` (wait duration in seconds), `+0x28` `float TurnAngle`, `+0x2c` `bool ShouldTurn`, `+0x30`
  `Ref<DSPatrolPathLookat> LookAtTarget`, `+0x48` `Array<int> GeneralPurpose1`.
- **`DSPatrolPathPOINode`** (`0x4c1c890`, size `0xe0`, ctor `0x2b6d400`): `+0xc0` `Array<UUIDRef<DSPatrolPath>> Paths`
  (branch links to sub-paths), `+0xd0` `float UseChance`.
- **`DSPatrolPathFormationNode`** (`0x4c1c950`, size `0xf0`, derives from `DSPatrolPathNode`): `+0xe0`
  `EDSPatrolFormationType FormationType` (`0..4`).
- **`DSPatrolPathGroup`** (`0x4c21760`): optional grouping wrapper accepted alongside `DSPatrolPath` by
  `DSPatrolComponent` route binding (`0x2b81840`).

### Memory ownership

The game allocates `DSPatrolPath`, its nodes and its dynamic arrays on the game heap (`0x19d5650` / `0x1a0d9d0`,
reallocated with `0x19d5770`, freed with `0x19d5870`; `RTTI::CreateInstance` `0x19f12f0` uses `0x19d5650`). Lifetime is
reference-counted at `+0x18`:

1. A streamed `.core` file's `ObjectCollection` holds one reference to each deserialized `DSPatrolPath`.
2. `ObjectManager::AddObject` (`0x1a8d5a0`) increments `path+0x18` by 1.
3. `DSPatrolPath` owns one reference to each element in `Nodes` (`+0x80`), `LookAtTargets` (`+0x90`) and `Locators`
   (`+0xc0`). Its destructor `0x2b75f90` calls `0x19f5e50` on every element and `0x19d5870` on each array buffer.
4. `ObjectManager::RemoveObject` (`0x1a952b0`) decrements `path+0x18` through `0x19f5e50`. When the count reaches 0,
   `0x19f5e50` invokes `vt[+0x08](obj, 1)` (`0x2b77150`), running `0x2b75f90` and `0x19d5870(obj)`.

## When registration and removal run

Patrol paths are registered and removed by world streaming, not by HTN tasks or spawn-resource loading:

1. `ObjectActivationManagerGame` (RTTI `0x4e801f0`, vtable `0x3f22678`, ctor `0x366c4a0` -> `0x1dd9250`) registers as a
   streaming delegate.
2. When a streamed area or scene finishes loading, the streaming manager invokes `delegate->vt[+0x10]` (`0x1de6446`,
   `0x1de71cb`), landing in `0x366aeb0` -> `0x1de16b0`.
3. `0x1de16b0` iterates every type group in the loaded `ObjectCollection`, evaluates `delegate->vt[+0x40] = 0x366c330`
   (which rejects `WorldEncounter`, `SpawnpointBase`, `AIAtmosphereBox` and `AnnotationInstance`, then tail-calls
   `0x1ddab90` requiring `CoreObject` `0x486b340` and rejecting physics, prefab, sound-zone and particle instances), and
   calls `0x1a8d7b0(*(image+0x578c120), obj, 1)` for every passing object. `DSPatrolPath` passes because it derives from
   `CoreObject` and is not excluded.
4. When a streamed area or scene unloads, the streaming manager invokes `delegate->vt[+0x18]` (`0x1de475d`, `0x1de721b`),
   landing in `0x366b540` -> `0x1de1eb0`, which runs the same `vt[+0x40]` filter and calls
   `0x1a95430(*(image+0x578c120), obj, 1)` (`0x1de24c0`).

Although streaming is the game's normal trigger, `0x1a8d7b0` and `0x1a95430` are general thread-safe registry methods and
do not depend on streaming state.

## Creating and unregistering a mod-owned path

Static analysis shows no structural barrier to allocating, registering and later unregistering a mod-owned
`DSPatrolPath` on the game thread while a world is loaded (`W != NULL` and `*(uint8_t*)(W+0x98) == 0`).

### Construction and registration steps

1. **Allocate with the game allocator**: allocate `0xf0` bytes for `DSPatrolPath` and `0xe0` bytes per `DSPatrolPathNode`
   via `0x19d5650` (never CRT `malloc` or `new`, because `0x2b77150` and `0x2b77340` free with `0x19d5870`).
2. **Construct natively**: call `0x2b75360(path)` and `0x2b6d290(node)` (which initializes vtables, identity `RotMatrix`,
   `ChildTransformsRelative = 1`, `CanMoveToThisNodeDirectly = 1`, `0xe5cd8afb` tags and empty arrays).
3. **Set initial refcounts**: set `*(uint32_t*)(path+0x18) = 1` (the mod's owning ref) and `*(uint32_t*)(node+0x18) = 1`
   (the path's owning ref in `Nodes`).
4. **Populate required fields**:
   - `path+0x08` (`ObjectUUID`): a unique, non-zero 16-byte UUID (distinct from loaded paths and from any active
     `ReinforceRoutes` entry in `0x7bf1080`).
   - `path+0x20` (`Orientation`): first node's world position (3 x `double`) and identity `RotMatrix`.
   - `path+0xa0` (`PathType`): `1` (`Mule`) for MULE/Demens, `3` (`Warrior`) for soldiers.
   - `path+0xa1` (`IsBackAndForth`): `0` for a closed loop, `1` for ping-pong.
   - For each node: unique non-zero `node+0x08` (`ObjectUUID`), finite world coordinates at `node+0x20` (3 x `double`),
     `MoveTypeToThisNode` at `node+0x90` (for example `0` = Walk or `1` = Run), `StopPrecisely` at `node+0x99`.
   - Allocate the `Nodes` pointer buffer (`8 * N` bytes) via `0x19d5650`, store the node pointers, and write `count = N`
     at `path+0x80`, `cap = N` at `path+0x84`, buffer pointer at `path+0x88`. (`N >= 2` is required by `Reinforce`
     `0x2b2dce0` and by route traversal.)
5. **Register in `W`**: call `0x1a8d7b0(W, path, 1)`. `ObjectManager::AddObject` bumps `path+0x18` from `1` to `2`. The
   path is immediately discoverable by `0x1a8fab0` (used by `Reinforce` and by `DSPatrolPathManager`).
6. **Refresh manager cache (optional)**: `DSPatrolPathManager` (`*(image+0x7bf3538)`) refreshes its `+0xa8` cache
   periodically; calling `0x2bc7280(1)` (`sExportedUpdatePatrolPathCache`) makes the new path visible to manager
   queries immediately.

### External references and crash risks

Four systems can hold references or pointers to a registered `DSPatrolPath`:

| Holder | Location | Ownership | Risk if freed while held |
|---|---|---|---|
| World registry `W` | `ObjectManager` bucket (`G+0x58`) | Refcounted (`+0x18`) | Released cleanly by `0x1a95430` |
| `DSPatrolPathManager` cache | `*(0x7bf3538)+0xa8` | **Raw `DSPatrolPath*`** | Use-after-free until next cache refresh |
| `DSMuleGameActor` | `actor+0x348` | **Raw `DSPatrolPath*`** | Use-after-free on realization, derealization or query |
| `DSPatrolComponent` | `comp+0x70->+0x08/+0x10`, `comp+0x78->+0x08/+0x10` | **Raw `DSPatrolPath*`** | Use-after-free on every patrol tick or HTN task |

Two additional tables store the path's 16-byte **`ObjectUUID` by value** (no raw pointer):
`DSPatrolPathManager+0x78` (claimed actor IDs per path UUID, managed by `0x2bbb780` and `0x2baa3f0`) and
`ReinforceRoutes` (`0x7bf1080`). Neither dangles a pointer, but reusing a UUID collides with stale entries.

Concrete crash modes if done wrong:

1. **Unregistering while an actor still references the path**: because `actor+0x348` and `comp+0x70/+0x78` hold raw
   pointers, dropping the final ref frees the `DSPatrolPath` while the actor's next patrol tick or LOD transition
   dereferences it.
2. **Stale `DSPatrolPathManager+0xa8` cache**: `0x2bc7280` fills `+0xa8` with raw pointers from `0x1a8fab0`, and
   `0x2bc70f0` (`sExportedClearPatrolPathCache`) resets array counts via `0x19041c0` without refcounting. Freeing a path
   without clearing `+0xa8` leaves a dangling pointer until the next periodic refresh.
3. **Wrong allocator**: allocating the path, any node, or the `Nodes` array outside `0x19d5650` corrupts the game heap
   when `0x2b75f90` / `0x2b77150` calls `0x19d5870`.
4. **Calling internal manager methods or running off-thread**: bypassing `0x1a8d7b0` / `0x1a95430` skips the `W+0x08`
   lock and `W+0x30` defer queue; calling off the game thread races with actor realization and `DSPatrolPathManager`.
5. **Holding a handle across world reload / game over**: world teardown (`0x1a8c930` -> `G->vt[+0x68] = 0x1a8e930`)
   releases every registered object from the old `W`. The mod must track the owning `W` pointer (as in
   [mod/spawnreg.h](../mod/spawnreg.h)), drop its reference before teardown when possible, and discard stale pointers on
   world change instead of calling `0x1a95430` on a new `W`.

### Safe unregistration sequence

On the game thread, when a job ends:

1. For every spawned actor assigned to the path, send `MsgDSSetPatrolPath(NULL)` via `0x22fb870` (or release/remove the
   actor first), and if the mod claimed occupancy via `0x2bbb780`, release it via `0x2baa3f0(*(0x7bf3538), &actorId, path)`.
2. Call `0x1a95430(W, path, 1)` to remove `path` from `W` (decrements `path+0x18` from `2` to `1`).
3. Call `0x2bc70f0()` (`sExportedClearPatrolPathCache`) so `*(0x7bf3538)+0xa8` cannot retain a raw pointer to `path`.
4. Call `0x19f5e50(path)` to drop the mod's final reference (`path+0x18` goes `1 -> 0`, running `0x2b75f90`, releasing
   every node in `Nodes`, and freeing the node array and `path` via `0x19d5870`).

## How MULE and soldier AI follow and switch paths

### Components and stored handles

Patrol traversal uses `DSPatrolComponent` (`0x4c1d300`, size `0xf8`, vtable `0x3dc47b0`, ctor `0x2b75250`). Both
`DSWarriorPatrolComponent` (`0x4c1d510`, size `0x1e8`) and `DSCliffPatrolComponent` (`0x4caf7e0`, size `0x180`) inherit
from `DSPatrolComponent` at offset `+0x00`, so `0x22b2a60(entity+0x90, 0x4c1d300)` finds the patrol component on MULEs,
Demens and soldiers alike.

- **`DSMuleGameActor`**: stores the raw `DSPatrolPath*` at `actor+0x348` and LOD-off progress (node index and route
  counters) at `actor+0xef8..+0xf12`. On actor realization (`0x2ac0ce7..0x2ac0d2a`), the actor copies `actor+0x348` and
  saved indices into `DSPatrolComponent` via `0x2b81930`; on derealization (`0x2ade1fb..0x2ade251`), it saves current
  progress back to `actor+0xef8..+0xf12`.
- **`DSPatrolComponent`**:
  - `+0x70`: primary `0x30`-byte route-state struct (vtable `0x3c1bff0`): `+0x08` raw `DSPatrolPath*` (or
    `DSPatrolPathGroup*`), `+0x10` active raw `DSPatrolPath*`, `+0x18` current node index, `+0x1c` previous/next node
    index, `+0x20` step index, `+0x24` group sub-index, `+0x28` sub-path index, `+0x2c` direction/flag.
  - `+0x78`: secondary/POI `0x30`-byte route-state struct (active when `comp+0x95 != 0`).
  - `+0x80`: active `DSPatrolPathNodeAction*`.
  - `+0x94`: `bool` route-update flag; set to `1` by `SetPatrolPath` (`0x2b81930` at `0x2b819cf`) so the HTN planner
    notices a new route, and cleared by `!ds_patrol_clear_route_update_flag`.
  - `+0x95`: `bool` POI mode flag.
  - `MsgEntityInit` (`0x2b9f4e0` -> `0x2b87940`) binds `AnimationManager` (`0x4b10760`) at `+0xa8` for `Turn`,
    `Turn_Angle` and `Gesture`. `MsgAIWriteFacts` (`0x2b9f4c0` -> `0x2b8cf50`) writes `injured_gesture` when the active
    node action matches. `MsgPrepareForRemoval` (`0x2b9f520` -> `0x2b8a690`) deletes `+0x70` and `+0x78`.

### HTN tasks driving patrol

Patrol movement and node progression run inside two HTN primitive task classes:

- **`DSAIHTNPrimitiveTaskPatrol`** (`0x4c94630`, vtable `0x3e1b3a8`, symbol table `0x2f104c0`, execute `0x2f07f90`):
  implements `!ds_patrol_init` (`0x7bfbb20`), `!ds_patrol_update_node` (`0x7bfbb28`), `!ds_patrol_reset_route`
  (`0x7bfbb30`), `!ds_patrol_unset_route` (`0x7bfbb38`), `!ds_patrol_find_start_node` (`0x7bfbb40`),
  `!ds_patrol_set_next_node` (`0x7bfbb48`), `!ds_patrol_clear_route_update_flag` (`0x7bfbb50`),
  `!ds_patrol_toggle_poi_mode`, `!ds_patrol_update_node_action` and `!ds_patrol_run_action` (`0x7bfbb68`).
- **`DSAIHTNPrimitiveTaskWalkSegment`** (`0x4c93e00`, vtable `0x3e1b028`, symbol table `0x2f107a0`): implements
  `!ds_patrol_walk` (`0x7bfb700`) and `!ds_patrol_walk_precise` (`0x7bfb708`).

When `!ds_patrol_init` executes (`0x2f08052..0x2f0821e`), it reads the target `DSPatrolPath*` argument, optionally claims
it in `DSPatrolPathManager` via `0x2bbb780` and sends `MsgDSSetPatrolPath` to the actor, then calls
`DSPatrolComponent::SetPatrolPath` (`0x2b81930`). `!ds_patrol_update_node` (`0x2f08235..0x2f0828b`) advances the active
route state (`comp+0x70` or `comp+0x78`) via `0x2b99680`.

### Switching an already-spawned AI to a new path

Yes. The game has a dedicated message and script helper for assigning or replacing an actor's patrol path at runtime:

- **Message**: `MsgDSSetPatrolPath` (RTTI `0x4c61c10`, size `0x18`, vtable `0x3dba040`, ctor `0x2d9c030`):
  - `+0x00`: vtable `image+0x3dba040`
  - `+0x08`: `0` (base `Message` state)
  - `+0x10`: `DSPatrolPath*` (or `NULL` to clear)
- **Dispatch**: `0x22fb870(*(image+0x7bbb8c0), actorId, &msg, 1)` (identical to `DSPatrolPathManager::sExportedConnectSingleNPCWithPatrolPath`
  at `0x2bc7160..0x2bc720a` and `!ds_patrol_init` at `0x2f081a1..0x2f081eb`).
- **Handler**: `0x2ae7350` on `DSMuleGameActor` overwrites `actor+0x348`, resets cached progress indices, and if the actor
  is currently realized (`*(int32_t*)(actor+0x24) == 2`), immediately calls `DSPatrolComponent::SetPatrolPath`
  (`0x2b81930`, setting `comp+0x94 = 1`) for non-null paths or `DSPatrolComponent::UnsetPatrolPath` (`0x2b93240`) for
  `NULL`.
- **Readback**: `MsgDSGetPatrolPath` (handler `0x2ae71c0`) returns `actor+0x348`.
- **Reinforce interaction**: `Reinforce` (`0x2b2dce0`) spawns soldiers along a registered `DSPatrolPath` matched by
  `ObjectUUID`, without borrowing or mutating an existing world path once a mod-owned path is registered. Its cleanup
  path (`0x2b2cafd..0x2b2cb60`) already uses `MsgDSSetPatrolPath(NULL)` to detach actors.

## Live probe plan

Add a small, self-contained set of lab commands (routed on the game thread like existing spawner probes in
[mod/spawners.cpp](../mod/spawners.cpp)) and run them in sequence while logging process state:

1. **Read-only baseline (`patrol_probe_dump`)**:
   - Read `W = *(image+0x578c120)`, `W+0x30`, `W+0x98`, the `DSPatrolPath` (`0x4c1aa30`) count returned by `0x1a8fab0`,
     and `DSPatrolPathManager` (`*(image+0x7bf3538)`) cache count at `+0xa8`.
   - For the nearest loaded `DSPatrolPath`, log `ObjectUUID`, `refcount` (`+0x18`), `PathType` (`+0xa0`),
     `IsBackAndForth` (`+0xa1`), `Nodes.count` (`+0x80`), and node 0's `WorldPosition` (`+0x20`), `MoveTypeToThisNode`
     (`+0x90`) and `refcount` (`+0x18`).
   - Pass criteria: counts and coordinates match the existing `patrols` probe; `refcount >= 2` on streamed paths.
2. **Create, register, query and unregister (`patrol_probe_reg <dx> <dy> <type>`)**:
   - Allocate a 4-node square `DSPatrolPath` near the player using `0x19d5650` + `0x2b75360` + `0x2b6d290` with a
     distinct non-zero UUID and `PathType = <type>` (`1` or `3`).
   - Call `0x1a8d7b0(W, path, 1)` and `0x2bc7280(1)`.
   - Assert `0x1a91c50(W, path) == 1`, `path+0x18 == 2`, `0x1a8fab0` count increased by 1, and `*(0x7bf3538)+0xa8`
     contains `path`.
   - Wait 5 s on the game thread (confirm no crash on manager tick), then run the safe unregistration sequence
     (`0x1a95430(W, path, 1)` -> `0x2bc70f0()` -> `0x19f5e50(path)`).
   - Assert `0x1a91c50(W, path) == 0`, `0x1a8fab0` count returns to baseline, and no crash over 10 s.
3. **Soldier spawn on mod-owned path (`patrol_probe_warrior`)**:
   - Create and register a mod-owned `PathType = 3` (`Warrior`) path with 4 nodes 15 m apart around a clear spot near
     the player.
   - Call `Reinforce` (`0x2b2dce0`) directly with that path's `ObjectUUID` (without borrowing or mutating any world
     path).
   - Poll `actor+0x348`, `comp+0x70->+0x08`, `comp+0x70->+0x18` (node index) and actor position for 30 s.
   - Pass criteria: soldier spawns at node 0 without touching any loaded world path; observe whether `actor+0x348` is set
     automatically and whether the soldier walks nodes `0 -> 1 -> 2 -> 3`.
4. **Runtime path switch on MULE and soldier (`patrol_probe_switch <actor_id>`)**:
   - Spawn a camp-less MULE (via existing `muleat`) and a soldier, log initial `actor+0x348` and `comp+0x70->+0x08`.
   - Send `MsgDSSetPatrolPath(pathA)` via `0x22fb870` (and test with and without `0x2bbb780` manager claim).
   - Assert `actor+0x348 == pathA`, `comp+0x70->+0x08 == pathA`, `comp+0x94` rises then clears, and watch node index
     `comp+0x70->+0x18` and world position for 20 s.
   - Send `MsgDSSetPatrolPath(pathB)` (a second mod-owned path 25 m away) and verify the actor redirects to `pathB`.
5. **Teardown and negative checks (`patrol_probe_cleanup`)**:
   - Send `MsgDSSetPatrolPath(NULL)` to each test actor, confirm `actor+0x348 == NULL` and `comp+0x70->+0x08 == NULL`,
     release the actors, unregister both paths (`0x1a95430` -> `0x2bc70f0` -> `0x19f5e50`), and run a quick-load / area
     transition to verify zero crashes on world teardown.

## Unknowns

- **Camp-less HTN entry**: whether a camp-less MULE (`muleat`) or open-world soldier (`warriorat`) enters the
  `DSAIHTNPrimitiveTaskPatrol` HTN branch purely from receiving `MsgDSSetPatrolPath(path)` (and `0x2bbb780`), or whether
  its HTN domain also requires a camp/order blackboard fact or AI state transition.
- **`DSPatrolPath+0xa8` and `DSPatrolPathNodeBase+0xa0` (`0xe5cd8afb`)**: constructed to a fixed constant and cleared in
  the destructor; its exact semantic meaning (such as an editor/runtime tag) is unknown.
- **Minimum node/action fields in live HTN**: whether empty `Actions` (`node+0xc0`), null `ExternalActionList`
  (`node+0xd0`) and null `Overrider` (`node+0x70`) satisfy every branch of `!ds_patrol_update_node_action` and
  `!ds_patrol_walk` without warnings or stalls.
- **Navmesh / terrain projection**: whether `DSPatrolPathNode` positions slightly above or below terrain are projected
  onto the navmesh automatically by `DSAIHTNPrimitiveTaskWalkSegment`, or require exact ground height.
- **Additional indirect caches**: all `.text` references to `DSPatrolPath` RTTI (`0x4c1aa30`) were enumerated, showing
  `W`, `DSPatrolPathManager`, `DSMuleGameActor`, `DSPatrolComponent` and `Reinforce`; whether any mission script holds
  a raw `DSPatrolPath*` fetched from `DSPatrolPathManager` across frames is unknown.
