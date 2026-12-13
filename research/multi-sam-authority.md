# Enemies in several games: one awake copy, the rest puppets

Engineering note for contributors working on trap members in a convoy (several Sams in several games). Status:
Experimental, live on two copies 2026-11-27 ([VERIFICATION.md](../docs/VERIFICATION.md#jobs)). The feature description is in
[jobs.md, Authority](../docs/reference/features/jobs.md#authority-the-engaged-sams-game-owns-a-member); this note
records why it is built this way and what is not known.

- [Why not one owner](#why-not-one-owner)
- [The design](#the-design)
- [Measured](#measured)
- [Unknown](#unknown)

## Why not one owner

Enemy AI targets only this game's porter: targeting is the perception pipeline plus many hardcoded local-player
lookups, and an `AlertForEntity` message for another body is queued on a MULE's AI and drained without its handler
running ([multi-sam-targeting.md](multi-sam-targeting.md), [write-watch.md](write-watch.md)). With one owner per trap
(`mod/trapsteer.h`) every other game's copy keeps its own AI, chases its own Sam, and is pulled back by the steering:
a follower copy drifted to its own porter and was put back at 12 m. The AI is not fought: a member's copy thinks in
one game only.

## The design

The member's authority is the game whose Sam it engages (nearest, with hysteresis and a hold), so the authority's copy
chasing its own porter is right by construction. Every other copy is a puppet: AI asleep, placed toward the
authority's place in small steps. A hand-over wakes the new authority's copy where the puppet stood. Agreement comes
from the same rule in every game plus an 8-bit epoch in the STEER pose key; only the winning game claims, so a
disagreement only delays a hand-over. Code: `mod/authority.h` (pure), `mod/mod.cpp` (`tickTrapSteer`, `leashGroups`,
`tickPuppets`, `runAuthority`).

## Measured

One copy, 2026-11-27: a MULE asleep by `aware` `calm` was moved 10 m in ten 1 m steps by the MULE actor's teleport (the
`mulemove` placement), followed the ground height, stayed asleep and stayed put 8 s afterwards 23 m from the porter. A
calm MULE woken by `move.engage` then behaved like a MULE that never slept.

## Unknown

- (Answered 2026-11-30, below: a puppet given its authority's animation records every frame moves as the authority does.)
- Whether a puppet moved every 50 ms (0.6 m steps) animates as walking: live 2026-11-27 it slides in its standing
  pose (see the section below for the walking attempt).
- The yaw convention for a MULE's basis: the puppet uses double.h `fromState`'s (forward along the walk if the MULE's
  model faces local +y, as the Sam double's does).
- Whether a woken copy picks its own porter up at once after a hand-over, or idles until its perception notices them.
- How other players' porters' positions (the shown bodies, about 120 ms behind) differ between games near the 8 m
  margin; the epoch settles a disagreement, but how often it happens is not measured.
- Soldiers and Demens were not measured asleep and moved.


## A puppet that walks: switching off what it perceives (2026-11-27, in progress)

An asleep puppet slides in its standing pose. Forcing its locomotion variables (`Move`, `Speed` on its animation
manager) while it sleeps left it reading down (the group then counted beaten), so the walk has to come from the
game's own movement on an awake copy that does not perceive its local Sam. The visual sensor's filter `0x2e5fa40`
(called only from the sensor's virtual `0x2e4f220`, at `0x2e4f39f`) takes as its third argument a list
(`{int count; T** items}`, each item's first dword an id) and lets a stimulus of the player through only when the
list holds id 1 (`0x2521960(_, list, 1)`); cargo is id 4 and MULEs id 8. Live, one MULE: the filter ran with `rsi`
its AI + `0x3ac0` and the list `r8` at a heap address of its own, while another AI's call had another list. Next:
whether the list belongs to one MULE or to its kind (two MULEs, read the list), then a puppet whose list lacks ids 1
and 4 (a copy of it when it is shared), awake, steered by the forced destination; the aural sensor
(`AIManager + 0x563e8`) and the notices MULE code adds itself (`0x2ea05a0`) are the other ways it notices.

### Traced: a spawned MULE's visual sensor does not run

The sensor update `0x22ef6e0(record, xmm1, list)` is called from `0x22ef243` with the record at `X + 0x20` and the list
at `*(X + 0x68) + 0x40` (`X` = AI + `0x3a70`; the list is `*(AI + 0x3ad8) + 0x40`, one allocation per AI:
`{int count, int capacity; items}`, the items inline after it). Before calling the sensor's virtual (`+0x20`,
`0x2e4f220`) it looks for an item whose first byte is not 0 (`0x22ef7b0`) and skips the sensor when there is none.
Live (2026-11-27), a MULE the mod spawns has that list empty, 4 s after it was made and 24 s later while it fought
beside the porter: its visual sensor never runs. It engages through the mod's own follow steering and then the MULE
combat code (the local-player lookups and the notices it adds itself, `0x2ea05a0`). So blinding the visual sensor does
nothing for a spawned MULE. A puppet that walks needs the combat code kept off its local Sam, or a stand-in without
AI shown in its place.

## Keeping an awake puppet off its local Sam (static, 2026-11-27)

Static research on build 13300582; nothing here was run. The question: the cheapest per-AI gate that keeps an awake
MULE from engaging its own game's porter while its walk still follows a forced destination. No single per-AI
"peaceful" switch that keeps the plan running was found. Ranked by evidence and risk:

1. **A dummy AI, per puppet, through its own copy of the AI resource.** The DS AI's update `0x22ed320` (DSAIIndividual
   vtable slot at `0x3cfaa28`, called from `0x2e6ae89`, `this` the AI) reads `*(AI + 0x40)` and, when the byte at `+0xb8`
   is set, calls only `0x25bfaa0(AI + 0x3670, arg2)` and returns (`0x22ed355` -> `0x22ed939`): no sensors, no
   knowledge, no planner, no combat situation (from-disassembly). `+0xb8` is `DSAIIndividualBaseResource.IsDummyAi` and
   `+0xa8` (tested right after, `0x22ed3b6`) is `UseCombatSituation` (reflected offsets; that `AI + 0x40` is that resource
   is inferred from the two offsets matching). `0x22ed980` is the getter (callers `0x2bca5c2`, `0x2bca726`). The resource
   is shared by every MULE of the kind, so the byte must not be written in place: the puppet's `AI + 0x40` would point at
   a mod-owned copy (`0xd8` bytes) with `+0xb8 = 1`, put back before the AI is released (the copy's `Ref`s are not
   counted). Risk: the forced destination needs the plan's walk task (`0x2f0f7d6`, game_offsets), and a dummy runs no
   plan, so a dummy probably does not walk by itself (inferred). It is still the cheapest to try, because a dummy is not
   asleep (`AI + 0x48` untouched): forcing the locomotion variables (`Move`, `Speed`) on it may animate where it failed
   on a sleeper. Probe: spawn a MULE, give it the copy, check `mstate` stays calm next to the porter for 30 s (no
   `Posture_Alert`, `CombatID` 0), then `animvars` with `Move`/`Speed` forced while the mod teleports it along, and a
   forced destination (does it walk?). Put `+0x40` back and check the MULE fights normally again.
2. **A per-AI redirect of the local-porter lookup.** Every engagement input a spawned MULE has comes from reading the
   local porter (its visual sensor does not run, traced above; from-record). The lookup `0x23c60b0(manager, index)`
   walks the players list (`manager + 0x40`, count `+0x38`) for the one whose `+0x88` equals `index` and returns 0 when
   none matches (from-disassembly). 30 of its 213 call sites are in MULE actor/camp code (`0x2a9e954` .. `0x2b62d22`)
   and DS AI (`0x2e5fb04`, `0x2e87e86`, `0x2ea9e54`, `0x2eaa368`, `0x2eb5c00`, `0x2ed4178`, `0x2f12c27`). A hook that
   answers 0 (or a far stand-in) while the puppet's update runs would blind it per AI, but: not every caller survives 0
   (the PlayerInfo daemon `0x2eaa340` reads `[ret + 0x2b0 + 0x149]` before any test), and the MULE actor-side sites
   probably run outside `0x22ed320`, so scoping by "inside this AI's update" may miss them (inferred). Highest
   coverage, highest risk; only if 1 and 3 fail.
3. **The sequence-only MULE flag.** `DSMuleManager::sSetSequenceOnlyMule` (`0x2b2fa40`) is per actor: it sets bit
   `0x1000` of actor `+0x124` and of `+0xea8` and calls the actor's virtuals `+0x48` and `+0x50` with 1 (from-record,
   confirmed here). None of the 39 direct reads of actor `+0xea8` in MULE code tests bit 12 (they test bits 1-4, 9, 10,
   13, 15, 17, 25-30; from-disassembly), so its effect goes through `+0x124` or the two virtuals; what it does is
   unknown. It sounds like a MULE driven only by sequence orders, which could be one that walks to an order and does
   not fight (inferred). No undo was found; clearing both bits by hand is the only way back. Probe: `peekq` the two
   words, call it on a spawned MULE, then the same calm/walk checks as in 1.
4. **The alert level: clamping does not help.** All 27 instructions that touch AI `+0x2d70` (level) / `+0x2d74`
   (wanted) or their K-relative twins (K = AI + `0x180`, `+0x2bf0`/`+0x2bf4`) are in Decima's generic AI
   (`0x24f..0x2567`, `0x2562e30` RaiseAlertLevel) or unrelated code; none is in MULE code (`0x2a9..0x2b7`) or the DS
   AI/HTN (`0x2e4..0x2f2`) (from-disassembly). Live, AlertForEntity left a MULE at alert 1 with no threat and no
   target (from-record, ai-faction-hostility). The combat state that showed live (`Posture_Alert`,
   `CombatID`, `ImmediateActionID`) is the DS side's. A clamp of `ai_alert`/`ai_wanted` each tick would likely leave the
   MULE fighting (inferred); cheap to confirm on the way with `mstate` during probe 1.
5. **Faction: not consulted.** The porter, a stand-in body and two spawned MULEs all had the same neutral faction
   (index 1, no hostility bits) and MULEs still attack the porter (from-record); DS MULE combat does not use the
   `AIFaction` table (ai-faction-hostility). `Entity_ExportedSetFaction` (`0x2361d00`) cannot pacify.
6. **No pacifying message.** `MsgDSAISuspend`/`MsgDSAIActive` are bookkeeping for a body on the ground (from-record).
   `MsgDSSetCombatSettings` (descriptor `0x4c617d0`) is forwarded by the MULE entity (`0x2dcc900`, to the actor by id
   `+0x7c`) to `DSNpcCombatSettingsComponent` (`0x2b8a9f0` stores the message's pointer at component `+0x50`): a
   `DSNpcCombatSettings` is a float array tuned by difficulty, not an on/off (from-disassembly + reflection).
   `MsgIsCombatAllowed` is handled by the player's `PlayerConversationComponent` only. `MsgDSMuleCancelAttack`
   (`0x3dee400`) exists and was not traced: it might stop one attack, not the chase.
7. **The friendly kind is not per AI.** MuleType is `DSMuleGameActorUnitResource +0x58`, read as
   `*(*(actor + 0x10) + 0x80) + 0x58`; its ~20 compares are in the actor's initializer (`0x2aae8a9`, patrol setup for
   kind 1), `0x2ab90ff`, `0x2adec8c` and the unit functions `0x2addfe8`/`0x2ade048`, none in combat or HTN code
   (from-disassembly). A friendly MULE is peaceful because of its own body entity and AI resources
   (`friendly_mule_game_actor`; `DSFriendlyMuleGameActorLocator.FriendlyMuleType +0x110`,
   `DSMuleGameActorLocator.FriendlyMuleGroupInfo +0x100`) (inferred). Changing a live MULE's kind cannot make it
   friendly. A related idea for later: give the puppet the friendly body's AI resource (its `AI + 0x40`), which
   keeps a plan that walks; whether that plan follows a forced destination is unknown.

About `0x2ae7da3` (the InCombat notice): it is inside a group update (`rsi` a group: `0x2b231c0`, `0x2b2b310`,
`0x2b24150`, `0x2b22020` called in turn). The block before it tests actor `+0xea4` bit 3 and whether the porter is in
a vehicle (`+0x8b0`); it is per group, not a per-AI gate (from-disassembly).

### Live: IsDummyAi does not stop a MULE's fight (2026-11-27)

A follow-mode MULE spawned 50 m from the porter had the `IsDummyAi` byte of its AI resource (`*(AI+0x40)+0xb8`, shared
by its kind) set 4 s later. It still walked to the porter (`Move` 1, `Speed` 1, 0.6 m away after 20 s) and fought them:
`Posture_Alert` 1, `CombatID` 3 then 1, and the picture shows it hitting a crouched Sam. The byte was restored after.
So a MULE's engagement is not only in the AI update that byte gates; the MULE actor code (agy's sequence flag
`0x2b2fa40`, and the local-player lookups outside the AI update) is next. Until one of them pacifies an awake copy,
puppets stay asleep and slide.
The sequence bit (`0x1000` at actor `+0x124` and `+0xea8`, as `0x2b2fa40` sets it) set 4 s after the spawn did not
stop it either: the MULE walked in and fought (`CombatID` 3 then 1); the game added `0x400` to `+0x124` meanwhile.
Left: the per-AI redirect of the local-porter lookup `0x23c60b0` (30 MULE and DS AI call sites), or a stand-in.

## Redirecting the local-player lookup per AI (static, 2026-11-27)

Static research on build 13300582; nothing here was run. Goal: an awake puppet's own code, asking for "the local
player", gets the body of the Sam it engages. Tags: **[rec]** from-record, **[dis]** from-disassembly, **[inf]** inferred.

### What the lookup returns

- `0x23c60b0(PM, idx)` walks `PM+0x40` (count `PM+0x38`, `Player*` items) for the item whose u32 `+0x88 == idx` and
  returns it, or 0 [dis]. Every caller found passes `edx = 0` [dis]. The item is a `Player` (reflected, `0x150` bytes,
  bases `NetReplicatedObject`, `WeakPtrRTTITarget`). The local one is a `PlayerGame`: reflected `0x6a0` bytes, descriptor
  `0x4ba66e0`. `0x2ed4178` checks the result against that descriptor (IsKindOf) [dis]. It is the player or controller
  object, **not** the entity. The entity is `P+0x70` (`Player_ExportedGetEntity` `0x2361b80`) [dis][rec].
- The same object is reached in three more ways [dis]:
  - `0x23c5060(PM, sel)`, with `sel = 0x4b1acb8` = `{0, 1, 2, null}`. Its fast path returns the cached `PM+0x48`. It is
    the body of `GetLocalDSPlayerEntity` (`0x2757a30`) and is called from 200 sites, 8 in MULE/DS-AI code.
  - `Player_sExportedGetLocalPlayer` (`0x23ca2e0`) is called only from a script thunk.
  - All 38 rip-relative reads of `PM` (`0x7bc7568`) in `0x2a9..0x2b8` and `0x2e4..0x2f3` go straight into
    `0x23c60b0` (30) or `0x23c5060` (8). No MULE or DS-AI code reads `PM` fields inline.
- The thin wrappers `0x283ebe0..0x283ece0` all call `0x23c60b0(PM, 0)` [dis]:

  | wrapper | returns | callers (in MULE/DS AI) |
  |---|---|---|
  | `0x283ebe0` | `*(E+0x330) - 0x20`, the `DSPlayerController` | 27 (0) |
  | `0x283ec30` | `E = P+0x70` | 382 (22) |
  | `0x283ec70` | `P+0x2b0`, the status block `B` ([game_offsets, Blood and stamina](../mod/game_offsets.md)) | 499 (89) |
  | `0x283ecb0` | `P+0x520` (returns the bogus pointer `0x270` when there is no `PM`) | 29 (1, `0x2e47c68`) |

  So a hook on `0x23c60b0` (with `edx == 0`), plus `0x23c5060` for the 8 typed sites, sees every local-player
  lookup in AI code [dis].

### The hot callers seen live (coordinator's execute watch)

- `0x283ec87 < 0x296313e`. `0x2963130` is a callback of **`DSStrandVisibleControlComponent`**: thunk `0x298ef90` in
  its RTTI callback table, entry `0x4beb768`, class record `0x4beb6d0`. It tests `B+0x108 != 1` and a bit of global
  `0x7bf6e88`, then calls `0x235f640(*(comp+0x48), 0)`, a show or hide of a strand visual on its own entity [dis].
- `0x283ec47 < 0x2d03b39`. `0x2d03b10` is called from `DSChiralBridgeConstructionPoint` vt+0x18 (`0x2d15310`). It
  compares `B+0x11c` with `this+0xc0`, then reads `E+0x54c0`, a `DSPlayerEntity` component [dis].
- Neither one is AI. Their `this` is a strand-visibility component or a bridge point, with no chain back to a MULE
  [dis]. Why they only showed during the fight is unknown. Both must keep getting the real player:
  `0x2d03b10` would read past the end of a `0x7a0`-byte body [dis].
- `0x2e5fb09 < 0x2e4f3a4` is the visual filter's player case (`DSAIVisualSensor` vt+0x20). So some visual sensor
  does run during a fight [rec, live]. Whose sensor it was is not known (the spawned MULE's list was empty earlier).

### Call sites grouped by owner, and what they read

Owners come from vtable slots and from the RTTI callback tables (`{phase, fn}` pairs; class name pointer at
record-`0x38`) [dis]. The sites are direct `0x23c60b0` calls unless a wrapper is named.

- **DS AI update** (`DSAIIndividual` vt slot `0x60` = `0x2e6ae80` -> `0x22ed320`; `this` = the AI):
  - Visual filter `0x2e5fa40` (`0x2e5fb04`): `B+0` bit 11, then the sign bit [dis].
  - `DSAIHTNPlannerDaemonPlayerInfo` +0x40 `0x2eaa340` (`0x2eaa368`): **stores `P` at `[daemon+0x18]` and `B` at
    `[+0x20]`**, then switches on `B+0x149` (0..9) [dis].
  - `DSAIHTNPlannerDaemonGroupMuleCombat` +0x40 `0x2ea9e00` (`0x2ea9e54`): `P+0x520..0x537`, 3 doubles [dis].
  - HTN term `DsMuleGetStickyGunTargetBaggage1` (`0x2ed3fc0`, site `0x2ed4178`, the cargo theft): IsKindOf
    `PlayerGame`, `B+4` bit 26, and `B+0x10c`, a GameActorID that is resolved through `DSGameActorManager`
    (`0x22fa980`) and checked for actor type 16 (VehicleTruck) [dis]. `B+0x10c` is probably the player's vehicle [inf].
  - `DsCliffGetWarriorSummonPosition3` (`0x2eb5a10` -> `0x2eb5b60`, site `0x2eb5c00`): `P+0x520` [dis].
  - The 89 `0x283ec70` sites in `0x2e4..0x2f1` (status flags) were not classified one by one.
- **MULE actor** (`this` = the actor):
  - `DSMuleGameActor` vt+0xe0 (`0x2ae1c70`) and +0xe8 (`0x2add790`) -> `0x2ade410` -> `0x2ab3640` (site
    `0x2ab36b5`): `P+0x520` compared with actor `+0xec0` [dis].
  - `DSMuleCPGameActor` vt+0xe8 (`0x2b60cc0`) -> `0x2b5d850`/`0x2b62aa0`/`0x2b5fa00` (sites `0x2b5e4bc`,
    `0x2b5fb70`, `0x2b62aec`, `0x2b62d22`): `B+0` bits 13 and 26 [dis].
  - `DSMuleCPGameActorLocatorSymbols` export (`0x2b65160` -> `0x2b4f830`, site `0x2b4fd03`): **stores `B` in a record
    (`[rbx+0x18]`)** [dis].
- **MULE components** (`this` = the component):
  - `DSHunterComponent` callback `0x2ae6fd0` -> `0x2ac6140` -> `0x2ac36e0` -> `0x2aa14c0`, `0x2aa5680`, `0x2ab3fe0`,
    `0x2ad2340`: entity position (`E+0x288` lock, `E+0xc8..0xdf`), and `target == E` identity compares
    (`0x2aa578a`) [dis]. That it is the MULE's search component is [inf] from the code range.
  - `DSMuleWeaponComponent` vt+0x340 (`0x2b2ae60` -> `0x2b26d10`, site `0x2b2725c`) and its callback
    (`0x2b2d710` -> `0x2b0a460`, site `0x2b0a4d4`): `0x2b9df50(B)` and `B+4` bit 4 only. No entity read [dis].
- **Global or group-level, not per AI:**
  - The DS AI manager tick `0x2e108b0` (from `0x263e480`) runs `0x2e41fd0`/`0x2e42610` on a singleton
    (`+0x6790`; reach `0x2e4b2a0` -> `0x2adff10`, a typed site, and `0x2e4c100`, `E+0xd0`), `0x2e82cc0` ->
    `0x2e87e10` (`B` kept on the stack), `0x2e834b0` (global `0x7bfa140`, typed site), and `0x2b21640` ->
    `0x2b299f0` (`B+0` bit 24, `B+4` bits 11 and 25, `B+0x3cc`) [dis].
  - These should keep the real player [inf].
- **Other code in the "MULE range" that is not MULE** [dis]:
  - `DSStrandObjectMover` vt+0x130 (`0x2aa0dbe`)
  - `DSStrandObjectControllerComponent` (`0x2ac6880`)
  - `DSStrandingRubbleEntity` (`0x2ac7fb0`)
  - `DSThrowableFluidComponent` (`0x2acb690`)
  - `DSFallenTreeComponent` (`0x2adcff0`)
  - `DSSupportBtComponent` (`0x2aca4a0`)
- **Deep `DSPlayerEntity` reads**, past the body's `0x7a0` bytes: `E+0x54c0`, `E+0x54c8` (-> `+0x4d48` -> `+0x160`,
  a list), `E+0x2474`, and `E+0x330`. They appear only in aim (`0x2b79ea0` via `MsgDSGetAimTarget`), the backpack UI
  (`0x2b7d2c0`), menus (`0x2f11d10`/`0x2f12900`, also called from `DSUIMovieMenuDataSource`), the chiral bridge
  (`0x2d03b10`) and the `0x283ebe0` controller wrapper (no AI callers). None of the AI or MULE owners above reads
  them [dis].
  - The catcher grab (`0x26eb610`, controller at `E+0x330`) is BT code, outside this scope [rec].

### Field table: what a puppet's code reads, and what the stand-in must hold

| Field | Meaning | AI/MULE readers | On the body or a fake `P` |
|---|---|---|---|
| `P+0` vtable | `PlayerGame` (IsKindOf `0x4ba66e0`) | sticky-gun cargo term | a copy of the real `P` keeps it [dis] |
| `P+0x70` | the entity | hunter, MULE actor, typed sites | set it to the body (`DSPlayerAKukanEntity`) [inf] |
| `E+0x288` | entity critical section (`TryEnter`/`Enter`/`LeaveCriticalSection`) | every position read | base `Entity` field below `+0x330`, so the body has it [inf] |
| `E+0xc8..0xdf` | world position, 3 doubles | hunter, MULE CP, `0x2e4c100` (`+0xd0`) | the body's own, which the mod already places [rec] |
| `target == E` | "is the target the player" | `0x2aa578a`, `0x2acb7c5` | matches the body: what is wanted [inf] |
| `P+0x520..0x537` | player position, 3 doubles | GroupMuleCombat daemon, Cliff summon term, MULE actor `0x2ab36b5` | write the body's position [inf] |
| `B+0` (`P+0x2b0`) dword | status flags: bits 11, 13, 24, 26, 31 | visual filter, MULE CP, `0x2b299f0` | copy, then the remote's state where known; meanings unknown |
| `B+4` dword | status flags: bits 4, 10, 11, 25, 26 | weapon component, sticky-gun term | copy; meanings unknown (bit 10 is in `GetPlayerInfo`) [rec] |
| `B+0x10c` | GameActorID, probably the player's vehicle | sticky-gun term | `0x1fffff`, unless the remote rides a shown vehicle [inf] |
| `B+0x149` byte | state enum 0..9 | PlayerInfo daemon | copy, then derive from the remote's presence [inf] |
| `B+0x28..0x68` | blood, stamina and other gauges | not seen in AI | copy [rec] |
| `E+0x330`, `+0x2474`, `+0x54c0`, `+0x54c8` | `DSPlayerEntity`-only parts | none in AI scope | **absent on the body**. Never hand the body to the non-AI readers [dis] |

### Per-AI context

- Every AI and MULE owner above reaches the lookup by plain direct calls down from one of these entry points, each
  with a `this` the mod can map to a trap member [dis]:
  - the AI (`0x2e6ae80`, `this` = AI; the mod already reaches the AI from the actor);
  - the actor (`DSMuleGameActor` +0xe0 `0x2ae1c70`, +0xe8 `0x2add790`; `DSMuleCPGameActor` +0xe8 `0x2b60cc0`);
  - a component (`DSHunterComponent` `0x2ac6140`; `DSMuleWeaponComponent` `0x2b2ae60` and `0x2b0a460`; component ->
    owner entity -> actor `+0x68`).
- So a `thread_local` "current stand-in `P`" can be set at entry and cleared at exit, and the hooked lookup returns it
  when it is set and `edx == 0`. This stays valid even if these updates run on job workers: the lookup is synchronous,
  on the same thread, inside the entry's call tree [dis/inf].
- Whether the updates run on workers is **unknown** statically. Entity position reads take a critical section, and a
  MULE manager has a "parallel" accessor, which hints at worker threads [rec/inf].
- Risk: a job queued from inside an update and run elsewhere would miss the context. None was seen in the traced
  chains, which are not exhaustive.
- Every entry point is a pointer slot, so no code needs patching [dis]:
  - vtables: `0x3e118e0` (AI), and the MULE vtable slots above;
  - RTTI callback tables: `DSHunterComponent` `0x4c0b768`, `DSMuleWeaponComponent` `0x4c126d8`.
- Probe: log `GetCurrentThreadId()` at each entry and in `0x23c60b0` with a non-null context, and check they match.

### Damage and grabs

- Not traced. How a MULE melee swing or grab finds what it hits was not found in the sites above. The weapon
  component reads only `B` flags, so the hit is probably a physics query or a knowledge or GameActorID target, not the
  looked-up entity [inf].
- `MsgDamage` is handled in `DSPlayerEntity` (`+0x54c0`/`+0x54e0`). The body lacks it, so a hit on the body does
  nothing [rec]. That is right here: a puppet's attack is for show, and the real hit happens in the authority game.
- Crash risk on the body: none found in AI scope. The controller (`E+0x330`) and state-slot readers are BT catcher,
  aim and UI code [dis/rec].
- Real risk: a puppet's physical swing could hit the **local** porter if they stand in reach. By the authority rule they
  is the farther Sam, so this needs a test, not a guess.

### Not fixed by the redirect

- **Stimuli.** The visual filter's player case passes the local porter's own stimulus (GameActorID type 0). The
  redirect only changes the flags it reads. A puppet whose visual sensor runs would still learn about the local porter.
  - Fix: while a puppet context is set, make `0x2e5fa40` reject type 0, and feed the body's place as a notice
    (`0x2e961a0`) [inf].
- **GameActorID targets.** Knowledge entries, `CheckGameActor` (`0x2f06270`), Shoot mode 1, the vehicle compare
  (`vehicle+0x8b0`) and `0x2ab36b5`'s actor `+0x374` resolve through `DSGameActorManager`, not `PM`. A target id that
  names the local porter still resolves to them. The body has no GameActor (`0x1fffff`) [dis/rec].
- **Cached pointers.** The PlayerInfo daemon (`[+0x18]`, `[+0x20]`) and the CP locator export (`[rbx+0x18]`) keep `P`
  or `B` after the call. Each stand-in `P` must therefore be permanent (one per remote body, never freed) and refreshed
  in place [dis/inf].
- **WeakPtr.** `Player` derives `WeakPtrRTTITarget`, and a byte copy carries the real player's weak-reference
  bookkeeping. A weak pointer made to the copy could corrupt it. No such use was seen in the traced sites; the offset
  of the field is unknown [inf].

### Recommended design

1. **Hooks.**
   - Inline-hook `0x23c60b0` (its first instructions are two 4-byte loads; the function is 0x2c bytes). In it: if
     `edx == 0` and the `thread_local` stand-in pointer is set, return the stand-in; else run the original.
   - Do the same for `0x23c5060` when `sel` is the local selector `0x4b1acb8`.
   - Wrap the entry points from "Per-AI context" (AI `0x2e6ae80`; `DSMuleGameActor` +0xe0/+0xe8;
     `DSMuleCPGameActor` +0xe8; `DSHunterComponent` `0x2ac6140`; `DSMuleWeaponComponent` `0x2b2ae60`/`0x2b0a460`) by
     swapping their pointer slots.
   - Each wrapper sets the stand-in for its puppet, calls the original, and restores the previous value (they nest).
2. **(a) Position-only uses** (`P+0x520`, `E+0xc8`): a stand-in `P` with the body's position at `+0x520` and
   `+0x70` = the body.
3. **(b) Entity uses** (identity, position, lock): the body itself is enough. Every entity field read in AI scope lies
   in the base `Entity` [dis/inf].
4. **(c) Keep the real player** in everything else: no context is set outside the wrappers. That covers UI, camera,
   aim, strand visibility, the chiral bridge, the global DS AI manager tick `0x2e108b0`, and all non-MULE components.
5. **The minimal stand-in.**
   - A permanent `0x6a0`-byte block per remote body.
   - Refresh it on the game thread with a copy of the real `PlayerGame` (vtable, `B`), then set:
     - `+0x70` = the body;
     - `+0x520` = the body's position;
     - `B+0x10c` = `0x1fffff`;
     - the `B` flags that presence already carries (crouch, vehicle, down) where they can be mapped.
   - Flip between two buffers so a worker never reads a half-written copy.
6. **With it:** the visual-filter gate and a notice of the body's place (the Stimuli fix above), and a test that the
   local porter cannot be hit by a puppet.
7. **Risks, high to low:**
   - GameActorID paths still name the local porter.
   - Copied `B` flags mean the wrong thing for the remote Sam.
   - Thread or job context could be lost.
   - WeakPtr bookkeeping is carried in the copy.
   - The 89 status-flag sites were not classified.
   - Damage and grab paths are untraced.
8. **First live probe.** One puppet MULE, stand-in at a fixed spot 10 m from the porter. Check that it walks to the
   stand-in, not to the porter (`mstate`, `muleat`). Log thread ids, and count hook returns per entry point.

## The redirect, live (2026-11-27/28, lab `lpredirect`, `mod/lpredirect.h`)

Built and run on one copy with the stand-in partner's body about 32 m east of the porter (Lake Knot open ground). No
crash in about fifteen runs. What was measured:

- **Mechanics hold.** Both lookups are hooked (`0x23c60b0` replaced, `0x23c5060` through a prologue trampoline), and nine
  pointer slots are wrapped with a per-thread context (`{return address, previous context}` frames, a post stub, the
  wrapped call's arguments untouched). The game holds more than 100 TLS slots, so the context lives in a TLS expansion
  slot (index 104 live), read from the TEB. The hooks run on many worker threads.
- `P+0x520` equals the porter entity's `+0xc8` (same axes).
- **Where an AI's work really runs.** `DSAIIndividual` vt `+0x60` (`0x2e6ae80`) is not the per-frame update (one call in
  45 s for every AI). The per-frame entries are vt `+0x18` (`0x22edb80`, the sensors, `this` = the AI; the visual
  filter's stack ends there) and vt `+0x198` (`0x2e828c0`, the HTN planner). `+0x198` is called on three objects per
  MULE, each holding the MULE's AI at `+0x180` (found by sampling every slot's `this`: `lpredirect sample`/`seen`),
  never on the AI itself. The PlayerInfo and GroupMuleCombat daemons run under it
  (`< 0x25dfea6 < 0x25de7a8 < 0x255cf0d < 0x25545bf < 0x2e828ce`).
- **The GameActor resolver** `0x22fa980(manager, id)` (785 callers, 14-byte prologue) is hooked too. In a MULE's
  context it resolves about 470 ids a second. The porter's id is `0x0` (learned from the actor whose `+0x68` is the
  porter's entity + 0x20). `actor on` returns a copy of their GameActor with the body's entity and place.
- **Result: the fight does not move.** A follow-mode MULE fights the porter (control lp9: `Posture_Alert` 1, `CombatID`
  1 then 3). With every per-AI and per-MULE entry redirected from the spawn (lp13: 8755 lookups redirected, the
  planner slot matched), and with the porter's actor id resolving to the body's stand-in (lp14: 812 replacements),
  the MULE still grapples the porter. Freed from the mod's follow steering after it engaged (lp15 control: it keeps
  fighting them on its own for 45 s), and then redirected (lp16), it still fights the porter.
- **Why: the global DS AI manager tick reads the local player for everyone.** Execute watches during a fight (lp17)
  show about 45 subsystems called from the manager tick `0x2e108b0` (`0x2e10869`..`0x2e10bba`). About 15 of them read
  the local player outside any per-AI update: `0x2e19fb0` (`P+0x520` via `0x283ecd1 < 0x2e1a02c`), `0x2e168b0`,
  `0x2e17cf0`, `0x2e82cc0`, `0x2e834b0` (typed lookups), the MULE manager's group update `0x2b21640`
  (`0x2b29a41 < 0x2b2199c`), `0x2cbb750`, `0x29a5ef0`, `0x2a72350` and `0x293fcc0`. The MULE CP actor (`0x2b62af1`) also
  reads it per camp. Engagement and target choice are therefore at least partly made there, for all AIs at once, from
  one player. A per-AI context cannot reach them.
- **Next:** classify those subsystems (a loop over AIs or groups whose body can be keyed to a member, or global player
  state such as "AIs near the player" lists and attack tokens). Then either wrap the per-AI or per-group loop bodies
  (call-site patches), or recompute their per-AI output for puppets.

### Every DS-specific "who is the player" channel redirected; the fight still follows the porter (2026-11-28)

The global subsystems were classified statically (`research/lpredirect-global-subsystems.md`). Almost all of them are
non-AI (markers, rain, roads, terrain, effects, lock-on, BT code). Three more "who is the porter" inputs were found and
redirected live in a puppet context, with no crash:

- **The porter-id getter.** `GameActorManager` vt+0x40 is `0x2f0fe20(mgr, u32* out)`, which reads the global `0x7bfcfc8`.
  It is called about 15000 times a second. Sources include the MULE actor update, camps, the visual filter and the
  planner. The live manager's vtable is `0x3e1b408`. `lpredirect id on` makes it answer a fake player id (1) in a
  context, and the resolver turns id 1 into the body's stand-in actor. Live lp29/lp30: 1284 fake answers in the
  MULE's context, but nothing ever resolved id 1, so the id is only compared.
- **The resolver's literal 0.** The camp combat code `0x2b5fa00` resolves id 0 directly. `actor on` covers it: 304
  replacements.
- **Camps.** `DSMuleCPGameActor` keeps its MULEs at `CP+0x4c8[CP+0x4c0]`. The nine sampled camps list only the world's
  pooled MULEs, so a MULE the mod spawns belongs to no camp. Camps do not drive it.

With all of these on, as well as both lookups, the AI and MULE slots, and the seven safe subsystems forced, a follow-mode
MULE still fights the porter (lp30: `CombatID` 3 then 1, beside them for 45 s). What is left is the engine's generic
perception and combat (Decima AI, `0x24f..0x2567`). There a stimulus carries its source entity and place directly, with
no lookup or GameActorID, so a puppet perceives and fights the real porter. Two ways on:

1. **Perception redirect.** In a puppet context, substitute the body for the porter in the stimuli the sensors read
   (the stimulus source entity and position in the sensor update `0x22ef6e0` / the filter `0x2e5fa40`), or drop the
   porter's stimuli and inject the body's place as a notice (`0x2e961a0`). This needs the stimulus layout and the
   generic knowledge's target field traced.
2. **A non-AI puppet body.** In puppet games, show a MULE body with no AI. Drive it with the authority's places and
   animation variables, as the other players' Sam bodies are driven. This avoids the engine's single-player AI
   entirely.

The infrastructure built for this probe (`mod/lpredirect.*`) is lab-only and stays useful for both: it gives
per-entity contexts, the actor and id stand-ins, and sampling.

### Where a MULE holds the porter (live scans, 2026-11-28)

`lpredirect scan` read a fighting MULE's AI (0x6000 bytes), actor, entity, all of its components, and every object one
pointer away from its AI, looking for the porter's entity, actor, Player or status block. During the fight it
found exactly two, both present from the spawn on:

- **`AI+0x30` → a per-AI array of entity pointers with the porter's entity first** (other entities after it). The
  engine rebuilds it every frame: writing the body there each tick (`lpredirect swap on`, 800 writes) was overwritten
  every time, and the fight did not move.
- **`AI+0x3988` → one shared object, the same for every MULE, whose `+0x70` is the real Player.** It is probably the
  engine's per-player awareness record (`AIManagerGame`, `*(0x7c2abc8)+0xca820`, 8 records with stride 0x108;
  static research above). Seen, heard, threat and identified come from it.

The visual-filter gate (`lpredirect blind on`: the porter's stimuli rejected in the MULE's context, 278 rejected)
did not move the fight either. Next, statically: what fills `AI+0x30` each frame (its writer: a write watch on the
array), and the awareness record's layout, writers and readers. A puppet would then point its `AI+0x3988` at a
stand-in record (the body's place and state) and get its `AI+0x30` list from the body.

## A puppet animated from its authority's controls (2026-11-30, live)

The perception route (the sections above) tried to make an awake copy target another game's Sam. A different question
settles the puppet: does a MULE whose AI is asleep move like the authority's copy when it is given that copy's animation
records? Lab `animcopy` (one game, two MULEs: A awake fighting the porter, B `aware=calm`) wrote every record of A into
B every game frame through the game's setters and placed B 6 m beside A. B's AI stayed asleep throughout (AI state 1),
its life stayed full, and it ran, raised and swung its electric rod as A did. The mean angle between the two skeletons'
joint rotations (the model's current pose record, `game_offsets.md` "final pose destination") was 13-19 degrees with
placement only and 0.6-2.8 most seconds with the records copied (after about 3 s; a copy at the mod's 17 Hz tick instead
of every frame converged more slowly: one-frame bools are missed).

A record (48 bytes at manager +0x58) has its type at +0xd (0 bool, 1 float, 2 vec3, 3 vec4; the record maker
`0x2390e70`) and its value at +0x20..+0x2f; the exported setters are `0x23971e0` bool, `0x2397220` float, `0x2397260`
vec3, `0x23972c0` vec4.

Across two games through the real server (`mod/enemyanim.h`, ACT): MULE puppet, 56 moving joints, placement only 19.3
degrees (median 20.6, at any lag); records written 3.3 (median 1.9, 90th percentile 8.1) at 0-50 ms, rising with the lag.
A soldier: 20.9 placed only, 8.1 with the records (visible joints; mount-point joints excluded); the rest is the gun hand
and arms (right hand about 34 degrees), which follow something outside the records. The AI body's aim point
(`*(AI+0x3690)+0x10`: point +0x410, flag bit 0x10 of +0x488, read by `DSNpcIKAndAimComponent`'s update `0x2bc17e0`) is
said and written too; it changed the soldier's numbers little.

## The final pose (2026-12-02)

After an entity's animation network has run and before its model is skinned, the engine sends `MsgModifyAnimatedPose`
(descriptor image+`0x4b047a0`) to the entity. The dispatcher (`0x237c430`) walks the entity's own messaging list and
calls `function(object, message)` for each handler of the message's type. The list lives at `entity+0x2b0`, under the
lock `entity+0x288`, and reads [dis]:

- `+0 u32` message types; `+8 ->` 12 bytes each, sorted: `u16` type id, `i32` dispatch depth, `u32` first handler
  (bits 0..13) | number (bits 14..23) | flags;
- `+0x10 u32` handlers; `+0x18 ->` 16 bytes each: `object` (bit 0 a flag), `function`.

The message has the pose at `+0x10` and the frame time at `+0x20`. The pose's buffer is at `pose+0x38`; the buffer has
its blocks at `+0x10`, the count at `+0x1c`, the block stride at `+0x20`, and the bytes of a block's local joints at
`+0x24`. A joint is 0x30 bytes (quaternion, translation, scale), the local joints come first, and the last block is the
pose being made [dis].

For an attached entity the mod swaps the function of every pose handler for one wrap (`mod/posehook.h`): the wrap runs
the original, then gives the pose's last block to the callback, so the callback has the final word whatever the
handlers' order (it must be idempotent). Nothing of another entity is touched, and detaching puts the originals back
[dis].

Live 2026-12-02: a MULE in a fight, 54 joints, mean angle to the authority's final pose 7.7 degrees before the wrap
and 3.0 degrees after a hand-over; a soldier's median 13.4 to 1.8 degrees [live].
