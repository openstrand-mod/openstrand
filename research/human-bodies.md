# Human bodies: one skeleton, shared locomotion, Sam's resources and the player system's sleep gate

Engineering reference for contributors who give another player a body: which characters share a skeleton and a movement
network, which ready-made solid porter body exists, how Sam is split into resources, why a cloned player entity faults, and the
gate that makes a sleep or wake of any player entity act on the real Sam. Status: **Research record**, 2026-12-10. Static only; no
OpenStrand feature depends on it yet.

Target: Steam build 13300582. Addresses are RVAs (add `0x140000000` for the address in the process).

Source: the data facts are from Stranded Together (TrollTaylor/stranded-together@937adbe): `docs/game-data-index.md`,
`docs/character-catalog.md` and `docs/reverse-engineering.md`. Used with the author's permission. Tags: **[atlas]** read again for
this record in the static RE atlas (code database, RTTI dump, decompiled C of this build); **[ours]** already in this
repository's records; **[partner data]** read from the game's archives by their tools. This repository has no archive reader, so
a [partner data] fact is not checked here.

## What was already known here and what is new

| Fact | Where |
|---|---|
| A cloned `DSPlayerEntity` faults in component init because there is no `DSPlayerController` | [ours]: [VERIFICATION.md](../docs/VERIFICATION.md#guarded-callback), [game_offsets.md](../mod/game_offsets.md) ("Player context supplies the missing controller before activation"); the partner reached the same function chain independently, see below |
| The friendly MULE is peaceful because of its own body and AI resources; MULE and Demens bodies are `pe_mule` and `pe_demens` | [ours]: [multi-sam-authority.md](multi-sam-authority.md), [game_offsets.md](../mod/game_offsets.md) |
| `DSPlayerStreamingControlComponent` holds `Variants` of `DSPlayerBodyVariant` | [ours]: [game_offsets.md](../mod/game_offsets.md) ("Who dresses the resident double") |
| Every human body shares one 77-joint skeleton layout | new, [partner data]; the field that holds the hash is [atlas] |
| MULEs, Demens and Cliff's soldiers share the `mule/mule` movement network | new, [partner data] |
| `pe_friendly_mule` is a ready, solid porter body | new, [partner data] |
| Sam is split into `ds_player_character`, `ds_player_model` and eight body variants | new, [partner data]; the types are [atlas] |
| The player system's gate at `+0x206d1` bit 2 turns a player entity's sleep and wake into a reason for the real Sam | new, [atlas] |

## One skeleton for every human

- A skeleton resource has `Joints` (`+0x20`, `Array<Joint>`) and `SkeletonLayoutHash` (`+0x70`, `uint32`) [atlas, RTTI `Skeleton`, size
  `0x88`]. A pose or an animation clip fits any skeleton with the same layout hash.
- Stranded Together decoded the skeleton cores in the archives: 29 of them have the same bytes after the GUID (9,896 bytes), with
  77 joints and `SkeletonLayoutHash` `0xBE39C83F`, and the same value was read in a running game [partner data, partner run]. The
  value does not appear as an immediate in ds.exe code [atlas], so it is data, not a constant compiled in.
- The shared layout covers `body_rig/core/default_male` (GUID `60f56763-1a2b-554c-98bb-1d7faba685ce`), which Sam's body variants,
  Sam's player model, the MULEs, Demens, the soldiers, the Bridges porters, guards, members and medics, and the male preppers use.
  `default_male_v01` is used by Die-Hardman, Higgs and Cliff. Fragile, Deadman, Heartman, Mama, Lockne and Amelie each reference their
  own copy of the same layout [partner data]. A clip or a network made for one human should therefore fit every other [partner data,
  inferred].
- **Consequence.** A pose stream of one 77-joint layout drives any of these bodies; it does not need a per-character joint map.

## Shared movement networks

- Real-time movement (walk, run, turn, cover) comes from a Morpheme network. Networks exist for Sam (`sam/sam`, 121 MB), the MULE
  family (`mule/mule`, 171 MB), Cliff (`father/father`), Higgs (`higgs/higgs`), Amelie (`amelie/amelie`), hunters, BTs, catchers
  and animals [partner data].
- `mule/mule` is shared by the MULE porters, Demens and Cliff's soldiers (WW1, WW2, Vietnam, Afghanistan). `pe_mule`,
  `pe_friendly_mule` and `pe_demens` all point at it [partner data].
- Fragile, Die-Hardman, Deadman, Heartman, Mama and Lockne have no network and no gameplay entity: they are cutscene actors
  (`DSControlledEntityResource` with an `ExternalAnimationComponentResource`) and holograms [partner data].

## A ready solid porter body: `pe_friendly_mule`

`ds/entities/npc/mule/pe_friendly_mule` is a `DSControlledEntityResource` whose body is `mul_mule/part_mul_body_suitn`, the solid
version of the hologram porter's body (`part_mul_body_suitn_holo`): a real, solid porter in the MULE porter suit with the full
`mule/mule` network, on the shared `default_male` skeleton [partner data]. A `DSControlledEntityResource` has no player-controller
components, so it avoids the fault below [ours: [debug-spawners.md](debug-spawners.md)]. The friendly MULE actor the world
spawns uses the same body family (`friendly_mule_game_actor`, [ours]). Whether a mod can create this entity without a game actor
is not tested.

## Sam is three resources

- **Entity.** `DSPlayerEntityResource` in `ds/entities/player/ds_player_character` (GUID `9b58ada6-67ab-5734-b14a-43b6a94bd838`); the
  type is size `0xa40`, vtable `0x3d7d010`, and builds a `DSPlayerEntity` (size `0x55a0`, the only `Humanoid` subclass) [atlas].
- **Body.** A skeleton-only `SkinnedModelResource` in `ds/entities/player/ds_player_model`, dressed by one of eight
  `DSPlayerBodyVariant` resources in `ds/entities/player/variant/*` (porter suit, MULE suit, CDT suit, beach, casual wear,
  private room, naked, skeleton only) [partner data]. `DSPlayerBodyVariant` (size `0x68`) has `SkinnedModelResource` `+0x38`,
  `BootsSkinnedModelResource` `+0x40`, `ArtPartsVariations` `+0x48`, `ShoesArtPartsVariation` `+0x58` and
  `ReflectShoesArtPartsVariation` `+0x60` [atlas].
- **Locomotion.** The `MorphemeAnimationManagerResource` in `ds_player_model` points at `sam/sam`. The cargo menu's Sam
  (`DSPlayerAKukanEntityResource`) reuses the same skeleton-only model with the 1 MB menu network `sam/references/akukan` [partner data].
- The porter's `DSPlayerStreamingControlComponent` switches among the variants (`Variants` `+0x48`) [ours].

## Cloning `DSPlayerEntity` faults without `DSPlayerController`

`EntityResource::CreateEntity` on the player's resource builds the entity and runs component init. The component at
`DSPlayerState::vfunc_89` (`0x27e63c0`, vtable `0x3d82348` slot `+0x2c8`) looks up `DSPlayerController` (RTTI `0x4bb2770`, size `0x8020`) with `0x22b2a60`
at `0x27e6479`, keeps the result at `component + 0x418` and passes it unchecked to `0x26b8b00` at `0x27e650b`, whose first instruction
is `mov [rcx+0x5370], rdx`; with a null controller that is an access violation [atlas]. The controller is not in the resource's
component list; the possessed player brings it (`0x2638880` constructs it, [ours]). Our crash stack and the partner's name the same
functions on the creation path (`0x23806a0`, `0x271fa60`, `0x373a780`, `0x27e63c0`); the frames between them differ in one function
in the `0x351b...` range. Two additions from the partner's run: no
`Player` object exists on the clone (`GetPlayer`, entity `+0x560`, is null, so the local-player lookup keeps returning the real
Sam), and the game's crash reporter writes `error.txt` and shows a popup even when the mod's `__except` handles the fault, so a guarded
fault is no graceful fallback [partner run]. This is why a partner body must be another entity type.

## The sleep gate on the player system

The singleton `DSPlayerSystem` is the global `0x7be7980` (type size `0x207f0`) [atlas]. `DSPlayerEntity` overrides the entity's sleep
and wake slots: `vfunc_20` (`+0xa0`, `0x2743810`) and `vfunc_21` (`+0xa8`, `0x2757500`) both start with
`test byte [DSPlayerSystem + 0x206d1], 4` [atlas]. When bit 2 (mask 4) is set they run the ordinary `Humanoid` sleep or wake
(`0x37406f0`, `0x37439c0`). When it is clear, sleep calls `0x26b9bb0` with reason `0x1c26f835` (add or remove a sleep reason on the
player system) instead of sleeping the entity.

`0x26e0410` applies the reasons to the local player (`0x283ec30`): it sets bit 2 (`or [+0x206d1], 4`), sleeps the local Sam through
`vtable +0xa0` while any reason is held (count at `+0x20580`, list at `+0x20588`; it also sets bit 1, mask 2, while sleeping) or wakes
him through `+0xa8` when none remain (clearing bit 1), then clears bit 2 [atlas].

**Consequence.** A sleep or wake of *any* `DSPlayerEntity` that runs with the gate open adds or removes a sleep reason for the
real Sam, so an extra player entity must either hold the gate (set bit 2 of `+0x206d1` around the call, restore it after) or not
use these two slots. Entity `+0x88` bit `0x100` is the asleep flag (`Sleep` base `0x35f8e0`, `Wake` `0x3614f0`) [partner run].
