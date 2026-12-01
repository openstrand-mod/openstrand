# MULE hits across authority and puppet copies

Engineering reference for contributors implementing hits on MULE puppets in DEATH STRANDING DIRECTOR'S CUT,
Steam build 13300582. This document describes static damage paths, callable boundaries and remaining live questions.

Evidence tags apply to the paragraph or table row containing them: **[dis]** executable disassembly, decompiled
control flow or reflected metadata checked against the executable; **[rec]** an existing repository record;
**[inf]** an implementation inference or proposed experiment. Unknown means the property was not established.
No game was launched for this research. The image's preferred base is `0x140000000`; addresses below are RVAs. [dis]

- [Integration boundary](#integration-boundary)
- [Damage component and records](#damage-component-and-records)
- [Damage sources and reactions](#damage-sources-and-reactions)
- [Detecting a local hit](#detecting-a-local-hit)
- [Applying a remote hit](#applying-a-remote-hit)
- [Sleeping copies](#sleeping-copies)
- [Authority state and recovery](#authority-state-and-recovery)
- [MULE attacks on the porter](#mule-attacks-on-the-porter)
- [Byte checks](#byte-checks)
- [Ranked implementation recommendation](#ranked-implementation-recommendation)
- [Live hypotheses](#live-hypotheses)

## Integration boundary

The [authority design](multi-sam-authority.md) makes one MULE native and awake and puts the other copies' AI to sleep.
Their animation controls are copied every frame by `mod/enemyanim.h` and `enemyAnimFrame`; authority selection is in
`mod/authority.h`. This does not synchronize damage, restraint or recovery. [rec]

The useful damage boundary is a **normalized 0x90-byte record**, between the incoming message and the component's
damage queue. It preserves more than a health decrement: attack id, conscious damage, hit joint, direction and
source actor id. Queueing that record lets the receiving MULE run its native damage, reaction and knowledge paths.
The record contains an intrusive weak pointer; its bytes cannot be transported or copied as a complete object. [dis]

The smallest proposed implementation captures this record on the struck puppet, suppresses its local application,
and sends a pointer-free event to the current authority. Only the authority applies it and publishes resulting
life/down/restraint state. The native hit path remains unverified with a remote Sam's body as source. [inf]

Two corrections to assumptions are material:

- Actor defeat `0x2aa8000(actor, kind)` maps kinds `0,1,2,3` to queued requests **`1,2,3,5`**, respectively. Dead
  is request 5, not `kind+1`. [dis]
- The normalized record's second float comes from `DSAttackParameter.ConsciousDamage` (`+0x2c`), through
  `0x298c3d0`; it is not simply the resource's `StaminaDamage` (`+0x28`). Pool names must stay distinct. [dis]

## Damage component and records

### Component identity and dispatch

`DSMuleDamageComponent` has descriptor `0x4c11870`, size `0x6e0`, primary vtable `0x3db9d28` and constructor
implementation `0x2aed520`. It derives from `EntityComponent`; its owning entity is `D+0x48`. Actor `A+0xe90` is
the component on the realized actor path; inside the component, `D+0x678` points to an actor-binding component whose
`+0x58` is `A`. `D+0x668` is the body entity used by damage code and `D+0x670` the animation manager. [dis]

| Boundary | RVA or vtable byte offset | Arguments / operation |
|---|---|---|
| `MsgDamage` callback | `0x2b2d250` → `0x2b020f0` | `RCX=D`, `RDX=MsgDamage*`; makes and queues a record. [dis] |
| `MsgVehicleDamage` callback | `0x2b2d2e0` → `0x2b0aec0` | `RCX=D`, `RDX=message`; `message+0x10` points to the damage payload. [dis] |
| `MsgEntityUpdate` callback | `0x2b2d280` → `0x2b08c20` | Runs recovery, drains pending damage, updates reactions. [dis] |
| Normalize damage | `vt+0x158` → `0x2af89f0` | `RCX=D`, `RDX=P`, `R8=I`, `R9=R`; described below. [dis] |
| Modify normalized amounts | `vt+0x160` → `0x2af8b00` | Same four arguments; handles vehicle and attack-specific cases. [dis] |
| Final normalization | `vt+0x168` → `0x2af8eb0` | Same four arguments; additional attack-specific amount overrides. [dis] |
| Reject record | `vt+0xa8` → `0x2afd7a0` | `RCX=D`, `RDX=R`; `AL=1` rejects. Called on receipt and again on queue drain. [dis] |
| Append record | `0x2af1660` | `RCX=D+0x50`, `RDX=R`; copies with weak-pointer registration. [dis] |
| Process queued record | `0x2b23440` | `RCX=D`; selects, scales, applies and removes one queued record. [dis] |
| Apply pool loss / choose down state | `0x2b26320` | `RCX=D`, `RDX=R`; then native reaction runs. [dis] |

These message handlers are callback-table entries, **not** `MsgDamage` virtual slots in the component vtable.
The virtual `+0x158` is a record builder. The slot numbers above are offsets in bytes from the primary vtable. [dis]

### Incoming message and attack context

Let `M` be the `0x110`-byte, 16-byte-aligned `MsgDamage`, vtable `0x3d07e38`, and `P=M+0x20` its embedded payload.
Its ordinary constructor is `0x236d990(M)`. That constructor alone does not supply the DS attack context the MULE
handler requires. `0x294dd50(P)` follows `P+0x28` to an attack link, resolves its context weak pointer, checks for
`AttackEventContextGame`, and returns context `+0x120`, called `I` here. An invalid context can produce the sentinel
pointer `0x120`; do not construct a context-free message. [dis]

| Message offset | Content | Evidence |
|---|---|---|
| `M+0x20` | `DamageTypeResource*` | Getter `0x2365980`. This is distinct from `EDSAttackId`. [dis] |
| `M+0x30` | Impulse vector, four float storage lanes | Reflected `Impulse`; copied into `R+0x40`. [dis] |
| `M+0x40` / `+0x44` | Impulse multiplier / `ImpactSeverity` | Porter damage `0x271bc60` multiplies impulse by `+0x40`; `+0x44` reflected. [dis] |
| `M+0x48` | Attack-event link pointer | Used to resolve DS context by `0x294dd50(M+0x20)`. [dis] |
| `M+0x60` | Attack context pointer used by Damager/Instigator getters | Getter `0x23659c0` calls `0x245eaf0`; Instigator getter chain follows context parents. [dis] |
| `M+0x68` / `+0x98` | Core amount / multiplicative scale | CoreAmount getter `0x23659a0` returns their product. [dis] |
| `M+0x70` | Normal vector | Reflected; copied into `R+0x30`. [dis] |
| `M+0x88` | ModelPartIndex | Reflected. It is not the MULE record's hit-joint index. [dis] |
| `M+0xa0` | World impact position, three doubles | Copied into `R+0x10` by builder `0x2af89f0`. [dis] |
| `M+0xb0` | Hit joint / skeleton index, signed 32-bit | Copied into `R+0x60`; `-1` is the synthetic default. [dis] |

The payload hit-result updater `0x2318810(P, physicsHit*)` fills position at `P+0x80`, normal at `P+0x50`, and
joint index at `P+0x68`. It resolves the joint under the hit entity's critical section at `entity+0x288`. [dis]

`I` is the `DSAttackEventInfo` embedded in `AttackEventContextGame`. The builder reads `I+0x08` (event identifier),
`I+0x0c` (u16 attack id), `I+0x18` (`DSAttackParameter*`) and `I+0x20` (source GameActorID). The source id's origin is
visible in `0x298ac90(entity, attackId)`: it resolves the instigator entity and reads its GameActorID `+0x314` under
the entity's shared lock at `+0x318`. [dis]

`AttackEventContextGame` has size `0x1a0`, vtable `0x3f3ea00`, constructor `0x3749370`. Its base context's damager is
an intrusive weak pointer starting at context `+0x68`; `0x245eaf0(context)` resolves it. `0x245eb10(context)` follows
parent context pointers at `+0x50` to the root. Root `InstigatorData` is at `+0x80`: weak Player at `+0`, weak Entity
at `+0x18`, faction pointer at `+0x30`, flags byte at `+0x38`. [dis]

Consequently, comparing only the immediate damager misses player-thrown cargo and player-owned projectiles. Compare
root instigator entity/player as well as the DS source id. The appropriate ownership policy for a vehicle with
several occupants is unknown. [inf]

### Normalized record

`R` has queue stride `0x90`; `0x2aeed90(dst,src)` copies its members and registers the weak pointer. All offsets
below are relative to `R`, not `M` or the component. [dis]

| Offset / size | Meaning | Builder / use |
|---|---|---|
| `+0x00`, float | Life damage | `0x298c710(P,0,0)`, then attack-specific overrides. [dis] |
| `+0x04`, float | Conscious / knockout damage | `0x298c3d0(P,0)`; normally parameter `+0x2c`. [dis] |
| `+0x08`, float | Reaction strength / selector | Set for vehicles, rope preparation and several other attacks; exact general meaning unknown. [dis] |
| `+0x0c`, u16 | `EDSAttackId` | From `I+0x0c`. [dis] |
| `+0x10`, 24 bytes | Impact world position, three doubles | From `P+0x80`. [dis] |
| `+0x30`, 16 bytes | Surface normal | From `P+0x50`. [dis] |
| `+0x40`, 16 bytes | Impulse / attack direction | From `P+0x10`; may be replaced with victim minus impact position. [dis] |
| `+0x50`, u32 | Attack-event identifier | From `I+0x08`; used by incoming deduplication. [dis] |
| `+0x58`, u64 | `DSAttackParameter.AttackFlag` | From parameter `+0x90`; not generic damage flags. [dis] |
| `+0x60`, i32 | Hit joint index | From `P+0x68`; synthetic default `-1`. [dis] |
| `+0x64`, u32 | Source GameActorID | From `I+0x20`; default `0x1fffff`. [dis] |
| `+0x68`, 24 bytes | Intrusive weak pointer to damager Entity | Resolved entity's `+0x20`, plus two list links. [dis] |
| `+0x80`, byte | Copied per-record byte | Initialized to zero by synthetic record builders; meaning unknown. [dis] |

Unlisted padding has no established meaning. Zero it when constructing a fresh record. Never serialize the weak
pointer's links at `+0x70/+0x78`. Entity identity in a network event must be a mod identity, resolved separately in
the receiving game. [inf]

The component holds `{i32 count, i32 capacity, R* items}` at `D+0x50`. It also has a recent-event array at
`D+0x1b0`, containing event-id/time pairs. `0x2afe760(array,eventId,floatWindow)` tests that cache and
`0x2b11d30(array,eventId)` records receipt. These are deduplication state, not monotonically increasing hit counters.
The update can empty the pending queue between mod ticks. [dis]

### Damage parameter and pools

`DSAttackParameter`, descriptor `0x4bde8b0`, is `0x98` bytes: u16 id `+0x20`, life damage `+0x24`, stamina damage
`+0x28`, conscious damage `+0x2c`, blood damage `+0x48`, impulse multiplier `+0x70`, player reaction byte `+0x74`,
and u64 `AttackFlag` `+0x90`. The normalizer computes damage through native helpers; it does not just copy `+0x24`.
For example, it includes attack-specific scaling, charge and damage attenuation. [dis]

The component's active pools in `0x2b26320` are life `D+0x1ec`, remaining knockout/conscious pool `D+0x1f0`,
accumulated fainting `D+0x1f4`, and accumulated sleep `D+0x1f8`. Corresponding limits are `D+0x1dc`, `+0x1e0`,
`+0x1e4`, `+0x1e8`. Life and the remaining pool subtract record amounts with a floor of zero; special attacks add
to fainting or fill sleep instead. Native difficulty and immunity rules can alter these operations. [dis]

Actor life `A+0x330`, stamina `+0x334` and its unit configuration are existing registry observations. They are not
a replacement for these realized component pools: a write to one actor float does not execute the component's
reaction, damage knowledge or restraint transitions. [rec][dis]

## Damage sources and reactions

### Attack identifiers and ingress

These values are the reflected **u16 `EDSAttackId`**, descriptor `0x4bd7d58`. They are not the four-byte
`EDamageFlagsGameExported`, generic `DamageTypeResource`, or the defeat-request integer. [dis]

| Source | Attack ids | Established receiving route |
|---|---|---|
| Porter fists / gloves | `0x117..0x119` PlayerComboA; `0x11a..0x11c` PlayerGloveComboA | `MsgDamage` → DS context → normalized record; `vt+0xb0` explicitly recognizes these ids. [dis] |
| Porter kicks / tackle | `0x11e` LowKick, `0x11f` Stomp, `0x120..0x123` skeleton attacks, `0x124..0x126` jumping attacks; `0x10b` Tackle | Same handler; dedicated reaction predicates and branches. [dis] |
| Cargo in hand / thrown cargo | `0x104` BaggageAttack, `0x105` BaggageAttackBig, `0x106` BaggageThrow | Same normalized record; builder and reaction code distinguish these ids. [dis] |
| Bola | `0x1e` BolaGun, `0x1f` BolaGunLv2; also `0x102/0x103` BolagunStrong/Weak | Same handler; restraining behavior depends on current animation/actor state and damager entity. [dis] |
| Lethal rifle | `0x01..0x04` AssaultRifle levels | DS parameter determines damage; same `MsgDamage` ingress. [dis] |
| Non-lethal rifle / shotgun | `0x3e..0x41` rifle rubber; `0x48..0x4a` shotgun rubber | DS parameter and flags determine knockout loss; same ingress. [dis] |
| Vehicle | `0x157` Tackle, `0x158` TacklePlayer, `0x159` PreliminaryTackle, `0x15a` WheelStamp, `0x15b` Explosion | Dedicated `MsgVehicleDamage` ingress as well as vehicle-specific record adjustments. [dis] |
| Strand interaction | `0x15c` PlayerRopeStrangle, `0x15d` PlayerRopeStranglePreparation | Preparation changes actor/animation state; rope reaction uses `vt+0x1f0`. [dis] |

`0x298ac90(entity,u16 attackId)` creates/retrieves an attack event with DS attack information and source ownership.
The melee area path `0x2993c70` → `0x29934e0` queries physics, resolves each hit entity and joint, builds a payload,
and schedules delivery. This establishes an area-hit route; it is not proof that every player weapon uses that
one producer. [dis]

Unknown: the complete producer call chain for each porter melee animation, cargo flight impact, bola projectile,
lethal/non-lethal projectile and strand counter initiation. The ids and receiving branches above are established;
the exact projectile/counter constructors and their lifetimes are not. Capture at MULE receipt avoids relying on
those untraced producer-specific constructors. [dis][inf]

### Pool loss, stagger and down kinds

`0x2b23440` calls `0x2b26320(D,R)` before `0x2b0b760(D,R)`, which chooses animation reactions. It filters the queue
again, selects a record, applies a difficulty divisor to its amounts, and may choose a defensive/parry branch
instead of ordinary damage. Applying at this boundary preserves the authority's own defensive decision. [dis]

The state selector in `0x2b26320` has old/new state at `D+0x310/+0x314`: 0 ordinary, 1 knocked, 2 fainted,
3 asleep, 5 dead. Life `<=0` sets actor state 3; knockout pool `<=0` sets state 4 and knocked bit 19; accumulated
fainting reaching its limit sets state 4 and bit 20; accumulated sleep reaching its limit sets state 4 and bit 21.
The actor flags are not a packed single enum: several bits can coexist in some paths. [dis]

`0x2b0b760` and `0x2b0cf90` combine old/new state, attack id, impulse, hit joint and animation tags to choose a
reaction. They write animation controls via `D+0x670`, use ragdoll/mover components, and dispatch knowledge. A bare
life/stamina store skips these choices. Exact animation-control names for every reaction are unknown. [dis]

For bola, `0x2afe7d0(D,R)` recognizes ids `0x1e/0x1f` only when component state `D+0x6d0 != 2` and actor flag bit 3
is clear. `0x2b0b760` can send `MsgDSBolagunTargetCheck` to the record's damager entity, carrying the victim weak
pointer and a directional selection. Reproducing only the amount cannot create the bola attachment/rope. [dis]

For strand, `0x15d` takes an early branch in `0x2b26320`: sets actor `+0xea4` bit 10, requests actor state 2, and
may set `+0xea8` bit 4 for a locally attributed hit. Rope ids `0x15c/0x15d` reach `0x2b1beb0` (`vt+0x1f0`) from
the down reaction path. This sets the bool control indexed by `D+0x324`, clears that indexed by `D+0x31c`, and uses
record `+0x08` for the preparation control indexed by `D+0x360`. The strand interaction is a sequence, not one
damage amount. The exact counter-to-final-restraint call sequence is unknown. [dis]

`0x2b1e190(D,flags)` has an additional branch for `0x1000000` (actor flag bit 24): it requests state 4, clears bits
19..21 and sets bit 24. This is a distinct down representation. **Its identification as strand-tied is unknown**:
the only direct caller found passes `0x80000`, and the rope reaction does not call this function directly. Do not
ship bit 24 as a proven strand-tie flag. The separate reflected `EDSNpcDefeatType` has `Restrained=3`; that does not
identify an actor flag or a callable setter. [dis]

## Detecting a local hit

### Preferred capture point

Wrap `DSMuleDamageComponent` primary virtual `+0x158`, originally `0x2af89f0`. Windows x64 convention:

```cpp
// Return value is not consumed by the observed caller.
void BuildMuleHit(void* component, void* payload, void* dsInfo, void* outRecord);
// RCX                 RDX            R8            R9
```

The wrapper calls the original with untouched arguments, then reads the completed record. The original tail-jumps
to `vt+0x168`; a proper call/return wrapper observes the result after both `+0x160` and `+0x168` modifications.
The incoming event has already passed the recent-event cache when this builder runs. Both ordinary and vehicle
ingress use it, although the vehicle handler can further alter the record afterwards. [dis]

For an exact vehicle capture, wrap its handler too and capture the record immediately before append or the
`0x2b1dbb0` alternative. `+0x158` alone captures its pre-adjustment joint/direction. No single vtable slot observed
here represents every final vehicle-hit path. [dis]

The original rejection predicate at `vt+0xa8` can be extended per puppet to return true after capture. This
prevents ordinary queueing and removes pre-existing queued records at drain time. Preserve the original answer
for awake authorities and unrelated entities. This does not cover synthetic defeat, reset, rope messages or
non-damage side effects of the vehicle handler. [inf]

### Source attribution and event identity

Use all of the following, resolved while the message/context is valid:

1. Victim: `D+0x48`, checked against the registry member's live entity/actor generation. [inf]
2. Source actor id: `R+0x64`, compared with the local porter's current actor id. Do not hard-code a raw id from a
   different process or serialize it as a cross-game identity. [dis][inf]
3. Root context instigator: resolve `M+0x60`, follow `0x245eb10`, inspect root `InstigatorData` entity/player,
   and compare with the local porter/Player. This distinguishes player-owned cargo/projectiles from arbitrary
   collision damage. [dis][inf]
4. Immediate source: resolve `R+0x68` to identify the weapon/cargo/entity responsible; keep it distinct from the
   root instigator. [dis]

Assign a mod event sequence and include victim id, authority epoch, attacker player key, event sequence and native
event id. Deduplicate retransmission at the authority. The native event id is process-local and can represent an
attack spanning several contacts; it is not a globally unique network id. Define whether multiple body contacts
are one hit from the observed native acceptance, not from elapsed time alone. [inf]

No field was established that monotonically changes on **every** accepted hit. `D+0x23c` is a float timestamp
written while processing damage, `D+0x50` is a draining queue count, and the recent-event cache tracks suppression.
Polling those can miss several hits, blocked hits, or equal timestamps in one frame. A function wrapper is the
cheap lossless candidate; its live call rate and threading are unknown. [dis][inf]

## Applying a remote hit

### Native normalized-queue candidate

The least context-dependent callable found is the array append used by the native handler. Its observed ABI is:

```cpp
int AppendMuleHit(void* arrayAtComponentPlus50, const void* record); // 0x2af1660
// RCX = D + 0x50; RDX = address of a stable, aligned record.
void DrainMuleHits(void* component);                              // 0x2af97d0
```

`AppendMuleHit` allocates if needed, constructs the record with `0x2aeed90`, increments the count, and returns the
old count. `DrainMuleHits` repeatedly calls `0x2b23440` until the queue is empty. Prefer normal component update
to drain it; actor defeat uses an immediate drain, which proves an existing synchronous caller but not safety
from an arbitrary hook or thread. [dis][inf]

Proposed application on the existing game-thread command boundary:

1. Revalidate member, actor state, component, authority epoch and per-event deduplication. Resolve player key to
   this game's body; do not resolve an incoming process address. [inf]
2. Construct a fresh aligned `0x90`-byte record. Fill amounts, reaction selector, u16 attack id, impact position,
   normal, impulse, native event metadata, flags and joint from the captured scalar event. Reject nonfinite
   values; validate the joint against the receiving skeleton. [inf]
3. Map `R+0x64` separately. A body without GameActorID uses invalid `0x1fffff`; never borrow the authority's local
   porter id merely to make the event appear valid. That invalid value suppresses ordinary damage knowledge in
   the routine below, so this restricted replay initially tests damage/reaction only. [dis][inf]
4. Construct `R+0x68` as a real weak pointer: zero its three qwords; set the first to `body+0x20` only for a live
   Entity; call `0x191c790(&R.weak)` to link it. Append, then call `0x191c810(&R.weak)` to unlink the temporary.
   The queued copy owns its own weak-pointer links. These helpers are void, with the pointer in `RCX`. [dis][inf]
5. Let the native component process it, sample the resulting pools/state, and publish a monotonic authority
   state sequence. Guard capture wrappers against generating an echo from locally injected events. [inf]

The record copied from the sender is normalized **before** `0x2b23440`'s difficulty scaling. Replaying an observed
post-difficulty pool decrement there would apply scaling twice. Different difficulty/configuration in the games
means the authority's result can intentionally differ from what the puppet would have decided. [dis][inf]

The append does not acquire a component queue lock. Weak-pointer helpers acquire their own hashed SRW lock;
damage code acquires entity transform/actor-id locks when needed. These do not make arbitrary concurrent queue
mutation safe. Network callbacks must enqueue mod-owned scalar events and return; game-thread application must
not run while holding an entity lock across message dispatch. Exact worker scheduling of damage callbacks is
unknown. [dis][inf]

### Attacker constraints

The standard record builder obtains an **Entity**, not a player controller, for `R+0x68`. That makes the remote
`DSPlayerAKukanEntity` body a plausible weak-pointer target. It does not give that body a GameActorID, controller,
vehicle component or bola component. Those omissions have different consequences. [dis][rec][inf]

- Ordinary damage and direction selection can use record scalars without resolving an attacker controller.
  Full acceptance of a body-backed record for each attack kind remains unknown. [dis][inf]
- Vehicle handling in `0x2b23bf0` reads the damager's vehicle-specific `+0x4a4`; null can be dereferenced there.
  A generic body is not a valid vehicle substitute. Defer vehicle replay until the real receiving-game vehicle
  can be mapped, or use a separately verified conversion to a neutral collision reaction. [dis][inf]
- Bola handling sends `MsgDSBolagunTargetCheck` to the damager. Sending it to a Sam body cannot recreate the
  projectile's attachment logic; remote rope and projectile lifetime need separate state. [dis][inf]
- Rope preparation/finalization must preserve the sequence and animation values. It is not established that a
  single synthetic `0x15c` record performs an entire strand counter. [dis]

### Damage knowledge and direction

There is an existing generic `MsgNotifyAIOnDamage`, size `0xc0`, vtable `0x3d07b90`. Generic AI code emits it in
`0x34db2b0` by copying the damage payload, including the attack link/context. Generic `AIIndividualComponent`
handles it through `0x34e0000`. **`DSAIIndividualComponent` overrides that handler with a no-op** (`0x1a59860`
→ `0x18e9b10`). Sending only this generic notice is therefore insufficient for a DS MULE. [dis]

The DS route is `0x2b1dbb0(D,R,byte reset)`, called by native damage/reaction paths. Except for poison-gas attack
`0x16c`, it first returns when `(R.sourceActorId & 0x1fe000) != 0`. Invalid `0x1fffff` fails that test. For an
admissible source it normalizes `R+0x40` or derives
a vector from impact position versus victim position, constructs a position, and sends `MsgDSSetKnowledge` to the
victim through `0x235c990(entity,message,0)`. Knowledge `0x51` is `DSKnowledge_Damaged`; source GameActorID comes
from `R+0x64` (except the poison-gas case). The message includes attack id and a 15 s value. Additional predicates
can emit knowledge `0x57` with invalid actor id and a direction-derived position. [dis]

`MsgDSSetKnowledge` is `0x58` bytes. The constructed message uses type at `+0x10`, position at `+0x18` (three
doubles), float values `+0x30/+0x34`, source actor id `+0x38`, attack id/data `+0x3c`, and a true byte `+0x40`.
`DSNoticeAndKnowledgeReceiveComponent` handler `0x2bb6150` passes these to its knowledge virtual `+0x88`; the true
byte marks AI `+0x38` dirty. This path carries a source **GameActorID**, not the body's Entity pointer. [dis]

Reflected `EDSNoticeType` also has `DSNotice_Damaged` / alias `DSNotice_Damage = 6`, `FriendDamage = 7` and
`FriendDamageLowPriority = 17`. The MULE record-to-knowledge path established above uses knowledge `0x51`, not an
unverified hand-built notice-6 packet. [dis]

Direction can therefore be preserved for the native hit reaction, but ordinary invalid-source replay does not
reach the knowledge construction. A separately constructed position-only knowledge request is an unverified
candidate; whether that makes an awake MULE investigate, become alert or retarget is unknown. The single-player
targeting limits in [multi-sam-targeting.md](multi-sam-targeting.md) still apply;
reproducing damage is not evidence that several Sams became native AI targets. [dis][rec][inf]

### Other candidate calls

`0x2af6930(D,u32 request,byte creditLocalPorter)` builds a synthetic record via `vt+0x170` (`0x2af8fc0`), optionally
fills its source with the local porter id, and appends it. Request 1 gives 100000 conscious damage; 2 adds attack
flag bit 2; 3 sets attack id `0x1e`; 4 computes a life amount from component configuration; 5 gives 10000 life
damage. It also chooses a random joint/impulse. It is a defeat/testing route, not an exact ordinary-hit replay. [dis]

`0x2b26320(D,R)` alone performs pool changes and down selection, but skips queue filtering, difficulty selection
and subsequent reaction work. Direct actor/component float writes skip still more. Prefer the queue candidate
for hits; reserve verified defeat and recovery calls for explicit state transitions. A full `MsgDamage` injection
is higher fidelity to upstream consumers but requires a valid attack link, context and resource lifetime; the
exact complete construction recipe is unknown. [dis][inf]

## Sleeping copies

`DSAIIndividualComponent::MsgSleepAIIndividual` callback `0x2bf7d60` reaches `0x2be3270`. It loads the AI from
component `+0x50`, tests message byte `+0x10`, and tail-calls sleep `0x2551cb0` or wake `0x2560d90`. Sleep changes
AI byte `+0x48` to pending/active sleeping states; this handler does not alter the MULE damage queue, life pools,
damage callback, animation manager or collision. [dis]

The MULE `MsgDamage` handler tests owning entity `+0x88` bit 8, rejects attack id `0x180`, checks its event cache,
builds a record and consults reaction/immunity predicates. There is **no direct AI `+0x48` awake test** in that
handler. `0x2afd7a0` rejects particular attack ids, animation windows and actor/configuration states, without an
explicit sleep-state test. The component update `0x2b08c20` drains the queue without one either. [dis]

Thus an asleep MULE has a static path to receive damage, reduce pools and go down; AI sleep is not a damage
nullifier. Actual message delivery and all indirect animation/mover predicates while asleep remain unknown.
The prior animation-copy observation that a sleeping puppet stayed at full life did not strike that puppet and
does not prove invulnerability. [inf][rec]

The reaction code needs valid animation, actor-binding and mover components; knowledge is consumed by the AI.
An asleep planner cannot be assumed to act on new knowledge immediately. Whether a particular reaction wakes AI
or whether knowledge survives until hand-over is unknown. Keep the sleep bit under authority control and measure
it through damage/down/get-up transitions. [dis][inf]

## Authority state and recovery

### Preventing autonomous puppet defeat

Intercept received records before native application and suppress their queueing for puppets. Capture local-player
hits first, then relay; suppress environmental and nonlocal incoming damage too if only the authority may decide
life. Do not heal every tick after application: a zero pool may already trigger defeat, notifications, cargo drops
and irreversible death behavior. [inf]

The proposed `+0x158` capture / `+0xa8` rejection pair covers the two incoming damage handlers' ordinary queue
path. Synthetic defeat queues independently through `0x2af6930`, and `0x2af6790` (`vt+0x68`) constructs records
from an explicit attack id. Native component update also has recovery/environmental paths. To enforce authority
strictly, gate every puppet queue consumer or append path and allow only a scoped authority-state application.
A consumer gate must remove/dispose rejected records: simply returning from `0x2b23440` leaves the count unchanged
and makes the native drain loop infinite. Still inspect non-queue transitions such as strand preparation and
vehicle knowledge. [dis][inf]

Avoid disabling the entire damage component update: it also maintains animation, mover and physical down-body
state. Removing it may stop the desired puppet animation or prevent a native recovery transition. [dis][inf]

### Down, dead and recovery boundaries

| Authority state | Native boundary / observation | Replication implication |
|---|---|---|
| Knocked | `0x2aa8000(A,0)` → request 1 → native drain; actor 4, bit 19. [dis] | Apply once on transition, then publish resulting state. [inf] |
| Fainted | `0x2aa8000(A,1)` → request 2; actor 4, bit 20. [dis] | Match active component pools as well as actor flags. [inf] |
| Asleep from combat | `0x2aa8000(A,2)` → request 3, attack id `0x1e`; actor 4, bit 21 on the actor-only path. [dis] | Distinguish combat sleep from AI sleeping for puppetry. [inf] |
| Dead | `0x2aa8000(A,3)` → request 5; actor 3. [dis] | Treat as terminal unless an explicit verified reset/respawn occurs. [inf] |
| Strand / bola restrained | Rope controls and sequence above; exact final state mapping unknown. [dis] | Publish restraint separately; do not squeeze it into bits 19..21. [inf] |
| Gets up again | `0x2afb950(D)` is a native recovery helper. [dis] | Candidate only after authority says up; block independent puppet recovery. [inf] |

`0x2afb950(D)` clears several down/reaction animation controls, calls `0x2b1dbb0(D,D+0x120,1)`, clears down flags
through `0x2b21560`, requests an actor-state change, sets `A+0xea8` bit 3, restores `D+0x1f0` from `D+0x1e0` and
`D+0x1fc` from `D+0x228`, clears accumulated faint/sleep and old/new state. It refuses a dead actor and a specific
actor flag (`A+0xea7` bit 0, i.e. `+0xea4` bit 24). It is **not a resurrection function**. [dis]

`0x2b08c20` tests remaining life, recovered knockout pool and decayed faint/sleep accumulators, then calls that
helper when the down state may end. `0x2b25bb0` performs pool regeneration/decay and `0x2b28400` (`vt+0x188`)
performs additional recovery/state work. Therefore a puppet
whose life was forced down can autonomously recover even if its AI is sleeping; this is a static possibility,
not a live result. [dis][inf]

The safest available state-mirroring candidates are native defeat on each transition and native recovery once
the authority stands, while animation records continue to come from the authority. They still execute gameplay
side effects locally. Safe suppression of duplicated rewards, mission defeat notifications, cargo drops,
restraint effects and corpse removal is unknown; these calls are probe candidates, not an integration-ready
replication API. Do not invoke defeat every frame or use `MsgForceResetEntity` as a casual revive: reset
`0x2b15110` resets many component fields, pointers and animation state. [dis][inf]

Replicate at least state, down flags, restraint phase, relevant pools/timers, state sequence and authority epoch.
On hand-over, restore an authoritative snapshot before letting the newly awake copy process queued hits. Exact
minimal snapshot fields for all restraint/get-up modes are unknown. [inf]

## MULE attacks on the porter

### Animation events, physics and projectiles

The weapon component has primary vtable `0x3dba588`. Its `MsgAnimationTextEvent` callback `0x2b2d6b0` reaches
`0x2b019e0`, which first forwards `(eventHash*,eventByte20,eventByte21)` to the active attack mode's virtual
`+0x38`. Update `0x2b0a460` calls the active mode's virtual `+0x18`. Neither entry directly checks AI sleep. [dis]

The close-combat attack mode is embedded at weapon component `W+0x430`, with vtable `0x3dba370`. Its event
callback `0x2b459b0(this,eventHash*,byte,byte)` tests hash `0x471c03c7` and stores `R9B` at mode `+0x18`.
Its update `0x2b53c20(this)` checks that byte, chooses a transform from hand/foot/body helpers, builds a physics
filter excluding its owner, then calls `0x2993c70` → `0x29934e0` with an attack event and physical area. The latter
calls physics query `0x1c21050` and resolves hit entities. This is a timed area query driven by animation events,
not solely a target-id damage command. [dis]

The mode's start `0x2b44b20` chooses native attack ids including `MuleKick=0x16f` and `MulePush=0x170` and acquires
an attack event. The electric rod's complete helper/resource assignment is unknown; the common near-attack id
`MuleNearAttack=0x109` exists. Do not claim that every rod swing uses the exact kick/push mode without capturing
its mode and id. [dis]

Throw mode is at `W+0x410`, vtable `0x3dba310`. Animation callback `0x2b45900` recognizes the same event hash;
`0x2b543f0` resolves target position or target GameActorID, computes a trajectory, and calls `0x2bbebc0` to launch
the attached object. The thrown object can outlive the MULE's animation/update. Exact rod projectile contact
dispatch and root ownership after release are unknown. [dis]

The fixed-gun mode at `W+0x280`, vtable `0x3dba250`, handles that event through `0x2b01620`. It sends
`MsgFireFixedGun` to the weapon entity with aim/position and mode flags. Ordinary portable-gun projectile creation
was not fully traced here. Both projectile paths must be considered independently of melee animation controls.
[dis]

An asleep animated puppet could therefore trigger a melee query or launch event if the copied animation activates
the necessary mode/tag state. Sleep alone does not gate these component callbacks. Whether animation-record
copying alone establishes all those prerequisites is unknown. A visible swing proves pose playback, not damage
or absence of damage. [inf]

### Per-entity suppression

Two complementary gates are proposed:

1. **At the source**, ignore damage/fire events and attack-mode updates for registered puppet weapon components,
   while leaving visual animation playback intact. Gate the mode event and damage-query/fire boundary, not just
   `MsgDSMuleAttack`, because animation controls can already activate a mode. Clear any active query/fire latch
   when an entity becomes a puppet. Exact coverage of portable guns and already released projectiles is unknown.
   [dis][inf]
2. **At the victim**, wrap the local porter's `MsgDamage` entry and reject damage whose root instigator/immediate
   damager belongs to a puppet, including owned projectiles. Entity callback `0x2759760` → `0x271bc00` forwards to
   components; `DSPlayerParamComponent` callback `0x2759ce0` → `0x271bc60` constructs player damage/reaction data.
   Gate before forwarding for broad coverage, with the original message-consumption semantics preserved. This
   protects the porter from a missed source event; audit other damage-consuming components too. [dis][inf]

`MsgDSMuleCancelAttack` callback `0x2b05d10` merely forwards a type to mode `W+0x430`; `0x2b38b80` changes its state
to 5 if the type matches. It neither disables all future attacks nor removes already released projectiles. [dis]

A source gate and a victim gate must use generation-checked per-entity registration, not a global weapon flag.
For a live targeting test, keep the authority's porter and the local puppet-game porter farther apart than the
largest measured attack area, assert their positions, and read the direct damage source and porter health/state.
Otherwise area damage aimed at one Sam can masquerade as correct targeting of another. [inf]

## Byte checks

The following exact leading byte sequences were read from the pinned image after resolving the functions and
callback/vtable owners. They are version checks, **not** overwrite lengths: some end inside the next instruction.
Decode whole instructions, relocate relative operands for trampolines, and verify callback/slot ownership too.
All rows are [dis].

| RVA | Exact leading bytes | Boundary |
|---|---|---|
| `0x2b2d250` | `e9 9b 4e fd ff` | MsgDamage thunk to `0x2b020f0` |
| `0x2b020f0` | `4c 8b dc 55 57 49 8d 6b a1 48 81 ec f8 00 00 00` | Ordinary ingress |
| `0x2b0aec0` | `4c 8b dc 55 53 49 8d 6b d8 48 81 ec 18 01 00 00` | Vehicle ingress |
| `0x2af89f0` | `40 53 55 56 57 41 56 41 57 48 83 ec 28` | Record builder |
| `0x2afd7a0` | `48 89 5c 24 18 57 48 83 ec 30` | Reject predicate |
| `0x2af1660` | `48 89 5c 24 18 55 48 83 ec 20 4c 8b 41 08` | Queue append |
| `0x2af97d0` | `40 53 48 83 ec 20 83 79 50 00 48 8b d9 7e 0f` | Synchronous drain |
| `0x191c790` | `40 57 48 83 ec 20 48 8b f9 48 8b 09 48 85 c9` | Link weak pointer |
| `0x191c810` | `40 57 48 83 ec 20 48 8b f9 48 8b 09 48 85 c9` | Unlink weak pointer |
| `0x236d990` | `40 53 48 83 ec 50 48 8b d9 e8 c2 dd 09 00` | MsgDamage constructor |
| `0x2b23440` | `40 55 53 56 57 41 57 48 8d 6c 24 d0` | Queue processor |
| `0x2b26320` | `40 55 56 41 56 48 8d 6c 24 b9 48 81 ec d0 00 00` | Pool/state decision |
| `0x2af6930` | `4c 8b dc 53 48 81 ec f0 00 00 00` | Synthetic defeat queue |
| `0x2aa8000` | `48 89 5c 24 10 57 48 83 ec 70` | Actor defeat |
| `0x2afb950` | `40 53 48 83 ec 20 48 8b 81 78 06 00 00` | Recovery |
| `0x2be3270` | `48 8b 49 50 48 85 c9 74 0f 80 7a 10 00` | Sleep-message handler |
| `0x2b019e0` | `48 89 74 24 20 57 48 81 ec a0 00 00 00` | Weapon animation event |
| `0x2b459b0` | `81 3a c7 03 1c 47 75 04 44 88 49 18 c3` | Close-combat damage latch |
| `0x2b53c20` | `40 53 48 81 ec 50 02 00 00` | Close-combat physics query |
| `0x271bc00` | `48 89 5c 24 08 57 48 83 ec 20` | Porter entity MsgDamage |
| `0x271bc60` | `40 55 56 57 41 56 48 8d 6c 24 88` | Porter parameter MsgDamage |

Primary damage vtable entries must resolve to `+0xa8=0x2afd7a0`, `+0x158=0x2af89f0`, `+0x160=0x2af8b00`,
`+0x168=0x2af8eb0`, `+0x170=0x2af8fc0`. The close-combat mode vtable must resolve to
`+0x18=0x2b53c20`, `+0x38=0x2b459b0`. Runtime detours should fail closed on a mismatch. [dis][inf]

## Ranked implementation recommendation

1. **Capture and suppress before application.** Verify builder, rejection predicate and ingress bytes first.
   Wrap `D`'s record builder and rejection predicate with generation-checked puppet ownership. Record scalar
   events and source attribution; retain original rejection rules. Include a handler-level capture for the
   vehicle post-normalization path. Risk: hidden non-queue side effects, missed direct queues and duplicate
   contacts. Do not infer success from the queue count or a health delta. [inf]
2. **Replay a restricted native record on the authority.** Start with ordinary fists and ordinary bullets using
   `0x2af1660(D+0x50,R)`, correctly constructed weak pointers and normal update drain. Verify append/processor
   bytes and vtable identity. Check old/new pools, native reaction, knowledge and replay deduplication. Keep
   vehicle, bola and strand sequence replay disabled until their attacker/lifetime requirements are established.
   Risk: authority filtering/difficulty differs, invalid source id suppresses damage knowledge, body-specific
   assumptions deeper in a reaction. [inf]
3. **Block outgoing puppet damage before enabling playback in combat.** Verify the weapon-event/latch/query and
   porter-message bytes. Gate puppet damage events plus local porter receipt with root source ownership, then
   test released projectiles too. Risk: ordinary gun/rod producer coverage remains incomplete. [inf]
4. **Mirror native state transitions, then solve restraint.** Probe native defeat/recovery with authority state
   sequences and suppressed local recovery. Publish restraint independently. Verify that corpse/reward/mission
   side effects are not duplicated. Risk: a local death cannot safely be undone with the recovery helper, and
   no complete strand/bola state mirror is established. [inf]
5. **Prefer full-message replay only after its construction contract is known.** It can preserve generic damage
   consumers and projectile effects, but an ordinary MsgDamage constructor is insufficient. Exact DS context,
   resource, weak-pointer and attack-link lifetime construction is the remaining prerequisite. [inf]

## Live hypotheses

These are proposed checks, not results. Each requires an authorized game session and process-state assertions. [inf]

1. Strike one sleeping and one awake MULE with the same fist attack; builder calls plus equal accepted pool loss prove sleep permits damage; absent delivery or rejection disproves it. [inf]
2. Fire two accepted shots inside one mod tick; two captured records with correct native event ids prove wrapper capture; a single polled timestamp demonstrates why polling is insufficient. [inf]
3. Return true from puppet `+0xa8`, then strike it lethally; captured events with unchanged pools/state prove suppression; any defeat/side effect disproves completeness. [inf]
4. Replay one fist record with a body weak pointer and invalid source id; native pool loss and directional reaction prove restricted replay, while absence of damage knowledge confirms the source-id gate; crash/rejection disproves replay. [inf]
5. Repeat an event after packet retransmission and authority hand-over; exactly one authoritative pool change proves epoch/sequence deduplication; a second change disproves it. [inf]
6. Bola body and head hits, then a strand counter: sample records, flags, controls and attachments through release; identical state sequences distinguish restraint from knockout and identify any bit-24 correlation. [inf]
7. Knock/faint/sleep a puppet and wait beyond authority recovery; no early get-up and one native recovery after the up snapshot prove authority ownership; independent recovery disproves it. [inf]
8. Animate a sleeping puppet's rod/kick beside the local porter while the authority's porter is beyond the measured attack radius; physics-query and porter damage-source samples prove or disprove harmful playback. [inf]
9. Enable outgoing gates, repeat melee, thrown rod and gun attacks with that separation; zero puppet-sourced local damage with normal authority damage proves coverage; a released-projectile hit disproves it. [inf]
10. Apply a down/dead snapshot on every copy and read mission/reward/cargo/corpse state; one authoritative outcome without duplicate side effects proves state mirroring; any duplicated or irreversible local effect disproves safety. [inf]
