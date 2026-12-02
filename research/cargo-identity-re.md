# Cargo identity in Death Stranding Director's Cut

Engineering reference for contributors to OpenStrand. It answers the game-side questions H1 to H9 in
[case-ledger.md](../docs/design/case-ledger.md) for build 13300582. Static only: no game was started, nothing was
called. All addresses are RVAs in `ds.exe`. Confidence is stated per hypothesis.

## Method

- Static reading of build 13300582: executable disassembly, decompiled C, and the game's RTTI descriptors (members,
  enums, exports).
- The record layout is not reflected (see "Atlas gaps"), so every offset below comes from the code that reads or
  writes it, cross-checked between the save writer, the save reader and the spawn path.

## Corrections to earlier notes

| Earlier note | Correction | Evidence |
|---|---|---|
| The manager holds 511 records at `+20` | It holds `0x1e98` (7832) records at `+20`, stride `0x240` | Save loop `2cce980`, load loop `2c9b1d0` |
| `+80`/`+90` are holder carrier type/carrier | `+80` is a cached carrier type, `+90` is the holder **slot**, and the carrier is `slot+0x28` | `2c2b530` at `2c2b63c..2c2b649`; `2c95530` kind 2 |
| Cargo "kind" `+20` is `EDSBaggage2Category` | The reflected category is at record `+0x104`; `+0x20` is a separate state byte | Fill `2c8466f` writes `+0x104` from creation `+0x4c` |
| `+84`/`+f8` are a persistent cargo id | `+84` is the holder carrier's id; `+f8` is set at spawn and wiped on load | `2c2b643`; save writer `2ca7140`; reader `2c993f0` |

## The DSBaggage2 record

`DSBaggage2` is a runtime object (0x240 bytes) in the manager array at `manager+0x20`. "Saved" means the field is
in the cargo save section (writer `2ca7140`, reader `2c993f0`).

| Offset | Type | Meaning | Saved |
|---|---|---|---|
| `+0x18` | u64 | Record handle, unique among in-use records and pending creations | raw 8 bytes |
| `+0x20` | u8 | State byte (live: 7 ordinary, 5 story cargo, 0 gear); name unknown | yes |
| `+0x21` | u8 | Location: 0 free, 1 world, 2 on a carrier, 8 accepted by the queue (meaning unknown), 10 deleting | yes |
| `+0x28` | ptr | `DSGameBaggageListItem` | derived from item hash |
| `+0x30` | f32 | Case durability | yes |
| `+0x34` | f32 | Contents durability | yes |
| `+0x38` | f64x3 | Position (carry frame while carried) | yes |
| `+0x80` | u8 | Carrier type (`EDSBaggage2CarrierType`), 0 when not on a carrier | yes |
| `+0x84` | u32 | Carrier id (`slot->carrier->+0x38`), `0x1fffff` = none | yes, masked to 21 bits |
| `+0x88` | u32 | Carrier-related id (writer/reader agree; writer not pinned) | yes |
| `+0x90` | ptr | Holder slot; `slot+0` carrier type, `slot+1` slot type, `slot+0x28` carrier | reconstructed on load |
| `+0x98` | u8 | Used with `+0xa8`-class carrier data in the area-change code | yes |
| `+0xb0` | u64 | Mission id (0 = none) | yes |
| `+0xc8` | u32 | Item hash | yes |
| `+0x100` | f32 | Amount ("Resins (40)") | yes |
| `+0x104` | u8 | `EDSBaggage2Category` | yes |
| `+0x204`, `+0x208` | u32 | State flag bits | packed |

Two record-level lists matter for identity: the handle allocator `2c4dde0` and the index at `+0xd4`, which the loader
recomputes from the array position.

## H1: Stable identity

**Verdict: confirmed for `+0x18`; refuted for `+0x84` and `+0xf8`.** A record's `+0x18` is a 64-bit handle, unique
among in-use records and pending creations, and it survives save/load. `+0x84` is the holder carrier's id and
`+0xf8` is a spawn-time value that is not serialized. `0x1fffff` is the "none" sentinel for both.

| Field | Writer(s) | Value | Saved | Read by |
|---|---|---|---|---|
| `+0x18` | `2c4dde0` (allocator, called by `2c470e0`), fill `2c843a0`, reset `2ca4710`, loader `2c993f0` | Unique handle; 0 on a free record | raw 8 bytes (`2ca7163`, `2c9941d`) | `2c4dde0` collision scan, save |
| `+0x84` | ctor `2c200e0`, reset `2ca4710`, loader `2c993f0`, add-to-carrier `2c2b530`, area change `2c96d30` | Carrier id; `0x1fffff` = none | 21-bit varint (`2ca72eb`) | writer/reader, area change, carrier lookup |
| `+0xf8` | ctor `2c200e0`, reset `2ca4710`, spawn fill `2c843a0`, copy `2c910f0` | Spawn value from creation `+0x98`; `0x1fffff` = none | no (`2ca7140` omits it) | reader forces `0x1fffff` at `2c99788`/`2c997c0` |

Decisive evidence:

- `2c200e0` (`DSBaggage2::ctor_impl`) writes `+0x84 = 0x1fffff` from `DAT_144af1150` (`2c20163`) and
  `+0xf8 = 0x1fffff` (`2c20201`).
- `2c2b530` (add a record to a carrier slot) at `2c2b63c` writes `+0x80` from `slot+0`, at `2c2b643` writes `+0x84`
  from `slot->carrier->+0x38`, at `2c2b649` writes `+0x90 = slot`, and at `2c2b680` sets `+0x21 = 2`. It never writes
  `+0xf8` or `+0x18`.
- The save writer `2ca7140` writes `+0x18` (8 raw bytes, `2ca7163`) and `+0x84` (varint, `2ca72eb`), and does not
  write `+0xf8`.
- The save reader `2c993f0` reads `+0x18` (8 raw bytes, `2c9941d`), reads `+0x84` and masks it with `0x1fffff`
  (`2c994d4`), and sets `+0xf8 = 0x1fffff` unconditionally (`2c99788`, `2c997c0`).
- `2c4dde0` allocates `+0x18`: with 0 wanted it picks the counter at `manager+0x46d1d0` and scans every in-use record
  and pending creation, incrementing on a collision. Handles stay unique even after a load.
- `2c96d30` (area change) compares `+0x84` with carrier ids at `manager+0x46d288` and can rewrite it to `0x1fffff`.
  The reader/writer mask `0x1fe000` on `+0x84` matches the carrier-id unit bits; `GetAllBaggages` applies the same
  mask to its carrier-id argument, not to a record field.

Answers:

- Identity across a case's life: `+0x18`. Identity across save/load: `+0x18` again, because it is saved raw and
  restored. It is unique only inside one save; handle values can repeat in another player's save.
- Is `0x1fffff` "none"? Yes: it is the constructor and reset default, the reader's forced `+0xf8` value, and the value
  compared before treating `+0x84`/`+0xf8` as absent.
- Would a mod-written `+0x84` survive save/load? Only while the case is off a carrier. The writer serializes it and the
  reader restores the low 21 bits. The game overwrites it on every carrier add (`2c2b530`) and in the area-change code
  (`2c96d30`). A bogus id is harmless to the save writer: it only looks up the GameActor table when bits 13..20 are
  `0x2000`, and a missing actor yields `0xffffffff`.
- A mod-written `+0xf8` does not survive a load.
- Other ids: `+0xd4` is the array index (regenerated at load), `+0x88` is a saved 32-bit carrier-related id, `+0xd0`
  is a saved 32-bit word. No generation counter was found.

Confidence: high for `+0x18`, `+0x84`, `+0xf8` and `0x1fffff`; medium for the meaning of `+0x88` and `+0xd0`.

## H2: Index stability

**Verdict: confirmed. A record's array index (`+0xd4`) is stable for its life. Delete, load and area change do not
compact or reorder the array. Create takes the lowest free slot.**

| Event | What happens to indices | Evidence |
|---|---|---|
| Load | Record `i` is read into slot `i`; `+0xd4 = i` | `2c9b1d0` loop over `0x1e98`, copy into `manager+0x20+i*0x240`, `*piVar20 = iVar24` |
| Create | First record with `+0x21 == 0`, scanning from index 0 | `2c843a0` (`while (pbVar36[0x21] != 0) ... += 0x240`) |
| Delete | Record goes to location 10, then `2ca4710` sets location 0; the 0x240 array is not shifted | `2c93f10` sets `+0x21 = 10` and appends to `manager+0x46d200`; `2c948e0` calls `2ca4710`; it compacts only the 0x10-byte delete-list entries |
| Area change | Records move location and lists; no array memmove | `2c96d30`, `2c43c00` |

A record that is deleted and its slot reused by a new case gets the same index; the index is therefore stable only
while the record is in use. The queue masks a record index with `0x1fff`; capacity `0x1e98` (7832) is below that, so
every slot is addressable. The save writes every slot, including free ones, so load preserves the index of every
record.

Confidence: high.

## H3: Condition

**Verdict: confirmed. Case and contents condition are two `f32` fields, `+0x30` and `+0x34`. CreateBaggage uses the
list item's defaults; a later write can set both, and both are saved.**

| Field | Default source | Notable writer |
|---|---|---|
| `+0x30` case durability | creation `+0x110` if nonzero, else list item `InitialDurabilityOfCase` (`+0x60`) | damage handler `2c2c1c0` at `2c2d543` |
| `+0x34` contents durability | creation `+0x114` if >= 0, else `InitialDurabilityOfContents` (`+0x5c`) | damage handler `2c2c1c0` at `2c2dab2` |

Decisive evidence:

- Fill `2c843a0` at `2c847fb..2c8483a`: `+0x30` comes from creation `+0x110` or item `+0x60`; `+0x34` from creation
  `+0x114` or item `+0x5c`. The list item fields are `DurabilityOfCase +0x58`, `DurabilityOfContents +0x54`,
  `InitialDurabilityOfCase +0x60`, `InitialDurabilityOfContents +0x5c` (RTTI).
- Damage path: `DSBaggage2Entity::OnMsgDamage` `2c6d8c0` calls `2c4d390(record, msg+0x20, entity)`; `2c4d390` calls
  `2c2e990`, which fills a kind-0 request and calls the handler `2c2c1c0`. `2c2c1c0` reads and writes both fields.
- The writer `2ca7140` writes `+0x30` and `+0x34` (4 bytes each) and the reader `2c993f0` restores them.

`CreateBaggage` cannot set condition through its arguments: its queue kind 4 leaves creation `+0x110` and `+0x114`
zero, so the case gets the item's default case durability and contents durability 0. A caller that builds a creation
record (as the order system does) can set `+0x110`/`+0x114`. A direct write to record `+0x30`/`+0x34` is the simplest
route for a mod and it survives save/load.

Confidence: high for the fields and save; medium for the exact value of the contents-durability default in the
`CreateBaggage` path (a live read is listed).

## H4: Veto a pick-up

**Verdict: the move from location 1 to 2 is confirmed; a per-record veto is unknown statically. No record field is
read by the add path. The only per-record refusal is slot capacity. The interaction prompt is gated in the use-location
layer, per component/resource, not per record.**

| Step | Function | What it checks |
|---|---|---|
| Slot lookup and add | `2c7dbd0(carrier, slot type, record, ...)` -> `2c7e9b0` -> `2c7e280` -> `2c2b530` | finds the slot by type; `2c7e280` runs the fit test; `2c2b530` sets `+0x80`/`+0x84`/`+0x90` and `+0x21 = 2` |
| Fit test | `2cd22c0` (under lock `7bf49e8`) -> `2cd2390` | null slot, slot type `0x10..0x12`/`0x14`, slot `+0x75` bits, capacity |
| Prompt | `UseLocationComponent::MsgGetUsability` `0x2353110` | resource `+0x38` condition array, each condition's vfunc `+0x68`; component `+0xb0` = already used |

Decisive evidence:

- `2c2b530` at `2c2b674..2c2b680` sets `+0x21 = 2` when the current location is neither 0 nor 10. It reads no
  lock/allow flag. The transition to carried is a consequence of adding the record to a carrier slot.
- `2c7dbd0` is the game's own carrier add (over 30 callers; the exports use the queue kind 1 path, which does the same
  fit test and then `2c50150`/`2c7dbd0`).
- The prompt path is a `UseLocationComponent` (`0x3d041c0` vtable, `MsgGetUsability` `0x2353110`). Its usability is
  the resource's `UseLocationConditions`; `UseLocationComponentResource+0x21` is `DisableAfterUse` and component
  `+0xb0` is the used flag. A per-record flag is not part of this test.
- The cargo record's `+0x204`/`+0x208` flags are not read as a veto by `2c2b530` or the fit test, so writing them is
  not a veto.

Practical veto for the ledger: disable or remove the cargo entity's interaction component
(`Entity_ExportedRemove` `0x23618c0`) or hide/sleep the entity, and re-enable it when the lease is free. Both are
per entity. Whether a cargo entity has a `UseLocationComponent` in the first place is not readable statically (the
component list is resource data); the live check below settles it.

Confidence: high for the 1-to-2 function and the capacity gate; low for any record-level veto (none found);
unknown for the exact interaction component of a cargo entity.

## H4b: Vetoing one case's pick-up (static)

**Verdict: H4's component veto does not apply to cargo.** A `DSBaggage2Entity` has **no `UseLocationComponent` and no
`PickUpComponent`**. The game selects nearby cases with record-level cargo scans, not with a component on the case.
The cheapest switch that removes one record from those scans is **bit 31 (`0x80000000`) of `DSBaggage2+0x204`**, the
manager's own "scheduled for removal" bit, which every candidate scan tests with a signed compare. It is not a lease
bit: the same bit drives delayed deletion, so a live check must prove the case is not freed.

### V1: components, and where the pick-up starts

Prior live read (build 13300582, 2026-11-03; three sampled `DSBaggage2Entity`, identical sets; count at `entity+0x90`,
array at `entity+0x98`, the layout `kit/comps.py` reads):

| # | Component | Type RVA |
|---|---|---|
| 1 | `DSInteractionComponent` | `0x4bab6b0` |
| 2 | `DSAntiGravityComponent` | `0x4c46490` |
| 3 | `StencilBufferComponent` | `0x4b3ac20` |
| 4 | `SoundComponent` | `0x4afdac0` |
| 5 | `ArtPartsData` | `0x4adfe00` |
| 6 | `ExternalAnimationComponent` | `0x4b39570` |
| 7 | `SkinnedModel` | `0x4b132c0` |
| 8 | `PhysicsMover` | `0x4b19710` |

None of these is `UseLocationComponent` (`0x4afe350`, vtable `0x3d041c0`) or `PickUpComponentBase` /
`PickUpComponent` (`0x4ed3850` / `0x4ede670`). `DSInteractionComponent` is environment interaction: its resource
`DSInteractionComponentResource` (`0x4bab5f0`) has `Targets: EnvironmentInteractionTargets +0x20`, and it has no
`MsgGetUsability`, `MsgGetUseLocations` or `MsgUse` handler (its RTTI handler list is empty; vtable `0x3d5f238`
slots 8/9 are `stub_ret`). The class H4 saw the prompt on has those handlers (`MsgGetUsability` `0x2353110`,
`MsgGetUseLocations` `0x2353370`, `MsgUse` `0x2359b40`), but it is not on a cargo entity. The component list is
resource data, so this was settled by the live component dump, not by reading the exe.

The pick-up is record-level:

| Step | Function | What it does |
|---|---|---|
| Candidate scan (position/radius/filter) | `2ca8850` | appends records from manager list `+0x44d630` (count `+0x44d620`), list `+0x44de80` (count `+0x44de70`) and an aux list `+0x45d348` (count `+0x45d340`), by location, `+0x204`/`+0x208` bits and a filter mask |
| Candidate scan (collision trigger) | `2c55280` | appends records whose contact-trigger set contains the trigger entity (`param_3+0x30`) |
| Gatherer used by UI/gameplay | `283c9b0` | calls `2ca8850` at `0x283cb9a` and `2c55280` at `0x283cbea`, returns a list of records near a position/trigger |
| Script exports of the same scans | `2cd15d0 -> 2cd7ae0` (`GetBaggagesInRange`), `2cd15c0 -> 2cd7970` (`GetBaggagesInCollisionTrigger`), `2cd15e0 -> 2cd7c80` (`GetBaggagesInTerminalArea`) | the script/node-graph route to the candidate list |
| Move to carried | `2c7dbd0(carrier, slot type, record, ...)` -> `2c2b530` | sets `+0x80`/`+0x84`/`+0x90` and `+0x21 = 2` |
| Player-side landing | `DSPlayerAKukanInventoryComponent::OnMsgEntityUpdate` impl `272a070` (handler `0x27596f0`) | runs the fit test `2cd21d0` (lock wrapper around `2cd22c0`) per slot, then calls `2c7dbd0` at `0x272a4e8` |

`283c9b0`'s callers are the UI/menu state machine `3157e00` (calls at `0x31587af`, `0x3158b8c`), `31412f0`, the UI
helper `329c8b0` and `33d0b20`, and the gameplay update `284b3d0`. The E-key press itself could not be pinned to a
code function: the prompt is registered through script/symbol exports (`DSPlayerSystem_sExportedRegisterActionIconInfo`
`0x26e6fb0`) and the cargo exports are exposed to node graphs, so the input dispatch is likely scripted. What is
provable is that the candidate test is the record scan above, not a component on the case.

### V2: candidate switches

| Candidate | What to write / call | Read on the candidate path (decisive) | Reverted by the game? | Side effects |
|---|---|---|---|---|
| **Record `+0x204` bit 31** | `*(u32*)(rec+0x204) |= 0x80000000` (manager `image+0x7bf4968`, record `manager+0x20+index*0x240`) | `2ca8850` at `0x2ca89e8`, `0x2ca8b38`, `0x2ca8c8d`: `mov r8d,[rec+0x204]; test r8d,r8d; js skip`; `2c55280` at `0x2c5537b`, `0x2c5548c`, `0x2c555b7`: `cmp [rec+0x204],0; jl skip` | Not by any per-frame pass. The game uses it itself: `2c2f5d0`/`2c5f6a0` set it and enqueue a delayed delete (`manager+0x46dc70` -> `2c888c0` -> `2ca00d0`); area/stream `2c96390` (inside `2cb7f10`) frees a non-mission tombstone via `2ca4710` at `0x2c97274`, and only clears it for mission cargo (`+0xb0 != 0`) at `0x2c97181`. Saved: writer `2ca7140` packs it as save flag `0x10000`, reader `2c993f0` restores it with `(packed & 0xffff0000) << 0xf`. | `2c5f6a0` early-returns on a record already negative, so a later legitimate removal can be skipped; the area/stream pass may free the case on area change/load. Does **not** block a direct `2c7dbd0` add by index. |
| **Record `+0x21 = 9`** | write `rec+0x21 = 9` | both scans accept locations 1..8 and >10 only (`0x2ca89db..`, `0x2c55376..`); 9 and 10 are skipped | area/stream also skips 9 (`(loc-1)<8 or 10<loc`), so it does not free it there | location 9 is undocumented; the cargo entity update only treats 2 as carried, so the record is in limbo; saved; cleanup/UI behaviour unknown. |
| **Entity sleep** | `Entity_ExportedSetSleeping` `0x2361e20` (entity `+0x88` bit 8, calls vfunc `+0xa0`/`+0xa8`) | the scans above never read entity state; they iterate records | no | stops entity update/physics; does not remove the record from the scans, so it is not a veto for this path (and may violate "physical"). |
| **Entity invisible** | `Entity_ExportedSetVisible` `0x2361e90 -> 0x235f640` (entity `+0x88` bit 1) | same: record scans ignore it | no | hides the case, which violates "stays visible". |
| **Component remove / used flag `+0xb0`** | `Entity_ExportedRemove` `0x23618c0` on a use-location component; or write `+0xb0 = 1` | `MsgUse` `0x2359b40` sets `+0xb0 = 1`; `MsgGetUsability` `0x2353110` reads it only when resource `+0x21` (`DisableAfterUse`) is set | - | **not applicable:** the cargo entity has no such component, so there is nothing to remove or set. |
| **Record `+0x208` bit 2 (`0x4`)** | `|= 4` | `2ca8850` tests it only under filter bit `param_5>>9` (`0x2ca8cxx`); add-to-carrier `2c2b530` clears it (`+0x208 &= 0xffffeff9`) | bits are reset/rewritten by the add path | not a general veto; part of the carry state packing. |
| **Record `+0x204` bit 6 (`0x40`)** | `|= 0x40` | mandatory clear only in `2ca8850`'s second list (`0x2ca8b4b shr eax,0x6`); only an optional filter in the first list | no | not a general veto: a record that is also in the first list still passes the scan. |
| **Entity remove** | `Entity_ExportedRemove 0x23618c0` | - | - | destroys the case; violates "stays visible and physical". |

Decisive evidence for bit 31:

- The three-scan skip is unconditional: `2ca8850` skips a record with the sign bit set in each of its three loops,
  and `2c55280` does the same in its three trigger/aux loops, before any filter-mask test.
- The bit is the game's own "scheduled for removal" marker: `2c2f5d0`/`2c5f6a0` set it and append a 0x20-byte entry
  to `manager+0x46dc70`; `2c888c0` drains that queue and calls `2ca00d0` (delete) after the entry's timer.
- The same bit is serialized (writer `2ca7140`, reader `2c993f0`), so it survives save/load, but the load/area pass
  treats a set bit with mission id 0 as removable (`0x2c97274` -> `2ca4710`). A lease veto therefore has to be
  re-applied after a load or an area change if the case must survive.
- `2c2b530` (the add) and the fit test do not read bit 31, so bit 31 removes the case from the *candidate list* but
  does not stop a direct add by index.

### V3: the cargo menu's take path

The menu data source (`DSUIDeviceBaggageMenuDataSource`, vtable `0x3e742b8`) does not scan the world itself: its
`vfunc_5` (`0x3136d50`) refreshes lists and its optimize path `2d1a780 -> 2d1bde0` rearranges the player's carrier
with `2ca1a70` / `2c7db10` / `2c7dbd0`. The menu's "within reach" list is built by the UI helper `313b1a0`, which
calls the same gatherer `283c9b0` (record scan); `3157e00` calls it at `0x31587af` and `0x3158b8c`, `31412f0` also
calls it. The menu's take therefore uses the same record-level candidate test; a record the scan skips is not
offered. The live 2026-11-07 observation that opening the menu makes a ground case read like carried cargo
(`0x207`) is consistent with the menu staging candidates in the carrier. The exact "take" handler is scripted (the
menu calls exports by symbol), so the menu half of the live check matters.

### V4: one live check per candidate, in order

1. **Record `+0x204` bit 31 (most likely).** Find a ground case by index (`rec+0x21 == 1`), record `rec+0x18`. OR
   `0x80000000` into `rec+0x204` on the game thread. Try **E**, a right/left **grab** (hold the mouse button) and the
   **cargo menu** (I): the case must not be offered by any of the three while another case still is, `rec+0x21` must
   stay 1 and the entity must still be drawn and collidable. Then clear the bit (`&= 0x7fffffff`) and repeat: all
   three must work again. Finally autosave, change area and reload, and re-read `rec+0x21` and the case's entity; if
   the record was freed (location 0) the bit is not a safe veto and this candidate is rejected.
2. **Record `+0x21 = 9`.** Write 9, repeat the same three inputs. The case must not be offered, the entity must stay
   visible, and `rec+0x204` bit 31 must stay clear. Then write 1 back. If cleanup, save/load or the entity update
   frees/hides it, reject.
3. **Entity sleep.** Call `Entity_ExportedSetSleeping(entity, 1, 0)` (`0x2361e20`) and repeat the three inputs. If the
   case is still offered, the candidate test is record-level as this section says and sleep is not a veto; also read
   whether it still renders and collides.
4. **Entity invisible.** Call `Entity_ExportedSetVisible(entity, 0)` (`0x2361e90`), repeat. If the case is not
   offered, visibility gates the scripted prompt; but a hidden case violates the requirement, so this is only a
   diagnostic.
5. **Record `+0x208` bit 2.** OR `0x4`, repeat E/grab/menu. Expected: still offered (only a filter bit), which
   disproves it.
6. **Record `+0x204` bit 6.** OR `0x40`, repeat. Expected: still offered from the first list, which disproves it.

Before any of these, one read-only check: dump the target entity's components (count `entity+0x90`, array
`entity+0x98`) and confirm no `UseLocationComponent`/`PickUpComponent`; that settles the component veto without
input.

Confidence: high that a cargo entity has no use-location or pick-up component and that the candidate scans are
record-level and skip `+0x204` bit 31; medium that the E/menu path uses these scans (the input dispatch is
scripted); medium-low that bit 31 is safe as a veto until the free-on-area-change check passes; low for every
entity-side candidate.

## H5: DeleteBaggage on a carried record

**Verdict: confirmed. The queue path takes the record off the carrier's slot and stack before scheduling deletion.
No dangling stack entry is left; slot counts and weight are refreshed.**

| Step | Function | Effect |
|---|---|---|
| Export | `2cd6d40` | request kind 2, `+8` = record index, `+0xc` = `0x1fffff` |
| Queue | `2c95530` kind 2 | if `record+0x80 != 0`: `2c50150(carrier, record, slot type, 1)`; then `2ca00d0(manager, record)` |
| Off the slot | `2c50150` -> `2ca0490` -> `2ca0590` | removes the record from the slot's stack arrays; `2ca1710`/`2ca6d40` refresh the slot |
| Trash and handle | `2ca00d0` | moves the record to the trash carrier (`manager+0x46dc20`, slot type `0x4e` `NightmareTrash`), releases the handle |
| Free | `2c93f10` sets `+0x21 = 10`, appends to `manager+0x46d200`; `2c948e0` calls `2ca4710` | location 0; slot reusable |

The queue's condition is `record+0x21` in 1, 2 or 8. The delete path therefore runs for a carried record. It removes
it from the carrier first, which is what updates the slot and its counts; the mod does not need to empty the stack
itself. Live 2026-11-07 confirmed the record count drops for a world record; a carried record was never run live.

Confidence: high for the code path; medium for the UI/weight refresh (it follows the carrier slot refresh, which is
read but not run).

## H6: Death, voidout, reload

**Verdict: unknown statically. No cargo-manager function or export converts a case to lost cargo. Lost cargo is a
mission-system feature; the generator resources exist, but the function that turns a carried record into a lost-cargo
mission was not found (the functions are not reflected and carry no names).**

| Fact | Evidence |
|---|---|
| Carrier type 20 is `PlayerBackup` | `re.py enum EDSBaggage2CarrierType` |
| No cargo writer of `record+0x80` with the immediate 20 was found | `disp 0x80 --write`, decomp grep; only unrelated structs write `0x80 = 0x140000` |
| Lost-cargo content is mission-system data | Types `DSLostBaggageGenerator*`, `DSGenericLostBaggageGenerator*`, `MissionCategory_LostBaggage` |
| The cargo manager itself has no lost-cargo export | Export list `2cd1350..2cd1740` |

What is known: carried records are `+0x21 = 2` on a carrier; the manager's area-change code can drop a carried record
to the world (`2c96d30` sets location 1) or free it (`2ca4710`). Whether death, repatriation or voidout uses the
`PlayerBackup` carrier, calls the area-change code, or lets the mission system generate a lost-cargo order is not
established by static reading. See the live check.

Confidence: low. Treat the death path as unverified until the live check.

## H7: Holders

**Verdict: confirmed for the read chain. For any record, location `+0x21`, carrier type `+0x80`, carrier id `+0x84`
and holder slot `+0x90` name the holder. The slot carries the slot type and its carrier.**

| Object | Field | Meaning |
|---|---|---|
| Record | `+0x21` | 2 on a carrier, 1 in the world, 8 queue-accepted, 10 deleting, 0 free |
| Record | `+0x80` | `EDSBaggage2CarrierType` (cached from `slot+0`) |
| Record | `+0x84` | Carrier id (`slot->carrier->+0x38`) |
| Record | `+0x90` | Holder slot |
| Slot | `+0` | Cached carrier type |
| Slot | `+1` | `EDSBaggage2SlotType` |
| Slot | `+0x18` / `+0x20` | Stack count / stack array |
| Slot | `+0x28` | Carrier |
| Stack | `+0x10` / `+0x18` | Record count / record array (bottom first is assumed) |
| Carrier | `+0` | `EDSBaggage2CarrierType` |
| Carrier | `+0x10` / `+0x18` | Slot count / slot array |
| Carrier | `+0x38` | Carrier id (a GameActor id; bits 13..20 are the unit) |
| Carrier | `+0x40` | Position, 3 f64 |
| Carrier | `+0x20` | `entity+0x20`, so `entity = carrier-0x20` (verified for carts) |

Manager: carrier list `manager+0x46d280` count / `+0x46d288` array; find by id `2c52040`, find a slot by type
`2c52010`.

Holder mapping:

| Holder | How to read it |
|---|---|
| Ground | `+0x21 = 1` and `+0x90 = 0` (no slot) |
| Porter back / hands / pouches | carrier type 1; slot type 1 `BackPack`, 2/3 arms, 4/5 waist, 6/7 hands |
| Truck / bike / cart | carrier type 3 / 4 / 2; truck bed uses slot type 0 `Default` (live 2026-11-22) |
| Terminal shelf | carrier type 14; slot types 27..36 and 70/71/77 |
| Private room storage | carrier type 17 |
| Mule / post / warehouse | carrier types 8 / 6 / 15 |
| Delivered storage | carrier type 16 |
| Backup | carrier type 20 |

Confidence: high for the chain and the enum values; medium for stack order and for which carrier type each
vehicle uses (the truck bed slot type is live).

## H8: Quantity

**Verdict: confirmed. The amount is a per-record `f32` at `+0x100`, not part of the item hash. It is initialized
from creation `+0xcc` or, when that is negative, from the list item's `Amount` (`+0x48`). It is saved.**

| Field | Meaning |
|---|---|
| Record `+0x100` | Amount (float) |
| Record `+0xc8` | Item hash (selects the list item and its default amount) |
| List item `+0x30` / `+0x34` | `ID` / `NameCode` |
| List item `+0x48` / `+0x4c` | `Amount` / `SubAmount` |
| List item `+0x50` | `Weight` (float) |
| List item `+0x54..+0x60` | Durabilities (contents/case, current/initial) |
| List item `+0x64` | `MissionId` |

Decisive evidence: fill `2c843a0` at `2c847d4..2c8483a` (`+0x100` from `+0xcc` or item `+0x48`); writer `2ca7140`
writes `+0x100` and reader `2c993f0` restores it. The `CreateBaggage` queue kind 4 sets creation `+0xcc = -1.0f`
(`0xbf800000`), so the exported call uses the item's default amount. A caller that builds a creation record can set
`+0xcc` to another non-negative float to carry a different amount; the export does not expose it.

Confidence: high.

## H9: Persistence of created cases

**Verdict: confirmed at the record level. A CreateBaggage case is a normal record in the manager array; the save
section writes every slot and the loader restores them, including its position, item hash and `+0x18` handle. Whether
its entity is re-created on load is not proven statically.**

| Step | Evidence |
|---|---|
| Create | `2cd6b20` queues kind 4; `2c95530` builds a creation record (`+0x6c = 1` location, `+0x48` item hash, `+0xcc = -1.0f`) and calls `2c470e0`; `2c4dde0` allocates `+0x18`; `2c843a0` fills a free slot |
| Save | `2cce980` loops `0x1e98` records and calls `2ca7140` for each, with no in-use check |
| Load | `2c9b1d0` loops `0x1e98`, calls `2c993f0`, copies into the same slot; restores `+0x18`, `+0x21`, `+0x38`, `+0xc8`, `+0x100`; forces `+0xf8 = 0x1fffff` |
| Identity after load | `+0x18` is restored, so a mod that recorded it can match the same case after a load |

A created case on the ground has `+0x84 = 0x1fffff` at save time, and that value is saved. The case's `+0x18` is
unique after load because the allocator's collision scan sees the restored records.

Unknown: whether the game spawns the `DSBaggage2Entity` for the restored world record, and in which update. The loader
restores the record and its location; a live restart settles it.

Confidence: high for the record; medium for the entity.

## Atlas gaps

- `DSBaggage2` and `DSBaggage2Manager` have no RTTI members (only `RTTIObject`), so an RTTI member lookup answers
  "no member covers it" for every offset. The record layout had to come from code.
- The runtime functions have no RTTI or export names (`2c2b530`, `2c993f0`, `2ca7140`, `2c96d30`, ...), so they are
  known only by RVA.
- A displacement search misses writes whose pointer lives in a stack local (for example the durability writes in the
  10 KB `2c2c1c0`); the decompiled C shows them.

## Live checks

Each check names the read or call and the result that proves or disproves the hypothesis. Read records through
`manager = *(image+0x7bf4968)`, record `i` at `manager+0x20+i*0x240`.

1. **H1, handle across load.** Read a world case's `+0x18`, `+0x84`, `+0xf8`. Save, quit, load. Read the same case by
   its position and item. Proves `+0x18` if it is unchanged and unique; disproves it if it changed. `+0x84` should be
   unchanged and `+0xf8` should read `0x1fffff` after the load.
2. **H1, `+0x84` is a carrier id.** Write a test value (for example `0x123456`) into a ground record's `+0x84`, save
   and load; the value should persist. Then pick the case up; `+0x84` should become the player carrier's id (the
   same value as another carried case), proving it is not a per-case tag.
3. **H2, index reuse.** Note the index (`+0xd4`) of a case, delete it with `DeleteBaggage`, make a new case with
   `CreateBaggage`, and read the new record's index. The lowest free index is reused; other records keep their
   indices. Also compare indices before and after a save/load.
4. **H3, condition.** Make a case with `CreateBaggage` and read `+0x30`/`+0x34`. Damage it (fall, impact) and read
   again; `+0x30` should fall. Write a new value to `+0x30`/`+0x34`, save and load; the values should persist.
5. **H4, interaction veto.** Pick one ground case. Find its `DSBaggage2Entity` (record `+0x90` chain, or the entity
   whose `+0x330` points at the record) and remove or disable its interaction/use-location component
   (`Entity_ExportedRemove` `0x23618c0` on the component). Press **E** next to it: the record must stay at location 1
   while another case still picks up. This proves a per-entity veto; if the prompt still appears, the component was
   not the gate.
6. **H5, delete carried.** Give the porter a shared case, call `DeleteBaggage(index)` on the game thread, then read the
   carrier's slot stack count and the porter's weight/UI. The case should leave the back, the stack count should drop,
   and the game should keep running. A dangling entry shows as a stack record that still points at the freed record.
7. **H6, death and voidout.** Carry a shared case, die (or trigger a voidout), let the game repatriate, then read
   `+0x21`, `+0x80`, `+0x84`, `+0x90` and the position. Check whether the case is on the ground, in a
   `PlayerBackup` carrier (type 20), or gone, and whether a lost-cargo order appears. Reload and read again. This
   proves or disproves a cargo-manager death path and the lost-cargo conversion.
8. **H7, holders.** Read the `+0x90` chain for one case on the back, one in a hand, one on a truck bed, one on a cart,
   one on a terminal shelf and one in private-room storage. Compare the slot type and carrier type with the UI. The
   chain is usable as a ledger holder if every case names the expected slot.
9. **H8, amount.** Build a creation record with `+0xcc = 100.0` and create a Resins case; the label and `+0x100`
   should read 100. The exported `CreateBaggage` should still make the default amount (40).
10. **H9, created case persists.** Make a case with `CreateBaggage`, note `+0x18` and the position, autosave, quit and
    load. Find the record by `+0x18`. If it exists at the saved position and its entity is drawn, created cases are
    saved and realized; if the record exists but no entity appears, the record is saved but not realized.

## Live results (2026-12-02)

One copy, `ep3-28h` baseline, open ground by Lake Knot, with the lab commands `rec` and `field` (`mod/recprobe.h`),
`create` (`CreateBaggage`), `delete` (`DeleteBaggage`) and the game's own E pick-up. Each value was read from the
record in process memory.

| Check | Result |
|---|---|
| H1 `+0x18` across a load | **Confirmed.** Three created Resins crates had handles `…112`, `…113`, `…114` at indices 219, 220, 221. After a return to the title screen (cargo manager gone) and Continue, the surviving records read the same handles at the same indices. A new crate got a new handle (`…115`) even in a reused index. The upper 32 bits read `0xfffffe00` on every ordinary case: the old "holder `+1c`" was this half of the handle. |
| H2 index | **Confirmed.** `+0xd4` is the record's own index. After `delete 220` the next `CreateBaggage` took index 220; with 219-221 freed later, the next one took 200 (the lowest free index). |
| H3 condition | Writes to `+0x30` (case, 900 -> 123) and `+0x34` (contents, 900 -> 0) stay. A crate with contents 0 was **not** destroyed within 6 s (static reading predicted the entity update destroys it); not checked longer. |
| H5 delete carried | **Confirmed.** A crate picked up with E (location 2, carrier type 1 Player, `+0x84` 0, `+0x90` the slot) deleted by index: the record cleared, the crate left the backpack in the picture, the porter walked on, no fault. Slot and weight totals were not read. |
| H8 amount | **Confirmed.** A created Resins crate reads `+0x100` = 40 (the item's Amount). A written 10, then 5, stays, and 5 came back after the save and load. |
| H9 created case saved | **Confirmed.** The created crates came back after the load with their handles, places and written amount. |
| E pick-up | Standing 0.9 m from the crate, facing it, after C twice: the first E took it. The record's position then follows the porter in world coordinates. |
| `give` | `CreateAndAddBaggageToPlayer` made nothing on the porter in this save (as in the handover smoke, gi8). |

| H4 veto | **Confirmed: `+0x204` bit 31.** With the bit set on a ground crate, E (twice, 0.9 m away, facing it) left it at location 1, and the cargo menu (I) did not stage it while the control crate next to it was staged (location 2, carrier 12). With the bit cleared, the first E took it. No fault. Area change and load with the bit set were not tried (H4b: the game may free such a record, so the mod sets it only within 15 m). |
| H6 death | A carried crate, porter placed 80 m up: on the fatal landing the record went to location 1 at the landing place (carrier 0, `+0x84` 0x1fffff, slot cleared) with contents 900 -> 820. Handle and index unchanged. After the Seam revive (hold LMB) it read location 6 (state `0x607`) at the same place, and a few minutes later it was back on the porter (location 2, carrier 1) with no input. Location 6 looks like the game's own return-to-porter state. Voidout not tried. |

Not run yet: voidout, H7 (vehicles, carts, terminals). The game's own autosave on returning
to the title screen made the load restore the newer state; a check that needs an older state must load that save by
name.
