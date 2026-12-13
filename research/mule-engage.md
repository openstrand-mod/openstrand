# What wakes a MULE into a fight, and what says it is fighting

Engineering reference for the authority/puppet enemy model. One game's copy of a MULE is awake and native
(the authority); every other game's copy is asleep and written with the authority's animation records. This
note answers the static questions around the hand-over: which fields say a MULE is calm / suspicious /
searching / fighting, which code starts a camp-less MULE's melee/ranged combat, the exact native call to give
one MULE a full "the local porter is HERE, fight" notice after wake, what stale state survives a sleep/wake
cycle, how attack tokens limit simultaneous attackers, and where the HUD/BGM "is there a MULE alert" states
come from.

Scope: static reverse engineering, build 13300582. Addresses are RVAs (add the image base). Tags: **[dis]**
read from disassembly, **[rec]** already recorded in `mod/game_offsets.md` or `research/*.md`, **[inf]**
inferred; write `unknown` rather than guessing.

- [1. Per-member state: calm / suspicious / searching / fighting](#1-per-member-state-calm--suspicious--searching--fighting)
- [2. What makes a camp-less awake MULE start fighting](#2-what-makes-a-camp-less-awake-mule-start-fighting)
- [3. The wake notice: exact call, struct, pins, comparison](#3-the-wake-notice-exact-call-struct-pins-comparison)
- [4. The reverse: stale state after sleep and a calm reset](#4-the-reverse-stale-state-after-sleep-and-a-calm-reset)
- [5. Attack tokens / combat slots](#5-attack-tokens--combat-slots)
- [6. Is there a per-actor suspicion gauge for the HUD?](#6-is-there-a-per-actor-suspicion-gauge-for-the-hud)
- [Recommendation and live hypotheses](#recommendation-and-live-hypotheses)

## 1. Per-member state: calm / suspicious / searching / fighting

Read every tick, from cheapest to most invasive. "Camp" means a MULE that belongs to a `DSMuleCPGameActor`;
"camp-less spawned" means a MULE made by the open-world spawner (`DSMuleGameActor` without a camp). The actor
fields are the same class in both; only the camp phase and camp membership differ.

| Field | Type | Meaning | Writers |
|---|---|---|---|
| `actor + 0x110` | i32 | per-actor phase, `EDSMulePhase` (`0x4c0e818`): 0 normal, 2 pre-caution, 3 caution, 1 return, 4 evasion, 5 alert | `0x2ae72e0` `DSMuleGameActor::OnMsgDSSetKnowledge` sets 5 (message `+0x3c` = 1) or 3 (message `+0x3c` = 2); `0x2ae1c70` `DSMuleGameActor::vfunc_28` advances/times the phase [dis] |
| `actor + 0x114` | float | phase timer/cooldown; `0x2ae72e0` writes 100.0f (`0x42c80000`) when forcing phase 3 or 5 [dis] | `0x2ae72e0`, `0x2ae1c70` [dis] |
| `actor + 0x118` | float | phase value set to 1.0f together with phase 3 or 5 [dis] | `0x2ae72e0` [dis] |
| `actor + 0xea0` | i32 | life state: 1 and 2 standing, 3 dead body, 4 down and present, 5 removed [rec] | `0x2acedb0` setter [rec] |
| `actor + 0xea4` | u32 | flags; copy at `actor + 0x120`. Down bits: 19 knocked, 20 fainted, 21 asleep [rec]. Bit 3 gates the no-perception vehicle/`MsgDSSetKnowledge` block (`0x2ae7c30`); bits 3, 9, 24, 25 must be clear for the 2..4 m near-player path (`0x2b22ce0`); bit 0 clear is required for the "nearest MULE to the porter" candidate (`0x2b22fc0`) [dis] | actor and group updates; no single setter |
| `actor + 0xea8` | u32 | flags; copy at `actor + 0x124`. Bit 12 (`0x1000`) is the sequence-only flag set by `0x2b2fa40`; the 39 direct reads test bits 1-4, 9, 10, 13, 15, 17, 25-30 (meanings not all named) [rec][dis] | `0x2b2fa40` for bit 12; others unknown |
| `actor + 0x120` | u32 | copy of `+0xea4` [rec]. Bit 1 means `DSMuleKnowledge_HasTemporaryBaggage` (the no-perception update injects kind `0x88` while it is set) [dis] | copied from `+0xea4` |
| `actor + 0x124` | u32 | copy of `+0xea8` [rec] | copied from `+0xea8` |
| `camp_actor + 0x214` | i32 | camp phase, same 0 normal / 1 return / 2 pre-caution / 3 caution / 4 evasion / 5 alert values [rec] | `0x2b63680` sets 3 on a scan hit; `0x2b649a0` `ForceSetCPPhase` performs the scripted 0..5 transitions; `0x2b5fa00` runs the phase-5 combat fill [dis] |
| `AI + 0x2d70` | i32 | generic alert level; `AI + 0x2d74` wanted level [rec] | only generic Decima AI code (`0x2562e30` `RaiseAlertLevel` and neighbours); no MULE/DS-AI writer found [rec] |
| animation manager records | 48-byte records | cheap per-member view of what the body is doing. Manager `+0x50` = record count, `+0x58` = record array; record `+0x00` = name pointer, `+0x0d` = kind (0 bool, 1 float, 2 vec3, 3 vec4), `+0x20` = value [rec][dis] | game animation setters (`0x23971e0`, `0x2397220`, `0x2397260`, `0x23972c0`) and high-level controllers |

The animation names observed live (`Posture_Alert`, `CombatID`, `ImmediateActionID`, `Combat*`) are data in
the entity's animation manager, not fixed code offsets. The code caches the indices it uses:

- `DSMuleComponent` init `0x2b3ea50` binds: `Combat` at component `+0x208`, `JogAttack` `+0x20c`,
  `CombatID` `+0x210`, `CombatPower` `+0x214`, `ImmediateAction` `+0x18c`, `ImmediateActionID` `+0x190`
  [dis].
- `DSMuleWeaponComponent` init `0x2b052e0` binds: `Combat` `+0x6e0`, `CombatID` `+0x6e8`, `CombatPower`
  `+0x6f0`, `Attack_Target_Position` `+0x700` [dis].
- `DSMuleWeaponComponentResource` holds the high-level helper names `HLP_Sneak` `+0x20`, `HLP_Alert` `+0x28`,
  `HLP_Fire` `+0x30` (and `_2nd` variants `+0x38`/`+0x40`/`+0x48`) [rec][dis].

Practical mapping (the mod already reads these as animation records):

| State | Cheap signal |
|---|---|
| calm | `actor+0x110` 0/1, `Combat` 0, `CombatID` 0, high-level helper `HLP_Sneak` [inf] |
| suspicious/searching | `actor+0x110` 2 or 3 (pre-caution/caution), `HLP_Alert`, `Posture_Alert`/`ImmediateAction` search actions, generic `AI+0x2d70` rising [inf] |
| fighting | `actor+0x110` 5, `Combat` nonzero, `CombatID` 1 then 3 for the melee sequence seen live, `Posture_Fire`/`HLP_Fire` for ranged, `ImmediateActionID` for the selected attack [rec][inf] |

For a camp MULE the camp phase `camp+0x214` is the group-level equivalent; `DSAIHTNPlannerDaemonGroupMuleCP`
(`0x2ea3dd0`) maps `camp+0x214` through the table `0x7bfb2c8..0x7bfb320` into every camp MULE's HTN world
state [rec][dis]. For a camp-less spawned MULE only `actor+0x110` and the animation records exist.

## 2. What makes a camp-less awake MULE start fighting

A spawned MULE's visual sensor list is empty (measured and recorded in `research/write-watch.md` and
`research/multi-sam-authority.md`), so normal visual perception does not start its chase. Its per-frame
knowledge feeder is `DSMuleNoPerceptionKnowledgeComponent::vfunc_5` at `0x2ae7c30` [dis].

`0x2ae7c30` runs while the actor is standing (state 1/2; the disassembly skips states where
`(state - 3) <= 1`, i.e. 3 dead and 4 down) and, in order [dis]:

1. `0x2b231c0`: injects/clears `0x53` `DSKnowledge_RaderBaggage` at the nearest radar baggage position.
2. `0x2b2b310`: injects/clears `0x5b` `DSKnowledge_Timefall` when the actor stands in timefall/terrain.
3. If `actor+0xea4` bit 3 is set and the actor's entity is not a player vehicle, it sends
   `MsgDSSetKnowledge` (`0x2ae72e0` sees this and forces phase 5 or 3).
4. `0x2b24150`: sends `MsgDSSetKnowledge` to linked actors/camp records.
5. `0x2b22020`: injects `0x86` `DSMuleKnowledge_AttackedBT` / `0x87` `DSMuleKnowledge_NearBT` from BT state.
6. `0x2b2ac20`: drains the component's 0xa0-byte notice-request queue into `0x2ea05a0` (the HTN
   `!ds_notice` path).
7. `0x2b22ce0`: near-player reaction. It runs only for `actor+0xea0 == 1` with `actor+0xea4` bits
   3/9/24/25 clear; at 2..4 m from the local porter it requests `0x8b` `DSMuleKnowledge_FakeCamouf`
   (`0x2e961a0`), and inside 2 m it posts a `MsgDsNotify` to the actor [dis].
8. Directly injects `0x5d` `DSKnowledge_InCombat` when `actor+0x110 == 5`, and `0x88`
   `DSMuleKnowledge_HasTemporaryBaggage` when `actor+0x120` bit 1 is set [dis]. These are the kinds a
   fighting camp-less MULE holds in its notice store.

It does **not** inject `DSKnowledge_PlayerVisual` (`0x1`) or `DSKnowledge_PlayerLastKnown` (`0x55`). The
engagement itself is completed by the local-player lookups in the HTN daemons and MULE actor/component code,
not by a sensor-created notice [dis][inf].

The two DS HTN daemons that feed the fight [dis]:

- `DSAIHTNPlannerDaemonPlayerInfo` `0x2eaa340` reads the local player `P` and status block `B`
  (`0x23c60b0` -> `P+0x2b0`), stores `P` at daemon `+0x18` and `B` at `+0x20`, and publishes the HTN fact
  `player_in_area` (`0x7bfbe00`) with a smoothed/predicted position. Its constructor (`0x2ea97f0`) sets
  `+0x28` and `+0x2c` to 10.0f and `+0x30`/`+0x34`/`+0x38` to -1.0f; the fact is disabled until something
  configures those positive radii [dis][inf].
- `DSAIHTNPlannerDaemonGroupMuleCombat` `0x2ea9e00` reads `P+0x520` directly, iterates the group member
  list (`group+0x170`/`+0x178`), and publishes the HTN fact `player_is_surrounded` (`0x7bfbe08`) when either
  more than two members are within 15 m (squared 225.0) of the porter, or members occupy more than two of the
  five angle buckets within 20 m (squared 400.0) [dis].

The primitive combat tasks themselves do not check range or notice entries; the HTN domain upstream gates
them. Their entry points [dis]:

- `DSAIHTNPrimitiveTaskTryMuleAttack::vfunc_6` `0x2f08750`: parses an attack category byte and a timeout
  float from the task arguments, then calls `0x2b20cb0` to reserve that category's token. It is the only
  attack-start gate in this primitive.
- `DSAIHTNPrimitiveTaskShoot::vfunc_6` `0x2f00e80`: for `!ds_shoot_actor`/`!ds_shoot_actor_auto` sets
  `AIBodyGoalDSShoot` mode 1 with a `GameActorID`; for `!ds_shoot_position` sets mode 2 with a world
  position; for `!ds_fixed_gun_shoot_actor_auto` additionally points the turn goal at the target actor.
- `DSAIHTNPrimitiveTaskWalkKnowledgeSegment::vfunc_6` `0x2f09e70`: looks up a knowledge entry by kind in
  `*(AI+0x3ad8)` (`0x2e989b0`) and starts walking to that entry's position. This is how a position notice
  becomes movement.

How fast: a native notice injected through `0x2ea05a0` is present in `N+0x568` as soon as the call returns;
the planner can consume it on the same or next AI tick. `!ds_try_mule_attack` starts the same tick the HTN
chooses it, provided the category token is free; a held token delays the next attacker until the manager
tick decays it (see section 5). How close: the primitive tasks impose no distance; the observed code ranges
are 15 m / 20 m for the group-combat fact, 2..4 m for the no-perception near-player reaction, and the
data-configured PlayerInfo radii (unknown defaults; disabled by the constructor).

## 3. The wake notice: exact call, struct, pins, comparison

Reach the AI and knowledge store with the chain already used by `mod/mule_goal.*` [rec]:
`actor+0x68 -> entity (pointer less 0x20) -> components -> DSAIIndividualComponent -> AI at +0x50/+0x80`,
then `N = *(AI+0x3ad8)`. The local porter's `GameActorID` is 0 (from the actor manager's `vt+0x40`) and their
position is `P+0x520` (`P` from `0x23c60b0`, or the status block `B+0x270`).

### Lowest-level native call

`DSAINoticeAndKnowledge::AddNotice` is `0x2ea05a0`:

```c
void* AddNotice(DSAINoticeAndKnowledge* N, const Notice* n);   // rcx=N, rdx=&n
```

It stores into `N+0x568` (stride 0x80). The notice object is 0x80 bytes [dis][rec]:

| Offset | Size | Field | Value for the wake |
|---|---|---|---|
| `+0x00` | 8 | vtable | `0x3daa808` (`MsgDsSharedNotice` vtable + 0x20, the pointer the game's own builders use) |
| `+0x10` | 8 | store uid (not set by `0x2ea05a0`; leave 0 and the store fills it on insert) | 0 |
| `+0x18` | 1 | knowledge kind | `0x1` `DSKnowledge_PlayerVisual`, or `0x5d` `DSKnowledge_InCombat` |
| `+0x1c` | 4 | compare key / sequence | `0xffffffff` for `0x5d` (matches the no-perception build); 0 is accepted |
| `+0x20` | 24 | `double[3]` world position | `P+0x520` |
| `+0x38` | 4 | float ratio numerator | `FLT_MAX` (`0x7f7fffff`) if no reference object; otherwise distance |
| `+0x3c` | 4 | float ratio denominator | `1.0f` |
| `+0x40` | 4 | float age/generation | large enough to replace an old entry (e.g. 1.0e9f); the duplicate path keeps the newer value |
| `+0x44` | 4 | int parameter | 0 or `0xffffffff` |
| `+0x50` | 16 | two qwords passed to the store insert | 0, 0 |
| `+0x60` | 4 | int parameter | 0 |
| `+0x68` | 4 | target `GameActorID` | porter id (0) for `0x1`; `0x1fffff` for the position-only `0x5d` build |
| `+0x70` | 8 | store back-pointer | leave 0; the store writes `N+0x568` on insert |
| `+0x78` | 1 | flags | `1` (active; the builder clears bits 1 and 4, leaving bit 0) |
| `+0x7c` | 4 | padding | 0 |

For a full "I know the player is HERE, fight" right after wake, inject two notices back-to-back:

1. kind `0x1` `DSKnowledge_PlayerVisual`, `GameActorID = 0`, position = `P+0x520`;
2. kind `0x5d` `DSKnowledge_InCombat`, `GameActorID = 0x1fffff`, position = `P+0x520`, `+0x1c = 0xffffffff`.

This mirrors what a fighting MULE holds: visual knowledge (kind `0x1`) from perception plus `0x5d` injected by
`0x2ae7c30` [dis][rec].

### Convenience wrapper

`0x2e961a0` builds a position notice and calls `0x2ea05a0`. Signature from decompilation [dis]:

```c
void 0x2e961a0(void** holder, uint8_t kind, const double* pos,
               float ratio, int32_t a5, float a6, int32_t a7);
// *holder must be N. Example call sites pass:
//   kind=1 PlayerVisual: ratio=-1.0f, a5=0, a6=0.0f, a7=-1
//   other kinds:         a5 = target GameActorID, a6=0.0f, a7=-1
```

It is fewer lines of mod code but more implicit; use it only after pinning its prologue and mirroring a known
call site.

### Functions to pin

Before calling any of these on the game thread, check their first bytes against the pinned image [dis]:

- `0x2ea05a0` first bytes: `48 89 5c 24 18 56 57 41 54 48 83 ec 60`
- `0x2e961a0` first bytes: `48 89 5c 24 10 55 48 8d 6c 24 c1 48 81 ec f0 00 00 00`
- `0x2e9fe20` first bytes: `40 53 48 83 ec 50 0f b6 51 48 48 8b d9`
- `0x2e981c0` (removal, used by the reverse path): `48 89 4c 24 20 55 57 41 54 41 55 41 5f 48 83 ec 20`

`0x2ea05a0` and `0x2e9fe20` are the two to pin if building the struct by hand; pin `0x2e961a0` instead if
using the wrapper. Also pin the `DSAINoticeAndKnowledge` vtable slot `+0x88` create function `0x2e8f050` if
ever calling it directly (normally `0x2ea05a0` does).

### Comparison and risk ranking (low to high)

1. **`0x2ea05a0` with a built `0x1` + `0x5d` notice** — the game's own knowledge store, one AI only. Lowest
   gameplay risk. Must be on the game thread, with `N` valid and the notice struct correct.
2. **`0x2e961a0` wrapper** — even less struct code, but an internal signature with several arguments; pin and
   mirror a known call. Low risk.
3. **`MsgDSSetKnowledge` to the MULE entity** — descriptor `0x4c61d90`, vtable `0x3db66f8`; handler
   `0x2ae72e0` reads message `+0x3c` (1 -> phase 5, 2 -> phase 3). Native per-actor phase set, low risk and a
   good complement, but it sets phase, not knowledge.
4. **Forced camp/group alert** — `0x2b649a0` (`ForceSetCPPhase(uuid, 5)`) or direct `camp+0x214` writes.
   Only reaches MULEs that belong to a camp; a camp-less spawned MULE is not in `camp+0x4c8` and is not
   affected. Medium risk because it changes every MULE of the camp and its BGM/HUD inputs.
5. **`DSAIIndividual` messages / `AlertForEntity`** — not a viable wake notice for a MULE: the alert message
   is queued and drained without its handler running on a MULE [rec]. High risk for no effect.
6. **`MsgDSMuleAttack` / `MsgDSMuleContinueAttack`** — descriptors `0x4c64790` / `0x4c64850`; these force an
   attack action through `DSMuleWeaponComponent` (`0x2b05ca0` / `0x2b05d30`). They do not create knowledge or
   a target and bypass the HTN/token gate; high risk of attacking the wrong body. `MsgDSMuleCancelAttack`
   (`0x4c64910`) is only a cancel. The RTTI dump has no `MsgDSMuleEngage`/`MsgDSMuleAlert`; the full `find
   MsgDSMule` set is only `Attack`, `CancelAttack`, `ContinueAttack`, `RegistCP`.

### Corrections after a second static pass (2026-12-02)

Read from the image and the decompiled `0x2e961a0`, `0x2e9fe20`, `0x2ea05a0`, `0x2e981c0` [dis]; `mod/muleengage.h` builds
the struct this way.

- The pinned prologues above are wrong in one byte each. `0x2ea05a0` starts `48 89 5c 24 18 56 57 41 56 48 83 ec 60`
  (`push r14`, not `r12`); `0x2e981c0` starts `4c 89 4c 24 20 55 57 41 54 41 55 41 57 48 83 ec 20` (`mov [rsp+0x20],r9`);
  `0x2e9fe20` starts `40 53 48 83 ec 50 0f b6 51 78 48 8b d9` (`+0x78`, not `+0x48`).
- `0x2ea05a0` finds a stored entry of the same kind with the same `+0x68` and `+0x1c` and replaces it only when the new
  `+0x40` is lower than the stored one (otherwise it returns 0): a notice with `+0x40` = 1.0e9 is dropped as a duplicate.
  Use 0.0f, as the wrapper does.
- The wrapper `0x2e961a0` builds: `+0x10` = -1 (u64), `+0x1c` = a7 (-1), `+0x44` = its ratio argument (-1.0f for
  PlayerVisual), `+0x40` = a6 (0), `+0x64` = 1.0f, `+0x68` = a5 (the target id, 4 bytes), `+0x78` = 1. `+0x38`/`+0x3c`
  are only the distance to a reference object (and times its factor); `0x2ea05a0` turns them into the ratio 1.0 it hands
  to the store's create function (`vtable image+0x3e13028` slot `+0x88`, `0x2e8f050`), and 1.0 when `+0x3c` is 0.
- `0x2e981c0(N, kind, pos*, radius*, targetId, key*)`: a null `pos` skips the distance test, `targetId` `0x1fffff` matches
  every entry, a null `key` ignores `+0x1c`; it removes through the store's vtable slot `+0x70`.

## 4. The reverse: stale state after sleep and a calm reset

`MsgSleepAIIndividual` (handler `0x2be3270`) only calls `0x2551cb0(AI)` to sleep and `0x2560d90(AI)` to wake;
each function changes only the AI state byte `AI+0x48` [dis]. Nothing else is cleared.

A fighting MULE put to sleep and later woken therefore keeps:

- its knowledge/notice store `N+0x568` (`N = *(AI+0x3ad8)`) and the published notices `N+0x698`: kinds `0x1`,
  `0x55`, `0x57`, `0x5d`, `0x5e`, `0x53`, `0x88`, `0x8a`, and any aimed/last-indiscretion kinds;
- generic alert levels `AI+0x2d70` / `+0x2d74`, the dependency set `AI+0x30`, and the awareness record
  `AI+0x3988`;
- actor phase/timer/target: `actor+0x110`, `+0x114`, `+0x118`, target id `actor+0x374`, alert-zone fields
  `actor+0x368`/`+0x36c`;
- attack tokens (section 5) and any group/camp slots (`M+0x38` records, `camp+0x4c8` member lists,
  `camp+0x214` phase).

Calm reset (e.g. before waking a copy whose target Sam is far away):

1. Remove the combat knowledge entries by kind with `0x2e981c0(N, kind, 0, 0, 0x1fffff, 0)`. It loops the
   0x80-byte entries in `N+0x568` and removes matching active entries [dis]. Clear at least `0x1`, `0x55`,
   `0x57`, `0x5d`, `0x5e`; also `0x53`/`0x88`/`0x8a` if cargo/BT notices should not survive.
2. Set `actor+0x110 = 0` (normal), `actor+0x114 = 0`, and `actor+0x374 = 0x1fffff` (no target). Tag this
   write as [inf]: it is the actor-side part of what `DSMuleGameActor::vfunc_25` (`0x2aa6990`) resets on
   release, but doing the full release is not safe for a live MULE; the AI may rewrite these fields if step 1
   is skipped.
3. If the next awake MULE needs an attack slot immediately, clear the five token floats at
   `*(M+0x740)+8..+0x18` under the lock at `*(M+0x740)+0x20` (or let `0x2b21640` decay them).
4. No calm-reset message exists in `MsgDSMule*` or `MsgDSSetKnowledge`; `MsgDSSetKnowledge` only forces phase
   5/3 [dis]. So the reset is the write/clear combination above, not a single native call.

## 5. Attack tokens / combat slots

The MULE manager `M = *(0x7bf09d8)` allocates a small combat-token object at `M+0x740` (built in
`0x2afc940`) [dis]:

- lock: `*(M+0x740)+0x20` (SRW lock, exclusive);
- five float token slots: `+0x08`, `+0x0c`, `+0x10`, `+0x14`, `+0x18`, indexed by
  `EDSMuleAttackCategory` (`0x4c0e758`: 0 melee, 1 javelin, 2 sticky gun, 3 gun, 4 grenade);
- the manager update `0x2b21640` subtracts `dt` from each slot every tick, clamped at 0 [dis].

`0x2b20cb0` is the reserve/release primitive: it takes the lock, and if the chosen slot is `<= 0` it writes the
timeout float and returns true; otherwise it returns false [dis]. Its callers are
`DSAIHTNPrimitiveTaskTryMuleAttack::vfunc_6` (`0x2f08750`) and the HTN call term
`DSAIHTNPlannerDaemonMuleCallTerm` (`0x2eefb50`). A task that fails to reserve does not attack.

`DSAIHTNPlannerDaemonGroupMuleCombat` (`0x2ea9e00`) does **not** count attackers or allocate these tokens; it
only raises `player_is_surrounded` as described above. So the hard cap visible statically is one active
`!ds_try_mule_attack` per category at a time, normally one melee attacker, with additional javelin/sticky/gun/
grenade attackers possible one per category if the HTN chooses those categories [dis][inf].

Do asleep puppets in a group hold slots? They can, but only if they were put to sleep while a token was still
running: the slot stores a float, not an owner, and `MsgSleepAIIndividual` never touches `M+0x740` [dis]. A
puppet that was spawned asleep has no token. Also note each game has its own MULE manager and token table, so a
stale token blocks only awake MULEs in that same process; after a hand-over, clear the slots or wait for the
decay.

## 6. Is there a per-actor suspicion gauge for the HUD?

No single per-actor "suspicion gauge" was found beyond `actor+0x110`/`+0x114` and the generic alert levels.
The HUD/BGM states are derived from other sources:

- **MULE head icon / Odradek marker.** The marker HUD producer `0x30941b0` iterates marker-manager records and
  switches on the record's type byte at `+0x2d`; type `0xc` (`EDSMarkerType::MuleOdradek`,
  `0x4c959e0`) becomes HUD kind `0xb3` with the record's position at `+0x10` and flags at `+0x28` [dis].
  The writer that creates/updates type-`0xc` records was not traced in this pass (unknown). Type 4
  (`EDSMarkerType::Mule`) has its own pool (`0x2f27530` allocates records built by `0x2f1f730`) [rec][dis].
- **"Is there an alert MULE?"** `DsMuleMissionCommand_sExportedIsExistAlertMule` (`0x2b64300`) jumps to
  `0x2afd130`, which loops the camp actor ids `M+0xe0[M+0xd8]` and returns true if any `camp+0x214 == 5`
  [dis]. `...IsExistCautionOrNoticeMule` (`0x2b64320` -> `0x2afd1a0`) posts `MsgDsNotify` hash `0x595542ba`
  to each camp actor and returns the response [dis].
- **Music/BGM.** `0x2e41ca0` scans a list of phase bytes, takes the maximum, maps it to `EDSBgmPhase`
  (`0x4c7a4e0`: `MulePreCaution` 6, `MuleCaution` 7, `MuleNotice` 8, `MuleBattle` 10, etc.) and posts
  `MsgMissionBgmPhaseChanged` when it changes [dis].
- **Odradek colour/light.** The enum `EDSMuleOdradekLightState` (`0x4c0e988`: 0 Sneak, 1 Caution, 2 Notice,
  3 Alert, 4 AlertPlayerLost, 5 Evasion, 6 Friendly) and the settings type exist, but the live component field
  holding the current value was not traced (unknown). `DSMuleOdradekComponent`'s update (`0x2b60ba0`) only
  toggles outline effects; it does not obviously write the HUD marker or light state [dis].
- **Minimap icons** come from the marker-manager records (types 4 and 12), not from the AI knowledge store
  [dis][rec].

Consequence for puppets: copying the AI knowledge store is not the way to make a puppet's head icon, Odradek
colour, BGM or minimap icon match. Copy the cheap per-actor/camp states instead:

- for camp MULEs, copy `camp+0x214`, the camp alert-point list (`S+0x20`, entries `+0..0x17` = position),
  and the camp requests `CP+0x370`/`+0x3f0` (`+0x20` position, `+0x68` target id) [rec][dis];
- for the head icon specifically, find/update the type-`0xc` marker-manager records (writer unknown) or, once
  found, write them from the authority's values;
- `actor+0x110`/`+0x114` are still worth copying because several actor-side queries and the no-perception
  component read them.

## Recommendation and live hypotheses

Ranked implementation path:

1. **Wake + native notice.** On the game thread, immediately after the hand-over wake (`0x2560d90` via
   `nativeAware.wake`), call `0x2ea05a0` with a built `0x1` `DSKnowledge_PlayerVisual` notice and a `0x5d`
   `DSKnowledge_InCombat` notice for the local porter (`N = *(AI+0x3ad8)`, position `P+0x520`, id 0). Pin
   `0x2ea05a0`/`0x2e9fe20` (or use `0x2e961a0` after mirroring a known call). This is the smallest change
   that gives an awake copy the same knowledge a fighting MULE has.
2. **For camp MULEs only**, force the camp phase through `0x2b649a0` (or write `camp+0x214`) so the
   GroupMuleCP daemon and BGM/alert queries agree. Do not use this for a camp-less spawned MULE.
3. **Reverse/calm reset.** Before a wake for a far-away Sam, remove kinds `0x1`/`0x55`/`0x5d`/`0x5e` with
   `0x2e981c0`, reset `actor+0x110`/`+0x114`/`+0x374`, and clear the five token floats if immediate slots are
   needed.
4. **UI parity later.** Copy per-actor phase and camp phase; trace the type-`0xc` marker-record writer before
   trying to clone head icons. Do not attempt to clone `N+0x568` into a puppet for HUD purposes.

One-line live hypotheses:

- H1: wake + `0x1`/`0x5d` notices makes an awake camp-less MULE's `Combat`/`CombatID` nonzero within one AI
  tick and it engages the local porter.
- H2: `0x2e981c0` for `0x1`/`0x5d` plus `actor+0x110=0` before a far wake keeps the MULE calm and it does not
  run to the stale local porter.
- H3: forcing `camp+0x214=5` changes the BGM phase and the "alert MULE" query even when no camp MULE sees the
  porter; a camp-less MULE is unaffected.
