# BTs that react to several Sams

Engineering reference for contributors designing shared gazers, hunters (hands) and catchers (lion, squid and whale).
This document separates executable evidence, earlier records and a plan for authority and puppets.
Status: Planned. Static reading: 2026-12-02. No game was run for this document.

[rec] Since then (2026-12-02): the pure modules for ranked steps 1–3 are In development:
[bt_identity.h](../mod/bt_identity.h), [bt_authority.h](../mod/bt_authority.h) and
[bt_snapshot.h](../mod/bt_snapshot.h). They have no runtime binding. Their policy and wire schema are described under
[Pure module contract](#pure-module-contract); native mappings and behaviour remain unknown until the hypotheses below
are verified.

- [Scope and evidence](#scope-and-evidence)
- [Existing implementation](#existing-implementation)
- [Local-player lookups](#local-player-lookups)
- [Gazers](#gazers)
- [Hunters and hands](#hunters-and-hands)
- [Catchers](#catchers)
- [Animation and puppet state](#animation-and-puppet-state)
- [Sleep and placement](#sleep-and-placement)
- [Plan for authority and replication](#plan-for-authority-and-replication)
- [Ranked implementation plan](#ranked-implementation-plan)
- [Pure module contract](#pure-module-contract)
- [Ten live hypotheses](#ten-live-hypotheses)
- [Unresolved evidence](#unresolved-evidence)

## Scope and evidence

[rec] Target: DEATH STRANDING DIRECTOR'S CUT, PC Steam build 13300582; executable SHA-256
`9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`, as recorded in
[STATUS.md](../STATUS.md). The static index inspected identifies its names with that SHA-256. All addresses below
are **RVAs**, including the addresses before quoted instructions; add the loaded image base to call them.

The evidence labels apply to each paragraph, list item or table row:

- **[dis]**: instructions read for this document. Each claim includes an instruction address and the relevant line,
  rather than treating a function name or an earlier note as proof of its implementation. Register names are those
  of the inspected function. Omitted instructions are not implied to be adjacent.
- **[rec]**: an existing source file, research record or executable reflection record; not a new disassembly finding.
  Reflected names identify types and fields; they do not establish runtime values.
- **[inf]**: interpretation, design or a proposed experiment. An instruction cited with an inference is its basis,
  not proof of the inferred behaviour. **unknown** means the required evidence is absent.

[inf] A successful design must distinguish **perception**, **committed victim**, **presentation** and **world outcome**.
Copying the visible pose does not establish that a different Sam can be noticed, hurt, grabbed or made to void out.
The controller requirement under [Catchers](#catchers) is a concrete reason to keep these separate.

## Existing implementation

[rec] [bts.h](../mod/bts.h) and [bts.cpp](../mod/bts.cpp) share locator-keyed gazer deaths, catcher fight starts and
cleared areas, and catcher health changes. `FightSync` repeats fight starts while active, uses a 300 m joining range,
and has a 120 s quiet period after a locally lost fight. `HealthSync` leaves 0.05 percent life. These are events and
health, not common BT movement, perception or animation.

[rec] [fights.h](../mod/fights.h) and [Fights with visitors](../docs/reference/features/fights.md) add one fight owner,
visitor reports, receipts and hand-off. Each visitor still runs its own native catcher fight. Its catcher positions
and behaviour are local. The owner decides the encounter result; this is not yet per-BT attack authority.

[rec] The existing walking-enemy model is described in
[Authority: the engaged Sam's game owns a member](../docs/reference/features/jobs.md#authority-the-engaged-sams-game-owns-a-member),
[multi-sam-authority.md](multi-sam-authority.md), [authority.h](../mod/authority.h) and
[enemyanim.h](../mod/enemyanim.h). `tickTrapSteer`, `tickEnemyAnim` and `enemyAnimFrame` in
[mod_runtime_registry.cpp](../mod/mod_runtime_registry.cpp), with `leashGroups` and `tickPuppets` in
[runtime.h](../mod/runtime.h), bind walking trap members, sleep the puppets and exchange animation samples.
This binding is not a BT implementation. `enemyanim::RecordsMax` is 255, `BlocksMax` is 8 and `BlockBytesMax` is 96;
none establishes a suitable BT record count or complete BT state schema.

[rec] Earlier targeting research is [multi-sam-targeting.md](multi-sam-targeting.md). Earlier BT layouts and live
observations remain in [game_offsets.md](../mod/game_offsets.md), especially “BTs: what destroys a gazer, and the
catcher command”, “BTs: the gazer and catcher managers”, “Catcher life” and “Ordinary BTs in the open world”.
The findings below are fresh instruction readings where labelled [dis]; earlier live observations remain [rec].

## Local-player lookups

[dis] The common root returns a **Player object**, not the Sam entity. In `0x23c60b0`:
`0x23c60b0: mov rax,QWORD PTR [rcx+0x40]`, `0x23c60b4: movsxd rcx,DWORD PTR [rcx+0x38]`,
`0x23c60c4: cmp DWORD PTR [rcx+0x88],edx`, `0x23c60d8: mov rax,rcx`. It searches the manager's pointer array for the
requested index. The wrappers below pass index zero. Replacing only an entity pointer cannot replace all these inputs.

| Wrapper | Result | Instruction evidence |
|---|---|---|
| [dis] `0x283ebe0` | Controller from the player's entity, with null checks | `0x283ebf0: xor edx,edx`; `0x283ebf2: call 0x23c60b0`; `0x283ebfc: mov rcx,[rax+0x70]`; `0x283ec05: mov rcx,[rcx+0x330]`; `0x283ec11: lea rax,[rcx-0x20]` |
| [dis] `0x283ec30` | Entity `E = Player+0x70` | `0x283ec40: xor edx,edx`; `0x283ec42: call 0x23c60b0`; `0x283ec4c: mov rax,[rax+0x70]` |
| [dis] `0x283ec70` | Status block `B = Player+0x2b0` | `0x283ec80: xor edx,edx`; `0x283ec82: call 0x23c60b0`; `0x283ec8c: add rax,0x2b0` |
| [dis] `0x283ecb0` | `Player+0x520`; sentinel `0x270` on failure | `0x283eccc: call 0x23c60b0`; `0x283ecc0: mov eax,0x270`; `0x283ecd6: add rax,0x520` |

[dis] The typed selector `0x23c5060` is an independent path: its fast return is
`0x23c507f: mov rax,QWORD PTR [rcx+rax*8+0x48]`. Catcher-manager functions use it directly:
`0x2a7bb3b: lea rdx,[0x4b1acb8]`, `0x2a7bb42: call 0x23c5060` in `0x2a7ba50`, and
`0x2a7c129: lea rdx,[0x4b1acb8]`, `0x2a7c130: call 0x23c5060` in `0x2a7c020`.
[rec] The selector at `0x4b1acb8` is recorded as `{0,1,2,null}` in the earlier authority research.

| Kind/path | Local-player dependency actually read |
|---|---|
| [dis] Gazer actor `0x2995210` | `0x2995382: call 0x283ec70`; distance result stored by `0x29953eb: vmovss [r14+0x204],xmm0` |
| [dis] Gazer knowledge `0x29a84c0` | `0x29a8570: call 0x283ec70`; `0x29a858f: lea r15,[rax+0x270]`; further status tests listed below |
| [dis] Gazer movement `0x29afd90` | `0x29afff1: call 0x283ec30`; `0x29b0024: call 0x283ec30` |
| [dis] Gazer-manager update `0x29a3f50` | `0x29a4103: call 0x283ec70`; `0x29a4407: call 0x283ec30`; `0x29a44a1: call 0x23c60b0` |
| [dis] Hand crowd `0x29d9080` | `0x29d9278: call 0x283ec70`; `0x29d92bb: call 0x283ec70`; `0x29d93f5: call 0x283ec70` |
| [dis] Hand member `0x29d9df0` | `0x29db01d: call 0x283ec70`; `0x29db21c: call 0x283ec70`; `0x29db227: call 0x283ec70` |
| [dis] Hand interaction helper `0x29b7940` | `0x29b7b1b: call 0x283ec30`; `0x29b7c0c: call 0x283ec30`; `0x29b7cbe: call 0x283ec30` |
| [dis] Catcher base update `0x2a56d30` | `0x2a5727b: call 0x23c60b0`; `0x2a57cf6: call 0x23c60b0` |
| [dis] Lion/quad update `0x2a5acb0` | `0x2a5af20: call 0x283ec70`; quad facts also use `0x2a63683: call 0x283ec70` |
| [dis] Whale facts `0x2a67e20` | `0x2a67fe8: call 0x283ec70`; `0x2a67ffb: vmovsd xmm11,[rax+0x280]`; `0x2a6800b: vmovsd xmm9,[rax+0x270]` |

[inf] The squid inherits the common catcher base's local-player dependency; the squid-specific update is not thereby
proven to call a player getter itself. The same distinction applies to the whale's component update versus its facts
and action helpers. No `0x283ebe0` or `0x283ecb0` call was identified in the inspected principal BT update bodies.
That is a scoped negative result, not proof that their transitive helpers never use either wrapper. A complete
transitive local-player call graph for each kind is **unknown**.

[dis] Global work exists outside any one BT's component context. `0x29a3f50` is called from the DS AI manager tick:
`0x2e109fe: call 0x29a3f50` in `0x2e108b0`. Its own local-player calls above mean a per-actor getter hook alone
would leave manager computations using the real local Sam.

## Gazers

### Update, movement and state

[rec] `DSGazerGameActor` has descriptor `0x4bf04f0`, size `0x3d0`, vtable `0x3da5768`. Its actor update is virtual
slot 28 (`+0xe0`), `0x2995210`. `DSGazerComponent` has descriptor `0x4bf7670`, size `0x270`.
[dis] The entity update thunk is `0x29e77c0: jmp 0x29d6070`. These are different update layers; suppressing only the
entity component does not suppress the actor's life, LOD and manager interaction.

| Field/object | Meaning and evidence |
|---|---|
| [dis] Actor `+0x28`, basis `+0x40` | Shared actor transform setter: `0x22f8aa4: vmovups [rcx+0x28],xmm0`; `0x22f8aae: vmovsd [rcx+0x38],xmm1`; `0x22f8ab3: add rcx,0x40` |
| [dis] Actor `+0x24` | LOD/body-realization state, not the whole behaviour state machine: `0x29956a8: cmp DWORD PTR [r14+0x24],0x2`; the following bit-0 update marks the realized state |
| [dis] Actor `+0xe8` / snapshot `+0x218` | Live state block and copied block: `0x299553a: lea r12,[r14+0xe8]`; `0x2996a48: lea rcx,[r14+0x218]`; `0x2996a4f: call 0x299a3d0` with live state as source |
| [dis] Actor `+0x180` | Life is tested independently of entity realization: `0x29952aa: vcomiss xmm8,DWORD PTR [r14+0x180]`; later `0x29956b9` repeats that comparison for dead-flag calculation |
| [dis] Actor `+0x1b4` | Derived flags; `0x29956b2: mov [r14+0x1b4],ecx` follows the LOD-2 test; the life comparison controls the dead bit |
| [dis] Actor `+0x1a8`, `+0x1ac` | Discrete detection/feedback phase and associated timer: `0x2995fbb: cmp BYTE PTR [r14+0x1a8],0x1`; `0x299608a` compares 2; `0x29969eb` clears the byte and `0x29969f3` clears `+0x1ac` |
| [dis] Actor `+0x1b0` | Actor-id field in live state: `0x2995b0d: mov DWORD PTR [r14+0x1b0],ebx`; the component calls it `detected_npc_id` through state `+0xc8` in `0x29dc100` |
| [dis] Actor `+0x204` | Distance to this game's Sam, not a shared target distance: `0x2995382: call 0x283ec70`; `0x29953eb: vmovss [r14+0x204],xmm0` after position subtraction and length |
| [dis] Knowledge object `K+0x2c` | Detection accumulator: `0x29a9bfe: vaddss xmm1,xmm0,[r14+0x2c]`; `0x29a9c0a: vminss xmm7,xmm10,xmm1`; `0x29a9c0e: vmovss [r14+0x2c],xmm7` |
| [dis] `K+0x34`, `K+0x40` | Local-player attribution byte and state pointer: `0x29a98bb: mov BYTE PTR [r14+0x34],0x1`; `0x29a9c14: mov rdx,[r14+0x40]`; `0x29a9c7c: mov [rcx+0x120],eax` copies the accumulator into state `+0x120` |
| [dis] `K+0x50`, `K+0x68` | Detection parameter and touch-history pointer: `0x29e7c17: mov [r8+0x68],rax`; `0x29e7c23: mov [r8+0x50],rcx` on notify `0x3dee0fdc` |

[inf] `state+0x120` is actor `+0x208` when the state pointer is actor `+0xe8`; verify that binding before any write.
Likewise state `+0x12c` would be actor `+0x214`. The actor `+0x1a8` feedback phase, knowledge accumulator, LOD and
behaviour phase are four different quantities. The complete enum for state `+0x12c` is **unknown**; calling actor
LOD 2 “hunting” is a historical observation, not an executable enum name.

[dis] Floating is additional movement, not just a root animation: `DSGazerFloatingComponent` update `0x29d69c0`
queries animation state at `0x29d6a00: call [rax+0xe8]`, reads its time at `0x29d6a30: mov r10,[rax+0x100]`,
and stores a smoothed factor at `0x29d6a8f: vmovss [rbx+0x70],xmm6`. The movement update itself dispatches through
`0x29b7150: mov rax,[rcx]`, `0x29b7153: jmp [rax+0x1d0]`; reflection/vtable records identify slot 58 as
`0x29af3b0` and slot 59 as `0x29afd90` [rec]. The latter also reads the local entity, as listed above [dis].

### Breath, touch, noise and target selection

[rec] `DSGazerDetectionParameter`, descriptor `0x4bf0980`, reflects `BreathKnowledgeRateUpSpeed +0x20`,
`AccurateKnowledgeRateUpSpeed +0x24`, `RateDownSpeed +0x28`, `AccurateKnowledgeDetectionTime +0x2c`.
`EDSKnowledgeType` reflects byte values `0x80 Breath`, `0x81 Touch`, `0x82 Waste`, `0x83 Npc`, `0x84 LastKnown`,
`0x85 PlayerNoise`; ordinary `0x33` is `DSKnowledge_PlayerNoise`. These names identify the following branches.

[dis] Breath knowledge is enabled separately and is range-gated in `0x29a84c0`:
`0x29a88cf: call 0x283ec70`; `0x29a88d4: test DWORD PTR [rax],0x200` skips the branch when set.
`0x29a88e4: vmovss xmm0,[rax+0x5c]` reads the config's smelling range, multiplied at
`0x29a88e9: vmulss xmm1,xmm0,[r13+0x2c]` by a difficulty parameter. It then tests
`0x29a88f8: test DWORD PTR [rax+0x4],0x10000` and `0x29a8934: cmp DWORD PTR [rax+0x10],0x1`, adjusting that range.
The position differences start at `0x29a8955: vsubsd xmm1,xmm0,[r15+0x10]`, using the local player's position.
[inf] Exact names of those status bits and posture value are **unknown** here: the branch proves player-state
dependence, not that `0x200` is precisely the input “hold breath”. The end-to-end input-to-bit mapping needs a probe.

[dis] Suspicion increases differently for breath and more accurate notices. The accumulator loop reads the decay
rate with `0x29a9b64: vmovss xmm0,[rax+0x28]`, checks notice age against the parameter with
`0x29a9bcd: vmovss xmm0,[rax+0x2c]`, and selects breath or accurate growth using
`0x29a9bd9: cmp r15b,0x80`, `0x29a9bdf: vmovss xmm6,[rax+0x20]`,
`0x29a9bf3: vmovss xmm6,[rax+0x24]`. It multiplies by frame delta at `0x29a9bf8` before adding to `K+0x2c`.
[dis] Growth also has phase/animation gates: `0x29a9b1a: cmp BYTE PTR [rax+0x12c],0x0` can branch straight to the
accumulator store, as can `0x29a9b41: call [rax+0xe8]` followed by a nonzero-result branch. A nonzero notice alone
does not imply growth in every behaviour phase. The accumulator is exposed as the AI fact named at
`0x29e7e10: lea rdx,[0x3daa888]` (`player_detection_rate`); `0x29e7d83: lea r8,[rbx+0x2c]` and
`0x29e7d8a: call 0x2506050` publish its value when positive.
[inf] This supplies a good pure-state replication boundary: a per-Sam detection rate and remembered notice, rather
than overwriting the gazer's life or derived flags to force detection.

[dis] Touch knowledge uses history and a separate player-state gate:
`0x29a8df7: test DWORD PTR [rax],0x1000000`; `0x29a8e03: mov rax,[r14+0x68]` obtains the history;
`0x29a8f11: lea rbx,[rdx+0x10]` begins its position entries. The history loop reads positions at
`0x29a8f60: vmovsd xmm6,[rbx+0x10]`, `0x29a8f65: vmovsd xmm8,[rbx+0x8]`, `0x29a8f6a: vmovsd xmm9,[rbx]`.
[inf] The decoded loop compares squared distance against 0.25 (0.5 m); this is a history-contact test, not the whole
gazer detection radius. Another branch compares the player's `B+0x2b0` point against squared planar distance
0.64000005 and vertical difference 1 m. The semantic name of that point is **unknown**; verify it before using it
as a head, foot or breathing position.

[dis] The last-known selector can attribute knowledge to Sam: `0x29a98bb` sets `K+0x34`, and
`0x29a99ec: cmp BYTE PTR [r14+0x34],0x0` precedes the actor-manager `+0x40` player-id virtual.
`0x29a9a29: mov edx,0x84` and `0x29a9a53: call [r8+0x88]` publish last-known knowledge; its position comes from
`0x29a9a21: lea r9,[rdi+0x20]`. This is explicit knowledge selection, not a list of independent Player objects.
[inf] A partner's render body cannot satisfy this merely by being placed in front of a gazer.

[dis] Finding the player can request a hunter crowd through the gazer's action handler `0x29c49d0`:
`0x29c4d63: call 0x283ec70`, `0x29c4d84: call 0x283ec70`,
`0x29c4efa: call 0x29b8d60`. The resulting crowd reference participates in `0x29c4f6b: call 0x29dfd60`.
[inf] Preserve the gazer-to-crowd causal event and victim identity; a copied animation pulse alone is insufficient.

[dis] The manager also caches local-player information: `0x29a4103` and `0x29a4123` call `0x283ec70`,
`0x29a4407` calls `0x283ec30`, and `0x29a44a1` calls `0x23c60b0`. These occur in `0x29a3f50`, independently of
the knowledge object's per-gazer update. [inf] Exact movement-to-aural-stimulus generation and the complete filter
between ordinary noise and gazer PlayerNoise are **unknown**. Movement should be sent as player telemetry until
those filters are traced, not treated as a universal “detected” boolean.

[rec] `DSGazerConfig` (descriptor `0x4bf02b0`) reflects `HearingRange +0x58`, `SmellingRange +0x5c`,
`SightRange +0x60`, `WanderingSpeed +0x78`, `WanderingRange +0x8c`, `MovableRange +0x90`,
`VisibleBodyRange +0x9c` and `VisibleUmbilicalCordRange +0xa0`.
[inf] These distinguish hearing, smelling, wandering and presentation. An Odradek scan causing detection, a gazer
seeing the scan, and the Odradek merely displaying a detected gazer are different hypotheses. The inspected paths
do not establish a causal Odradek-to-gazer alert. That causal edge and its RVA are **unknown**.

### Territory, cells and identity

[rec] The gazer manager is `G = *(image+0x7bebec0)`. Registered areas are `G+0x320/+0x328`, active areas
`G+0x330/+0x338`, live actor ids `G+0x78/+0x80`, sampled position `G+0x118`, timefall byte `G+0x238`.
Earlier paired reads found the same 74 locator UUIDs and positions from two copies of one save, with different actor
ids. That observation does **not** establish identical gazers for different saves, story progression or dynamic spawns.

[dis] Setup has an authored and a no-locator route:
`0x2994b6d: mov r12,[rdi+0x18]`, `0x2994b8b: test r12,r12`, `0x2994b8e: je 0x2994ba4`.
The fallback walks `0x2994bd3: movsxd rax,[r14+0x320]`, `0x2994be7: mov rsi,[r14+0x328]` and saves the chosen
area with `0x2994cc2: mov [rdi+0x3b0],r12`. It selects resource default `+0x58` or stray `+0x60` at
`0x2994ce0` / `0x2994ce6`; `0x2994de5: bts edx,0x14` marks the stray-config case.

[dis] The locator builds an explicit actor setup transform and retains itself:
`0x299431e: vmovups xmm0,[rsi+0x20]`, `0x2994323: vmovups [rdi+0x8],xmm0`,
`0x2994349: mov [rdi+0x48],rsi`. [rec] `bts::readGazers` reads the retained locator at actor `+0x18` and its full
UUID at locator `+0x8`. Its current event key keeps only 52 bits of the first UUID word; dynamic bit-20 gazers are
excluded from shared deaths. These are implementation choices, not a collision-free identity proof.

[inf] Use `(map, area UUID, full locator UUID, generation)` for an authored gazer. A cell is an interest/streaming
partition, not identity. Neither actor id, unit index, active-list order nor “nearest gazer” is a cross-game key.
For dynamic/no-locator gazers, allocate an encounter-owned spawn id and generation. Never merge two null-locator
actors. The authority advertises its manifest; a peer reports present, unrealized, unavailable or locally incompatible.
Do not equate “not streamed here” with death, and do not assume an absent authored actor can safely be fabricated.

## Hunters and hands

### Crowd and member updates

[rec] There are two distinct systems named hunter in reflection: the ordinary `DSHunterCrowdComponent` /
`DSHunterMemberComponent` and the catcher-related `DSHunterComponent` / `DSHunterSubInstanceComponent`.
This section concerns the ordinary hands. The latter types need a separate adapter; their names do not make them
interchangeable with a crowd member.

[dis] Ordinary hand update entries are explicit thunks:
`0x29e7f90: jmp 0x29d9080` (crowd), `0x29e8020: jmp 0x29d9df0` (member).
[rec] Their descriptors are `0x4bf9080` and `0x4bf9670`, sizes `0x9e0` and `0x3a0`.

| Object/field | Evidence and limit |
|---|---|
| [dis] Crowd `+0x108` | State byte: `0x29d91df: movsx ecx,BYTE PTR [rdi+0x108]`; following branches distinguish 0, 1, 2, 3; complete enum names unknown |
| [dis] Crowd `+0x10a`, `+0x10b` | Gates after a scheduled callback: `0x29d91c5: cmp BYTE PTR [rdi+0x10a],r13b`; `0x29d91d2: cmp BYTE PTR [rdi+0x10b],r13b`; either zero returns |
| [dis] Crowd `+0x90..+0xa0` | Placement/centre follows Sam in one state: `0x29d927d: vmovups xmm0,[rax+0x270]`; `0x29d9285: vmovups [rdi+0x90],xmm0`; `0x29d9295: vmovsd [rdi+0xa0],xmm1` |
| [dis] Crowd entity placement | `0x29d92ac: lea rdx,[rdi+0x90]`; `0x29d92b6: call 0x29def30`; that helper writes entity `+0xc8/+0xd0/+0xd8` under `entity+0x288` |
| [dis] Member `+0x210` | Required per-member context pointer: `0x29d9e0d: cmp QWORD PTR [rcx+0x210],0x0`; zero returns |
| [dis] Member `+0x1f0` | Enabled/initialized gate: `0x29d9e23: cmp BYTE PTR [rcx+0x1f0],0x0`; zero returns |
| [dis] Member `+0x1e8` | State byte: `0x29d9f6f: cmp BYTE PTR [rdi+0x1e8],0x9`; later comparisons include 1, 3, 4, 6, 7 |
| [dis] Member `+0x1a8` | Time accumulator: `0x29d9eaa: vaddss xmm0,xmm14,[rcx+0x1a8]`; `0x29d9ecf: vmovss [rcx+0x1a8],xmm0` |
| [dis] Member animator `+0x288` | `0x29cda28: call 0x22b2a60` with `AnimationManager` RTTI; `0x29cda34: mov [rbx+0x288],rax` |

[dis] A zero gate does not stop all crowd work: `0x29d90d3: lea rax,[0x29e29e0]` selects a callback and
`0x29d9181: call 0x237c3f0` schedules it **before** `+0x10a/+0x10b` are tested. Crowd initialization can set a gate:
`0x29bef30: mov BYTE PTR [rdi+0x10a],0x1`. [inf] Neither zeroing these bytes nor the member's `+0x1f0` is yet a
validated sleep API. Initialization can restore them and scheduled/rep work can remain active.

### Trail, tar and grab

[dis] The handprint update has its own physics dependency: in `0x29d6ac0`,
`0x29d71d5: mov rcx,[0x578c140]` obtains the physics world while constructing projected placements.
Its retained structures and effect lifetimes cannot be recovered from the gazer's root transform alone.
[rec] Reflection identifies this as `DSGazerHandprintComponent::OnMsgEntityUpdate`, thunk `0x29e7950`, and gives
separate AI-action, notify, initialization and removal handlers. The exact portable list of live handprint/trail
nodes, their lifetimes and their emit/erase calls is **unknown**.

[dis] The crowd request `0x29b8b50` uses a manager-wide slot:
`0x29b8b77: lea rsi,[rcx+0x128]` obtains the lock and `0x29b8ba2: lea rdi,[rbp+0x158]` addresses the held crowd.
[rec] Earlier disassembly records identify `H = *(image+0x7becbd0)`, active crowd weak reference `H+0x140`, pending
held crowd `H+0x158`, request `0x29b8b50`, gazer-driven request `0x29b8d60`, give-back `0x29b99c0` and crowd removal
`0x29b9660`. The existing record reports that requesting an idle crowd alone did not produce a pursuing hand swarm.
[inf] Multiple simultaneous independent native victim crowds in **one** game are not established. Two victim games
can each own their local crowd, but showing both crowds in either game needs an isolated presentation route.

[dis] Crowd notify dispatch reaches a player interaction helper:
`0x29c6e9c: call 0x29b7940`.
Inside that helper, `0x29b7b1b: call 0x283ec30` and `0x29b7b2b: call 0x298bab0` operate on the local player;
`0x29b7c0c: call 0x283ec30`, `0x29b7c22: call 0x235c990`, and
`0x29b7cbe: call 0x283ec30`, `0x29b7cd4: call 0x235c990` deliver alternative player interactions.
[rec] The second message's reflected vtable is `MsgRequestPlayerInteractiveAction`.
[inf] The hand-to-player interaction must execute only for the committed victim, once. A puppet must never replay
that message against its own local Sam simply because it replays a member's animation.

[inf] A complete hand puppet needs a crowd centre, per-member spawn id and transform, member phase/time, animation
controls/events, local pose offsets, trail/tar presentation and an explicit victim/grab transaction. “Tar visible”
must be separate from “this Sam grabbed”. Native attach/release, drag destination and catcher escalation are reliable
events, while cosmetic trail samples may be lossy. Exact native attachment and tar-node field layouts are **unknown**.

## Catchers

### Kind-specific and common update entries

[rec] `EDSCatcherType` uses `0 Octpus` (squid), `1 Quad` (lion), `2 Whale`; the engine spelling is `Octpus`.
Titan and ghost are separate kinds and are outside this design's first implementation.

| Layer/kind | Entry and evidence | Local Sam / state consequence |
|---|---|---|
| [dis] Common base | `0x2a91cc0: jmp 0x2a56d30` | `0x2a5727b: call 0x23c60b0`; `0x2a572d5: vmovups [rsi+0x200],xmm6`; `0x2a572e0: vmovsd [rsi+0x210],xmm9` cache the player's position |
| [dis] Squid body | `0x2a91e60: jmp 0x2a58170` | Separate body update; base targeting still applies; squid-specific perception thresholds unknown |
| [dis] Lion/quad | `0x2a91f70: jmp 0x2a5acb0` | `0x2a5af20: call 0x283ec70`; separate facts `0x2a635d0`, with `0x2a63698: lea r13,[rax+0x270]` |
| [dis] Whale | `0x2a924b0: jmp 0x2a619f0` | Separate update and facts; `0x2a67fe8: call 0x283ec70` in facts computes a wait destination from Sam |

[rec] Additional reflected entries that must be included in a binding/suppression audit:

| Kind | Action and notify | Movement / pose callbacks |
|---|---|---|
| [rec] Common base | `0x2a287e0`, `0x2a2c860` | Post-update `0x2a51340`, facts `0x2a62970` |
| [rec] Squid | `0x2a2ad80`, `0x2a2d540` | Post-mover `0x2a4c1a0`, modify-pose `0x2a42900`, teleported `0x2a56140` |
| [rec] Lion | `0x2a2bbd0`, `0x2a2ef70` | Post-mover `0x2a4c300`, post-skinned `0x2a4d230`, teleported `0x2a564d0` |
| [rec] Whale | `0x2a2c5b0`, `0x2a31050` | Post-mover `0x2a4cd10`, post-skinned `0x2a50f10`, modify-pose `0x2a468a0`, teleported `0x2a56950` |

[dis] The common base uses a real entity from `Player+0x70`, then copies the entity transform into base
`+0x200..+0x210` at `0x2a572d5` / `0x2a572e0`. [inf] A render body's location alone cannot replace this Player
object, controller, status and encounter-manager state. Catcher-specific breath, movement and Odradek gates were
not established; do not reuse the gazer's smell thresholds as boss perception.

[dis] Whale destination logic reads both a stored component point and the local player:
`0x2a67ff2: vmovsd xmm2,[rbx+0x58]`, `0x2a67ffb: vmovsd xmm11,[rax+0x280]`,
`0x2a6800b: vmovsd xmm9,[rax+0x270]` after `0x2a67fe8: call 0x283ec70`.
[rec] The earlier “Where a whale goes” analysis derives `wait_position = P + 200 * unit(Q-P)` on the flat plane,
where initialization `0x2a41f45..0x2a41f60` records Q. It also records failed attempts to anchor whales by changing
only that wait point. [inf] This is one action destination, not the whole attack state machine or a general leash.

### Fields, attacks and grabs

[rec] A catcher's common actor is `DSCatcherGameActor`, vtable `0x3daf3e8`. The catcher manager
`C = *(image+0x7bee060)` holds count `+0x88`, records `+0x90`, stride `0x110`: weak entity `+0x0`, actor id `+0x20`,
kind `+0x28`, inactive byte `+0xf0`, displayed health percent `+0xf4`. Base component vtable `0x3daf340` has owner
entity `+0x48`, actor id `+0x58`, full/current/displayed life `+0x138/+0x13c/+0x140`. These are existing layouts,
not a newly discovered per-boss target pointer.

[dis] The common base's cached target position is `base+0x200..+0x210` (stores above).
The lion has its own animator pointer (`0x2a37326: mov [r14+0x210],rax`); the same numeric offset in a different
component has a different meaning. The whale animator is `whale+0x1438`
(`0x2a40f88: mov [rsi+0x1438],rax`). [inf] A complete per-kind attack-state enum, suspicion scalar, selected-victim
field and grab attachment layout remain **unknown**. Animation-state IDs and base flags must be traced, not
renamed as a convenient universal “BT state”.

[dis] Catch recognition requires a real player controller. In `0x26eb610`:
`0x26eb652: mov rax,[rdi+0x330]`, `0x26eb65e: lea rdi,[rax-0x20]`,
`0x26eb673: movzx r8d,WORD PTR [0x4bb2770]` checks `DSPlayerController` RTTI;
`0x26eb6aa: mov rax,[rdi+0x5370]`, `0x26eb6b6: mov rcx,[rax+0x80]`,
`0x26eb6c8: call 0x28c6770` reaches the controller's catch-state query.
[rec] The partner's `DSPlayerAKukanEntity` body has no such controller, as recorded in
[multi-sam-targeting.md](multi-sam-targeting.md#damage-and-catches).
[inf] Changing the AI's target entity cannot by itself make that body a native grab victim. The victim's own game
must run the native player-state transition, while the other games show that Sam's drag/grab pose.

[rec] Writing base life to zero is unsafe: catcher death occurs inside a hit; a pre-zeroed catcher can become
unkillable. `bts::HealthSync::Floor` and the current fight reports preserve a positive floor for this reason.
[inf] Use validated hit/outcome transactions and the existing health ledger. Replaying the same attack on several
native bosses and summing their damage would duplicate one hit; writing an absolute boss life is not proof of an
attack on a second Sam.

## Animation and puppet state

[dis] These BTs do use `AnimationManager`. The evidence is a component lookup by RTTI `0x4b10760`, retained
pointer and record binding, not resemblance to a MULE skeleton:

| Kind | Animator discovery and controls | Additional state to investigate |
|---|---|---|
| [dis] Gazer | `0x29c98c0: lea rdx,[0x4b10760]`; `0x29c98ce: call 0x22b2a60`; `0x29c98da: mov [r15+0x198],rax`; binding begins with `Search` at `0x29c98ee` | Floating, handprints, model visibility and cord |
| [dis] Hand member | `0x29cda15: lea rdx,[0x4b10760]`; `0x29cda28: call 0x22b2a60`; `0x29cda34: mov [rbx+0x288],rax`; `0x29cda7d: call 0x2390d80` | Member offsets, crowd state, tar and attachments |
| [dis] Lion | `0x2a37313: lea rdx,[0x4b10760]`; `0x2a3731a: call 0x22b2a60`; `0x2a37326: mov [r14+0x210],rax`; `Wince_Body` at `0x2a3733a` | Post-mover, feet, aim and animation-text effects |
| [dis] Squid | `0x2a368f8: lea rdx,[0x4b10760]`; `0x2a36926: call 0x22b2a60`; `0x2a3692b` references `diving` | Procedural body/tentacle pose, world probes |
| [dis] Whale | `0x2a40f67: lea rdx,[0x4b10760]`; `0x2a40f7c: call 0x22b2a60`; `0x2a40f88: mov [rsi+0x1438],rax`; `0x2a40fcc: call 0x2390d80` | Mover, override, projectiles, wave/tar children |

[dis] Gazer controls use the familiar 48-byte record layout: in `0x29d6070`, `0x29d623f: add rax,[r8+0x58]`
reaches the selected record, and `0x29d6267: call [rax+0x140]` sends a changed float to the animator backend.
The exported bool setter calculates the stride with `0x23971e8: lea rdx,[rax+rax*2]`,
`0x23971ec: shl rdx,0x4`, then `0x23971f0: add rdx,[rcx+0x58]`,
`0x23971f4: cmp BYTE PTR [rdx+0x20],r8b`, `0x23971fa: mov BYTE PTR [rdx+0x20],r8b`,
`0x2397209: jmp [rax+0x148]` when the backend index is valid.
[rec] `enemyanim.h` already models bool/float/vec3/vec4 records, layout hashes, one-frame pulses and state blocks.
[inf] Reuse its pure encoding and comparison ideas; discover each BT's actual layout and backend before writing.
The MULE's approximately 135 controls are not a BT constant.

[dis] Procedural pose work exists after controls. The squid modify-pose handler `0x2a42900` calls a pose helper at
`0x2a429f7: call 0x1d8cf40`, a per-body helper at `0x2a42a87: call 0x29fb0e0`, and commits with
`0x2a42c8e: call 0x1d92260`. [inf] Capturing only the root transform and animator variables has no demonstrated
coverage of that body deformation. Physics probes and local terrain can differ between games.

[dis] Whale post-skinned work can move the body twice through different mechanisms:
`0x2a50fb0: cmp BYTE PTR [rsi+0x158],0x0` selects the override;
`0x2a51049: vmovups xmm1,[rsi+0xa0]` and `0x2a510d0: call 0x22dff80` place the entity;
later `0x2a512b9: mov rcx,r15`, `0x2a512bf: call [rax+0x68]` hands a new position to a mover.
[inf] A puppet needs a mover-aware placement boundary and the phase/offset state used by that callback, or a
presentation-only replacement for those calculations.

[rec] Reflected pose handlers also exist for gazer floating (`0x29cef20`), gazer movement (`0x29cf090`),
gazer cord (`0x29c1450`), hand member (`0x29cf170`) and whale (`0x2a468a0`).
[inf] Their complete portable state is **unknown**. Gazer/hand animations are not proven “curves only”, and
catchers are not proven “Morpheme only”. `AnimationManager` is a control interface, not a mutually exclusive
alternative to a backend animation network, procedural pose, physics or AI state machine. Concrete Morpheme
network objects and a reproducible BT network-state snapshot were not established by this reading.

[inf] A puppet sample should initially include transforms, typed animator records and explicit network events,
plus a whitelist of verified kind-specific state. It must distinguish replayable visual animation events from
gameplay events (damage, grab, spawn, voidout). Never copy raw component blocks containing pointers, locks,
weak references, actor ids, child entities or allocator-owned arrays between processes.

## Sleep and placement

### Existing sleep mechanism

[dis] `MsgSleepAIIndividual` affects an AI object, not every BT subsystem. Its `DSAIIndividualComponent` handler is
`0x2be3270: mov rcx,[rcx+0x50]`, `0x2be3279: cmp BYTE PTR [rdx+0x10],0x0`,
`0x2be327d: jne 0x2551cb0`, otherwise `0x2be3283: jmp 0x2560d90`.
The sleep helper changes AI state `+0x48` (`0x2551cc3: mov BYTE PTR [rcx+0x48],0x2` or
`0x2551cc8: mov BYTE PTR [rcx+0x48],0x1` depending on the prior state); the wake helper has corresponding
transitions (`0x2560da2: mov BYTE PTR [rcx+0x48],0x3`, `0x2560da7: mov BYTE PTR [rcx+0x48],0x0`).
[rec] Its vtable is `0x3d05e00`; current boss options already send this message for `aware=calm`.

[inf] Therefore the **candidate** per-actor sleep is the same message for any realized gazer/catcher whose entity
actually contains a valid `DSAIIndividualComponent`. The complete component inventory for every runtime BT variant
and whether sleeping that AI suppresses the custom knowledge, actor, crowd, mover and effect callbacks are
**unknown**. There is no verified universal BT pause function in this document.

| Kind | Per-actor suppression candidate | Placement candidate and required verification |
|---|---|---|
| [inf] Gazer | Sleep realized AI; gate custom knowledge `0x29a84c0` and actor side effects by puppet binding if necessary | Actor setter `0x22f8aa0` plus entity setter below; audit movement `0x29af3b0/0x29afd90`, floating and snapshot reconciliation |
| [inf] Hands | Crowd/member callback gates, with scheduled and rep work isolated; ordinary AI sleep applicability unknown | Crowd centre via `0x29def30`; each member entity separately; reconcile member context/pose offsets and inhibit player interaction |
| [inf] Lion | Sleep its actual AI; suppress local target facts and gameplay effects while keeping rendering | Actor and body setters; reconcile post-mover and animation-root placement; confirm no local hit/grab generation |
| [inf] Squid | Same AI message if present; procedural body continues only with replicated visual inputs | Actor/body setters and teleported handler; preserve/reset procedural spatial history through native callbacks |
| [inf] Whale | Sleep AI if present; also audit base/facts, mover and child effects | Actor/body setters alone insufficient; use verified mover placement or suppress its competing write at `0x2a512bf` |

### Placement evidence

[dis] `GameActor::vfunc_2`, `0x22f8aa0`, copies the actor's transform (`+0x28`, `+0x40`) as quoted under gazers.
`Entity_ExportedSetWorldTransform`, `0x2361ea0`, calls the entity setter:
`0x2361ead: call 0x22dff80`, then `0x2361eb7: call 0x235bf60`.
Inside `0x22dff80`, `0x22dff8f: lea rbx,[rcx+0x288]` obtains the lock,
`0x22dffb6: vmovups [rdi+0xc8],xmm0`, `0x22dffce: vmovsd [rdi+0xd8],xmm1` copy position,
and `0x22dffe9: lock or QWORD PTR [rdi+0x88],0x1` marks the transform dirty.
[inf] These are known calls with observable writes, not proof that placement persists through a full BT frame.

[dis] There are distinct teleport-reconciliation paths. The lion handler `0x2a564d0` projects the entity's new
position through a query (`0x2a56563: add rdx,0xc8`; `0x2a5656d: call 0x1d6f610`), while the whale handler is just
`0x2a56950: mov BYTE PTR [rcx+0x15d],0x1`. The squid handler writes spatial samples in nested loops
(`0x2a563e7: vmovups [rcx],xmm1`; `0x2a563f5: add rcx,0x18`), calls `0x2a14b60` at `0x2a5641f`, then resets
`0x2a5646f: mov DWORD PTR [rbx+0x5f00],0x0` and `0x2a56479: mov BYTE PTR [rbx+0x1300],0x1`.
[inf] Calling a `MsgEntityTeleported` handler directly is not a placement API: it expects the entity already moved
and the message dispatched at a valid point. The correct per-kind teleport envelope and order remain **unknown**.

[dis] Hands have a narrower position-only helper: `0x29def3f: lea rbx,[rcx+0x288]` selects the entity lock;
`0x29def66: vmovups [rdi+0xc8],xmm0`, `0x29def73: vmovsd [rdi+0xd8],xmm1` write its position;
`0x29def7b: lock or QWORD PTR [rdi+0x88],0x1` sets transform flag 1.
Its actual caller is `0x29d92b6` with `crowd+0x90`.
[inf] This is a candidate for a crowd centre, not proof of a call that places every hand and its tar trail.

## Plan for authority and replication

### Perception and ownership

[inf] The following is a plan, not implemented behaviour. Keep one authoritative state per shared BT and one
committed victim per attack/grab. Include every eligible Sam in perception arbitration even while only one game's
copy runs the full native behaviour. The MULE rule “nearest Sam with hysteresis” is useful for idle ownership;
it is insufficient for a silent Sam beside a noisier, breathing Sam, or a catcher committed to a distant victim.

| Kind | Authority rule | Lock and release boundary |
|---|---|---|
| [inf] Idle gazer | Stable owner among games with this locator/area; use per-Sam eligible breath/noise/touch evidence, distance and hysteresis to select a stalked Sam | Transfer on a committed change of last-known target; carry suspicion per Sam rather than resetting it |
| [inf] Pursuing gazer | Game of the Sam it has actually identified/stalks; retain source notice and detection rate | Pin through hand-crowd escalation; loss/expiry permits a new target |
| [inf] Hands | Victim's game owns the native crowd and member interactions; originating gazer/encounter owns identity | Pin during attach, struggle and drag; release or catcher escalation closes the transaction |
| [inf] Single lion/squid/whale | Game of the selected attack victim; distance is only one threat input; damage can nominate another Sam | Transfer before wind-up, never during committed strike, grab, swallow or voidout |
| [inf] Several catchers | Start with one encounter authority; offer per-catcher attack authority only after shared-manager isolation is verified | One encounter result owner; member ownership must not duplicate tar, rubble, clear or death |

[inf] Sleeping every non-authoritative copy removes the obvious source of native perception of its local Sam.
Add a separate **observation** path: each game sends its own player's breath/posture/motion/noise telemetry and
area availability. Initially reproduce only verified perception predicates in a pure module. The alternative is
evaluating a local gazer knowledge object against the authoritative pose while suppressing its gameplay writes;
that requires proof that the evaluation is isolated. Do not run an awake puppet as a hidden second authority.
Until either path is validated, reacting correctly to every Sam is **unknown**, even if puppet rendering matches.

[inf] Keep threat/knowledge indexed by Sam: source kind, source position/time, eligibility, detection rate,
last-known position and expiry. Decide deterministically from accepted observations; a closer Sam holding his
breath must not steal a stalking gazer merely by being closer. Touch or a committed attack may pin a target.
Exact native constants remain adapter inputs until traced. The authority executes the selected behaviour against
its own real Sam; a new victim must acknowledge readiness before its game becomes authoritative.

### Wire state and writes

[inf] Use a BT channel/schema with explicit kinds and bounded records. Reusing ACT transport is possible after
checking payload and record limits; do not reinterpret MULE blocks as BT layouts.

| Message | Required contents |
|---|---|
| [inf] Manifest | Map/area/encounter id, full locator or allocated spawn id, kind/variant/resource fingerprint, generation, availability, spawn/despawn sequence |
| [inf] Claim | BT id, authority, monotonic epoch, selected Sam, reason, acknowledged frame and encounter epoch |
| [inf] Observation | Sender's own Sam id, time/sequence, position/velocity/posture/breath state, validated noise/touch source, area and eligibility |
| [inf] Pose | BT id/epoch/frame, root position/orientation/velocity, typed animator values/layout hash, pulse/event sequence, kind-specific visual state |
| [inf] Hands | Crowd id, source gazer, victim, member ids/transforms, state/time, visual trail nodes and expiry, attach/struggle/drag/escalation transaction |
| [inf] Catcher | Encounter and catcher ids, type/variant, life ledger/version, action/phase/time, selected victim, aim/attack geometry, child-effect ids and transforms |
| [inf] Reliable outcomes | Attack/grab token, victim, accepted hit/release/capture/death, health receipt, clear/escape/voidout result, despawn tombstone |

[inf] A receiver writes only through a current binding `(world generation, actor, entity, component type, owner,
animator layout)`. Revalidate before each frame; drop bindings on unload or generation change. Sleep/gate the puppet's
simulation, write typed visual state, replay each visual event once and place at the verified final boundary.
Reconstruct process-local references by id; never put a remote pointer on the wire or copy it into a component.

[inf] For gazers, write actor/body presentation and verified suspicion/phase inputs only where needed for rendering;
inhibit local hand escalation. For hands, place each member and replicate offsets/trail presentation, with native
victim interaction disabled on observers. For catchers, write animator/phase/aim and mover-aware presentation,
replicate child attacks with identities and inhibit autonomous native hit/grab decisions on observers.
Each kind needs a separately proven list; the list is not complete today.

[inf] Use sequenced snapshots for pose, reliable idempotent events for irreversible transitions, bounded interpolation
and a short stale-sample deadline. Never extrapolate a grab or damage event. Lost samples freeze/fade presentation;
they do not wake an observer to attack its own Sam. A late join receives a manifest, full state, active attack/grab
tokens and committed receipts before live deltas. Clear and despawn tombstones prevent resurrection after loss.

### Hand-over

[inf] Use a prepare/acknowledge/commit transaction: the old owner nominates the new victim's game and supplies the
last authoritative frame, knowledge/phase, visual controls, health ledger and active events. The new owner confirms
the same actor kind/variant, valid local area/territory, controllable local Sam and a current puppet binding.
Only a committed later epoch enables its native simulation. The old owner gates gameplay before acknowledging the
new epoch. Same-epoch tie-breaking alone cannot guarantee there was never a frame with two native grab attempts;
gameplay outcomes therefore also require unique attack tokens accepted by the encounter authority.

[inf] Keep ownership pinned while attached, dragging, swallowed, in a committed attack or resolving an end state.
Do not transfer live native AI pointers or presume an animation snapshot restores an AI plan. At a safe boundary,
restore the selected knowledge/action through verified native inputs or restart that action explicitly. Whether each
BT can resume its exact native phase after sleep is **unknown**. If not, restrict transfers to verified idle/recovery
states rather than waking into an arbitrary copied animation phase.

[inf] On authority loss during a grab, retain the victim game's local player transaction until native release/death
is observed. Other peers cancel presentation after the agreed timeout without creating a second capture. A new
encounter owner can continue accepted health/outcome receipts but cannot invent the missing victim outcome.

### Two Sams in one area

[inf] Two Sams can each raise suspicion on the same gazer; its current stalk selects one, while the other remains
eligible to be heard or touched. Different gazers can stalk different Sams. When one escalates, the hand crowd and
grab belong to that victim. A second Sam standing in the same tar is not automatically grabbed; a separate accepted
contact/attack transaction is required. Two native victim crowds may run in two games, with isolated visual copies
in the observers. The manager-wide crowd slot makes unrestricted native duplication within one game unproven.

[inf] A catcher switches target by transferring attack authority before the next action begins. Both Sams can damage
the common boss through idempotent reports. A committed attack has one selected victim, but its AOE can hit several
Sams if each victim's authoritative local state validates contact against the same attack geometry/time. Never count
host-centred splash as proof of targeting a distant partner. Exact contact reconstruction is a prerequisite, not an
assumption that puppet collision is harmless.

[inf] A grab/voidout first changes the victim's own player state. Other Sams keep their own health, breath, struggle
and story state unless a distinct accepted attack affects them. Voidout, death, escape and boss defeat are different
encounter outcomes. The encounter owner decides whether the shared fight continues or ends; a victim's local
voidout does not itself certify that every catcher was killed or that another player's story should advance.
Crater/world sharing remains a separate explicit policy and event, respecting the existing opt-in voidout behaviour.

[rec] Existing fight code removes a shown visitor fight without a permanent clear when the visit ends; global
catcher command 1 can end every active fight. [inf] The adapter must use encounter-scoped cleanup and preserve
unrelated native fights. It must also retain the encounter area's streaming dependencies until each native copy
has really released. Shared weather is not proof that every peer has the same territory, tar or actor inventory.

## Ranked implementation plan

[inf] These are proposed modules and checks; no module below is created by this document. Each pure module needs
tests that fail with a named mutant, including loss, duplication, reordering, stale authority and world unload.

1. **Identity and manifest (`bt_identity`).** Full UUIDs, dynamic spawn ids, generations, area compatibility and
   absence versus death. Test UUID truncation collisions, reordered pools, one peer missing a locator and stream-out.
   First RVA checks: locator setup `0x2994280`, gazer setup `0x2994b40`, unit realization/deinitialization and
   manager active-area population; confirm UUID lifetime rather than guessing an index mapping.
2. **Knowledge and victim arbitration (`bt_perception`, `bt_authority`).** Per-Sam rates/notices, explicit victim,
   deterministic hysteresis, safe-boundary transfer and no mid-grab hand-over. Use `authority.h` as a model without
   inheriting its nearest-only policy. Verify `0x29a84c0`, notify binding `0x29e7bd0`, detection fact `0x29e7cb0`,
   manager `0x29a3f50`, and the actual input writers for `B+0`, `B+4`, `B+0x10`, `B+0x2b0`.
3. **Snapshot/event codec (`bt_snapshot`).** Kind/layout/version validation, control pulses, action tokens,
   child identities and bounded visual blocks. Extend or compose `enemyanim` after counting real BT layouts;
   test pointer-like payload rejection, layout mismatch and event deduplication. Verify animator bindings
   `0x29c96b0`, `0x29cd9d0`, `0x2a36810`, `0x2a371c0`, `0x2a40ee0` and setter kinds.
4. **Encounter and victim transactions (`bt_encounter`).** Grab, struggle, drag, catcher escalation, hits, escape,
   death, voidout and clear as distinct states. Reuse fight receipt accounting. Test simultaneous victims, two
   reports for one hit, owner loss mid-grab and cleanup beside an unrelated fight. Verify `0x29c49d0`,
   `0x29b8d60`, `0x29b7940`, `0x26eb610`, `0x28c6770` and actual catcher attack/contact handlers.
5. **Read-only adapters and a binding planner (`bt_binding`).** Enumerate each kind's actors/components, current
   animator records, AI state, movement writers and children. Fake-memory tests revoke changed owners, wrong kinds,
   recycled entities, stale ticks and failed reads. Trace actual caller scheduling before installing any pause.
6. **Gazer puppet adapter first.** Establish AI sleep plus custom-knowledge/actor suppression, root/float/cord and
   visibility replication. Verify `0x2995210`, `0x29d6070`, `0x29af3b0`, `0x29afd90`, `0x29d69c0`,
   `0x29cef20`, `0x29d6ac0` and cord `0x29c1450`; compare a rendered puppet's skeleton and side effects.
7. **Hands adapter.** Prove crowd/member scheduling gates, then visual member poses and trail lifecycle, then
   victim-local native interaction. Verify `0x29d9080`, queued callback `0x29e29e0`, member `0x29d9df0`,
   pose `0x29cf170`, rep `0x29d9bf0`, release `0x29b9660/0x29b99c0` and member spawn/attach helpers.
8. **Lion, then squid, then whale.** For each, prove a passive puppet before enabling hits/target transfer.
   Audit base `0x2a56d30`; lion `0x2a5acb0/0x2a635d0/0x2a4c300/0x2a4d230`; squid
   `0x2a58170/0x2a42900/0x2a4c1a0`; whale `0x2a619f0/0x2a67e20/0x2a50f10/0x2a4cd10` and child attacks.
   Verify typed manager lookups `0x2a7ba50/0x2a7c020`, sleep `0x2be3270` and placement/reconciliation separately.

[inf] The order reflects dependencies: identity prevents the wrong actor being written; perception prevents a correct
puppet from choosing the wrong victim; encounter transactions prevent correct visuals from causing duplicate grabs
or world outcomes. A first integration should remain opt-in and refuse an unverified kind/variant, missing binding,
territory mismatch or unsafe transfer boundary. No arbitrary raw state copying is a fallback.

## Pure module contract

[inf] `bt_identity` hashes the full 16-byte locator UUID with FNV-1a and retains its low 40 bits under bit 49.
Bits 40..47 remain available for authority epochs; bits 48, 50 and 51 are clear. A null locator has no authored key.
A mod-spawned BT instead retains its existing trap member key (bit 51, low 38 bits). The manifest is a complete local
inventory with a serial 32-bit revision, area UUID, kind, generation, local actor identity and explicit death flag.
Reordered inventories do not change identity. Older or duplicate revisions do not replace it. Missing entries mean
absent, including stream-out, never dead. Every actor under a colliding key is excluded, including different UUIDs
with an equal 40-bit hash and two actors advertising the same UUID. Before binding across games, the caller invokes
`excludeConflicts` with every peer manifest: matching keys with incompatible full identity, area, kind or generation
are excluded on reconciliation, including conflicts already excluded by the peer. A missing peer entry changes
nothing. Local actor identities and death flags may differ across games. The key alone does not establish compatibility.

[inf] `bt_authority` projects BT interest onto `authority::Table`'s distance input. The score is policy, not a claim
to reproduce the native suspicion accumulator. For a gazer, audible reach is the greatest of breath (12 m, or 6 m
crouched), movement (20 m per m/s, halved when crouched) and vehicle noise (80 m), capped at 80 m. Speed below
0.1 m/s is still. Breath hold removes breath, not movement or vehicle noise. Interest is
`80 - distance` inside audible reach, otherwise zero. A still, breath-holding Sam is ignored.
Scanning alone adds no noise: the native causal path remains unknown. Hunters and catchers use 80 m reach for an
able Sam. Audible Sams are ranked by distance, with player id breaking equal scores. The projection
`distance = 80 - interest` retains the existing 8 point margin, 1.5 s hold, 2.5 s minimum keep and serial epoch claims.
Hematic hits use the same decaying threat and 0.3 s threat hold as MULEs, including an otherwise silent hitter within
150 m. All-zero interest with no eligible hit retains the last authority even after silence.

[inf] `caught` observations are scoped to one BT, naming its committed victim, including grab, struggle and drag.
The first such observation latches a pin; missing telemetry does not release it, and another player's claims cannot
move it. Only explicit `releaseGrab` ends the pin. The victim game's native transaction must survive authority loss;
this module does not fabricate a release or a victim outcome. Duplicate player observations and ambiguous simultaneous
victims are refused. Arrival of a newer claim after release uses the ordinary authority epoch protocol.

[inf] `bt_snapshot` carries presentation only: a versioned fixed 47-byte state plus a two-byte section header.
Each state includes the epoch in its key, kind, layout version 1, sequence, authority time, position in centimetres,
heading, visibility/alert/suspicion bytes, three normalized cord/float/bob phases, action token and child flags.
These are portable presentation fields; their native adapters remain unknown. Visibility and alert are restricted to
0..3, child flags to cord/hands/child attack, coordinates to 100 km per axis, and phases to finite values in `[0,1)`.
No raw blocks or pointers are accepted. Action tokens are state; observing one never authorizes a gameplay event.

[inf] Every packet holds complete states, at most 16, so the next successful send repairs a lost one. The encoder
fits whole states into its byte budget, prioritizing never-sent members, then age weighted by
`1 / (1 + min(distance, 200) / 20)`; repeated sends are at least 50 ms apart. The receiver verifies current sender
and epoch, rejects duplicate/older sequence or time, and refuses kind/layout changes within one authority stream.
It interpolates between two full states, using an estimated clock offset and a delay of 1.2 sample intervals clamped
to 60..120 ms; it holds the endpoints and expires after 400 ms of silence. Heading and cyclic phases take the short
path; discrete fields change at the later state's time. The caller must forget streams on generation/world changes.

[inf] ACT section 7, `BtStates`, is opaque to the container. It is encoded whole after conditions and before
animation, omitted when it cannot fit. `btStateRoom` reports the space before animation; `poseRoom` accounts for
BT states already included. Existing decoders skip the unknown id. No runtime sends, receives or applies these
states yet. The focused targets are `make -C mod bt-identity-test`, `bt-authority-test`, `bt-snapshot-test` and
`enemyhit-test`; each new target includes named mutants and a Windows cross-build unless explicitly skipped.

## Ten live hypotheses

[inf] These are future experiments, not results. Use process state, target/attack source and skeleton data as
assertions. For targeting/damage tests, put A at `(0,0,0)` and B at `(D,0,0)` relative to a surveyed area origin,
where measured `D` exceeds the largest tested attack's AOE radius plus 20 m, and assert that separation from both
processes; if the territory cannot contain that separation, choose another encounter. Each test needs an appropriate
local-Sam-only, duplicate-event or stale-binding mutant that must fail.

1. **Breath:** at `0x29a88d4`, toggling A's breath hold changes the tested `B` bit and `K+0x2c` growth while B's telemetry remains unchanged; unchanged bit/growth disproves the proposed mapping.
2. **Movement/noise:** at `0x29a84c0`, A moving and B still produce distinct `0x33/0x85` notices and last-known victim ids; identical local-only attribution disproves multi-Sam observation coverage.
3. **Odradek:** a stationary breath-controlled Sam scanning changes gazer knowledge only if a scan-to-notice path exists; record the notice writer or reject a causal scan-alert claim.
4. **Gazer pause:** `MsgSleepAIIndividual` through `0x2be3270` prevents pursuit only if `0x29a84c0/0x2995210` cease gameplay writes too; continuing detection or crowd requests disproves sleep-only puppets.
5. **Gazer identity:** two different progression-compatible saves enumerate matching full locator UUIDs despite different ids/LOD; any mismatch disproves universal same-area inventory and requires manifest reconciliation.
6. **Hands isolation:** two victim games maintain separate accepted crowd ids while `0x29d9080/0x29d9df0` puppets emit no local interaction at `0x29b7940`; a cross-victim grab disproves isolation.
7. **Hand pose:** replicated animator controls plus `0x29cf170` inputs reproduce member joints and trail lifetimes; divergent root offsets or surviving trails identify missing state beyond controls.
8. **Lion/squid placement:** sleeping each catcher and placing actor/body through `0x22f8aa0/0x2361ea0` persists across post-mover/pose callbacks with matching joints and no local attacks; correction or deformation drift disproves sufficiency.
9. **Whale placement:** a verified mover-aware write at the `0x2a512bf` boundary keeps an asleep whale and its children on authority poses through an attack; override escape or independent child hits disproves the adapter.
10. **Victim hand-over/voidout:** transferring at recovery targets separated B, pins `0x26eb610`'s native controller through the grab, and commits one B outcome with A unaffected; wrong target, duplicate clear or transferred mid-grab state fails.

## Unresolved evidence

[rec] Known since 2026-12-26: that a porter holds his breath is bit 2 of the byte `+0x168` of his life component
(`*(entity+0x54e0)`), which `0x2750490` puts into the game's fact `Fact_BreathHold`; static, see `mod/game_offsets.md`.

[inf] Unknown: exact input-to-status-bit mappings for the block `B` and posture; the Odradek-to-notice edge, if any; complete
movement/noise generation and filtering; every transitive player lookup per kind; full behaviour/attack enums;
safe per-kind pause coverage; authoritative hand/tar node and native attachment layouts; catcher victim/attack-contact
fields; resumable AI state at transfer; actual animator/backend layouts and counts for every variant; procedural
pose state sufficient for squid and whale; child projectile/wave replication; gazer inventories across different
saves; and safe duplicate crowd presentation beside the native manager's singleton state.

[inf] These gaps block a claim that BTs already react correctly to several Sams. The executable evidence establishes
useful entry points and replication boundaries; the ten hypotheses specify how to test the missing behaviour.
