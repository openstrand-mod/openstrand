# Enemy trap options research

Engineering reference for contributors implementing the missing enemy trap options listed in
[boss-trap-options.md](../docs/design/boss-trap-options.md). Status: **Planned**, 2026-11-25. This is static binary
research; no game ran for this note and no mod code accompanies it. The repository contains no game files or assets.

Target: DEATH STRANDING DIRECTOR'S CUT (PC), Steam build **13300582**, preferred image base `0x140000000`, `ds.exe`
SHA-256 `9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`. Every code and data address below is an
**RVA** (add the loaded image base) unless explicitly written as an object-relative offset (`+0xNN`). Terms follow
[GLOSSARY.md](../docs/GLOSSARY.md).

- [Summary](#summary)
- [1. Weapons per group for MULEs and soldiers](#1-weapons-per-group-for-mules-and-soldiers)
- [2. MULE speed, cargo theft and vehicle use](#2-mule-speed-cargo-theft-and-vehicle-use)
- [3. Health and damage for soldiers, MULEs, Higgs and gazers](#3-health-and-damage-for-soldiers-mules-higgs-and-gazers)
- [4. Higgs battle ring, phase, attacks and gold tar](#4-higgs-battle-ring-phase-attacks-and-gold-tar)
- [5. Quad reinforcements, hands radius and gazer density](#5-quad-reinforcements-hands-radius-and-gazer-density)
- [6. Soldier reinforcements (ReinforceMaxCount)](#6-soldier-reinforcements-reinforcemaxcount)
- [Implementation rules and shared constraints](#implementation-rules-and-shared-constraints)

## Summary

| Topic | Primary backing (RVA / field) | Per-group scope | Difficulty | Main risk or limit |
|---|---|---|---|---|
| 1. MULE / soldier weapons | `DSMuleConfig+0x20`, `actor+0x378`, `0x2bafaa0`, `0x293adb0` | Yes | S to M | Unregistered weapon ID crashes at `0x293a5c1` |
| 2a. MULE speed | `DSGroundMovementComponent+0x28c`, `+0x298` (`0x2dae790`) | Yes | M | `+0x298` is overwritten by walk tasks; `+0x28c` is not |
| 2b. MULE cargo theft | `0x2aac870` (`MuleType`), `0x2efd450` (baggage radar) | Partial | L | Exact HTN predicate for `MuleType=0` theft is data-driven |
| 2c. MULE vehicle use | `DSAIHTNPlannerDaemonGroupMuleVehicleUnion` (`0x2ea4900`) | Camp-only | XL | Camp-less MULEs return early (`MuleCP == NULL`) |
| 3a. Enemy health | `DSMuleUnitConfig+0x20`, Higgs `+0x158..+0x168`, gazer `+0x180` | Yes | M | MULE `+0x330` clamps to `actor+0xc0->MaxLife` (`0x2aa13ce`) |
| 3b. Enemy damage to porter | `0x271c150` (`DamageInfo+0x68`, `+0x88..+0x90`) | Yes (hook) | M | `DSAttackParameter` is shared globally; hook intake instead |
| 4. Higgs ring, phase, attacks, gold tar | `actor+0x130/+0x140`, `0x2fe3320`, `0x7bff310`; hunters `0x29b9180` | Yes | M to L | Gold tar belongs to hunters/catchers, not `DSHiggsConfig` |
| 5a. Quad reinforcements | `0x2a287e0` (`0x2a299b5`), `P+0xb0`, `D+0x50` | Yes (param copy) | M | Calls extra Quad catchers (`Type=1`), not BTs or MULEs |
| 5b. Hands radius | `0x29b8b50` (`radius`), `0x29c6c20` (`DSHunterAreaComponentResource+0x30`) | Yes | M | Two separate radii: tar puddle (`+0x30`) and chase (`+0x1d0`) |
| 5c. Gazer density | `DSGazerGameActorUnitResource+0x24`, `+0x70`, `0x29977c0` | Per unit | S to M | Shared across the BT unit; must restore on release |
| 6. Soldier reinforcements | `DSMuleGameActorUnitResource+0x78`, `unit+0x250`, `0x2b2dce0` | Per unit | S | `unit+0x250` never decrements; Cliff summon uses `+0x258` |

## 1. Weapons per group for MULEs and soldiers

MULEs, Demens and soldiers share the `DSMuleGameActor` class and equip weapons through the same two-slot
`DSMuleWeaponComponent` backed by the global `DSWeaponSystem`. Existing lab weapon overrides are noted in
[Locator, AI and equipment](../mod/game_offsets.md#locator-ai-and-equipment).

### Verified addresses and layouts

- **`EDSWeaponId` enum** (RTTI `0x4bd70c8`, size 1 byte, 93 values `0x00..0x5c`):

| Family | Verified `EDSWeaponId` values |
|---|---|
| MULE and Demens | `0x36` `StickyGun`, `0x3b` `EnemyAssaultRifle`, `0x3d` `MultiRod` (electric spear), `0x3e` `SlipGrenader`, `0x3f` `EnemyRubberAssaultRifle`, `0x4f` `DemensAssaultRifle`, `0x50` `DemensShotGun`, `0x51` `TrekkingPole`, `0x53` `EnemyGrenade`, `0x58` `DemensElectricalGrenade`, `0x5a` `MaserGun`, `0x5c` `RubberFixedGun` |
| WW1 soldiers | `0x40` `Ww1Rifle`, `0x41` `Ww1ShotGun`, `0x42` `Ww1Grenade`, `0x43` `Ww1MachineGun` |
| WW2 soldiers | `0x44` `Ww2SubmachineGun`, `0x45` `Ww2Rifle`, `0x46` `Ww2Missile`, `0x47` `Ww2SmokeGrenade`, `0x52` `Ww2MissileType2`, `0x54` `Ww2Grenade`, `0x56` `Ww2AirPlaneMachinegun`, `0x57` `Ww2HeavyMachinegun` |
| Vietnam soldiers | `0x48` `VietnamAssault`, `0x49` `VietnamAssaultWithGrenader`, `0x4a` `VietnamMachinegun`, `0x4b` `VietnamGrenade` |
| Afghan, Cliff and Higgs | `0x4d` `AfghanRifle`, `0x55` `AfghanGrenade`, `0x4c` `CliffRifle`, `0x5b` `CliffHandGun`, `0x3c` `HiggsAssaultRifle`, `0x4e` `HiggsKnife` |

- **`DSMuleConfig`** (RTTI `0x4c114a0`, size `0x38`): `+0x20` `Array<EDSWeaponId> InitWeaponIds` (`int32 count` at
  `+0x20`, `uint8* data` at `+0x28`), `+0x30` `bool DisableJavelin`.
- **`DSMuleGameActorUnitResource`** (RTTI `0x4c0dc60`, size `0x90`): `+0x58` `EDSMuleType MuleType`, `+0x60`
  `Ref<DSMuleConfig> MuleConfig`, `+0x68` `Ref<DSMuleUnitConfig> MuleUnitConfig`, `+0x78` `int32 ReinforceMaxCount`.
- **`DSMuleGameActorLocator`** (RTTI `0x4c0da70`, size `0x110`): `+0xb0` `CustomUnitResource`, `+0xb8`
  `CustomMuleConfig`, `+0xe8` `bool IsDefaultDriver`, `+0x108` `MuleUnitConfigOverride`.
- **`DSWeaponParameter`** (RTTI `0x4bde4f0`): `+0x20` `uint8 Id` (`EDSWeaponId`), `+0x80` `EntityResource`, `+0x148`
  `Array Magazine`.
- **`DSWeaponSystem`** global pointer at `0x7beb0f8`: `+0x10` `int32 count`, `+0x18` `DSWeaponParameter**`.
- **`DSMuleWeaponComponent`** (RTTI `0x4c12540`, vtable `0x3dba588`): `+0x68` weapon slot array (2 slots).

### How the game chooses and equips a unit's loadout

1. **Config selection (`DSMuleGameActor::Setup @ 0x2aae2d0`, `0x2aae378..0x2aae39a`):** stores `DSMuleConfig*` at
   `actor+0xb8`. It takes `setup+0x58` when non-null (from `locator+0xb8` or the caller), otherwise falls back to
   `actor->unit (+0x10) -> resource (+0x80) -> MuleConfig (+0x60)`.
2. **Loadout copy (`0x2aae543..0x2aae609`):** calls `DSMuleGameActor::GetMuleType @ 0x2aac870(actor)`.
   - If `MuleType == 2` (Demens) and `actor+0x378` (`Array<EDSWeaponId>`) is empty, it pushes `0x4f`
     (`DemensAssaultRifle`) as a fallback (`0x2aae543..0x2aae58c`).
   - Otherwise it copies `config->InitWeaponIds` (`+0x20/+0x28`) byte-for-byte into `actor+0x378` (`0x2aae58e..0x2aae609`).
   - It zeroes `actor+0x388` (active weapon slot index).
3. **Realization (`DSMuleGameActor::vt[+0x108] @ 0x2ac07c0`, `0x2ac08b8..0x2ac08f9`):** looks up
   `DSMuleWeaponComponent` on the realized entity and calls `vt[+0x60]` (`0x2afcb20` -> `0x2bafaa0(comp, &actor+0x378,
   actor+0x388)`).
4. **Slot equip (`0x2bafaa0` -> `0x293adb0` -> `0x293a580`):** `0x2bafaa0` loops over the component's slots (`vt[+0x58]`,
   2 slots at `comp+0x68`) and calls `0x293adb0(*(0x7beb0f8), slot, weaponId)`. `0x293adb0` linearly scans
   `DSWeaponSystem+0x18` (`count = +0x10`) for `param->Id (+0x20) == weaponId` and tail-calls `0x293a580(slot, param)`.
5. **Unregistered ID crash (binary-proven):** if `weaponId` is not present in `DSWeaponSystem+0x18`, `0x293adb0` passes
   `param = NULL` to `0x293a580`, which clears the slot via `0x29156e0` and then unconditionally reads
   `movzx eax, BYTE PTR [rbx+0x20]` at `0x293a5c1` with no null check. Passing an unloaded weapon ID crashes the game.
6. **Attack-type remap (`DSMuleWeaponComponent::MsgDSMuleAttack @ 0x2b2d6d0` -> `0x2b05ca0`):** tests bitmask `0x273` on
   `(weaponId - 0x44)` (`0x44, 0x45, 0x48, 0x49, 0x4a, 0x4d` — WW2, Vietnam and Afghan firearms) to remap attack type
   `3` to `1`. `DSMuleConfig+0x30` (`DisableJavelin`) is exposed to the HTN planner as `DsIsMuleDisableJavelin0`
   (`0x401603c`).

### Recommended implementation

1. **Resident weapon table check:** before applying any weapon option, walk `DSWeaponSystem` (`*(0x7beb0f8)`, count
   `+0x10`, array `+0x18`) and require an entry with `param->Id (+0x20) == weaponId` and `param->EntityResource (+0x80)
   != NULL`. Refuse any weapon ID whose parameter or entity resource is not resident in the current world or loaded
   scene.
2. **Per-group loadout application:**
   - **Pre-realization (preferred):** supply a mod-owned `DSMuleConfig` clone in `setup+0x58` when calling `0x2dcff20`
     (with `InitWeaponIds` set to 1 or 2 `EDSWeaponId` bytes and `DisableJavelin` set as requested), or overwrite
     `actor+0x378` before realization runs (`0x2ac07c0`). For Demens (`MuleType == 2`), writing `actor+0x378` before
     realization or setting `InitWeaponIds` avoids the `0x4f` fallback because the fallback only triggers when
     `actor+0x378` is empty.
   - **Post-realization swap:** look up `DSMuleWeaponComponent` (`0x4c12540`) on each group member's entity and call
     `vt[+0x60]` (`0x2afcb20`) with a temporary `{count, byte*}` `Array<EDSWeaponId>` and `activeSlot = 0`.
3. **Slot budget:** keep the existing weapon-slot expansion (`weaponslots` in `mod/muleat.h`) active when spawning large
   groups.

### Unknowns

- **Unknown:** which `EDSWeaponId` parameters beyond the four already checked live (`0x3d`, `0x3f`, `0x4f`, `0x50`)
  are resident in the Central Region open world without streaming a battlefield or boss Location first (requires a
  read-only dump of `*(0x7beb0f8)` in the open world and after `humanload`).
- **Unknown:** whether a MULE AI domain (`MuleType = 0` or `2`) has valid firing animations and HTN tasks for soldier
  heavy weapons (`0x46` `Ww2Missile`, `0x4a` `VietnamMachinegun`) or vice versa.

## 2. MULE speed, cargo theft and vehicle use

These three options sit on distinct layers: locomotion speed is a numeric multiplier in `DSGroundMovementComponent`,
cargo theft is gated by `MuleType` and HTN baggage-radar terms, and vehicle use requires a live camp actor
(`DSMuleCPGameActor`).

### 2a. MULE speed

#### Verified addresses and how the game uses them

- **`DSGroundMovementComponent`** (RTTI `0x4c60400`; resource `DSGroundMovementComponentResource @ 0x4c6aa50`, `+0x50`
  `float MaxSpeed`).
- **Velocity multiplier `+0x28c` (preferred):** initialized to `1.0f` (`0x3f800000`) in component init at `0x2da02bb`
  (next to `+0x290 = 1.0f` at `0x2da02c5`). Read and multiplied into movement speed and velocity at `0x2da5158`,
  `0x2da7bbb`, `0x2db1e1d` and `0x2db2f4d`. No other writer exists in the ground movement module (`0x2d90000..0x2dd0000`).
- **Walk-request multiplier `+0x298`:** initialized to `1.0f` at `0x2dac995` and multiplied into the final 3D movement
  vector at `0x2db1e2f..0x2db1e38` and `0x2db2fe9..0x2db2ffa`. Written through dedicated setter `0x2dae790(comp, float
  scale)` (`vmovss [rcx+0x298], xmm1; ret`), which is called from six sites: `0x2a5b83a`, `0x2b08c90`
  (`DSMuleDamageComponent::MsgEntityUpdate`), `0x2b251bb`, `0x2b498b0`, `0x2be41d0` and `0x2f0f45b`
  (`DSAIHTNPrimitiveTaskWalkSegment`, fed by `!ds_request_move_scale` at `0x2e5b5c7..0x2e5b5dd`). This is why earlier
  external gait writes were overwritten every tick ([The walk's gait](../mod/game_offsets.md#the-walks-gait-the-move-speed-request)).

#### Recommended implementation

- Look up `DSGroundMovementComponent` (`0x4c60400`) on each tracked MULE or soldier entity after realization and write
  the group's speed factor (for example `0.5f..2.0f`) to `comp+0x28c`, restoring `1.0f` on release.
- Fallback if a live probe finds an external writer to `+0x28c` outside `0x2d90000..0x2dd0000`: detour `0x2dae790`
  and multiply `xmm1` by the owning entity's group speed factor for tracked trap entities only, passing untouched values
  for all other actors.

#### Unknowns

- **Unknown:** whether any animation root-motion clamp or foot-IK limiter caps effective sprint speed when `+0x28c` is
  set above `1.5f`.

### 2b. Cargo theft on/off

#### Verified addresses and how the game uses them

- **`DSMuleGameActor::GetMuleType @ 0x2aac870`** (176 callers across MULE AI and HTN): checks if `actor->locator
  (+0x18)` has a non-null override fact at `+0xc0` whose condition (`0x1afcc10(*(0x5794720), world, fact)`) is true; if
  so, it returns `2` (Demens), otherwise it returns `actor->unit (+0x10) -> resource (+0x80) -> MuleType (+0x58)`.
- **HTN MULE-type predicates:** `0x2ecb4e5` returns `GetMuleType(actor)` directly to the HTN planner; `0x2edd574`
  compares `GetMuleType(actor)` to an integer parameter; `0x2edd99d` and `0x2eedf27` branch on `MuleType` `3..4`
  (soldiers) versus `0..2` (MULEs and Demens) before querying the camp actor (`actor+0x374`).
- **Baggage radar daemon (`DSAIHTNPlannerDaemonGroupRaderBaggage @ 0x4c913b0`, vtable `0x3e18f40`):** `vt[+0x18]`
  (`0x2ef6930`) registers HTN term `0x2efd450`, which returns the baggage-radar range float
  `[(*(0x7bf29b8))+0x178]+0x24` as a double to the planner.
- **MULE Odradek and HTN terms:** `DSMuleOdradekComponent @ 0x4c15b60` (`MsgDsNotify @ 0x2b654a0` -> `0x2b4cef0`,
  `MsgEntityUpdate @ 0x2b654d0` -> `0x2b53bc0`) drives MULE cargo scanning. `DSAIHTNPlannerDaemonMuleCallTerm @
  0x4c8efa0` (`vt[+0x18] = 0x2ea5640`) registers the MULE HTN predicates referenced by the binary domain strings
  (`muleraderbaggagegroup`, `baggage_guard`, `sticky_gun_baggage`, `mule_chase_baggage_pickup`,
  `mule_notice_discovery_baggage_pickup`, `rob_truck_baggage`, `mule_notice_radar_baggage` around `0x40012b4..0x4006200`).

#### Recommended implementation

- **To disable cargo theft on a MULE group (two layers):**
  1. **Coarse mode (proven):** spawn the group with `MuleType = 2` (Demens) and assign non-lethal MULE weapons
     (`0x3d` `MultiRod`, `0x3f` `EnemyRubberAssaultRifle`) via section 1. This takes the Demens combat branch instead of
     the MULE cargo-theft branch, at the cost of Demens voice/combat aggression.
  2. **Per-group MULE mode (requires live probe):** hook the HTN baggage-radar term `0x2efd450` and return `0.0` when
     the querying HTN planner belongs to a tracked `steal=off` group, suppressing radar-driven cargo pursuit while
     keeping `MuleType = 0`.
- Do not zero `[(*(0x7bf29b8))+0x178]+0x24` globally because it affects every camp in the world.

#### Unknowns

- **Unknown:** whether returning `0.0` from `0x2efd450` alone prevents visual-sight cargo pickup
  (`mule_notice_discovery_baggage_pickup`, `mule_chase_baggage_pickup`, `sticky_gun_baggage`), or whether one or more
  additional predicates registered by `0x2ea5640` also report visible porter cargo to the HTN planner (the HTN domain
  graph lives in game data archives, not in `ds.exe`).

### 2c. MULE vehicle use

#### Verified addresses and how the game uses them

- **`DSAIHTNPlannerDaemonGroupMuleVehicleUnion @ 0x4c90260`** (vtable `0x3e14860`, inherits from
  `DSAIHTNPlannerDaemonGroupMuleCP @ 0x4c90190`):
  - Its update function `0x2ea4900` resolves the camp actor (`DSMuleCPGameActor`) via `0x22fa980(GameActorManager,
    *(daemon+0x28))` and **returns early at `0x2ea4dad` if `MuleCP == NULL`**.
  - When a camp exists, it calls `0x2b3e480(MuleCP, &vehicles)` (which queries `*(0x7bfecc0)` via `0x2f7e500` and checks
    vehicle flags `0x1800` at `0x2ea4a69`) and `0x2b3cde0(MuleCP, &pos)`.
- **Vehicle binding on the actor (`DSMuleGameActor::MsgPostCreateVehicleEntity @ 0x2ae7630` -> `0x2b066f0`):** checks
  `*(actor+0x3c0)+0xa84 & 1`, stores the vehicle's `GameActorId` at `actor+0xe20` and entity reference at `actor+0xe28`,
  sets bit `0x8` in `actor+0x120` and `actor+0xea4`, and boards the vehicle via `0x2b01d80`.
- **Camp locator flag:** `DSMuleGameActorLocator+0xe8` (`bool IsDefaultDriver`) marks camp riders who spawn in a truck.

#### Recommended implementation

- **Camp-less MULE traps (current `muleat` design):** refuse `vehicle=on` with a clear reason. Because camp-less MULEs
  have `actor+0x374 == invalid` and no `DSMuleCPGameActor`, `DSAIHTNPlannerDaemonGroupMuleVehicleUnion` (`0x2ea4900`)
  always takes its early return at `0x2ea4dad` and will never board nearby vehicles on its own.
- **Disabling vehicle use on camp-backed MULEs (if ever needed):** clear `IsDefaultDriver` (`locator+0xe8`) before spawn
  or suppress boarding in `0x2b01d80` for tracked actors.
- **Future path for `vehicle=on` on trap MULEs:** either spawn a MULE truck entity and deliver
  `MsgPostCreateVehicleEntity` (`0x4c61890`) to the driver actor with `*(actor+0x3c0)+0xa84 |= 1`, or attach the group
  to a live `DSMuleCPGameActor`. Both require separate vehicle-spawner research.

#### Unknowns

- **Unknown:** the exact factory function and resource requirements to spawn an open-world MULE truck entity with a
  valid `GameActorId` for `MsgPostCreateVehicleEntity` (`0x2b066f0`), and whether a boarded camp-less MULE can drive
  without a camp's `DSMuleCPGameActorLocator.Parkigs` (`+0x1c0`) or `DSPatrolPath`.

## 3. Health and damage for soldiers, MULEs, Higgs and gazers

Enemy health is stored per actor across all four families, while outgoing enemy damage to the porter converges in one
player intake function (`0x271c150`).

### 3a. Health (per-group `life` option)

#### MULEs and soldiers (shared `DSMuleGameActor`)

- **`DSMuleUnitConfig`** (RTTI `0x4c11560`, size `0x68`):

| Offset | Field | Type |
|---|---|---|
| `+0x20` | `MaxLife` | `float` |
| `+0x24` | `MaxStamina` | `float` |
| `+0x28` | `MaxSleepiness` | `float` |
| `+0x2c` | `MaxStrandAmount` | `float` |
| `+0x30` | `StaminaRecoveryRate` | `float` |
| `+0x34` | `SleepinessRecoveryRate` | `float` |
| `+0x38` | `StrandRecoveryRate` | `float` |
| `+0x3c` | `HeadshotMagnification` | `float` |
| `+0x40` | `EndureBulletLifeDamageAmount` | `float` |
| `+0x44` | `EndureBulletStaminaDamageAmount` | `float` |
| `+0x4c` | `MeleeDamageMultiplesFromBack` | `float` |
| `+0x50` | `MaxBlockAmount` | `float` |
| `+0x54` | `BlockRecoveryRate` | `float` |
| `+0x58` | `WarriorLifeRecoveryRate` | `float` |
| `+0x5c` | `DodgeProbability` | `float` |

- **Initialization (`DSMuleGameActor::Setup @ 0x2aae2d0`, `0x2aae3a1..0x2aae3d9`, `0x2aae50c..0x2aae538`):** resolves
  `actor+0xc0` (`DSMuleUnitConfig*`, priority: `locator+0x108` `MuleUnitConfigOverride` > existing `actor+0xc0` >
  `unit->resource+0x68`), then sets `actor+0x330 = MaxLife`, `actor+0x334 = MaxStamina`, `actor+0x340 = MaxBlockAmount`,
  and zeroes `actor+0x338` and `actor+0x33c`.
- **Live clamp (`0x2aa13ce..0x2aa13fd`):** clamps `actor+0x330` to `[0, actor+0xc0->MaxLife]` and `actor+0x334` to
  `[0, actor+0xc0->MaxStamina]`. Raising `actor+0x330` alone above `MaxLife` is immediately clamped back unless
  `actor+0xc0` points to a config with the scaled `MaxLife` and `MaxStamina`.
- **Incoming damage path:** `DSMuleDamageComponent::MsgDamage @ 0x2b020f0` (wrapped by
  `DSWarriorDamageComponent::MsgDamage @ 0x2b9f570` -> `0x2b861f0`) calls `vt[+0x158]` (`0x2af89f0`), which populates
  a hit record (`[rsi+0x00]` = life damage from `0x298c710`, `[rsi+0x04]` = stamina/consciousness damage from
  `0x298c3d0`) and queues it into `comp+0x50`; `0x2b5d400..0x2b5d437` subtracts from `actor+0x330` and `actor+0x334`.
- **Recommended implementation:** allocate a `0x68`-byte mod-owned copy of the unit's `DSMuleUnitConfig` per group,
  scale `+0x20` (`MaxLife`) and `+0x24` (`MaxStamina`) by `life / 100.0f` (and optionally `+0x28` `MaxSleepiness` so
  tranquilizers scale consistently), point `actor+0xc0` to the group copy (or install it via `locator+0x108` before
  `Setup`), and write `actor+0x330` and `actor+0x334` to the scaled maxima. Restore `actor+0xc0` to the original
  resource pointer before release, and free the copy only after all group members are released (never touch it after a
  world change). Because MULEs are typically knocked out via stamina (`+0x334`) while soldiers are defeated via life
  (`+0x330`), scaling both `+0x20` and `+0x24` handles lethal and non-lethal attacks uniformly.

#### Higgs

- **`DSHiggsConfig`** (RTTI `0x4cac550`, size `0x98`): `+0x40` `P1Life`, `+0x44` `P2Life`, `+0x48` `P3Life` (defaults
  `6000.0f` at `0x2fc2923..0x2fc2931`), `+0x60` `CqcDamage` (default `100.0f` at `0x2fc8f23`), `+0x64` `CqcStompDamage`
  (default `500.0f` at `0x2fc8f44`), `+0x68` `CryptbiosisRecoverLife` (default `100.0f` at `0x2fc6dad`).
- **`DSHiggsGameActor` fields:** `+0x154` `uint8 phase` (`0..2`, sentinel `3`), `+0x158` `float life`, `+0x15c`
  `int32 stamina`, `+0x160` / `+0x164` / `+0x168` `float` P1/P2/P3 max lives, `+0x16c` `int32` max stamina (loaded from
  `DSNpcCombatSettings` index `0x6a`), `+0x180` `DSHiggsConfig*`.
- **Damage scaling:** both `DSHiggsDamageComponent::MsgDamage @ 0x2fc8ce0` and `MsgDSHiggsTarryDamage @ 0x2fd8310`
  divide incoming damage by `DSNpcCombatSettings` index `0x69` (`0x2b7e470(0x2b7e290(*(0x7bf29b8)), 0x69)` at
  `0x2fd838f..0x2fd83c0`).
- **Recommended implementation:** after `Setup` and `SetPhase` (`0x2fe3320`), scale `actor+0x160`, `+0x164`, `+0x168`
  and `actor+0x158` by `life / 100.0f`. Because `DSHiggsGameActor` stores its own copies of the three phase maxima and
  the HTN life-percent predicate (`0x2ec78e0`) divides `actor+0x158` by `GetMaxLife` (`0x2fbecb0`), this is entirely
  per-actor and requires no config mutation.

#### Gazers

- **`DSGazerConfig`** (RTTI `0x4bf02b0`, size `0xc0`): `+0x48` `Ref<DSGazerCommonParameter> CommonParameter`, `+0x6c`
  `float MainLifeMax`, `+0x70` `float PartLifeMax`.
- **`DSGazerCommonParameter`** (`0x4bf0b00`) holds a per-difficulty array at `+0x50 + difficulty * 8` pointing to
  **`DSGazerDifficultyParameter`** (`0x4bf0a40`), which stores `+0x24` `float LifeRate`.
- **Initialization (`0x299e875..0x299e956`, called during `Setup` and mutation update `0x2995347`):** writes
  `actor+0x180 = MainLifeMax * LifeRate` and fills 9 part-life floats at `actor+0x184..+0x1a4` with `PartLifeMax`.
- **Incoming damage path:** `DSGazerDamageComponent::MsgDamage @ 0x29c3660` computes hit damage via `0x298c2e0` and
  `0x298c710`, queues `0x60`-byte hits into `comp+0xa8` (float damage at `+0x4c`), and `MsgEntityUpdate` (`0x29e7870` ->
  `0x29d68b0` -> `0x29e1a00`) drains them against `actor+0x180`.
- **Recommended implementation:** after actor creation, scale `actor+0x180` and `actor+0x184..+0x1a4` by `life / 100.0f`.
  No clamp back to `MainLifeMax` was observed on `+0x180` outside the init/mutation path `0x299e875`.

### 3b. Enemy damage to the porter (per-group `damage` option)

#### Verified addresses and how the game uses them

- **Attack data:** `DSAttackParameter` (RTTI `0x4bde8b0`) stores `+0x20` `uint16 Id` (`EDSAttackId`), `+0x24` `float
  Damage`, `+0x28` `float StaminaDamage`, `+0x2c` `float ConsciousDamage`, `+0x48` `float BloodDamage`, `+0x90`
  `uint64 AttackFlag`. Projectiles bind an attack ID via `DSProjectileParameter` (`0x4bde670`, `+0x38` `AttackId`).
- **Global multipliers:** `PlayerDifficultyConfig` (RTTI `0x4bc7ad0`) holds `+0x10` `LifeDamageRate`, `+0x14`
  `ConsciousnessDamageRate` and `+0x18` `StaminaDamageRate`. `DSNpcCombatSettings` (`0x4c1aaf0`) is fetched globally
  through `0x2b7e290(*(0x7bf29b8))` and indexed by `0x2b7e470(settings, index)`, with per-entity overrides stored on
  `DSNpcCombatSettingsComponent` (`0x4c1c6b0`, `+0x50`, written by `MsgDSSetCombatSettings @ 0x2b8a9f0`).
- **Unified player intake (`DSPlayerEntity::MsgDamage @ 0x2759760` -> `0x271bc00` -> `DSPlayerParamComponent::MsgDamage
  @ 0x2759ce0` -> `0x271bc60` -> `0x271c150`):**
  - `0x271bc60` resolves the attacker entity from `msg+0x28` via `0x245eaf0` (`0x271bfdc..0x271c033`) and stores it in a
    stack `DamageInfo` struct (`rbp-0x80`) at **`DamageInfo+0x68`** (`[rbp-0x18]`).
  - It computes the three damage channels (`0x271c09c..0x271c0cf`):
    - **`DamageInfo+0x88`** (`[rbp+0x08]`): life damage from `0x298c710` (`DSAttackParameter+0x24`).
    - **`DamageInfo+0x8c`** (`[rbp+0x0c]`): stamina damage from `0x298dfa0` (`DSAttackParameter+0x28`).
    - **`DamageInfo+0x90`** (`[rbp+0x10]`): consciousness damage from `0x298c3d0` (`DSAttackParameter+0x2c`).
  - It then calls **`0x271c150(rcx = *(paramComp+0x2e0), rdx = &DamageInfo)`** (`0x271c0e1`). `0x271c150` checks the
    porter godmode bits (`[rax+0x5c8] & 0x1000000` and `[rax+0x5cc] & 0x4000000` at `0x271c20c..0x271c22f`), resolves
    `DSAttackParameter*` at `DamageInfo+0x08`, and applies the three damage values.
- **Note on gazers:** gazers do not directly damage the porter's HP; they summon hunters (hands) which drag the porter
  into a catcher fight. Refuse `damage` on `gazer` (or document that it has no direct damage hit).

#### Recommended implementation

- **Detour `0x271c150(playerParamInner, DamageInfo*)`:**
  1. Read attacker `Entity*` from `*(Entity**)((char*)damageInfo + 0x68)` (note: `0x271c027` stores `rax + 0x20` as an
     intrusive ref, so subtract `0x20` when comparing against raw `Entity*` pointers, or compare directly against the
     entity's `+0x20` ref slot).
  2. Look up that entity in the spawn registry's active group table (works uniformly for MULEs, Demens, soldiers, Higgs
     and catchers).
  3. If the group specifies `damage != 100`, multiply the three floats at `DamageInfo+0x88`, `+0x8c` and `+0x90` by
     `damage / 100.0f` before forwarding to the original `0x271c150`.
  4. Leave `DSAttackParameter` and `PlayerDifficultyConfig` untouched so unrelated world enemies and falls are never
     affected.

#### Unknowns

- **Unknown:** whether projectile hits (rifles, launchers, grenades) resolve `DamageInfo+0x68` to the firing human's
  `Entity*` or to the projectile/weapon entity (`0x245eaf0` likely walks up the entity parent chain, which should be
  verified in one live probe with a logging hook on `0x271c150`).
- **Unknown:** whether `DSHiggsConfig+0x60` (`CqcDamage`) and `+0x64` (`CqcStompDamage`) route through `0x271c150` or
  subtract life directly during Higgs's Phase 2 Tarry boxing state.

## 4. Higgs battle ring, phase, attacks and gold tar

Existing Higgs lab creation is documented in [Higgs lab creation in the open world](../mod/game_offsets.md#higgs-lab-creation-in-the-open-world)
and [human-bosses-open-world.md](human-bosses-open-world.md).

### 4a. Battle ring (radius, point count and stage marks)

#### Verified addresses and how the game uses them

- **`DSHiggsConfig`** (`0x4cac550`): `+0x20` `Array<Vec3d> TeleportCandidates` (24 bytes per point), `+0x50`
  `Array<Vec3d> StageMarks`, `+0x30` `Array Facts`.
- **`DSHiggsGameActor::Setup`** (`0x2fc26ad..0x2fc284c`): copies `TeleportCandidates` into per-actor array
  **`actor+0x130` (`int32 count`) / `actor+0x138` (`Vec3d* data`)** and `StageMarks` into **`actor+0x140` / `+0x148`**.
- **HTN planner exposure (`DSAIHTNPlannerDaemonHiggsCallTerm @ 0x4c8f970`, `vt[+0x18] = 0x2ea77e0`):** registers 12
  Higgs HTN terms, including:
  - `0x2ec7cb0` (`0x2ec7db6`): returns `&actor+0x130` (`TeleportCandidates`).
  - `0x2ec7b60` -> `0x2fbf530`: returns `actor+0x148` (`StageMarks[0]`) if `actor+0x140 > 0`, else the actor's own
    position via `actor->vt[+0x18]`.
  - `0x2ec78e0` (`0x2ec79fe..0x2ec7a26`): returns Higgs's current life percentage (`int(life * 100 / maxLife)`).
  - `0x2ec7150`: returns `DSNpcCombatSettings` parameter by index (`0x2b7e470`).
  - `0x2ede8a0`: reads `bool` flag at `+0xc80` on `DSHiggsAiActionComponent` (`0x4cac0d0`); `0x2edfd40` -> `0x2fc6330`
    queries `DSHiggsVoiceControlComponent` (`0x4cad130`).
  - `0x2edba30`: reads `(actor+0x150 >> 5) & 1`.

#### Recommended implementation

- Populate `DSHiggsConfig+0x20` (`TeleportCandidates`) and `+0x50` (`StageMarks`) on a mod-owned config copy (or write
  directly into `actor+0x130/+0x138` and `actor+0x140/+0x148` after `Setup`, using the game's allocator or restoring the
  original pointers before actor destruction so the destructor frees cleanly).
- Generate `N` points (default `8`, configurable `3..32`) at the requested `ring` radius (default `12 m`) around the
  trap centre, snapped to ground (`groundz.h`), and place the arena centre in `StageMarks[0]`. This also backs custom
  drawn point lists directly.

### 4b. Phase selection

#### Verified addresses and how the game uses them

- **`DSHiggsGameActor::SetPhase @ 0x2fe3320(actor, uint8 phase)`:** sets `actor+0x154 = phase` (`0` = Gun phase, `1` =
  Knife / strand-parry phase, `2` = Tarry fistfight phase; `3` = uninitialized sentinel) and resets `actor+0x158` to the
  phase's max life (`+0x160` / `+0x164` / `+0x168`; phase `0` also resets stamina `+0x15c = +0x16c`).
- **Global initial phase (`0x7bff310`):** written by `DsHiggsGraphCommand_sExportedSetInitialPhase @ 0x2ff1620` (accepts
  `0..2`, else writes `0xff`). On the first `DSHiggsGameActor::Update` (`0x2ff0010..0x2ff0033`), when `actor+0x154 == 3`,
  the game calls `SetPhase(actor, *(uint8*)0x7bff310)`.
- **Weapons on init (`DSHiggsWeaponComponent::MsgEntityInit @ 0x2fcf7e0`, `0x2fcf8ba..0x2fcfa03`):** always requests
  the three-slot array `[0x3c HiggsAssaultRifle, 0x4e HiggsKnife, 0x00 None]`. As noted in
  [Human bosses streamed by Location](../mod/game_offsets.md#human-bosses-streamed-by-location-humanload), `0x3c` and
  `0x4e` are not loaded with his scene file alone, so stand-in weapon IDs must be substituted when they are absent from
  `DSWeaponSystem` (`0x7beb0f8`).
- **Phase 2 caveat:** Phase 2 (`Tarry`) expects the Beach fistfight minigame state (`MsgDSHiggsTarryDamage @ 0x4c64490`
  -> `0x2fd8310`, `PlayerHiggsTarryConfig @ 0x4bc7f50`, `DSUIHiggsFightGaugeHUDLogic @ 0x4cef2f0`). Only Phases `0` and
  `1` are full 3D open-world combat; refuse Phase `2` unless the Tarry boxing player state is separately investigated.

#### Recommended implementation

- Save `*(uint8*)0x7bff310`, write the trap's requested phase (`0` or `1`) immediately before spawning / first update
  (or call `0x2fe3320(actor, phase)` directly on the game thread right after creation), and restore `*(uint8*)0x7bff310`
  immediately afterwards so concurrent Higgs actors are unaffected.

### 4c. Higgs attacks and gold tar

#### Verified addresses and how the game uses them

- **Higgs attack and TarSettings fields (`DSHiggsConfig @ 0x4cac550`):**
  - `+0x30` `Array Facts` (read in `DSHiggsAiActionComponent::MsgEntityUpdate @ 0x2fdaa70`, `0x2fdabc5..0x2fdac98`, to
    drive AI behaviour flags).
  - `+0x68` `CryptbiosisRecoverLife`, `+0x6c` `TarCounterAttack` (read at `0x2fe8568`), `+0x70` `TarDodgeAttack`,
    `+0x78` `Array TarRates`, `+0x88` `Array TarAttacks`.
  - **Key finding:** `DSHiggsConfig`'s `TarSettings` govern **Phase 2 Tarry fistfight counter/dodge attacks**, not a
    "gold tar" visual or instant-kill toggle. `DSHiggsConfig` has **no gold-tar field**.
- **Where gold tar actually lives (BT Hunters and Catchers):**
  - **`DSHunterManagerResource`** (RTTI `0x4bf7200`, size `0x50`):
    - `+0x20` `NormalHunterResource` (variant `0`)
    - `+0x28` `BlockerHunterResource` (variant `1`)
    - `+0x30` `GoldHunterResource` (variant `2`, instant-kill gold hunters; death telemetry checks player flag
      `+0x37e & 1` at `0x28fd996..0x28fd9c4`)
    - `+0x38` `CatcherHunterResource` (variant `3`)
    - `+0x40` `HideoHunterResource` (variant `5`)
    - `+0x48` `EnableBlockerHunterFact`
  - **Hunter variant selector (`0x29b9180`, `0x29b91b1..0x29b91fe`):** reads `uint8 variant = *(setup+0x28)` and selects
    the matching resource pointer from `DSHunterManager+0x138` (`DSHunterManagerResource*`).
    - Direct hands spawn `0x29b8b50` hardcodes `variant = 3` (`CatcherHunterResource`) at `0x29b8beb`.
    - Catcher/gazer hunter spawn (`0x29b8eb6..0x29b8ef6`) sets `variant = 2` (`GoldHunterResource`) and `setup+0x29 = 1`
      (`mov WORD PTR [rbp-0x20], 0x102` at `0x29b8eba`) when the gold-hunter condition flag (`ah`) is set.
  - **`DSCatcherManagerResource`** (RTTI `0x4c004e0`, size `0xd0`): `+0x40` `AreaEffectParticleSystemGold` and `+0x48`
    `AreaEffectParticleSystem2Gold` (paired with normal `+0x28`/`+0x30` `AreaEffectParticleSystem` / `2`).
  - **`DSCatcherParameterBaseResource`** (RTTI `0x4bf72e0`): `+0x90` `EDSCatcherTarType TarType` (`0 = Normal`,
    `1 = TarBelt`), `+0xba` `bool IsBlackSamGameover`.

#### Recommended implementation

- **Higgs attack set (Phases 0 and 1):** Higgs's gun vs knife attack set is controlled primarily by **phase** (`0` vs
  `1`) and **equipped weapons** (`DSHiggsWeaponComponent`). Per-attack toggles inside a single phase (such as disabling
  teleporting or grenades) are governed by `DSHiggsConfig+0x30` (`Facts`), `DSHiggsConfig+0x20` (emptying or shrinking
  `TeleportCandidates` suppresses ring teleports), and `DSNpcCombatSettings` queried via `0x2ec7150`.
- **Gold tar / gold hunters (for hands and catcher fights, or paired with a Higgs arena trap):**
  - For a `hands` trap (`0x29b8b50`), override `setup+0x28` from `3` (`CatcherHunterResource`) to `2`
    (`GoldHunterResource`) when calling `0x29b9180` (or hook `0x29b9180` for mod-initiated calls) to spawn gold hunters.
  - For a catcher fight, set `P+0x90` (`TarType`) and `P+0xba` (`IsBlackSamGameover`) on the trap's private
    `DSCatcherParameterBaseResource` copy (see section 5a).

#### Unknowns

- **Unknown:** the exact condition that populates `ah` before `0x29b8eb6` (whether it reads `P+0xba IsBlackSamGameover`,
  a boss-mode flag, or a story fact) and which code path selects `DSCatcherManagerResource+0x40/+0x48`
  (`AreaEffectParticleSystemGold`) during a catcher fight.
- **Unknown:** the exact semantic mapping of `DSHiggsConfig+0x30` (`Facts[0..2]`) read in `0x2fdaa70`, and whether
  Higgs's native weapons `0x3c` and `0x4e` can be loaded cleanly outside the Beach boss scene.

## 5. Quad reinforcements, hands radius and gazer density

### 5a. Quad reinforcements

**Finding:** Quad reinforcements spawn **additional Quad catchers** (`EDSCatcherType == 1`) into the same catcher unit.
They do **not** call BTs (gazers) or MULEs. (`DSCatcherManagerResource+0x88` `SupportHunterEntityResource` is the
separate friendly white-tar helper system that throws weapons and blood bags to the porter.)

#### Verified addresses and how the game uses them

- **`DSCatcherBaseComponent::MsgDsAiAction @ 0x2a287e0` (`0x2a299b5..0x2a29a57`):**
  1. Dispatches on AI action hash **`0x4c00c6fb`**, which corresponds to `"BringOtherCatcher"` (hash+string records in
     `.data` at `0x4f3fc00` / string `0x4f3fc0c`, and `0x4f407b4` / string `0x4f407c0`).
  2. Reads `P = *(actor+0xf0)` (`DSCatcherParameterBaseResource*`) and `R = *(unit+0x80)`
     (`DSCatcherGameActorUnitResource*`).
  3. Initializes target count `ebx = P->AppeaingCount (+0xb0)`.
  4. **Quad-specific branch:** if `R->Type (+0x58) == 1` (`EDSCatcherType::Quad`), it fetches the active difficulty entry
     `D = 0x29be0f0(comp+0x60)` (`DSCatcherDifficultyParameterBaseResource*`) and computes:
     `target = min(P->AppeaingCount (+0xb0) + D->QuadAdditionalAppearingCount (+0x50), R->MaxInstanceCount (+0x20))`.
  5. Compares `target` against `live = 0x22f7b20(unit)`. If `live < target`, it loops `target - live` times calling
     `0x29fafb0(*(0x7bee060), entity+0xc8, R->Type (+0x58), 0, source=2)`.

#### Recommended implementation

- **Per-trap parameter copy (preferred, shares gap 8's private `DSCatcherParameterBaseResource` copy):**
  - To disable Quad reinforcements (`reinforce=off`): set `P->AppeaingCount (+0xb0) = 1` and
    `D->QuadAdditionalAppearingCount (+0x50) = 0` on the trap's private parameter/difficulty copies.
  - To set a specific reinforcement total `N`: set `P->AppeaingCount = 1`, `D->QuadAdditionalAppearingCount = N - 1`,
    and verify `R->MaxInstanceCount (+0x20) >= N` (saving and restoring `R+0x20` if raised).
- **Hook alternative:** detour `0x29fafb0` and intercept calls with `source == 2` (`[rsp+0x20]` / 5th arg) when the
  active fight belongs to a tracked trap, allowing or blocking up to the trap's configured extra-Quad cap.

### 5b. Hands radius

**Finding:** Hunter hands have **two distinct radii** in the binary: the tar-puddle radius where hands pull the porter
down, and the crowd/chase radius passed to `0x29b8b50`.

#### Verified addresses and how the game uses them

1. **Tar-puddle radius (`DSHunterAreaComponent`):**
   - **`DSHunterAreaComponentResource`** (RTTI `0x4bf98c0`, size `0x38`): `+0x20` `FadeInCurve`, `+0x28` `FadeOutCurve`,
     **`+0x30` `float Radius`**.
   - **`DSHunterDifficultyConfig`** (RTTI `0x4bf9560`, size `0x40`): `+0x24` `int32 MembersCountMin`, `+0x28` `int32
     SinkStartCountForCatcherBattle`, `+0x30` `float MoveSpeedRateForCatcherBattle`, **`+0x34` `float AreaRadiusRate`**.
   - **`DSHunterAreaComponent::MsgDsNotify @ 0x29e7f40` -> `0x29c6c20`:** on notify hash `0x774e987d`
     (`0x29c6c55..0x29c6cd3`), reads `resource->Radius (+0x30)`, multiplies by `float [msg+0x20]` (scale), stores
     `effectiveRadius` in the shared area struct at **`*(comp+0x68)+0x20`**, and writes `effectiveRadius * *(0x3baa3c0)`
     to entity model `+0x158` and `+0x15c`.
   - **`DSHunterAreaComponent::MsgEntityUpdate @ 0x29e7f60` -> `0x29d8f30`:** interpolates `comp+0x50` (current puddle
     radius) toward `*(comp+0x68)+0x20` via `FadeInCurve` and pushes `*(comp+0x68)+0x20 * *(0x3b9300c) * t` to shader
     parameter `0x64d7ee3e`.
2. **Crowd / chase radius (`0x29b8b50` argument):**
   - **`0x29b8b50(DSHunterManager* H, Vec3d* pos, float radius, bool flag)`** (called at `0x2a9f880` with `45.0f` from
     `0x3c1c704`): stores `radius` at `task+0x28` (`0x29b8c95`).
   - World task **`0x29b7460`** packs `radius` at `payload+0x40` (`0x29b78d3`) and dispatches notify `0x3e7ef13c` to
     `H+0x158` (`DSHunterCrowdComponent`).
   - **`DSHunterCrowdComponent::MsgDsNotify @ 0x29e7f70` -> `0x29c6cf0`** copies `payload+0x40` into local `+0x5c`
     (`0x29c6dea`) and calls `0x29b9300`, which sends notify **`0x18865cda`** (`0x29b9438..0x29b9481`) with that float
     to each spawned `DSHunterMemberComponent`.
   - **`DSHunterMemberComponent` (`0x29c7033..0x29c703c`)** writes that float directly into **`memberComp+0x1d0`**.

#### Recommended implementation

- When invoking `0x29b8b50` for a `hands` trap, pass the option's `radius` directly in `xmm2` to control the hunter
  crowd's chase boundary (`memberComp+0x1d0`).
- To scale the visible and physical tar puddle alongside it, either hook `0x29c6c20` on hash `0x774e987d` and multiply
  `float [rdx+0x20]` by `desiredPuddleRadius / resource->Radius`, or temporarily save and patch
  `DSHunterAreaComponentResource+0x30` (`Radius`) around the spawn and restore it immediately after `0x774e987d` runs.

#### Unknowns

- **Unknown:** the default numeric value of `DSHunterAreaComponentResource+0x30` (`Radius`) in live game data, and the
  exact interaction between `memberComp+0x1d0` and `DSHunterCrowdComponentResource+0x8c` (`OutsideDestroyDistance`) when
  `radius` is set below `10 m` or above `100 m`.

### 5c. Gazer density in a BT area

Existing BT area creation places `count` stray gazers on a ring (`btarea X Y Z R N` in `mod/btareas.h`). The binary
also controls how many gazers in a unit receive realized 3D bodies at once.

#### Verified addresses and how the game uses them

- **`DSGazerGameActorUnitResource`** (RTTI `0x4bf0670`, size `0x78`):
  - `+0x20` `int32 MaxInstanceCount` (inherited pool ceiling)
  - `+0x24` `int32 MaxEntityCount` (simultaneous realized-body cap)
  - `+0x58` `Ref<DSGazerConfig> DefaultConfig`
  - `+0x60` `Ref<DSGazerConfig> StrayConfig`
  - `+0x70` `float HighLODRange`
- **`DSGazerConfig`** (RTTI `0x4bf02b0`, size `0xc0`): `+0x8c` `WanderingRange`, `+0x90` `MovableRange`, `+0x98`
  `NoChangeToHighLODRange`.
- **Priority score (`DSGazerGameActor::Update`, `0x2995c81..0x2995d02`):** reads `R+0x70` (`HighLODRange`) into `xmm0`,
  adds a hysteresis constant `*(0x3b9c178)` when already realized (`actor+0x24 != 0`), compares against `actor+0x204`
  (distance to the porter), and writes `HighLODRange - distance` (or a negative sentinel if out of range or culled by
  bit `1` of `actor+0x1b4`) into **`actor+0xb4`**.
- **Realization cap (`DSGazerGameActorUnit` update `0x29977c0..0x2997ec1`):**
  1. Iterates all active `DSGazerGameActor`s in `unit+0x48` (count `unit+0x40`), skipping inactive (`+0x20 == 0`) or
     culled gazers (`0x29978a4..0x29979a6`).
  2. Collects `(actor*, actor+0xb4)` pairs (`0x2997919..0x2997993`) and quicksorts them descending (`0x29979b2..0x2997a92`).
  3. Reads `R+0x24` (`MaxEntityCount`) via `0x22f78f0(unit)` (`0x2997a99`).
  4. Promotes at most `MaxEntityCount` closest gazers (with score `>= 0`) to LOD 2 (realized bodies, `0x2997b40..0x2997c0c`)
     and demotes any excess via `0x22f6ec0` (`0x2997bf0..0x2997bf9`).
- **Area spawn queue (`0x2997470`, `0x29975a1..0x29976df`):** spawns baked area gazers from `DSGazerManager`
  (`*(0x7bebec0)`) list `+0x1760/+0x1768` matching the current area ID via `0x29a30a0` -> `0x22fbdb0(GameActorManager,
  type=8, setup)`.

#### Recommended implementation

- **Custom BT area (`btarea`) density:** combine geometry (uniform Poisson/grid or concentric rings of `N` stray gazers
  inside `radius`, instead of a single perimeter ring) with `DSGazerGameActorUnitResource+0x24` (`MaxEntityCount`) set
  high enough to realize the requested count (up to `R+0x20` `MaxInstanceCount`, currently capped at 256).
- **Thinning or capping a native BT area:** temporarily lower `R+0x24` (`MaxEntityCount`) and/or `R+0x70`
  (`HighLODRange`) on the gazer unit resource while the trap is active, restoring both original values on release and
  forgetting the pointer on world change.

#### Unknowns

- **Unknown:** the practical frame-time and entity-pool limit for simultaneous LOD 2 gazers above the game's default
  `R+0x24` value in dense areas (requires a live performance check).

## 6. Soldier reinforcements (ReinforceMaxCount)

Soldier and MULE reinforcements share the `DSMuleManager` reinforcement pipeline, which enforces `R+0x78`
(`ReinforceMaxCount`) against a per-unit counter at `unit+0x250`. Cliff's own battle summon is a separate path.

### Verified addresses and how the game uses them

- **`DSMuleGameActorUnitResource`** (`0x4c0dc60`): **`+0x78` `int32 ReinforceMaxCount`**.
- **`DSMuleGameActorUnit`** (`0x4c0d9b0`): **`+0x250` `int32`** cumulative reinforcement count spawned for that unit.
- **Exported reinforcement spawners:**
  1. **`DSMuleManager::sRequestMuleReinforce @ 0x2b2dce0`** (registered as `"RequestMuleReinforce"` at `0x2ae8acb`,
     strings `0x3db8b48` / `0x3db8b70`): resolves `r12 = DSMuleGameActorUnit*` (either by `UnitResource*` via `0x22fac00`
     or the default unit at `0x2b2e014..0x2b2e07b`), reads `edx = unit+0x250` (`0x2b2e10a`) and `ecx = R+0x78`
     (`0x2b2e14d`). At `0x2b2e1d4..0x2b2e1dd`:
     - **`test ecx, ecx; js 0x2b2e1e3`**: any **negative** `ReinforceMaxCount` (such as `-1`) means **unlimited**.
     - Otherwise, if `(spawnedInBatch + unit+0x250) >= ReinforceMaxCount`, the spawn loop breaks immediately.
     - Each reinforcement is created via `0x2dcff20(unit, setup, &outId)` (`0x2b2e321`) and tracked in global lifetime
       arrays `0x7bf0fe0` / `0x7bf0fe8` / `0x7bf1058`. At the end (`0x2b2eafd..0x2b2eb06`), `unit+0x250` is updated to
       `edx + spawnedInBatch`.
  2. **`DSMuleManager::sRequestReinforceForEachRoute @ 0x2b2eb70`** (registered as `"RequestReinforceForEachRoute"` at
     `0x2ae89df`, string `0x3db8b28`): enforces the exact same `R+0x78` (`< 0` unlimited) and `unit+0x250` cap
     (`0x2b2edaa..0x2b2eecb`) and updates `unit+0x250` at `0x2b2f9cf`.
  3. **Getter `0x2b2d080`** (`0x2b2d093..0x2b2d0a9`): returns both `unit+0x250` and `R+0x78`.
- **Lifetime cleanup (`0x2b2a0f0..0x2b2a53f`):** ticks down timers in `0x7bf1058` and releases expired reinforcement
  actors via `0x22fbd10` (`0x2b2a3fe`). **Binary-proven caveat:** `0x2b2a0f0` **never decrements `unit+0x250`**;
  `unit+0x250` is a cumulative spawned count, not a live-alive count.
- **Cliff's summon path is separate (`Cliff_RequestSummonWarriors @ 0x2ff1520` -> `0x2fe1140`):** checks
  `DSNpcCombatSettings` index `0x63` (`0x2fe1191..0x2fe11aa`), Cliff's summon cooldown `[rbx+0xcc]` (`0x2fe11b0`), and
  counts alive warriors in Cliff's camp/unit (`rax+0x4c0/+0x4c8`) against **`CliffComponent+0x258`** (`0x2fe1266`). It
  does **not** read `R+0x78` (`ReinforceMaxCount`).

### Recommended implementation

1. **Snapshot before editing:** when a soldier or MULE trap sets `reinforce` (count `0`, `1..N`, or `unlimited`), save
   the original `R+0x78` (`ReinforceMaxCount`) and `unit+0x250` on the target `DSMuleGameActorUnitResource` /
   `DSMuleGameActorUnit`.
2. **Apply option:**
   - `reinforce=off` (`0`): write `R+0x78 = 0`. Both `0x2b2dce0` and `0x2b2eb70` break on iteration 0 because
     `(0 + unit+0x250) >= 0`.
   - `reinforce=N` (`N > 0`): reset `unit+0x250 = 0` at trap activation (so prior waves do not starve the new cap) and
     write `R+0x78 = N`.
   - `reinforce=unlimited`: write `R+0x78 = -1` (triggers the `js` bypass in both spawners).
3. **Cliff summons:** if a trap spawns Cliff and wants to cap or disable his own soldier summons, save and patch
   `CliffComponent+0x258` (`0` to disable, `N` for max simultaneous summoned soldiers) separately from `R+0x78`.
4. **Restore on release:** restore the saved `R+0x78` (and `CliffComponent+0x258` if touched) when the trap releases,
   and forget all pointers immediately on a world change.

### Unknowns

- **Unknown:** whether a camp-less soldier trap (spawned via `warriorat` without a battlefield `DSPatrolPath` script
  calling `RequestMuleReinforce`) ever calls `0x2b2dce0` autonomously, or whether the mod must trigger reinforcement
  waves itself (either by calling `0x2b2dce0` with a loaded `DSPatrolPath` or via the registry's `respawn` / `cleared`
  wave logic in [boss-trap-options.md](../docs/design/boss-trap-options.md#lifetime-and-respawn)).

## Implementation rules and shared constraints

Every implementation above must follow the rules in [boss-trap-options.md](../docs/design/boss-trap-options.md#goal-and-rules)
and `AGENTS.md`:

- **Undo on release, forget on world change:** every patched resource field (`DSMuleUnitConfig`, `DSHiggsConfig`,
  `DSCatcherParameterBaseResource`, `DSHunterAreaComponentResource+0x30`, `DSGazerGameActorUnitResource+0x24/+0x70`,
  `DSMuleGameActorUnitResource+0x78`, global `0x7bff310`) is saved before first write, restored when the last group
  using it releases, and forgotten without writing if the world tears down first.
- **No silent crashes on missing resources:** always check `DSWeaponSystem` (`0x7beb0f8`) before applying any
  `EDSWeaponId` (section 1) and never pass an unregistered ID to `0x293adb0` / `0x293a580`.
- **Mutant coverage (`AGENTS.md` rule 4):** each memory-writing option (weapon override, `+0x28c` speed write, `0x271c150`
  damage hook, `DSMuleUnitConfig` clone, Higgs ring/phase, Quad reinforcement cap, hands radius, gazer cap, `R+0x78`
  cap) needs a corresponding `MUTANT_*` guard in the game-free unit test suite when built.
- **Live verification order:** before enabling any option in `mod/trapopts.h`, run read-only live probes to settle the
  explicit unknowns above (resident open-world `EDSWeaponId` list in `0x7beb0f8`, `DamageInfo+0x68` entity resolution
  for projectiles in `0x271c150`, `0x2efd450` vs sight cargo theft, `DSHunterAreaComponentResource+0x30` default value,
  and `+0x28c` stability across walk tasks).
