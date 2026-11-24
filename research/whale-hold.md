# Holding a whale near an anchor

Engineering reference for contributors investigating whale locomotion and a per-fight hold operation.
Status: **Planned**, 2026-11-25. This is static research; the intervention and probe below have not run in a game.

Target: DEATH STRANDING DIRECTOR'S CUT, Steam build 13300582, `ds.exe` SHA-256
`9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`.
Addresses are RVAs; add the loaded image base (preferred `0x140000000`). No mod code changes accompany this note.
Existing spawning, territory ownership and rejected hold attempts are described in
[Titans and whales at will](../mod/game_offsets.md#titans-and-whales-at-will-bossapi).

- [Recommended intervention](#recommended-intervention)
- [Locomotion ownership](#locomotion-ownership)
- [AI states and actions](#ai-states-and-actions)
- [Rejected candidates](#rejected-candidates)
- [Live probe plan](#live-probe-plan)
- [Static evidence and reproduction](#static-evidence-and-reproduction)

## Recommended intervention

**Probe the whale's existing `OverridePosition` notification first.** It installs an override transform on one
`DSCatcherWhaleComponent`. The whale reapplies it during `MsgPostSkinnedModelUpdate`, then gives its locomotion mover
the next absolute position. It does not require replacing the porter, creating a dummy entity, changing the shared
territory or patching the player getter.

This is a binary-proven override mechanism, **not a proven 100 m confinement guarantee**. Animation displacement is
added after the override, and collision and child effects remain active. The expected result is movement about a
fixed transform without cumulative pursuit. Whether every attack stays within 100 m is unknown.

Let `W` be the whale component, `E = *(W+0x48)` its entity and `M` its `LocomotionMover`:

| Operation | RVA / field | Binary evidence |
|---|---|---|
| Dispatch whale notifications | `0x2a92480` -> `0x2a31050` | Whale message table `0x4c01020`, entry `0x4c010e0` |
| Recognize `OverridePosition` | `0x2a33c75`, hash `0x7e130a54` | Compare against notification `+0x10` |
| Enable | `0x2a33c80..0x2a33cd6` | Copy transform from `message+0x20` into `W+0xa0`; set `W+0x158 = 1` |
| Disable | `0x2a33cdb` | Clear `W+0x158` when `message+0x18` is zero |
| Apply each post-animation update | `0x2a50f10`, especially `0x2a51049..0x2a510d0` | Read override, reset entity transform and construct mover request |
| Submit next mover position | `0x2a512bf` | `M->vt[+0x68](M, &transform, ...)` |

For a future game-thread probe, send a 0x28-byte `MsgDsNotify` through `0x235c990(E, &message, 0)`:

| Message field | Value |
|---|---|
| `+0x00` | Vtable `image+0x3d603f0` |
| `+0x08` | Initially zero; consumed flag |
| `+0x10` | u32 `0x7e130a54` |
| `+0x18` | Zero-filled 8-byte payload with first byte 1 to enable, 0 to disable |
| `+0x20` | Pointer to a readable 0x3c-byte transform when enabling |

Use the entity's existing `E+0xc8` transform as the initial template: three doubles for position, then nine floats
for its basis. Replace only the position with the anchor. This is **a full transform**, not just a 24-byte position
or a locator pointer. `0x1a750a0` copies all 0x3c bytes immediately; the enabled path retains the copy, not the source
pointer. `0x2d992b0` is the message's reflected constructor; vtable entry `0x264f560` returns its type `0x4c60f70`.
The whale marks the notification consumed at `0x2a33ff0`.

The native handler raises the override's Z to at least `*(*(image+0x7bf9a30)+0x6aa0)`
(`0x2a33ca5..0x2a33cce`). The meaning of that global height is not established here. Read it back and use an anchor
at a valid surface height. Do not force an anchor below that height by overwriting the copied value afterwards.

Scope the operation to a live, mod-owned keyed whale fight. Verify entity, component owner, actor id, component type,
world and fight identity before each write. Enable only after actor assignment: `0x2a54761` clears `W+0x158` when
`MsgSetGameActorId` runs. An already enabled override belongs to its existing owner; refuse to replace it in the
first probe. Disable on hold release while the entity is still valid; discard stale pointers on removal/world change.
Keep the existing territory checks, fight release and enforced network policy.

If this native path leaves large animation excursions, the next candidate is **one whale-specific call-site hook**
at `0x2a512bf`: clamp the requested translation in `RDX` before passing it to the original mover setter. Gate on
`W` in `RSI`, `E` in `RBX`, `M` in `R15`, and the keyed fight; preserve the basis, other arguments and ABI. A horizontal
80 m clamp provides margin for a 100 m body-origin bound. This is a proposed experiment, not an implemented hook.
It covers this whale output path; it is not proof that other entity writers cannot move the body. If needed, combine
it with the native override so the earlier entity reset at `0x2a510d0` is also anchored.

## Locomotion ownership

**Binary-proven:** the final whale-to-mover handoff is in its post-animation message, not the `wait_position` fact.

1. Whale descriptor `0x4c00de0` names `DSCatcherWhaleComponent`; its primary vtable is `0x3dae0b0`
   (`0x29f3c01..0x29f3c08`). Message table entry `0x4c01060` pairs `MsgPostSkinnedModelUpdate`, type `0x4b02ee0`,
   with thunk `0x2a92510` -> handler `0x2a50f10`.
2. The handler gets the entity's skinned model at `E+0xb8` and resolves a `LocomotionMover` with
   `0x22b2a60(E+0x90, image+0x4b18d40)` (`0x2a50f88..0x2a50f9b`). It skips the movement output when either is missing.
3. Normally it starts with the entity's current transform. With `W+0x158` set, it instead uses the full transform at
   `W+0xa0..+0xdb` and calls `0x22dff80(E, &transform)` to update the entity itself (`0x2a51092..0x2a510d0`).
4. It obtains animation displacement through the skinned model's virtual `+0x88` (`0x2a510d5..0x2a510e3`), applies
   orientation and scale, and adds it to the chosen base position (`0x2a51264..0x2a512b0`). The multiplier includes
   `W+0x100`, model `+0x158`, `W+0x104` and `W+0x108` (`0x2a51160..0x2a51178`). Do not zero these multipliers in the
   first probe: their effects outside locomotion have not been established.
5. At `0x2a512bf`, the handler passes the resulting absolute position to mover virtual `+0x68`.

`LocomotionMover`'s base vtable `0x3d0d3b8` and `DSLocomotionMover`'s vtable `0x3defd60` both put `0x23b64c0` in
slot `+0x68`. Verify the actual live slot before using this layout:

| Mover field / function | Meaning established by instructions |
|---|---|
| `M+0x48` | Owner entity |
| `M+0x108..+0x11f` | Requested next position, three doubles |
| `M+0x120` | Pending position byte |
| `0x23b64c0..0x23b64e0` | Sets pending byte and copies only the position from its transform argument |
| `0x23b5660` | `MsgPostSkinnedModelUpdate` handler, via `0x23b7fe0` |
| `0x23b57aa..0x23b580b` | Replaces animation displacement with `requested position - entity position`; clears pending byte |
| `0x23b5bfe..0x23b5c26` | Commits the resulting entity transform under the entity transform lock |

**Inference:** the native override prevents pursuit from accumulating because the next whale update starts from
the same saved transform rather than its last moved position. An animation delta still changes the requested
position, and collision processing can adjust the result. Scheduling, update frequency and the largest delta need
the probe below. `M+0x108` is a one-shot mover request, not a persistent AI destination: writing it every 2 s can be
overwritten before it is consumed. The whale-specific submission site is a better fallback than a global mover hook.

## AI states and actions

The executable exposes a hierarchical task vocabulary and native action/animation handlers, not a single verified
`Idle/Approach/Attack/Flood/Retreat` enum with a writable current-state field. The following names are binary-proven;
their behavioral grouping is an interpretation. Exact transitions, priorities and whether a particular fight visits
each task remain unknown.

| Behavioral group | Names present in executable tables | Evidence |
|---|---|---|
| Waiting and appearing | `wait`, `appear`, `appear_wait`, `cutscene_wait`, `to_wait`, `ppr_wait` | Strings `0x4088bb6`, `0x4088c56`, `0x4088c5d`, `0x4088c0f`, `0x4088d98`, `0x4088fdd` |
| Movement and excursion | `move`, `excursion`, `excursion_on_path`, `fly_on_path` | `0x4088e64`, `0x4088df8`, `0x4088e52`, `0x4088ff4` |
| Attacking and capture | `attack`, `capture_on_path`, `attack_on_path`, `quick_annihilation` | `0x4088df1`, `0x4088cd0`, `0x4088e25`, `0x4088e02` |
| Wave and beam attacks | `attack_or_tidal_wave`, `exec_tidal_wave`, `exec_tar_beam`, `exec_tar_beam2`, `exec_tar_beam_ex` | `0x4088edc`, `0x4088fcd`, `0x4088fe6`, `0x408901e`, `0x408902d` |
| Returning and death | `exec_do_return`, `exec_die`; actions `StartAbandonPlayer`, `ReturnRequest`, `Dive`, `DeadStart`, `WaitDeath`, `DeadEnd` | `0x4088d78`, `0x4088d6f`; action-name pointers `0x4f3f7b8..0x4f3f7e8` |

The pointer table at `0x4088790..0x4088b80` includes plan operations such as `!begin_secondary_plan`,
`!plan_scoped_remember`, `!begin_trivial_plan`, `!ds_wait` and the task names above. These are evidence of task
structure, not an instruction to jump to a string address or fabricate a numeric state.

The native chain relevant to movement is:

- `MsgUpdateAIFact`: `0x2a92550` -> `0x2a67e20`, including `wait_position`.
- `MsgDsAiAction`: `0x2a92470` -> `0x2a2c5b0`. `Move` hash `0x13a484e0` examines action options and records whether
  `Dive` (`0x6914bba9`) is present at `W+0x154` (`0x2a2c6fb..0x2a2c796`). It does not replace the global porter.
- `MsgDsNotify`: `0x2a31050`, including path selection (`0x2a32805..0x2a337b9`), flight and override notifications.
  `SetFlyMode` hash `0x4838d007` stores `W+0x157` at `0x2a32566`; this is a flight flag, not an idle state.
- `MsgEntityUpdate`: `0x2a924b0` -> `0x2a619f0`, updates animation controls and attack helpers.
- `MsgModifyAnimatedPose`: `0x2a924f0` -> `0x2a468a0`, adjusts animation pose data.
- `MsgPostSkinnedModelUpdate`: `0x2a50f10`, supplies the mover position described above.
- `MsgPostMoverUpdate`: `0x2a92500` -> `0x2a4cd10`, adjusts the resulting surface position/orientation. Tests at
  `0x2a4ce43` and `0x2a4cf68` skip parts of these corrections when override byte `W+0x158` is set.

Path selection has at least two distinct inputs. `WhaleMovePath_FromNormalPath` (`0x03ff4197`) uses
`0x2a0cee0` with the whale position and porter `getter()+0x270` (`0x2a32a9c..0x2a32ad3`). The result becomes the
`whale_move_path` fact through `0x25d07d0` (`0x2a32ae2..0x2a32b28`); symbol registration at
`0x2eb7816..0x2eb7837` stores that symbol at global `0x7bfb538`. Attack variants call `0x2a0cab0` with `W+0x9d0`,
publish `whale_attack_path` (global `0x7bfb540`) and derive `whale_attack_path_type`
(`0x2a329b2..0x2a32a92`). Other flight variants repeat these routes. Path choice, target selection and animation
motion are therefore separate layers.

No stable, whale-owned target entity field consumed by all those layers was established. Likewise, the presence
of `wait` or `ppr_wait` does not prove that forcing it would give a functional, damageable stationary boss.
`DSStrandObjectControllerComponent+0xd8` is the fight parameter pointer, not the whale's locomotion destination.

## Rejected candidates

- **`wait_position` alone:** its calculation at `0x2a67fe8..0x2a68104` is one fact; path selection independently
  uses the porter. See the existing rejected-hold record linked above for prior live evidence.
- **Entity placement every 2 s:** it races the actual mover request. The mover consumes its request on each
  post-animation update. Native `OverridePosition` participates in that update and resets the base transform too.
- **`W+0xa28`:** this is `SetStartSplashPosition`, hash `0x498de8eb`, handled at `0x2a2c6be..0x2a2c6f3`.
  It is not an established movement target.
- **Hook all 112 player-getter calls:** the cited count covers catcher code `0x29f0000..0x2b00000`, not 112 proven
  whale locomotion reads. For example, `0x2a6838a` copies porter `+0x198` into an AI-related record, and
  `0x2a6ec99` reads porter byte `+0x149`, not a position. Replacing the returned object would also need those fields
  and their lifetimes. The whale's own `0x2a4cd10..0x2a4d225` handler contains no direct call to `0x283ec70`.
- **Generic `AIBodyGoalWalk+0x70`:** `DsCatcherGetMoveFollowPosition1`, registered at `0x2ea7607..0x2ea7615`,
  resolves this goal in `0x2ecab50` via type `0x4b98920` and reads its target at `0x2ecac83`. That proves a query,
  not that every whale attack uses or obeys that goal. Do not substitute the MULE walking-goal layout.

## Live probe plan

**Planned; not executed here.** Use a disposable game copy and game-thread test commands; drive the porter through
`pad.script`, and measure process state. Keep the porter inside the selected keyed territory throughout the hold
measurement. Put the anchor at a valid surface height, and keep the porter 180-220 m horizontally away, within the
territory's measured bounds. Assert those distances; nearby porter/anchor positions cannot distinguish pursuit
from confinement. One whale first, with adequate health and protection to observe several action cycles.

1. Resolve the keyed fight's actual entity and `W`, verify the whale type and `W+0x48`, and resolve `M` using
   type `0x4b18d40`. Verify `M+0x48 == E` and virtual `+0x68 == image+0x23b64c0`. Record the initial override flag,
   full transform and model/mover identities. Start only with override flag zero.
2. For 30 s without intervention, sample at every relevant update: porter position, whale `E+0xc8`, fight status,
   `W+0x157`, `W+0x158`, `M+0x108`, `M+0x120`, and the final transform passed at `0x2a512bf`. Record action/notify
   hashes and the derived animation displacement. If the control never leaves 100 m, the scenario is inconclusive.
3. Enable `OverridePosition` once through the notification above. Read back the full copied transform and flag.
   For at least 120 s, move the porter around the anchor while preserving territory membership and separation.
   Sample pre- and post-mover positions; report maximum horizontal and 3D distances from the anchor separately.
   For a 100 m claim, require the selected distance bound on **every sampled update**, including flight, wave and
   capture attempts. Report any unvisited action family as untested.
4. Compare the mover request with `override position + transformed animation displacement`, then with the actual
   body after the mover. If requests are bounded but the body escapes, identify the later writer before extending
   the implementation. If the animation displacement alone exceeds the bound, test the scoped call-site clamp.
   Do not silently interpret a skipped update or a missing entity as a held whale.
5. Disable with the same notification (`+0x18 = 0`). Observe resumed movement for 30 s, then release that fight
   through its existing key. Verify the borrowed territory/load is returned and no stale hold pointer remains.
6. Repeat with two whales and two different anchors, holding only one first. The other whale must still move.
   Then hold both and disable one independently. Repeat fight end and a world change to exercise cleanup. Verify
   damage acceptance and child-effect positions separately; holding the body does not establish either.

For an eventual implementation, the negative control is the identical scenario with the override omitted (or the
scoped clamp bypassed when testing that clamp). It must violate the asserted bound while the porter stays inside
the territory. A game-free transform test should distinguish an anchored per-update base from accumulated pursuit,
and reject stale ownership, an already owned override, non-finite transforms and unsupported mover slots.

## Static evidence and reproduction

**Binary-proven** in this note means instruction or reflection-table inspection of the hash-matching executable.
**Inference** describes the expected runtime consequence. No game process, memory writes or save access was used.
The executable hash and 25 focused instruction/table assertions passed; they cover the whale dispatch, override
enable/disable/consumer, mover request setter/consumer, both known mover slots, flight flag and actor-assignment reset.
An initial validator expectation for the notification vtable was corrected to its inspected entry `0x264f560`.

Reproduce the principal instruction evidence against a legitimately owned executable:

```sh
sha256sum '<game dir>/ds.exe'
objdump -d -Mintel --start-address=0x142a33c63 --stop-address=0x142a33ce7 '<game dir>/ds.exe'
objdump -d -Mintel --start-address=0x142a50f10 --stop-address=0x142a51331 '<game dir>/ds.exe'
objdump -d -Mintel --start-address=0x1423b64c0 --stop-address=0x1423b64e1 '<game dir>/ds.exe'
objdump -d -Mintel --start-address=0x1423b57aa --stop-address=0x1423b580b '<game dir>/ds.exe'
```

Useful byte assertions, using PE section RVA-to-file-offset mapping rather than treating RVAs as file offsets:

| RVA | Expected bytes | Meaning |
|---|---|---|
| `0x2a33c75` | `3d 54 0a 13 7e` | `OverridePosition` hash comparison |
| `0x2a33c9e` | `c6 87 58 01 00 00 01` | Enable whale override |
| `0x2a33cdb` | `c6 81 58 01 00 00 00` | Disable whale override |
| `0x2a50fb0` | `80 be 58 01 00 00 00` | Test whale override |
| `0x2a512bf` | `ff 50 68` | Whale mover output call |
| `0x23b64c0` | `c6 81 20 01 00 00 01` | Arm mover position request |
| `0x23b57aa` | `80 be 20 01 00 00 00` | Consume pending request |
| `0x23b5804` | `c6 86 20 01 00 00 00` | Clear pending request |

Action hashes above use the executable's CRC32C convention: initial value zero, no final complement, clear bit 31.
`0x190fe50` implements it for a C string; `0x190d040` implements it for an engine string. Matching hashes and
reflected names establishes native branch names; it does not establish an entire state graph or a live result.
