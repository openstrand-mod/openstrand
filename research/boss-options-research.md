# Boss trap options: executable controls

Engineering reference for contributors implementing the missing boss options specified in
[Boss trap options](../docs/design/boss-trap-options.md). It locates the executable functions, reflection layouts and
runtime fields behind five missing option families—per-trap boss health, non-lethal catches (`mercy`), calm bosses and
engage distance, whale behaviour choice, and tar radius with per-trap weather—explains how the game uses each mechanism,
proposes a concrete mod implementation for each, and lists what remains unknown. Status: **Planned** (2026-11-25). This
is static research; none of the proposed hooks or runtime writes have run in a game. The repository contains no game
files.

Target executable: DEATH STRANDING DIRECTOR'S CUT (PC), Steam build 13300582, `ds.exe` SHA-256
`9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`. All addresses are RVAs; add the loaded image base
(preferred `0x140000000`). Action and notification hashes follow the executable's CRC32C convention (initial value `0`,
no final complement, bit 31 cleared; implemented at `0x190fe50` for C strings and `0x190d040` for engine strings). No
mod code changes accompany this note. Prior layout notes live in [game_offsets.md](../mod/game_offsets.md),
[Holding a whale near an anchor](whale-hold.md) and [Several bosses at once](multiple-bosses.md).

- [Shared architecture: private parameter copy per trap](#shared-architecture-private-parameter-copy-per-trap)
- [1. Boss health per trap](#1-boss-health-per-trap)
- [2. Non-lethal catches (`mercy`)](#2-non-lethal-catches-mercy)
- [3. Calm bosses and engage distance](#3-calm-bosses-and-engage-distance)
- [4. Whale behaviour choice](#4-whale-behaviour-choice)
- [5. Tar radius and per-trap weather](#5-tar-radius-and-per-trap-weather)
- [Static evidence and reproduction](#static-evidence-and-reproduction)

## Shared architecture: private parameter copy per trap

Three of the five areas below—`life` (for octopus, quad, whale and ghost), `weather` (`IsDisableWeatherControl`) and
`tar` (`ActiveAreaDistance`)—all read from the same 0xc0-byte reflected resource, `DSCatcherParameterBaseResource`
(RTTI `0x4bf72e0`, size `0xc0`).

When `DSCatcherManager` starts a fight (`0x2a6dbf8..0x2a6dc24`), it resolves the fight's parameter pointer `P` from
`T+0x88` (`DSCatcherTerritoryResource::OverraideParameterResource`) if non-null, otherwise from `T+0x70 -> +0x60`
(`DSCatcherResource::ParameterResource`), and stores `P` on the spawned catcher actor at `actor+0xf0`. When
`DSCatcherBaseComponent::MsgSetGameActorId` (`0x2a91d10` -> `0x2a53790`) calls virtual `+0x58` (`0x2a52ad0`), the
component replaces its default `comp+0x60` with `*(actor+0xf0)` if non-null (`0x2a52e9f..0x2a52ebc`). For a titan,
`DSCatcherTitanComponent::MsgSetGameActorId` (`0x2a54210`) forwards `*(actor+0xf0)` to `DSCatcherTitanDamageComponent`
in `MsgDsNotify` `0x503d5593` (`0x2a301f0`).

Key fields of `DSCatcherParameterBaseResource` (`0x4bf72e0`, size `0xc0`):

| Offset | Type | Reflected name | Role |
|---|---|---|---|
| `+0x20` | `f32` | `ActiveAreaDistance` | Fight polygon radius (overrides `T+0x80` in `0x2a00ab0`) and per-catcher abandon distance (`0x2a576c5`) |
| `+0x24` | `f32` | `MimimumSpawnDistance` | Minimum spawn offset from porter during fight setup (`0x2a01d8f`, `0x2e69f10`) |
| `+0x38..+0x58` | 5 × `ptr` | `VeryEasyParameter` .. `VeryHardParameter` | `DSCatcherDifficultyParameterBaseResource*` (`0x4bfaa60`, size `0xa0`); `+0x20` `LifeScale`, `+0x24` `SubLifeScale`, `+0x28` `DamageCorrectionScaleForPlayer` |
| `+0x60` | `f32` | `MaxLife` | Base full life for `DSCatcherBaseComponent` catchers (not used by titan) |
| `+0x64` | `f32` | `MaxSubLife` | Base sub-life (`0x29be4a0`) |
| `+0x90` | `enum` | `TarType` | `EDSCatcherTarType` (`0x4bf46d8`): `0` `Normal`, `1` `TarBelt` |
| `+0xb5` | `bool` | `IsBossMode` | Enables boss-mode weather clear (`0x2a57e06`) and manager boss flag `C+0xc8` |
| `+0xb7` | `bool` | `IsDisableWeatherControl` | Suppresses per-catcher rain request and clear (`0x2a57206`, `0x2a57e06`, `0x2a291a5`) |
| `+0xbb` | `bool` | `IsSpawnAtEvent` | Copied to manager `C+0xc9` on first fight; enables manager-level forced rain (`0x2a8bfba`) |
| `+0xbc` | `bool` | `IsDisableCrater` | Sets bit 0 of the annihilation record at `0x2a00863` |
| `+0xbd` | `bool` | `IsForceDisableChiralWall` | Disables the chiral wall entity when `C+0xc8` is set (`0x2a76870`) |

Cloning the 0xc0 bytes of the kind's live `DSCatcherParameterBaseResource` into a mod-owned aligned buffer per trap (and
keeping it alive until the trap's fights are released or the world changes) lets each trap set `MaxLife`,
`IsDisableWeatherControl` and `ActiveAreaDistance` independently without mutating shared game resources. Because every
boss of one kind currently shares one kept territory `T`, swap `T+0x88` only for the duration of the fight request call
(restoring the original `T+0x88` immediately afterwards), or assign the private copy directly to `actor+0xf0` and
`comp+0x60` on the game thread once the fight's actor is created.

## 1. Boss health per trap

Catcher bosses use two completely different health systems—`DSCatcherBaseComponent` (octopus, quad, whale, ghost) and
`DSCatcherTitanDamageComponent` (titan)—and Higgs uses a third (`DSHiggsGameActor` + `DSHiggsDamageComponent`). A single
parameter field does not cover all three.

### Difficulty scaling helpers

| RVA | Signature / role | Binary evidence |
|---|---|---|
| `0x2e1ef10` | `int get_difficulty()` (0..4: VeryEasy..VeryHard) | Called by `0x29be0f0` |
| `0x29be0f0` | `Diff* get_diff_param(P)` | Returns `*(P + 0x38 + 8 * get_difficulty())` |
| `0x29be470` | `f32 get_effective_max_life(P)` | Calls `0x29be0f0(P)`; returns `P+0x60 * Diff+0x20` (or `P+0x60` if `Diff == nullptr`) |
| `0x29be4a0` | `f32 get_effective_max_sublife(P)` | Calls `0x29be0f0(P)`; returns `P+0x64 * Diff+0x24` |

### Octopus, quad, whale (and ghost): `DSCatcherBaseComponent`

`DSCatcherBaseComponent` (RTTI `0x4c00720`, vtable `0x3daf340`) normalizes its live health bar to `100.0f` and applies
`MaxLife * LifeScale` as a divisor on every hit:

| Step | RVA | Binary evidence |
|---|---|---|
| Entity init | `0x2a91ca0` -> `0x2a365e0` | Copies `DSCatcherBaseComponentResource+0x38` into `comp+0x60` and `comp+0x488` |
| Actor bind | `0x2a91d10` -> `0x2a53790` -> `vt[+0x58]` (`0x2a52ad0`) | Stores `comp+0x50 = actor`, `comp+0x58 = actorId`; sets `comp+0x138`, `+0x13c`, `+0x140` (full, current, displayed life) and `+0x144..+0x14c` (sub-life) to `100.0f` (`0x2a52b58..0x2a52b91`) unless restoring a saved `LIFE` block; overwrites `comp+0x60 = *(actor+0xf0)` if non-null (`0x2a52e9f..0x2a52ebc`) |
| Damage application | `0x2a91c50` -> `0x2a25a60` -> `0x2a68da0` | Loads `P = *(comp+0x60)` (`0x2a68e06`), computes `inv = 1.0f / 0x29be470(P)` (`0x2a68e56..0x2a68e5f`), converts hit damage via `dmg * 100.0f * inv` (`0x2a69184..0x2a691ae`), and subtracts from `comp+0x13c` (`0x2a691e1..0x2a6920e`) |

**How the game sets it per fight:** Each catcher resource or territory provides a `DSCatcherParameterBaseResource` whose
`MaxLife` (`P+0x60`) and difficulty `LifeScale` (`Diff+0x20`) set the effective HP pool; `comp+0x13c` always starts at
`100.0f` and drains to `0.0f`.

**Recommended implementation:** Give the trap a private copy of `DSCatcherParameterBaseResource` (section above) and
multiply `P+0x60` (`MaxLife`) by `life_pct / 100.0f` (clamped to `[0.1, 10.0]`). Install it on `T+0x88` during the
request (or on `actor+0xf0` and `comp+0x60` before damage is taken). This preserves the `0..100` HUD percentage bar,
honours the player's chosen game difficulty across all five levels without cloning the five difficulty sub-objects, and
works identically for octopus, quad, whale and ghost. Keep `comp+0x138/+0x13c` at `100.0f`.

### Titan: `DSCatcherTitanDamageComponent`

The titan does not have a `DSCatcherBaseComponent`. Its damage component (`DSCatcherTitanDamageComponent`, RTTI
`0x4c03350`, vtable `0x3dac080`) stores raw HP in its state block `S = *(comp+0x880)` and scales incoming main-body
damage by `comp+0x8e0`:

| Step | RVA | Binary evidence |
|---|---|---|
| Constructor | `0x29f31a0` | Initializes `comp+0x8e0 = 1.0f` (`0x29f33bd`) and `comp+0x8e4 = 10000.0f` (`0x29f33c8`) |
| Entity init | `0x2a922a0` -> `0x2a3f600` | Reads `DSCatcherTitanDamageParameter` from `*(comp+0x30)+0x20`; sets `S+0x50` (current) and `S+0x54` (full) to `MainLife` (`+0x20`) at `0x2a3f6dd..0x2a3f6e2`, and initializes 18 part entries (`S+0x5c + 12*i` current, `S+0x60 + 12*i` full) at `0x2a3f730..0x2a3f75a` |
| Actor bind & difficulty | `0x2a54210` -> `MsgDsNotify 0x503d5593` -> `0x2a301f0` | `DSCatcherTitanComponent::MsgSetGameActorId` sends `*(actor+0xf0)` (`P`) to `DSCatcherTitanDamageComponent::MsgDsNotify`. At `0x2a30327..0x2a3036a` it sets `comp+0x8e4` to the per-frame phase-skip cap `(min_phase_delta * MainLife) - eps`; at `0x2a305cd..0x2a305f4` it calls `0x29be0f0(P)` and sets **`comp+0x8e0 = 1.0f / Diff->LifeScale (+0x20)`**. **`P+0x60` (`MaxLife`) is ignored.** |
| Frame damage update | `0x2a5ec50` | At `0x2a5fa0c..0x2a5fa22`: `S+0x50 -= min(frame_sum * comp+0x8e0, comp+0x8e4)`. At `0x2a5fbcc..0x2a5fbe9`: clamps `S+0x50` to the active phase floor `phase->MinRatio * S+0x54 + eps`. Death check at `0x2a5fccf` (`0.0f >= S+0x50`). Part damage (`0x2a5ffbd..0x2a5ffd5`) subtracts directly from `S+0x5c + 12*i` without `comp+0x8e0`. |

**Recommended implementation:** Because `DSCatcherTitanDamageComponent` ignores `P+0x60`, either:
1. Clone both `P` and the active `DSCatcherDifficultyParameterBaseResource` (`Diff`) for the trap, scale `Diff+0x20`
   (`LifeScale`) by `life_pct / 100.0f`, and point `P+0x38 + 8*diff` at the private `Diff` copy before
   `MsgSetGameActorId` runs; or
2. Wait until `MsgSetGameActorId` has completed (so `0x2a301f0` has already written `comp+0x8e0`) and multiply
   `comp+0x8e0` by `100.0f / life_pct` on the game thread.

Option 2 requires no difficulty sub-object clone and keeps `S+0x50`/`S+0x54` ratios and phase-floor checks (`MinRatio *
S+0x54`) untouched; `comp+0x8e4` (the single-frame phase-skip guard) remains proportional to `S+0x54`. For the `parts`
option, scale both `S+0x5c + 12*i` and `S+0x60 + 12*i` (`i = 0..17`) by `parts_pct / 100.0f` after init (as `0x2a5ffbd`
does not apply `comp+0x8e0` to body parts).

### Higgs: `DSHiggsGameActor` and `DSHiggsDamageComponent`

| Step | RVA | Binary evidence |
|---|---|---|
| Actor init | `0x2fc2610` (`0x2fc2852..0x2fc2896`) | Copies `DSHiggsConfig` `P1Life`/`P2Life`/`P3Life` (`+0x40`/`+0x44`/`+0x48`; fallback `6000.0f` at `0x2fc2923..0x2fc2931`) to `actor+0x160`, `+0x164`, `+0x168` |
| Phase start | `0x2fe3320` (`SetPhase`) | Writes `actor+0x154 = phase` and initializes current life `actor+0x158` from `actor+0x160`, `+0x164` or `+0x168` |
| Damage application | `0x2fc8ce0` (`0x2fc8dc5..0x2fc8e74`) -> `0x2fea2e0` | Divides incoming weapon damage by the global difficulty curve `0x2b7e470(0x2b7e290(*(0x7bf29b8)), 0x69)` and subtracts directly from `actor+0x158` (`0x2fea2e0` clamps phase 2 to `1.0f` unless damage kind `+0x68 == 6`) |

**Recommended implementation:** After `higgsat` completes setup and phase selection, multiply `actor+0x160`,
`actor+0x164`, `actor+0x168` and `actor+0x158` by `life_pct / 100.0f` on the game thread.

### Unknowns (topic 1)

- Whether `DSCatcherTitanDamageComponent::MsgDsNotify 0x503d5593` can be re-sent mid-fight (for example if the player
  changes difficulty in the pause menu), which would overwrite a post-init `comp+0x8e0` edit unless backed by a private
  `Diff` copy or re-checked on tick.
- Whether `DSCatcherBaseComponent` HUD boss-bar rendering reads `comp+0x140` only or also `P+0x60` for any label or
  segment display.
- Whether `DSCatcherDifficultyParameterBaseResource+0x28` (`DamageCorrectionScaleForPlayer`) is the only multiplier for
  the separate `damage` option (not checked exhaustively here).

## 2. Non-lethal catches (`mercy`)

Godmode currently patches the byte jump at `0x2a2cb98` process-wide (see [Porter invulnerability for the
lab](../mod/game_offsets.md#porter-invulnerability-for-the-lab-godmode)). Note one correction to that earlier note:
`0x2a2cb91`/`0x2a2cb98` is inside **`DSCatcherBaseComponent::MsgDsNotify`** (`0x2a91c80` -> `0x2a2c860`), not
`MsgAnimationTextEvent`.

### Catch-to-kill pipeline for octopus, quad, whale and ghost

All four share `DSCatcherBaseComponent`'s capture state and eat handler:

1. **Grab contact (`comp+0x260`, `is_keep_clinging`):** The catcher's grab sensor (`0x2a79921`) sends `MsgDsNotify`
   `0x7c2b9495` (`comp+0x260 = 1`) or `0x18220ac2` (`comp+0x260 = 0`) to `DSCatcherBaseComponent`.
2. **Catch start (`MsgDsNotify 0x5e08b50a`, `0x2a2d289..0x2a2d49a`):** Requires `comp+0x260 != 0`. If `comp+0x263 != 0`,
   it first sends `MsgRequestPlayerInteractiveAction` (RTTI `0x4c62750`, vtable `0x3daa810`) with action code **`0xb`**
   (`+0x28`) and the catcher's weak entity reference (`+0x10`) to the porter to clear any previous interactive hold
   (`0x2a2d2e8..0x2a2d37f`), plus `0x615729cd`. It then sends `MsgRequestPlayerInteractiveAction` with code **`5`** to
   lock the porter into the catcher's grab, and sets `comp+0x261 = 1`.
3. **Porter interactive hold handler (`0x2841ca0` -> `0x27cbe20` -> `0x28d1f00`):** Jump table at `0x28d21ac` handles
   codes `0..0xb`:
   - Codes `0..0xa` (including `5`) record `holderActorId` at `[playerComp+0x570]` and start the grab state via
     `0x27cbcd0` and `0x2930ae0`.
   - Code **`0xb`** (`0x28d1f54..0x28d2049`) checks that the message's actor ID matches `[playerComp+0x570]`, calls
     `0x28c5540(playerComp)` to release the porter from the interactive hold, and clears `[playerComp+0x520] = 0`,
     `[playerComp+0x570] = invalid`, `[playerComp+0x574] = 0`, `[playerComp+0x578] = -1.0f`.
4. **Per-frame hold check (`Base::MsgEntityUpdate`, `0x2a573e4..0x2a574bd`):** Clears `comp+0x262 = 0` (`is_keep_drag`),
   queries `0x26eb610(porter, &holder, ...)`, and sets `comp+0x262 = 1` only if `holder == comp+0x48` and
   `comp+0x261 != 0`.
5. **Per-kind eat triggers:** Each kind's animation/AI component sends `MsgDsNotify` `0x7e5b7059` (sets `comp+0x262 = 1`
   at `0x2a2ca77`) and/or `0x1f3aa0f8` (the eat notification) to its own entity:

| Catcher kind | Sender component / function | RVA(s) sending `0x7e5b7059` / `0x1f3aa0f8` |
|---|---|---|
| Octopus | `DSCatcherOctpusBodyComponent::MsgAnimationTextEvent` (`0x2a1d7b0`) | Catch start `0x5e08b50a` at `0x2a1dc21`; eat `0x1f3aa0f8` at `0x2a1d87f`, `0x2a1ee58` |
| Quad | Quad anim-event handler `0x2a1f1a0` (vtable `.rdata:0x3db01b8`) and `DSCatcherQuadComponent::MsgDsAiAction` (`0x2a2bbd0`, action `0x2c25919d` at `0x2a2bc9c`) | `0x7e5b7059` at `0x2a1f77c`, `0x2a1f839`, `0x2a2bce8`, `0x2a2bd64`; `0x1f3aa0f8` at `0x2a1f7e6`, `0x2a1f8a4`, `0x2a2bd27`, `0x2a2beaf` |
| Whale | Whale anim-event handler `0x2a22970` (vtable `.rdata:0x3daf3e8`) | `0x7e5b7059` at `0x2a232f1`, `0x2a233c7`, `0x2a23c65`, `0x2a23d3b`; `0x1f3aa0f8` at `0x2a23365`, `0x2a2354f`, `0x2a23cd9`, `0x2a23ec9` |
| Ghost | `DSCatcherGhostComponent` (`0x2ab64a0`, `0x2ab6790`) | No separate eat handler; uses `DSCatcherBaseComponent` and ends once the porter is freed |

6. **Eat stage 1 (`Base::MsgDsNotify` `0x1f3aa0f8`, `msg+0x18 == 0`, `0x2a2cb91..0x2a2cd10`):** Tests
   `cmp BYTE PTR [rcx+0x262], 0` (`0x2a2cb91`) / `je 0x2a2d501` (`0x2a2cb98`). When held, it sets `C+0x2c0 = 0.001f`, calls
   `0x2a68440(C, 1, pos)`, sets GameState bit 17 (`Annihilation`, `0x20000`) via `0x2dce3d0`, sets `comp+0x26e = 1`,
   writes `**(msg+0x20) = 1` (telling the sender the eat succeeded), and sets `comp+0x74 = -2`.
7. **Eat stage 2 (`msg+0x18 == 1`, `0x2a2cbae` -> `Base::MsgEntityUpdate`, `0x2a57bb3..0x2a57df9`):** Stage 2 arms a
   countdown `comp+0x290 = 0.01f` (`0x3c23d70a`). When it expires, `MsgEntityUpdate` checks `P+0xba`
   (`IsBlackSamGameover`, `0x2a57c28`):
   - `0`: calls `0x2a003d0(C, actorId)` (voidout crater + ends fights) and deals lethal damage `0x12e` via `0x298bab0`
     (`0x2a57d65`).
   - `1`: triggers Game Over (reason `4`) via `0x341f840` (`0x2a57dab`).

### Catch-to-kill pipeline for titan

`DSCatcherTitanComponent` handles its lethal capture in `DSCatcherTitanComponent::MsgAnimationTextEvent` (`0x2a241d0`):

- Animation event ID **`1022` (`0x3fe`)** dispatches via the jump table (`0x2a25028`/`0x2a24ffc`) to **`0x2a24587`**.
- It checks animation tag `*(titan+0x268)+0x38` (initialized to `"Down"` at `0x2a3c01a..0x2a3c052`) and **`titan+0x214`
  bit 30 (`0x40000000`)** at **`0x2a245b5..0x2a245c0`**.
- If bit 30 is set, it calls **`0x341f840`** (Game Over, reason `4`, at `0x2a245fd`) and sends `Annihilating`
  (`0x33db880`) at `0x2a2464f`.
- If bit 30 is clear, it branches directly to `0x2a24659`, clearing the animation trigger without Game Over.

### Recommended per-trap implementation

Replace godmode's blunt byte patch at `0x2a2cb98` (or pair it cleanly with a scoped hook) with two fight-scoped hooks
gated on `mercy` for the keyed fight's `actorId`:

1. **Octopus, quad, whale and ghost (`DSCatcherBaseComponent::MsgDsNotify`, `0x2a2c860`):**
   - When `msg+0x10 == 0x1f3aa0f8` and `comp+0x58` belongs to a `mercy=true` keyed fight (or godmode is active):
     - If `msg+0x20 != nullptr`, write `0` to `*(u8*)(msg+0x20)` so the anim/AI sender knows the eat did not trigger.
     - Send `MsgRequestPlayerInteractiveAction` (vtable `0x3daa810`, code **`0xb`** at `+0x28`, weak ref to `comp+0x48`
       at `+0x10`—matching `0x2a2d2e8..0x2a2d37f`) to the porter entity via `0x235c990` so the porter is cleanly released
       from the interactive hold instead of remaining stuck in the catcher's mouth/claws.
     - Clear `comp+0x261 = 0` and `comp+0x262 = 0`, mark the message consumed (`msg+0x08 = 1`), and return without
       calling the original eat path (so `Annihilation` bit 17 and `comp+0x290` are never set).
     - Record a short per-trap grab cooldown (3–5 s) during which `0x5e08b50a` for that `actorId` is also suppressed,
       preventing immediate re-grab loops while the porter stands up.
2. **Titan (`DSCatcherTitanComponent::MsgAnimationTextEvent`, `0x2a245b5` or `0x2a241d0`):**
   - For a `mercy=true` keyed titan fight, clear `titan+0x214` bit 30 (`~0x40000000`) when event `1022` arrives (or hook
     `0x2a241d0` and skip the `0x341f840`/`0x33db880` call when event `1022` fires for that titan), letting execution
     continue at `0x2a24659`.

### Unknowns (topic 2)

- Whether sending `MsgRequestPlayerInteractiveAction` code `0xb` during `0x1f3aa0f8` leaves the porter standing cleanly
  on the ground/tar for all four base catcher kinds (octopus, quad, whale, ghost), or if quad/whale capture animations
  also expect a follow-up notify to exit their grab pose.
- Whether titan's swallow/grab animation before event `1022` already hides or locks the porter via a separate
  `MsgRequestPlayerInteractiveAction` call that must also be released with code `0xb` when bit 30 is cleared.
- Whether `mercy` should also block lethal non-eat damage hits or only catch/Annihilation kills (the design spec defines
  `mercy` as "a catch never kills").

## 3. Calm bosses and engage distance

### How catchers currently detect and engage the porter

Static inspection shows an important architectural difference from MULEs and gazers: **catcher bosses have no vision or
stealth detection cone.** Once a fight starts and the catcher spawns, its component reads the local porter's world
position directly every tick (`0x283ec70` or `0x23c60b0`) and publishes distance facts to its AI:

- **`DSCatcherBaseComponent::MsgUpdateAIFact` (`0x2a62970`):** Publishes `target_position` (`0x7bfb438`),
  `target_distance` (`0x7bfb448`), `catcher_area_radius` (`0x7bfb490`), `request_return` (`0x7bfb4a0`), `is_in_cutscene`
  (`0x7bfb4f8`, from `*(0x7bf6e88)`), `pv_mode` (`0x7bfb638`), and **`is_force_sleep` (`0x7bfb478`)** at
  `0x2a62b3d..0x2a62b62` (set when player flag `*(player+0x2b0) & 0x20000` is active and `comp+0x1a0 > 0`).
- **`DSCatcherQuadComponent::MsgUpdateAIFact` (`0x2a635d0`):** Also publishes `no_attack`, `no_dive`, `want_dive` and
  `start_hide`.
- **`DSCatcherTitanComponent::MsgUpdateAIFact` (`0x2a67990`):** Publishes `player_position`, `to_player_distance`,
  `to_player_heading`, `player_position_on_path`, `to_player_on_path_distance`, and **`disturbed_ai`**
  (`0x2a67a16..0x2a67a4b`, set when anim tag `*(titan+0x268)+0x3c` `"Dead"` is active or `*(0x7bf6e88)+0x8` bit 6
  Cutscene is set).

### What the existing distance parameters actually control

Two parameter pairs cited in [Boss trap options](../docs/design/boss-trap-options.md) do **not** act as passive-to-aggro
detection radii:

1. **`P+0x20` (`ActiveAreaDistance`) and `P+0x24` (`MimimumSpawnDistance`):** Read at fight setup (`0x2a01d8f..0x2a01d95`)
   to pick the spawn point (`0x2e69f10`), and in `Base::MsgEntityUpdate` (`0x2a576c5..0x2a5775b`), where exceeding
   `ActiveAreaDistance` from the fight center `comp+0x1b8` sets `comp+0x269 = 1` (`request_return`, making the catcher
   abandon the fight). They bound spawn placement and fight-abandon distance, not aggro start.
2. **Titan `DSCatcherTitanParameter` (`*(titan+0xdb8)`):** Passed to the titan's move helper (`helper+0xa0`) in
   `Titan::MsgEntityInit` (`0x2a3f4a9..0x2a3f55a`, `MsgDsNotify 0x3dee0fdc`):
   - **`+0x40` `DefaultStartMoveDistance` and `+0x44` `DefaultEndMoveDistance`:** Read in the move helper at
     `0x2a4b15d..0x2a4b169` (`0x2a4ad40`). At `0x2a4b3a3..0x2a4b3f2`, the helper computes squared distance from porter
     to titan and **skips walking while `dist² <= DefaultStartMoveDistance²`** (`jbe 0x2a4b4c7`), walking closer only
     when the porter is *farther* than `DefaultStartMoveDistance` and stopping inside `DefaultEndMoveDistance`. They are
     chase standoff thresholds, the inverse of an engage-when-close trigger.
   - **`+0x48` `NoMovePumpTarLevel`:** Compared against `titan+0x9c` in `Titan::MsgEntityUpdate` (`0x2a5d476`) to set
     `titan+0x214` bit 3 (`0x8`), which prevents walking (useful for the `rooted` option).
   - **`+0x50` `RapidEndMoveDistance` and `+0x54` `RapidTarLevel`:** Checked at `0x2a5e5b3..0x2a5e5c5`, setting
     `titan+0x214` bit 14 (`0x4000`).

### Per-entity AI sleep, suspend and pause controls

Every catcher entity carries `DSAIIndividualComponent` (RTTI `0x4c289a0`, deriving from `AIIndividualComponent`, RTTI
`0x4e096b0`), which exposes three per-entity controls that stop AI decision-making without touching global cutscene state:

| Message / function | Handler RVA | Effect on entity's AI |
|---|---|---|
| `MsgSleepAIIndividual` (RTTI `0x4b0af20`) | `0x2bf7d60` -> `0x2be3270` | Reads `ai = *(comp+0x50)` (`AIIndividual*`); when `msg+0x10 != 0` calls `0x2551cb0` (sets `ai+0x48` sleep state to `1` or `2`); when `0` calls `0x2560d90` (wakes `ai+0x48` to `0` or `3`) |
| `MsgDSAISuspend` | `0x2bf7d20` -> `0x2bde740` -> `0x2548950` | Calls `0x2548980` and sets `BYTE [*(comp+0x80) + 0x39d0] = 1` |
| `MsgDSAIActive` | `0x2bf7d10` -> `0x2bde720` -> `0x2548700` | Clears `BYTE [*(comp+0x80) + 0x39d0] = 0` |
| `AIIndividualComponent::MsgPauseEntity` | `0x34f02a0` -> `0x34e0350` | Writes `BYTE [*(comp+0x50) + 0x49] = msg+0x10`; AI event enqueue `0x2548710` checks both `ai+0x48` (sleep) and `ai+0x49` (pause) (`0x2548734`) before accepting stimuli |

### Recommended implementation

Because catchers lack a native detection radius, implement `aware=calm`, `target=none` and `engage=R` on the mod side
using the entity's own AI sleep/suspend controls:

1. **Wait for appearance, then put the entity's AI to sleep:** After the keyed catcher spawns (or immediately after its
   appear animation finishes, so it is surfaced and visible rather than frozen underground), send `MsgSleepAIIndividual`
   (`msg+0x10 = 1`)—and, if needed, `MsgDSAISuspend`—to that single catcher entity `E` via `0x235c990`. Because this
   acts per entity, calm and aggressive bosses coexist in the same world.
2. **Mod-driven wake triggers:** Each game-thread tick while the catcher is calm, check:
   - **Damage trigger (`target=none` or `aware=calm`):** Wake when `comp+0x13c < 100.0f` (base catchers) or
     `S+0x50 < S+0x54` (titan) or `actor+0x158 < start_life` (Higgs).
   - **Engage-distance trigger (`engage=R` > 0):** Wake when horizontal distance between the local porter and the
     catcher's position (`E+0xc8`) drops below `R` m.
   - **Wake action:** Send `MsgSleepAIIndividual` (`msg+0x10 = 0`) and `MsgDSAIActive` to `E`.
3. **Fallback if `MsgSleepAIIndividual` hides or makes a catcher undamageable:** Hook
   `DSCatcherBaseComponent::MsgUpdateAIFact` (`0x2a62970`) to publish `is_force_sleep` (`0x7bfb478`) for that keyed
   entity (and for titan, hook `DSCatcherTitanComponent::MsgUpdateAIFact` `0x2a67990` to publish `disturbed_ai` for that
   keyed entity only, without toggling global cutscene bit `*(0x7bf6e88)+0x8`).
4. **Cleanup:** Always wake/clear any calm override before releasing a fight; discard stale entity pointers on world
   change.

### Unknowns (topic 3)

- Live behaviour of `MsgSleepAIIndividual`, `MsgDSAISuspend` and `MsgPauseEntity` on each catcher kind: whether the
  boss stays surfaced, plays an idle animation, and still accepts damage (`MsgDamage`) while asleep.
- Live behaviour of `is_force_sleep` (`0x7bfb478`) on octopus, quad and whale: whether the AI tree enters a stationary
  idle/wait task or forces a dive/return.
- How to detect the exact end of the spawn-in `appear` animation cleanly before sending sleep, so a calm boss does not
  freeze mid-emerge under the tar.

## 4. Whale behaviour choice

[Holding a whale near an anchor](whale-hold.md) established the whale's AI task strings and locomotion chain. Static
analysis of `DSCatcherWhaleComponent` (RTTI `0x4c00de0`, vtable `0x3dae0b0`) shows three concrete control layers in the
executable: path-query bitmasks, direct whale notifications/flags, and `whale_group_notify` AI events.

### Layer 1: Path-query bitmasks (move, flight and attack selection)

When the whale's AI chooses a movement, flight or attack path, it sends `MsgDsNotify` **`0x571ef4aa`** to
`DSCatcherWhaleComponent::MsgDsNotify` (`0x2a31050`), dispatched at `0x2a3264c` -> **`0x2a32805..0x2a337b9`**. That hub
reads a query hash and calls one of two path-manager selectors:

- **`0x2a0cee0(whalePathMgr, ..., move_mask)`** — picks a `DSWhaleMovePath` and publishes `whale_move_path`
  (`0x7bfb538`). Its bitmask bits match `1 << EDSWhaleMovePathType` (RTTI `0x4c84b80`, value table `0x3e0e9d0`, stride
  `0x28`, 8 entries):

| Bit | Mask | `EDSWhaleMovePathType` | Used in `0x2a32805..0x2a337b9` |
|---|---|---|---|
| 0 | `0x01` | `NormalMove` | Surface/swim move queries (`0x01`) |
| 1 | `0x02` | `NormalFly` | Basic flight (`0x1e` = `0x02\|0x04\|0x08\|0x10`) |
| 2 | `0x04` | `SmokeMissileFly` | Smoke missile flight (`0x04`, `0x1e`) |
| 3 | `0x08` | `TarBombFly` | Tar bomb flight (`0x08`, `0x1e`) |
| 4 | `0x10` | `GoldenHunterFly` | Golden hunter flight (`0x10`, `0x1e`) |
| 5 | `0x20` | `TarBeam2Fly` | Beam 2 flight (`0x20`) |
| 6 | `0x40` | `TarBeamExFly` | Beam Ex flight (`0x40`) |
| 7 | `0x80` | `MultiAttackFly` | Multi-attack flight (`0x80`) |

- **`0x2a0cab0(whalePathMgr, ..., attack_mask)`** — picks a `DSWhaleAttackPath`, publishes `whale_attack_path`
  (`0x7bfb540`), and publishes `whale_attack_path_type` (`0x7bfb550`) from `attackPath+0x90`. Its bitmask bits match
  `1 << EDSWhaleAttackPathType` (RTTI `0x4c84298`, value table `0x3e0f2c0`, stride `0x28`, 14 entries—7 normal + 7
  `(Boss)` pairs):

| Normal / Boss enum | Pair mask | `EDSWhaleAttackPathType` |
|---|---|---|
| `0` / `7` | `0x0081` | `Jump` / `Jump(Boss)` |
| `1` / `8` | `0x0102` | `TailBlow` / `TailBlow(Boss)` |
| `2` / `9` | `0x0204` | `BodyBlow` / `BodyBlow(Boss)` (combined melee query: `0x0387`) |
| `3` / `10` | `0x0408` | `TidalWave` / `TidalWave(Boss)` |
| `4` / `11` | `0x0810` | `Capture` / `Capture(Boss)` |
| `5` / `12` | `0x1020` | `Cutter` / `Cutter(Boss)` |
| `6` / `13` | `0x2040` | `Missle` / `Missle(Boss)` |

### Layer 2: Dive/surface, flight and attack notifications & flags

| Control | Mechanism / hash | RVA & field | Meaning |
|---|---|---|---|
| Dive flag | `MsgDsAiAction` `Move` (`0x13a484e0`) option `Dive` (`0x6914bba9`) | `0x2a2c5b0` (`0x2a2c6fb..0x2a2c796`), `W+0x154` | Records whether the active `Move` action dives (`1`) or swims (`0`) |
| Sinking / rising | `MsgDsNotify` `SetSinkingRate` (`0x2ebc7d89`), `EnableAutoSinking` (`0x7dadb3f3`), `SetRising` (`0x75a4d8e3`) | `0x2a31050` | Controls dive sink rate, auto-sinking and surfacing |
| Flight mode | `MsgDsNotify` `SetFlyMode` (`0x4838d007`) | `0x2a32562..0x2a3257b`, `W+0x157`, `W+0x159` | Writes `W+0x157 = arg`; when non-zero sets `W+0x159 = 1` |
| Action state machine | Helper `H = *(W+0x6e0)` (`0x2a696d0`, `0x2a6b170`) | `H+0x118`/`H+0x11c` (swim/surface), `H+0x124`/`H+0x128` (fly) | Tracks current swim action hash (`Dive` `0x6914bba9`, `Rising` `0x49b494c9`, `JumpAttack` `0x692cca55`, `BodyBlow` `0x2d2cda0e`, `TailBlow` `0x4b413e35`, `TidalWave` `0x33150fee`, `TarBeam` `0x309a2c0f`, `Capture` `0x4a5b72e1`) and fly action hash (`FlyRoar` `0x1c475693`, `FlyTarBomb` `0x02136f5c`, `FlyTarBeam2` `0x4569ef6f`, `FlyTarBeamEx` `0x0165d7a9`) |
| Direct attack notifies | `MsgDsNotify` in `0x2a31050` | `TidalWave` `0x33150fee`, `TarBeam` `0x309a2c0f`, `TarBeam2` `0x0f7b9f4e`, `TarBeamEx` `0x53f9c804`, `SetMissleAttack` `0x48dcd347`, `RequestTarBombAttack` `0x0a6ed00a` | Trigger individual attack effects/states |
| Whale AI fact flags | `DSCatcherWhaleComponent::MsgUpdateAIFact` (`0x2a67e20..0x2a681dc`) | `W+0x155` -> `subordinate` (`0x7bef940`), `W+0x165` -> `is_ready_beam_charging` (`0x7bfb5f0`), `W+0x166` -> `is_capture_only` (`0x7bfb608`), `W+0x16a` -> `is_firece_mode` (`0x7bfb5f8`, set in `MsgEntityUpdate` `0x2a61b85..0x2a61bd6` when HP ≤ `W+0x14c`: `0.4f`, or `0.6f` on VeryHard) | Per-whale boolean facts that gate high-tier/beam/capture AI branches |

### Layer 3: `sCatcherWhaleControlCommand` and `whale_group_notify`

The game exposes a native command `catcher::sCatcherWhaleControlCommand` (`0x2a91170`), which calls
`0x2a6cf20(C, actorId, &hash(0x6c0c039c), actionFlags, extraId)`. Passing a specific `actorId` targets one whale via
`0x2a08960` (`0x2a6cf99`); `-1` broadcasts to all catchers. `DSCatcherWhaleComponent::MsgDsNotify` handles
`0x6c0c039c` at `0x2a33a03..0x2a33b4e`: it unpacks `action_type = (msg+0x18 >> 4) & 0xf` (enum
`EDSCatcherWhaleRequestActionType`, `0x4bfec38`: `0` = `ShowAttack`), `flag = (msg+0x18 >> 8) & 1`, and
`extra_id = msg+0x20`, then posts a 4-slot AI event carrying **`whale_group_notify` (`0x7bfb548`)** via `0x250cac0` and
`0x25487d0`.

**Note on `whale_action_debug` (`0x7bfb558`) and action fact symbols (`0x7bfb560..0x7bfb5e8`):** The static initializer
at `0x2eb7460..0x2eb7bc0` interns `whale_action_debug`, `tar_beam`, `fly`, `tidal_wave`, `move`, `attack`, `capture`,
`jump`, `tail_blow`, `body_blow`, `missle`, `hunter`, `fly_normal`, `fly_missile`, `fly_bomb`, `fly_bomb2`,
`fly_tar_beam2`, `fly_tar_beam_ex`, and `fly_multi_attack` into globals `0x7bfb558..0x7bfb5e8`, **but zero `.text`
instructions read those globals**. They are matched by the data-driven AI behaviour tree assets (`.core` files), not by
C++ code. If the mod populates the `whale_action_debug` fact on one whale's fact database inside `MsgUpdateAIFact`
(`0x2a67e20`) with one of those interned symbol pointers via `0x25d6a10`, the AI tree's debug branch may select that
exact action directly—this needs a live probe because the `.core` tree conditions are not in `ds.exe`.

### Recommended implementation

Combine two scoped hooks on `DSCatcherWhaleComponent` (gated on the keyed whale's `W` pointer / `actorId`):

1. **Path-mask filtering at `0x2a0cee0` and `0x2a0cab0` (or at the `0x571ef4aa` branch `0x2a32805`):**
   - **Disable flight (`fly=off`):** Mask `move_mask &= 0x01` (`NormalMove` only) on `0x2a0cee0` calls for that whale,
     returning no path when the AI queries a fly-only mask (`0x02..0x80`).
   - **Restrict attacks (`attacks=...`):** AND `attack_mask` with the trap's allowed `EDSWhaleAttackPathType` bitmask
     on `0x2a0cab0` calls, and filter fly-attack move masks (`0x04` missiles, `0x08` bombs, `0x10` golden hunters,
     `0x20` beam2, `0x40` beam_ex, `0x80` multi) on `0x2a0cee0`. When a mask becomes zero, return no path so the AI
     falls back to an allowed task.
   - **Force fierce/beam availability (`W+0x16a` / `W+0x165`):** To allow or block phase-2 beam/flight behaviour
     regardless of HP, set or clear `W+0x16a` (`is_firece_mode`) and `W+0x165` (`is_ready_beam_charging`) right before
     `MsgUpdateAIFact` (`0x2a67e20`) runs (or override `W+0x14c` to `1.0f` / `0.0f`).
2. **Dive control (`dive=off|on`):**
   - Hook `DSCatcherWhaleComponent::MsgDsAiAction` (`0x2a2c5b0`) to clear `W+0x154 = 0` when `dive=off`, and/or send
     `MsgDsNotify` `EnableAutoSinking` (`0x7dadb3f3`, `0`) + `SetRising` (`0x75a4d8e3`, `1`) to keep the whale surfaced.
3. **Probe `whale_action_debug` (`0x7bfb558`) first for single-action forcing:** In `MsgUpdateAIFact` (`0x2a67e20`),
   publishing `whale_action_debug` with one of the interned symbol values (`0x7bfb560..0x7bfb5e8`, e.g. `fly`
   `0x7bfb568` or `tidal_wave` `0x7bfb570`) via `0x25d6a10` is a single-site, zero-side-effect candidate for forcing
   flight or a specific attack if the shipping `.core` AI trees still check that debug fact.

### Unknowns (topic 4)

- Whether returning no path from `0x2a0cee0`/`0x2a0cab0` causes the whale AI to pick another allowed action cleanly or
  stall in a retry loop if too few path types remain allowed.
- Whether the shipping `.core` AI behaviour trees still read `whale_action_debug` (`0x7bfb558`) and accept
  `0x7bfb560..0x7bfb5e8` as fact values.
- Whether clearing `W+0x154` alone prevents `Dive` animations, or if the AI's dive task also moves the whale below
  tar height via animation displacement until `SetRising` / `EnableAutoSinking` is set.
- Whether `W+0x166` (`is_capture_only`) restricts the whale to capture attacks cleanly in a live fight.

## 5. Tar radius and per-trap weather

### Tar radius: two distinct layers (one per-catcher, two manager-wide)

A catcher fight's tar area has two separate mechanisms in `ds.exe`:

1. **Gameplay fight polygon (`C+0x1f0`) and abandon/annihilation radii:**
   - **First-fight polygon build (`0x2a6db4c`, `0x2a0219c` -> `0x2a00ab0`):** When `DWORD [C+0x1f0] == 0` (no active
     fight polygon yet), `DSCatcherManager` calls `0x2a00ab0(T, &C+0x1f0)`. Inside `0x2a00ab0`
     (`0x2a00b13..0x2a00b4e`), the game loads `T+0x80` (`EncounteringRadius`), **then overwrites it with `P+0x20`
     (`ActiveAreaDistance`) whenever `P` (`T+0x88` else `T+0x70 -> +0x60`) is non-null**. When `T == nullptr`
     (`0x2a6dc30..0x2a6dcbb`), `0x2a91270` builds a circle of radius `P+0x20`. Subsequent overlapping fights do **not**
     rebuild `C+0x1f0` while it is non-empty.
   - **Per-catcher abandon check (`Base::MsgEntityUpdate`, `0x2a576c5..0x2a5775b`):** Independently of `C+0x1f0`, each
     `DSCatcherBaseComponent` compares the porter's distance from its own fight center `comp+0x1b8` against its own
     `comp+0x60 -> ActiveAreaDistance (+0x20)`. Exceeding it sets `comp+0x269 = 1` (`request_return`).
   - **Annihilation radius (`T+0x84`) and crater flag (`P+0xbc`):** At `0x2a00824..0x2a0086c` (voidout/annihilation
     setup), the game reads `T+0x84` (`AnnihilationRadius`) into the annihilation record (`[rbp+0x30]`) and reads
     `P+0xbc` (`IsDisableCrater`) to set bit 0 (`[rbp+0x58] |= 1`).
   - **Chiral wall (`P+0xbd`):** At `0x2a7685c..0x2a768a9`, when manager boss flag `C+0xc8` is set and
     `*(C+0xc0)+0xbd == 0` (`IsForceDisableChiralWall`), `DSCatcherManager` spawns the chiral wall resource
     (`*(C+0x68)+0x40`) instead of the normal area resource (`+0x28`).

2. **Visual terrain tar-pool shader uniform (`DS_TerrainEffect0_Radius`):**
   - The tar-level singleton `*(0x7bf9a30)` stores a single start/target terrain-tar pool:
     - `0x2e41300(mgr, &pos, radius, param)` writes start center (`+0x69e8..+0x69ff`), start radius (`+0x6a78`) and
       start param (`+0x6a7c`)—called by tar-area components at `0x2ab720c` and `0x2ac7d45`.
     - `0x2e41210(mgr, &pos, radius, param)` writes target center (`+0x6a30..+0x6a47`), target radius (`+0x6a8c`) and
       target param (`+0x6a90`)—called at `0x2a9416a` (`0x2a93ec0`).
   - Every frame, `0x2e4b3c0..0x2e4bd60` linearly interpolates `+0x6a78` toward `+0x6a8c` (`0x2e4b43e..0x2e4b47c`) and
     sets global shader uniforms via `0x1d2cca0` (`0x2e4bb8d..0x2e4bc2f`): `DS_TerrainEffect0_Position_X/Y/Z` and
     **`DS_TerrainEffect0_Radius = interpolated_radius + 75.0f`** (`0x2e4bc28`, float `75.0f` at `0x3d84cf0`). A second
     writer at `0x2f15a00..0x2f15b20` (called from `0x2f10e61`) updates the same uniforms. Fight teardown `0x2a6bcb0`
     (`0x2a6c0eb..0x2a6c139`) resets `DS_TerrainEffect0_Radius` and `DS_TerrainEffect0_Weight_0` to `0.0f`.

**Architectural constraint:** While each catcher's abandon radius (`P+0x20`) is per-catcher, both `C+0x1f0` (the fight
polygon) and `DS_TerrainEffect0_Radius` (single shader slot `0`) are **singletons** shared across all concurrent fights.

### Per-trap weather: native per-entity weather overrides

The global weather manager `W = *(0x7bf83b8)` natively supports **per-entity** weather overrides:

| RVA | Role | Binary evidence |
|---|---|---|
| `0x2e14f60` | Request storm/timefall (`mode=2`, `val=-1.0f`) | Forwards to `0x2e15df0` |
| `0x2e14fa0` | Request clear/fade (`mode=0`, `val=1.0f`) | Forwards to `0x2e15df0` |
| `0x2e15df0` (`0x2e15edd..0x2e15f64`) | Upsert weather override entry | Searches/appends a 0x30-byte array at `W+0x90` (count) / `W+0x98` (buffer) **keyed by `owner_entity` at `[entry+0x20]`** |
| `0x2e13e30` | Cleanup called on first fight (`0x2a6dd89`) | Loops `W+0x90` and **only removes** stale unowned entries (`[entry+0x20] == nullptr && [entry+0x28] == 0`); does not force rain |
| `0x2a571e5..0x2a57235` | `Base::MsgEntityUpdate` rain request | Checks **`P+0xb7 == 0`** (`IsDisableWeatherControl`) on this catcher's `comp+0x60`; if clear, calls `0x2e14f60(W, &comp+0x1b8, P+0x20 + 30.0f, ..., owner=comp+0x48, 0)` |
| `0x2a57dfd..0x2a57e40`, `0x2a291a1..0x2a291e6` | Fight-end weather clear | Checks **`P+0xb7 == 0`** (and `P+0xb5` `IsBossMode`); calls `0x2e14fa0(W, &comp+0x1b8, P+0x20 + 120.0f, 300.0f, owner=comp+0x48, 1)` |
| `0x2a8bfba..0x2a8c03e` | Manager-level event weather bypass | Runs only when `C+0xc9 != 0` (`IsSpawnAtEvent`, copied from first fight's `P+0xbb`), `C+0x112 != 0`, and `actor+0xe0` bit 46 is `0`. Calls `0x2e14f60(..., owner=nullptr, 0)` and forces `WORD [W+0x6514] = 0x101`, `DWORD [W+0x64a4] = 1.0f`. |

Because each catcher registers its weather entry under `owner_entity = comp+0x48` and checks its own `comp+0x60 ->
+0xb7`, two simultaneous traps—one with `weather=on` and one with `weather=off`—coexist without interfering as long as
`P+0xbb` (`IsSpawnAtEvent`) is `0` on placed fights.

### Recommended implementation

1. **`weather=on|off` per trap:** On the trap's private `DSCatcherParameterBaseResource` copy `P`, set `P+0xb7`
   (`IsDisableWeatherControl`) to `1` for `weather=off` and `0` for `weather=on`, and force `P+0xbb` (`IsSpawnAtEvent`)
   to `0` so the manager-level bypass at `0x2a8bfba` never fires. This replaces the global `scenefog` flag with clean
   per-trap control; no weather hook is needed.
2. **`tar` (`encounter`, `annihilation`):**
   - Set `P+0x20` (`ActiveAreaDistance`) on the trap's private parameter copy to `encounter` (and update `T+0x80`
     `EncounteringRadius` to match during the request, restoring `T+0x80` afterwards). Because `0x2a00ab0` uses `P+0x20`
     over `T+0x80`, this sizes both the fight polygon `C+0x1f0` (when this trap starts the first active fight) and the
     catcher's own abandon distance (`0x2a576c5`).
   - For `annihilation`, temporarily set `T+0x84` (`AnnihilationRadius`) on the kept territory if a trap wants a custom
     voidout radius (or set `P+0xbc` `IsDisableCrater = 1` when craters are disallowed), restoring `T+0x84` on release.
   - To align the visual terrain tar-pool radius with `encounter` when a single trap runs, hook `0x2e41300` /
     `0x2e41210` (or clamp the radius passed to `0x2e41300` while a custom-tar trap is the sole active fight) to pass
     `max(0.0f, encounter - 75.0f)`—accounting for the `+75.0f` offset added at `0x2e4bc28`.
   - Document clearly in the registry that when two traps with different `tar.encounter` radii overlap, each catcher's
     abandon distance is per-trap (`P+0x20`), while the shared polygon `C+0x1f0` and visual shader slot `0` belong to
     the first active fight.

### Unknowns (topic 5)

- Whether `DSCatcherTitanComponent` (which lacks `DSCatcherBaseComponent`) has its own separate call into `0x2e14f60`
  / `0x2e14fa0` or relies solely on `C+0xc9` / scene weather when spawned outside its story arena.
- Whether shrinking `P+0x20` (`ActiveAreaDistance`) below `P+0x24` (`MimimumSpawnDistance`) causes `0x2e69f10` to fail
  spawn-point search; any implementation should clamp `P+0x24 <= P+0x20`.
- Whether visual tar-surface rising height (`*(0x7bf9a30)+0x6aa0`) or `CatcherAreaEntityResource` mesh scale depends on
  `C+0x1f0` polygon vertices in addition to `DS_TerrainEffect0_Radius`.

## Static evidence and reproduction

Every address, offset, enum table and instruction claim above was verified directly against `ds.exe` SHA-256
`9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b` with PE section RVA-to-file-offset mapping. No game
process, memory write or save file was touched.

Reproduce the core disassemblies against a legitimately owned executable:

```sh
sha256sum '<game dir>/ds.exe'
objdump -d -Mintel --start-address=0x142a68e00 --stop-address=0x142a68e70 '<game dir>/ds.exe'
objdump -d -Mintel --start-address=0x142a305c0 --stop-address=0x142a30600 '<game dir>/ds.exe'
objdump -d -Mintel --start-address=0x142a2cb70 --stop-address=0x142a2cc10 '<game dir>/ds.exe'
objdump -d -Mintel --start-address=0x142a24587 --stop-address=0x142a24660 '<game dir>/ds.exe'
objdump -d -Mintel --start-address=0x142be3270 --stop-address=0x142be32e0 '<game dir>/ds.exe'
objdump -d -Mintel --start-address=0x142a33a03 --stop-address=0x142a33b50 '<game dir>/ds.exe'
objdump -d -Mintel --start-address=0x142a00b10 --stop-address=0x142a00b58 '<game dir>/ds.exe'
objdump -d -Mintel --start-address=0x142a571e5 --stop-address=0x142a57240 '<game dir>/ds.exe'
```

Principal byte assertions (RVA-mapped into `.text`):

| RVA | Expected bytes | Meaning |
|---|---|---|
| `0x2a52eac` | `48 8b 88 f0 00 00 00` | `DSCatcherBaseComponent` loads `*(actor+0xf0)` (stored to `comp+0x60` at `0x2a52ebc`) |
| `0x2a68e56` | `e8 15 56 f5 ff` | `Base::MsgDamage` calls `0x29be470` (`MaxLife * LifeScale`) |
| `0x2a305d1` | `e8 1a db f8 ff` | `TitanDamage::MsgDsNotify` calls `0x29be0f0` for `Diff->LifeScale` |
| `0x2a5fa0c` | `c4 c1 7a 59 87 e0 08 00 00` | `TitanDamage::MsgEntityUpdate` multiplies damage by `comp+0x8e0` |
| `0x2a2cb91` | `80 b9 62 02 00 00 00` | `Base::MsgDsNotify` `0x1f3aa0f8` checks `comp+0x262` (`is_keep_drag`) |
| `0x2a2cb98` | `0f 84 63 09 00 00` | Branch skipped by godmode (`je 0x2a2d501`) |
| `0x2a245b5` | `8b 86 14 02 00 00 c1 e8 1e a8 01` | `Titan::MsgAnimationTextEvent` event `1022` tests `titan+0x214` bit 30 |
| `0x2a245fd` | `e8 3e b2 9f 00` | Titan Game Over call `0x341f840` |
| `0x2be3279` | `80 7a 10 00 0f 85 2d ea 96 ff` | `DSAIIndividualComponent::MsgSleepAIIndividual` branches to sleep `0x2551cb0` |
| `0x2a4b164` | `c5 fa 10 70 40` | Titan move helper loads `DefaultStartMoveDistance` (`+0x40`) |
| `0x2a33a03` | `8b 42 18 8b f0 44 8b 6a 20` | `Whale::MsgDsNotify` `0x6c0c039c` (`whale_group_notify`) unpacks flags and extra ID |
| `0x2a32562` | `0f b6 42 18 88 81 57 01 00 00` | `Whale::MsgDsNotify` `SetFlyMode` (`0x4838d007`) writes `W+0x157` |
| `0x2a00b13` | `c5 fa 10 b1 80 00 00 00` | `0x2a00ab0` loads `T+0x80` before overriding with `P+0x20` |
| `0x2a57206` | `80 b8 b7 00 00 00 00` | `Base::MsgEntityUpdate` checks `P+0xb7` (`IsDisableWeatherControl`) |
| `0x2e4bc28` | `c5 8a 58 0d c0 90 f3 00` | `DS_TerrainEffect0_Radius` adds `75.0f` (`0x3d84cf0`) to interpolated radius |
