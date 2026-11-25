# AI faction checks, perception, and targeting stand-in bodies

Engineering reference for contributors investigating why Decima `AIFaction` hostility checks rejected `AlertForEntity`
on MULEs and how Death Stranding's enemy AI actually detects and targets entities.
Status: **Planned**, 2026-11-25. Static analysis of Steam build 13300582; live confirmation of the new reads is
pending.

Target: DEATH STRANDING DIRECTOR'S CUT (PC), Steam build 13300582. All addresses are RVAs (add the image base
`0x140000000`). Builds on [Enemies that target other players' Sams](multi-sam-targeting.md) and
[game_offsets.md](../mod/game_offsets.md#moving-a-mule-and-whom-its-ai-notices).

- [Summary](#summary)
- [AI own faction and the 0x2518030 hostility gate](#ai-own-faction-and-the-0x2518030-hostility-gate)
- [Target faction and the +0x170 proxy object](#target-faction-and-the-0x170-proxy-object)
- [How MULEs, soldiers, and BTs notice the porter](#how-mules-soldiers-and-bts-notice-the-porter)
- [Making a stand-in body a valid target](#making-a-stand-in-body-a-valid-target)
- [Next live probe](#next-live-probe)
- [Unknown](#unknown)

## Summary

A live probe on 2026-11-25 read `Entity + 0x178` for the porter (`DSPlayerEntity`), a stand-in body
(`DSPlayerAKukanEntity`, whose `+0x170` proxy had vtable `0x3d4aa40`), and two spawned MULEs: all four returned the same
`AIFaction` pointer with index `1` (`+0x28`) and 16 zero hostility bytes (`+0x6c..+0x7b`). Calling
`AIIndividualComponent::AlertForEntityWithPerfectThreatInfo` (`0x34ef1d0`) on those MULEs for either the porter or the
body left threat records at 0, target at none, and alert level at 1.

Disassembly of build 13300582 explains both results:

1. **`Entity + 0x178` really is the `AIFaction*` used by `0x2518030`.** Every `+0x170` proxy subclass in the binary
   shares the same `vt[+0x50]` getter (`0x2530070`), which returns `*(proxy->entity + 0x178)`. The AI's own faction in
   `0x2518030` comes from its own entity's `+0x178` via `*(K + 0)->vt[+0x50]()`. Because both sides had index `1` with
   an all-zero hostility row (matching `NeutralFaction`), `0x2518030` refused both the porter and the body.
2. **Death Stranding's enemy AI does not use Decima's `AIFaction` hostility table or `AI + 0xe50` threat records for
   normal detection.** `AIHTNPrimitiveTaskSelectTarget` does not appear in the compiled HTN domains. Instead,
   `DSAIIndividual` runs a parallel perception and knowledge pipeline (`DSAIVisualSensor` / `DSAIAuralSensor` ->
   `DSAINoticeAndKnowledge` at `AI + 0x3ad8`) that filters visual stimuli by `EDSGameActorType` (`Entity + 0x314`),
   takes direct notice injections from MULE camp/combat logic, and in dozens of HTN daemons and combat routines reads
   the local porter directly from `PlayerManager` (`0x7bc7568`).

## AI own faction and the 0x2518030 hostility gate

### `Entity + 0x178` is `Entity::Faction`

- The Decima RTTI descriptor for `Entity` (`0x4afcdb0`, attribute table at `0x4afb360`) defines attribute 4 at offset
  `+0x178` as `Faction` (`AIFaction*`).
- `Entity_ExportedGetFaction` (`0x2362980`) returns `*(entity + 0x178)` when `entity` is non-null.
- `Entity_ExportedSetFaction` (`0x2361d00` -> `0x235dc00`) takes the entity lock (`+0x288`), stores the new
  `AIFaction*` at `entity + 0x178`, compares `ShortName` hashes (`AIFaction + 0x30`, via `0x2513690`), and dispatches
  `MsgFactionChanged` (vtable `0x3d03bf0`).
- During `Entity` initialization (`0x2353572..0x23535a5`) and in `Entity_ExportedSetDefaultFaction` (`0x2361c90` ->
  `0x235d6b0`), if `entity + 0x178` is null the engine reads `EntityResource + 0x68` (`DefaultFaction`). If that is
  also null, it falls back to `AIManager` (`*(0x7be0d38)`) -> `+0x10` (`AIManagerResource`) -> `+0x78`
  (`NeutralFaction`).

### `AIManagerResource` and `AIFaction` layout

`AIManagerResource` (RTTI attributes at `0x4b7cd20..0x4b7ce00`) holds the global faction table:

| Offset | Field | Notes |
| --- | --- | --- |
| `+0x60` / `+0x68` | `Factions` | `Array<Ref<AIFaction>>` (`int32` count at `+0x60`, pointer array at `+0x68`) |
| `+0x70` | `DefaultFaction` | Returned by `0x2530090` |
| `+0x78` | `NeutralFaction` | Fallback used by `Entity` init and `0x235e8d0` |
| `+0x80` | `EnemyToAllFaction` | Global hostile-to-all faction |

`AIManager` also exposes name/UUID lookup helpers (`0x25300b0` by `Name`/`ShortName`, `0x2530140` by UUID).

`AIFaction` (RTTI `0x4b88b00`, vtable `0x3d47838`, constructor `0x24f4990`, size `0x90`, attributes at `0x4b81f20`):

| Offset | Field | Notes |
| --- | --- | --- |
| `+0x20` | `Name` | `ResourceWithName` string |
| `+0x28` | Index | `int32`, assigned `0..count-1` by `0x2564280` |
| `+0x30` | `ShortName` | Short string / hash compared on faction changes |
| `+0x40` | `Color` | Debug color |
| `+0x48` / `+0x50` | `Enemies` | `Array<Ref<AIFaction>>` |
| `+0x58` / `+0x60` | `FriendlyFactionsExludedForLOFChecks` | `Array<Ref<AIFaction>>` |
| `+0x68` | `ClaimGroup` | Claim-group index |
| `+0x6c..+0x7b` | Hostility bytes | 16 bytes; `hostile[target.index]` |
| `+0x7c..+0x8b` | Friendly/LOF bytes | 16 bytes; initialized to `1`, cleared to `0` for `Enemies` |

`0x2564280(AIManagerResource*)` populates those tables at startup: it assigns each `Factions[i]->+0x28 = i`, zeroes
`+0x6c..+0x7b`, sets `+0x7c..+0x8b = 1`, and for every `E` in `F->Enemies` sets `F[0x6c + E->index] = 1` and
`F[0x7c + E->index] = 0`.

### Where an AI's own faction comes from and what `0x2518030` compares

The AI object does not keep a separate copy of its faction; it queries its own entity dynamically through the `+0x170`
proxy:

1. `AIIndividual::Init` (`0x253e460`, vtable entry at `0x3d4a2a0`) stores the owning entity's `+0x170` proxy at
   `AI + 0x118` and passes it to `K::Init` (`0x253e1e0`, where `K = AI + 0x180`).
2. `K::Init` stores `K + 8 = AI` (`0x253e1eb`) and writes that proxy pointer to `K + 0` (`AI + 0x180`, at `0x253e2c1`)
   and `K + 0x2bf8` (`AI + 0x2d78`, at `0x253e2c4`).
3. `0x2518030(K, target_170)` executes the hostility gate (`0x2518053..0x251807b`):
   - Loads `own_170 = *(K + 0)`.
   - Refuses `target_170 == 0` or `target_170 == own_170`.
   - Calls `F_self = own_170->vt[+0x50]()` and `F_target = target_170->vt[+0x50]()`.
   - Tests `BYTE PTR [F_self + 0x6c + *(int32_t*)(F_target + 0x28)] != 0`. If zero, returns null without creating a
     threat record.
   - Calls `0x25400a0(K, target_170, 0)` (`0x251808a`), which optionally skips proxy type `3` (from `vt[+0x30]`) and
     checks the ignore list at `AIManager + 0xc98e0` (`0x2540130`).

All five callers of the Decima threat-record allocator (`0x2524650`) apply the same `own_170->vt[+0x50]()` vs
`target_170->vt[+0x50]()` hostility test:

- `0x2518030` (`AIAlertForEntityMessage` handler `0x24ffa60`, reached from `AlertForEntity` `0x34ef1d0` / `0x34ef1e0`)
- `0x2518210` (`AIThreatInfoMessage`)
- `0x2528d50` (base proximity/haptic sensor)
- `0x25293f0` (`AIVisualSensor::+0x38`, paired with `AIVisualSensor::+0x28` at `0x25475e0`, which also checks
  `BYTE PTR [F_self + 0x6c + target_index]` at `0x25477e7`)
- `0x253c060` (base `AIAuralSensor::+0x38` via `0x24ff670` / `0x25209a0`)

`Entity::SetFaction` (`0x235dc00`) has only 18 call sites in the binary (base `Entity` init, `SetDefaultFaction`,
`FactionOverrideComponent` at `0x34c36a8` / `0x34e05d0`, `SetFactionAction` at `0x2426ad0`, and projectile/emitter
faction inheritance) and no `DSMule*` caller. The live probe saw index `1` with 16 zero hostility bytes on the porter,
the stand-in body, and both spawned MULEs, matching `NeutralFaction` (`AIManagerResource + 0x78`).

## Target faction and the +0x170 proxy object

In `0x2518030`, the target's faction comes from `target_170->vt[+0x50]()`.

The `+0x170` object is a small plain C++ AI proxy interface (not a Decima `RTTIObject`; slot `+0x0` is a scalar
deleting destructor `0x25142f0` or `0x2c290d0`, base vtable `0x3d49c58`). Constructor `0x250c4b0` installs vtable
`0x3d4aa40` and stores the owning `Entity*` at `proxy + 0x8`. Because slot `+0x0` is a destructor rather than
`GetRTTI()`, an RTTI class-name helper falls back to printing the vtable RVA (`0x3d4aa40`).

Scanning `.rdata` for every vtable that shares this proxy layout (`+0x8`, `+0x18`, `+0x20`, `+0x28`, `+0x50`, `+0x58`,
`+0x60`, `+0x70`) finds **9 derived vtables** in the entire executable:

| Vtable RVA | Constructor / owner context | `vt[+0x30]` (entity type) | `vt[+0x50]` (faction getter) |
| --- | --- | --- | --- |
| `0x3d4aa40` | `Entity` base (`0x2345bfa`), used by `DSPlayerAKukanEntity` | `0` | `0x2530070` |
| `0x3d5fd90` | `DSHoveringCartEntity` (`0x2649ac0`) | `5` | `0x2530070` |
| `0x3d9ee80` | `0x292cb3a` / `0x2d08090` | `0` | `0x2530070` |
| `0x3dd8b48` | `0x2c20a60` | `4` | `0x2530070` |
| `0x3def668` | `ControlledEntity` (`0x34f4b20`) | `0` | `0x2530070` |
| `0x3def870` | `0x2d9fb30` | `resource + 0x150` | `0x2530070` |
| `0x3e28168` | `0x2f62a10` | `2` | `0x2530070` |
| `0x3f24360` | `0x36722a0` | `3` | `0x2530070` |
| `0x3f3be00` | `Humanoid` (`0x37304a0`), inherited by `DSPlayerEntity` and human NPCs | `1` | `0x2530070` |

**Every subclass uses `0x2530070` at `vt[+0x50]`**:

```asm
mov rax, QWORD PTR [rcx + 0x8]    ; proxy -> owning Entity*
mov rax, QWORD PTR [rax + 0x178]  ; Entity -> Faction (AIFaction*)
ret
```

No class overrides `vt[+0x50]`. For the porter, a stand-in body, and a MULE alike, `vt[+0x50]()` returns the exact
`AIFaction*` stored at `Entity + 0x178`. In the 2026-11-25 live probe, both the porter and the spawned MULEs returned
the same index-1, all-zero `AIFaction*`, causing `0x2518030` to reject both targets identically. Whether naturally
placed camp MULEs, soldiers, or BTs carry a non-neutral `AIFaction` in their `EntityResource + 0x68` is unknown until
read live.

## How MULEs, soldiers, and BTs notice the porter

Death Stranding's enemy AI does not rely on Decima's `AIFaction` table or `AI + 0xe50` threat records:

- `AIHTNPrimitiveTaskSelectTarget` (`0x3d55ca0`, run `0x25ca650`) has **0 occurrences** in the compiled HTN domain
  blobs (`0x3fff000..0x40a5000`).
- Base Decima `AIVisualSensor` (`0x3d4a9f0`) has a no-op `vt[+0x20]` (`0x18e9b10`) and scans `AIManager + 0x88` in
  `vt[+0x28]` (`0x25475e0`) -> `vt[+0x38]` (`0x25293f0`), gating on `AIFaction` hostility to build `AI + 0xe50` records.
- Instead, `DSAIIndividual` (`0x3e11880`) owns **`DSAINoticeAndKnowledge`** at **`AI + 0x3ad8`** (wrapped by
  `AI + 0x3a70`, vtable `0x3e13028`, base `0x3e14020`, constructor `0x2e936f0`). Its `EDSNoticeAndKnowledgeCharacterType`
  enum (`0x4c87930`, 7 entries at `0x3e121b0`) covers every enemy archetype: `0 Type_Mule`, `1 Type_Catcher`,
  `2 Type_Gazer`, `3 Type_Warriors`, `4 Type_Higgs`, `5 Type_Cliff`, `6 Type_DeliveryBot`.

### 1. Visual sensor path (`DSAIVisualSensor`)

`DSAIVisualSensor` (vtable `0x3e0e810`) overrides `vt[+0x20]` with `0x2e4f220`:

1. Scans a separate Death Stranding visual stimulus pool at `AIManager + 0x3c398` (not the base Decima pool at
   `AIManager + 0x88`).
2. Reads the observer's `GameActorID` from `Entity + 0x314` (invalid sentinel `0x1fffff` at `0x4af1150`).
3. Calls **`DSAIVisualSensor_filter` (`0x2e5fa40`)** instead of checking `AIFaction`. That filter reads
   `stimulus + 0x88` (`GameActorID & 0x1fffff`), shifts `>> 13` to get `EDSGameActorType` (`0x3df6420`, 40 values), and
   dispatches via switch (`0x2e5ff30` / `0x2e5ff0c`):
   - `0` (`Player`, `0x2e5fae2`): checks sensor mask bit `1` (`0x2521960`) and local player flags via `PlayerManager`
     (`0x7bc7568` -> `0x23c60b0`, `+0x2b0`) -> bucket `1` (player).
   - `1` (`Mule`) / `23` (`Cliff`, `0x2e5fddb`): mask bit `8` (and `0x40` for MULE) -> downed/damaged ally check
     (`0x22fba80`).
   - `3` (`Baggage`), `4` (`DeliveryPoint`), `9` (`Cart`): mask bit `4` -> bucket `4` (cargo).
   - `15` (`VehicleMotorbike`), `16` (`VehicleTruck`), `32` (`VehicleSpeedCar`): if `vehicle + 0x8b0` equals the local
     porter's `GameActorID`, routes to bucket `1` (player); otherwise bucket `4`.
   - `33` (`DeliveryBot`).
   - **All other actor types, and sentinel `0x1fffff` (no `GameActor`), return `false`.**
4. Passing stimuli are checked against vision cone/range (`0x251d2e0`), stealth factor (`0x2e699c0`), and physics
   line-of-sight (`0x1c20ce0`), then appended via `0x2e59860` into bucketed sensor results (`0x2532f30`).
5. `DSAINoticeAndKnowledge::+0x38` (`0x2e8daf0`) converts those sensor results into knowledge entries via
   `0x2e96720` -> `0x2ea0370`.

The knowledge table sits at `NK + 0x568` (entries stride `0x80`):

| Entry offset | Field |
| --- | --- |
| `+0x18` | `EDSKnowledgeType` (`0x3e13090..`: `DSKnowledge_PlayerVisual`, `DSKnowledge_BaggageVisual`, `DSKnowledge_PlayerNoise`, `DSKnowledge_RaderBaggage`, `DSKnowledge_CPOrder`, ...) |
| `+0x20` | `double[3]` world position |
| `+0x40` | `float` elapsed age |
| `+0x68` | Target `GameActorID` (`& 0x1fffff`, or `0x1fffff` if position-only) |
| `+0x78` | Bit 0 active flag |

### 2. Aural sensor path (`DSAIAuralSensor`)

`DSAIAuralSensor` (vtable `0x3e11808`) scans `AIManager + 0x563e8` in `vt[+0x30]` (`0x2e64540` -> `0x2e60610` /
`0x2e81440`) and appends hits via `0x2e59860` into the same `DSAINoticeAndKnowledge` update.

### 3. MULE camp, radar/cargo, and squad notice injection

MULE, BT, and Warriors code also injects notices directly through `DSAINoticeAndKnowledge::AddNotice` (`0x2ea05a0`) and
its position-notice wrapper `0x2e961a0`, bypassing sensors completely:

- MULE combat / temporary-cargo updates (`0x2ae7da3` -> `0x2ea05a0` with `0x5d` `DSKnowledge_InCombat`, `0x88`
  `DSMuleKnowledge_HasTemporaryBaggage`).
- MULE camp / CP sharing (`0x2b22074` with `0x86` `DSMuleKnowledge_AttackedBT` and `0x87`, `0x2b2ac96`,
  `0x2b2b459`, and wrapper callers `0x2b2d7e0..0x2b2dba8`). The knowledge enum includes `DSKnowledge_RaderBaggage`
  (`0x3e131f8`) and `DSKnowledge_CPOrder` (`0x3e13218`), and HTN domains reference `RaderBaggageGroupInfoId1` /
  `RaderBaggageInfos0` (`0x4014018`, `0x40a289c`).
- BT and Warriors updates (`0x29a852c`, `0x29a8e07`, `0x300f3f2`, `0x3010a16`, e.g. `0x8c`
  `DSWarriorsKnowledge_LostWarrior`).

### 4. HTN planning and hardcoded local-porter lookups

`DSAIHTNPlannerDaemonNoticeAndKnowledge` (`0x3e14ed8`, `+0x40` `0x2ea7d10`) publishes `NK + 0x698` notices to the HTN
planner. Position-based tasks such as `DSAIHTNPrimitiveTaskWalkKnowledgeSegment` (`0x3e1b098`, `+0x30` `0x2f09e70`) and
`DSAIHTNPrimitiveTaskShoot` (`0x3e1a220`, `+0x30` `0x2f00e80`, setting `AIBodyGoalDSShoot` `0x4c929d0` to mode `2`
world position or mode `1` `GameActorID`) can act on knowledge entries. Actor-ID tasks such as
`DSAIHTNPrimitiveTaskCheckGameActor` (`0x3e1b168`, `+0x30` `0x2f06270`) resolve `GameActorID & 0x1fffff` through
`DSGameActorManager` (`*(0x7bbb8c0)` -> `0x22fa980`).

However, enemy combat does **not** run solely on `DSAINoticeAndKnowledge`: `PlayerManager` (`0x7bc7568` -> local porter)
is read directly at **43+ sites** inside enemy AI and combat code:

- **12 sites in DS AI sensors/daemons/HTN (`0x2e44128..0x2f13b20`)**, including `DSAIVisualSensor_filter`
  (`0x2e5fa40`), `DSAIHTNPlannerDaemonPlayerInfo` (`0x3e15298`, `+0x40` `0x2eaa340`; call term `0x2ed18b0` returns the
  local porter's position directly), and `DSAIHTNPlannerDaemonGroupMuleCombat` (`0x3e15248`, `+0x40` `0x2ea9e00`,
  reading local porter fields at `+0x520..+0x537`).
- **16 sites in MULE actor/camp/melee logic (`0x2ac6140..0x2b5faae`)**.
- **15 sites in BT and Warriors logic (`0x29a402b`, `0x2fe5030..0x302f410`)**, on top of the catcher grab path
  (`0x26eb610`, documented in [multi-sam-targeting.md](multi-sam-targeting.md#damage-and-catches)).

## Making a stand-in body a valid target

Options ordered from least to most invasive, with risks:

1. **Assign a hostile `AIFaction` and call `AlertForEntity` (`0x34ef1d0`).** Uses `Entity_ExportedSetFaction`
   (`0x2361d00`) so `0x2518030` populates `AI + 0xe50`. Risk: compiled Death Stranding HTN domains do not run
   `AIHTNPrimitiveTaskSelectTarget` or read `AI + 0xe50`, so bypassing `0x2518030` likely has no effect on MULE,
   soldier, or BT behavior.
2. **Inject position-only notices into `DSAINoticeAndKnowledge` (`0x2ea05a0` / `0x2e961a0`).** Calls the game's own
   notice wrapper (`0x2e961a0`) on the game thread with `GameActorID = 0x1fffff` and the stand-in's `double[3]`
   position (for example, caution noise, radar baggage, or damaged-at-position). This is the **least invasive
   in-process test** for making MULEs, soldiers, and BTs turn, investigate, walk to (`WalkKnowledgeSegment`), or fire
   at a world position (`AIBodyGoalDSShoot` mode `2`), skipping both `AIFaction` and `DSAIVisualSensor`. Risks and
   limits: once chase, melee, gunfire, or catch logic runs, `DaemonPlayerInfo`, `DaemonGroupMuleCombat`, MULE melee,
   Warriors combat, and BT catchers read `GetLocalPlayer()` (`0x7bc7568`) and snap back to the local porter or stall;
   the caller must also pass an `EDSKnowledgeType` handled by that enemy's `EDSNoticeAndKnowledgeCharacterType`.
3. **Attach a DS visual stimulus (`AIManager + 0x3c398`) and `Entity + 0x314` `GameActorID` to
   `DSPlayerAKukanEntity`.** Attempts to let `DSAIVisualSensor` (`0x2e4f220` -> `0x2e5fa40`) see the body natively.
   High risk: `0x2e5fa40` rejects any `GameActorID` whose type (`>> 13`) is not `0` (`Player`), `3` (`Baggage`), `9`
   (`Cart`), or `15/16/32` (vehicle). An unregistered ID returns null from `DSGameActorManager` (`0x22fa980`),
   breaking `CheckGameActor` (`0x2f06270`) and risking null dereferences; reusing the local porter's ID redirects
   targeting to the local porter; registering a fake `Player` actor risks bad downcasts to `DSPlayerEntity`
   (`DSPlayerAKukanEntity` lacks player-state, life, and controller components).
4. **Client-owned targeting (simulate the enemy in the targeted player's own game).** Keeps the existing model from
   [boss-trap-options.md](../docs/design/boss-trap-options.md#targeting-pathing-and-awareness) for combat, damage, and
   catches, optionally paired with Option 2 when a host-owned enemy only needs to investigate a partner's position.
   Lowest crash and gameplay risk for MULE melee, cargo theft, soldier gunfire hits, and BT catches, because the
   targeted player already is `GetLocalPlayer()` in their own process and `DSPlayerAKukanEntity` cannot take
   `MsgDamage` or be caught anyway.

**Recommendation:** Do not invest in `AIFaction` overrides before testing whether camp enemies even use `AIFaction` in
normal play. For an in-process targeting prototype, **Option 2** (injecting a position-only notice via `0x2e961a0` /
`0x2ea05a0` on `AI + 0x3ad8`) is the least invasive path to test whether MULEs, soldiers, and BTs will walk to and
engage a stand-in body's location; for full melee, damage, and catches, combine or fall back to **Option 4**.

## Next live probe

### Step 1: Run existing commands on a live camp MULE (plus a spawned MULE)

1. `godmode on`
2. `puppet.double crowd 1` (creates stand-in `body 1`)
3. Stand near a naturally placed **camp MULE** while undetected, and optionally spawn a second MULE (`spawn mule 1 X Y`)
   nearby for side-by-side comparison.
4. Run `targetinfo 4` **while the camp MULE is idle** (record `faction`, `findex`, `hostileto`, `alert`, `target`, and
   threat-record count for both the camp MULE and the spawned MULE).
5. Step into the camp MULE's line of sight / Odradek sensor zone until it actively alerts and chases the porter, then
   run `targetinfo 4` **again**.
   - **Expected outcome:** confirms whether a live, actively chasing camp MULE still has `findex = 1` / all-zero
     `hostileto` and `0` Decima threat records at `AI + 0xe50` (proving `DSAINoticeAndKnowledge` drives the chase).
   - If the camp MULE instead has a hostile `AIFaction` that the spawned MULE lacked, immediately run
     `aitarget GROUP 1` against the camp MULE's group to see whether `0x2518030` accepts `body 1` or only a hostile
     faction.

### Step 2: New read-only lab command (proposed `aiinfo` or `targetinfo` extension)

Add a read-only diagnostic command (game thread, no memory writes) that logs:

1. **Global `AIFaction` table** from `AIManager` (`*(image + 0x7be0d38)`) -> `+0x10` (`AIManagerResource`):
   - Pointers for `DefaultFaction` (`+0x70`), `NeutralFaction` (`+0x78`), and `EnemyToAllFaction` (`+0x80`).
   - Every entry in `Factions` (`+0x60` count, `+0x68` pointer array): `i`, pointer, `Name` (`+0x20`), `ShortName`
     (`+0x30`), `index` (`+0x28`), and 16 hostility bytes (`+0x6c..+0x7b`).
2. **Per-body actor and proxy identity** (for `body 0` porter, `body 1` stand-in, and each sampled enemy):
   - `Entity + 0x314` (`GameActorID & 0x1fffff`), decoded `EDSGameActorType = id >> 13` and slot `id & 0x1fff`.
   - `Entity + 0x170` proxy vtable RVA (verify `0x3f3be00` on porter/MULE vs `0x3d4aa40` on `DSPlayerAKukanEntity`).
   - Presence of that entity's `GameActorID` in `AIManager + 0x3c398` (DS visual stimuli) vs its `+0x170` proxy in
     `AIManager + 0x88` (base Decima visual stimuli).
3. **Per-AI knowledge state** (for an idle camp MULE, an actively chasing camp MULE, a spawned MULE, and — when
   available — a soldier and a BT):
   - `AI + 0x118` and `*(AI + 0x180)` (`K + 0`), confirming both match the enemy's `Entity + 0x170`.
   - `AI + 0x3ad8` (`DSAINoticeAndKnowledge*`) and `AI + 0x3a70`: `EDSNoticeAndKnowledgeCharacterType` value.
   - Active entries in `NK + 0x568` (stride `0x80`, bit 0 of `+0x78` set): `+0x18` `EDSKnowledgeType`, `+0x20`
     `double[3]` position, `+0x40` elapsed time, `+0x68` target `GameActorID & 0x1fffff`, plus the current notice
     summary at `NK + 0x698`.

Running that read once while a camp MULE is idle and once while it is chasing the porter will capture the exact
`EDSKnowledgeType` values the game uses for visual detection and radar pings, giving the exact parameters for a
subsequent Option 2 (`0x2e961a0` / `0x2ea05a0`) notice-injection experiment.

## Unknown

- What `AIFaction` entries exist at runtime in `AIManagerResource + 0x60/+0x68`, and whether naturally placed camp
  MULEs, soldiers (Warriors), or BTs (Gazers/Catchers) use a non-neutral `AIFaction` in `EntityResource + 0x68`.
- Whether `Entity + 0x314` on `DSPlayerAKukanEntity` is `0x1fffff` (unset) at runtime, and whether `DSPlayerEntity`
  populates `AIManager + 0x88` at all or only `AIManager + 0x3c398`.
- The exact caller chain from a MULE perimeter radar pole / Odradek ping to `DSKnowledge_RaderBaggage` (`0x3e131f8`)
  and whether that ping writes a `GameActorID` or only a world position.
- Which specific `EDSKnowledgeType` values make MULEs, soldiers, and BTs walk toward a position-only notice
  (`GameActorID = 0x1fffff`) without immediately falling back to `GetLocalPlayer()` (`0x7bc7568`).
- Whether `DSAIVisualSensor` still invokes its inherited base `vt[+0x28]` (`0x25475e0`) / `vt[+0x38]` (`0x25293f0`) on
  a `DSAIIndividual` tick, or skips them in favor of `vt[+0x20]` (`0x2e4f220`).
