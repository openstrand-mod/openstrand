# Debug spawners: mechanisms and limits

> **Research record as of 2026-11-22.** Written on that date; the text below is not rewritten.
>
> **Since then.** The debug menu is built and passed live checks on 2026-11-22 and 2026-11-23, including catcher, MULE, weather, cargo and
> a driven vehicle: see [Debug menu](../docs/VERIFICATION.md#debug-menu), [debug-menu.md](../docs/reference/debug-menu.md)
> and [STATUS.md](../STATUS.md). Where this document says a route is unproven ("No proven new-spawn route", "live
> behavior remains unknown"), the open-world spawner and spawn-registry records
> ([Open-world spawners](../docs/VERIFICATION.md#open-world-spawners), [spawn atlas](spawn-atlas.md)) are newer.

Source review, 2026-11-22.
Target: Steam Director's Cut build **13300582**, executable SHA-256
`9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`.
Every address below is an **RVA**, added to the loaded `ds.exe` base.
No game, executable disassembly, or runtime experiment was run for this document.
“Live recorded” means earlier evidence in this checkout, not a new verification.
“Static” means source/disassembly notes support the mechanism; live behavior remains unknown.

| Debug action | Best existing route | Available anywhere? |
|---|---|---|
| MULE / group | Relocate existing actors; new resource creation needs research | No proven new-spawn route |
| Truck / reverse trike | `ride` display pool; `parked` actor request for drivable candidates | Needs registered vehicle unit/resources |
| Cargo | `nativeCargoCreate` / `nativeCargoGive`, definition lookup key | Loaded catalogue and cargo manager required |
| BT area / catcher | Rain over existing area / catcher command 0 | Needs area's locators / matching catcher territory |
| Hour / timefall | Reviewed hour setter / timed owned rain influence | Loaded gameplay; local rain, not global weather |
| Heal / materials / refill | `testmode`, `rescue`, ordinary cargo creation | Healthy loaded porter; equipment refill incomplete |

## Shared command contract

Run mutations through the validated game-thread callback and its image/enforced-network
gates. Recheck world, porter identity, readable resources and absence of an event.
Enqueue menu answers; execute after dialogue closes and gameplay resumes. Never call
engine functions from a UI/network worker. Menu and stamped `puppet.*` files should
converge on one typed dispatcher with the same gates.

Use game coordinates **x/y horizontal, z up**, not the presence adapter's axes.
`puppet::Transform` has position `double[3]`, then rotation `float[9]`: native payload
0x3c bytes, C++ object 0x40 with padding. Use `puppet::transform(anchor.pose)`.
Track a world generation and command-owned handles; discard stale handles on load.
Report `queued`, `observed`, or a concrete refusal: an asynchronous request returning
does not establish that an entity exists. Poll by identity with a bounded timeout.
Do not expose raw pointer writes or arbitrary function calls as debug commands.

Evidence: [transform/API](../mod/puppet.h), [runtime](../mod/mod.cpp),
[live command contract](../mod/README.md#live-test-commands-per-process-stamp-guarded).
For all proposed live checks: a disposable copy, enforced networking, isolated saves,
ordinary-save hashes before/after; drive only `pad.script` and stamped command files,
assert process state, and inspect faults. Restore the disposable baseline afterward.

## 1. MULEs: relocation exists; a new enemy/group spawner does not

**Most direct usable mechanism:** enumerate `enemies::readMules`, choose a standing,
non-riding actor, remember UUID and transform, then call
`enemyposes::nativeTeleport(Sampler&)` with its address and `enemyposes::Place`.
The actor's virtual `+0x40` is `0x2ad20a0`, backed by base teleport
`0x22f8d90` and entity teleport `0x235a010`. It projects onto nearby navigation mesh;
at low LOD it moves the actor without proving that its entity has streamed in.
This borrows an existing MULE; it does not create one. A group could borrow several.

Actor manager `*(base+0x7bbb8c0)`: units `+0x440/+0x448`, actors `+0x40/+0x48`.
MULE vtable `0x3db7078`; locator `actor+0x18`, UUID `locator+8`, LOD `+0x24`,
transform `+0x28`, weak entity `+0x68` (entity = reference minus 0x20).
**Live recorded:** MULE teleports used by position sharing (2026-11-15/16);
truck riders do not move this way. Outside camp, group AI/navmesh/LOD behavior is unknown.

**True spawn candidate, static only:** loaded `DSControlledEntityResource`
`ds/entities/npc/mule/pe_mule` (also `.../pe_demens`), no player-controller components.
Generic export `0x23806a0` -> `0x2374400` accepts resource, position, padded
3x4 rotation, name, placement bool, instigator, attack-event, and non-null 16-byte tag.
Use the existing `puppet::CreateFn` ABI if researched; resource factory slot `+0x80`
is `0x2366570` -> `0x2373940`. Resource presence was read live in Episode 1;
creation, AI/camp/actor registration, equipment and lifetime have **not** been validated.
The successful Sam body uses the resident double's resource and additional dressing
and update-group setup; that proves neither MULE nor arbitrary-resource creation.
The general probe still has `canCreate = false`. The raw asynchronous creator
`0x2380920` previously faulted with Sam resources. `SpawnSetup` create
`0x18f5a20` and buddy request `0x18e9b10` are retail stubs. `Spawnpoint` spawn
`0x23da6c0` needs an active registered world node (`+0x138 != 0`); an unregistered
Spawnpoint is insufficient. AI component removal and synthetic camp setup are unknown.

**Despawn:** restoring a borrowed actor's transform is the least invasive rollback.
`Entity_ExportedRemove` `0x2361c20` -> `0x234caa0` is an entity-removal lead for
a future owned spawn; removing a camp-owned entity may let its actor respawn it.
`DisableCPAndAllsMembers(uuid*, bool)` `0x2b64880` is a static whole-camp disable
candidate, not a verified transient despawner. State 5 (“removed”) and defeat
`0x2aa8000(actor, kind)` are not safe cleanup substitutes: they alter persistent actors.
Camp alert `0x2b649a0(uuid*,5)` works but may produce caution (3), not alert (5).

**Risks:** permanent camp/defeat changes, hostile AI, invalid navmesh, actors returning
to camp, theft/combat/story effects; deaths can produce bodies. Save isolation required.
**Minimal live test:** borrow one non-rider near its camp, move 10 m, assert UUID
and entity position, restore and assert position/state/camp phase. Repeat far from
the camp separately before claiming “anywhere”. A new-spawn probe must assert a new
UUID/actor, AI state and removal without changing the original camp.

Evidence: [enemy poses](../mod/enemy_poses.h), [native teleport](../mod/enemy_poses.cpp),
[MULE reader](../mod/enemies.cpp), [quarantined creator](../mod/puppet.cpp),
[resource research](../mod/game_offsets.md#live-resource-inventory-npcs-are-not-humanoidresources),
[spawn notes](../mod/game_offsets.md#the-engines-common-entity-creator).

## 2. Trucks and reverse trikes: distinguish display from drivable

**Display spawn, live recorded 2026-11-08:** `ride::nativeApi(sampler).spawn(kind,t,look)`
uses `0x2f532c0(pool, uint16_t descriptor[2], Transform*, float=0)` and removes with
`0x2b7b9e0(pool, entity)`. Wire kind **1 bike, 2 truck** differs from native unit
type **3 bike, 2 truck**. Unit manager `*(base+0x7bfecc0)` -> `+0x28+8*type`;
unit `+0x80` resource -> resolve reference `+0x38` -> specific-data `+0x38`
entity resource (`DSVehicleMotorbikeResource` / `DSVehicleTruckResource`).
Unit/resource absence is a refusal, not permission to force-load unknown resources.

Reuse the checked API: its mod-owned four-slot pool initializes 0x50-byte records
with `0x2f51e90`; the native creator itself mishandles exhaustion. It supplies empty
cargo carriers and marks display entities occupied (`+0x63c=1`, free bit cleared),
because missing carrier/GameActor pointers caused crashes live. `VehicleMover`
`0x2f801b0(mover,&t)` moves the display. **No Use Vehicle prompt/ordinary driving**;
`passenger` carries a porter on this display, and `othervehicles` draws it per player.
Do not make it drivable by clearing those protection flags. No validated speed-car unit.

**Drivable candidate already implemented, static/game-free:** reuse
`parked::nativeApi(sampler).spawn(Vehicle)` -> `0x2f654e0(unit,request)`.
Request 0x68 bytes: transform `+0`, engine id string `+0x40`, parking controller
`+0x48=0`, user handle `+0x50=0`, paint `+0x54`, flags `+0x60=0xc0a|(variant<<4)`.
This is source 2 (online) and creates an ordinary vehicle actor/entity, not the display.
Use the API's checked string constructors/destructors and look filtering.
`spawn` returning true only means the wrapper called the queue; native refusal is silent.
Discover by unique command-owned id through `copies()`, then inspect entity/actor.
Use a distinct debug id namespace within the API's `y` prefix; coordinate ownership
with the parked planner, which otherwise removes copies absent from its server list.

Queue limit four; native story gates reject some states and online flags can refuse
vehicles in MULE camps. Units can recycle an existing actor when full. Remove with
`parked::Api::remove(id)` -> `0x2f69a70(actor)` only after everyone has dismounted.
**Save risk established statically:** source-2 vehicles are saved when driven, when
their state demands it, or within 150 m of the porter. “Online” does not mean ephemeral.
Actual driving, prompt, default battery/condition and reload behavior remain unverified.
Existing vehicle ride smokes use a garage vehicle for the driver; they do not prove
arbitrary drivable spawning. Parking take-out `0x2f830a0` requires a real selected record.

**Minimal live test:** display bike/truck, verify class/transform, remove. Separately
request one actor-backed truck outside a camp; assert id, weak entity, prompt, mount
via scripted F, drive 10 m, dismount, release, verify id/entity gone. Repeat bike;
save/reload separately. Vtables: bike `0x3e25db8`, truck `0x3e26790`.
Evidence: [ride](../mod/ride.cpp), [parked request](../mod/parked.cpp),
[save/refusal details](../mod/game_offsets.md#vehicles-left-by-other-players-the-games-online-vehicle-request).

## 3. Real cargo by catalogue key

**Direct mechanism, live recorded:** `puppet::nativeCargoCreate` calls
`0x2cd6b20(uint32_t itemKey, const Transform*)`; `nativeCargoGive` calls
`0x2cd6a60(uint32_t itemKey, bool=false)` to add to the porter's load.
Both enqueue creation; the first made Resins (40) at a requested position on
2026-11-03, and ordinary shared cargo pickup/drop/removal ran live afterward.
Use the crate dropper's offsets (2 m behind, +0.5 m up) or a checked explicit position.

**Identifier correction:** old “Cargo”/“Test mode” notes say item `+0x30`;
later reflection/lookup notes establish **`+0x30=ID`, `+0x34=NameCode`**.
The creation argument is the lookup key copied to cargo record `+0xc8`, not a
case-type enum, catalogue row number, asset path or arbitrary sequential ID.
Resolve with `0x3439df0(*(base+0x7c0dd98),uint32_t key)`; it has no null-manager
guard. Reuse the guarded, capacity-bounded lookup pattern in `cargo_stack.cpp`.
Catalogue table: manager `+0x158` entries, capacity `+0x164`, stride 0x18;
occupied entry has hash `+0`, original key `+8`, definition pointer `+0x10`.
Read display name via item's text resource `+0x20`, and retain the key separately.
Case/contents enums at item `+0x3b/+0x3d` classify choices, not creation IDs.

Cargo manager `*(base+0x7bf4968)`, vtable `0x3dd9338`, records `+0x20`, stride
0x240; use `cargo::readRecords`' adaptive limit (not an assumed final 511 cap).
Match a new record's key, location byte 1 and requested position; retain slot identity
as well as array index. Delete uses `0x2cd6d40(uint32_t recordIndex)`, **not** item
hash, `record+0x18` slot, or persistent id. Revalidate identity before deletion.

**State/risks:** needs loaded catalogue/manager and free capacity; invalid keys may do
nothing. Real items can be picked up, shared and saved. Reuse `testmode::Dropper` limits
(5 s, 20 on ground). `cargo_stack` meshes are display-only. Lockers/lost cargo need
online mission/ownership records; mission cargo needs `orderload::nativeCreate`, not a
patched mission field. Equipment usability/initial ammo need checks per item family.

**Minimal live test:** key `0x0782598d`, snapshot records, queue once, assert one new
world record near the porter; pick up, assert location 2, put down, delete its checked
index and assert gone. Test one catalogue weapon/PCC separately, including use/reload.
Evidence: [native cargo functions](../mod/double.cpp), [cargo reader](../mod/cargo.cpp),
[key correction](../mod/game_offsets.md#resolve-the-transmitted-identifier-without-creating-cargo),
[order cargo](../mod/game_offsets.md#order-cargo-how-a-cargo-record-becomes-an-orders).

## 4. BT areas, individual gazers, and catchers

**Existing area, live recorded 2026-11-12:** place owned rain over a loaded BT area.
Gazer manager `G=*(base+0x7bebec0)`, timefall byte `+0x238`, registered areas
`+0x320/+0x328`, active `+0x330/+0x338`; area position `+0x20`, radius `+0x22c`,
UUID `+0x98`. Map condition below -0.5 turns timefall on (above -0.3 off).
Near `(668,252)`, radius 250, rain activated ten entity-backed gazers of 74 actors.
Rain in empty ground is **not** a BT-area constructor. Individual-gazer creation and
new locator registration are not established here.
Do not write the active-area array or actor active flags to fake an encounter.

**Catcher, live recorded:** `bts::nativeCatcher` -> `0x2a928c0(uint8_t command)`:
0 BringCatcher, 1 ForceOrderToReturn, 2 PrepareBringCatcher,
3 AllowCreateCrater, 4 ForceDeactivate. Start is 0; 1 ends and leaves a saved
cleared sphere (about 280 m in the recorded run; countdown starts at 300).
Commands 2/3 are not ordinary spawn/despawn alternatives. Avoid 3 for debug spawning.
4 is a force-deactivation lead; harmless cleanup/save behavior remains unknown.

Catcher manager `C=*(base+0x7bee060)`: territories `+0x308/+0x310`, records
`+0x88/+0x90` (0x110 stride), cleared spheres `+0xa8/+0xb0`.
Command 0 refuses while a fight runs or the porter is inside a cleared sphere.
It calls `0x29fafb0(C,transform,u8 type=8,0,u32 source=1)`; selection
`0x2a0b790` needs a containing, eligible territory. Thus prior “around player”
success is not evidence of summoning anywhere, or choosing any catcher species.
Record `+0x28`: 0 octopus, 1 quad, 2 whale, 3 titan, 4 ghost; type 8 means any.
Typed internal calls still need matching territories/resources (whale/titan paths
and arena data); direct boss mission requests from open world were refused live.
Director's Cut replay is the better story-boss test route, but requires its private-room
menu/blackboard and unlocked replay. It is not an anywhere-spawn primitive.

**Risks:** catch/drag, saved gazer deaths/cleared areas, tar/ruins, voidout/crater,
story scripts and fight-sharing feedback. Isolate sharing when testing local creation.
Gazer death writes life `actor+0x180=0` and persists death; not reversible despawn.
Catcher life must stay above zero (mod floor 0.05): a raw zero bypasses the killing
hit and can make it unkillable. Ending a real capture has previously caused voidout.
**Minimal live test:** inside a known loaded territory, assert no fight/cleared sphere;
apply rain, assert G timefall/active-area list and entity-backed gazer flags, start 0,
assert active catcher's type/position/life. End 1, assert no active record and new cleared
sphere; confirm restart refused. Test 4 separately before offering harmless despawn.
Evidence: [BT API](../mod/bts.cpp), [live managers](../mod/game_offsets.md#bts-the-gazer-and-catcher-managers),
[territory selection](../mod/game_offsets.md#a-story-bt-boss-on-demand).

## 5. Hour and weather/timefall

**Hour, static + existing checked adapter:** `0x365d960(float hours,float seconds)`
-> `0x3631f90`; `environment::Reader::setterVerified()` checks full instruction spans.
Read `T=*(*(base+0x7be6318)+0x58)`, hour float `T+0x20`. Accept finite `[0,24)`;
duration 0 is immediate. Backward changes can increment day counter `T+0x28` by
wrapping forward across midnight. Quest/save/lighting consequences remain unknown;
do not promise day/night sky changes or change cycle flags. No live hour-set claim here.

**Rain/clear, live recorded 2026-11-09:** `weather::Api::influence(mode,at,150,45,slot)`
wraps `0x2e14f60` (rain) / `0x2e14fa0` (clear), both
`void(W,const double*,float radius,float lifetime,void* owner,bool detach=false)`;
W=`*(base+0x7bf83b8)`. Non-null stable owner makes the save writer omit the influence.
Adapter has 16 owner slots, partner 0; group weather also uses slots. Reserve a debug
owner/slot without collisions; never use a null owner. Validate finite positive bounded
radius/lifetime in the dispatcher: the native adapter lacks those numeric bounds.

Renew only while debug override enabled; stop means let expire. Map/render settling
can outlast 45 s (about 100 s recorded). Mode None does not remove an existing influence.
Clear can suppress BTs. Neither operation undoes saved kills/cleared spheres.
`sSetWeatherOfRegion` `0x18e9b10` is a stub; forecast overrides and engine
WeatherSetup override ownership remain unverified. Hour and weather clocks differ.
**Minimal live test:** apply owned rain outdoors, assert map < -0.5 and timefall;
stop renewal and assert baseline returns. Set a nearby hour, read T and day counter;
crossing midnight/saving are separate tests. Evidence: [weather](../mod/weather.cpp),
[hour checks](../mod/environment.cpp), [hour notes](../mod/game_offsets.md#time-of-day-and-weather).

## 6. Porter health, materials, equipment

**Heal/refill, live recorded 2026-11-19:** reuse `testmode::statusComponent`,
`keepFull` and `keepBattery` for a one-shot action, through their existing Gate.
E=local porter: S=`*(E+0x54e0)`; blood `S+0xc0/max +0xc4`, stamina
`S+0x110/max +0x104`, ceiling `+0x108`; battery D=`*(E+0x54c8)`, value
`D+0x4810/max +0x4814`, clear accumulator `+0x47f8`. `player+0x2b0` holds
reporting copies: writing them does nothing. Gate rejects dead/caught/event states;
this is not a resurrection command. `RecoverFull` export `0x26e6f50` ->
`0x2738940`, battery `0x26e6f30` -> `0x27e1010` are static alternative leads;
reuse reviewed wrappers instead of guessing their complete argument contracts.

**Damage:** `rescue::nativeApi(sampler).set(status,value)` already wraps
`0x27400f0(S,float blood,int32 mode=0,int32 noStat=0)`; it permits finite
`0 < value <= max`, so one-shot nonlethal blood loss is straightforward.
Verify readback: configuration flags can prevent decreases or impose a floor.
Zero triggers death/game-flow paths; do not extend this wrapper to zero casually.
This is blood adjustment, not a hit with impulse/source/armour effects. Setter can
report loss to the mission system; downed/caught recovery and revival are unknown.

**Give materials:** create real crates via section 3 and `testmode::Materials`:

| Material | Current key |
|---|---|
| Chiral crystals | `0x3325515b` |
| Metals | `0x485b9f46` |
| Ceramics | `0x09e6bb84` |
| Chemicals | `0x2b555a36` |
| Special alloys | `0x0f0cdc02` |
| Resins | `0x0ae5c9ac` (old tested Resins (40): `0x0782598d`) |

Current source marks all six verified from a live catalogue inventory; that is not
independent proof each key spawns and credits the intended amount. Older offset notes
with five unknowns are stale. Amount is item-definition `+0x48`; do not derive units
from weight `+0x50`. No established direct facility stockpile/wallet give-all API.
**Equipment:** porter battery is covered. Vehicle charge offset, weapon ammo refill,
boots/tool durability repair and consumable refill APIs remain unknown. Creating a
fresh equipment case may give definition-default ammo/durability, but does not refill
the existing item and has unverified usability. Never edit shared resource defaults.

**Minimal live test:** disable continuous keep-full switches, nonlethally lower blood,
assert actual S and reporting copy, heal once; sprint to lower stamina and refill;
lower/recharge porter battery and assert D plus accumulator. Spawn one crate per key
and assert item/amount and actual pickup credit. Equipment requires a separate test
of use, ammunition/condition and save/reload. Risks: saved inventory, mission statistics,
death if the bounds are removed. Evidence: [testmode](../mod/testmode.cpp),
[blood setter wrapper](../mod/rescue.cpp), [current material table](../mod/testmode.cpp),
[real gauge evidence](../mod/game_offsets.md#blood-stamina-and-battery-the-real-values).

## Minimal dispatcher sketch (proposed, not compiled or implemented)

```cpp
using Transform = mod::puppet::Transform;
struct DebugResult { enum State { Refused, Queued, Observed } state; std::string why; };
// Context owns checked native APIs, current porter/world, caps and a handle ledger.
DebugResult cargo(DebugContext&, uint32_t catalogueKey, const Transform&, bool give);
DebugResult removeCargo(DebugContext&, DebugHandle); // revalidate world, slot, key, index
DebugResult vehicle(DebugContext&, uint8_t wireKind, const Transform&, bool display);
DebugResult removeVehicle(DebugContext&, DebugHandle); // matching pool/actor remover
DebugResult rain(DebugContext&, mod::weather::Mode, const Transform&, float radius, float seconds);
DebugResult hour(DebugContext&, float hours); // Reader verification + reviewed setter
DebugResult refillPorter(DebugContext&, bool blood, bool stamina, bool battery);
DebugResult blood(DebugContext&, float absoluteValue); // bounded rescue setter
DebugResult catcher(DebugContext&, uint8_t command); // initially only 0 and 1
// New MULE, individual gazer, arbitrary BT area and equipment refill return Refused.
```

Cargo, porter refill, bounded blood adjustment, owned rain and display vehicles reuse
existing APIs. Verify asynchronous vehicle/cargo creation in later ticks. Name MULE
relocation “borrow/restore existing MULEs”; new enemies and harmless catcher despawn
need separate live research first.
