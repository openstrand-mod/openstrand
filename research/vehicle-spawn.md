# OpenStrand: vehicle actors without bodies

> **Research record as of 2026-11-23.** Written on that date; the text below is not rewritten.
>
> **Since then.** The problem described here is solved. After the vehicle body integration the debug truck and bike spawn with bodies
> (the body creator `0x2f68b70` and LOD promotion `0x22f6e90` return with LOD 2 and the entity linked) and a spawned
> vehicle was driven, live on 2026-11-23: see [the live record](../docs/verification/tools.md#debug-menu) and
> [Vehicle body promotion](../mod/game_offsets.md#vehicle-body-promotion). The "no complete ABI" statement below is
> superseded: `0x2f68b70` takes the actor in `RCX` and nothing else. Persistence and save independence of spawned
> vehicles are still unverified.

Static source/notes review, 2026-11-23.
Target: Steam Director's Cut build **13300582**, `ds.exe` SHA-256
`9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`.
Addresses are **RVAs**, added to the loaded image base; member offsets are relative to the named object.
No executable disassembly, native calls, builds or game runs were performed for this review.
**Recorded** = earlier live evidence; **static** = source or prior instruction-level notes;
**candidate** = inference requiring verification; **unknown** = the repository does not establish it.

## Finding and most direct route

**Recorded:** `vehicles.truck` / `vehicles.bike` add a live actor at the requested position,
but no body appears. The current debug observer requires a new actor **and** a typed entity;
its 20 s timeout reports the body-less actor's LOD, flags and id. Increasing a timeout or
accepting the actor alone cannot establish success. [S1, S2]

**Best actor-preserving candidate:** make the existing actor pass the game's normal
LOD/entity-creation transition, whose vehicle-specific construction lead is **`0x2f68b70`**.
The notes identify a unit virtual `+0xc0` creation call there and a later store at
`0x2f6905a` linking `entity+0x8a8 = actor`, with `entity+0x898 = actor+0xb0`. [S3]
This is the strongest lead for a real vehicle attached to this actor, rather than a second display.
**No complete LOD-up function ABI, receiver/argument list for `0x2f68b70`, or proven
one-call fix is recorded. Do not turn that RVA into a guessed `void(actor*)` call.**

The next static step is to follow callers of `0x2f68b70`, decode both unit `+0xc0`
implementations and the LOD transition around base update `0x22f9300`, then reproduce
the native caller's arguments/state once. This review locates that boundary; it does
not establish the missing scheduler predicate or a usable force-LOD API.

## What the current command actually supplies

`commands.cpp` parses world coordinates; `mod.cpp::debugApply` chooses kind 2 truck / 1 bike,
copies porter rotation, creates a `ydebug-...` id and invokes `parked::nativeApi().spawn`.
The menu default is 8 m ahead and 1 m up; explicit commands use game axes x/y horizontal, z up.
The debug limit is four requests per world, without automatic retries. [S1, S2]

The native wrapper selects `manager = *(base+0x7bfecc0)`, then
`unit = *(manager+0x28+8*type)`, where native **type 2 truck / 3 bike** differs from mod kind.
It checks the unit class and non-null `unit+0x80`; it does **not** resolve or test
readiness of `DefaultSpecificData`/`EntityResource`. It calls `0x2f654e0(unit,&request)`:

| Request field | Value supplied by the mod |
|---|---|
| `+0x00..+0x3b` | 3 doubles position, 9 floats rotation |
| `+0x40` | engine id string, constructed/freed through `0x190aa00` / `0x190ad20` |
| `+0x48`, `+0x50` | null parking controller, zero user handle |
| `+0x54` | paint word, filtered by `ride::paint` |
| `+0x58..+0x5f` | zero stored state |
| `+0x60` | `0xc0a | (variant<<4)`; ordinary debug look is variant 0 |

`0x2f654e0` returns no acceptance result. Wrapper `true` means it called the function.
Its four-entry queue is at `unit+0x240`, count `+0x3f8`, lock `+0x3e0`.
It can reject story states, unsupported variants and online requests in MULE areas. [S3]
The recorded new actor establishes progress past request submission, not body construction.

Unit update `0x2f98520` calls queue processor `0x2f98f40`, then base `0x22f9300`.
The processor selects a free actor (`+0x20==0`, `+0x19e` bit 3 clear), or recycles one
through `0x2f7db10` / `0x2f69a70`; transfers source/variant/paint; calls actor virtual
`+0xb8` and unit virtual `+0x100`; then assigns id, user, parking and request flags. [S3]
These operations are not documented as a synchronous guarantee of LOD 2.

`copies()` further requires source mask `0x1800 == 0x1000` and a nonempty id starting `y`.
Recorded debug vehicles were not found by that route; the unit-wide observer avoids it.
Actual timeout flag/id values are not supplied here: whether source/id initialization is
also wrong is **unknown**. Capture them before assuming the only missing operation is LOD. [S1, S2]

## LOD, activation and streaming: distinguish the possible gates

| State | Repository evidence | What remains unknown for these vehicles |
|---|---|---|
| Actor exists | live byte `+0x20`, position `+0x28` | live alone does not imply body |
| Actor LOD | u32 `+0x24`; readers associate 2 with an entity | exact promotion function, distance thresholds, forced/blocked states |
| Body reference | `+0x68`, reference minus `0x20` gives entity | when promotion publishes it; transient creation/pending states |
| Specific data | unit resource `+0x38` is a resource reference | readiness in the failing run; actor-specific overrides |
| Entity construction | `0x2f68b70`, unit virtual `+0xc0`, link at `0x2f6905a` | full ABI, failure/async handling, registration and activation order |

General actor notes describe bodies at LOD 2 near the porter, and low-LOD actors can
move without bodies. They do **not** map the vehicle's distance metric or streaming policy.
A vehicle requested about 8 m away already failed, so “put it closer” alone is not a fix. [S1, S4]
Compare distance, resource readiness and constructor reachability independently:
LOD below 2 with ready resources suggests a scheduling/eligibility gate; an attempted
promotion with unresolved resources suggests loading; LOD 2 with no reference requires
tracing creation failure or pending work. These are diagnostic branches, not established causes.
The actual LOD numbers of the failing run are **unknown** in the supplied evidence.

Entity activation is a separate stage from actor eligibility. The display creator sets
`ActivationPolicy` through `0x235d1d0` and calls `0x234f3e0(entity,0)` after allocation. [S5]
Those functions require an entity; they cannot activate a null `actor+0x68` into existence.
Likewise, do not write `actor+0x24=2`: readers may then dereference an absent body.

## How the game's own routes differ

**Garage take-out, static:** named `SpawnVehicleSelectedInParking`, registration
`0x2d2088e..0x2d208b6`, thunk `0x2d6dc60 -> 0x2d6ece0 -> 0x2d5cb20`, reaches
`0x2f830a0` at `0x2d5cddb`, then queues through `0x2f654e0` at `0x2f831f9`. [S5]
At the wrapper: RCX vehicle manager; RDX selected-row `+8`; R8 transform pointer;
R9B 1; stack arg 5 parking-controller `+8`; arg 6 zero. R9B becomes request bit 2.
Processing that bit calls `0x2f5ab00` on the manager's `+0x58` collection and sets
actor `+0x19d` bit 6. Source 0 additionally restores state through `0x2f82910`. [S3, S5]
This is a useful known-game comparison, but needs a genuine selected record/controller.
**Fabricating a new garage vehicle:** exact menu/fabrication call chain and resource
preload are **unknown**; take-out is not proof fabrication follows the identical branch.

**Delivered through the strand system, static:** `0x34b8f60` calls `0x34b4660` at
`0x34b937d` / `0x34b9467`. This converts served positions, obtains a free
`DSNetVehicleInfo` (`manager+0xa0`, count `+0xa8`), selects the unit with `0x2f6c840`,
and queues at `0x34b4fcd` with the same `0xc0a` flags used by the mod. [S3]
The game initializes that info at `0x34b4ebd..0x34b4ec0`; the mod does not reserve it
or call the associated `0x34b2db0` lead. Whether that bookkeeping drives LOD,
resource retention or later id resolution is **unknown**, not a proven missing call.
Recover `0x34b2db0`'s caller/arguments before attempting it; fabricated pointers are insufficient.

**Placed by world data, static general mechanism:** scene `GameActorLocator`s are collected
by `0x22facd0` and registered by `0x22fa0f0(actorManager,locator)`. Registration matches
the unit, builds a setup with locator virtual `+0xe8`, calls unit `+0x28`, and records
the id at locator `+0x7c`. Unit `+0x28` is documented as `0x2dcff20(unit,spec,u32*outId)`
for the reviewed DS units; a vehicle-specific override/setup is **not established**. [S4]
Base setup: hash `+0`, position `+8`, rotation `+0x20`, locator `+0x48`, zero `+0x50`.
This explains scene-owned actors; it does not prove every world vehicle uses that setup.
Specific vehicle locator classes, vehicle world-placement call chain, locator LOD settings
and resource streaming dependencies remain **unknown**. Do not create/register a dummy locator.

## Required body resource and residency

The identified resource chain does not require a nearby vehicle: [S5, S6]

```text
manager = *(image+0x7bfecc0)
unit = *(manager+0x38 /*truck*/ or manager+0x40 /*bike*/)
R = *(unit+0x80)
D = ResolveReference(R+0x38)                 // DefaultSpecificData
E = *(D+0x38)                              // EntityResource
```

`0x2f532c0` checks readiness via `0x1de12e0`, resolves with `0x1dde990`, and supplies E
to the pooled creator. The resolver's loaded flag is referenced object's `+8` bit 59.
That tagged reference header is not a resource UUID; do not decode it as one. [S5, S6]

| Body resource | Type descriptor | Resource vtable | Literal resource UUID |
|---|---|---|---|
| `DSVehicleTruckResource` | `0x4ca6be0` | `0x3e266b8` | **unknown** |
| `DSVehicleMotorbikeResource` | `0x4ca6420` | `0x3e246b8` | **unknown** |

These are class metadata addresses, not asset UUIDs. General resource notes use 16 bytes
at resource `+8/+0x10` for UUID; capture those bytes from the resolved vehicle resources
and confirm the resource layout/type before labelling them as the truck/bike asset ids. [S7]
Unit-resource `OriginalUUID` (`+0x40` in S4) identifies a different object; the actor locator
UUID and registered entity UUID are also different identities. No literal truck/bike
asset UUID, asset path, reliable UUID force-loader, or current-run residency inventory was found.

**Recorded residency:** on 2026-11-08 both unit chains resolved and pooled truck/bike bodies
rendered without a nearby source vehicle. This proves availability in that session only. [S6]
Present units/live actors do not prove resolved specific data or loaded model/collision dependencies.
Compare the actual selected resource against a garage vehicle via `ResolveReference(entity+0x58)`.
The wrapper has an alternate resource route for variant 7; current debug look filtering
uses ordinary variants, so variant 7 is not the first candidate for this failure. [S1, S5]

**Known display fallback:** `ride::nativeApi().spawn` calls
`0x2f532c0(pool,uint16_t descriptor[2],Transform*,float=0)`, with descriptor word
`type|(variant<<6)` and paint in the second word; paired removal is `0x2b7b9e0(pool,entity)`.
It creates a separate entity, suppresses physics/setup (`+0x560` mask `0x08004000`),
installs empty carriers and marks occupancy to prevent missing-actor crashes. [S6]
It is not a body attachment or drivable fix; never graft it onto the requested actor.

## Persistence and strand risks

These actors **may be saved**, including before driving: `0x2fa6bc0` asks `0x2f70020`;
source 2 qualifies when used (`actor+0x198` bit 31), when its cargo-carrier record at `+0x140`
has `+0xc` reading as f32 `> 0` (used count; not a parking flag), or when strictly within
**150 m** of the porter (squared comparison, `<`). Sources 0/1/3 qualify whenever live and
not excluded. [S3]
Changing source or adding parking-list bit 2 changes bookkeeping; neither is a no-save fix.
Whether source-2 reload preserves the id string is unknown. Avoid using save/reload as cleanup.
Online refusal/loss paths report the id through `*0x7c18670` virtual `+0x40`; unknown
`ydebug-` ids have no established strand-record contract. Actor recycling can evict vehicles.
`0x2f69a70(actor)` releases actor/entity/list state, but does not prove rider-safe cleanup
or removal of records already saved or sent. Keep debug and parked-planner ownership separate.

## Bounded live probe plan (future authorized run)

1. Use a disposable save baseline, enforced networking and game-thread calls only; drive
   garage/menu actions with `pad.script`. Keep ordinary-save hashes and faults before/after.
   Disable automatic parked retries; one request per variant, away from camps/events.
2. Snapshot each unit's class, `+0x40/+0x48` pool, queue count, free actors and resources.
   Record each resolved resource's type/UUID/readiness plus model/collision dependencies if known.
3. Take out a genuine garage truck, then bike. Trace `0x2f830a0`, `0x2f654e0`,
   `0x2f98f40`, `0x22f9300`, `0x2f68b70`, and the resolved unit `+0xc0` target.
   Capture incoming registers/stack and caller, not guessed function prototypes.
4. Submit the existing mod request once at the same safe spot. Sample each frame initially,
   then at 100 ms through 20 s: timestamp, world generation, actor address/id/live/LOD,
   transform, `+0x198..+0x19f` flags, `+0x1b8` string, `+0x148` controller, `+0x140` state,
   `+0x68` raw reference, resolved entity/type and `entity+0x8a8/+0x898` back-links.
   Compare with the garage actor's transitions and log explicit unreadable values.
5. With resources ready, approach/leave the actor using scripted movement; record actual
   porter distance and LOD transitions. Test after a garage spawn separately: success only
   then suggests loading/setup dependency, not proof of which one. Repeat truck/bike separately.
6. If construction is never reached, trace the native LOD eligibility branch and selected
   specific data. If reached but no entity returns, trace unit `+0xc0` and readiness failures.
   If an entity returns then disappears, trace registration/despawn and online-info ownership.
7. Only after recovering its ABI, call the native promotion transition once for the existing
   actor with the same state/arguments as the garage path; alternatively test the recovered
   online preparation sequence, one change per baseline. Do not call raw `0x2380920`,
   force LOD stores, speculative `0x34b2db0`, or direct physics constructors as substitutes.
8. Require a typed body with correct back-links and persistent reference/position first;
   then independently check model, physics `entity+0x330`, prompt, mount, movement and dismount.
   Release only after every rider is clear; assert actor/body gone. Test save/reload separately.

## Evidence index

- **S1:** [parked implementation](../mod/parked.cpp), [layouts/observer](../mod/parked.h),
  [debug dispatcher](../mod/mod.cpp), [parser](../mod/commands.cpp).
- **S2:** [debug-menu vehicle row](../docs/debug-menu.md), recorded 2026-11-23 findings;
  the observer's timeout was later raised to 20 s, which does not change the spawning mechanism.
- **S3:** [game offsets](../mod/game_offsets.md), “Vehicles left by other players” (2026-11-20).
- **S4:** [open-world-spawners.md](open-world-spawners.md), “How the game makes actors”. General actor evidence,
  not vehicle-specific LOD verification; also offsets “Enemies: the game actor manager”.
- **S5:** offsets “Vehicles: creation, resources and transform playback” (2026-11-08).
- **S6:** offsets “The partner's vehicle, live (2026-11-08)” and [display adapter](../mod/ride.cpp).
- **S7:** offsets “Story progress and join-at-host research” (resource UUID at `+8/+0x10`),
  plus “Entity and resource identities”; UUID extraction still requires a vehicle-specific read.
