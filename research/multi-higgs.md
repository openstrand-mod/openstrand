# Multiple Higgs actors at once

Engineering reference for contributors investigating whether more than one Higgs (`DSHiggsGameActor`) can exist and
release cleanly in the open world at the same time. It documents how the game registers and removes Higgs actors in the
locator set, why a second Higgs in one unit failed to release and faulted on body reuse, whether multiple Higgs units
can be created, and the safe path and risks for spawning N Higgs. Status: **In development** (2026-11-26): the plan
below is built ([What the mod does](#what-the-mod-does)); nothing here has been run live with multiple Higgs units. This repository
contains no game files or assets.

Target: DEATH STRANDING DIRECTOR'S CUT on PC, Steam build **13300582**, preferred image base `0x140000000`, `ds.exe`
SHA-256 `9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b`. Every address below is an **RVA** unless
stated as an object-relative offset. `M = *(image+0x7bbb8c0)` is the actor manager and `S = *(image+0x7bf29b8)` is the
game's actor/locator bookkeeping singleton (also the player-parameters object). Field names follow
[game_offsets.md](../mod/game_offsets.md).

- [Findings](#findings)
- [Locator-set registration and the missing second UUID](#locator-set-registration-and-the-missing-second-uuid)
- [Follow-up body-reuse crash at `0x2fd62e9`](#follow-up-body-reuse-crash-at-0x2fd62e9)
- [Single-unit limit](#single-unit-limit)
- [One unit per Higgs](#one-unit-per-higgs)
- [Shared and global state audit](#shared-and-global-state-audit)
- [Safe path to N Higgs (plan)](#safe-path-to-n-higgs-plan)
- [What the mod does](#what-the-mod-does)
- [Risks](#risks)
- [Unknowns](#unknowns)

## Findings

| Subject | Finding | Evidence |
|---|---|---|
| Missing second UUID in `S+0x48` | `0x2b914b0` (kind 6) returns early at `0x2b91549` on duplicate `actor+0xc` (`setup+0`), which `mod/spawners.cpp` hardcoded to `0x68696767`. | Binary (`0x22f7ba0`, `0x2fc29ec`, `0x2b914b0`), `mod/spawners.cpp` |
| Release out-of-bounds risk | `S+0x68` masks off the 13-bit slot (`0x1fff`), so `0x28001` matched `0x28000` and `0x2b97600` would erase `0x28001`'s absent UUID past `S+0x48`. | Binary (`0x2b974d0`), live (2026-11-26) |
| Crash at `0x2fd62e9` (AV write `0x150`) | After `0x28000` released its body, unreleased `0x28001` reused it via `0x2ff0172` (`0x22f79d0`) with `body+0x314 = 0x1fffff`, causing `0x2fbead0` to return null. | Binary (`0x2ff0010`, `0x22f79d0`, `0x235a010`, `0x2fd5f30`, `0x2fbead0`), live (2026-11-26) |
| Manual locator registration | Unnecessary; a unique `setup+0` makes `0x2fc29ec` register the locator natively through `0x2b914b0`. | Binary (`0x2fc29c4..0x2fc29ec`, `0x2b914b0`) |
| Multiple Higgs in one unit (pool N) | Unsafe; `0x2ff01a0` creates a fresh body only when `unit+0x50 == 0` for `actors[0]`, and `0x2ff0010` only reuses bodies (`0x22f79d0`), which faults. | Binary (`0x2ff01a0`, `0x2ff0010`, `0x2fd8990`, `0x2fd5f30`) |
| Multiple units (pool 1 each) | Supported; `DSHiggsGameActorUnitResource` (`0x4cac490`, `0x58` B) adds no fields over `GameActorUnitResource` and clones cleanly via `0x22facd0`. | Binary (`0x2faa840`, `0x22f6030`, `0x22facd0`, `0x22fb000`, `0x22fa980`, `0x22fbd10`) |
| Single-Higgs global singletons | None found in `DSHiggsGameActorUnit`, `DSHiggsGameActor`, or `DSAIHTNPlannerDaemonHiggsCallTerm` (`image+0x7bff318` is `DSCliffTarManager`, `0x4cae170`). | Binary (`0x2fa9000..0x3010000`, `0x2ec4fc0..0x2edfd40`) |

## Locator-set registration and the missing second UUID

**Binary-proven.**

### How the game registers a Higgs actor

1. Pool insertion `0x2dcff20` (`DSHiggsGameActorUnit::vt[+0x28]`) picks the first actor with `actor+0x20 == 0`, sets
   `actor+0x20 = 1`, and calls `DSHiggsGameActor::vt[+0xb8]` (`0x2fc2610`) with the `0x58`-byte setup struct.
2. `0x2fc2610` calls `0x2dc9210` (`0x2fc262b`), which calls base actor initialization `0x22f7ba0`. At
   `0x22f7baa..0x22f7baf`, `0x22f7ba0` copies `u32 setup+0` (the actor's 32-bit name hash / serial) into `actor+0xc`,
   and at `0x22f7bbf..0x22f7bc3` stores `setup+0x48` (the `DSHiggsGameActorLocator*`) into `actor+0x18`.
3. At `0x2fc29c4..0x2fc29ec`, `0x2fc2610` registers the actor with `S = *(image+0x7bf29b8)`:

```text
0x2b914b0(S, actor, role=0xd, kind=6, objectUuid = locator ? (locator + 0x8) : nullptr)
```

4. Inside `0x2b914b0`:
   - Acquires lock `S+0x88` (`0x2b914f6..0x2b91507`).
   - Branches on `kind == 6` (`0x2b91518`). Other kinds dispatch to `*(S + kind*8 + 0x8)->vt[+0x38]` (`0x2b91040` for
     sub-tables, which unregisters an existing matching serial first at `0x2b91070..0x2b91083`).
   - **Duplicate-serial short-circuit (`0x2b91536..0x2b91549`):** for `kind == 6`, `0x2b914b0` looks up `u32 actor+0xc`
     in `S+0x38` (via `0x18fb410`). If found (`eax != -1`), `0x2b91549` jumps straight to `0x2b91da1` (unlock and
     return) **without inserting into any table**.
   - Otherwise, `0x2b914b0`:
     1. Allocates a `0x78`-byte tracking entry via `0x2b7b650(nullptr, actor, role)` (`0x2b9154f..0x2b91557`), recording
        `role` at `+0`, `actor->id` at `+0x20`, and `actor->vt[+0x18]()` position at `+0x28`, `+0x40`, `+0x58`, then
        appends the entry pointer to `S+0x58` (`0x2b9155c..0x2b91566`).
     2. Inserts `(u32 actor+0xc -> entry*)` into `S+0x38` (24-byte rows: hash `serial | 0x80000000` at `+0`, `u32 serial`
        at `+8`, `entry*` at `+0x10`; `0x2b9156b..0x2b91693`).
     3. When `objectUuid != nullptr`: inserts `(locator+0x8 ObjectUUID -> entry*)` into `S+0x48` (32-byte rows:
        `crc32c(uuid) | 0x80000000` at `+0`, 16-byte UUID at `+8`, `entry*` at `+0x18`; `0x2b9169c..0x2b917dc`), and if
        `locator+0x88 OriginalUUID != ObjectUUID`, inserts `(OriginalUUID -> entry*)` into `S+0x48` as well
        (`0x2b917dc..0x2b9194c`).
     4. Computes `key = ((uint64_t)(actor->id & 0x1fe000) << 19) | (uint32_t)(actor+0xc)` and inserts `(key -> kind=6)`
        into `S+0x68` (24-byte rows: `crc32c(key) | 0x80000000` at `+0`, `u64 key` at `+8`, `u32 kind` at `+0x10`;
        `0x2b91952..0x2b91a9f`). Note that `0x1fe000` masks out the 13-bit pool slot (`0x1fff`) and retains only the
        actor kind (`0x28000` -> 20).
     5. When `objectUuid != nullptr`: inserts `(ObjectUUID -> kind=6)` (and `OriginalUUID` if distinct) into `S+0x78`
        (24-byte rows: hash at `+0`, 16-byte UUID at `+4`, `u32 kind` at `+0x14`; `0x2b91a9f..0x2b91da1`).

### How the game normally produces unique `actor+0xc`

When the game spawns an actor from an authored `GameActorLocator` (`0x22fa0f0`), it builds the setup struct through
`DSHiggsGameActorLocator::vt[+0xe8]` (`0x22fc830`). At `0x22fc8a1..0x22fc8ad`, `0x22fc830` hashes the locator's own
name field (`locator+0x70`) through `0x190d040` and writes the resulting 32-bit hash into `setup+0`. Distinct locators
therefore receive distinct `actor+0xc` values.

### Why the second Higgs was missing and why release failed

In `mod/spawners.cpp` (`nativeHiggs`, `a.insert`), the mod filled `setup+0` with the hardcoded constant `0x68696767`
(`"higg"`) for every Higgs (unlike `mod/muleat.cpp`, which derives `setup.name = sp::mapHash(o.id) ^ 0x6d756c65u` per
actor).

1. **First Higgs (`id = 0x28000`, locator UUID `L1`):** `actor+0xc = 0x68696767` was absent from `S+0x38`, so `0x2b914b0`
   inserted `0x68696767` into `S+0x38`, `L1` into `S+0x48` and `S+0x78`, and `(20 << 32) | 0x68696767` (`kind = 6`) into
   `S+0x68`.
2. **Second Higgs (`id = 0x28001`, locator UUID `L2`):** `actor+0xc = 0x68696767` matched `0x28000`'s row in `S+0x38`.
   `0x2b91549` jumped straight to `0x2b91da1`, so `L2` was never inserted into `S+0x48` or `S+0x78`.
3. **Unregistration (`0x22fbd10` -> `0x22f8df0` -> `DSHiggsGameActor::vt[+0xd0]` `0x22f8670` -> tail-jump `vt[+0xc8]`
   `0x2fb9cd0` -> `0x2b974d0(S, actor)`):** `0x2b97512..0x2b97535` computes
   `key = ((actor->id & 0x1fe000) << 19) | actor+0xc`. Because the low 13 bits are masked off, `0x28001` produces the
   exact same `S+0x68` key (`(20 << 32) | 0x68696767`) as `0x28000`, matches `kind = 6`, matches `0x28000`'s row in
   `S+0x38`, and then looks up `L2` in `S+0x48` (`0x2b975ee..0x2b975f6`). The lookup returns `-1`, `0x2b97600` replaces
   `-1` with `capacity` (`S+0x54`), and `0x2b97609` calls `0x19f60a0` (`memmove` past the end of `S+0x48`).
   `bodypool::releasable` detected that `L2` was absent from `S+0x48` and refused to release `0x28001`.

**Related hazard (binary-proven):** `mod/humanload.cpp` also hardcodes `setup+0` for Cliff (`0x636c6966`) and WW1
machines (`0x77773121`). Cliff's initializer (`0x2fc10f0`, call at `0x2fc1132`) registers with `kind = 6` (`role = 0xc`)
through the same `0x2b914b0` path, and `0x3006e1d` registers another actor class with `kind = 6` (`role = 0xe`). Two
simultaneous Cliffs would hit the same `0x2b91549` short-circuit and `0x2b97600` missing-UUID refusal/crash.

## Follow-up body-reuse crash at `0x2fd62e9`

**Binary-proven.**

In the 2026-11-26 live run, `higgsReleaseOwned` iterated newest-first:

1. `0x28001` (Higgs #2) was refused by `bodypool::releasable` because `L2` was not in `S+0x48`, so `0x28001` remained
   live in the unit with `actor+0x24 != 2` (no body attached; see [Single-unit limit](#single-unit-limit)).
2. `higgsReleaseOwned` continued to `0x28000` (Higgs #1). Its `L1` was present in `S+0x48`, so `0x22fbd10` released
   `0x28000`: `0x22f8670` called `DSHiggsGameActor::vt[+0xf0]` (`0x2fc7ff0` -> `0x22f97b0` -> unit `vt[+0x120]`
   `0x22f8150`), which set `body+0x314 = 0x1fffff` and returned Higgs #1's body to `unit+0x58` (initially pending on
   `unit+0x68`).
3. Once that body left the pending list (while the next human spawn ran), Higgs #2's actor update `0x2ff0010` saw
   `actor+0x24 != 2` (`0x2ff00b9`) and in range (`0x2ff0136..0x2ff014c`), and at `0x2ff0172` called unit `vt[+0xc8]`
   (`0x22f79d0`, body reuse) before `0x2ff017a` (`0x22f6e90` -> `DSHiggsGameActor::vt[+0x100]` `0x2fc7bf0`) could write
   `body+0x314 = 0x28001`.
4. `0x22f79d0` selected Higgs #1's free body (`body+0x314 == 0x1fffff`) and at `0x22f7ac1` called the entity transform
   setter `0x235a010`.
5. At `0x235a2b5`, `0x235a010` dispatched `MsgEntityTransformChanged` (`0x4b03960`, vtable `0x3d03c68`) through
   `0x237c430`:

```text
0x2ff0172 (DSHiggsGameActor::vt[+0xe0] -> unit vt[+0xc8], return 0x2ff0174)
  -> 0x22f79d0 (body reuse, body+0x314 still 0x1fffff)
  -> 0x235a010 (entity transform setter, sends message 0x4b03960)
  -> 0x237c430 -> 0x237c5c0 (message dispatch, return 0x237c5c3)
  -> 0x2b7bf00 -> 0x2b7bf47 (return 0x2b7bf4c)
  -> 0x2b77950 -> 0x2b779e7 (return 0x2b779e9)
  -> 0x2ff5ac0 (callback registered for 0x4cac0c8 at 0x2fc131a, return 0x2ff5aef)
  -> 0x2fd5f30 (branch [rdx+0x14] == 1 at 0x2fd5f65 -> 0x2fd6113..0x2fd62e4)
  -> 0x2fbead0 (reads body+0x314 = 0x1fffff, calls 0x22fa980(M, 0x1fffff) -> returns nullptr)
  -> 0x2fd62e9: and DWORD PTR [rax+0x150], 0xfffffffc   <-- AV writing 0x0 + 0x150 = 0x150
```

This is a second unchecked null-actor dereference on Higgs body reuse, alongside `0x2fd8a6b` in `0x2fd8990`. Both occur
because `0x22f79d0` moves a pooled body before `0x2fc7bf0` updates `body+0x314`.

## Single-unit limit

**Binary-proven.**

Even with unique `setup+0` values, one `DSHiggsGameActorUnit` raised to `MaxInstanceCount = N` cannot safely run N > 1
Higgs:

1. **Fresh body creation is gated on an empty body pool and hardcoded to `actors[0]` (`0x2ff01a0`):**
   - `DSHiggsGameActorUnit::vt[+0x90]` (`0x2ff01a0`) checks `cmp DWORD PTR [rcx+0x50], 0` at `0x2ff01a6`. Whenever the
     unit already holds at least one body, it skips directly to the generic unit update `0x22f9300` (`0x2ff0255`).
   - When `unit+0x50 == 0` and `0x22f7b20(unit)` (count of live actors) is nonzero (`0x2ff01bd..0x2ff01c4`), `0x2ff01e5`
     computes `sub ecx, ecx` (index 0) and unconditionally loads `r14 = actors[0]` (`0x2ff01ea`), creates one body via
     `unit->vt[+0xc0]` (`0x22f71e0`), and attaches it to `actors[0]` via `0x22f6e90` (`0x2ff022f`).
   - Side effect when `actors[0]` is not live while `actors[1]` is live: `0x22f7b20` returns 1, `0x2ff01a0` still creates
     a body and passes dead `actors[0]` to `0x22f6e90` (which checks `actor+0x20 == 0` at `0x22f6e96` and returns without
     attaching), leaving an unlinked body in `unit+0x58`.
2. **Per-actor realization only reuses bodies (`0x2ff0010`):**
   - `DSHiggsGameActor::vt[+0xe0]` (`0x2ff0010`) at `0x2ff0136..0x2ff017a` only calls `unit->vt[+0xc8]` (`0x22f79d0`,
     reuse from `unit+0x58`), never `unit->vt[+0xc0]` (`0x22f71e0`, fresh creation).
   - Because Higgs's body components fault on every reuse (`0x2fd8a6b`, `0x2fd62e9`), `mod/bodypool.h` destroys every free
     body on tick. Consequently, actors `1..N-1` in a single unit never receive a body from the game.
   - Manually calling `unit->vt[+0xc0]` (`0x22f71e0`) + `0x22f6e90` from the mod for actors `1..N-1` would only cover
     initial spawn: if any actor later drops LOD (`0x2ff012c` -> `0x22f6ec0` -> `0x2fc7ff0`), `bodypool::clear` destroys
     its body, `unit+0x50` remains `N-1 > 0`, and `0x2ff01a0` will not recreate a body when that actor comes back in
     range; leaving the body in the pool causes `0x2ff0172` to reuse it and fault.
3. **Unit helper `DSHiggsGameActorUnit::vt[+0x70]` (`0x2fb91c0`) also inspects only `actors[0]`:** at
   `0x2fb91d9..0x2fb92a6`, it loads `actors[0]` with no loop over `unit+0x40` and checks its `DSHiggsAiActionComponent`
   (`0x4cac0d0`) entries at `+0xc88/+0xc90`.

## One unit per Higgs

**Binary-proven.**

The actor manager supports multiple `DSHiggsGameActorUnit` instances, one per Higgs (`MaxInstanceCount = 1`), using the
same private-resource clone pattern that `mod/muleat.cpp` already uses for `DSMuleGameActorUnitResource`.

### `DSHiggsGameActorUnitResource` layout and construction

- Reflected type: `0x4cac490` (`DSHiggsGameActorUnitResource`), size `0x58`, constructor `0x2faa840`, destructor
  `0x2646eb0`, vtable `0x3e2b9d8`.
- `0x2faa840` calls base constructor `0x2dbfff0` -> `0x22f6030` (`GameActorUnitResource`, `0x4af0e20`, size `0x58`) and
  sets the vtable to `0x3e2b9d8`. It adds **no subclass fields**.
- Fields initialized by `0x22f6030` (names from attribute table `0x4af05d0`):

| Offset | Size | Field | Value for a private 1-Higgs clone |
|---|---|---|---|
| `+0x08` | 16 | `ObjectUUID` | Fresh unique UUID per unit |
| `+0x18` | 4 | Refcount | Held via `addRef` until unlisted |
| `+0x20` | 4 | `MaxInstanceCount` | `1` |
| `+0x24` | 4 | `MaxEntityCount` | `1` |
| `+0x28` | 4 | `MaxImpostorCount` | Copied from template resource |
| `+0x2c` | 4 | `InitialCreateEntityCount` | Copied from template resource |
| `+0x30` | 1 | `IsDefaultUnit` | `0` (prevents `0x22fa0f0`'s default-unit scan from matching private clones) |
| `+0x38` | 8 | `DefaultSpecificData` | Heap `StreamingRef` handle allocated by `0x22f6030`; linked and requested (`level 8`) to Higgs's loaded body data, never `memcpy`'d |
| `+0x40` | 16 | `OriginalUUID` | Fresh unique UUID (same as `+0x08`) so `0x22fac00` lookup by `OriginalUUID` is unambiguous |

### Actor manager support for multiple Higgs units

- **Listing (`0x22facd0`):** for each `GameActorUnitResource` (`0x4af0e20`), `0x22fad90..0x22fadc5` scans `M+0x448` for
  units of the same class (`DSHiggsGameActorUnit`, `0x4cac3d0`). It skips the resource only when an existing unit already
  points to the exact same resource address (`cmp rax, r15` at `0x22fadb3`). Otherwise it sets
  `first = max(existing.first + existing.R->MaxInstanceCount)`, rejects if `first + R->MaxInstanceCount > 0x2000`
  (`0x22fade2..0x22fadee`), creates the unit (`0x22f73e0` -> `0x2faa570`), stores `unit+0x30 = first` (`0x22fae05`), calls
  `unit->vt[+0x48]` (`0x2facef0`), and inserts the unit into `M+0x448`.
- **Actor IDs:** `DSHiggsGameActorUnit::vt[+0x40]` (`0x2fbeb30`) builds `(20 << 13) | (index & 0x1fff)`. With pool 1 per
  unit, unit `k` gets `id = 0x28000 + first_k`.
- **Lookup and release (`0x22fa980`, `0x22fbd10` -> `0x22f8df0`):** both scan `M+0x448` matching class (`id >> 13 == 20`)
  and index range `[unit+0x30, unit+0x30 + unit+0x40)` (`0x22fa9dc..0x22fa9fa`, `0x22f8e0e..0x22f8e30`). Each unit's
  actor resolves and releases independently.
- **Unlisting (`0x22fb000`):** scans `M+0x448` matching by resource pointer (`cmp QWORD PTR [rax+0x80], r8` at
  `0x22fb1c3`), calls `unit->vt[+0x50]` (`0x264dbf0`), deletes the unit, and removes it from `M+0x448` without touching
  other Higgs units.
- **Fresh bodies in every unit:** each unit `k` has `actors[0]` as its only actor and its own body pool `unit_k+0x58`.
  `0x2ff01a0` therefore takes the game's native first-body path (`0x22f71e0` + `0x22f6e90`) for every Higgs. If a Higgs
  drops LOD and `bodypool::clear` destroys its returned body, `unit_k+0x50` returns to `0`, so `0x2ff01a0` creates a
  fresh body again without ever entering the faulting reuse path (`0x22f79d0`). Likewise `DSHiggsGameActorUnit::vt[+0x70]`
  (`0x2fb91c0`) operates on each unit's own `actors[0]`.

## Shared and global state audit

A scan of `.text` across `0x2fa9000..0x3010000` (Higgs and Cliff code range) for BSS global references
(`0x7b00000..0x7e9e000`), plus inspection of `DSHiggsGameActorUnit`, `DSHiggsGameActor`, and
`DSAIHTNPlannerDaemonHiggsCallTerm`, established the following:

| Global / object | What uses it | Multi-Higgs behaviour (binary) |
|---|---|---|
| `S = *(image+0x7bf29b8)` | `0x2fc29ec` (`0x2b914b0`), `0x2fb9ce3` (`0x2b974d0`), stamina read `0x2fc289c` | Safe for N actors once every live `kind = 6` actor has a unique `u32 actor+0xc` (`setup+0`) and unique locator UUIDs. |
| `*(image+0x7bf9a48)` | `0x2fc29b8` (`0x2e3e130`), `0x2fb9cf6` (`0x2e41c20`) | Locked pointer array at `+0x10`: appends `&actor+0x155` on init and removes that exact pointer on release. Supports N actors. |
| `*(image+0x7bf09d8)+0x7b0` | `0x2fc2a1b` (`0x2afa9c0`) | Read-only copy of `0x210` bytes into `actor+0x190`. Safe for N actors. |
| `image+0x7bff310` | `0x2ff002c` (read), `0x2ff1630` (write), `0x2ff6600` (clear) | Shared initial-phase byte, read only when `actor+0x154 == 3`. Bypassed when the mod sets `actor+0x154` (0 or 1) per actor. |
| `*(image+0x7bf6e88)+8` bit 6 | `0x2ff0081` | Read-only gate for pending phase `+0x188`; bypassed when `+0x188 = 3`. |
| `image+0x7bff318` | `0x2fcbcef`, `0x2fd3ac9`, `0x2fb533f`, `0x2ff6370..0x2ff6670` | **Not Higgs:** RTTI of `0x3e2ce08` is `DSCliffTarManager` (`0x4cae170`), Cliff's tar singleton. |
| `DSHiggsGameActorUnit` ctor/dtor (`0x2faa570` / `0x2faa5b0`) | `0x22f73e0` / `0x22fb1fe` | Writes no global singleton; only installs vtables `0x3e2b878` and `0x3e2b9c8`. |
| `DSAIHTNPlannerDaemonHiggsCallTerm` (`0x4c8f970`) | 12 handlers (`0x2ec4fc0..0x2edfd40`) | 11 handlers operate on the planner's own entity/actor (`DSHiggsAiActionComponent` on `self`, including `0x2ede8a0` reading `comp+0xc80`, or `0x22fa980` on `entity+0x314`); `0x2edb320` reads global cutscene/sequence state (`*(0x7be6318)+0x44c`, `0x324b580`, `*(0x7bf83c0)`), read-only. |
| `DSHiggsGameActor` fields | `0x2fc2610`, `0x2ff0010` | Phase (`+0x154`), pending phase (`+0x188`), lives/stamina (`+0x158..+0x16c`), config (`+0x180`), teleport candidates (`+0x130/+0x138`), and stage marks (`+0x140/+0x148`) are all per-actor. |

## Safe path to N Higgs (plan)

**Plan (not built, not run live).**

1. **Unique `setup+0` (`actor+0xc`) per spawned actor:**
   - Replace the hardcoded `0x68696767` in `mod/spawners.cpp` (`nativeHiggs`, `a.insert`) with a per-actor 32-bit hash
     (for example, derived from the actor id and a monotonic counter, non-zero) and verify before calling `0x2dcff20`
     that the chosen `u32` is not already present in `S+0x38` (and that `((id & 0x1fe000) << 19) | serial` is not in
     `S+0x68`).
   - Do the same in `mod/humanload.cpp` for Cliff (`0x636c6966`) and WW1 machines (`0x77773121`) so Cliff and Higgs
     cannot collide in `S+0x38` either.
   - No manual locator-set registration is needed: `0x2fc29ec` calls `0x2b914b0` natively and populates `S+0x38`, `S+0x48`,
     `S+0x58`, `S+0x68`, and `S+0x78` cleanly once `actor+0xc` is unique. Keep `bodypool::releasable` as the release
     guard.
2. **One private `DSHiggsGameActorUnit` (pool 1) per Higgs:**
   - Keep the streamed scene and beach area files loaded once via `humanload higgs` to supply the template
     `DSHiggsGameActorUnitResource`, `DSHiggsConfig`, body data, and weapon parameters (`0x3c`, `0x4e`, `0x0`).
   - Instead of listing the template resource with `pool N`, construct one cloned `DSHiggsGameActorUnitResource` per
     Higgs via type factory `0x19f4830(image+0x4cac490)` (constructor `0x2faa840`), with unique `ObjectUUID` (`+0x8`)
     and `OriginalUUID` (`+0x40`), `MaxInstanceCount = 1`, `MaxEntityCount = 1`, `IsDefaultUnit = 0`, copied `+0x28` /
     `+0x2c`, and its own `StreamingRef` (`+0x38`) linked and requested against Higgs's body data (matching
     `mod/muleat.cpp`).
   - List the clone with `0x22facd0` (checking that `max(first + pool) + 1 <= 0x2000`), wait for its body stream to
     report loaded, run `bodypool::clear` on that unit, create a fresh `DSHiggsGameActorLocator` with unique UUIDs, and
     insert into that unit's sole slot `actors[0]` with the unique `setup+0`.
3. **Clean teardown per Higgs:**
   - Verify `bodypool::releasable(s, actor)` is empty, release the actor with `0x22fbd10`, verify lookup gone / `live == 0`
     / `body == 0`, clear and release its locator, then unlist its private unit via `0x22fb000` (which calls
     `unit->vt[+0x50]` -> `0x22f7490` to destroy its body pool) and release the cloned resource's refcount (and unlink its
     body `StreamingRef`).
   - Update `higgsPool`, `HiggsState::owned`, `humanload`, `spawnkinds.h`, and `bossstate.cpp` to track per-instance
     units rather than assuming one `DSHiggsGameActorUnit`.
4. **Prevent ID-range exhaustion across repeated spawns:**
   - `0x22facd0` assigns `first = max(existing.first + existing.pool)` and does not backfill gaps below a higher still-listed
     unit. If Higgs #1 (`first = 0`) is released and unlisted while Higgs #2 (`first = 1`) stays alive, Higgs #3 gets
     `first = 2`, monotonically consuming the `0x2000` (8192) index space until all Higgs units are unlisted together.
   - Either reuse a small pool of idle 1-actor Higgs units (after `bodypool::clear` destroys any returned body so
     `unit+0x50 == 0`) or enforce the existing `end + 1 <= 0x2000` guard and unlist when idle.

## What the mod does

**Built 2026-11-26, not run live.** Game-free tests: `mod/higgs_test.cpp`, `mod/bodypool_test.cpp`,
`mod/humanload_test.cpp`, `mod/spawnreg_test.cpp`, each protection with a mutant.

- **Its own `setup+0`.** `bodypool::allocateSerial` picks a non-zero serial absent from `S+0x38` whose
  `((id & 0x1fe000) << 19) | serial` is absent from `S+0x68`; the native insertion checks it again
  (`bodypool::serialAvailable`) and refuses when it is taken or the set is unreadable. `higgsat`, `cliffat` and
  `humanat` (WW1 machines) all use it; the insertion is verified by reading `actor+0xc` back.
- **A private unit per Higgs.** `higgsat` clones `DSHiggsGameActorUnitResource` (type factory `0x19f4830`, constructor
  `0x2faa840` pinned in the type's `+0x20`, destructor `0x2646eb0` in `+0x28`): `MaxInstanceCount` and `MaxEntityCount`
  1, `IsDefaultUnit` 0, `+0x28`/`+0x2c` copied, `ObjectUUID` = `OriginalUUID` = `higgsunt` and the object's own address,
  its body `StreamingRef` linked and requested (level 8) to the loaded body data. The clone is checked (pool 1, not
  default, unique UUID, own loaded body stream), listed with `0x22facd0` (refused when the class's ids would pass
  `0x2000`), and his body pool cleared before the insertion. `humanload higgs pool N` keeps the file's unit at its own
  pool (it only holds his data loaded). A single unit of pool > 1 is refused.
- **Release.** The actor is released as before (`bodypool::releasable` first), his locator given back, then his unit
  goes: its body pool must be empty (a body still on the pending list `+0x68` is waited for, because whether the unit's
  teardown handles a pending body is not known; a free one is destroyed through `vt[+0xd8]`), the unit is unlisted with
  `0x22fb000` and checked gone, and the clone's reference is released. Until then the Higgs stays owned (not alive);
  `higgsUnitSweep` (every second, with the fall guard) finishes it, so a registry release completes once the body is
  given back (it waits up to 60 s).
- **Limit 64.** Each Higgs body takes 3 of the game's 288 weapon slots (`DSHiggsWeaponComponent`, constructor
  `0x2fb49d0`, vtable `0x3e2bb08`, `vt[+0x58]` `0x1921ef0` returns 3), so at most 88 with nothing else armed and 24
  slots kept; the registry waits while the slots are short. Each Higgs adds one unit to the actor manager's list, which
  the mod reads up to 256 units. 64 is the boss tier's ceiling. More than one Higgs at once is placed only for the lab's
  `spawn` (owner `lab`) until a live run proves it; a job's or Strandbox's placement stays at one.
- **Not handled.** A world change forgets owned Higgs as before; the clones of the old world keep the mod's reference
  (not released).

## Risks

- **ID-space fragmentation (`0x2000` cap):** repeated interleaved spawn/release of single-actor units without unlisting
  all Higgs units advances `first` monotonically in `0x22facd0`. At 8192 slots this is slow to hit, but long sessions
  that keep one Higgs alive while churning others would eventually exhaust the range unless idle 1-actor units are
  reused.
- **Uninspected component internals:** `DSHiggsAiActionComponent` (`0xce0`), `DSHiggsWeaponComponent` (`0x290`),
  `DSHiggsDamageComponent` (`0x5e0`), `DSHiggsMovementComponent` (`0xb30`), `DSHiggsEffectComponent` (`0x1a0`),
  `DSHiggsFacialRigManagerComponent` (`0x70`), and `DSHiggsVoiceControlComponent` (`0x118`) were checked via the BSS
  global scan over `0x2fa9000..0x3010000`, not disassembled function-by-function. Any shared state inside generic engine
  managers they call (`0x7bf9a30` AI/knowledge, `0x7be7980`, `0x7bfd960` audio/voice, `0x7c0afd8` events, weapon
  system slots) could still serialize or interfere when two Higgs fight at once.
- **Weapon and entity budgets:** each Higgs body equips `0x3c` (HiggsAssaultRifle), `0x4e` (HiggsKnife), and `0x0`
  through `DSHiggsWeaponComponent` (`0x2fcf7e0`). Whether the weapon system imposes a low slot ceiling per Higgs body
  (similar to the MULE weapon-slot cap in `mod/muleat.h`) is unknown.
- **Shared battle ring and AI contention:** if two Higgs share overlapping teleport rings (`actor+0x130/+0x140`) or
  target the same porter simultaneously, teleport overlap, voice-line contention (`DsHiggsIsSpeaking1`), or cutscene
  trigger conflicts (phase-2/finish transitions, currently gated out by `higgsat` allowing only phases 0 and 1) may
  occur.
- **Single-boss HUD and story-boss reader:** `DSUIHiggsFightGaugeHUDLogic` (`0x4cef2f0`) and the mod's own
  `mod/bossstate.cpp` assume a single Higgs; N Higgs require multi-actor handling in the mod's reader and any co-op sync.
- **Cloned `StreamingRef` lifetime:** as in `mod/muleat.cpp`, unlinking or freeing a cloned unit resource's `StreamingRef`
  (`+0x38`) before `0x22fb000` finishes tearing down the unit and its bodies would leave dangling references; the unit
  must always be unlisted and verified gone before the clone is released.

## Unknowns

- **Live multi-unit Higgs behaviour:** whether two cloned `DSHiggsGameActorUnit` instances (pool 1 each, distinct
  `setup+0` and locator UUIDs) both realize bodies, fight, take damage, survive LOD drop/re-entry, and release/unlist
  without faulting has not been tested in the game.
- **Per-body resource caps:** how many Higgs bodies the weapon system, audio/voice system (`0x7bfd960`), and entity/AI
  managers tolerate at once before refusing or faulting.
- **Music and HUD side effects:** whether `DSUIHiggsFightGaugeHUDLogic` or `DSSdMusicHiggs*` hooks react unexpectedly
  when two `DSHiggsGameActor` instances exist in the open world outside mission 20615.
- **Full component audit:** whether any helper inside `DSHiggsEffectComponent`, `DSHiggsVoiceControlComponent`,
  `DSHiggsDamageComponent`, `DSHiggsMovementComponent`, or `DSHiggsWeaponComponent` stores a single-instance pointer in
  a manager outside `0x7b00000..0x7e9e000` (for example on the player entity or a scene/world manager).
- **Exact `0x3006e1d` actor class:** the third `kind = 6` caller of `0x2b914b0` (`role = 0xe`) was not identified by
  class name; avoiding `S+0x38` collisions by checking `S+0x38` before insertion covers it regardless of class.
