# World camp MULEs and Demens under the authority + puppet scheme

Engineering reference for extending the authority/puppet enemy model from mod-spawned trap members
(`docs/reference/features/jobs.md`, "Authority") to the world's own camp MULEs and Homo Demens. It answers the static
questions the implementation has to survive: LOD/streaming, camp group logic and sleeping members, native perception
and alarm spread, saved state, cargo theft, trucks, Demens deaths, and a concrete design.

Status (2026-12-02): built as `group_enemy_authority` ([enemies.md](../docs/reference/features/enemies.md#mules-that-react-to-every-sam-group_enemy_authority)), per member rather than per camp as section 8 proposes (the MULEs of one camp split over the Sams), not yet run in the game; the ranked hypotheses below are still open.

Scope: static reverse engineering of the pinned build 13300582, plus code reading of the mod. Addresses are RVAs.
Tags: **[dis]** read from disassembly, **[rec]** already recorded in `mod/game_offsets.md` or `research/*.md`,
**[inf]** inferred; `unknown` where the answer could not be established. Nothing here was run live.

- [1. Camp MULE actors: LOD, bodies, and MsgSleepAIIndividual](#1-camp-mule-actors-lod-bodies-and-msgsleepaiindividual)
- [2. Camp group logic and sleeping members](#2-camp-group-logic-and-sleeping-members)
- [3. Native perception and alarm spread](#3-native-perception-and-alarm-spread)
- [4. Saved state](#4-saved-state)
- [5. Cargo theft and puppet cargo](#5-cargo-theft-and-puppet-cargo)
- [6. Trucks, drivers and riders](#6-trucks-drivers-and-riders)
- [7. Demens](#7-demens)
- [8. Concrete design](#8-concrete-design)
- [Ranked live hypotheses](#ranked-live-hypotheses)

## 1. Camp MULE actors: LOD, bodies, and MsgSleepAIIndividual

The same actor/unit classes are used for camp MULEs and Demens: `DSMuleGameActor` vtable `0x3db7078`,
`DSMuleGameActorUnit` vtable `0x3db71b8` [rec]. A MULE-family actor has its LOD at `actor+0x24`; `2` means the body
entity exists, `0` means actor-only (no entity) [rec][dis]. The actor's weak entity is `actor+0x68`; when the LOD is
not 2 this is absent [rec].

The body is granted and taken back by two small actor helpers [dis]:

| Helper | Effect | Guard |
|---|---|---|
| `0x22f6e90` | sets `actor+0x24 = 2` (body appears) | actor live (`+0x20`), `vt[+0x100]` true |
| `0x22f6ec0` | sets `actor+0x24 = 0` (body goes) | actor live (`+0x20`), `vt[+0xf0]` true |

They are called by the MULE actor update and by the MULE unit update, not by arbitrary game code [dis]. The decision
is rank-based, not a single distance test:

1. `0x2ad13b0` computes a score for every actor in a MULE unit. It writes the squared distance to the local player
   into `unit+0x248 + i*4` (negative for not-live/not-realizable actors), then sorts/ranks the actors and writes the
   rank into `actor+0x36c` [dis].
2. `DSMuleGameActor::vfunc_28` (`0x2ae1c70`) reads `actor+0x36c` and the unit's entity cap
   `0x22f78f0(actor+0x10)` (= `*(unit+0x80)+0x24`). If rank `< cap` and `actor+0x24 == 0`, it calls `0x22f6e90`;
   if rank `>= cap` and `actor+0x24 == 2`, it calls `0x22f6ec0` [dis].
3. The unit's LOD ranges live in `unit+0x254` / `+0x258`. `DSMuleGameActorUnit::vfunc_18` (`0x2ae2040`) maintains
   them: normal values are **680 m** (low, `0x3db73fc` = `680.0f`) and **700 m** (high, `0x3db7400` = `700.0f`), with
   a 10 m hysteresis constant (`0x3b9c178` = `10.0f`). During a catcher fight they become **236 m** / **256 m**
   (`0x3db73f8` = `236.0f`, `0x3b9c180` = `256.0f`) [dis]. These are the distances per LOD; the rank/cap still
   decides which actors among the in-range candidates actually get a body when the cap is smaller than the number of
   near actors [dis][inf].

So for a camp MULE: body appears when it is one of the nearest `MaxEntityCount` MULE-family actors in its unit and
inside the current high range; it goes when it is no longer near enough or no longer among the nearest cap [dis][inf].

`MsgSleepAIIndividual` does **not** touch LOD or streaming. Its handler `0x2be3270` loads the AI from the component
`+0x50`, tests the message byte `+0x10`, and tail-calls sleep `0x2551cb0` or wake `0x2560d90` [dis]. Both functions
change only the AI state byte `AI+0x48`: sleep sets `2` (or `1` from the pending state), wake sets `0` (or `3`)
[dis]. There is no read of `actor+0x24`, no entity creation/destruction, and no streaming reference in that path
[dis].

Consequences for the authority scheme [inf]:

- **Authority copy has no body, puppet has a body.** The authority cannot gather animation records (there is no
  entity/animation manager to read). The puppet must fall back to the STEER/ACT place path (`enemyAnimPlaces` false,
  `tickPuppets`), so the puppet's body is teleported/steered but is not animated; it will hold its pose or slide
  [inf]. By the authority rule the authority is the game of the Sam the member engages, so its copy is normally
  within ~80 m and has a body; the mismatch is an edge case (unit cap, catcher-fight range shrink) [inf].
- **Authority has a body, puppet has no body.** The authority can gather records, but the puppet has no entity to
  write. The records are simply not applied, and the actor transform can still be written by `tickPuppets` (the
  MULE actor teleport works at LOD 0) [rec][dis]. This is safe: the far puppet is not shown, and its low-LOD actor
  stays in place until its own game realizes the body later [inf]. The authority should keep sending while the
  puppet's Sam is near enough that the body may appear; stale animation samples for a body that appears late should
  be ignored until a fresh sample arrives [inf].

## 2. Camp group logic and sleeping members

`DSMuleCPGameActor` keeps its members at `+0x4c0` (count) / `+0x4c8` (array) and its phase at `+0x214`
(0 normal, 1 return, 2 pre-caution, 3 caution, 4 evasion, 5 alert) [rec]. Its update `vfunc_29` (`0x2b60cc0`) runs
several sub-updates, reads `camp+0x150/+0x478/+0x480` for a rotating member cursor, and reads `member+0x110` (the
member's per-actor `EDSMulePhase`) before calling `0x2b5a660` or `0x2b5a580` [dis]. The group combat fill
`0x2b5fa00` (called from `0x2b60cc0`) reads the local player (`0x23c60b0`), iterates the member list, and builds
camp request notices through `0x2e9fe20` into `camp+0x370`/`+0x3f0` [dis].

The group-level daemons that publish camp facts/orders to members are
`DSAIHTNPlannerDaemonGroupMuleCP::vfunc_8` (`0x2ea3dd0`),
`DSAIHTNPlannerDaemonGroupMuleCPAccessor::vfunc_8` (`0x2eaa860`),
`DSAIHTNPlannerDaemonGroupMuleVehicleUnion::vfunc_8` (`0x2ea4900`), and
`DSAIHTNPlannerDaemonGroupMuleCombat::vfunc_8` (`0x2ea9e00`) [dis]. None of those paths reads the member AI state
byte `AI+0x48` [dis]. The member test that camp group code does use is `0x2ab1490`, which rejects a member when
`actor+0xea4` bit 0 is set, life state `+0xea0` is 3/4/5, or down bits 19/20 of `+0xea4` are set; it does **not**
look at `AI+0x48` [dis]. `DSAIHTNPlannerDaemonGroupMuleCP::vfunc_8` also iterates `camp+0x4c0/+0x4c8`, reads each
member's entity presence (`member+0x68`) and `member+0x368`, calls `0x2ab1490`, and publishes group HTN facts; again
no `AI+0x48` test [dis].

Therefore [inf]:

- Sleeping a member does **not** stall or corrupt the camp's own bookkeeping (phase, member list, request blocks,
  patrol/cursor, postbox, vehicle/driver selection inputs that are read from the actor, not the AI). The paths that
  would cover sensor-pole scanning, reinforcement, alarm spread, sleep/wake and night transitions are camp/actor-side
  and read camp/actor fields; no `AI+0x48` read was found in the camp update, `0x2b5fa00`, `0x2b37eb0`,
  `0x2b5a660`, or `0x2ea3dd0` [dis]. The camp keeps counting the sleeping member as available because `0x2ab1490`
  ignores the AI sleep byte. Not every camp subsystem was traced to its last read, so this is negative evidence, not
  a proof that no path anywhere reads `AI+0x48` [dis][inf].
- Orders/facts sent by the camp to a sleeping member are not lost: the camp writes request notices
  (`MsgDSSetKnowledge` through `0x2b5a660` / `0x2b37eb0`) and HTN facts; an asleep AI simply does not run its planner
  to consume them [inf]. On wake, the member's planner resumes and reads the current camp facts/requests, so it acts
  on the latest order, not a queue of stale orders [inf].
- The real risk is **availability**, not corruption: a camp can assign work to asleep members (because they still
  pass `0x2ab1490`) and that work is not done until wake. If the authority scheme sleeps whole camps in non-authority
  games, their camp-level state machines keep advancing and can leave a newly woken member with obsolete or
  contradictory orders [inf].

`MsgDSSetKnowledge` has a subtlety: `DSMuleGameActor::OnMsgDSSetKnowledge` (`0x2ae72e0`) only writes
`actor+0x110/+0x114/+0x118` when `actor+0x24 != 2` (no body) [dis]. A realized member (LOD 2) therefore does not get
its per-actor phase from that message through the actor handler; its AI/HTN path and the group daemon facts are what
drive it [dis][inf]. This does not change the sleep conclusion, but it means a realized member's `actor+0x110` may
lag the camp phase until it drops LOD or the HTN sets it [inf].

## 3. Native perception and alarm spread

A camp MULE that is awake and native has the ordinary DS perception path [rec][dis]:

- `DSAIVisualSensor` update `0x22ef6e0`; the filter `0x2e5fa40` asks `0x2521960(_, list, 1)` for player stimuli and
  id 4 for cargo, with the list at `*(AI+0x3ad8)+0x40` [rec].
- The no-perception knowledge component `DSMuleNoPerceptionKnowledgeComponent::vfunc_5` (`0x2ae7c30`) injects
  radar baggage (`0x53`), timefall (`0x5b`), near-player (`0x8b`/notice), in-combat (`0x5d`) and temporary-baggage
  (`0x88`) knowledge; camp-less spawned MULEs rely on this because their visual sensor list is empty [rec][dis].
- Camp sensor poles: `0x2b63680` raises the camp to **caution** (phase 3) on a scan hit. It locks its record list
  (`object+0x18`), checks `camp+0x214`, writes phase 3 to `camp+0x214` (and `camp+0x210`), marks the matching scan
  record with a 300.0f value (`0x43960000`), and posts a mission notify [dis].

Because the authority is the one game whose copy is awake and native, the camp MULE reacts to the authority's own
Sam with the game's own sight/scan rules; the authority scheme does not need a mod sight rule or a stand-in target
for the engaged game [inf]. The other games' copies are asleep and do not need to perceive; they are animated/placed
[rec][inf].

Alarm spread, statically [dis]:

1. Camp phase moves to caution/alert by scan `0x2b63680`, script `ForceSetCPPhase` `0x2b649a0`, or camp combat fill
   `0x2b5fa00`.
2. `0x2b37eb0` (camp phase apply; direct callers are `DSMuleCPGameActor::vfunc_29` at `0x2b60d74` and
   `ForceSetCPPhase` at `0x2b64b70`) iterates the member list and, for each member whose `actor+0x110` is below the
   new phase, sends `MsgDSSetKnowledge` (vtable `0x3db66f8`) to the member entity and calls `0x2b5a660` [dis].
3. `0x2b5a660` sends the member up to three `MsgDSSetKnowledge` notices from the camp's request blocks
   `camp+0x270`, `+0x3f0` and `+0x2f0` [dis].
4. `DSAIHTNPlannerDaemonGroupMuleCP::vfunc_8` (`0x2ea3dd0`) maps `camp+0x214` through the table
   `0x7bfb2c8..0x7bfb320` into the group HTN world state [rec][dis].

So in a non-authority game, the camp-level alarm logic must either be allowed to run on the puppet camp (with members
asleep) or be prevented and replaced by the authority's replicated camp phase. The existing `group_enemies` camp
alarm event already forces `camp+0x214` on the receiving game via `0x2b649a0` [rec]; see section 8 for the
interaction.

## 4. Saved state

The MULE manager save section is the pair `0x2b2ba70` (thunk to `0x2b2ba90`, save) and `0x2b11db0` (load), called
from the master save/load `0x2e1e190` / `0x2e11820` [dis]. They serialize the manager's MULE records at
`M+0x7b0` (`M = *(image+0x7bf09d8)`): a count `M+0x7b0+0x18`, a pointer array `+0x20`, stride `0x98`, and a packed
0x80-byte per-record stream [dis].

The saved record contains [dis]:

| Native record field | Serialized meaning |
|---|---|
| `record+0x00..0x17` | position, three doubles |
| `record+0x18..0x3b` | rotation, 9 floats (32 bytes + 4 bytes) |
| `record+0x40` | state byte, low nibble |
| `record+0x44` | state byte, high nibble (3 = dead, 5 = removed in manager paths `0x2b11db0`, `0x2b21ca0`) |
| `record+0x48` | u32 state/timer |
| `record+0x50` | marker/online id (resolved through `0x2f217c0` on load) |
| `record+0x54/58/5c/60` | four floats or u32 timers |
| `record+0x64` | float (distance/countdown) |
| `record+0x68/0x69` | two small bytes |
| `record+0x6c/0x70` | u32s |
| `record+0x74/0x75` | two booleans |
| `record+0x78` | qword timestamp |
| `record+0x88` | u32 |

The save also serializes the camp id list `M+0xd8`/`M+0xe0` and, for each camp, `actor+0xc` and `actor+0x5a4`
[dis]. It does **not** serialize AI object state: `AI+0x48` (asleep/awake) is not in this record or any adjacent one
[dis]. The AI component lives on the body entity; the manager record is an actor-side status record [inf].

Implications [inf]:

- Teleporting a MULE (writing `actor+0x28`/`+0xeb0` through `0x2ad20a0`) and putting its AI to sleep
  (`0x2551cb0`) do not write the player's save directly. The game's own periodic save writes the current manager
  record, so a teleported position **may** become the saved position if the manager record is updated from the actor
  before the save. The authoritative design must therefore either restore the original position/record on
  disconnect/leaving range/loading, or accept that the player's save now has the shared-world position [inf].
- Sleeping AI is not persisted; after a load the body is rebuilt with normal AI state, so the mod must re-apply
  sleep/wake after every load based on the current authority table [inf].
- On disconnect, leaving range, loading or quitting, every locally-owned copy that was slept or teleported should be
  restored to a sane native state: wake AI (`0x2560d90`), stop animation/pose writes, and (if position was
  overwritten) either leave the shared-world position deliberately or restore the actor transform from the local
  manager record before letting the game save [inf]. The safest order is to restore before any save/disconnect,
  because the MULE manager save only records what the game currently has [inf].

## 5. Cargo theft and puppet cargo

The game's cargo is the `DSBaggage2Manager` (`*(image+0x7bf4968)`) record system [rec]. A MULE carries stolen cargo as
a carrier: `EDSBaggage2CarrierType` has `Mule = 8`, and `EDSBaggage2SlotType` has `MuleBackPack = 24` [rec]. The
cargo record's holder is read through record `+0x80` (carrier type) and `+0x90` (carrier) [rec]. The HTN domain
contains the theft behaviours `mule_chase_baggage_pickup`, `sticky_gun_baggage`, `pickup_baggage`,
`mule_walk_to_baggage_to_sticky_gun`, `mule_lock_on_baggage_with_sticky_gun`, `mule_deliver_baggage`,
`give_up_pickup_baggage`, and terms `DsHasMuleBackpackBaggage0`, `DsHasMuleTemporaryBaggage0`,
`DsGetMuleCurrentlyCarriedBaggage0`, `DsIsMulePickingUpBaggage1`, `DsMuleGetStickyGunTargetBaggage1` (name strings
at `0x4015578`, `0x4015672`, `0x4067c1b`, `0x4015b07`, `0x4016090`) [dis]. The known sticky-gun term helper is
`0x2ed3fc0` (reads player status, vehicle id, resolves the baggage) [rec][dis].

Pick-up/carry/drop path, statically [dis][rec][inf]: the HTN chooses a behaviour (`mule_chase_baggage_pickup`,
`sticky_gun_baggage`, `pickup_baggage`), the sticky-gun or walk-to term resolves the nearest pickable baggage, the
pick-up animation moves the case into the MULE's `MuleBackPack` slot (slot 24), and later `mule_deliver_baggage`
delivers it to a postbox or the MULE drops it on being downed/dead. The porter's own hand slots are `LeftHand` 6 and
`RightHand` 7; whether a MULE ever carries a case in a hand slot for more than the pick-up animation is `unknown`
(the settled carried state is the back slot) [rec][inf]. The exact native calls behind `pickup_baggage` /
`mule_deliver_baggage` were not traced further; the known sticky-gun term helper is the boundary above [dis][inf].

What happens in game A when the authority MULE steals the porter's cargo is entirely local to game A's
`DSBaggage2Manager` [rec][inf]. Game B (a puppet) has its own independent cargo manager and does not gain that
cargo record [rec][inf]. Therefore [inf]:

- For a puppet MULE to **show** the carried case, the authority must send at least the carried cargo item hash
  (`DSGameBaggageListItem+0x30`, record `+0xc8` [rec]) and the slot/helper (back/hand). The puppet game then needs a
  visual-only case model attached to the puppet MULE's `MuleBackPack`/hand helper; real `CreateBaggage` /
  `AddBaggageToPlayer` records are not suitable because they would create real save-backed cargo owned by the wrong
  side and count it for the wrong porter [rec][inf]. There is no existing visual-only MULE cargo path; the closest
  building blocks are the partner-body visual cargo stack (`mod/cargo_snapshot.*`, `mod/carry_visual.*`) [rec].
- Stolen cargo from game A seen in game B: by default game B sees nothing on the MULE, and if game A later hands the
  camp to game B, game B still does not have the stolen cargo record. Full consistency needs a separate stolen-cargo
  sync (or keeping the cargo authority fixed until delivered) [inf]. The existing `group_cargo`/handover machinery
  shares player-to-player records, not MULE postbox delivery [rec][inf].
- What must be copied for the authority's own copy remains the same as for any member: animation records, place,
  heading, aim, life/condition. Carried cargo is an extra visual/data channel, not part of `enemyanim` [inf].

## 6. Trucks, drivers and riders

A riding MULE is detected by `mod/enemies::rides`: the actor's entity (`actor+0x68`, less 0x20) has a parent entity
at `entity+0x70`, the truck [rec]. The MULE actor teleport does not move a rider; the current position sync leaves
riders alone (`Fast` flag, `groupmules` skips them) [rec]. The same applies to the authority scheme [inf].

What would be needed [inf]:

- The truck itself must have an authority. `VehicleEntity` / `VehicleGameActor` have their own streaming, LOD and
  online-vehicle paths (`game_offsets.md`, vehicles and riding), so the camp authority table must be extended (or a
  second table used) to choose one game whose truck is authoritative, and to share its transform/velocity/wheels
  [rec][inf].
- Occupants must be slaved to the shared truck. A rider's entity is parented to the truck; writing the shared truck
  transform moves the rider, but the rider's own animation and AI must still be asleep + animated for non-authority
  games. The rider's records are gathered from the authority's rider, whose actor teleport is not used [inf].
- Driver AI (route selection, road navigation, stopping at posts) is camp/group code; the authority must be the only
  game where the driver's AI runs, or the shared truck must be fed the driver's controls [inf].
- Wheel posing is a separate problem already solved for display vehicles; for an authority truck the wheel joints
  and steering come from the authoritative truck's physics [rec].
- Until that exists, the practical rule is to exclude riding MULEs from camp authority and leave them native in every
  game, accepting the same divergence the current `groupmules` already documents [rec][inf].

## 7. Demens

Homo Demens use the same `DSMuleGameActorUnitResource` / `DSMuleGameActorUnit` / `DSMuleGameActor` classes with
`EDSMuleType` 2 (`0x4c0e698`: 0 Normal, 1 Friendly, 2 Demens, 3 Warriors_Particle, 4 Warriors_Battle) [rec]. Demens
bodies add `DSDemensComponent` (descriptor `0x4c1abb0`) [rec]. Their weapons are the lethal/area set
`DemensAssaultRifle`, `DemensShotGun`, `DemensElectricalGrenade`, `EnemyDemensFixedGun` (name strings
`0x3d948c0`, `0x3d948d8`, `0x3d94968`, `0x3d95590`) [dis][rec]. Initialization gives a Demens actor weapon id `0x4f`
(`DemensAssaultRifle`) when no weapon list is configured (`0x2aae543..0x2aae58c`) [rec][dis].

Death and corpses [inf, unless tagged]:

- `0x2aa8000(actor, kind)` maps kind 3 (dead) to defeat request 5 and actor state 3 [rec][dis].
- The game has exports for dead-MULE cleanup and necrosis: `DsMuleMissionCommand_sExportedRemoveDeadMules`
  (`0x2b64380`) and `DsMuleMissionCommand_sExportedStillExistDeadBodyBecomingGazer` (`0x2b645d0`) [dis]. A dead
  MULE/Demens body can become a BT/gazer later; that is the game's own necrosis path [inf].
- Because the current `group_enemies` shares only "down/dead by UUID" and each receiving game calls its own
  `0x2aa8000`, **each game produces its own corpse** for the same dead Demens/MULE [rec][inf]. In an authority scheme
  that mirrors conditions, the same duplication would happen: every game applies dead locally. The duplicates are
  consistent in identity (same locator UUID) and place, but each game's corpse, its save record, its cleanup timer and
  its eventual necrosis are independent [inf]. Whether players can see two corpses in the same shared world depends on
  whether the mod hides bodies in the other games; no hide/remove path is currently used for MULE corpses [inf].
- Lethal deaths should therefore stay authority-owned and be replicated once, with the non-authority games
  suppressing/hiding their corpse and necrosis, or the design must accept duplicated corpses. A safe hide/removal is
  `unknown`; `RemoveDeadMules` is a candidate but untested for live use [dis][inf].

## 8. Concrete design

This is the proposed shape, not an implementation. It reuses `mod/authority.h` for the authority rule, `enemyanim.h`
for records, `enemyhit.h` for conditions, and `enemies.h` for identity and camp reads.

**Identity key.** Continue to key a MULE by 52 bits of its locator UUID (`enemies::key`, same in every game) [rec].
Key a camp by the same function on its locator UUID (`enemies::readCamps` already reads `camp+0x18` -> locator UUID)
[rec]. Members of a camp are the actors in `camp+0x4c0/+0x4c8` [rec].

**Granularity.** Authority is **per camp**, not per member, for world MULEs/Demens. The camp's member list, phase,
patrol/cursor and postbox logic are one group; splitting a camp between two authorities would make one game drive
half the members while the other drives the rest [inf]. Mod-spawned trap members stay per-member as today [rec].

**Initial authority.** On first sight of a camp (first `readCamps` with a live camp and at least one member in
range), every game computes the nearest able Sam to the camp's place (`camp+0x290..` transform or the nearest member's
position) using the existing `authority.h` rule; ties to lowest player id. The game whose Sam wins claims the camp,
wakes its own members, and sends [inf]. A camp with no Sam within the claim radius (recommend 80 m, as `authority.h`)
has **no authority**; each game leaves its members native, which is harmless because they are LOD 0 or far [inf].

**Range limits.** Use the existing `authority.h` numbers: candidate within 80 m, threat candidate out to 150 m,
hand-over hold 1.5 s (0.3 s for a threat), hand-over only when more than 8 m nearer [rec]. Add a camp-level claim
release when no Sam is within ~100 m of any member or camp alert point for ClaimStaleMs (1.5 s); old authority sleeps
its copies when it releases [inf]. The LOD realization ranges are the game's own (680/700 normal, 236/256 during a
catcher fight); the authority scheme does not change them [dis].

**Who tracks which camp.** Each game runs `enemies::readCamps` + `enemies::readMules` every look (or a slower cadence
for far camps). A pure `mod::authority::Table` keyed by camp key records epoch, holder, last heard, threat, and the
camp's member keys. A new epoch in the STEER key (bits 40..47) settles races exactly as `authority.h` does [rec].
The authority says its camp through the existing STEER/ACT paths: a per-camp STEER group (one cell at the camp
centre, or reuse `groupmules` cells) carries each member's place/heading/epoch; ACT carries the authority's animation
samples, conditions, and camp phase [inf].

**What is written to a puppet each tick [inf]:**

- For each member of the camp whose copy is a puppet: AI asleep via `MsgSleepAIIndividual` (`0x2be3270` /
  `0x2551cb0`), re-asserted when `AI+0x48` is not asleep.
- Authority animation records (from the awake member's body) written every game frame through the game's setters, and
  the puppet placed between the last two samples, exactly `enemyAnimFrame` [rec].
- Fallback place: when no fresh animation sample exists, `tickPuppets` places the puppet toward the authority STEER
  place with the MULE actor teleport (`0x2ad20a0`); do not write actor transform if the member is a rider [rec].
- Life/stamina/condition and hit forwarding: reuse `enemyhit.h` (`enemyAnimFrame`/`tickEnemyHits`), so a puppet does
  not die from a local hit and follows the authority's condition [rec].
- Camp phase/actor phase for HUD/BGM: copy `actor+0x110/+0x114` from the authority's awake members and the authority's
  `camp+0x214` to the puppet camp **only** as a display/hint, not by driving the puppet camp's native logic. See the
  risk list; the existing `CampSync` already does camp phase by event and should be reconciled [inf].
- Do **not** write AI sleep state into any save-backed field; the manager record (`M+0x7b0`) is the game's save, and
  sleep is not in it [dis][inf].

**Hand-over.** When a new game claims a camp, it wakes its member copies (AI wake, and if the member is realized,
the game's own perception will see the new authority's Sam); the old authority hears the later epoch and puts its
members to sleep. The old authority keeps sending until the new epoch is stable to avoid a visible gap; the new
authority may also inject the wake notice from `research/mule-engage.md` for camp-less-like immediacy, but a camp
member should get it from the camp phase facts [rec][inf]. On hand-over, restore/leave the actor transforms to the
last shared places; do not teleport a newly-woken member back to its old local save position [inf].

**Restore and when [inf]:**

- **Leaving range:** authority releases the camp when no able Sam is near; wake all local copies and stop writing
  them, leaving them where the shared world last put them (or optionally snap to their local manager-record
  position before the next save).
- **Disconnect:** the same release; other games replace the authority after 3 s (existing stale rule).
- **Loading / world change / Game Over:** `animDrop`, `trapAuth.forget`, camp table clear, no writes; after the
  world is back, recompute authorities from scratch and re-apply sleep/wake.
- **Quitting:** nothing extra in the other games; they only need the stale-authority timeout.

**Interaction with the existing `group_enemies` [inf]:**

- **Down by UUID.** Keep `enemies::Sync` as the fallback/transition path for down/dead events for world MULEs. In
  the authority scheme, prefer authority conditions for puppets, but mark `enemySync.applied` when a condition
  already handled the same key/kind, so the two paths do not double-defeat a copy. The reverse (a down detected by
  `group_enemies` while authority says up) must keep the copy down until the authority confirms up; no native get-up
  is known [rec].
- **Camp alarm events.** Keep `CampSync` only for the transition from calm to alerted, but make the authority the
  source of truth: a puppet camp that receives the authority's phase should mark `campSync.applied` to avoid echo.
  `nativeAlert` (`0x2b649a0`) is the receiver-side apply and is already pinned in `enemies.cpp` [rec].
- Do not run `nativeAlert` on the authority's own camp from its own observation (echo). The existing
  `CampSync::observe` already suppresses what was applied locally; reuse that logic with the authority epoch [rec].

**Risk list (high to low) [inf]:**

1. Camp phase writes in puppet games can drive native camp logic (BGM/scan/reinforce) even with members asleep.
2. Realized members do not take `actor+0x110` from `MsgDSSetKnowledge` (`0x2ae72e0` LOD gate), so phase copying needs
   a different path for LOD 2 members.
3. Cargo theft and stolen-cargo state are per-game; a hand-over can orphan the stolen cargo.
4. Dead Demens/MULEs duplicate as corpses in every game and each can independently necrosis into a BT/gazer.
5. Riders/drivers cannot be moved by actor teleport and need the truck authority, which is not designed here.
6. Authority copy with no body gives no animation records; puppets with bodies would slide.
7. Save safety: teleported positions may be saved if not restored before the game writes the MULE manager section.
8. Bandwidth: a whole camp of animation records every frame is much larger than the current trap-member payload; the
   visible/member cap must be respected.
9. Sleeping members still pass `0x2ab1490`; a camp may assign work to them and be surprised at wake.
10. The `AI+0x48` state is per-body; after a load or LOD drop/re-realize, sleep must be re-applied before the puppet
    AI runs a frame.

## Ranked live hypotheses

- H1: sleeping every member of a puppet camp (`MsgSleepAIIndividual`) and animating/placing them from the authority's
  awake copies keeps the camp calm in the puppet game while its `camp+0x214` stays unchanged.
- H2: writing the authority's `camp+0x214` into the puppet camp (via `0x2b649a0` or direct) changes BGM/HUD and the
  camp's group facts even with all members asleep.
- H3: a realized member's `actor+0x110` does not follow `MsgDSSetKnowledge`; only dropping it to LOD 0 or using the
  HTN/daemon path changes it.
- H4: waking a member that was asleep for the whole alarm leaves its HTN facts current, and it engages within one AI
  tick of wake without a hand-injected notice.
- H5: a camp whose members are all asleep still completes postbox/cargo theft bookkeeping in the camp actor; those
  orders become visible only when a member wakes.
- H6: a MULE teleported while AI is asleep and then saved records the teleported position in the MULE manager save;
  restoring the local manager record before save prevents that.
- H7: stealing cargo in the authority game produces no cargo record/visual on the puppet MULE until a visual-only
  carried-case path is added.
- H8: applying dead to the same Demens in every game creates one corpse per game and the same locator UUID; each
  corpse follows its own necrosis timer.
- H9: a rider MULE asleep and animated by the authority's rider still follows the local truck in each game; without
  truck sharing the puppet rider diverges from the authority's truck.
